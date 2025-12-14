"""
Arithmetic processor for REG-Split.

Handles length constraints and arithmetic expression simplification.
"""
import math
from functools import reduce


class ArithmeticProcessor:
    """Processor for arithmetic expressions and length constraints."""
    
    def __init__(self, info):
        self.info_manager = info
    
    def get_length_expr(self, lit):
        if lit.type != 'string' or lit.index is None:
            return None
        expr = lit.expr
        if not isinstance(expr, list) or expr[0] != 'str.in_re':
            return None
        str_length_expr = self._get_str_length_expr(expr[1])
        if isinstance(str_length_expr, int):
            str_length_expr = str(str_length_expr)
        bias_length_expr = self._get_bias_length_expr(expr[2])
        if isinstance(bias_length_expr, int):
            bias_length_expr = str(bias_length_expr)
        base_length_expr = self._get_base_length_expr(expr[2])
        if isinstance(base_length_expr, int):
            base_length_expr = str(base_length_expr)
        if str_length_expr and bias_length_expr and base_length_expr:
            constraints = []
            simplified = self._simplify_arithmetic(str_length_expr, bias_length_expr)
            if simplified is None:
                return None
            if base_length_expr == '0' or base_length_expr == 0:
                constraints.append(['=', simplified, '0'])
                return constraints
            constraints.append(['>=', simplified, '0'])
            if base_length_expr != '1' and base_length_expr != 1:
                constraints.append(['=', ['mod', simplified, base_length_expr], '0'])
            return constraints
        return None
        
    def _get_str_length_expr(self, expr):
        if isinstance(expr, str):
            if expr.startswith('"') and expr.endswith('"'):
                result = str(len(expr) - 2)
                return result
            else:
                result = ['str.len', expr]
                return result
        elif isinstance(expr, list):
            if expr[0] == 'str.++':
                lengths = []
                for sub_expr in expr[1:]:
                    sub_length = self._get_str_length_expr(sub_expr)
                    if sub_length is None:
                        return None
                    lengths.append(sub_length)
                
                result = ['+']
                for length in lengths:
                    if isinstance(length, int):
                        result.append(str(length))
                    else:
                        result.append(length)
                
                if len(result) == 2:
                    result = result[1]
                
                return result
        return None
    
    def _get_bias_length_expr(self, expr):
        if isinstance(expr, str):
            if expr.startswith('"') and expr.endswith('"'):
                result = str(len(expr) - 2)
                return result
            return None
        if not isinstance(expr, list):
            return None
        if expr[0] == 're.++':
            total_length = 0
            for sub_expr in expr[1:]:
                sub_length = self._get_bias_length_expr(sub_expr)
                if sub_length is None:
                    return None
                if isinstance(sub_length, str):
                    sub_length = int(sub_length)
                total_length += sub_length
            result = str(total_length)
            return result
        elif expr[0] == 're.union':
            lengths = []
            for sub_expr in expr[1:]:
                sub_length = self._get_bias_length_expr(sub_expr)
                if sub_length is None:
                    return None
                if isinstance(sub_length, str):
                    sub_length = int(sub_length)
                lengths.append(sub_length)
            if all(length == lengths[0] for length in lengths):
                result = str(lengths[0])
                return result
            return None
        elif expr[0] == 're.*':
            return "0"
        elif expr[0] == 'str.to_re':
            if len(expr) > 1 and isinstance(expr[1], str):
                if expr[1].startswith('"') and expr[1].endswith('"'):
                    result = str(len(expr[1]) - 2)
                    return result
            return None
            
        return None
        
    def _get_base_length_expr(self, expr):
        base_set = self._get_base_set(expr)
        if base_set is None:
            return None
        if len(base_set) == 0:
            return "0"
        result = self._calculate_base_from_set(base_set)
        return result
    
    def _get_base_set(self, expr):
        if not isinstance(expr, list):
            return []
        if expr[0] == 're.++':
            result_set = []
            for sub_expr in expr[1:]:
                sub_set = self._get_base_set(sub_expr)
                if sub_set is None:
                    return None
                result_set.extend(sub_set)
            return result_set
        elif expr[0] == 're.*':
            if isinstance(expr[1], str) and expr[1].startswith('"') and expr[1].endswith('"'):
                str_length = len(expr[1]) - 2
                if str_length > 0:
                    return [str_length]
                return []
            elif isinstance(expr[1], list):
                if expr[1][0] == 're.union':
                    union_set = []
                    for sub_expr in expr[1][1:]:
                        length = self._get_bias_length_expr(sub_expr)
                        if length is None:
                            return None
                        if isinstance(length, str):
                            length = int(length)
                        if length > 0:
                            union_set.append(length)
                    return union_set
                elif expr[1][0] == 'str.to_re':
                    if len(expr[1]) > 1 and isinstance(expr[1][1], str) and expr[1][1].startswith('"') and expr[1][1].endswith('"'):
                        str_length = len(expr[1][1]) - 2
                        if str_length > 0:
                            return [str_length]
                    return []
                elif expr[1][0] == 're.++':
                    length = self._get_bias_length_expr(expr[1])
                    if length is None:
                        return None
                    if isinstance(length, str):
                        length = int(length)
                    if length > 0:
                        return [length]
                    return []
        elif expr[0] == 'str.to_re':
            return []

        return []
    
    def _calculate_base_from_set(self, base_set):
        def gcd(a, b):
            return math.gcd(a, b)
        
        if not base_set:
            return "1"
        base = reduce(gcd, base_set)
        result = str(base)
        return result

    def get_chars_expr(self, var, char, count):
        if not var or not var.allow:
            return None
        allowed_chars = set(var.allow)
        if char not in allowed_chars:
            allowed_chars.add(char)
        allowed_except_char = allowed_chars - {char}
        expr_list = []
        for index in range(count):
            if index == 0:
                if allowed_except_char:
                    allowed_minus_char_union = ['re.union']
                    for c in allowed_except_char:
                        allowed_minus_char_union.append(['str.to_re', f'"{c}"'])
                    regex_expr = ['re.*', allowed_minus_char_union] if len(allowed_except_char) > 1 else ['re.*', ['str.to_re', f'"{next(iter(allowed_except_char))}"']]
                    lit_expr = ['str.in_re', var.name, regex_expr]
                    expr_list.append(lit_expr)
            elif index == 1:
                all_chars_union = ['re.union']
                for c in allowed_chars:
                    all_chars_union.append(['str.to_re', f'"{c}"'])
                if len(allowed_chars) == 1:
                    all_chars_expr = ['str.to_re', f'"{next(iter(allowed_chars))}"']
                else:
                    all_chars_expr = all_chars_union
                regex_expr = ['re.++', 
                              ['re.*', all_chars_expr], 
                              ['str.to_re', f'"{char}"'], 
                              ['re.*', all_chars_expr]]
                lit_expr = ['str.in_re', var.name, regex_expr]
                expr_list.append(lit_expr)
            else:
                all_chars_union = ['re.union']
                for c in allowed_chars:
                    all_chars_union.append(['str.to_re', f'"{c}"'])
                regex_expr = ['re.*', all_chars_union if len(allowed_chars) > 1 else ['str.to_re', f'"{next(iter(allowed_chars))}"']]
                lit_expr = ['str.in_re', var.name, regex_expr]
                expr_list.append(lit_expr)
                break
        if not expr_list:
            return None
        return expr_list

    def _simplify_arithmetic(self, expr, bias):
        if bias == '0' or bias == 0:
            if isinstance(expr, list) or (isinstance(expr, str) and not expr.isdigit()):
                return ['+', expr, '0']
            return expr
        bias_val = int(bias) if isinstance(bias, str) and bias.isdigit() else bias
        if not isinstance(bias_val, int):
            return ['-', expr, bias]
        if isinstance(expr, list) and expr[0] == '+':
            constants = []
            variables = []
            for term in expr[1:]:
                if isinstance(term, (str, int)) and (isinstance(term, int) or term.isdigit()):
                    constants.append(int(term))
                else:
                    variables.append(term)
            const_sum = sum(constants)
            adjusted_const = const_sum - bias_val
            if not variables:
                return str(adjusted_const)
            elif len(variables) == 1:
                var_term = variables[0]
                if adjusted_const > 0:
                    return ['+', var_term, str(adjusted_const)]
                elif adjusted_const < 0:
                    return ['-', var_term, str(-adjusted_const)]
                else:
                    return var_term
            else:
                var_expr = ['+'] + variables
                if adjusted_const > 0:
                    return ['+', var_expr, str(adjusted_const)]
                elif adjusted_const < 0:
                    return ['-', var_expr, str(-adjusted_const)]
                else:
                    return var_expr
        return ['-', expr, str(bias_val)]
