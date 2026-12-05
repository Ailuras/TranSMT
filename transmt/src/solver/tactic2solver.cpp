/*++ Copyright (c) 2012 Microsoft Corporation

Module Name:

    tactic2solver.cpp

Abstract:

    Wrapper for implementing the solver interface
    using a tactic.

    This is a light version of the strategic solver.

Author:

    Leonardo (leonardo) 2012-01-23

Notes:

--*/
#include "ast/ast_translation.h"
#include "ast/ast_pp.h"
#include "ast/ast_smt_pp.h"
#include "ast/arith_decl_plugin.h"
#include "ast/rewriter/var_subst.h"
#include <cstdlib>
#include <fstream>
#include <memory>
#include <chrono>
#include <sstream>
#include "smt/theory_str_noodler/transmt_experiment_log.h"
#include "tactic/tactic.h"
#include "tactic/tactical.h"
#include "solver/tactic2solver.h"
#include "solver/solver_na2as.h"
#include "solver/mus.h"
#include "params/smt_params.h"
#include "params/smt_params_helper.hpp"
#include "smt/theory_str_noodler/transmt_extension.h"
#include "tactic/core/propagate_values_tactic.h"
#include "tactic/core/simplify_tactic.h"
#include "tactic/core/solve_eqs_tactic.h"
#include "tactic/smtlogics/smt_tactic.h"


/**
   \brief Simulates the incremental solver interface using a tactic.

   Every query will be solved from scratch.  So, this is not a good
   option for applications trying to solve many easy queries that a
   similar to each other.
*/

namespace {

void dump_transmt_pcp_obligation(ast_manager& manager, expr* obligation) {
    const char* path = std::getenv("TRANSMT_PCP_DUMP");
    if (path == nullptr || *path == '\0') {
        return;
    }
    std::ofstream output(path, std::ofstream::trunc | std::ofstream::out);
    if (!output) {
        throw default_exception(
            std::string("could not write TranSMT PCP obligation to ") + path);
    }
    ast_smt_pp printer(manager);
    printer.set_benchmark_name("transmt-pcp-factor-flow");
    printer.set_source_info(
        "Exact QF_LIA obligation submitted by TranSMT factor flow");
    printer.set_status("unknown");
    printer.set_logic(symbol("QF_LIA"));
    printer.display_smt2(output, obligation);
}

void update_transmt_progress(
    statistics& stats,
    const smt::noodler::transmt_extension& extension,
    smt::noodler::transmt_producer producer,
    const char* recognized_key,
    const char* attempted_key,
    const char* produced_key,
    const char* consumed_key) {
    const smt::noodler::transmt_producer_progress& progress =
        extension.progress(producer);
    stats.update(recognized_key, progress.recognized ? 1u : 0u);
    stats.update(attempted_key, progress.attempted ? 1u : 0u);
    stats.update(produced_key, progress.produced ? 1u : 0u);
    stats.update(consumed_key, progress.consumed ? 1u : 0u);
}

void update_transmt_prepass_statistics(
    statistics& stats,
    const smt::noodler::transmt_extension& extension) {
    update_transmt_progress(
        stats,
        extension,
        smt::noodler::transmt_producer::parikh,
        "transmt-parikh-recognized",
        "transmt-parikh-attempted",
        "transmt-parikh-produced",
        "transmt-parikh-consumed");
    update_transmt_progress(
        stats,
        extension,
        smt::noodler::transmt_producer::factor,
        "transmt-factor-recognized",
        "transmt-factor-attempted",
        "transmt-factor-produced",
        "transmt-factor-consumed");
    update_transmt_progress(
        stats,
        extension,
        smt::noodler::transmt_producer::witness,
        "transmt-witness-recognized",
        "transmt-witness-attempted",
        "transmt-witness-produced",
        "transmt-witness-consumed");
    update_transmt_progress(
        stats,
        extension,
        smt::noodler::transmt_producer::path,
        "transmt-path-recognized",
        "transmt-path-attempted",
        "transmt-path-produced",
        "transmt-path-consumed");
    stats.update(
        "transmt-pcp-parikh-conflicts",
        extension.pcp_parikh_conflicts());
    stats.update(
        "transmt-pcp-kgram-abstractions",
        extension.pcp_kgram_abstractions());
    stats.update(
        "transmt-witness-split-candidates",
        extension.split_candidates());
    stats.update(
        "transmt-witness-transducer-candidates",
        extension.transducer_candidates());
    stats.update(
        "transmt-path-equalities",
        extension.transducer_equalities());
}

bool assert_transmt_candidate_witness(
    ast_manager& m,
    goal& candidate_goal,
    expr* assertion) {
    if (!m.is_eq(assertion)) {
        return false;
    }

    expr* left = to_app(assertion)->get_arg(0);
    expr* right = to_app(assertion)->get_arg(1);
    expr* boolean_side = nullptr;
    quantifier* existential = nullptr;
    if (is_exists(left)) {
        existential = to_quantifier(left);
        boolean_side = right;
    } else if (is_exists(right)) {
        existential = to_quantifier(right);
        boolean_side = left;
    } else {
        return false;
    }

    arith_util arith(m);
    if (existential->get_num_decls() != 1
        || !arith.is_int(existential->get_decl_sort(0))) {
        return false;
    }

    expr_ref witness(arith.mk_int(1), m);
    expr* witnesses[] = { witness };
    expr_ref instantiated = instantiate(m, existential, witnesses);
    candidate_goal.assert_expr(boolean_side);
    candidate_goal.assert_expr(instantiated);
    TRACE(transmt,
          tout << "replaced candidate existential with witness 1: "
               << mk_pp(instantiated, m) << "\n";);
    return true;
}

class tactic2solver : public solver_na2as {
    expr_ref_vector              m_assertions;
    expr_ref_vector              m_last_assertions;
    unsigned                     m_last_assertions_valid;
    unsigned_vector              m_scopes;
    ref<simple_check_sat_result> m_result;
    tactic_ref                   m_tactic;
    ref<model_converter>         m_mc;
    symbol                       m_logic;
    bool                         m_produce_models;
    bool                         m_produce_proofs;
    bool                         m_produce_unsat_cores;
    statistics                   m_stats;
    bool                         m_minimizing = false;
    
public:
    tactic2solver(ast_manager & m, tactic * t, params_ref const & p, bool produce_proofs, bool produce_models, bool produce_unsat_cores, symbol const & logic);
    ~tactic2solver() override;

    solver* translate(ast_manager& m, params_ref const& p) override;

    void updt_params(params_ref const & p) override;
    void collect_param_descrs(param_descrs & r) override;

    void set_produce_models(bool f) override { m_produce_models = f; }

    void assert_expr_core(expr * t) override;
    ast_manager& get_manager() const override;

    void push_core() override;
    void pop_core(unsigned n) override;
    lbool check_sat_core2(unsigned num_assumptions, expr * const * assumptions) override;

    void collect_statistics(statistics & st) const override;
    void get_unsat_core(expr_ref_vector & r) override;
    void get_model_core(model_ref & m) override;
    proof * get_proof_core() override;
    std::string reason_unknown() const override;
    void set_reason_unknown(char const* msg) override;
    void get_labels(svector<symbol> & r) override {}

    void set_progress_callback(progress_callback * callback) override {}

    unsigned get_num_assertions() const override;
    expr * get_assertion(unsigned idx) const override;
    void set_phase(expr* e) override { }
    phase* get_phase() override { return nullptr; }
    void set_phase(phase* p) override { }
    void move_to_front(expr* e) override { }

    void register_on_clause(void* ctx, user_propagator::on_clause_eh_t& on_clause) override {
        m_tactic->register_on_clause(ctx, on_clause);
    }

    void user_propagate_init(
        void* ctx,
        user_propagator::push_eh_t& push_eh,
        user_propagator::pop_eh_t& pop_eh,
        user_propagator::fresh_eh_t& fresh_eh) override {
        m_tactic->user_propagate_init(ctx, push_eh, pop_eh, fresh_eh);
    }

    void user_propagate_register_fixed(user_propagator::fixed_eh_t& fixed_eh) override {
        m_tactic->user_propagate_register_fixed(fixed_eh);
    }

    void user_propagate_register_final(user_propagator::final_eh_t& final_eh) override {
        m_tactic->user_propagate_register_final(final_eh);
    }

    void user_propagate_register_eq(user_propagator::eq_eh_t& eq_eh) override {
        m_tactic->user_propagate_register_eq(eq_eh);
    }

    void user_propagate_register_diseq(user_propagator::eq_eh_t& diseq_eh) override {
        m_tactic->user_propagate_register_diseq(diseq_eh);
    }

    void user_propagate_register_on_binding(user_propagator::binding_eh_t& binding_eh) override {
        m_tactic->user_propagate_register_on_binding(binding_eh);
    }

    void user_propagate_register_expr(expr* e) override {
        m_tactic->user_propagate_register_expr(e);
    }
    
    void user_propagate_initialize_value(expr* var, expr* value) override {
        m_tactic->user_propagate_initialize_value(var, value);
    }

    void user_propagate_register_created(user_propagator::created_eh_t& created_eh) override {
        m_tactic->user_propagate_register_created(created_eh);
    }

    void user_propagate_register_decide(user_propagator::decide_eh_t& decide_eh) override {
        m_tactic->user_propagate_register_decide(decide_eh);
    }

    void user_propagate_clear() override {
        if (m_tactic)
            m_tactic->user_propagate_clear();
    }


    expr_ref_vector cube(expr_ref_vector& vars, unsigned ) override {
        set_reason_unknown("cubing is not supported on tactics");
        IF_VERBOSE(1, verbose_stream() << "cubing is not supported on tactics\n");
        return expr_ref_vector(get_manager());
    }

    expr* congruence_next(expr* e) override { return e; }
    expr* congruence_root(expr* e) override { return e; }
    expr_ref congruence_explain(expr* a, expr* b) override { return expr_ref(get_manager().mk_eq(a, b), get_manager()); }

    model_converter_ref get_model_converter() const override { return m_mc; }

    void get_levels(ptr_vector<expr> const& vars, unsigned_vector& depth) override {
        throw default_exception("cannot retrieve depth from solvers created using tactics");
    }

    expr_ref_vector get_trail(unsigned max_level) override {
        throw default_exception("cannot retrieve trail from solvers created using tactics");
    }
};

ast_manager& tactic2solver::get_manager() const { return m_assertions.get_manager(); }

tactic2solver::tactic2solver(ast_manager & m, tactic * t, params_ref const & p, bool produce_proofs, bool produce_models, bool produce_unsat_cores, symbol const & logic):
    solver_na2as(m),
    m_assertions(m),
    m_last_assertions(m),
    m_last_assertions_valid(false) {

    m_tactic = t;
    m_logic  = logic;
    solver::updt_params(p);
    
    m_produce_models      = produce_models;
    m_produce_proofs      = produce_proofs;
    m_produce_unsat_cores = produce_unsat_cores;
}

tactic2solver::~tactic2solver() {
    user_propagate_clear();
}

void tactic2solver::updt_params(params_ref const & p) {
    solver::updt_params(p);
    m_produce_unsat_cores |= p.get_bool("unsat_core", false);
}

void tactic2solver::collect_param_descrs(param_descrs & r) {
    solver::collect_param_descrs(r);
    if (m_tactic.get())
        m_tactic->collect_param_descrs(r);
}

void tactic2solver::assert_expr_core(expr * t) {
    m_last_assertions_valid = false;
    m_assertions.push_back(t);
    m_result = nullptr;
}


void tactic2solver::push_core() {
    m_last_assertions_valid = false;
    m_scopes.push_back(m_assertions.size());
    m_result = nullptr;
    TRACE(pop, tout << m_scopes.size() << "\n";);
}

void tactic2solver::pop_core(unsigned n) {
    m_last_assertions_valid = false;
    TRACE(pop, tout << m_scopes.size() << " " << n << "\n";);
    n = std::min(m_scopes.size(), n);
    unsigned new_lvl = m_scopes.size() - n;
    unsigned old_sz  = m_scopes[new_lvl];
    m_assertions.shrink(old_sz);
    m_scopes.shrink(new_lvl);
    m_result = nullptr;
}

lbool tactic2solver::check_sat_core2(unsigned num_assumptions, expr * const * assumptions) {
    if (m_tactic.get() == nullptr)
        return l_false;
    m_last_assertions_valid = false;
    ast_manager & m = m_assertions.m();
    m_result = alloc(simple_check_sat_result, m);
    goal_ref g = alloc(goal, m, m_produce_proofs, m_produce_models, m_produce_unsat_cores);

    for (expr* e : m_assertions) {
        g->assert_expr(e);
    }
    for (unsigned i = 0; i < num_assumptions; ++i) {
        proof_ref pr(m.mk_asserted(assumptions[i]), m);
        expr_dependency_ref ans(m.mk_leaf(assumptions[i]), m);    
        g->assert_expr(assumptions[i], pr, ans);
    }

    model_ref           md;
    proof_ref           pr(m);    
    expr_dependency_ref core(m);
    std::string         reason_unknown = "unknown";
    labels_vec labels;
    unsigned witness_checks = 0, arithmetic_checks = 0, auxiliary_unknown = 0;
    double auxiliary_seconds = 0, generation_seconds = 0;
    bool used_transmt_candidate = false;
    bool added_transmt_conflict = false;
    bool added_transmt_kgram_conflict = false;
    bool added_transmt_transducer_equality = false;
    std::unique_ptr<smt::noodler::transmt_extension> transmt_prepass;
    TRACE(tactic, g->display(tout););
    try {
        smt_params_helper helper(get_params());
        TRACE(transmt,
              tout << "tactic2solver candidate prepass: string_solver="
                   << helper.string_solver() << ", transmt="
                   << helper.str_transmt() << "\n";);
        if (helper.string_solver() == "noodler" && helper.str_transmt()) {
            smt::noodler::transmt_options transmt_options{
                helper.str_transmt(),
                helper.str_transmt_parikh(),
                helper.str_transmt_factor(),
                helper.str_transmt_witness(),
                helper.str_transmt_path(),
                helper.str_transmt_local(),
            };
            transmt_prepass =
                std::make_unique<smt::noodler::transmt_extension>(
                    m, transmt_options);
            smt::noodler::transmt_extension& extension = *transmt_prepass;
            expr_ref_vector candidate_inputs(m);
            candidate_inputs.append(m_assertions);
            for (unsigned index = 0; index < num_assumptions; ++index) {
                candidate_inputs.push_back(assumptions[index]);
            }
            expr_ref asserted(m.mk_and(candidate_inputs), m);
            expr_ref_vector candidates(m);
            auto generation_start = std::chrono::steady_clock::now();
            extension.generate_split_candidates(asserted, candidates);
            extension.generate_transducer_candidates(asserted, candidates);
            generation_seconds += std::chrono::duration<double>(std::chrono::steady_clock::now() - generation_start).count();
            smt::noodler::transmt_experiment_log("witness-retained", std::to_string(candidates.size()));
            if (num_assumptions == 0
                && !m_produce_proofs
                && !m_produce_unsat_cores) {
                expr_ref_vector transducer_equalities(m);
                extension.generate_transducer_equalities(
                    asserted, transducer_equalities);
                for (expr* equality : transducer_equalities) {
                    g->assert_expr(equality);
                    added_transmt_transducer_equality = true;
                    extension.mark_consumed(
                        smt::noodler::transmt_producer::path);
                    TRACE(transmt,
                          tout << "asserted tactic transducer equality: "
                               << mk_pp(equality, m) << "\n";);
                }
                expr_ref_vector pcp_conflicts(m);
                expr_ref_vector pcp_kgram_abstractions(m);
                expr_ref_vector pcp_kgram_conflicts(m);
                generation_start = std::chrono::steady_clock::now();
                extension.generate_pcp_constraints(
                    asserted,
                    pcp_conflicts,
                    pcp_kgram_abstractions,
                    pcp_kgram_conflicts);
                generation_seconds += std::chrono::duration<double>(std::chrono::steady_clock::now() - generation_start).count();
                for (expr* conflict : pcp_conflicts) {
                    g->assert_expr(conflict);
                    added_transmt_conflict = true;
                    extension.mark_consumed(
                        smt::noodler::transmt_producer::parikh);
                    TRACE(transmt,
                          tout << "asserted tactic PCP Parikh conflict: "
                               << mk_pp(conflict, m) << "\n";);
                }
                SASSERT(
                    pcp_kgram_abstractions.size()
                    == pcp_kgram_conflicts.size());
                for (unsigned index = 0;
                     !added_transmt_conflict
                         && index < pcp_kgram_abstractions.size();
                     ++index) {
                    auto arithmetic_producer = extension.arithmetic_is_parikh()
                        ? smt::noodler::transmt_producer::parikh
                        : smt::noodler::transmt_producer::factor;
                    extension.mark_attempted(
                        arithmetic_producer);
                    goal_ref abstraction_goal = alloc(
                        goal, m, false, false, false);
                    abstraction_goal->assert_expr(
                        pcp_kgram_abstractions.get(index));
                    dump_transmt_pcp_obligation(
                        m, pcp_kgram_abstractions.get(index));

                    params_ref abstraction_params;
                    abstraction_params.copy(get_params());
                    tactic_ref abstraction_solver = mk_smt_tactic(
                        m, abstraction_params);
                    abstraction_solver->set_logic(symbol("QF_LIA"));
                    abstraction_solver->updt_params(abstraction_params);
                    tactic_ref abstraction_tactic = try_for(
                        abstraction_solver.get(), extension.options().auxiliary_timeout_ms);

                    model_ref abstraction_model;
                    proof_ref abstraction_proof(m);
                    expr_dependency_ref abstraction_core(m);
                    std::string abstraction_reason = "unknown";
                    labels_vec abstraction_labels;
                    ++arithmetic_checks;
                    auto auxiliary_start = std::chrono::steady_clock::now();
                    lbool abstraction_result = ::check_sat(
                        *abstraction_tactic,
                        abstraction_goal,
                        abstraction_model,
                        abstraction_labels,
                        abstraction_proof,
                        abstraction_core,
                        abstraction_reason);
                    double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - auxiliary_start).count();
                    auxiliary_seconds += elapsed;
                    auxiliary_unknown += abstraction_result == l_undef;
                    smt::noodler::transmt_experiment_log("arithmetic-check", "result=" + std::to_string(static_cast<int>(abstraction_result)) + " seconds=" + std::to_string(elapsed) + " reason=" + abstraction_reason);
                    TRACE(transmt,
                          tout << "PCP arithmetic flow abstraction result: "
                               << abstraction_result << "\n";);
                    if (abstraction_result == l_false) {
                        extension.mark_produced(
                            arithmetic_producer);
                        expr* conflict = pcp_kgram_conflicts.get(index);
                        g->assert_expr(conflict);
                        added_transmt_conflict = true;
                        added_transmt_kgram_conflict = true;
                        extension.mark_consumed(
                            arithmetic_producer);
                        TRACE(transmt,
                              tout << "asserted tactic PCP arithmetic conflict: "
                                   << mk_pp(conflict, m) << "\n";);
                    }
                }
            }
            for (expr* candidate : candidates) {
                if (added_transmt_conflict
                    || added_transmt_transducer_equality) {
                    break;
                }
                goal_ref candidate_goal = alloc(
                    goal,
                    m,
                    m_produce_proofs,
                    m_produce_models,
                    m_produce_unsat_cores);
                for (expr* assertion : m_assertions) {
                    if (!assert_transmt_candidate_witness(
                            m, *candidate_goal, assertion)) {
                        candidate_goal->assert_expr(assertion);
                    }
                }
                for (unsigned index = 0; index < num_assumptions; ++index) {
                    proof_ref candidate_pr(m.mk_asserted(assumptions[index]), m);
                    expr_dependency_ref candidate_dependency(
                        m.mk_leaf(assumptions[index]), m);
                    candidate_goal->assert_expr(
                        assumptions[index], candidate_pr, candidate_dependency);
                }
                candidate_goal->assert_expr(candidate);

                params_ref candidate_params;
                candidate_params.copy(get_params());
                tactic_ref candidate_solver = and_then(
                    mk_simplify_tactic(m, candidate_params),
                    mk_propagate_values_tactic(m, candidate_params),
                    mk_solve_eqs_tactic(m, candidate_params),
                    mk_simplify_tactic(m, candidate_params),
                    mk_smt_tactic(m, candidate_params));
                candidate_solver->set_logic(m_logic);
                candidate_solver->updt_params(candidate_params);
                tactic_ref candidate_tactic = try_for(candidate_solver.get(), extension.options().auxiliary_timeout_ms);

                model_ref candidate_model;
                proof_ref candidate_proof(m);
                expr_dependency_ref candidate_core(m);
                std::string candidate_reason = "unknown";
                labels_vec candidate_labels;
                ++witness_checks;
                auto auxiliary_start = std::chrono::steady_clock::now();
                lbool candidate_result = ::check_sat(
                    *candidate_tactic,
                    candidate_goal,
                    candidate_model,
                    candidate_labels,
                    candidate_proof,
                    candidate_core,
                    candidate_reason);
                double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - auxiliary_start).count();
                auxiliary_seconds += elapsed;
                auxiliary_unknown += candidate_result == l_undef;
                if (std::getenv("TRANSMT_EXPERIMENT_LOG")) {
                    std::ostringstream detail;
                    detail << "index=" << witness_checks << " result=" << candidate_result
                           << " seconds=" << elapsed << " reason=" << candidate_reason
                           << " binding=" << mk_pp(candidate, m);
                    smt::noodler::transmt_experiment_log("witness-check", detail.str());
                }
                TRACE(transmt,
                      tout << "tactic split candidate result: "
                           << candidate_result << " for "
                           << mk_pp(candidate, m) << "\n";);
                if (candidate_result == l_true) {
                    g = candidate_goal;
                    md = candidate_model;
                    labels = candidate_labels;
                    pr = candidate_proof;
                    core = candidate_core;
                    reason_unknown = candidate_reason;
                    m_result->set_status(l_true);
                    used_transmt_candidate = true;
                    extension.mark_consumed(
                        smt::noodler::transmt_producer::witness);
                    break;
                }
            }
        }

        if (!used_transmt_candidate) {
            m_tactic->cleanup();
            m_tactic->set_logic(m_logic);
            m_tactic->updt_params(get_params());
        }
        switch (used_transmt_candidate
                    ? l_true
                    : ::check_sat(
                        *m_tactic,
                        g,
                        md,
                        labels,
                        pr,
                        core,
                        reason_unknown)) {
        case l_true: 
            m_result->set_status(l_true);
            break;
        case l_false: 
            m_result->set_status(l_false);
            break;
        default: 
            m_result->set_status(l_undef);
            if (!reason_unknown.empty())
                m_result->m_unknown = reason_unknown;
            if (num_assumptions == 0 && m_scopes.empty()) {
                m_last_assertions.reset();
                g->get_formulas(m_last_assertions);
                m_last_assertions_valid = true;
            }
            break;
        }
        CTRACE(tactic, md.get(), tout << *md.get() << "\n";);
        TRACE(tactic, 
              if (m_mc) m_mc->display(tout << "mc:\n");
              if (g->mc()) g->mc()->display(tout << "\ng:\n");
              if (md) tout << "\nmodel:\n" << *md.get() << "\n";
              );
        m_mc = g->mc();

    }
    catch (z3_error & ex) {
        TRACE(tactic2solver, tout << "exception: " << ex.what() << "\n";);
        m_result->m_proof = pr;
        throw ex;
    }
    catch (z3_exception & ex) {
        TRACE(tactic2solver, tout << "exception: " << ex.what() << "\n";);
        m_result->set_status(l_undef);
        m_result->m_unknown = ex.what();
        m_result->m_proof = pr;
    }
    m_tactic->collect_statistics(m_result->m_stats);
    m_tactic->collect_statistics(m_stats);
    for (statistics* stats : {&m_result->m_stats, &m_stats}) {
        stats->update("transmt-witness-checks", witness_checks);
        stats->update("transmt-arithmetic-checks", arithmetic_checks);
        stats->update("transmt-auxiliary-unknown", auxiliary_unknown);
        stats->update("transmt-auxiliary-seconds", auxiliary_seconds);
        stats->update("transmt-generation-seconds", generation_seconds);
    }
    if (used_transmt_candidate) {
        m_result->m_stats.update("transmt-validated-candidate-sat", 1u);
        m_stats.update("transmt-validated-candidate-sat", 1u);
    }
    if (added_transmt_kgram_conflict) {
        m_result->m_stats.update("transmt-pcp-kgram-conflict", 1u);
        m_stats.update("transmt-pcp-kgram-conflict", 1u);
    }
    if (added_transmt_transducer_equality) {
        m_result->m_stats.update("transmt-transducer-equality", 1u);
        m_stats.update("transmt-transducer-equality", 1u);
    }
    if (transmt_prepass) {
        update_transmt_prepass_statistics(
            m_result->m_stats, *transmt_prepass);
        update_transmt_prepass_statistics(m_stats, *transmt_prepass);
    }
    m_result->m_model = md;
    m_result->m_proof = pr;
    if (m_produce_unsat_cores) {
        ptr_vector<expr> core_elems;
        m.linearize(core, core_elems);
        m_result->m_core.append(core_elems.size(), core_elems.data());
    }
    m_tactic->cleanup();
    return m_result->status();
}


solver* tactic2solver::translate(ast_manager& m, params_ref const& p) {
    tactic* t = m_tactic->translate(m);
    tactic2solver* r = alloc(tactic2solver, m, t, p, m_produce_proofs, m_produce_models, m_produce_unsat_cores, m_logic);
    r->m_result = nullptr;
    ast_translation tr(m_assertions.get_manager(), m, false);
    
    for (unsigned i = 0; i < get_num_assertions(); ++i) {
        r->m_assertions.push_back(tr(get_assertion(i)));
    }
    return r;
}


void tactic2solver::collect_statistics(statistics & st) const {    
    st.copy(m_stats);
    if (m_stats.size() == 0 && m_tactic)
        m_tactic->collect_statistics(st);
    //SASSERT(m_stats.size() > 0);
}

void tactic2solver::get_unsat_core(expr_ref_vector & r) {
    if (m_result.get()) {
        m_result->get_unsat_core(r);
        if (!m_minimizing && smt_params_helper(get_params()).core_minimize()) {
            flet<bool> minimizing(m_minimizing, true);
            mus mus(*this);
            mus.add_soft(r.size(), r.data());
            expr_ref_vector r2(m);
            if (l_true == mus.get_mus(r2)) {
                r.reset();
                r.append(r2);
            }
        }
    }
}

void tactic2solver::get_model_core(model_ref & m) {
    if (m_result.get()) {
        m_result->get_model_core(m);
    }
}

proof * tactic2solver::get_proof_core() {
    if (m_result.get())
        return m_result->get_proof_core();
    else
        return nullptr;
}

std::string tactic2solver::reason_unknown() const {
    if (m_result.get())
        return m_result->reason_unknown();
    else
        return std::string("unknown");
}

void tactic2solver::set_reason_unknown(char const* msg) {
    if (m_result.get()) {
        m_result->set_reason_unknown(msg);
    }
}

unsigned tactic2solver::get_num_assertions() const {
    return m_last_assertions_valid ? m_last_assertions.size() : m_assertions.size();
}

expr * tactic2solver::get_assertion(unsigned idx) const {
    return m_last_assertions_valid ? m_last_assertions.get(idx) : m_assertions.get(idx);
}
}


solver * mk_tactic2solver(ast_manager & m, 
                          tactic * t, 
                          params_ref const & p,
                          bool produce_proofs,
                          bool produce_models,
                          bool produce_unsat_cores,
                          symbol const & logic) {
    return alloc(tactic2solver, m, t, p, produce_proofs, produce_models, produce_unsat_cores, logic);
}

namespace {
class tactic2solver_factory : public solver_factory {
    ref<tactic> m_tactic;
public:
    tactic2solver_factory(tactic * t):m_tactic(t) {
    }

    solver * operator()(ast_manager & m, params_ref const & p, bool proofs_enabled, bool models_enabled, bool unsat_core_enabled, symbol const & logic) override {
        return mk_tactic2solver(m, m_tactic.get(), p, proofs_enabled, models_enabled, unsat_core_enabled, logic);
    }
    
    solver_factory* translate(ast_manager& m) override {
        tactic* translated_tactic = m_tactic->translate(m);
        return alloc(tactic2solver_factory, translated_tactic);
    }
};

class tactic_factory2solver_factory : public solver_factory {
    tactic_factory m_factory;
public:
    tactic_factory2solver_factory(tactic_factory f):m_factory(f) {
    }
    
    solver * operator()(ast_manager & m, params_ref const & p, bool proofs_enabled, bool models_enabled, bool unsat_core_enabled, symbol const & logic) override {
        tactic * t = (*m_factory)(m, p);
        return mk_tactic2solver(m, t, p, proofs_enabled, models_enabled, unsat_core_enabled, logic);
    }
    
    solver_factory* translate(ast_manager& m) override {
        return alloc(tactic_factory2solver_factory, m_factory);
    }
};
}

solver_factory * mk_tactic2solver_factory(tactic * t) {
    return alloc(tactic2solver_factory, t);
}

solver_factory * mk_tactic_factory2solver_factory(tactic_factory f) {
    return alloc(tactic_factory2solver_factory, f);
}
