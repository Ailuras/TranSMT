"""
Regex processor for REG-Split.

Handles regex pattern analysis, matching, and transformations.
"""
import re
import logging
from .parser import Parser


class RegexProcessor:
    """Processor for regex expression analysis and manipulation."""
    
    def __init__(self, info):
        self.info_manager = info

    def is_direct_match(self, re_expr, constant):
        if isinstance(constant, str) and constant.startswith('"'):
            constant_value = constant[1:-1]
        else:
            constant_value = constant
        if not isinstance(re_expr, list):
            if isinstance(re_expr, str) and re_expr.startswith('"'):
                return re_expr[1:-1] == constant_value
            return re_expr == constant
        if re_expr and re_expr[0] == 'str.to_re' and len(re_expr) > 1:
            if isinstance(re_expr[1], str) and re_expr[1].startswith('"'):
                return re_expr[1][1:-1] == constant_value
            return re_expr[1] == constant
        return False

    def is_must_match(self, re_expr, constant):
        constant = constant[1:-1]
        if not isinstance(re_expr, list):
            if isinstance(re_expr, str) and re_expr.startswith('"'):
                return constant in re_expr
            return False
        if not re_expr:
            return False
        op = re_expr[0]
        if op == 'str.to_re':
            if len(re_expr) > 1 and isinstance(re_expr[1], str) and re_expr[1].startswith('"'):
                return constant in re_expr[1]
            return False
        if op in ['re.*', 're.+']:
            return False
        if op == 're.union':
            if len(re_expr) <= 1:
                return False
            return all(self.is_must_match(sub_expr, constant) for sub_expr in re_expr[1:])
        if op == 're.++':
            if len(re_expr) <= 1:
                return False
            return any(self.is_must_match(sub_expr, constant) for sub_expr in re_expr[1:])
        return False

    def is_contain_constant(self, re_expr, constant):
        if not re_expr:
            return False
        if self.is_direct_match(re_expr, constant):
            return True
        constant_value = constant[1:-1] if isinstance(constant, str) and constant.startswith('"') else constant
        if isinstance(re_expr, str) and re_expr.startswith('"'):
            return constant_value in re_expr[1:-1]
        op = re_expr[0]
        if op == 'str.to_re' and len(re_expr) > 1:
            if isinstance(re_expr[1], str) and re_expr[1].startswith('"'):
                return constant_value in re_expr[1][1:-1]
        if op == 're.range' and len(re_expr) > 2:
            if len(constant_value) == 1:
                range_start = re_expr[1][1:-1] if isinstance(re_expr[1], str) and re_expr[1].startswith('"') else re_expr[1]
                range_end = re_expr[2][1:-1] if isinstance(re_expr[2], str) and re_expr[2].startswith('"') else re_expr[2]
                return range_start <= constant_value <= range_end
            return False
        if op in ['re.*', 're.+'] and len(re_expr) > 1:
            return self.is_contain_constant(re_expr[1], constant)
        if op in ['re.++', 're.union']:
            for sub_expr in re_expr[1:]:
                if self.is_contain_constant(sub_expr, constant):
                    return True
        return False

    def is_str_in_regex(self, str_expr, re_expr):
        constant_str = ""
        if isinstance(str_expr, list) and str_expr[0] == 'str.++':
            if all(isinstance(e, str) and e.startswith('"') for e in str_expr[1:]):
                constant_str = ''.join(e[1:-1] for e in str_expr[1:])
            else:
                return None
        elif isinstance(str_expr, str):
            if str_expr.startswith('"'):
                constant_str = str_expr[1:-1]
            else:
                return None
        else:
            return None
        if constant_str == "":
            if re_expr == '""' or re_expr == ['str.to_re', '""']:
                return 'true'
            if isinstance(re_expr, list) and re_expr[0] == 're.++':
                if self.can_be_empty(re_expr):
                    return 'true'
                return 'false'
            if isinstance(re_expr, list) and re_expr[0] == 'str.to_re' and len(re_expr) > 1:
                if isinstance(re_expr[1], str) and re_expr[1] != '""':
                    return 'false'
                elif isinstance(re_expr[1], str) and re_expr[1] == '""':
                    return 'true'
            elif isinstance(re_expr, list) and re_expr[0] in ['re.range', 're.allchar']:
                return 'false'
            if isinstance(re_expr, str) and re_expr.startswith('"') and re_expr != '""':
                return 'false'
        if isinstance(re_expr, list) and len(re_expr) > 1:
            if re_expr[0] == 're.++' and any(isinstance(e, str) and e.startswith('"') and 'z' in e for e in re_expr[1:]):
                if constant_str == "" or 'z' not in constant_str:
                    return 'false'
            if re_expr[0] == 'str.to_re' and len(re_expr) == 2:
                if isinstance(re_expr[1], str) and re_expr[1].startswith('"'):
                    pattern_str = re_expr[1][1:-1]
                    if constant_str != pattern_str:
                        return 'false'
                    else:
                        return 'true'
        if isinstance(re_expr, list) and len(re_expr) == 1:
            re_expr = re_expr[0]
        regex_pattern = Parser.to_pyre(re_expr)
        if regex_pattern is None:
            return None
        try:
            if re.fullmatch(regex_pattern, constant_str):
                return 'true'
            else:
                return 'false'
        except Exception as e:
            logging.debug2(f"Exception in is_str_in_regex: {e}, for string '{constant_str}' and pattern '{regex_pattern}'")
            return 'false'

    def is_union_kleen_star(self, re_expr):
        if not re_expr or not isinstance(re_expr, list):
            return False
        if re_expr[0] == 're.*' and len(re_expr) == 2:
            inner_expr = re_expr[1]
            if isinstance(inner_expr, list) and inner_expr[0] == 're.union' and len(inner_expr) > 1:
                return True
            if isinstance(inner_expr, list) and (inner_expr[0] == 'str.to_re' or inner_expr[0] == 're.++'):
                return True
        return False
        
    def is_union_kleen_star_contain(self, re_expr1, re_expr2):
        if not self.is_union_kleen_star(re_expr1) or not self.is_union_kleen_star(re_expr2):
            return False, False
        strings1 = []
        chars1 = set()
        if re_expr1[1][0] == 're.union':
            for elem in re_expr1[1][1:]:
                if isinstance(elem, list):
                    if elem[0] == 'str.to_re' and isinstance(elem[1], str):
                        if elem[1].startswith('"') and elem[1].endswith('"'):
                            s = elem[1][1:-1]
                            strings1.append(s)
                            for c in s:
                                chars1.add(c)
                        else:
                            return False, False
                    elif elem[0] == 're.++':
                        concat_str = ""
                        valid = True
                        for sub_elem in elem[1:]:
                            if isinstance(sub_elem, list) and sub_elem[0] == 'str.to_re' and isinstance(sub_elem[1], str):
                                if sub_elem[1].startswith('"') and sub_elem[1].endswith('"'):
                                    concat_str += sub_elem[1][1:-1]
                                    for c in sub_elem[1][1:-1]:
                                        chars1.add(c)
                                else:
                                    valid = False
                                    break
                            else:
                                valid = False
                                break
                        if valid and concat_str:
                            strings1.append(concat_str)
                        else:
                            return False, False
                    else:
                        return False, False
                else:
                    return False, False
        else:
            if re_expr1[1][0] == 'str.to_re' and isinstance(re_expr1[1][1], str):
                if re_expr1[1][1].startswith('"') and re_expr1[1][1].endswith('"'):
                    s = re_expr1[1][1][1:-1]
                    strings1.append(s)
                    for c in s:
                        chars1.add(c)
                else:
                    return False, False
            elif re_expr1[1][0] == 're.++':
                concat_str = ""
                valid = True
                for sub_elem in re_expr1[1][1:]:
                    if isinstance(sub_elem, list) and sub_elem[0] == 'str.to_re' and isinstance(sub_elem[1], str):
                        if sub_elem[1].startswith('"') and sub_elem[1].endswith('"'):
                            concat_str += sub_elem[1][1:-1]
                            for c in sub_elem[1][1:-1]:
                                chars1.add(c)
                        else:
                            valid = False
                            break
                    else:
                        valid = False
                        break
                if valid and concat_str:
                    strings1.append(concat_str)
                else:
                    return False, False
            else:
                return False, False
                
        strings2 = []
        chars2 = set()
        if re_expr2[1][0] == 're.union':
            for elem in re_expr2[1][1:]:
                if isinstance(elem, list):
                    if elem[0] == 'str.to_re' and isinstance(elem[1], str):
                        if elem[1].startswith('"') and elem[1].endswith('"'):
                            s = elem[1][1:-1]
                            strings2.append(s)
                            for c in s:
                                chars2.add(c)
                        else:
                            return False, False
                    elif elem[0] == 're.++':
                        concat_str = ""
                        valid = True
                        for sub_elem in elem[1:]:
                            if isinstance(sub_elem, list) and sub_elem[0] == 'str.to_re' and isinstance(sub_elem[1], str):
                                if sub_elem[1].startswith('"') and sub_elem[1].endswith('"'):
                                    concat_str += sub_elem[1][1:-1]
                                    for c in sub_elem[1][1:-1]:
                                        chars2.add(c)
                                else:
                                    valid = False
                                    break
                            else:
                                valid = False
                                break
                        if valid and concat_str:
                            strings2.append(concat_str)
                        else:
                            return False, False
                    else:
                        return False, False
                else:
                    return False, False
        else:
            if re_expr2[1][0] == 'str.to_re' and isinstance(re_expr2[1][1], str):
                if re_expr2[1][1].startswith('"') and re_expr2[1][1].endswith('"'):
                    s = re_expr2[1][1][1:-1]
                    strings2.append(s)
                    for c in s:
                        chars2.add(c)
                else:
                    return False, False
            elif re_expr2[1][0] == 're.++':
                concat_str = ""
                valid = True
                for sub_elem in re_expr2[1][1:]:
                    if isinstance(sub_elem, list) and sub_elem[0] == 'str.to_re' and isinstance(sub_elem[1], str):
                        if sub_elem[1].startswith('"') and sub_elem[1].endswith('"'):
                            concat_str += sub_elem[1][1:-1]
                            for c in sub_elem[1][1:-1]:
                                chars2.add(c)
                        else:
                            valid = False
                            break
                    else:
                        valid = False
                        break
                if valid and concat_str:
                    strings2.append(concat_str)
                else:
                    return False, False
            else:
                return False, False
                
        def can_be_constructed(target, building_blocks, memo=None):
            if memo is None:
                memo = {}
            if target in memo:
                return memo[target]
            if target == "":
                return True
            for block in building_blocks:
                if target.startswith(block):
                    if can_be_constructed(target[len(block):], building_blocks, memo):
                        memo[target] = True
                        return True
            memo[target] = False
            return False
            
        expr1_contains_expr2 = all(can_be_constructed(s2, strings1) for s2 in strings2)
        expr2_contains_expr1 = all(can_be_constructed(s1, strings2) for s1 in strings1)
        
        res = expr1_contains_expr2 or expr2_contains_expr1
        phase = expr2_contains_expr1
        return res, phase

    def can_be_empty(self, re_expr):
        if not re_expr or len(re_expr) == 0:
            return True
        if re_expr[0] == 'str.to_re':
            return re_expr[1] == '""'
        elif re_expr[0] == 're.++':
            return all(self.can_be_empty(elem) for elem in re_expr[1:])
        elif re_expr[0] == 're.union':
            return any(self.can_be_empty(elem) for elem in re_expr[1:])
        elif re_expr[0] == 're.*':
            return True
        return False

    def get_variables(self, str_expr):
        vars_found = set()
        if isinstance(str_expr, str) and str_expr.startswith('x'):
            vars_found.add(str_expr)
        elif isinstance(str_expr, list):
            for e in str_expr:
                vars_found.update(self.get_variables(e))
        return vars_found
    
    def get_chars(self, expr):
        if isinstance(expr, str):
            if expr.startswith('"') and expr.endswith('"'):
                return set(expr[1:-1])
            elif expr.startswith('x'):
                var = self.info_manager.get_var(expr)
                if var and hasattr(var, 'allow') and var.allow is not None:
                    return var.allow
                return set()
            return set()
        if not isinstance(expr, list) or not expr:
            return set()
        op = expr[0]
        if op == 'str.++':
            result = set()
            for part in expr[1:]:
                result.update(self.get_chars(part))
            return result
        elif op == 'str.to_re':
            if len(expr) > 1:
                return self.get_chars(expr[1])
            return set()
        elif op == 're.union':
            result = set()
            for part in expr[1:]:
                result.update(self.get_chars(part))
            return result
        elif op in ['re.*', 're.+']:
            return self.get_chars(expr[1])
        elif op == 're.++':
            result = set()
            for part in expr[1:]:
                result.update(self.get_chars(part))
            return result
        elif op == 're.range' and len(expr) > 2:
            start_char = expr[1]
            end_char = expr[2]
            if isinstance(start_char, str) and len(start_char) == 1 and isinstance(end_char, str) and len(end_char) == 1:
                return set(chr(i) for i in range(ord(start_char), ord(end_char) + 1))
        return set()

    def get_parikh_image(self, expr, is_regex=False):
        if isinstance(expr, str):
            if expr.startswith('"') and len(expr) > 2:
                result = {}
                for char in expr[1:-1]:
                    result[char] = result.get(char, 0) + 1
                return result
            return {}
        if not isinstance(expr, list) or not expr:
            return {}
        if is_regex:
            if len(expr) <= 0:
                return {}
            op = expr[0]
            result = {}
            if op == 'str.to_re' and len(expr) > 1:
                return self.get_parikh_image(expr[1], False)
            elif op == 're.++':
                for sub_expr in expr[1:]:
                    sub_result = self.get_parikh_image(sub_expr, True)
                    for char, count in sub_result.items():
                        result[char] = result.get(char, 0) + count
            elif op == 're.union' and len(expr) > 1:
                result = self.get_parikh_image(expr[1], True)
                for sub_expr in expr[2:]:
                    sub_result = self.get_parikh_image(sub_expr, True)
                    chars_to_remove = []
                    for char in result:
                        if char in sub_result:
                            result[char] = min(result[char], sub_result[char])
                        else:
                            chars_to_remove.append(char)
                    for char in chars_to_remove:
                        result.pop(char)
            elif op == 're.+':
                return self.get_parikh_image(expr[1], True)
            return result
        constants = {}
        for e in expr:
            sub_constants = self.get_parikh_image(e, is_regex)
            for char, count in sub_constants.items():
                constants[char] = constants.get(char, 0) + count
        return constants

    def get_arrange_chars(self, allowed_chars, length):
        if not allowed_chars or length <= 0:
            return []
        results = []
        def generate_arrangements(current, remain_len):
            if remain_len == 0:
                if len(current) == 0:
                    results.append(['str.to_re', '""'])
                elif len(current) == 1:
                    results.append(['str.to_re', f'"{current}"'])
                else:
                    expr = ['re.++']
                    for c in current:
                        expr.append(['str.to_re', f'"{c}"'])
                    results.append(expr)
                return
            for c in allowed_chars:
                generate_arrangements(current + c, remain_len - 1)
        generate_arrangements("", length)
        return results

    def get_index_constant_must_in_pattern(self, re_expr, constant):
        indices = self.get_index_constant_in_pattern(re_expr, constant)
        if not indices:
            return []
        if len(indices) == 1:
            return indices
        must_contain_indices = []
        for i in indices:
            if self.is_must_match(re_expr[i], constant):
                must_contain_indices.append(i)
        return must_contain_indices
    
    def get_index_constant_in_pattern(self, re_expr, constant):
        if not isinstance(re_expr, list) or not re_expr:
            return None
        indices = []
        for i, sub_expr in enumerate(re_expr):
            if self.is_contain_constant(sub_expr, constant):
                indices.append(i)
        return indices
    
    def get_deploy_pattern(self, re_expr, constant, mode='once'):
        if not isinstance(re_expr, list):
            return None
        if not re_expr:
            return None
        op = re_expr[0]
        if op in ['str.to_re', 're.++']:
            result = self.get_filted_pattern(re_expr, constant, mode)
            if result:
                return [[], result, []]
            return None
        elif op == 're.union':
            filtered_elements = []
            for element in re_expr[1:]:
                result = self.get_filted_pattern(element, constant, mode)
                if result:
                    filtered_elements.append(result)
            if not filtered_elements:
                return None
            filtered_pattern = ['re.union'] + filtered_elements
            return [[], filtered_pattern, []]
        elif op == 're.range':
            if constant >= re_expr[1] and constant <= re_expr[2]:
                return [[], constant, []]
            return None
        elif op == 're.*':
            inner_result = self.get_deploy_pattern(re_expr[1], constant, mode)
            if inner_result is None:
                return None
            return [re_expr, inner_result[1], re_expr]
        return None

    def get_filted_pattern(self, re_expr, constant, mode='once'):
        def remove_kleene_and_union(re_expr, constant):
            re_expr = re_expr[1] if re_expr[0] == 're.*' else re_expr
            if re_expr[0] == 're.union':
                filtered_elements = []
                for sub_expr in re_expr[1:]:
                    if isinstance(sub_expr, list) and self.is_contain_constant(sub_expr, constant):
                        filtered_elements.append(sub_expr)
                if len(filtered_elements) == 1:
                    return filtered_elements[0]
                if filtered_elements:
                    return ['re.union'] + filtered_elements
            return re_expr

        if self.is_direct_match(re_expr, constant):
            return re_expr
        re_expr = re_expr[1:] if re_expr[0] == 're.++' else re_expr
        new_pattern = []
        if mode == 'once':
            indices = self.get_index_constant_must_in_pattern(re_expr, constant)
            if len(indices) != 1:
                return None
            index = indices[0]
            indices = [i for i in self.get_index_constant_in_pattern(re_expr, constant) if i != index]
            for i in range(len(re_expr)):
                if i in indices:
                    continue
                elif i == index:
                    new_pattern.append(remove_kleene_and_union(re_expr[i], constant))
                else:
                    new_pattern.append(re_expr[i])
            return self.normalize_expr(new_pattern, is_regex=True)
        elif mode == 'first':
            indices = self.get_index_constant_in_pattern(re_expr, constant)
            if indices is None:
                return None
            for index in indices:
                new_sub_pattern = []
                for i in range(len(re_expr)):
                    if i < index and not self.can_be_empty(re_expr[i]):
                        break
                    elif i == index:
                        new_sub_pattern.append(remove_kleene_and_union(re_expr[i], constant))
                    else:
                        new_sub_pattern.append(re_expr[i])
                if new_sub_pattern:
                    new_pattern.append(self.normalize_expr(new_sub_pattern, is_regex=True))
            if not new_pattern:
                return None
            if len(new_pattern) == 1:
                return new_pattern[0]
            return ['re.union'] + new_pattern
    
    def get_split_pattern(self, str_expr, re_expr, constant_index, constant_in_index):
        left_left = self.normalize_expr(str_expr[:constant_index])
        left_mid = str_expr[constant_index]
        left_right = self.normalize_expr(str_expr[constant_index+1:])
        right_left = re_expr[:constant_in_index]
        right_mid = re_expr[constant_in_index]
        right_right = re_expr[constant_in_index+1:]
        deploy_pattern = self.get_deploy_pattern(right_mid, left_mid, mode='once')
        if not deploy_pattern:
            return None
        left_sides, right_sides = self.get_sides_pattern(deploy_pattern[1], left_mid)
        left_left_list = []
        left_right_list = []
        for left_side in left_sides:
            right_left_norm = self.normalize_expr(right_left + [deploy_pattern[0]] + [left_side], is_regex=True)
            left_left_list.append(['str.in_re', left_left, right_left_norm])
        for right_side in right_sides:
            right_right_norm = self.normalize_expr([right_side] + [deploy_pattern[2]] + right_right, is_regex=True)
            left_right_list.append(['str.in_re', left_right, right_right_norm])
        paired_list = list(zip(left_left_list, left_right_list))
        return paired_list

    def get_sides_pattern(self, re_expr, constant):
        if self.is_direct_match(re_expr, constant):
            return [['str.to_re', '""']], [['str.to_re', '""']]
        if isinstance(re_expr, list) and re_expr and re_expr[0] == 're.++':
            left_parts = []
            right_parts = []
            for i, part in enumerate(re_expr[1:], 1):
                if self.is_direct_match(part, constant):
                    left_segment = re_expr[1:i]
                    right_segment = re_expr[i+1:] if i+1 < len(re_expr) else []
                    if not left_segment:
                        left_parts.append(['str.to_re', '""'])
                    elif len(left_segment) == 1:
                        left_parts.append(left_segment[0])
                    else:
                        left_parts.append(['re.++'] + left_segment)
                    if not right_segment:
                        right_parts.append(['str.to_re', '""'])
                    elif len(right_segment) == 1:
                        right_parts.append(right_segment[0])
                    else:
                        right_parts.append(['re.++'] + right_segment)
                    break
            if left_parts and right_parts:
                return left_parts, right_parts
        if isinstance(re_expr, list) and re_expr and re_expr[0] == 're.union':
            left_parts = []
            right_parts = []
            for option in re_expr[1:]:
                if isinstance(option, list) and option and option[0] == 're.++':
                    option_left, option_right = self.get_sides_pattern(option, constant)
                    left_parts.extend(option_left)
                    right_parts.extend(option_right)
                elif self.is_direct_match(option, constant):
                    left_parts.append(['str.to_re', '""'])
                    right_parts.append(['str.to_re', '""'])
            if left_parts and right_parts:
                return left_parts, right_parts
        return [['str.to_re', '""']], [['str.to_re', '""']]

    def get_reverse_pattern(self, expr):
        if not expr or len(expr) == 0:
            return expr
        if isinstance(expr, str):
            if expr.startswith('"') and expr.endswith('"'):
                inner_str = expr[1:-1]
                reversed_str = inner_str[::-1]
                return f'"{reversed_str}"'
            return expr
        if expr[0] == 'str.to_re':
            if expr[1].startswith('"') and expr[1].endswith('"'):
                inner_str = expr[1][1:-1]
                reversed_str = inner_str[::-1]
                return ['str.to_re', f'"{reversed_str}"']
            return expr
        elif expr[0] in ['re.++', 'str.++']:
            reversed_elements = [self.get_reverse_pattern(elem) for elem in expr[1:]]
            reversed_elements.reverse()
            return [expr[0]] + reversed_elements
        elif expr[0] == 're.union':
            return ['re.union'] + [self.get_reverse_pattern(elem) for elem in expr[1:]]
        elif expr[0] == 're.*':
            return ['re.*', self.get_reverse_pattern(expr[1])]
        elif expr[0] == 're.range':
            return expr
        elif isinstance(expr, list):
            reversed_list = []
            for item in expr:
                if isinstance(item, str) and item.startswith('"') and item.endswith('"'):
                    inner_str = item[1:-1]
                    reversed_str = inner_str[::-1]
                    reversed_list.append(f'"{reversed_str}"')
                elif isinstance(item, list):
                    reversed_list.append(self.get_reverse_pattern(item))
                else:
                    reversed_list.append(item)
            reversed_list.reverse()
            return reversed_list
        return expr

    def get_remove_pattern(self, str_expr, re_expr, constant_in_index):
        constant = str_expr[0]
        left_norm = self.normalize_expr(str_expr[1:])
        right_left = self.normalize_expr(re_expr[:constant_in_index], is_regex=True)
        right_mid = re_expr[constant_in_index]
        right_right = re_expr[constant_in_index+1:]
        if not self.can_be_empty(right_left):
            logging.debug2(f"{Parser.to_str(right_left)} can't be empty")
            return []
        deploy_pattern = self.get_deploy_pattern(right_mid, constant, mode='first')
        if not deploy_pattern:
            return []
        _, right_side = self.get_sides_pattern(deploy_pattern[1], constant)
        result = []
        for right_part in right_side:
            right_norm = self.normalize_expr([right_part] + [deploy_pattern[2]] + right_right, is_regex=True)
            result.append(['str.in_re', left_norm, right_norm])
        return result

    def get_index_unique_constant(self, expr, unique_char):
        if not isinstance(expr, list):
            return None
        for i, e in enumerate(expr):
            if isinstance(e, str) and e.startswith('"'):
                char = e[1:-1]
                if char == unique_char:
                    return i
        return None

    def get_equal_expr(self, lit1, lit2):
        if isinstance(lit2, int):
            if 0 <= lit2 < len(self.info_manager.literals):
                lit2 = self.info_manager.literals[lit2]
            else:
                return None
        if lit1.type != 'string' or not isinstance(lit1.expr, list) or lit1.expr[0] != 'str.in_re':
            return None
        left_expr1, right_expr1 = lit1.expr[1], lit1.expr[2]
        vars_found1 = self.get_variables(left_expr1)
        if len(vars_found1) != 1:
            return None
        var_name1 = next(iter(vars_found1))
        if isinstance(lit2.expr, list) and lit2.expr[0] == '=':
            if len(lit2.expr) < 3:
                return None
            left_eq = lit2.expr[1]
            right_eq = lit2.expr[2]
            if left_eq == var_name1 and isinstance(right_eq, list) and right_eq[0] == 'str.++':
                return ['str.in_re', right_eq, right_expr1]
            else:
                return None
        if not isinstance(lit2.expr, list) or lit2.expr[0] != 'str.in_re':
            return None
        left_expr2 = lit2.expr[1]
        if not isinstance(left_expr2, list) or left_expr2[0] != 'str.++':
            return None
        if isinstance(left_expr1, str) and left_expr1 == var_name1:
            return ['str.in_re', left_expr2, right_expr1]
        return None

    def normalize_expr(self, expr, is_regex=False):
        if not expr:
            return ['str.to_re', '""'] if is_regex else '""'
        if len(expr) == 1:
            return expr[0]
        concat_op = 're.++' if is_regex else 'str.++'
        result = [concat_op]
        for item in expr:
            if isinstance(item, list) and item and item[0] == concat_op:
                result.extend(item[1:])
            else:
                result.append(item)
        return result
