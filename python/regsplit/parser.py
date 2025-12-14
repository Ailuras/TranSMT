"""
SMT expression parser for REG-Split.

Provides tokenization, parsing, classification, and formatting of SMT-LIB2 expressions.
"""
import re
from collections import deque


class Parser:
    """Parser for SMT-LIB2 expressions."""
    
    tree_format = False

    @staticmethod
    def set_tree_format(tree):
        Parser.tree_format = tree

    @staticmethod
    def tokenize(expr):
        if isinstance(expr, str):
            return re.findall(r'\(|\)|[^\s()]+', expr)
        return expr
    
    @staticmethod
    def parse_expression(tokens):
        expr_stack = []
        tokens = deque(tokens)
        while tokens:
            t = tokens.popleft()
            if t == '(':
                expr_stack.append([])
            elif t == ')':
                sub_expr = expr_stack.pop()
                if expr_stack:
                    expr_stack[-1].append(sub_expr)
                else:
                    return sub_expr
            else:
                if expr_stack:
                    expr_stack[-1].append(t)
        return expr_stack[0] if expr_stack else None

    @staticmethod
    def classify_line(line):
        if not line:
            return 'empty'
        if line.startswith(';'):
            return 'comment'
        if line.startswith('(set-logic'):
            return 'logic'
        if line.startswith('(check-sat'):
            return 'check_sat'
        if line.startswith('(exit'):
            return 'exit'
        if line.startswith(('(declare-fun', '(define-fun', '(declare-const')):
            return 'declare'
        if line.startswith('(assert'):
            return 'assert'
        return 'info'

    @staticmethod
    def classify_type(expr):
        if isinstance(expr, list):
            if not expr:
                return 'default'
            head = expr[0]
            if head == 'assert' and len(expr) == 2:
                return 'assert'
            if head == 'declare-fun' and len(expr) == 4:
                return 'declare'
            if head == 'not' and len(expr) == 2:
                return 'not'
            if head == 'let' and len(expr) == 3:
                return 'let'
            if head == 'str.in_re' and len(expr) == 3:
                return 're_in'
            if head == 'str.++' and len(expr) > 1:
                return 'str_cat'
            if head == 're.++' and len(expr) > 1:
                return 're_cat'
            if head == 're.union' and len(expr) > 1:
                return 're_union'
            if head == 're.range' and len(expr) == 3:
                return 're_range'
            if head == 're.*' and len(expr) == 2:
                return 're_star'
            if head == 're.+' and len(expr) == 2:
                return 're_plus'
            if head == 're.in':
                return 're_in'
            if head == 'and' and len(expr) > 1:
                return 'and'
            if head == 'or' and len(expr) > 1:
                return 'or'
            if head == '=' and len(expr) == 3:
                return 'eq'
            if head == '<' and len(expr) == 3:
                return 'lt'
            if head == '>' and len(expr) == 3:
                return 'gt'
            if head == '<=' and len(expr) == 3:
                return 'le'
            if head == '>=' and len(expr) == 3:
                return 'ge'
            return 'default'
        if isinstance(expr, str):
            if expr == "":
                return None
            if expr.startswith('"'):
                return 'const'
            if expr.startswith('x'):
                return 'var'
            return 'str'
        return None

    @staticmethod
    def to_smt2(expr, indent=0):
        if expr is None:
            return None
        expr_type = Parser.classify_type(expr)
        if not expr_type:
            return None
        if expr_type in ('const', 'var', 'str'):
            return expr
        
        # If not in tree format, return single line
        if not Parser.tree_format:
            if expr_type == 'assert':
                inner = Parser.to_smt2(expr[1], 0)
                return f'(assert {inner})' if inner else None
            elif expr_type == 'not':
                inner = Parser.to_smt2(expr[1], 0)
                return f'(not {inner})' if inner else None
            elif expr_type == 'let':
                bindings = ' '.join([f'({Parser.to_smt2(x[0], 0)} {Parser.to_smt2(x[1], 0)})' for x in expr[1]])
                body = Parser.to_smt2(expr[2], 0)
                return f'(let ({bindings}) {body})'
            elif expr_type == 're_in':
                str_expr = Parser.to_smt2(expr[1], 0)
                re_expr = Parser.to_smt2(expr[2], 0)
                return f'(str.in_re {str_expr} {re_expr})'
            elif expr_type == 're_range':
                return f'(re.range {Parser.to_smt2(expr[1], 0)} {Parser.to_smt2(expr[2], 0)})'
            elif expr_type in ('re_star', 're_plus'):
                return f'({expr[0]} {Parser.to_smt2(expr[1], 0)})'
            elif expr_type in ('re_union', 'str_cat', 're_cat'):
                op = 're.union' if expr_type == 're_union' else expr[0]
                parts = [Parser.to_smt2(e, 0) for e in expr[1:]]
                return f'({op} {" ".join(parts)})'
            if isinstance(expr, list) and len(expr) > 0:
                op = expr[0]
                if op in ('and', 'or'):
                    parts = [Parser.to_smt2(e, 0) for e in expr[1:]]
                    return f'({op} {" ".join(parts)})'
                elif op in ('=', '>=', '<=', '>', '<', '+', '-', '*', '/'):
                    parts = [Parser.to_smt2(e, 0) for e in expr[1:]]
                    return f'({op} {" ".join(parts)})'
                elif op == 'str.len':
                    arg = Parser.to_smt2(expr[1], 0) if len(expr) > 1 else ""
                    return f'(str.len {arg})'
                elif op == 'declare-fun':
                    if len(expr) >= 4:
                        name = expr[1]
                        params = expr[2]
                        ret_type = expr[3]
                        params_str = " ".join([Parser.to_smt2(p, 0) for p in params])
                        return f'(declare-fun {name} ({params_str}) {ret_type})'
            parts = [Parser.to_smt2(e, 0) for e in expr]
            return f'({" ".join(parts)})'

        # Tree format output (existing code)
        indent_str = '    ' * indent
        indent_next_str = '    ' * (indent + 1)
        if expr_type == 'assert':
            res = Parser.to_smt2(expr[1], indent + 1)
            if not res:
                return None
            return f'(assert {Parser.to_smt2(expr[1], indent)})' if Parser.classify_type(expr[1]) == 'not' else f'(assert\n{indent_next_str}{res}\n{indent_str})'
        elif expr_type == 'not':
            inner_expr = Parser.to_smt2(expr[1], indent + 1)
            return None if not inner_expr else f'(not\n{indent_next_str}{inner_expr}\n{indent_str})'
        elif expr_type == 'let':
            bindings = ' '.join([f'({Parser.to_smt2(x[0], 0)} {Parser.to_smt2(x[1], indent + 2)})' for x in expr[1]])
            body = Parser.to_smt2(expr[2], indent + 1)
            return f'(let ({bindings})\n{indent_next_str}{body}\n{indent_str})'
        elif expr_type == 're_in':
            str_expr = Parser.to_smt2(expr[1], indent + 1)
            re_expr = Parser.to_smt2(expr[2], indent + 1)
            return f'(str.in_re\n{indent_next_str}{str_expr}\n{indent_next_str}{re_expr}\n{indent_str})'
        elif expr_type == 're_range':
            return f'(re.range {Parser.to_smt2(expr[1], 0)} {Parser.to_smt2(expr[2], 0)})'
        elif expr_type in ('re_star', 're_plus'):
            return f'({expr[0]} {Parser.to_smt2(expr[1], indent)})'
        elif expr_type in ('re_union', 'str_cat', 're_cat'):
            op = 're.union' if expr_type == 're_union' else expr[0]
            parts = [f'{indent_next_str}{Parser.to_smt2(e, indent + 1)}' for e in expr[1:]]
            return f'({op}\n{chr(10).join(parts)}\n{indent_str})'
        if isinstance(expr, list) and len(expr) > 0:
            op = expr[0]
            if op in ('and', 'or'):
                parts = [f'{indent_next_str}{Parser.to_smt2(e, indent + 1)}' for e in expr[1:]]
                return f'({op}\n{chr(10).join(parts)}\n{indent_str})'
            elif op in ('=', '>=', '<=', '>', '<'):
                parts = [Parser.to_smt2(e, indent) for e in expr[1:]]
                return f'({op} {" ".join(parts)})'
            elif op in ('+', '-', '*', '/'):
                parts = [Parser.to_smt2(e, indent) for e in expr[1:]]
                return f'({op} {" ".join(parts)})'
            elif op == 'str.len':
                arg = Parser.to_smt2(expr[1], indent) if len(expr) > 1 else ""
                return f'(str.len {arg})'
            elif op == 'declare-fun':
                if len(expr) >= 4:
                    name = expr[1]
                    params = expr[2]
                    ret_type = expr[3]
                    params_str = " ".join([Parser.to_smt2(p, indent) for p in params])
                    return f'(declare-fun {name} ({params_str}) {ret_type})'
        parts = [Parser.to_smt2(e, indent) for e in expr]
        return f'({" ".join(parts)})'

    @staticmethod
    def to_str(expr):
        def needs_brackets(expr, parent_op=None):
            if not isinstance(expr, list) or not expr:
                return False
            op = expr[0]
            if parent_op == 're.++' and op in ['re.union', 're.*', 're.+']:
                return True
            if parent_op == 're.*' and op in ['re.++', 're.union']:
                return True
            if parent_op == 're.union' and op == 're.++':
                return True
            if parent_op in ['and', 'or'] and op in ['and', 'or'] and parent_op != op:
                return True
            return False
        
        def needs_logical_brackets(expr, parent_op=None):
            if not isinstance(expr, list) or not expr:
                return False
            op = expr[0]
            if parent_op == 'and' and op == 'or':
                return True
            if parent_op == 'or' and op == 'and':
                return True
            return False
        
        def process_expr(expr, parent_op=None):
            if not isinstance(expr, list):
                if isinstance(expr, str) and expr.startswith('"'):
                    val = expr[1:-1]
                    return f'"{val}"'
                return expr
            if not expr:
                return '""'
            
            op = expr[0]
            if op == 'not':
                inner = expr[1]
                if isinstance(inner, list) and inner[0] == 'str.in_re':
                    var = process_expr(inner[1], op)
                    regex = process_expr(inner[2], op)
                    return f"{var} not in {regex}"
                return f"not {process_expr(inner, op)}"
            if op == 'str.++':
                result = ' + '.join(process_expr(e, op) for e in expr[1:])
                return f"[{result}]" if needs_brackets(expr, parent_op) else result
            if op == 'str.in_re':
                return f"{process_expr(expr[1], op)} in {process_expr(expr[2], op)}"
            if op == 're.++':
                parts = [process_expr(e, op) for e in expr[1:]]
                result = ' + '.join(parts)
                return f"[{result}]" if needs_brackets(expr, parent_op) else result
            if op == 're.union':
                parts = [process_expr(e, op) for e in expr[1:]]
                if not parts:
                    return '[""]'
                result = ' | '.join(parts)
                return f"[{result}]"
            if op == 're.*':
                inner = process_expr(expr[1], op)
                if inner.startswith('[') and inner.endswith(']'):
                    return f"{inner}*"
                return f"[{inner}]*"
            if op == 're.+':
                inner = process_expr(expr[1], op)
                if inner.startswith('[') and inner.endswith(']'):
                    return f"{inner}+"
                return f"[{inner}]+"
            if op == 're.range':
                start = expr[1][1:-1]
                end = expr[2][1:-1]
                return f"[{start}-{end}]"
            if op == 'str.to_re':
                if len(expr) > 1:
                    val = process_expr(expr[1], op)
                    return val
                return '""'
            if op == 'and':
                parts = [process_expr(e, op) for e in expr[1:]]
                result = ' and '.join(parts)
                if needs_logical_brackets(expr, parent_op):
                    return f"({result})"
                return result
            if op == 'or':
                parts = [process_expr(e, op) for e in expr[1:]]
                result = ' or '.join(parts)
                if needs_logical_brackets(expr, parent_op):
                    return f"({result})"
                return result
            if op == '=':
                left = process_expr(expr[1], op)
                right = process_expr(expr[2], op)
                return f"{left} = {right}"
            if op == '>=':
                left = process_expr(expr[1], op)
                right = process_expr(expr[2], op)
                return f"{left} >= {right}"
            if op == '<=':
                left = process_expr(expr[1], op)
                right = process_expr(expr[2], op)
                return f"{left} <= {right}"
            if op == '>':
                left = process_expr(expr[1], op)
                right = process_expr(expr[2], op)
                return f"{left} > {right}"
            if op == '<':
                left = process_expr(expr[1], op)
                right = process_expr(expr[2], op)
                return f"{left} < {right}"
            if op == '+':
                parts = [process_expr(e, op) for e in expr[1:]]
                return ' + '.join(parts)
            if op == '-':
                parts = [process_expr(e, op) for e in expr[1:]]
                return ' - '.join(parts)
            if op == '*':
                parts = [process_expr(e, op) for e in expr[1:]]
                return ' * '.join(parts)
            if op == '/':
                parts = [process_expr(e, op) for e in expr[1:]]
                return ' / '.join(parts)
            if op == 'mod':
                if len(expr) >= 3:
                    left = process_expr(expr[1], op)
                    right = process_expr(expr[2], op)
                    if isinstance(expr[1], list):
                        return f"({left}) mod {right}"
                    return f"{left} mod {right}"
            if op == 'str.len':
                if len(expr) > 1:
                    return f"len({process_expr(expr[1], op)})"
                return "len()"
            return str(expr)
        
        if isinstance(expr, list) and len(expr) >= 3 and expr[0] == 'str.in_re':
            left = process_expr(expr[1])
            right = process_expr(expr[2])
            return f"{left} in {right}"
        else:
            return process_expr(expr)

    @staticmethod
    def to_pyre(expr):
        import re
        if not isinstance(expr, list):
            if isinstance(expr, str) and expr.startswith('"'):
                return re.escape(expr[1:-1])
            return None
        if not expr:
            return None
        op = expr[0]
        if op == 'str.to_re':
            if len(expr) < 2:
                return None
            if isinstance(expr[1], str) and expr[1].startswith('"'):
                return re.escape(expr[1][1:-1])
            return None
        elif op == 're.++':
            parts = []
            for e in expr[1:]:
                part = Parser.to_pyre(e)
                if part is None:
                    return None
                parts.append(part)
            result = ''.join(parts)
            return result
        elif op == 're.union':
            parts = []
            for e in expr[1:]:
                part = Parser.to_pyre(e)
                if part is None:
                    return None
                parts.append(part)
            if not parts:
                return ''
            result = '|'.join(['(?:' + p + ')' for p in parts])
            return result
        elif op == 're.*':
            if len(expr) < 2:
                return None
            inner = Parser.to_pyre(expr[1])
            if inner is None:
                return None
            return '(?:' + inner + ')*'
        elif op == 're.+':
            if len(expr) < 2:
                return None
            inner = Parser.to_pyre(expr[1])
            if inner is None:
                return None
            return '(?:' + inner + ')+'
        elif op == 're.range':
            if len(expr) < 3:
                return None
            start, end = None, None
            if isinstance(expr[1], str):
                if expr[1].startswith('"'):
                    start = expr[1][1:-1]
                else:
                    try:
                        start = str(int(expr[1]))
                    except:
                        return None
            if isinstance(expr[2], str):
                if expr[2].startswith('"'):
                    end = expr[2][1:-1]
                else:
                    try:
                        end = str(int(expr[2]))
                    except:
                        return None
            if start is None or end is None:
                return None
            if len(start) != 1 or len(end) != 1:
                return None
            return '[' + re.escape(start) + '-' + re.escape(end) + ']'
        elif op == 're.opt':
            if len(expr) < 2:
                return None
            inner = Parser.to_pyre(expr[1])
            if inner is None:
                return None
            return '(?:' + inner + ')?'
        elif op == 're.allchar':
            return '.'
        elif op == 're.none':
            return '$^'
        elif op == 're.all':
            return '.*'
        return None
