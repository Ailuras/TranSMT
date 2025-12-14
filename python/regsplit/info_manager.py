"""
Information manager for REG-Split.

Manages SMT file parsing, variable tracking, clause/lemma/literal storage.
"""
import logging
from .parser import Parser
from .data_structures import SMTVar, SMTClause, SMTLemma, SMTLit, ExpressionTree
from .rewrite_processor import RewriteProcessor


class InfoManager:
    """Manages information about SMT formulas during processing."""
    
    def __init__(self, no_expand_union=False):
        self.preamble = []
        self.postamble = []
        self.var_counter = 0
        self.vars = []
        self.var_map = {}
        self.clause_counter = 0
        self.clauses = []
        self.tmp_var_counter = 0
        self.tmp_vars = []
        self.tmp_var_map = {}
        self.lemma_counter = 0
        self.lemmas = []
        self.literal_counter = 0
        self.literals = []
        self.add_literal(SMTLit('false'))
        self.add_literal(SMTLit('true'))
        self.rewrite_processor = RewriteProcessor(no_expand_union=no_expand_union)

    def _process_declare(self, line):
        expr = Parser.parse_expression(Parser.tokenize(line))
        var = expr[1]
        type_info = expr[3] if expr[0] == 'declare-fun' else expr[2]
        v = SMTVar(var, type_info)
        v.original_line = line
        self.add_var(v)

    def _rename_var(self, expr):
        if not isinstance(expr, list):
            if isinstance(expr, str) and expr in self.var_map:
                index = self.var_map[expr]
                self.vars[index].used = True
                return self.vars[index].name
            return expr
        return [self._rename_var(e) for e in expr]

    def get_var(self, var):
        if var in self.var_map:
            return self.vars[self.var_map[var]]
        if var in self.tmp_var_map:
            return self.tmp_vars[self.tmp_var_map[var]]
        return None

    def _get_expr_tree(self, expr):
        if not expr:
            return None
        if isinstance(expr, str):
            lit = SMTLit(expr)
            lit_find = self.find_literal(lit)
            if lit_find is None:
                lit_index = self.add_literal(lit)
                return ExpressionTree('leaf', [lit_index])
            return ExpressionTree('leaf', [lit_find.index])
        if not isinstance(expr, list):
            return None
        expr_type = Parser.classify_type(expr)
        if expr_type == 'not':
            inner_tree = self._get_expr_tree(expr[1])
            if inner_tree:
                return ExpressionTree('not', [inner_tree])
            return None
        if expr_type in ['and', 'or']:
            elements = []
            for e in expr[1:]:
                subtree = self._get_expr_tree(e)
                if subtree:
                    elements.append(subtree)
            if elements:
                return ExpressionTree(expr_type, elements)
            return None
        lit = SMTLit(expr)
        lit_find = self.find_literal(lit)
        lit_index = lit_find.index if lit_find else self.add_literal(lit)
        return ExpressionTree('leaf', [lit_index])

    def _process_assert(self, line):
        expr = Parser.parse_expression(Parser.tokenize(line))
        expr = self.rewrite_processor.split_string_constants(expr)
        expr = self.rewrite_processor.remove_re_nesting(expr)
        expr = self.rewrite_processor.deploy_union_in_kleene(expr)
        expr = self._rename_var(expr)
        if isinstance(expr, list) and len(expr) > 1 and isinstance(expr[1], list):
            clu_type = Parser.classify_type(expr[1]) if expr[1] else 'default'
        else:
            clu_type = 'default'
        expr_tree = self._get_expr_tree(expr[1])
        if expr_tree:
            expr_tree.set_info_manager(self)
        clause = SMTClause(self.clause_counter, expr_tree, clu_type)
        lits = expr_tree.get_all_leaf_indices()
        for lit_index in lits:
            self.literals[lit_index].add_clause(self.clause_counter)
        clause.original_line = line
        self.add_clause(clause)
        if expr_tree.is_unit():
            lit_index = expr_tree.get_unit_lit()
            lit = self.literals[lit_index]
            lit.unit = 'true' if expr_tree.op == 'leaf' else 'false'

    def process_line(self, line):
        line = line.strip()
        line_type = Parser.classify_line(line)
        if line_type == 'comment':
            self.preamble.append(line)
        elif line_type == 'logic' or line_type == 'info':
            self.preamble.append(line)
        elif line_type == 'check_sat' or line_type == 'exit':
            self.postamble.append(line)
        elif line_type == 'declare':
            self._process_declare(line)
        elif line_type == 'assert':
            self._process_assert(line)
    
    def add_var(self, var):
        var.index = self.var_counter
        self.vars.append(var)
        self.var_counter += 1
        self.var_map[var.var] = var.index
    
    def add_clause(self, clause):
        self.clauses.append(clause)
        self.clause_counter += 1

    def add_lemma(self, lemma):
        lemma.index = self.lemma_counter
        self.lemmas.append(lemma)
        self.lemma_counter += 1
        return lemma.index

    def add_tmp_var(self, var):
        var.index = self.tmp_var_counter
        self.tmp_vars.append(var)
        self.tmp_var_counter += 1
        self.tmp_var_map[var.var] = var.index
        return var.index

    def add_literal(self, lit):
        logging.debug0(f"Add literal({self.literal_counter}): {Parser.to_str(lit.expr)}")
        lit.index = self.literal_counter
        self.literals.append(lit)
        self.literal_counter += 1
        return lit.index

    def find_literal(self, lit):
        for l in self.literals:
            if (not l.origin) and str(lit) == str(l):
                return l
        return None

    def reset_lemmas(self):
        self.lemma_counter = 0
        self.lemmas = []
        for lit in self.literals:
            lit.lemma_indices = []

    def update_info(self):
        self.var_map = {var.name: var.index for var in self.vars}
        for clause in self.clauses:
            if clause.type != 're_in' or not clause.expr_tree:
                continue
            expr = clause.expr_tree.get_expr()
            if not expr or len(expr) < 3 or expr[0] != 'str.in_re':
                continue
            vars_found = self.rewrite_processor.extract_vars(expr[1])
            chars_found = self.rewrite_processor.extract_chars(expr[2])
            for var_name in vars_found:
                var = self.get_var(var_name)
                var.allow = var.allow.intersection(chars_found)
        for lit in self.literals:
            if lit.type != 'bool':
                lit.origin = True
