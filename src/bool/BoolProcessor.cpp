/**
 * @file BoolProcessor.cpp
 * @brief BoolProcessor implementation
 */

#include "bool/BoolProcessor.h"
#include "Context.h"
#include "utils/Logger.h"
#include "dag.h"
#include "kind.h"
#include <algorithm>

namespace REGSplit {

BoolProcessor::BoolProcessor(Context &ctx) : ctx_(ctx) {}

// Helper to check if node is boolean operator
bool isBoolKind(SMTParser::NODE_KIND k) {
  using namespace SMTParser;
  return k == NODE_KIND::NT_AND || k == NODE_KIND::NT_OR ||
         k == NODE_KIND::NT_NOT || k == NODE_KIND::NT_IMPLIES;
}

// Convert a single formula into a set of clauses (CNF)
void BoolProcessor::convertToCNF(NodeRef node,
                                 std::vector<Clause> &out_clauses) {
  using namespace SMTParser;
  if (!node)
    return;

  NODE_KIND kind = node->getKind();

  // 1. Handle True/False constants
  if (kind == NODE_KIND::NT_CONST_TRUE) {
    // True assertion: adds no constraints
    return;
  }
  if (kind == NODE_KIND::NT_CONST_FALSE) {
    // Assert False: Unsatisfiable. Add empty clause
    Clause fail_clause;
    out_clauses.push_back(fail_clause);
    return;
  }

  // 2. Handle NOT
  if (kind == NODE_KIND::NT_NOT) {
    auto child = node->getChildren()[0];
    NODE_KIND ck = child->getKind();

    // Double negation: NOT (NOT A) -> A
    if (ck == NODE_KIND::NT_NOT) {
      convertToCNF(child->getChildren()[0], out_clauses);
      return;
    }

    // De Morgan: NOT (A AND B) -> (NOT A) OR (NOT B)
    if (ck == NODE_KIND::NT_AND) {
      std::vector<NodeRef> neg_children;
      for (auto &c : child->getChildren()) {
        // Create NOT node for each child
        auto neg_child = std::make_shared<DAGNode>(
            c->getSort(), NODE_KIND::NT_NOT, "not", std::vector<NodeRef>{c});
        neg_children.push_back(neg_child);
      }
      // Create OR of negated children
      auto or_node = std::make_shared<DAGNode>(
          child->getSort(), NODE_KIND::NT_OR, "or", neg_children);
      convertToCNF(or_node, out_clauses);
      return;
    }

    // De Morgan: NOT (A OR B) -> (NOT A) AND (NOT B)
    if (ck == NODE_KIND::NT_OR) {
      for (auto &c : child->getChildren()) {
        // Create NOT node for each child and process separately
        auto neg_child = std::make_shared<DAGNode>(
            c->getSort(), NODE_KIND::NT_NOT, "not", std::vector<NodeRef>{c});
        convertToCNF(neg_child, out_clauses);
      }
      return;
    }

    // NOT (A IMPLIES B) -> NOT ((NOT A) OR B) -> A AND (NOT B)
    if (ck == NODE_KIND::NT_IMPLIES) {
      // (A => B) is (not A or B)
      // not (A => B) is not (not A or B) is (A and not B)
      auto a = child->getChildren()[0];
      auto b = child->getChildren()[1];
      convertToCNF(a, out_clauses); // A
      auto not_b = std::make_shared<DAGNode>(b->getSort(), NODE_KIND::NT_NOT,
                                             "not", std::vector<NodeRef>{b});
      convertToCNF(not_b, out_clauses); // NOT B
      return;
    }
  }

  // 3. Handle IMPLIES: (A => B) -> (NOT A) OR B
  if (kind == NODE_KIND::NT_IMPLIES) {
    auto a = node->getChildren()[0];
    auto b = node->getChildren()[1];

    // Create NOT A
    auto not_a = std::make_shared<DAGNode>(a->getSort(), NODE_KIND::NT_NOT,
                                           "not", std::vector<NodeRef>{a});
    // Create (NOT A) OR B
    auto or_node =
        std::make_shared<DAGNode>(node->getSort(), NODE_KIND::NT_OR, "or",
                                  std::vector<NodeRef>{not_a, b});
    convertToCNF(or_node, out_clauses);
    return;
  }

  // 4. Handle AND (Split into multiple clauses)
  if (kind == NODE_KIND::NT_AND) {
    for (auto &child : node->getChildren()) {
      convertToCNF(child, out_clauses);
    }
    return;
  }

  // 5. Handle OR (A single clause IF all children are literals)
  if (kind == NODE_KIND::NT_OR) {
    Clause c;
    bool all_literals = true;

    for (auto &child : node->getChildren()) {
      // Check if child is literal-convertible (atom or NOT atom)
      NODE_KIND ck = child->getKind();
      if (ck == NODE_KIND::NT_NOT) {
        // NOT atom is allowed
        auto grandchild = child->getChildren()[0];
        if (ctx_.info().isBooleanStruct(grandchild)) {
          all_literals = false;
          break;
        }
      } else if (ctx_.info().isBooleanStruct(child)) {
        // Nested boolean structure
        all_literals = false;
        break;
      }
    }

    if (all_literals) {
      for (auto &child : node->getChildren()) {
        // Extract literal
        if (child->getKind() == NODE_KIND::NT_NOT) {
          LitId id = ctx_.info().getOrRegisterAtom(child->getChildren()[0]);
          c.push_back(-id);
        } else {
          LitId id = ctx_.info().getOrRegisterAtom(child);
          c.push_back(id);
        }
      }
      out_clauses.push_back(c);
      return;
    } else {
      // Complex OR - would need distribution or Tseitin
      // For now, treat as warning and fall through
      LOG_WARN(
          "Complex OR structure encountered, may not fully convert to CNF");
    }
  }

  // Fallback: Treat as Unit Clause (Atom)
  Clause unit;

  // Handle negated atom case
  if (kind == NODE_KIND::NT_NOT) {
    LitId id = ctx_.info().getOrRegisterAtom(node->getChildren()[0]);
    unit.push_back(-id);
  } else {
    LitId id = ctx_.info().getOrRegisterAtom(node);
    unit.push_back(id);
  }
  out_clauses.push_back(unit);
}

void BoolProcessor::process(const std::vector<NodeRef> &formulas) {
  LOG_INFO("Processing ", formulas.size(), " assertions...");
  clauses_.clear();
  assignment_.clear();

  for (const auto &f : formulas) {
    convertToCNF(f, clauses_);
  }
  LOG_INFO("Generated ", clauses_.size(), " CNF clauses");

  // Apply simplification
  simplify();
  LOG_INFO("After simplification: ", clauses_.size(), " clauses");

  // Initial Unit Propagation
  propagate();
}

void BoolProcessor::addLemma(NodeRef lemma) {
  if (!lemma)
    return;

  ctx_.info().addLemma(lemma, "bool-lemma");

  // Incremental CNF update: only convert the new lemma
  std::vector<Clause> new_clauses;
  convertToCNF(lemma, new_clauses);

  LOG_DEBUG("Lemma generated ", new_clauses.size(), " new clauses");

  // Add new clauses to existing set
  clauses_.insert(clauses_.end(), new_clauses.begin(), new_clauses.end());

  // Apply simplification only if we have significant new clauses
  if (new_clauses.size() > 0) {
    simplify();
  }

  // Propagate with new clauses
  propagate();
}

bool BoolProcessor::propagate() {
  bool changed = true;
  while (changed) {
    changed = false;

    for (const auto &c : clauses_) {
      // 1. Empty clause = UNSAT
      if (c.empty()) {
        LOG_INFO("Empty clause detected - UNSAT!");
        return false;
      }

      // 2. Check for tautology: A or ~A (skip this clause)
      std::unordered_set<LitId> clause_vars;
      bool is_tautology = false;
      for (LitId lit : c) {
        LitId var = std::abs(lit);
        if (clause_vars.count(var)) {
          // Found both +var and -var in same clause
          is_tautology = true;
          LOG_DEBUG(
              "Tautology detected in clause (A or ~A) - always satisfied");
          break;
        }
        clause_vars.insert(var);
      }
      if (is_tautology)
        continue; // Skip tautology clauses

      // 3. Check satisfied and count unknowns
      bool clause_sat = false;
      int unknown_count = 0;
      LitId last_unknown = 0;

      for (LitId lit : c) {
        LitId var = std::abs(lit);
        bool is_pos = (lit > 0);

        auto it = assignment_.find(var);
        if (it != assignment_.end()) {
          bool val = it->second;
          if (val == is_pos) {
            clause_sat = true;
            break;
          }
        } else {
          unknown_count++;
          last_unknown = lit;
        }
      }

      if (clause_sat)
        continue;

      // 4. Unit Clause: propagate
      if (unknown_count == 1) {
        LitId var = std::abs(last_unknown);
        bool val = (last_unknown > 0);

        // Check for conflict before assigning
        auto existing = assignment_.find(var);
        if (existing != assignment_.end() && existing->second != val) {
          LOG_INFO("Conflict detected: variable ", var,
                   " assigned both True and False!");
          return false;
        }

        assignment_[var] = val;
        changed = true;
        LOG_DEBUG("Propagated unit: ", last_unknown);
      }

      // 5. All literals false = conflict
      if (unknown_count == 0 && !clause_sat) {
        LOG_INFO("Conflict: all literals in clause are false!");
        return false;
      }
    }
  }
  return true;
}

size_t BoolProcessor::removeTautologies() {
  size_t removed = 0;
  auto it = clauses_.begin();

  while (it != clauses_.end()) {
    const Clause &c = *it;

    // Check if clause contains both A and ~A
    std::unordered_set<LitId> vars;
    bool is_tautology = false;

    for (LitId lit : c) {
      LitId var = std::abs(lit);
      if (vars.count(var)) {
        // Found both polarities
        is_tautology = true;
        break;
      }
      vars.insert(var);
    }

    if (is_tautology) {
      LOG_DEBUG("Removing tautology clause");
      it = clauses_.erase(it);
      removed++;
    } else {
      ++it;
    }
  }

  if (removed > 0) {
    LOG_INFO("Removed ", removed, " tautology clauses");
  }
  return removed;
}

size_t BoolProcessor::removeSubsumed() {
  size_t removed = 0;

  // For each pair of clauses, check subsumption
  // Clause A subsumes clause B if A is subset of B
  // We can remove B in that case

  for (size_t i = 0; i < clauses_.size(); i++) {
    if (clauses_[i].empty())
      continue; // Skip already marked

    std::unordered_set<LitId> clause_i_set(clauses_[i].begin(),
                                           clauses_[i].end());

    for (size_t j = i + 1; j < clauses_.size(); j++) {
      if (clauses_[j].empty())
        continue;

      // Check if clauses_[i] ⊆ clauses_[j]
      bool i_subsumes_j = true;
      for (LitId lit : clauses_[i]) {
        if (std::find(clauses_[j].begin(), clauses_[j].end(), lit) ==
            clauses_[j].end()) {
          i_subsumes_j = false;
          break;
        }
      }

      if (i_subsumes_j) {
        LOG_DEBUG("Clause ", i, " subsumes clause ", j);
        clauses_[j].clear(); // Mark for removal
        removed++;
        continue;
      }

      // Check if clauses_[j] ⊆ clauses_[i]
      bool j_subsumes_i = true;
      for (LitId lit : clauses_[j]) {
        if (clause_i_set.find(lit) == clause_i_set.end()) {
          j_subsumes_i = false;
          break;
        }
      }

      if (j_subsumes_i) {
        LOG_DEBUG("Clause ", j, " subsumes clause ", i);
        clauses_[i].clear(); // Mark for removal
        removed++;
        break; // clause_i is removed, move to next i
      }
    }
  }

  // Remove empty clauses (marked for removal)
  clauses_.erase(std::remove_if(clauses_.begin(), clauses_.end(),
                                [](const Clause &c) { return c.empty(); }),
                 clauses_.end());

  if (removed > 0) {
    LOG_INFO("Removed ", removed, " subsumed clauses");
  }
  return removed;
}

bool BoolProcessor::simplify() {
  LOG_DEBUG("Running simplification strategies...");

  size_t taut_removed = removeTautologies();
  size_t subs_removed = removeSubsumed();

  return (taut_removed + subs_removed) > 0;
}

NodeRef BoolProcessor::rebuildFormula() {
  using namespace SMTParser;

  if (clauses_.empty()) {
    // No clauses = formula is trivially satisfied
    return std::make_shared<DAGNode>("true");
  }

  // Build a list of clause nodes
  std::vector<NodeRef> clause_nodes;

  for (const Clause &c : clauses_) {
    if (c.empty()) {
      // Empty clause = UNSAT
      return std::make_shared<DAGNode>("false");
    }

    if (c.size() == 1) {
      // Unit clause: just the literal (possibly negated atom)
      LitId lit = c[0];
      LitId var = std::abs(lit);
      NodeRef atom = ctx_.info().getAtom(var);

      if (!atom) {
        LOG_WARN("Atom ", var, " not found in InfoManager during rebuild");
        continue;
      }

      if (lit > 0) {
        clause_nodes.push_back(atom);
      } else {
        // Create NOT node
        auto not_node =
            std::make_shared<DAGNode>(atom->getSort(), NODE_KIND::NT_NOT, "not",
                                      std::vector<NodeRef>{atom});
        clause_nodes.push_back(not_node);
      }
    } else {
      // Multi-literal clause: create OR
      std::vector<NodeRef> literals;
      for (LitId lit : c) {
        LitId var = std::abs(lit);
        NodeRef atom = ctx_.info().getAtom(var);

        if (!atom) {
          LOG_WARN("Atom ", var, " not found during rebuild");
          continue;
        }

        if (lit > 0) {
          literals.push_back(atom);
        } else {
          auto not_node =
              std::make_shared<DAGNode>(atom->getSort(), NODE_KIND::NT_NOT,
                                        "not", std::vector<NodeRef>{atom});
          literals.push_back(not_node);
        }
      }

      if (literals.size() == 1) {
        clause_nodes.push_back(literals[0]);
      } else if (literals.size() > 1) {
        // Get sort from first literal for the OR node
        auto or_node = std::make_shared<DAGNode>(
            literals[0]->getSort(), NODE_KIND::NT_OR, "or", literals);
        clause_nodes.push_back(or_node);
      }
    }
  }

  if (clause_nodes.empty()) {
    return std::make_shared<DAGNode>("true");
  }

  if (clause_nodes.size() == 1) {
    return clause_nodes[0];
  }

  // Create AND of all clauses
  auto and_node = std::make_shared<DAGNode>(
      clause_nodes[0]->getSort(), NODE_KIND::NT_AND, "and", clause_nodes);

  return and_node;
}

void BoolProcessor::syncToParser() {
  LOG_INFO("Synchronizing simplified formula back to Parser...");

  NodeRef rebuilt = rebuildFormula();

  // Access parser through InfoManager
  auto &parser = ctx_.info().getParser();

  // Clear existing assertions and replace with rebuilt formula
  parser.assertions.clear();
  parser.assertions.push_back(rebuilt);

  LOG_INFO("Parser synchronized with ", parser.assertions.size(),
           " assertion(s)");
}

std::unordered_map<LitId, BoolProcessor::AtomStatus>
BoolProcessor::getAtomStatusMap() const {
  std::unordered_map<LitId, AtomStatus> result;

  // Collect all atoms that appear in current clauses
  std::unordered_set<LitId> active_atoms;
  for (const Clause &c : clauses_) {
    for (LitId lit : c) {
      LitId var = std::abs(lit);
      active_atoms.insert(var);
    }
  }

  // Determine status for each active atom
  for (LitId var : active_atoms) {
    auto it = assignment_.find(var);
    if (it != assignment_.end()) {
      result[var] = it->second ? AtomStatus::TRUE : AtomStatus::FALSE;
    } else {
      result[var] = AtomStatus::UNKNOWN;
    }
  }

  // Also include atoms that have been assigned but may not be in clauses
  // (e.g., atoms that were propagated and their clauses removed)
  for (const auto &[var, val] : assignment_) {
    if (result.find(var) == result.end()) {
      result[var] = val ? AtomStatus::TRUE : AtomStatus::FALSE;
    }
  }

  LOG_DEBUG(
      "Atom status map: ", result.size(), " atoms (",
      std::count_if(result.begin(), result.end(),
                    [](const auto &p) { return p.second == AtomStatus::TRUE; }),
      " TRUE, ",
      std::count_if(
          result.begin(), result.end(),
          [](const auto &p) { return p.second == AtomStatus::FALSE; }),
      " FALSE, ",
      std::count_if(
          result.begin(), result.end(),
          [](const auto &p) { return p.second == AtomStatus::UNKNOWN; }),
      " UNKNOWN)");

  return result;
}

SatResult BoolProcessor::getValue(NodeRef node) const {
  if (!node)
    return SatResult::UNKNOWN;

  // Query InfoManager for this atom's ID
  LitId id = const_cast<InfoManager &>(ctx_.info()).getOrRegisterAtom(node);
  if (id == 0)
    return SatResult::UNKNOWN;

  auto assign_it = assignment_.find(id);
  if (assign_it != assignment_.end()) {
    return assign_it->second ? SatResult::SAT : SatResult::UNSAT;
  }

  return SatResult::UNKNOWN;
}

void BoolProcessor::printStatus() const {
  LOG_INFO("BoolProcessor status: ", clauses_.size(), " clauses, ",
           assignment_.size(), " assigned vars");
}

} // namespace REGSplit
