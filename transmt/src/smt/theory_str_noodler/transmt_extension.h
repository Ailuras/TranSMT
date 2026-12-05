#ifndef Z3_NOODLER_TRANSMT_EXTENSION_H
#define Z3_NOODLER_TRANSMT_EXTENSION_H

#include <array>
#include <cstddef>
#include <functional>
#include <unordered_set>
#include <vector>

#include "ast/arith_decl_plugin.h"
#include "ast/ast.h"
#include "ast/seq_decl_plugin.h"
#include "aut_assignment.h"
#include "formula.h"
#include "util/obj_hashtable.h"
#include "util/vector.h"

namespace smt::noodler {

struct transmt_options {
    bool enabled = false;
    bool parikh = true;
    bool factor = true;
    bool witness = true;
    bool path = true;
    bool local = true;
    // Experimental controls are read from TRANSMT_EXPERIMENT_* only when
    // TRANSMT_EXPERIMENT_ENABLE=1. Unset controls preserve submitted defaults.
    unsigned witness_budget = 16;
    unsigned witness_length = 32;
    unsigned witness_order = 0; // 0: interaction, 1: traversal, 2: seeded shuffle
    unsigned witness_seed = 1;
    bool witness_inverse = true;
    bool witness_relaxed_entry = false;
    unsigned pcp_selectors = 3;
    unsigned pcp_output_symbols = 2;
    unsigned pcp_order = 4;
    unsigned auxiliary_timeout_ms = 2000;

    [[nodiscard]] bool parikh_enabled() const { return enabled && parikh; }
    [[nodiscard]] bool factor_enabled() const { return enabled && factor; }
    [[nodiscard]] bool witness_enabled() const { return enabled && witness; }
    [[nodiscard]] bool path_enabled() const { return enabled && path; }
    [[nodiscard]] bool local_enabled() const { return enabled && local; }
};

enum class transmt_producer : unsigned {
    parikh,
    factor,
    witness,
    path,
    local,
    count,
};

struct transmt_producer_progress {
    bool recognized = false;
    bool attempted = false;
    bool produced = false;
    bool consumed = false;
};

/**
 * Extension boundary for TranSMT semantic rewrites and theory lemmas.
 *
 * The module deliberately receives read-only solver views and returns Z3 ASTs
 * to the owning theory. It must not mutate Formula or AutAssignment in place:
 * doing that would also require coordinated model and provenance updates.
 */
class transmt_extension {
public:
    using active_core_builder = std::function<expr_ref()>;
    using asserted_formulas_builder = std::function<expr_ref()>;

    struct final_check_view {
        /**
         * Conjunction built by construct_refinement(). It contains the active
         * word equations/disequations, memberships, and not-contains atoms.
         * It does not cover language (dis)equalities or conversions, so it is
         * not a complete guard for arbitrary branch-local lemmas. Construction
         * is lazy so an empty extension cannot perturb the SMT context.
         */
        const active_core_builder& build_active_core_constraints;
        /** Complete conjunction of formulas asserted in the current SMT context. */
        const asserted_formulas_builder& build_asserted_formulas;
        const Formula& formula;
        const AutAssignment& automata;
        const std::unordered_set<BasicTerm>& length_sensitive_vars;
        const std::vector<TermConversion>& conversions;
        bool contains_transducers;
        bool input_has_quantifiers;
    };

    // The view, its references, and its lazy builder are borrowed for the
    // duration of before_formula_decision_procedure only. They must not be
    // retained by the TranSMT implementation.

private:
    ast_manager& m_manager;
    seq_util m_seq;
    arith_util m_arith;
    transmt_options m_options;
    static constexpr std::size_t producer_count =
        static_cast<std::size_t>(transmt_producer::count);
    std::array<transmt_producer_progress, producer_count> m_producer_progress{};
    expr_ref_vector m_replace_all_terms;
    obj_hashtable<expr> m_seen_replace_all_terms;
    unsigned_vector m_term_scope_limits;
    unsigned_vector m_processed_scope_limits;
    unsigned m_processed_terms = 0;
    unsigned m_observed_replace_all_terms = 0;
    unsigned m_generated_lemmas = 0;
    unsigned m_local_presence_lemmas = 0;
    unsigned m_output_absence_lemmas = 0;
    unsigned m_delete_count_lemmas = 0;
    unsigned m_pcp_parikh_conflicts = 0;
    unsigned m_pcp_kgram_abstractions = 0;
    unsigned m_split_candidates = 0;
    unsigned m_transducer_candidates = 0;
    unsigned m_transducer_equalities = 0;
    unsigned m_local_length_lemmas = 0;
    unsigned m_non_chain_free_routes = 0;
    unsigned m_unhandled_non_chain_free_routes = 0;
    unsigned m_transducer_conversion_routes = 0;
    unsigned m_unhandled_transducer_conversion_routes = 0;
    bool m_arithmetic_is_parikh = false;

    void add_assertion_aware_lemmas(
        const final_check_view& view,
        expr_ref_vector& lemmas);
    void add_split_candidates(
        expr* asserted,
        const ptr_vector<expr>& atoms,
        expr_ref_vector& candidates);
    void observe_replace_all_term(app* term, bool recognize_local);
    void mark_recognized(transmt_producer producer);

public:
    transmt_extension(ast_manager& manager, const transmt_options& options);

    [[nodiscard]] bool enabled() const { return m_options.enabled; }
    [[nodiscard]] const transmt_options& options() const { return m_options; }
    [[nodiscard]] bool arithmetic_is_parikh() const { return m_arithmetic_is_parikh; }
    [[nodiscard]] const transmt_producer_progress& progress(
        transmt_producer producer) const {
        return m_producer_progress[static_cast<std::size_t>(producer)];
    }
    void mark_attempted(transmt_producer producer);
    void mark_produced(transmt_producer producer);
    void mark_consumed(transmt_producer producer);
    [[nodiscard]] unsigned observed_replace_all_terms() const { return m_observed_replace_all_terms; }
    [[nodiscard]] unsigned generated_lemmas() const { return m_generated_lemmas; }
    [[nodiscard]] unsigned local_presence_lemmas() const { return m_local_presence_lemmas; }
    [[nodiscard]] unsigned output_absence_lemmas() const { return m_output_absence_lemmas; }
    [[nodiscard]] unsigned delete_count_lemmas() const { return m_delete_count_lemmas; }
    [[nodiscard]] unsigned pcp_parikh_conflicts() const { return m_pcp_parikh_conflicts; }
    [[nodiscard]] unsigned pcp_kgram_abstractions() const { return m_pcp_kgram_abstractions; }
    [[nodiscard]] unsigned split_candidates() const { return m_split_candidates; }
    [[nodiscard]] unsigned transducer_candidates() const { return m_transducer_candidates; }
    [[nodiscard]] unsigned transducer_equalities() const { return m_transducer_equalities; }
    [[nodiscard]] unsigned local_length_lemmas() const { return m_local_length_lemmas; }
    [[nodiscard]] unsigned non_chain_free_routes() const { return m_non_chain_free_routes; }
    [[nodiscard]] unsigned unhandled_non_chain_free_routes() const { return m_unhandled_non_chain_free_routes; }
    [[nodiscard]] unsigned transducer_conversion_routes() const { return m_transducer_conversion_routes; }
    [[nodiscard]] unsigned unhandled_transducer_conversion_routes() const { return m_unhandled_transducer_conversion_routes; }

    void push_scope();
    void pop_scope(unsigned num_scopes);
    void reset();

    /**
     * Observe a relevant term after the built-in Noodler handler processed it.
     * The raw pointer is borrowed for this call. Persistent state must retain
     * ASTs using app_ref/expr_ref and participate in push/pop/reset.
     */
    void on_relevant_term(app* term);

    /** Generate under-approximation candidates for independent SAT validation. */
    void generate_split_candidates(expr* asserted, expr_ref_vector& candidates);

    /** Generate short source-word candidates for transducer counterexamples. */
    void generate_transducer_candidates(expr* asserted, expr_ref_vector& candidates);

    /** Prove equal outputs of equivalent single-character replacement paths. */
    void generate_transducer_equalities(expr* asserted, expr_ref_vector& equalities);

    /**
     * Build necessary constraints for a bounded literal-replacement PCP.
     *
     * Parikh-infeasible shapes produce direct guarded conflicts. Otherwise,
     * the two k-gram vectors have matching indices: each arithmetic
     * abstraction is paired with the negation of its exact matched premises.
     */
    bool generate_pcp_constraints(
        expr* asserted,
        expr_ref_vector& conflicts,
        expr_ref_vector& kgram_abstractions,
        expr_ref_vector& kgram_conflicts);

    /**
     * Propose theory-valid lemmas before decision-procedure routing.
     *
     * Every returned expression must be a quantifier-free Boolean formula
     * entailed by the original input and use only terms already known to the
     * theory. A branch-local lemma must include an adequate guard. The owning
     * theory filters invalid/duplicate/trivial lemmas and restarts final_check
     * after any genuinely new lemma, so this method must not interact with
     * smt::context directly. Deduplication is by exact AST identity; future
     * implementations must normalize output and emit consequences
     * deterministically to avoid equivalent-lemma restart loops.
     */
    void before_formula_decision_procedure(
        const final_check_view& view,
        expr_ref_vector& lemmas);

    /**
     * Handle the exact point where Noodler would reject a transducer cycle.
     * Returning true means that the extension proposed at least one lemma;
     * the owning theory still validates/deduplicates it before restarting.
     * Returning false preserves Noodler's conservative unknown result.
     */
    bool handle_non_chain_free_transducers(const final_check_view& view, expr_ref_vector& lemmas);

    /** Route a transducer solution whose integer/real conversion needs ordered Parikh data. */
    bool handle_transducer_conversion(const final_check_view& view, expr_ref_vector& lemmas);
};

}

#endif
