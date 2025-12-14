"""
SMT data structures for REG-Split.

Contains core data structures: SMTVar, SMTClause, ExpressionTree, SMTLemma, SMTLit.
"""
from .parser import Parser


class SMTVar:
    """Represents an SMT variable."""
    
    def __init__(self, var, var_type, name=None):
        self.index = None
        self.var = var
        self.type = var_type
        self._custom_name = name
        self.used = False
        self.allow = set(chr(c) for c in range(32, 127))
        self.original_line = None
        self.lit_indices = []
    
    @property
    def name(self):
        if self._custom_name is not None:
            return self._custom_name
            
        if self.type == "String":
            return f"x{self.index}"
        elif self.type == "Int":
            return f"i{self.index}"
        elif self.type == "Bool":
            return f"b{self.index}"
        return f"v{self.index}"

    def add_lit(self, lit_index):
        if lit_index not in self.lit_indices:
            self.lit_indices.append(lit_index)

    def __eq__(self, other):
        if not isinstance(other, SMTVar):
            return False
        return self.index == other.index
        
    def __hash__(self):
        return hash(self.index)
    
    def get_smt2(self):
        if not self.used:
            return None
        expr = ['declare-fun', self.name, [], self.type]
        return Parser.to_smt2(expr)
    
    def get_comment(self):
        return f"Var({self.index})"
    
    def __str__(self):
        return f"{self.name}: {self.type}"


class SMTClause:
    """Represents an SMT clause."""
    
    def __init__(self, index, expr, expr_type):
        self.index = index
        self.expr_tree = expr
        self.type = expr_type
        self.original_line = None
    
    def get_smt2(self):
        if self.expr_tree:
            expr = self.expr_tree.get_expr()
            if expr:
                return Parser.to_smt2(['assert', expr])
        return None
    
    def get_comment(self):
        return f"{self.expr_tree.get_comment() if self.expr_tree else 'None'}"

    def __eq__(self, other):
        if not isinstance(other, SMTClause):
            return False
        return self.index == other.index
    
    def __hash__(self):
        return hash(self.index)
    
    def __str__(self):
        if self.expr_tree:
            expr = self.expr_tree.get_expr()
            if expr:
                return f"; {Parser.to_str(expr)}"
        return f"; Empty clause({self.index})"


class ExpressionTree:
    """Expression tree for representing boolean formulas over literals."""
    
    def __init__(self, op, elements):
        self.op = op
        self.elements = elements
        self.info_manager = None

    def is_unit(self):
        if self.op == 'not':
            return self.elements[0].is_unit()
        elif self.op == 'leaf':
            return True
        return False

    def get_unit_lit(self):
        if self.is_unit():
            if self.op == 'not':
                return self.elements[0].get_unit_lit()
            else:
                return self.elements[0]
        return None
    
    def get_comment(self):
        if self.op == 'not':
            return f"(not {self.elements[0].get_comment()})"
        elif self.op == 'leaf':
            lit_index = self.elements[0]
            if self.info_manager and 0 <= lit_index < len(self.info_manager.literals):
                lit = self.info_manager.literals[lit_index]
                return f"Leaf({lit_index}: {Parser.to_str(lit.expr)})"
            return f"Leaf({lit_index})"
        return f"({self.op} {' '.join([e.get_comment() for e in self.elements])})"
    
    def get_expr(self):
        if self.op == 'not':
            if not self.elements:
                return None
            inner_expr = self.elements[0].get_expr()
            if inner_expr:
                return ['not', inner_expr]
        elif self.op == 'leaf':
            if not self.elements:
                return None
            return self.get_lit_expr(self.elements[0])
        elif self.op in ['and', 'or']:
            if not self.elements:
                return None
            result = [self.op]
            for element in self.elements:
                inner_expr = element.get_expr()
                if inner_expr:
                    result.append(inner_expr)
            if len(result) == 1:
                return None
            return result
        return None
    
    def get_lit_expr(self, lit_index):
        if hasattr(self, 'info_manager') and self.info_manager:
            if 0 <= lit_index < len(self.info_manager.literals):
                lit = self.info_manager.literals[lit_index]
                if lit:
                    return lit.get_expr()
        return None
    
    def get_all_leaf_indices(self):
        leaf_indices = set()
        if self.op == 'not':
            if self.elements:
                leaf_indices.update(self.elements[0].get_all_leaf_indices())
        elif self.op == 'leaf':
            if self.elements:
                leaf_indices.add(self.elements[0])
        elif self.op in ['and', 'or']:
            for element in self.elements:
                leaf_indices.update(element.get_all_leaf_indices())
        return leaf_indices
    
    def update_literal_indices(self, before_index, after_index):
        if self.op == 'leaf':
            if self.elements and self.elements[0] == before_index:
                self.elements[0] = after_index
        elif self.op in ['and', 'or', 'not']:
            for element in self.elements:
                element.update_literal_indices(before_index, after_index)
    
    @staticmethod
    def OR(elements):
        if not elements:
            return None
        children = []
        for element in elements:
            if isinstance(element, ExpressionTree):
                children.append(element)
            else:
                children.append(ExpressionTree.LEAF(element))
        if len(children) == 1:
            return children[0]
        return ExpressionTree('or', children)
    
    @staticmethod
    def AND(elements):
        if not elements:
            return None
        children = []
        for element in elements:
            if isinstance(element, ExpressionTree):
                children.append(element)
            else:
                children.append(ExpressionTree.LEAF(element))
        if len(children) == 1:
            return children[0]
        return ExpressionTree('and', children)
    
    @staticmethod
    def NOT(expr):
        if expr is None:
            return None
        if not isinstance(expr, ExpressionTree):
            return ExpressionTree('not', [ExpressionTree.LEAF(expr)])
        return ExpressionTree('not', [expr])
    
    @staticmethod
    def LEAF(lit_index):
        return ExpressionTree('leaf', [lit_index])
    
    def set_info_manager(self, info_manager):
        self.info_manager = info_manager
        for element in self.elements:
            if isinstance(element, ExpressionTree):
                element.set_info_manager(info_manager)
    
    def __str__(self):
        expr = self.get_expr()
        return Parser.to_str(expr)
    
    def __repr__(self):
        return str(self)


class SMTLemma:
    """Represents an SMT lemma (derived assertion)."""
    
    def __init__(self, expr, lemma_type, comment=None):
        self.expr_tree = None
        self.comment = comment
        self.index = None
        self.type = lemma_type
        if isinstance(expr, ExpressionTree):
            self.expr_tree = expr
    
    def is_unit(self):
        if self.expr_tree:
            return self.expr_tree.is_unit()
        return False

    def get_unit_lit(self):
        if self.is_unit():
            return self.expr_tree.get_unit_lit()
        return None
    
    def get_smt2(self):
        if self.expr_tree:
            expr = self.expr_tree.get_expr()
            if expr:
                return Parser.to_smt2(['assert', expr])
        return None
    
    def get_comment(self):
        type_tag = f"[{self.type}]" if self.type else "[unknown]"
        if self.comment:
            return f"{type_tag} {self.comment}"
        if self.expr_tree:
            return f"{type_tag} {self.expr_tree.get_comment()}"
        return f"{type_tag} Lemma({self.index})"
    
    def get_expr(self):
        if self.expr_tree:
            return self.expr_tree.get_expr()
        return None
    
    def get_lits_indices(self):
        if self.expr_tree:
            return self.expr_tree.get_all_leaf_indices()
        return set()
    
    def __eq__(self, other):
        if not isinstance(other, SMTLemma):
            return False
        return self.index == other.index
    
    def __hash__(self):
        return hash(self.index)
    
    def __str__(self):
        if self.expr_tree:
            expr = self.expr_tree.get_expr()
            if expr:
                return f"; {Parser.to_str(expr)}"
        return "None"
    
    def __repr__(self):
        return str(self)


class SMTLit:
    """Represents an SMT literal."""
    
    def __init__(self, expr):
        self.expr = expr
        self.type = self._determine_type()
        self.index = None
        self.clause_indices = []
        self.lemma_indices = []
        self.unit = None
        self.pure = None
        self.origin = False

    def _determine_type(self):
        if isinstance(self.expr, str):
            if self.expr == 'true' or self.expr == 'false':
                return 'bool'
        if isinstance(self.expr, list):
            if len(self.expr) > 0:
                if self.expr[0] == 'str.in_re':
                    return 'string'
                elif self.expr[0] in ['=', '>=', '<=', '>', '<']:
                    return 'arith'
        return 'unknown'
    
    def add_clause(self, clause_index):
        if clause_index not in self.clause_indices:
            self.clause_indices.append(clause_index)
    
    def add_lemma(self, lemma_index):
        if lemma_index not in self.lemma_indices:
            self.lemma_indices.append(lemma_index)
    
    def get_expr(self):
        return self.expr
    
    def get_tree(self):
        return ExpressionTree.LEAF(self.index) if self.index is not None else None
    
    def get_comment(self):
        return f"Lit({self.index})"
    
    def __eq__(self, other):
        if not isinstance(other, SMTLit):
            return False
        if self.index is not None and other.index is not None:
            return self.index == other.index
        return str(self.expr) == str(other.expr)
        
    def __hash__(self):
        if self.index is not None:
            return hash(self.index)
        return hash(str(self.expr))
    
    def __str__(self):
        return Parser.to_str(self.expr)
    
    def __repr__(self):
        return str(self)
