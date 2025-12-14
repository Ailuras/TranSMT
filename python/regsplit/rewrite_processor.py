"""
Rewrite processor for SMT regex expressions.

Handles regex expression normalization, filtering, and transformations.
"""
from .parser import Parser


class RewriteProcessor:
    """Processor for rewriting and normalizing regex expressions."""
    
    def __init__(self, no_expand_union=False):
        self.no_expand_union = no_expand_union

    def extract_vars(self, exp):
        vars_found = set()
        if isinstance(exp, str) and exp.startswith('x'):
            vars_found.add(exp)
        elif isinstance(exp, list):
            for e in exp:
                vars_found.update(self.extract_vars(e))
        return vars_found

    def extract_chars(self, exp):
        chars = set()
        if isinstance(exp, str) and exp.startswith('"'):
            chars.update(exp[1:-1])
        elif isinstance(exp, list) and exp:
            op = exp[0]
            if op == 'not':
                return self.extract_chars(exp[1])
            elif len(exp) >= 3 and op == 're.range':
                start, end = exp[1][1:-1], exp[2][1:-1]
                chars.update(chr(c) for c in range(ord(start), ord(end) + 1))
            elif op in ['re.++', 're.union', 're.*', 're.+']:
                for e in exp[1:]:
                    chars.update(self.extract_chars(e))
            elif op == 'str.in_re' and len(exp) >= 3:
                chars.update(self.extract_chars(exp[2]))
            else:
                for e in exp:
                    chars.update(self.extract_chars(e))
        return chars

    def remove_tabu_chars(self, expr, allowed_chars):
        def optimize_range(start, end, allowed):
            start_code = ord(start)
            end_code = ord(end)
            valid_codes = [ord(c) for c in allowed if start_code <= ord(c) <= end_code]
            if not valid_codes:
                return None
            valid_codes.sort()
            ranges = []
            range_start = valid_codes[0]
            range_end = range_start
            for code in valid_codes[1:]:
                if code == range_end + 1:
                    range_end = code
                else:
                    if range_start == range_end:
                        ranges.append(['str.to_re', f'"{chr(range_start)}"'])
                    else:
                        ranges.append(['re.range', f'"{chr(range_start)}"', f'"{chr(range_end)}"'])
                    range_start = code
                    range_end = code
            if range_start == range_end:
                ranges.append(['str.to_re', f'"{chr(range_start)}"'])
            else:
                ranges.append(['re.range', f'"{chr(range_start)}"', f'"{chr(range_end)}"'])
            if len(ranges) == 1:
                return ranges[0]
            else:
                return ['re.union'] + ranges

        def process_expr(e):
            if not isinstance(e, list):
                if isinstance(e, str) and e.startswith('"'):
                    char = e[1:-1]
                    if not char:
                        return e, True
                    return e, all(c in allowed_chars for c in char)
                return e, True
            if not e:
                return ['str.to_re', '""'], True
            op = e[0]
            if op == 'str.to_re' and len(e) > 1:
                if isinstance(e[1], str) and e[1].startswith('"'):
                    char = e[1][1:-1]
                    if not char:
                        return e, True
                    return e, all(c in allowed_chars for c in char)
                return e, True
            elif op == 're.range' and len(e) == 3:
                start, end = e[1][1:-1], e[2][1:-1]
                chars_in_range = set(chr(c) for c in range(ord(start), ord(end) + 1))
                intersection = chars_in_range.intersection(allowed_chars)
                if not intersection:
                    return None, False
                if len(intersection) == len(chars_in_range):
                    return e, True
                optimized = optimize_range(start, end, allowed_chars)
                if optimized:
                    return optimized, True
                return None, False
            elif op == 're.++':
                filtered = []
                is_valid = True
                for sub_e in e[1:]:
                    sub_result, sub_valid = process_expr(sub_e)
                    if not sub_valid:
                        is_valid = False
                        break
                    filtered.append(sub_result)
                if not is_valid:
                    return None, False
                if not filtered:
                    return ['str.to_re', '""'], True
                if len(filtered) == 1:
                    return filtered[0], True
                return ['re.++'] + filtered, True
            elif op == 're.union':
                filtered = []
                for sub_e in e[1:]:
                    sub_result, sub_valid = process_expr(sub_e)
                    if sub_valid and sub_result is not None:
                        filtered.append(sub_result)
                if not filtered:
                    return None, False
                if len(filtered) == 1:
                    return filtered[0], True
                return ['re.union'] + filtered, True
            elif op in ['re.*', 're.+']:
                body_result, body_valid = process_expr(e[1])
                if not body_valid or body_result is None:
                    if op == 're.*':
                        return ['str.to_re', '""'], True
                    else:  # re.+
                        return None, False
                return [op, body_result], True
            processed_parts = []
            all_valid = True
            for part in e[1:]:
                part_result, part_valid = process_expr(part)
                if not part_valid:
                    all_valid = False
                processed_parts.append(part_result)
            return [op] + processed_parts, all_valid

        result, valid = process_expr(expr)
        return result if valid else None

    def remove_redundant_constants(self, expr):
        if not isinstance(expr, list):
            return expr
        if not expr:
            return expr
        op = expr[0]
        if op == 're.union':
            seen_constants = {}
            filtered = []
            for e in expr[1:]:
                e_simplified = self.remove_redundant_constants(e)
                if isinstance(e_simplified, list) and e_simplified and e_simplified[0] == 'str.to_re':
                    const_val = str(e_simplified)
                    if const_val not in seen_constants:
                        seen_constants[const_val] = True
                        filtered.append(e_simplified)
                else:
                    filtered.append(e_simplified)
            if not filtered:
                return ['str.to_re', '""']
            if len(filtered) == 1:
                return filtered[0]
            return ['re.union'] + filtered
        elif op == 're.++':
            filtered = []
            for e in expr[1:]:
                e_simplified = self.remove_redundant_constants(e)
                if e_simplified != ['str.to_re', '""']:
                    filtered.append(e_simplified)
            if not filtered:
                return ['str.to_re', '""']
            if len(filtered) == 1:
                return filtered[0]
            return ['re.++'] + filtered
        elif op in ['re.*', 're.+']:
            body = self.remove_redundant_constants(expr[1])
            if body == ['str.to_re', '""']:
                if op == 're.*':
                    return ['str.to_re', '""']
                else:  # re.+
                    return ['str.to_re', '""']
            if isinstance(body, list) and body and body[0] in ['re.*', 're.+']:
                if op == 're.*':
                    return ['re.*', body[1]]
                elif op == 're.+' and body[0] == 're.+':
                    return ['re.+', body[1]]
            return [op, body]
        return [op] + [self.remove_redundant_constants(e) for e in expr[1:]]

    def remove_empty_strings(self, expr):
        if not isinstance(expr, list):
            return expr
        if not expr:
            return expr
        op = expr[0]
        if op == 're.++':
            filtered = []
            for e in expr[1:]:
                e_simplified = self.remove_empty_strings(e)
                if e_simplified == ['str.to_re', '""']:
                    continue
                if isinstance(e_simplified, list) and e_simplified and e_simplified[0] == 're.*' and e_simplified[1] == ['str.to_re', '""']:
                    continue
                filtered.append(e_simplified)
            if not filtered:
                return ['str.to_re', '""']
            if len(filtered) == 1:
                return filtered[0]
            return ['re.++'] + filtered
        elif op == 're.union':
            filtered = []
            seen_empty = False
            for e in expr[1:]:
                e_simplified = self.remove_empty_strings(e)
                if e_simplified == ['str.to_re', '""']:
                    if not seen_empty:
                        seen_empty = True
                        filtered.append(e_simplified)
                else:
                    filtered.append(e_simplified)
            if not filtered:
                return ['str.to_re', '""']
            if len(filtered) == 1:
                return filtered[0]
            return ['re.union'] + filtered
        elif op in ['re.*', 're.+']:
            body = self.remove_empty_strings(expr[1])
            if body == ['str.to_re', '""']:
                if op == 're.*':
                    return ['str.to_re', '""']
                else:  # re.+
                    return ['str.to_re', '""']
            return [op, body]
        return [op] + [self.remove_empty_strings(e) for e in expr[1:]]

    def reorder_union(self, expr):
        if not isinstance(expr, list):
            return expr
        if not expr:
            return expr
        op = expr[0]
        if op == 're.range':
            start_char = expr[1][1:-1]
            end_char = expr[2][1:-1]
            if start_char == end_char:
                return ['str.to_re', f'"{start_char}"']
            else:
                range_elements = []
                for char_code in range(ord(start_char), ord(end_char) + 1):
                    char = chr(char_code)
                    range_elements.append(['str.to_re', f'"{char}"'])
                if len(range_elements) == 1:
                    return range_elements[0]
                return ['re.union'] + range_elements
        elif op == 're.union':
            str_to_re_elements = []
            str_to_re_seen = set()
            other_elements = []
            for e in expr[1:]:
                processed_e = self.reorder_union(e)
                if isinstance(processed_e, list) and processed_e and processed_e[0] == 'str.to_re':
                    str_repr = str(processed_e)
                    if str_repr not in str_to_re_seen:
                        str_to_re_seen.add(str_repr)
                        str_to_re_elements.append(processed_e)
                elif isinstance(processed_e, list) and processed_e and processed_e[0] == 're.union':
                    for sub_e in processed_e[1:]:
                        if isinstance(sub_e, list) and sub_e and sub_e[0] == 'str.to_re':
                            str_repr = str(sub_e)
                            if str_repr not in str_to_re_seen:
                                str_to_re_seen.add(str_repr)
                                str_to_re_elements.append(sub_e)
                        else:
                            other_elements.append(sub_e)
                else:
                    other_elements.append(processed_e)
            str_to_re_elements.sort(key=lambda x: (len(x[1]) - 2, x[1]))
            other_elements.sort(key=lambda x: Parser.to_str(x))
            sorted_elements = str_to_re_elements + other_elements
            if not sorted_elements:
                return ['str.to_re', '""']
            if len(sorted_elements) == 1:
                return sorted_elements[0]
            return ['re.union'] + sorted_elements
        elif op in ['re.*', 're.+']:
            inner = self.reorder_union(expr[1])
            if isinstance(inner, list) and inner and inner[0] == 're.range':
                union_elements = self.reorder_union(inner)
                return [op, union_elements]
            return [op, inner]
        else:
            processed_parts = []
            for e in expr[1:]:
                processed_e = self.reorder_union(e)
                processed_parts.append(processed_e)
            return [op] + processed_parts

    def merge_kleene_star(self, expr):
        if not isinstance(expr, list):
            return expr
        if not expr:
            return expr
        op = expr[0]
        if op == 're.++':
            parts = [self.merge_kleene_star(part) for part in expr[1:]]
            groups = []
            current_kleene_group = []
            for part in parts:
                if isinstance(part, list) and part and part[0] in ['re.*', 're.+']:
                    current_kleene_group.append(part)
                else:
                    if current_kleene_group:
                        groups.append(('kleene', current_kleene_group))
                        current_kleene_group = []
                    groups.append(('other', part))
            if current_kleene_group:
                groups.append(('kleene', current_kleene_group))
            result = []
            for group_type, group_content in groups:
                if group_type == 'other':
                    result.append(group_content)
                else:
                    if len(group_content) == 1:
                        result.append(group_content[0])
                    else:
                        char_sets = []
                        for i, kleene in enumerate(group_content):
                            chars = self._get_chars_from_regex(kleene[1])
                            char_sets.append((i, kleene, chars))
                        all_chars = set()
                        for _, _, chars in char_sets:
                            all_chars.update(chars)
                        found_superset = False
                        char_sets.sort(key=lambda x: (-len(x[2]), x[0]))
                        for i, kleene, chars in char_sets:
                            if chars == all_chars:
                                result.append(kleene)
                                found_superset = True
                                break
                        if not found_superset:
                            char_sets.sort(key=lambda x: x[0])
                            for _, kleene, _ in char_sets:
                                result.append(kleene)
            if not result:
                return ['str.to_re', '""']
            if len(result) == 1:
                return result[0]
            return ['re.++'] + result
        elif op == 're.union':
            parts = [self.merge_kleene_star(part) for part in expr[1:]]
            return ['re.union'] + parts
        elif op in ['re.*', 're.+']:
            inner = self.merge_kleene_star(expr[1])
            return [op, inner]
        return [op] + [self.merge_kleene_star(part) for part in expr[1:]]

    def rebuild_single_char_expr(self, expr):
        if not isinstance(expr, list):
            return expr
        if not expr:
            return expr
        op = expr[0]
        if op == 're.++':
            result = []
            for part in expr[1:]:
                rebuilt_part = self.rebuild_single_char_expr(part)
                if rebuilt_part != ['str.to_re', '""']:
                    result.append(rebuilt_part)
            if not result:
                return ['str.to_re', '""']
            if len(result) == 1:
                return result[0]
            constant_parts = []
            other_parts = []
            for part in result:
                if isinstance(part, list) and part and part[0] == 'str.to_re' and len(part) > 1 and isinstance(part[1], str) and part[1].startswith('"'):
                    constant_parts.append(part)
                else:
                    other_parts.append(part)
            constant_parts.sort(key=lambda x: (len(x[1]) - 2, x[1]))
            other_parts.sort(key=lambda x: Parser.to_str(x))
            sorted_result = constant_parts + other_parts
            return ['re.++'] + sorted_result
        elif op == 're.union':
            kleene_parts = {}
            parts = []
            for part in expr[1:]:
                rebuilt_part = self.rebuild_single_char_expr(part)
                if rebuilt_part == ['str.to_re', '""']:
                    continue
                if isinstance(rebuilt_part, list) and rebuilt_part and rebuilt_part[0] in ['re.*', 're.+']:
                    part_key = str(rebuilt_part[1])
                    if part_key in kleene_parts:
                        continue
                    kleene_parts[part_key] = rebuilt_part
                    parts.append(rebuilt_part)
                else:
                    parts.append(rebuilt_part)
            if not parts:
                return ['str.to_re', '""']
            if len(parts) == 1:
                return parts[0]
            return ['re.union'] + parts
        elif op in ['re.*', 're.+']:
            inner = self.rebuild_single_char_expr(expr[1])
            if inner == ['str.to_re', '""']:
                if op == 're.*':
                    return ['str.to_re', '""']
                else:
                    return ['str.to_re', '""']
            if isinstance(inner, list) and inner and inner[0] == 're.union':
                separate_parts = []
                for part in inner[1:]:
                    separate_parts.append([op, part])
                if len(separate_parts) == 1:
                    return separate_parts[0]
                return ['re.union'] + separate_parts
            return [op, inner]
        elif op == 'str.to_re':
            if len(expr) > 1:
                return expr
            return ['str.to_re', '""']
        return [op] + [self.rebuild_single_char_expr(e) for e in expr[1:]]

    def split_string_constants(self, expr):
        if not isinstance(expr, list) or not expr:
            if isinstance(expr, str) and expr.startswith('"') and len(expr) > 2:
                content = expr[1:-1]
                if len(content) > 1:
                    chars = [f'"{c}"' for c in content]
                    return ['str.++'] + chars
            return expr
        h = expr[0]
        if h == 'str.to_re':
            if len(expr) == 2:
                if isinstance(expr[1], str) and expr[1].startswith('"') and len(expr[1]) > 2:
                    content = expr[1][1:-1]
                    if len(content) > 1:
                        char_to_re = [['str.to_re', f'"{c}"'] for c in content]
                        return ['re.++'] + char_to_re
                    return expr
                inner = self.split_string_constants(expr[1])
                if isinstance(inner, list) and inner and inner[0] == 'str.++':
                    char_to_re = [['str.to_re', part] for part in inner[1:]]
                    return ['re.++'] + char_to_re
            return [h, self.split_string_constants(expr[1])]
        return [h] + [self.split_string_constants(e) for e in expr[1:]]
    
    def remove_re_nesting(self, expr):
        if not isinstance(expr, list) or not expr:
            return expr
        h = expr[0]
        if h in ['re.++', 're.union', 'str.++']:
            merged = [h]
            for sub in expr[1:]:
                simplified = self.remove_re_nesting(sub)
                if isinstance(simplified, list) and simplified and simplified[0] == h:
                    merged.extend(simplified[1:])
                else:
                    merged.append(simplified)
            if h == 're.union':
                result = merged
                for i in range(1, len(merged)):
                    if isinstance(merged[i], list) and merged[i] and merged[i][0] == 're.++':
                        re_cat = merged[i]
                        for j in range(len(re_cat) - 1, 0, -1):
                            if isinstance(re_cat[j], list) and re_cat[j] and re_cat[j][0] == 're.union':
                                union_parts = re_cat[j][1:]
                                new_cats = []
                                for part in union_parts:
                                    new_cat = re_cat[1:j] + [part] + re_cat[j+1:]
                                    if len(new_cat) > 1:
                                        new_cats.append(['re.++'] + new_cat)
                                    else:
                                        new_cats.append(new_cat[0])
                                result = ['re.union']
                                for item in merged[1:i]:
                                    result.append(item)
                                result.extend(new_cats)
                                for item in merged[i+1:]:
                                    result.append(item)
                                return self.remove_re_nesting(result)
                return result
            return merged
        elif h in ['re.*', 're.+']:
            body = self.remove_re_nesting(expr[1])
            if isinstance(body, list) and body and body[0] == 're.union':
                for i in range(1, len(body)):
                    if isinstance(body[i], list) and body[i] and body[i][0] == 're.++':
                        re_cat = body[i]
                        for j in range(len(re_cat) - 1, 0, -1):
                            if isinstance(re_cat[j], list) and re_cat[j] and re_cat[j][0] == 're.union':
                                union_parts = re_cat[j][1:]
                                new_cats = []
                                for part in union_parts:
                                    new_cat = re_cat[1:j] + [part] + re_cat[j+1:]
                                    if len(new_cat) > 1:
                                        new_cats.append(['re.++'] + new_cat)
                                    else:
                                        new_cats.append(new_cat[0])
                                new_union = ['re.union']
                                for item in body[1:i]:
                                    new_union.append(item)
                                new_union.extend(new_cats)
                                for item in body[i+1:]:
                                    new_union.append(item)
                                return [h, self.remove_re_nesting(new_union)]
            return [h, body]
        return [h] + [self.remove_re_nesting(e) for e in expr[1:]]
        
    def deploy_union_in_kleene(self, expr):
        if self.no_expand_union:
            return expr
        if not isinstance(expr, list) or not expr:
            return expr
        if isinstance(expr, str):
            return expr
        op = expr[0]
        if op == 'str.to_re':
            return expr
        elif op == 're.range':
            return expr
        elif op == 're.union':
            result = []
            for sub_expr in expr[1:]:
                sub_result = self.deploy_union_in_kleene(sub_expr)
                if isinstance(sub_result, list) and sub_result and sub_result[0] == 're.union':
                    result.extend(sub_result[1:])
                else:
                    result.append(sub_result)
            if not result:
                return ['str.to_re', '""']
            if len(result) == 1:
                return result[0]
            return ['re.union'] + result
        elif op == 're.++':
            parts = []
            for part in expr[1:]:
                sub_result = self.deploy_union_in_kleene(part)
                if isinstance(sub_result, list) and sub_result and sub_result[0] == 're.union':
                    parts.append(sub_result[1:])
                else:
                    parts.append([sub_result])
            if not parts:
                return ['str.to_re', '""']
            result = self._cartesian_product_concat(parts)
            if len(result) == 1:
                return result[0]
            return ['re.union'] + result
        elif op in ['re.*', 're.+']:
            inner = self.deploy_union_in_kleene(expr[1])
            return [op, inner]
        return [op] + [self.deploy_union_in_kleene(e) for e in expr[1:]]

    def _cartesian_product_concat(self, parts_list):
        if not parts_list:
            return [['str.to_re', '""']]

        def recursive_concat(index, current_concat):
            if index == len(parts_list):
                if len(current_concat) == 0:
                    return [['str.to_re', '""']]
                elif len(current_concat) == 1:
                    return [current_concat[0]]
                else:
                    return [['re.++'] + current_concat]
            result = []
            for part in parts_list[index]:
                new_concat = current_concat.copy()
                if part != ['str.to_re', '""']:
                    if isinstance(part, list) and part and part[0] == 're.++':
                        new_concat.extend(part[1:])
                    else:
                        new_concat.append(part)
                result.extend(recursive_concat(index + 1, new_concat))
            return result

        return recursive_concat(0, [])
    
    def _get_chars_from_regex(self, expr):
        if not isinstance(expr, list):
            return set()
        if not expr:
            return set()
        op = expr[0]
        if op == 'str.to_re':
            if len(expr) > 1 and isinstance(expr[1], str) and expr[1].startswith('"') and expr[1].endswith('"'):
                s = expr[1][1:-1]
                return set(s)
            return set()
        elif op == 're.union':
            result = set()
            for part in expr[1:]:
                result.update(self._get_chars_from_regex(part))
            return result
        elif op in ['re.*', 're.+']:
            return self._get_chars_from_regex(expr[1])
        elif op == 're.++':
            result = set()
            for part in expr[1:]:
                result.update(self._get_chars_from_regex(part))
            return result
        return set()
