"""
Boolean processor for REG-Split.

Handles CNF conversion, unit propagation, and clause simplification.
"""
from .data_structures import ExpressionTree


class BoolProcessor:
    """Processor for boolean formula simplification."""
    
    def __init__(self, info):
        self.info_manager = info
        self.var_map = {}
        self.unit_clauses = []
        self.cnf_clauses = [[1]]
        self.original_clauses = []
        self.is_sat = 'UNKNOWN'

    def read_clause(self, clause):
        if not clause.expr_tree:
            return
        bool_structure = self._extract_bool_structure(clause.expr_tree)
        if bool_structure:
            self._update_unit_clauses()
            simplified_structure = self._simplify_with_units(bool_structure)
            clause_clauses = self._formula_to_clauses(self._convert_to_cnf(simplified_structure))
            for clu in clause_clauses:
                self.cnf_clauses.append(clu)
                self.original_clauses.append(clu)
                if len(clu) == 1 and [clu[0]] not in self.unit_clauses:
                    self.unit_clauses.append([clu[0]])

    def read_lemma(self, lemma):
        if not lemma.expr_tree:
            return
        bool_structure = self._extract_bool_structure(lemma.expr_tree)
        if bool_structure:
            self._update_unit_clauses()
            simplified_structure = self._simplify_with_units(bool_structure)
            cnf_formula = self._convert_to_cnf(simplified_structure)
            lemma_clauses = self._formula_to_clauses(cnf_formula)
            for clu in lemma_clauses:
                self.cnf_clauses.append(clu)
                if len(clu) == 1 and [clu[0]] not in self.unit_clauses:
                    self.unit_clauses.append([clu[0]])

    def _update_unit_clauses(self):
        for clause in self.cnf_clauses + self.original_clauses:
            if len(clause) == 1 and [clause[0]] not in self.unit_clauses:
                self.unit_clauses.append([clause[0]])

    def _simplify_with_units(self, formula):
        if not self.unit_clauses or formula is None:
            return formula
        if not isinstance(formula, list):
            lit_val = self._map_var(formula)
            for unit in self.unit_clauses:
                if unit[0] == lit_val:
                    return 'true'
                if unit[0] == -lit_val:
                    return 'false'
            return formula
        if len(formula) <= 1:
            return formula
        op = formula[0]
        if op == 'not':
            if len(formula) < 2:
                return None
            inner = self._simplify_with_units(formula[1])
            if inner == 'true':
                return 'false'
            if inner == 'false':
                return 'true'
            return ['not', inner]
        simplified_terms = [op]
        for term in formula[1:]:
            simplified = self._simplify_with_units(term)
            if simplified == 'true' and op == 'or':
                return 'true'
            if simplified == 'false' and op == 'and':
                return 'false'
            if simplified != 'false' and op == 'or':
                simplified_terms.append(simplified)
            if simplified != 'true' and op == 'and':
                simplified_terms.append(simplified)
        if len(simplified_terms) == 1:
            return 'false' if op == 'or' else 'true'
        if len(simplified_terms) == 2:
            return simplified_terms[1]
        return simplified_terms

    def _extract_bool_structure(self, expr_tree):
        if not expr_tree:
            return None
        if expr_tree.op == 'leaf':
            if not expr_tree.elements:
                return None
            lit_index = expr_tree.elements[0]
            return lit_index
        elif expr_tree.op == 'not':
            if not expr_tree.elements:
                return None
            inner = self._extract_bool_structure(expr_tree.elements[0])
            if inner is None:
                return None
            if isinstance(inner, list) and len(inner) > 1 and inner[0] == 'not':
                return inner[1]
            return ['not', inner]
        else:
            op = expr_tree.op
            result = [op]
            for element in expr_tree.elements:
                inner = self._extract_bool_structure(element)
                if inner is None:
                    continue
                if isinstance(inner, list) and len(inner) > 1 and inner[0] == op:
                    result.extend(inner[1:])
                else:
                    result.append(inner)
            return result if len(result) > 1 else None

    def _expr_to_cnf(self, expr):
        simplified_expr = self._simplify_with_units(expr)
        cnf_formula = self._convert_to_cnf(simplified_expr)
        clauses = self._formula_to_clauses(cnf_formula)
        return clauses

    def _convert_to_cnf(self, formula):
        if not hasattr(self, '_cnf_cache'):
            self._cnf_cache = {}
        if formula is None:
            return None
        if not isinstance(formula, list):
            return formula
        if len(formula) <= 1:
            return formula
        formula_key = str(formula) if isinstance(formula, list) else formula
        if formula_key in self._cnf_cache:
            return self._cnf_cache[formula_key]
        op = formula[0]
        formula = self._pre_simplify_formula(formula)
        formula_key = str(formula) if isinstance(formula, list) else formula
        if formula_key in self._cnf_cache:
            return self._cnf_cache[formula_key]
        if not isinstance(formula, list):
            self._cnf_cache[formula_key] = formula
            return formula
        op = formula[0]
        if op == 'not':
            if len(formula) < 2:
                result = None
            elif not isinstance(formula[1], list):
                result = formula
            else:
                inner_op = formula[1][0]
                inner_args = formula[1][1:]
                if inner_op == 'not':
                    if len(inner_args) == 1:
                        result = self._convert_to_cnf(inner_args[0])
                    else:
                        result = None
                elif inner_op == 'and':
                    or_terms = ['or']
                    for term in inner_args:
                        or_terms.append(['not', term])
                    result = self._convert_to_cnf(or_terms)
                elif inner_op == 'or':
                    and_terms = ['and']
                    for term in inner_args:
                        and_terms.append(['not', term])
                    result = self._convert_to_cnf(and_terms)
                else:
                    result = formula
            self._cnf_cache[formula_key] = result
            return result
        processed_terms = [op]
        for term in formula[1:]:
            processed = self._convert_to_cnf(term)
            if processed is not None:
                processed_terms.append(processed)
        if len(processed_terms) <= 1:
            self._cnf_cache[formula_key] = None
            return None
        if op == 'or':
            and_indices = []
            for i, term in enumerate(processed_terms[1:], 1):
                if isinstance(term, list) and len(term) > 1 and term[0] == 'and':
                    and_indices.append(i)
            if and_indices:
                first_and_idx = and_indices[0]
                and_terms = processed_terms[first_and_idx][1:]
                other_terms = processed_terms[1:first_and_idx] + processed_terms[first_and_idx+1:]
                result = ['and']
                for and_term in and_terms:
                    new_or = ['or', and_term] + other_terms
                    cnf_or = self._convert_to_cnf(new_or)
                    if cnf_or is not None:
                        if isinstance(cnf_or, list) and len(cnf_or) > 1 and cnf_or[0] == 'and':
                            result.extend(cnf_or[1:])
                        else:
                            result.append(cnf_or)
                result = result if len(result) > 1 else (result[1] if len(result) == 2 else None)
                self._cnf_cache[formula_key] = result
                return result
        if op in ['and', 'or']:
            flattened = [op]
            for term in processed_terms[1:]:
                if isinstance(term, list) and len(term) > 1 and term[0] == op:
                    flattened.extend(term[1:])
                else:
                    flattened.append(term)
            self._cnf_cache[formula_key] = flattened
            return flattened
        self._cnf_cache[formula_key] = processed_terms
        return processed_terms

    def _pre_simplify_formula(self, formula):
        if not isinstance(formula, list) or len(formula) <= 1:
            return formula
        op = formula[0]
        if op == 'not' and len(formula) > 1 and isinstance(formula[1], list) and len(formula[1]) > 1 and formula[1][0] == 'not':
            return formula[1][1]
        if op in ['and', 'or']:
            result = [op]
            seen = set()
            for term in formula[1:]:
                simplified = self._pre_simplify_formula(term)
                if simplified == 'true' and op == 'and':
                    continue
                if simplified == 'false' and op == 'or':
                    continue
                if simplified == 'false' and op == 'and':
                    return 'false'
                if simplified == 'true' and op == 'or':
                    return 'true'
                if isinstance(simplified, list) and len(simplified) > 1 and simplified[0] == op:
                    for subterm in simplified[1:]:
                        term_key = str(subterm)
                        if term_key not in seen:
                            seen.add(term_key)
                            result.append(subterm)
                else:
                    term_key = str(simplified)
                    if term_key not in seen:
                        seen.add(term_key)
                        result.append(simplified)
            if len(result) == 1:
                return 'true' if op == 'and' else 'false'
            if len(result) == 2:
                return result[1]
            return result
        result = [op]
        for term in formula[1:]:
            result.append(self._pre_simplify_formula(term))
        return result

    def _formula_to_clauses(self, formula):
        if formula is None:
            return []
        if not isinstance(formula, list):
            var_id = self._map_var(formula)
            return [[var_id]]
        if len(formula) <= 1:
            return []
        op = formula[0]
        if op == 'and':
            result = []
            for sub_f in formula[1:]:
                sub_clauses = self._formula_to_clauses(sub_f)
                result.extend(sub_clauses)
            return result
        elif op == 'or':
            clause = []
            is_valid = True
            for sub_f in formula[1:]:
                if not isinstance(sub_f, list):
                    clause.append(self._map_var(sub_f))
                elif isinstance(sub_f, list) and len(sub_f) > 1 and sub_f[0] == 'not':
                    if not isinstance(sub_f[1], list):
                        var_id = self._map_var(sub_f[1])
                        clause.append(-var_id)
                    else:
                        is_valid = False
                        break
                else:
                    is_valid = False
                    break
            if is_valid and clause:
                return [clause]
            return []
        elif op == 'not':
            if len(formula) < 2:
                return []
            if not isinstance(formula[1], list):
                var_id = self._map_var(formula[1])
                return [[-var_id]]
            return []
        return []

    def _map_var(self, var):
        if var is None:
            return 1
        if isinstance(var, int):
            lit_id = var
            if lit_id == 0:
                return -1
            else:
                return lit_id
        if var == 'true':
            return 1
        elif var == 'false':
            return -1
        if isinstance(var, str) and var.startswith('-'):
            inner_var = var[1:]
            multiplier = -1
        else:
            inner_var = var
            multiplier = 1
        if inner_var not in self.var_map:
            try:
                var_id = int(inner_var)
            except ValueError:
                var_id = len(self.var_map) + 2
            self.var_map[inner_var] = var_id
        return multiplier * self.var_map[inner_var]

    def unit_propagation(self):
        if not self.cnf_clauses:
            return False
        unit_stack = []
        unit_values = {}
        for clause in self.cnf_clauses:
            if len(clause) == 1:
                unit_stack.append(clause[0])
        if not unit_stack:
            return False
        while unit_stack:
            lit = unit_stack.pop(0)
            self.unit_clauses.append([lit])
            var = abs(lit)
            value = lit > 0
            if var in unit_values:
                if unit_values[var] != value:
                    self.cnf_clauses = []
                    self.is_sat = 'UNSAT'
                    return True
                continue
            unit_values[var] = value
            i = 0
            while i < len(self.cnf_clauses):
                clause = self.cnf_clauses[i]
                is_satisfied = False
                new_clause = []
                for clause_lit in clause:
                    clause_var = abs(clause_lit)
                    if clause_var in unit_values:
                        if (clause_lit > 0 and unit_values[clause_var]) or (clause_lit < 0 and not unit_values[clause_var]):
                            is_satisfied = True
                            break
                    else:
                        new_clause.append(clause_lit)
                if is_satisfied:
                    self.cnf_clauses.pop(i)
                    continue
                if len(new_clause) == 0:
                    self.cnf_clauses = []
                    self.is_sat = 'UNSAT'
                    return True
                if len(new_clause) == 1 and new_clause[0] not in unit_stack:
                    unit_lit = new_clause[0]
                    unit_var = abs(unit_lit)
                    if unit_var not in unit_values:
                        unit_stack.append(unit_lit)
                self.cnf_clauses[i] = new_clause
                i += 1
        return True

    def remove_tautologies(self):
        if not self.cnf_clauses:
            return False
        changed = False
        i = 0
        while i < len(self.cnf_clauses):
            clause = self.cnf_clauses[i]
            seen = set()
            for lit in clause:
                if -lit in seen:
                    self.cnf_clauses.pop(i)
                    changed = True
                    break
                seen.add(lit)
            else:
                i += 1
        return changed

    def remove_subsumed_clauses(self):
        if not self.cnf_clauses:
            return False
        changed = False
        i = 0
        while i < len(self.cnf_clauses):
            clause_i = set(self.cnf_clauses[i])
            j = 0
            changed_flag = False
            while j < len(self.cnf_clauses):
                if i != j:
                    clause_j = set(self.cnf_clauses[j])
                    if clause_j.issubset(clause_i):
                        self.cnf_clauses.pop(i)
                        changed = True
                        changed_flag = True
                        break
                j += 1
            if not changed_flag:
                i += 1
        return changed

    def simplify_lemmas(self):
        if not self.cnf_clauses:
            return self.is_sat
        self.cnf_clauses = list(set(tuple(sorted(set(clause))) for clause in self.cnf_clauses))
        while True:
            changed = False
            if self.unit_propagation():
                changed = True
            if self.remove_tautologies():
                changed = True
            if self.remove_subsumed_clauses():
                changed = True
            if not changed:
                break
        self.cnf_clauses = list(set(tuple(sorted(clause)) for clause in self.cnf_clauses))
        return self.is_sat
    
    def get_pure_lits(self):
        if not self.cnf_clauses and not self.unit_clauses:
            return []
        pos_lits = set()
        neg_lits = set()
        for clause in self.cnf_clauses:
            for lit in clause:
                if lit > 0:
                    pos_lits.add(lit)
                else:
                    neg_lits.add(-lit)
        for unit_clause in self.unit_clauses:
            for lit in unit_clause:
                if lit > 0:
                    pos_lits.add(lit)
                else:
                    neg_lits.add(-lit)
        pure_pos = [lit for lit in pos_lits if lit not in neg_lits]
        pure_neg = [-lit for lit in neg_lits if lit not in pos_lits]
        return sorted(pure_neg + pure_pos)

    def get_simplified_lemmas(self):
        if self.is_sat == 'UNSAT':
            return [(ExpressionTree.LEAF(0), "bool")]
        result = []
        unit_set = set(tuple(clause) for clause in self.unit_clauses)
        cnf_set = set(tuple(clause) for clause in self.cnf_clauses)
        original_set = set(tuple(clause) for clause in self.original_clauses)
        clauses = list(unit_set.union(cnf_set) - original_set)
        for clause in clauses:
            if len(clause) == 1:
                lit = clause[0]
                if lit == 1:
                    continue
                var = abs(lit)
                if lit > 0:
                    result.append((ExpressionTree.LEAF(var), "rewrite"))
                else:
                    result.append((ExpressionTree.NOT(ExpressionTree.LEAF(var)), "rewrite"))
            else:
                or_elements = []
                for lit in clause:
                    var = abs(lit)
                    if lit > 0:
                        or_elements.append(ExpressionTree.LEAF(var))
                    else:
                        or_elements.append(ExpressionTree.NOT(ExpressionTree.LEAF(var)))
                if or_elements:
                    result.append((ExpressionTree.OR(or_elements), 'rewrite'))
        return result
    
    def reset(self):
        self.var_map = {}
        self.lit_to_var = {}
        self.cnf_clauses = [[1]]
