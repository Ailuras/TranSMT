"""
Lemma generator for REG-Split.

Generates lemmas for string constraints including length, split, and variable lemmas.
"""
import itertools
import logging
from .parser import Parser
from .data_structures import SMTVar, SMTLit, SMTLemma, ExpressionTree
from .regex_processor import RegexProcessor
from .bool_processor import BoolProcessor
from .arithmetic_processor import ArithmeticProcessor


class LemmaGenerator:
    """Generator for SMT lemmas from string constraints."""
    
    def __init__(self, info):
        self.info_manager = info
        self.rewrite_processor = info.rewrite_processor
        self.regex_processor = RegexProcessor(info)
        self.bool_processor = BoolProcessor(info)
        self.arith_processor = ArithmeticProcessor(info)

    def create_literal(self, expr):
        lit = SMTLit(expr)
        logging.debug0(f"Create literal: {Parser.to_str(expr)}")
        lit = self.rewrite_lit(lit)
        logging.debug0(f"Rewrite literal: {Parser.to_str(lit.expr)}")
        lit_find = self.info_manager.find_literal(lit)
        lit_index = lit_find.index if lit_find else self.info_manager.add_literal(lit)
        is_new = lit_find is None
        if lit.type == 'string':
            vars_found = self.regex_processor.get_variables(expr[1])
            for var_name in vars_found:
                var = self.info_manager.get_var(var_name)
                var.add_lit(lit_index)
        return lit_index, is_new

    def create_lemma(self, expr_tree, lemma_type, comment=None):
        if expr_tree:
            expr_tree.set_info_manager(self.info_manager)
        lemma = SMTLemma(expr_tree, lemma_type, comment)
        lemma_index = self.info_manager.add_lemma(lemma)
        lits = expr_tree.get_all_leaf_indices()
        for lit_index in lits:
            self.info_manager.literals[lit_index].add_lemma(lemma_index)
        return lemma_index

    def create_tmp_var(self, var, var_type, allowed_chars):
        tmp_var = SMTVar(var, var_type, name=var)
        tmp_var.allow = allowed_chars
        tmp_var.used = True
        tmp_var_index = self.info_manager.add_tmp_var(tmp_var)
        return tmp_var_index

    def rewrite_lit(self, lit):
        expr = lit.expr
        if lit.type == 'string':
            left_expr, right_expr = expr[1], expr[2]
            vars_found = self.regex_processor.get_variables(left_expr)
            if len(vars_found) == 0:
                val = self.regex_processor.is_str_in_regex(left_expr, right_expr)
                if val is not None:
                    lit.expr = val
                    return lit
            constants = self.regex_processor.get_parikh_image(left_expr)
            allowed_chars = set()
            for var_name in vars_found:
                var = self.info_manager.get_var(var_name)
                allowed_chars.update(var.allow)
            for char, count in constants.items():
                allowed_chars.add(char)
            right_expr_filtered = self.rewrite_processor.remove_tabu_chars(right_expr, allowed_chars)
            right_expr_filtered = self.rewrite_processor.remove_empty_strings(right_expr_filtered)
            right_expr_filtered = self.rewrite_processor.remove_redundant_constants(right_expr_filtered)
            right_expr_filtered = self.rewrite_processor.reorder_union(right_expr_filtered)
            right_expr_filtered = self.rewrite_processor.merge_kleene_star(right_expr_filtered)
            if len(allowed_chars) == 1:
                right_expr_filtered = self.rewrite_processor.rebuild_single_char_expr(right_expr_filtered)
            if right_expr_filtered:
                lit.expr = ['str.in_re', left_expr, right_expr_filtered]
            else:
                lit.expr = 'false'
        elif lit.type == 'arith':
            pass
        return lit

    def rewrite_lemmas(self, clauses, lemmas):
        for clause in clauses:
            self.bool_processor.read_clause(clause)
        for lemma in lemmas:
            self.bool_processor.read_lemma(lemma)
        is_sat = self.bool_processor.simplify_lemmas()
        pure_lits = self.bool_processor.get_pure_lits()
        for lit_index in pure_lits:
            sign = 1 if lit_index > 0 else -1
            lit_index = abs(lit_index)
            lit = self.info_manager.literals[lit_index]
            if lit.type == 'string':
                lit.pure = 'true' if sign == 1 else 'false'
        simplified_lemmas = self.bool_processor.get_simplified_lemmas()
        self.info_manager.reset_lemmas()
        for lemma in simplified_lemmas:
            tree, lemma_type = lemma
            self.create_lemma(tree, lemma_type=lemma_type)
            if tree.is_unit():
                lit_index = tree.get_unit_lit()
                lit = self.info_manager.literals[lit_index]
                lit.unit = 'true' if tree.op == 'leaf' else 'false'
        return is_sat

    def get_lemmas_length(self, lit):
        if lit.type != 'string':
            return
        logging.debug2(f"Processing lit: {Parser.to_str(lit.expr)}")
        length_exprs = self.arith_processor.get_length_expr(lit)
        if length_exprs:
            left_expr = lit.expr[1]
            vars_found = self.regex_processor.get_variables(left_expr)
            constants = self.regex_processor.get_parikh_image(left_expr)
            allowed_chars = set()
            for var_name in vars_found:
                var = self.info_manager.get_var(var_name)
                allowed_chars.update(var.allow)
            for char, count in constants.items():
                allowed_chars.add(char)
            expr_trees = []
            for index in range(len(length_exprs)):
                lit_length_index, is_new = self.create_literal(length_exprs[index])
                expr_trees.append(ExpressionTree.LEAF(lit_length_index))
                if is_new and index == 0 and len(vars_found) == 1 and len(constants) == 0:
                    expr_tree_length = self.get_exptree_length(length_exprs[index])
                    if expr_tree_length:
                        expr_tree_length = ExpressionTree.OR([ExpressionTree.NOT(ExpressionTree.LEAF(lit_length_index)), expr_tree_length])
                        lemma_index = self.create_lemma(expr_tree_length, lemma_type='length')
                        logging.debug3(f"Lemma({lemma_index}): {expr_tree_length.get_comment()}")
            expr_trees = ExpressionTree.AND(expr_trees)
            if len(allowed_chars) == 1:
                expr_tree = ExpressionTree.OR([ExpressionTree.NOT(expr_trees), ExpressionTree.LEAF(lit.index)])
                lemma_index = self.create_lemma(expr_tree, lemma_type='arith')
                logging.debug3(f"Lemma({lemma_index}): {expr_tree.get_comment()}")
            expr_tree = ExpressionTree.OR([ExpressionTree.NOT(ExpressionTree.LEAF(lit.index)), expr_trees])
            lemma_index = self.create_lemma(expr_tree, lemma_type='arith')
            logging.debug3(f"Lemma({lemma_index}): {expr_tree.get_comment()}")

    def get_exptree_length(self, expr):
        logging.debug1(f"Processing expr: {Parser.to_str(expr)}")
        var_name = expr[1][1][1]
        var = self.info_manager.get_var(var_name)
        length = int(expr[1][2])
        if length == 0:
            return None
        op = expr[0]
        allow_expr = ['re.*', ['re.union'] + [['str.to_re', f'"{c}"'] for c in var.allow]]
        char_expr_list = self.regex_processor.get_arrange_chars(var.allow, length)
        expr_list = []
        for char_expr in char_expr_list:
            if op == '>=':
                expr = ['str.in_re', var_name, ['re.++', char_expr, allow_expr]]
                lit_index, is_new = self.create_literal(expr)
                expr_list.append(ExpressionTree.LEAF(lit_index))
            elif op == '=':
                expr = ['str.in_re', var_name, char_expr]
                lit_index, is_new = self.create_literal(expr)
                expr_list.append(ExpressionTree.LEAF(lit_index))
        expr_tree = ExpressionTree.OR(expr_list)
        return expr_tree

    def get_lemmas_split(self, lit):
        if lit.type != 'string':
            return
        logging.debug2(f"Processing clause: {Parser.to_str(lit.expr)}")
        expr_tree = self.get_exptree_split(lit.expr)
        if expr_tree:
            logging.debug2(f"Got expr_tree: {expr_tree.get_comment()}")
            expr_tree_lemma_left = ExpressionTree.OR([ExpressionTree.NOT(ExpressionTree.LEAF(lit.index)), expr_tree])
            expr_tree_lemma_right = ExpressionTree.OR([ExpressionTree.NOT(expr_tree), ExpressionTree.LEAF(lit.index)])
            lemma_index_left = self.create_lemma(expr_tree_lemma_left, lemma_type='split')
            lemma_index_right = self.create_lemma(expr_tree_lemma_right, lemma_type='split')
            logging.debug3(f"Lemma({lemma_index_left}): {expr_tree_lemma_left.get_comment()}")
            logging.debug3(f"Lemma({lemma_index_right}): {expr_tree_lemma_right.get_comment()}")

    def get_exptree_split(self, expr):
        logging.debug1(f"Processing exptree: {Parser.to_str(expr)}")
        str_expr, re_expr = expr[1], expr[2]
        str_expr = str_expr[1:] if str_expr[0] == 'str.++' else [str_expr]
        re_expr = re_expr[1:] if re_expr[0] == 're.++' else [re_expr]
        if len(re_expr) == 1 and isinstance(re_expr[0], list) and re_expr[0][0] == 're.union' and len(re_expr[0]) >= 3:
            trees = []
            str_expr = self.regex_processor.normalize_expr(str_expr)
            for e in re_expr[0][1:]:
                expr = ['str.in_re', str_expr, e]
                trees.append(self.get_exptree_split(expr))
            return ExpressionTree.OR(trees)
        vars_found = self.regex_processor.get_variables(str_expr)
        if len(vars_found) == 0:
            lit_index, _ = self.create_literal(expr)
            logging.debug0(f"Got literal({lit_index}): {self.info_manager.literals[lit_index]}, reason: no variables")
            return ExpressionTree.LEAF(lit_index)
        if (isinstance(str_expr[0], str) and str_expr[0].startswith('"')) or (isinstance(str_expr[-1], str) and str_expr[-1].startswith('"')):
            reversed = False
            if not (isinstance(str_expr[0], str) and str_expr[0].startswith('"')) and (isinstance(str_expr[-1], str) and str_expr[-1].startswith('"')):
                str_expr = self.regex_processor.get_reverse_pattern(str_expr)
                re_expr = self.regex_processor.get_reverse_pattern(re_expr)
                reversed = True
            constant_in_indices = self.regex_processor.get_index_constant_in_pattern(re_expr, str_expr[0])
            if not constant_in_indices:
                lit_index, _ = self.create_literal('false')
                logging.debug0(f"Got literal({lit_index}): {self.info_manager.literals[lit_index]} which is false, reason: no constant in right_expr")
                return ExpressionTree.LEAF(lit_index)
            exptrees = []
            for constant_in_index in constant_in_indices:
                logging.debug0(f"Processing constant_in_index: {constant_in_index}")
                re_expr_list = self.regex_processor.get_remove_pattern(str_expr, re_expr, constant_in_index)
                for new_expr in re_expr_list:
                    if reversed and len(new_expr) == 3 and new_expr[0] == 'str.in_re':
                        new_str_expr, new_re_expr = new_expr[1], new_expr[2]
                        new_str_expr = self.regex_processor.get_reverse_pattern(new_str_expr)
                        new_re_expr = self.regex_processor.get_reverse_pattern(new_re_expr)
                        new_expr = ['str.in_re', new_str_expr, new_re_expr]
                    exptrees.append(self.get_exptree_split(new_expr))
            if len(exptrees) == 1:
                return exptrees[0]
            if exptrees:
                return ExpressionTree.OR(exptrees)
        constants = self.regex_processor.get_parikh_image(str_expr)
        unique_chars = set()
        for key, value in constants.items():
            if value == 1:
                unique_chars.add(key)
        for unique_char in unique_chars:
            constant_index = self.regex_processor.get_index_unique_constant(str_expr, unique_char)
            left_str_list = str_expr[:constant_index]
            right_str_list = str_expr[constant_index + 1:]
            allowed_chars_left = self.regex_processor.get_chars(self.regex_processor.normalize_expr(left_str_list))
            allowed_chars_right = self.regex_processor.get_chars(self.regex_processor.normalize_expr(right_str_list))
            if unique_char in allowed_chars_left and unique_char in allowed_chars_right:
                continue
            constant_in_indices = self.regex_processor.get_index_constant_must_in_pattern(re_expr, unique_char)
            if len(constant_in_indices) != 1:
                if unique_char in allowed_chars_left | allowed_chars_right:
                    continue
                constant_in_indices = self.regex_processor.get_index_constant_in_pattern(re_expr, unique_char)
                if len(constant_in_indices) == 0:
                    continue
            expr_tree = []
            for constant_in_index in constant_in_indices:
                paired_list = self.regex_processor.get_split_pattern(str_expr, re_expr, constant_index, constant_in_index)
                if paired_list == None:
                    lit_index, _ = self.create_literal('false')
                    logging.debug0(f"Got literal({lit_index}): {self.info_manager.literals[lit_index]} which is false, reason: still can not split")
                    expr_tree.append(ExpressionTree.LEAF(lit_index))
                else:
                    for left_re_expr, right_re_expr in paired_list:
                        left_tree = self.get_exptree_split(left_re_expr)
                        right_tree = self.get_exptree_split(right_re_expr)
                        expr_tree.append(ExpressionTree.AND([left_tree, right_tree]))
            if len(expr_tree) == 1:
                return expr_tree[0]
            return ExpressionTree.OR(expr_tree)
        lit_index, _ = self.create_literal(expr)
        logging.debug0(f"Got literal({lit_index}): {self.info_manager.literals[lit_index]}, reason: no rules matched")
        return ExpressionTree.LEAF(lit_index)

    def get_lemmas_var(self, var):
        if not var.lit_indices:
            return
        logging.debug2(f"Processing variable: {var.name} with {len(var.lit_indices)} literals")
        pure_none_lits = []
        pure_true_lits = []
        pure_false_lits = []
        for lit_index in var.lit_indices:
            lit = self.info_manager.literals[lit_index]
            if lit.expr[1] != var.name:
                continue
            logging.debug1(f"Got literal: {Parser.to_str(lit.expr)}, pure: {lit.pure if lit.pure else 'none'}, unit: {lit.unit if lit.unit else 'none'}")
            if lit.pure is None:
                pure_none_lits.append(lit_index)
            if lit.pure == 'true':
                pure_true_lits.append(lit_index)
            if lit.pure == 'false':
                pure_false_lits.append(lit_index)
        
        kleen_star_lit_indices = []
        for lit_index in pure_true_lits + pure_false_lits + pure_none_lits:
            lit = self.info_manager.literals[lit_index]
            if self.regex_processor.is_union_kleen_star(lit.expr[2]):
                kleen_star_lit_indices.append(lit_index)
        logging.debug1(f"Processing {len(kleen_star_lit_indices)} kleen star literals")
        for lit_index1, lit_index2 in itertools.combinations(kleen_star_lit_indices, 2):
            lit1 = self.info_manager.literals[lit_index1]
            lit2 = self.info_manager.literals[lit_index2]
            res, phase = self.regex_processor.is_union_kleen_star_contain(lit1.expr[2], lit2.expr[2])
            logging.debug1(f"Processing {Parser.to_str(lit1.expr[2])} and {Parser.to_str(lit2.expr[2])}, res: {res}, phase: {phase}")
            if res:
                if phase:
                    expr_tree = ExpressionTree.OR([ExpressionTree.NOT(ExpressionTree.LEAF(lit1.index)), ExpressionTree.LEAF(lit2.index)])
                else:
                    expr_tree = ExpressionTree.OR([ExpressionTree.NOT(ExpressionTree.LEAF(lit2.index)), ExpressionTree.LEAF(lit1.index)])
                lemma_index = self.create_lemma(expr_tree, lemma_type='kleen')
                logging.debug3(f"Lemma({lemma_index}): {expr_tree.get_comment()}")
        
        var_tree_list = []
        if pure_true_lits:
            index = 0
            for lit_index in pure_true_lits:
                lit = self.info_manager.literals[lit_index]
                logging.debug2(f"Processing true literal: {Parser.to_str(lit.expr)}")
                var_tree = self.get_exptree_var(lit, index)
                if var_tree:
                    var_tree.set_info_manager(self.info_manager)
                    # If the pure literal eventually holds, it must satisfy the split; do not assert the literal itself.
                    expr_tree = ExpressionTree.OR([ExpressionTree.NOT(ExpressionTree.LEAF(lit_index)), var_tree])
                    lemma_index = self.create_lemma(expr_tree, lemma_type='equation')
                    logging.debug3(f"Lemma({lemma_index}): {expr_tree.get_comment()}")
                    var_tree_list.append((lit_index, var_tree))
                    index += 1
                if lit.unit == 'true':
                    chars_found = self.regex_processor.get_chars(lit.expr[2])
                    if chars_found.issubset(var.allow) and len(chars_found) != len(var.allow):
                        var.allow = var.allow.intersection(chars_found)
                        for lit_index in var.lit_indices:
                            lit = self.info_manager.literals[lit_index]
                            self.info_manager.literals[lit_index] = self.rewrite_lit(lit)
        for lit_index in pure_false_lits + pure_true_lits + pure_none_lits:
            lit = self.info_manager.literals[lit_index]
            for origin_lit_index, var_tree in var_tree_list:
                if lit_index != origin_lit_index:
                    continue
                var_lit_index = var_tree.get_unit_lit()
                var_lit = self.info_manager.literals[var_lit_index]
                logging.debug2(f"Creating equal expression for lit {Parser.to_str(lit.expr)} and var_lit {Parser.to_str(var_lit.expr)}")
                expr = self.regex_processor.get_equal_expr(lit, var_lit)
                if expr:
                    logging.debug0(f"Got equal expression: {Parser.to_str(expr)}")
                    expr_tree = self.get_exptree_split(expr)
                    # Skip lemmas that involve the explicit `false` literal to avoid over-constraining.
                    if expr_tree and 0 not in expr_tree.get_all_leaf_indices():
                        expr_tree_lemma_left = ExpressionTree.OR([ExpressionTree.NOT(ExpressionTree.LEAF(lit.index)), ExpressionTree.NOT(var_tree), expr_tree])
                        expr_tree_lemma_right = ExpressionTree.OR([ExpressionTree.NOT(expr_tree), ExpressionTree.NOT(var_tree), ExpressionTree.LEAF(lit.index)])
                        lemma_index_left = self.create_lemma(expr_tree_lemma_left, lemma_type='split')
                        lemma_index_right = self.create_lemma(expr_tree_lemma_right, lemma_type='split')
                        logging.debug3(f"Lemma({lemma_index_left}): {expr_tree_lemma_left.get_comment()}")
                        logging.debug3(f"Lemma({lemma_index_right}): {expr_tree_lemma_right.get_comment()}")

    def get_exptree_var(self, lit, index):
        if lit.type != 'string' or not isinstance(lit.expr, list) or lit.expr[0] != 'str.in_re':
            return None
        left_expr, right_expr = lit.expr[1], lit.expr[2]
        var = self.info_manager.get_var(left_expr)
        if isinstance(right_expr, list) and right_expr[0] == 're.++':
            const_indices = []
            for i, part in enumerate(right_expr[1:]):
                if (isinstance(part, list) and part[0] == 'str.to_re' and 
                    isinstance(part[1], str) and part[1].startswith('"') and 
                    len(part[1]) == 3):
                    const_indices.append(i)
            if const_indices:
                constant_in_index = const_indices[0]
                unique_char = right_expr[constant_in_index + 1][1][1:-1]
                left_parts = right_expr[1:constant_in_index + 1]
                right_parts = right_expr[constant_in_index + 2:]
                left_expr = ['re.++'] + left_parts if len(left_parts) > 1 else left_parts[0] if left_parts else ['str.to_re', '""']
                right_expr = ['re.++'] + right_parts if len(right_parts) > 1 else right_parts[0] if right_parts else ['str.to_re', '""']
                allowed_chars_left = self.regex_processor.get_chars(left_expr)
                allowed_chars_right = self.regex_processor.get_chars(right_expr)
                if unique_char not in allowed_chars_left or unique_char not in allowed_chars_right:
                    left_var_name = f"{var.name}_l{index}"
                    right_var_name = f"{var.name}_r{index}"
                    self.create_tmp_var(left_var_name, 'String', allowed_chars_left)
                    self.create_tmp_var(right_var_name, 'String', allowed_chars_right)
                    expr = ['=', var.name, ['str.++', left_var_name, f'"{unique_char}"', right_var_name]]
                    lit_index, _ = self.create_literal(expr)
                    return ExpressionTree.LEAF(lit_index)
                else:
                    return None
            else:
                right_expr_list = right_expr[1:] if right_expr[0] == 're.++' else [right_expr]
                constants = self.regex_processor.get_parikh_image(right_expr_list, is_regex=True)
                unique_chars = set()
                for char, count in constants.items():
                    if count == 1:
                        unique_chars.add(char)
                if unique_chars:
                    unique_char = next(iter(unique_chars))
                    constant_in_indices = self.regex_processor.get_index_constant_must_in_pattern(right_expr_list, unique_char)
                    if len(constant_in_indices) != 1:
                        return None
                    constant_in_index = constant_in_indices[0]
                    left_expr = right_expr_list[:constant_in_index]
                    right_expr = right_expr_list[constant_in_index + 1:]
                    allowed_chars_left = self.regex_processor.get_chars(left_expr)
                    allowed_chars_right = self.regex_processor.get_chars(right_expr)
                    if unique_char not in allowed_chars_left or unique_char not in allowed_chars_right:
                        left_var_name = f"{var.name}_left_{index}"
                        right_var_name = f"{var.name}_right_{index}"
                        self.create_tmp_var(left_var_name, 'String', allowed_chars_left)
                        self.create_tmp_var(right_var_name, 'String', allowed_chars_right)
                        expr = ['=', var.name, ['str.++', left_var_name, f'"{unique_char}"', right_var_name]]
                        lit_index, _ = self.create_literal(expr)
                        return ExpressionTree.LEAF(lit_index)
                    else:
                        return None
                else:
                    return None
        else:
            return None

    def get_exptree_char(self, lit):
        if lit.type != 'string' or not isinstance(lit.expr, list) or lit.expr[0] != 'str.in_re':
            return None
        left_expr, right_expr = lit.expr[1], lit.expr[2]
        vars_found = self.regex_processor.get_variables(left_expr)
        if len(vars_found) != 1:
            return None
        var_name = next(iter(vars_found))
        var = self.info_manager.get_var(var_name)
        if not var.allow:
            return None
        if not isinstance(right_expr, list) or len(right_expr) < 2:
            return None
        if right_expr[0] == 're.*' and isinstance(right_expr[1], list) and right_expr[1][0] == 're.union':
            re_chars = self.regex_processor.get_chars(right_expr)
            allowed_chars = var.allow
            missing_chars = set(allowed_chars) - set(re_chars)
            if not missing_chars:
                return None
            missing_expr_trees = []
            for missing_char in missing_chars:
                missing_char_str = f'"{missing_char}"'
                pattern1_left = ['re.*', right_expr[1]]
                pattern1_middle = ['str.to_re', missing_char_str]
                pattern1_right = ['re.*', ['re.union'] + [['str.to_re', f'"{c}"'] for c in allowed_chars]]
                pattern1 = ['re.++', pattern1_left, pattern1_middle, pattern1_right]
                expr1 = ['str.in_re', left_expr, pattern1]
                lit_index1, _ = self.create_literal(expr1)
                pattern2_left = ['re.*', ['re.union'] + [['str.to_re', f'"{c}"'] for c in allowed_chars]]
                pattern2_middle = ['str.to_re', missing_char_str]
                pattern2_right = ['re.*', right_expr[1]]
                pattern2 = ['re.++', pattern2_left, pattern2_middle, pattern2_right]
                expr2 = ['str.in_re', left_expr, pattern2]
                lit_index2, _ = self.create_literal(expr2)
                missing_expr_trees.append(ExpressionTree.OR([
                    ExpressionTree.LEAF(lit_index1),
                    ExpressionTree.LEAF(lit_index2)
                ]))
            if len(missing_expr_trees) == 1:
                return missing_expr_trees[0]
            return ExpressionTree.OR(missing_expr_trees)
        return None
