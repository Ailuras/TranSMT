#include "transmt_extension.h"
#include "transmt_experiment_log.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <random>
#include <string>
#include "util/z3_exception.h"
#include <set>
#include <unordered_map>

#include "ast/ast_pp.h"
#include "ast/rewriter/expr_safe_replace.h"
#include "ast/rewriter/th_rewriter.h"

namespace smt::noodler {

namespace {

constexpr unsigned max_path_generator_image_length = 1u << 16;

const char* producer_name(transmt_producer producer) {
    switch (producer) {
    case transmt_producer::parikh:
        return "parikh";
    case transmt_producer::factor:
        return "factor";
    case transmt_producer::witness:
        return "witness";
    case transmt_producer::path:
        return "path";
    case transmt_producer::local:
        return "local";
    case transmt_producer::count:
        break;
    }
    return "invalid";
}

unsigned explicit_character_occurrences(
    const seq_util& seq,
    expr* expression,
    unsigned character) {
    zstring literal;
    if (seq.str.is_string(expression, literal)) {
        unsigned count = 0;
        for (unsigned index = 0; index < literal.length(); ++index) {
            count += literal[index] == character;
        }
        return count;
    }
    if (!seq.str.is_concat(expression)) {
        return 0;
    }
    unsigned count = 0;
    for (expr* argument : *to_app(expression)) {
        count += explicit_character_occurrences(seq, argument, character);
    }
    return count;
}

bool has_explicit_literal_substring(
    const seq_util& seq,
    expr* expression,
    const zstring& substring) {
    zstring literal;
    if (seq.str.is_string(expression, literal)) {
        return literal.contains(substring);
    }
    if (!seq.str.is_concat(expression)) {
        return false;
    }
    for (expr* argument : *to_app(expression)) {
        if (has_explicit_literal_substring(seq, argument, substring)) {
            return true;
        }
    }
    return false;
}

bool contains_replace_all(const seq_util& seq, expr* expression) {
    if (!is_app(expression)) {
        return false;
    }
    if (seq.str.is_replace_all(expression)) {
        return true;
    }
    for (expr* argument : *to_app(expression)) {
        if (contains_replace_all(seq, argument)) {
            return true;
        }
    }
    return false;
}

void append_unique_string(
    std::vector<zstring>& values,
    const zstring& candidate) {
    if (candidate.empty()
        || std::find(values.begin(), values.end(), candidate) != values.end()) {
        return;
    }
    values.push_back(candidate);
}

bool replace_all_single_character_bounded(
    const zstring& input,
    const zstring& pattern,
    const zstring& replacement,
    zstring& output) {
    if (pattern.length() != 1) {
        return false;
    }
    output.reset();
    for (unsigned index = 0; index < input.length(); ++index) {
        // Scan only the original input of this rule. Inserted characters are
        // processed by later rules, not recursively by the current replace_all.
        if (input[index] == pattern[0]) {
            if (replacement.length()
                > max_path_generator_image_length - output.length()) {
                // Path equalities are optional: exceeding the concrete-image
                // budget must fail closed instead of risking a guessed result.
                return false;
            }
            output += replacement;
        } else {
            if (output.length() == max_path_generator_image_length) {
                return false;
            }
            output += zstring(input[index]);
        }
    }
    return true;
}

void flatten_conjunction(ast_manager& manager, expr* expression, ptr_vector<expr>& atoms) {
    if (!manager.is_and(expression)) {
        atoms.push_back(expression);
        return;
    }
    for (expr* argument : *to_app(expression)) {
        flatten_conjunction(manager, argument, atoms);
    }
}

void flatten_concat(const seq_util& seq, expr* expression, ptr_vector<expr>& components) {
    if (!seq.str.is_concat(expression)) {
        components.push_back(expression);
        return;
    }
    for (expr* argument : *to_app(expression)) {
        flatten_concat(seq, argument, components);
    }
}

expr* find_asserted_not_contains(
    ast_manager& manager,
    const seq_util& seq,
    const ptr_vector<expr>& atoms,
    expr* subject,
    expr* needle) {
    for (expr* atom : atoms) {
        if (!manager.is_not(atom)) {
            continue;
        }
        expr* inner = to_app(atom)->get_arg(0);
        if (seq.str.is_contains(inner)
            && to_app(inner)->get_arg(0) == subject
            && to_app(inner)->get_arg(1) == needle) {
            return atom;
        }
    }
    return nullptr;
}

bool is_exact_length_of(const seq_util& seq, expr* expression, expr* string_term) {
    expr* length_arg = nullptr;
    return seq.str.is_length(expression, length_arg) && length_arg == string_term;
}

bool is_exact_deleted_marker_length(
    const seq_util& seq,
    expr* expression,
    expr* transformed,
    expr* marker) {
    expr* length_arg = nullptr;
    if (!seq.str.is_length(expression, length_arg)) {
        return false;
    }
    expr* input = nullptr;
    expr* pattern = nullptr;
    expr* replacement = nullptr;
    zstring replacement_value;
    return seq.str.is_replace_all(length_arg, input, pattern, replacement)
        && input == transformed && pattern == marker
        && seq.str.is_string(replacement, replacement_value)
        && replacement_value.empty();
}

bool is_negative_deleted_marker_length(
    const seq_util& seq,
    const arith_util& arith,
    expr* expression,
    expr* transformed,
    expr* marker) {
    if (!arith.is_mul(expression) || to_app(expression)->get_num_args() != 2) {
        return false;
    }
    expr* left = to_app(expression)->get_arg(0);
    expr* right = to_app(expression)->get_arg(1);
    rational coefficient;
    return (arith.is_numeral(left, coefficient) && coefficient.is_minus_one()
            && is_exact_deleted_marker_length(
                seq, right, transformed, marker))
        || (arith.is_numeral(right, coefficient) && coefficient.is_minus_one()
            && is_exact_deleted_marker_length(
                seq, left, transformed, marker));
}

bool get_unsigned_numeral(
    const arith_util& arith,
    expr* expression,
    unsigned& value);

bool get_marker_count_offset(
    ast_manager& manager,
    const seq_util& seq,
    const arith_util& arith,
    expr* expression,
    expr* transformed,
    expr* marker,
    unsigned& offset) {
    expr* condition = nullptr;
    expr* then_branch = nullptr;
    expr* else_branch = nullptr;
    unsigned zero = 0;
    if (manager.is_ite(expression, condition, then_branch, else_branch)) {
        if (get_unsigned_numeral(arith, then_branch, zero) && zero == 0) {
            return get_marker_count_offset(
                manager,
                seq,
                arith,
                else_branch,
                transformed,
                marker,
                offset);
        }
        if (get_unsigned_numeral(arith, else_branch, zero) && zero == 0) {
            return get_marker_count_offset(
                manager,
                seq,
                arith,
                then_branch,
                transformed,
                marker,
                offset);
        }
    }
    if (arith.is_sub(expression) && to_app(expression)->get_num_args() == 2
        && is_exact_length_of(
            seq, to_app(expression)->get_arg(0), transformed)
        && is_exact_deleted_marker_length(
            seq, to_app(expression)->get_arg(1), transformed, marker)) {
        offset = 0;
        return true;
    }
    if (!arith.is_add(expression)) {
        return false;
    }

    bool found_length = false;
    bool found_deleted = false;
    bool found_nested_count = false;
    unsigned total_offset = 0;
    for (expr* argument : *to_app(expression)) {
        unsigned numeral = 0;
        unsigned nested_offset = 0;
        if (get_unsigned_numeral(arith, argument, numeral)) {
            total_offset += numeral;
        } else if (!found_length
                   && is_exact_length_of(seq, argument, transformed)) {
            found_length = true;
        } else if (!found_deleted
                   && is_negative_deleted_marker_length(
                       seq, arith, argument, transformed, marker)) {
            found_deleted = true;
        } else if (!found_nested_count
                   && get_marker_count_offset(
                       manager,
                       seq,
                       arith,
                       argument,
                       transformed,
                       marker,
                       nested_offset)) {
            found_nested_count = true;
            total_offset += nested_offset;
        } else {
            return false;
        }
    }
    if ((found_length && found_deleted) || found_nested_count) {
        offset = total_offset;
        return true;
    }
    return false;
}

bool get_unsigned_numeral(const arith_util& arith, expr* expression, unsigned& value) {
    rational numeral;
    if (!arith.is_numeral(expression, numeral) || !numeral.is_unsigned()) {
        return false;
    }
    value = numeral.get_unsigned();
    return true;
}

bool is_string_symbol(const seq_util& seq, expr* expression) {
    if (!is_app(expression) || to_app(expression)->get_num_args() != 0
        || !seq.is_string(expression->get_sort())) {
        return false;
    }
    zstring literal;
    return !seq.str.is_string(expression, literal);
}

expr* find_string_alias(
    std::unordered_map<expr*, expr*>& parents,
    expr* symbol) {
    auto [position, inserted] = parents.emplace(symbol, symbol);
    if (inserted || position->second == symbol) {
        return symbol;
    }
    position->second = find_string_alias(parents, position->second);
    return position->second;
}

void merge_string_aliases(
    std::unordered_map<expr*, expr*>& parents,
    expr* left,
    expr* right) {
    expr* left_root = find_string_alias(parents, left);
    expr* right_root = find_string_alias(parents, right);
    if (left_root != right_root) {
        parents[right_root] = left_root;
    }
}

bool collect_regex_union_characters(
    const seq_util& seq,
    expr* regex,
    std::set<unsigned>& characters) {
    if (seq.re.is_union(regex)) {
        for (expr* argument : *to_app(regex)) {
            if (!collect_regex_union_characters(seq, argument, characters)) {
                return false;
            }
        }
        return true;
    }

    expr* string_term = nullptr;
    zstring literal;
    if (!seq.re.is_to_re(regex, string_term)
        || !seq.str.is_string(string_term, literal)
        || literal.length() != 1) {
        return false;
    }
    characters.insert(literal[0]);
    return true;
}

bool get_positive_regex_character_class(
    const seq_util& seq,
    expr* atom,
    expr*& subject,
    std::set<unsigned>& characters) {
    expr* regex = nullptr;
    expr* body = nullptr;
    return seq.str.is_in_re(atom, subject, regex)
        && seq.re.is_plus(regex, body)
        && collect_regex_union_characters(seq, body, characters)
        && !characters.empty();
}

struct literal_replace_definition {
    expr* output;
    expr* input;
    zstring pattern;
    zstring replacement;
    expr* premise;

    literal_replace_definition(
        expr* output,
        expr* input,
        const zstring& pattern,
        const zstring& replacement,
        expr* premise)
        : output(output),
          input(input),
          pattern(pattern),
          replacement(replacement),
          premise(premise) {
    }
};

struct literal_replace_step {
    zstring pattern;
    zstring replacement;
    expr* premise;

    literal_replace_step(
        const zstring& pattern,
        const zstring& replacement,
        expr* premise)
        : pattern(pattern), replacement(replacement), premise(premise) {
    }
};

struct literal_replace_chain {
    expr* output = nullptr;
    expr* source = nullptr;
    std::vector<literal_replace_step> steps;
};

bool build_literal_replace_chain(
    const seq_util& seq,
    expr* output,
    expr* inline_premise,
    const std::vector<literal_replace_definition>& definitions,
    const std::unordered_map<expr*, unsigned>& definition_indices,
    literal_replace_chain& chain) {
    constexpr unsigned max_chain_length = 8;
    std::unordered_set<expr*> visited;
    expr* current = output;
    chain.output = output;
    while (true) {
        expr* input = nullptr;
        expr* pattern_term = nullptr;
        expr* replacement_term = nullptr;
        zstring pattern;
        zstring replacement;
        if (seq.str.is_replace_all(
                current,
                input,
                pattern_term,
                replacement_term)) {
            if (!seq.str.is_string(pattern_term, pattern)
                || !seq.str.is_string(replacement_term, replacement)
                || pattern.length() != 1
                || !visited.insert(current).second
                || chain.steps.size() == max_chain_length) {
                return false;
            }
            chain.steps.emplace_back(pattern, replacement, inline_premise);
            current = input;
            continue;
        }

        auto position = definition_indices.find(current);
        if (position == definition_indices.end()) {
            break;
        }
        if (!visited.insert(current).second
            || chain.steps.size() == max_chain_length) {
            return false;
        }
        const literal_replace_definition& definition =
            definitions[position->second];
        chain.steps.emplace_back(
            definition.pattern,
            definition.replacement,
            definition.premise);
        current = definition.input;
    }
    if (chain.steps.empty()) {
        return false;
    }
    std::reverse(chain.steps.begin(), chain.steps.end());
    chain.source = current;
    return true;
}

unsigned character_occurrences(const zstring& value, unsigned character) {
    unsigned count = 0;
    for (unsigned index = 0; index < value.length(); ++index) {
        count += value[index] == character;
    }
    return count;
}

bool contains_any_character(
    const zstring& value,
    const std::set<unsigned>& characters) {
    for (unsigned index = 0; index < value.length(); ++index) {
        if (characters.find(value[index]) != characters.end()) {
            return true;
        }
    }
    return false;
}

using parikh_delta = std::array<std::int64_t, 2>;

std::int64_t determinant(
    const parikh_delta& left,
    const parikh_delta& right) {
    return left[0] * right[1] - left[1] * right[0];
}

bool has_nonzero_nonnegative_kernel(
    const std::array<parikh_delta, 3>& deltas) {
    // In rank two, the cross product spans the integer kernel; in rank one,
    // feasibility reduces to a zero column or two columns on opposite rays.
    std::array<std::int64_t, 3> kernel{
        determinant(deltas[1], deltas[2]),
        determinant(deltas[2], deltas[0]),
        determinant(deltas[0], deltas[1]),
    };
    bool rank_at_most_one = std::all_of(
        kernel.begin(), kernel.end(), [](std::int64_t value) {
            return value == 0;
        });
    if (!rank_at_most_one) {
        bool nonnegative = std::all_of(
            kernel.begin(), kernel.end(), [](std::int64_t value) {
                return value >= 0;
            });
        bool nonpositive = std::all_of(
            kernel.begin(), kernel.end(), [](std::int64_t value) {
                return value <= 0;
            });
        return nonnegative || nonpositive;
    }

    for (const parikh_delta& delta : deltas) {
        if (delta[0] == 0 && delta[1] == 0) {
            return true;
        }
    }
    for (unsigned left = 0; left < deltas.size(); ++left) {
        for (unsigned right = left + 1; right < deltas.size(); ++right) {
            if (determinant(deltas[left], deltas[right]) != 0) {
                continue;
            }
            if (deltas[left][0] * deltas[right][0] < 0
                || deltas[left][1] * deltas[right][1] < 0) {
                return true;
            }
        }
    }
    return false;
}

expr_ref integer_sum(
    ast_manager& manager,
    arith_util& arith,
    const expr_ref_vector& terms) {
    if (terms.empty()) {
        return expr_ref(arith.mk_int(0), manager);
    }
    if (terms.size() == 1) {
        return expr_ref(terms.get(0), manager);
    }
    return expr_ref(arith.mk_add(terms), manager);
}

unsigned selector_at(unsigned code, unsigned length, unsigned index, unsigned count) {
    for (unsigned i = index + 1; i < length; ++i) code /= count;
    return code % count;
}

unsigned spanning_gram_occurrences(
    const std::vector<zstring>& tiles,
    unsigned selector_code,
    unsigned selector_length,
    const zstring& gram) {
    unsigned first_tile = selector_at(selector_code, selector_length, 0, tiles.size());
    zstring combined;
    unsigned last_tile_offset = 0;
    for (unsigned index = 0; index < selector_length; ++index) {
        if (index + 1 == selector_length) {
            last_tile_offset = combined.length();
        }
        combined = combined
            + tiles[selector_at(selector_code, selector_length, index, tiles.size())];
    }

    unsigned count = 0;
    for (unsigned start = 0; start < tiles[first_tile].length(); ++start) {
        unsigned end = start + gram.length();
        if (end <= last_tile_offset || end > combined.length()) {
            continue;
        }
        bool matches = true;
        for (unsigned offset = 0; offset < gram.length(); ++offset) {
            if (combined[start + offset] != gram[offset]) {
                matches = false;
                break;
            }
        }
        count += matches;
    }
    return count;
}

expr_ref build_pcp_kgram_abstraction(
    ast_manager& manager,
    arith_util& arith,
    const std::vector<zstring>& top_tiles,
    const std::vector<zstring>& bottom_tiles,
    const std::vector<unsigned>& output_alphabet,
    unsigned pcp_kgram_order) {
    const unsigned pcp_selector_count = top_tiles.size();
    const unsigned output_alphabet_size = output_alphabet.size();
    std::vector<unsigned> powers(pcp_kgram_order + 1, 1);
    for (unsigned i = 1; i <= pcp_kgram_order; ++i)
        powers[i] = powers[i - 1] * pcp_selector_count;
    std::vector<unsigned> occurrence_offsets(pcp_kgram_order + 1);
    std::vector<unsigned> prefix_offsets(pcp_kgram_order + 1);
    std::vector<unsigned> exact_offsets(pcp_kgram_order + 1);
    unsigned occurrence_count = 0;
    unsigned prefix_count = 0;
    unsigned exact_count = 0;
    for (unsigned length = 1; length <= pcp_kgram_order; ++length) {
        occurrence_offsets[length] = occurrence_count;
        occurrence_count += powers[length];
        if (length < pcp_kgram_order) {
            prefix_offsets[length] = prefix_count;
            prefix_count += powers[length];
        }
        if (length + 1 < pcp_kgram_order) {
            exact_offsets[length] = exact_count;
            exact_count += powers[length];
        }
    }

    expr_ref_vector occurrences(manager);
    expr_ref_vector prefixes(manager);
    expr_ref_vector suffixes(manager);
    expr_ref_vector exact_lengths(manager);
    auto add_fresh_integers = [&](expr_ref_vector& variables,
                                  unsigned count,
                                  const char* prefix) {
        for (unsigned index = 0; index < count; ++index) {
            variables.push_back(
                manager.mk_fresh_const(prefix, arith.mk_int()));
        }
    };
    add_fresh_integers(occurrences, occurrence_count, "transmt_pcp_occ");
    add_fresh_integers(prefixes, prefix_count, "transmt_pcp_prefix");
    add_fresh_integers(suffixes, prefix_count, "transmt_pcp_suffix");
    add_fresh_integers(exact_lengths, exact_count, "transmt_pcp_exact");

    auto occurrence = [&](unsigned length, unsigned code) -> expr* {
        return occurrences.get(occurrence_offsets[length] + code);
    };
    auto prefix = [&](unsigned length, unsigned code) -> expr* {
        return prefixes.get(prefix_offsets[length] + code);
    };
    auto suffix = [&](unsigned length, unsigned code) -> expr* {
        return suffixes.get(prefix_offsets[length] + code);
    };
    auto exact = [&](unsigned length, unsigned code) -> expr* {
        return exact_lengths.get(exact_offsets[length] + code);
    };
    auto sum_slice = [&](const expr_ref_vector& variables,
                         unsigned offset,
                         unsigned count) {
        expr_ref_vector terms(manager);
        for (unsigned index = 0; index < count; ++index) {
            terms.push_back(variables.get(offset + index));
        }
        return integer_sum(manager, arith, terms);
    };

    expr_ref_vector constraints(manager);
    expr_ref zero(arith.mk_int(0), manager);
    expr_ref one(arith.mk_int(1), manager);
    for (expr* variable : occurrences) {
        constraints.push_back(arith.mk_ge(variable, zero));
    }
    for (expr* variable : prefixes) {
        constraints.push_back(arith.mk_ge(variable, zero));
        constraints.push_back(arith.mk_le(variable, one));
    }
    for (expr* variable : suffixes) {
        constraints.push_back(arith.mk_ge(variable, zero));
        constraints.push_back(arith.mk_le(variable, one));
    }
    for (expr* variable : exact_lengths) {
        constraints.push_back(arith.mk_ge(variable, zero));
        constraints.push_back(arith.mk_le(variable, one));
    }

    if (pcp_kgram_order == 1) {
        expr_ref total = sum_slice(occurrences, 0, pcp_selector_count);
        constraints.push_back(arith.mk_ge(total, one));
    } else {
    expr_ref prefix_one = sum_slice(
        prefixes, prefix_offsets[1], powers[1]);
    expr_ref suffix_one = sum_slice(
        suffixes, prefix_offsets[1], powers[1]);
    constraints.push_back(manager.mk_eq(prefix_one, one));
    constraints.push_back(manager.mk_eq(suffix_one, one));
    }

    for (unsigned length = 1; length + 1 < pcp_kgram_order; ++length) {
        expr_ref current_prefix = sum_slice(
            prefixes, prefix_offsets[length], powers[length]);
        expr_ref next_prefix = sum_slice(
            prefixes,
            prefix_offsets[length + 1],
            powers[length + 1]);
        expr_ref next_suffix = sum_slice(
            suffixes,
            prefix_offsets[length + 1],
            powers[length + 1]);
        expr_ref current_exact = sum_slice(
            exact_lengths, exact_offsets[length], powers[length]);
        constraints.push_back(arith.mk_le(next_prefix, current_prefix));
        constraints.push_back(manager.mk_eq(next_suffix, next_prefix));
        constraints.push_back(manager.mk_eq(
            arith.mk_add(current_exact, next_prefix),
            current_prefix));

        for (unsigned code = 0; code < powers[length]; ++code) {
            expr_ref_vector prefix_terms(manager);
            expr_ref_vector suffix_terms(manager);
            prefix_terms.push_back(exact(length, code));
            suffix_terms.push_back(exact(length, code));
            for (unsigned selector = 0;
                 selector < pcp_selector_count;
                 ++selector) {
                prefix_terms.push_back(prefix(
                    length + 1,
                    code * pcp_selector_count + selector));
                suffix_terms.push_back(suffix(
                    length + 1,
                    selector * powers[length] + code));
            }
            expr_ref prefix_sum = integer_sum(manager, arith, prefix_terms);
            expr_ref suffix_sum = integer_sum(manager, arith, suffix_terms);
            constraints.push_back(
                manager.mk_eq(prefix(length, code), prefix_sum));
            constraints.push_back(
                manager.mk_eq(suffix(length, code), suffix_sum));
        }
    }

    for (unsigned length = 1; length < pcp_kgram_order; ++length) {
        for (unsigned code = 0; code < powers[length]; ++code) {
            expr_ref_vector incoming(manager);
            expr_ref_vector outgoing(manager);
            incoming.push_back(prefix(length, code));
            outgoing.push_back(suffix(length, code));
            for (unsigned selector = 0;
                 selector < pcp_selector_count;
                 ++selector) {
                incoming.push_back(occurrence(
                    length + 1,
                    selector * powers[length] + code));
                outgoing.push_back(occurrence(
                    length + 1,
                    code * pcp_selector_count + selector));
            }
            expr_ref incoming_sum = integer_sum(manager, arith, incoming);
            expr_ref outgoing_sum = integer_sum(manager, arith, outgoing);
            constraints.push_back(
                manager.mk_eq(occurrence(length, code), incoming_sum));
            constraints.push_back(
                manager.mk_eq(occurrence(length, code), outgoing_sum));
        }
    }

    for (unsigned width = 1; width <= pcp_kgram_order; ++width) {
        unsigned gram_count = 1;
        for (unsigned index = 0; index < width; ++index) {
            gram_count *= output_alphabet_size;
        }
        for (unsigned gram_code = 0; gram_code < gram_count; ++gram_code) {
            std::vector<unsigned> gram_characters(width);
            unsigned remaining_code = gram_code;
            for (unsigned index = width; index > 0; --index) {
                gram_characters[index - 1] = output_alphabet[
                    remaining_code % output_alphabet_size];
                remaining_code /= output_alphabet_size;
            }
            zstring gram(width, gram_characters.data());
            expr_ref_vector balance_terms(manager);
            for (unsigned selector_length = 1;
                 selector_length <= width;
                 ++selector_length) {
                for (unsigned selector_code = 0;
                     selector_code < powers[selector_length];
                     ++selector_code) {
                    int delta = static_cast<int>(spanning_gram_occurrences(
                                    top_tiles,
                                    selector_code,
                                    selector_length,
                                    gram))
                        - static_cast<int>(spanning_gram_occurrences(
                            bottom_tiles,
                            selector_code,
                            selector_length,
                            gram));
                    if (delta == 0) {
                        continue;
                    }
                    expr* variable = occurrence(
                        selector_length, selector_code);
                    if (delta == 1) {
                        balance_terms.push_back(variable);
                    } else {
                        balance_terms.push_back(arith.mk_mul(
                            arith.mk_int(delta), variable));
                    }
                }
            }
            if (!balance_terms.empty()) {
                expr_ref balance = integer_sum(
                    manager, arith, balance_terms);
                constraints.push_back(manager.mk_eq(balance, zero));
            }
        }
    }

    transmt_experiment_log("pcp-encoding", "selectors=" + std::to_string(pcp_selector_count) + " alphabet=" + std::to_string(output_alphabet_size) + " k=" + std::to_string(pcp_kgram_order) + " variables=" + std::to_string(occurrence_count + 2 * prefix_count + exact_count) + " constraints=" + std::to_string(constraints.size()));
    return expr_ref(manager.mk_and(constraints), manager);
}

}

transmt_extension::transmt_extension(
    ast_manager& manager,
    const transmt_options& options)
    : m_manager(manager),
      m_seq(manager),
      m_arith(manager),
      m_options(options),
      m_replace_all_terms(manager) {
    const char* enabled = std::getenv("TRANSMT_EXPERIMENT_ENABLE");
    if (enabled == nullptr || std::string(enabled) != "1") return;
    auto read = [](const char* suffix, unsigned value, unsigned lo, unsigned hi) {
        std::string name = std::string("TRANSMT_EXPERIMENT_") + suffix;
        const char* text = std::getenv(name.c_str());
        if (text == nullptr) return value;
        if (*text == '\0' || *text == '-') throw default_exception("Invalid " + name);
        char* end = nullptr;
        unsigned long parsed = std::strtoul(text, &end, 10);
        if (*end != '\0' || parsed < lo || parsed > hi)
            throw default_exception("Invalid " + name);
        return static_cast<unsigned>(parsed);
    };
    m_options.witness_budget = read("BUDGET", 16, 1, 256);
    m_options.witness_length = read("WORD_LENGTH", 32, 1, 4096);
    m_options.witness_order = read("ORDER", 0, 0, 2);
    m_options.witness_seed = read("SEED", 1, 0, 1000000000);
    m_options.witness_inverse = read("INVERSE", 1, 0, 1);
    m_options.witness_relaxed_entry = read("RELAX_ENTRY", 0, 0, 1);
    m_options.pcp_selectors = read("SELECTORS", 3, 2, 5);
    m_options.pcp_output_symbols = read("OUTPUT_SYMBOLS", 2, 1, 4);
    m_options.pcp_order = read("K", 4, 1, 5);
    m_options.auxiliary_timeout_ms = read("AUX_MS", 2000, 1, 60000);
}

void transmt_extension::mark_recognized(transmt_producer producer) {
    transmt_producer_progress& progress =
        m_producer_progress[static_cast<std::size_t>(producer)];
    if (progress.recognized) {
        return;
    }
    progress.recognized = true;
    TRACE(transmt,
          tout << "transmt-event producer=" << producer_name(producer)
               << " state=recognized\n";);
}

void transmt_extension::mark_attempted(transmt_producer producer) {
    mark_recognized(producer);
    transmt_producer_progress& progress =
        m_producer_progress[static_cast<std::size_t>(producer)];
    if (progress.attempted) {
        return;
    }
    progress.attempted = true;
    TRACE(transmt,
          tout << "transmt-event producer=" << producer_name(producer)
               << " state=attempted\n";);
}

void transmt_extension::mark_produced(transmt_producer producer) {
    mark_attempted(producer);
    transmt_producer_progress& progress =
        m_producer_progress[static_cast<std::size_t>(producer)];
    if (progress.produced) {
        return;
    }
    progress.produced = true;
    TRACE(transmt,
          tout << "transmt-event producer=" << producer_name(producer)
               << " state=produced\n";);
}

void transmt_extension::mark_consumed(transmt_producer producer) {
    mark_produced(producer);
    transmt_producer_progress& progress =
        m_producer_progress[static_cast<std::size_t>(producer)];
    if (progress.consumed) {
        return;
    }
    progress.consumed = true;
    TRACE(transmt,
          tout << "transmt-event producer=" << producer_name(producer)
               << " state=consumed\n";);
}

void transmt_extension::push_scope() {
    transmt_experiment_log("scope-push", std::to_string(m_term_scope_limits.size() + 1));
    m_term_scope_limits.push_back(m_replace_all_terms.size());
    m_processed_scope_limits.push_back(m_processed_terms);
}

void transmt_extension::pop_scope(unsigned num_scopes) {
    transmt_experiment_log("scope-pop", std::to_string(num_scopes));
    if (num_scopes == 0) {
        return;
    }
    SASSERT(num_scopes <= m_term_scope_limits.size());
    unsigned new_scope_count = m_term_scope_limits.size() - num_scopes;
    unsigned new_term_count = m_term_scope_limits.get(new_scope_count);
    for (unsigned index = m_replace_all_terms.size(); index > new_term_count; --index) {
        m_seen_replace_all_terms.remove(m_replace_all_terms.get(index - 1));
    }
    m_replace_all_terms.shrink(new_term_count);
    m_processed_terms = m_processed_scope_limits.get(new_scope_count);
    m_term_scope_limits.shrink(new_scope_count);
    m_processed_scope_limits.shrink(new_scope_count);
}

void transmt_extension::reset() {
    m_replace_all_terms.reset();
    m_seen_replace_all_terms.reset();
    m_term_scope_limits.reset();
    m_processed_scope_limits.reset();
    m_processed_terms = 0;
    m_producer_progress = {};
    m_observed_replace_all_terms = 0;
    m_generated_lemmas = 0;
    m_local_presence_lemmas = 0;
    m_output_absence_lemmas = 0;
    m_delete_count_lemmas = 0;
    m_pcp_parikh_conflicts = 0;
    m_pcp_kgram_abstractions = 0;
    m_split_candidates = 0;
    m_transducer_candidates = 0;
    m_transducer_equalities = 0;
    m_local_length_lemmas = 0;
    m_non_chain_free_routes = 0;
    m_unhandled_non_chain_free_routes = 0;
    m_transducer_conversion_routes = 0;
    m_unhandled_transducer_conversion_routes = 0;
}

void transmt_extension::on_relevant_term(app* term) {
    if (!m_options.local_enabled()) {
        return;
    }
    observe_replace_all_term(term, true);
}

void transmt_extension::observe_replace_all_term(
    app* term,
    bool recognize_local) {
    if (!m_seq.str.is_replace_all(term)) {
        return;
    }
    if (m_seen_replace_all_terms.contains(term)) {
        if (recognize_local) {
            mark_recognized(transmt_producer::local);
        }
        return;
    }

    expr* source = nullptr;
    expr* pattern = nullptr;
    expr* replacement = nullptr;
    VERIFY(m_seq.str.is_replace_all(term, source, pattern, replacement));
    zstring pattern_value;
    zstring replacement_value;
    if (!m_seq.str.is_string(pattern, pattern_value)
        || !m_seq.str.is_string(replacement, replacement_value)
        || pattern_value.empty() || pattern_value == replacement_value) {
        return;
    }

    m_seen_replace_all_terms.insert(term);
    m_replace_all_terms.push_back(term);
    ++m_observed_replace_all_terms;
    if (recognize_local) {
        mark_recognized(transmt_producer::local);
    }
    TRACE(transmt, tout << "observed replace_all term: " << mk_pp(term, m_manager) << "\n";);
}

void transmt_extension::generate_split_candidates(
    expr* asserted,
    expr_ref_vector& candidates) {
    if (!m_options.witness_enabled()
        || candidates.size() >= m_options.witness_budget) {
        return;
    }

    ptr_vector<expr> raw_atoms;
    flatten_conjunction(m_manager, asserted, raw_atoms);
    expr_safe_replace literal_aliases(m_manager);
    for (expr* atom : raw_atoms) {
        if (!m_manager.is_eq(atom)) {
            continue;
        }
        expr* left = to_app(atom)->get_arg(0);
        expr* right = to_app(atom)->get_arg(1);
        zstring literal;
        rational numeral;
        bool right_is_literal = m_seq.str.is_string(right, literal)
            || m_arith.is_numeral(right, numeral);
        bool left_is_literal = m_seq.str.is_string(left, literal)
            || m_arith.is_numeral(left, numeral);
        if (is_app(left) && to_app(left)->get_num_args() == 0
            && left->get_sort() == right->get_sort() && right_is_literal) {
            literal_aliases.insert(left, right);
        } else if (is_app(right) && to_app(right)->get_num_args() == 0
                   && right->get_sort() == left->get_sort() && left_is_literal) {
            literal_aliases.insert(right, left);
        }
    }

    expr_ref normalized(asserted, m_manager);
    if (!literal_aliases.empty()) {
        literal_aliases(asserted, normalized);
    }

    ptr_vector<expr> pending;
    obj_hashtable<expr> visited;
    pending.push_back(normalized);
    while (!pending.empty()) {
        expr* current = pending.back();
        pending.pop_back();
        if (!is_app(current) || visited.contains(current)) {
            continue;
        }
        visited.insert(current);
        observe_replace_all_term(to_app(current), false);
        for (expr* argument : *to_app(current)) {
            pending.push_back(argument);
        }
    }

    ptr_vector<expr> atoms;
    flatten_conjunction(m_manager, normalized, atoms);
    add_split_candidates(normalized, atoms, candidates);
}

void transmt_extension::generate_transducer_candidates(
    expr* asserted,
    expr_ref_vector& candidates) {
    if (!m_options.witness_enabled()
        || candidates.size() >= m_options.witness_budget) {
        return;
    }

    th_rewriter rewriter(m_manager);
    expr_ref normalized(asserted, m_manager);
    rewriter(normalized);

    obj_hashtable<expr> transformed_outputs;
    obj_hashtable<expr> visited;
    ptr_vector<expr> pending;
    ptr_vector<expr> replace_all_terms;
    pending.push_back(normalized);
    unsigned at_count = 0;
    while (!pending.empty()) {
        expr* current = pending.back();
        pending.pop_back();
        if (!is_app(current) || visited.contains(current)) {
            continue;
        }
        visited.insert(current);
        if (m_seq.str.is_at(current)) {
            ++at_count;
        }
        if (m_seq.str.is_replace_all(current)) {
            replace_all_terms.push_back(current);
        }
        if (m_manager.is_eq(current)) {
            expr* left = to_app(current)->get_arg(0);
            expr* right = to_app(current)->get_arg(1);
            if (is_string_symbol(m_seq, left)
                && contains_replace_all(m_seq, right)) {
                transformed_outputs.insert(left);
            }
            if (is_string_symbol(m_seq, right)
                && contains_replace_all(m_seq, left)) {
                transformed_outputs.insert(right);
            }
        }
        for (expr* argument : *to_app(current)) {
            pending.push_back(argument);
        }
    }
    if ((!m_options.witness_relaxed_entry && at_count != 2) || replace_all_terms.size() < 2) {
        return;
    }
    mark_recognized(transmt_producer::witness);

    struct concrete_rule {
        zstring pattern;
        zstring replacement;
        unsigned interaction_score = 0;
    };
    std::vector<concrete_rule> rules;
    ptr_vector<expr> sources;
    obj_hashtable<expr> seen_sources;
    for (expr* term : replace_all_terms) {
        expr* source = nullptr;
        expr* pattern = nullptr;
        expr* replacement = nullptr;
        VERIFY(m_seq.str.is_replace_all(term, source, pattern, replacement));
        zstring pattern_value;
        zstring replacement_value;
        if (m_seq.str.is_string(pattern, pattern_value)
            && m_seq.str.is_string(replacement, replacement_value)
            && !pattern_value.empty()
            && pattern_value != replacement_value) {
            bool duplicate = std::any_of(
                rules.begin(),
                rules.end(),
                [&](const concrete_rule& rule) {
                    return rule.pattern == pattern_value
                        && rule.replacement == replacement_value;
                });
            if (!duplicate) {
                rules.push_back({pattern_value, replacement_value, 0});
            }
        }
        expr* chain_source = source;
        expr* nested_pattern = nullptr;
        expr* nested_replacement = nullptr;
        while (m_seq.str.is_replace_all(
            chain_source,
            source,
            nested_pattern,
            nested_replacement)) {
            chain_source = source;
        }
        if (is_string_symbol(m_seq, chain_source)
            && !transformed_outputs.contains(chain_source)
            && !seen_sources.contains(chain_source)) {
            seen_sources.insert(chain_source);
            sources.push_back(chain_source);
        }
    }
    if (sources.empty() || rules.empty()) {
        return;
    }
    mark_attempted(transmt_producer::witness);

    for (concrete_rule& rule : rules) {
        for (const concrete_rule& other : rules) {
            if (rule.pattern == other.pattern
                && rule.replacement == other.replacement) {
                continue;
            }
            if (rule.pattern == other.pattern
                || (!other.replacement.empty()
                    && rule.pattern == other.replacement)
                || (!rule.replacement.empty()
                    && rule.replacement == other.pattern)) {
                rule.interaction_score += 4;
            }
            if ((!other.replacement.empty()
                 && rule.pattern.contains(other.replacement))
                || (!rule.replacement.empty()
                    && rule.replacement.contains(other.pattern))) {
                ++rule.interaction_score;
            }
        }
    }
    if (m_options.witness_order == 0) std::stable_sort(
        rules.begin(),
        rules.end(),
        [](const concrete_rule& left, const concrete_rule& right) {
            if (left.interaction_score != right.interaction_score) {
                return left.interaction_score > right.interaction_score;
            }
            bool left_changes_length =
                left.pattern.length() != left.replacement.length();
            bool right_changes_length =
                right.pattern.length() != right.replacement.length();
            return left_changes_length && !right_changes_length;
        });

    if (m_options.witness_order == 2) {
        std::mt19937 rng(m_options.witness_seed);
        // Fisher-Yates with explicit draws for reproducibility across libraries.
        for (std::size_t i = rules.size(); i > 1; --i)
            std::swap(rules[i - 1], rules[rng() % i]);
    }
    std::vector<zstring> values;
    for (const concrete_rule& seed_rule : rules) {
        if (seed_rule.pattern.length() <= m_options.witness_length) {
            append_unique_string(values, seed_rule.pattern);
        }
        for (const concrete_rule& inverse_rule : rules) {
            if (!m_options.witness_inverse || inverse_rule.replacement.empty()
                || !seed_rule.pattern.contains(inverse_rule.replacement)) {
                continue;
            }
            zstring expanded = seed_rule.pattern.replace(
                inverse_rule.replacement,
                inverse_rule.pattern);
            if (expanded != seed_rule.pattern
                && expanded.length() <= m_options.witness_length) {
                append_unique_string(values, expanded);
            }
        }
        if (seed_rule.replacement.length() <= m_options.witness_length) {
            append_unique_string(values, seed_rule.replacement);
        }
    }

    transmt_experiment_log("witness-pool", "words=" + std::to_string(values.size()) + " sources=" + std::to_string(sources.size()) + " rules=" + std::to_string(rules.size()));
    for (expr* source : sources) {
        for (const zstring& value : values) {
            if (candidates.size() >= m_options.witness_budget) {
                return;
            }
            expr_ref literal(m_seq.str.mk_string(value), m_manager);
            expr_ref candidate(m_manager.mk_eq(source, literal), m_manager);
            candidates.push_back(candidate);
            ++m_transducer_candidates;
            mark_produced(transmt_producer::witness);
            TRACE(transmt,
                  tout << "generated transducer source candidate: "
                       << mk_pp(candidate, m_manager) << "\n";);
        }
    }
}

void transmt_extension::generate_transducer_equalities(
    expr* asserted,
    expr_ref_vector& equalities) {
    constexpr unsigned max_chain_length = 512;
    if (!m_options.path_enabled()) {
        return;
    }

    th_rewriter rewriter(m_manager);
    expr_ref normalized(asserted, m_manager);
    rewriter(normalized);

    struct homomorphic_rule {
        zstring pattern;
        zstring replacement;
    };
    struct homomorphic_relation {
        expr* input;
        expr* output;
        std::vector<homomorphic_rule> rules;
    };

    auto is_empty_equality = [&](expr* atom, expr* symbol) {
        if (!m_manager.is_eq(atom)) {
            return false;
        }
        expr* left = to_app(atom)->get_arg(0);
        expr* right = to_app(atom)->get_arg(1);
        zstring literal;
        return (left == symbol && m_seq.str.is_string(right, literal)
                && literal.empty())
            || (right == symbol && m_seq.str.is_string(left, literal)
                && literal.empty());
    };
    auto is_not_empty = [&](expr* atom, expr* symbol) {
        return m_manager.is_not(atom)
            && is_empty_equality(to_app(atom)->get_arg(0), symbol);
    };
    auto extract_chain = [&](expr* term,
                             expr*& source,
                             std::vector<homomorphic_rule>& rules) {
        expr* current = term;
        for (unsigned depth = 0; depth < max_chain_length; ++depth) {
            expr* input = nullptr;
            expr* pattern_term = nullptr;
            expr* replacement_term = nullptr;
            if (!m_seq.str.is_replace_all(
                    current, input, pattern_term, replacement_term)) {
                source = current;
                std::reverse(rules.begin(), rules.end());
                return is_string_symbol(m_seq, source) && !rules.empty();
            }
            zstring pattern;
            zstring replacement;
            if (!m_seq.str.is_string(pattern_term, pattern)
                || !m_seq.str.is_string(replacement_term, replacement)
                || pattern.length() != 1) {
                return false;
            }
            rules.push_back({pattern, replacement});
            current = input;
        }
        return false;
    };

    ptr_vector<expr> atoms;
    flatten_conjunction(m_manager, normalized, atoms);
    std::vector<homomorphic_relation> relations;
    for (expr* atom : atoms) {
        if (!m_manager.is_or(atom) || to_app(atom)->get_num_args() != 2) {
            continue;
        }
        expr* branches[] = {
            to_app(atom)->get_arg(0),
            to_app(atom)->get_arg(1),
        };
        bool matched = false;
        for (unsigned relation_branch = 0;
             relation_branch < 2 && !matched;
             ++relation_branch) {
            ptr_vector<expr> relation_atoms;
            flatten_conjunction(
                m_manager, branches[relation_branch], relation_atoms);
            for (expr* relation_atom : relation_atoms) {
                if (!m_manager.is_eq(relation_atom)) {
                    continue;
                }
                expr* left = to_app(relation_atom)->get_arg(0);
                expr* right = to_app(relation_atom)->get_arg(1);
                expr* output = nullptr;
                expr* chain = nullptr;
                if (is_string_symbol(m_seq, left)
                    && contains_replace_all(m_seq, right)) {
                    output = left;
                    chain = right;
                } else if (is_string_symbol(m_seq, right)
                           && contains_replace_all(m_seq, left)) {
                    output = right;
                    chain = left;
                } else {
                    continue;
                }

                expr* input = nullptr;
                std::vector<homomorphic_rule> rules;
                if (!extract_chain(chain, input, rules)
                    || input == output) {
                    continue;
                }
                bool input_nonempty = false;
                bool output_nonempty = false;
                for (expr* branch_atom : relation_atoms) {
                    input_nonempty |= is_not_empty(branch_atom, input);
                    output_nonempty |= is_not_empty(branch_atom, output);
                }
                ptr_vector<expr> empty_atoms;
                flatten_conjunction(
                    m_manager,
                    branches[1 - relation_branch],
                    empty_atoms);
                bool input_empty = false;
                bool output_empty = false;
                for (expr* empty_atom : empty_atoms) {
                    input_empty |= is_empty_equality(empty_atom, input);
                    output_empty |= is_empty_equality(empty_atom, output);
                }
                if (!input_nonempty || !output_nonempty
                    || !input_empty || !output_empty) {
                    continue;
                }
                relations.push_back({input, output, std::move(rules)});
                matched = true;
                break;
            }
        }
    }
    if (relations.size() < 2) {
        return;
    }

    obj_hashtable<expr> observed_outputs;
    obj_hashtable<expr> visited;
    ptr_vector<expr> pending;
    pending.push_back(normalized);
    while (!pending.empty()) {
        expr* current = pending.back();
        pending.pop_back();
        if (!is_app(current) || visited.contains(current)) {
            continue;
        }
        visited.insert(current);
        expr* subject = nullptr;
        expr* index = nullptr;
        if (m_seq.str.is_at(current, subject, index)
            && is_string_symbol(m_seq, subject)) {
            observed_outputs.insert(subject);
        }
        for (expr* argument : *to_app(current)) {
            pending.push_back(argument);
        }
    }
    if (observed_outputs.size() != 2) {
        return;
    }
    mark_recognized(transmt_producer::path);
    mark_attempted(transmt_producer::path);

    obj_hashtable<expr> relation_outputs;
    for (const homomorphic_relation& relation : relations) {
        relation_outputs.insert(relation.output);
    }

    struct path_summary {
        expr* node;
        std::vector<homomorphic_rule> rules;
        ptr_vector<expr> visited;

        path_summary(expr* node, ast_manager& manager)
            : node(node) {
            visited.push_back(node);
        }
    };
    auto apply_rules = [](const std::vector<homomorphic_rule>& rules,
                          const zstring& input,
                          zstring& result) {
        if (input.length() > max_path_generator_image_length) {
            return false;
        }
        result = input;
        for (const homomorphic_rule& rule : rules) {
            zstring next;
            if (!replace_all_single_character_bounded(
                    result, rule.pattern, rule.replacement, next)) {
                return false;
            }
            result = next;
        }
        return true;
    };
    auto equivalent = [&](const std::vector<homomorphic_rule>& left,
                          const std::vector<homomorphic_rule>& right) {
        std::vector<zstring> characters;
        for (const homomorphic_rule& rule : left) {
            append_unique_string(characters, rule.pattern);
        }
        for (const homomorphic_rule& rule : right) {
            append_unique_string(characters, rule.pattern);
        }
        for (const zstring& character : characters) {
            zstring left_image;
            zstring right_image;
            if (!apply_rules(left, character, left_image)
                || !apply_rules(right, character, right_image)
                || left_image != right_image) {
                return false;
            }
        }
        return true;
    };

    std::set<std::pair<unsigned, unsigned>> emitted_pairs;
    for (const homomorphic_relation& root_relation : relations) {
        expr* root = root_relation.input;
        if (relation_outputs.contains(root)) {
            continue;
        }
        std::vector<path_summary> queue;
        queue.emplace_back(root, m_manager);
        std::vector<path_summary> observed_paths;
        for (unsigned cursor = 0;
             cursor < queue.size() && queue.size() <= 64;
             ++cursor) {
            const path_summary current = queue[cursor];
            if (observed_outputs.contains(current.node)
                && !current.rules.empty()) {
                observed_paths.push_back(current);
            }
            for (const homomorphic_relation& relation : relations) {
                if (relation.input != current.node
                    || current.visited.contains(relation.output)) {
                    continue;
                }
                path_summary next(relation.output, m_manager);
                next.rules = current.rules;
                next.rules.insert(
                    next.rules.end(),
                    relation.rules.begin(),
                    relation.rules.end());
                next.visited = current.visited;
                next.visited.push_back(relation.output);
                queue.push_back(std::move(next));
            }
        }
        for (unsigned left_index = 0;
             left_index < observed_paths.size();
             ++left_index) {
            for (unsigned right_index = left_index + 1;
                 right_index < observed_paths.size();
                 ++right_index) {
                expr* left = observed_paths[left_index].node;
                expr* right = observed_paths[right_index].node;
                unsigned left_id = left->get_id();
                unsigned right_id = right->get_id();
                auto pair = std::minmax(left_id, right_id);
                if (left == right || emitted_pairs.contains(pair)
                    || !equivalent(
                        observed_paths[left_index].rules,
                        observed_paths[right_index].rules)) {
                    continue;
                }
                emitted_pairs.insert(pair);
                expr_ref equality(m_manager.mk_eq(left, right), m_manager);
                equalities.push_back(equality);
                ++m_transducer_equalities;
                mark_produced(transmt_producer::path);
                TRACE(transmt,
                      tout << "generated transducer homomorphism equality: "
                           << mk_pp(equality, m_manager) << "\n";);
            }
        }
    }
}

bool transmt_extension::generate_pcp_constraints(
    expr* asserted,
    expr_ref_vector& conflicts,
    expr_ref_vector& kgram_abstractions,
    expr_ref_vector& kgram_conflicts) {
    if (!m_options.parikh_enabled() && !m_options.factor_enabled()) {
        return false;
    }

    ptr_vector<expr> raw_atoms;
    flatten_conjunction(m_manager, asserted, raw_atoms);

    expr_safe_replace literal_aliases(m_manager);
    std::unordered_map<expr*, expr*> literal_values;
    ptr_vector<expr> literal_alias_premises;
    for (expr* atom : raw_atoms) {
        if (!m_manager.is_eq(atom)) {
            continue;
        }
        expr* left = to_app(atom)->get_arg(0);
        expr* right = to_app(atom)->get_arg(1);
        expr* symbol = nullptr;
        expr* literal = nullptr;
        zstring literal_value;
        if (is_string_symbol(m_seq, left)
            && m_seq.str.is_string(right, literal_value)) {
            symbol = left;
            literal = right;
        } else if (is_string_symbol(m_seq, right)
                   && m_seq.str.is_string(left, literal_value)) {
            symbol = right;
            literal = left;
        } else {
            continue;
        }

        auto [position, inserted] = literal_values.emplace(symbol, literal);
        if (!inserted && position->second != literal) {
            return false;
        }
        if (inserted) {
            literal_aliases.insert(symbol, literal);
            literal_alias_premises.push_back(atom);
        }
    }

    expr_ref_vector normalized_atoms(m_manager);
    for (expr* atom : raw_atoms) {
        expr_ref normalized(atom, m_manager);
        if (!literal_aliases.empty()) {
            literal_aliases(atom, normalized);
        }
        normalized_atoms.push_back(normalized);
    }

    struct string_equality {
        expr* left;
        expr* right;
        expr* premise;
    };
    struct positive_membership {
        expr* subject;
        std::set<unsigned> characters;
        expr* premise;
    };

    std::unordered_map<expr*, expr*> string_aliases;
    std::vector<string_equality> string_equalities;
    std::vector<literal_replace_definition> definitions;
    std::unordered_map<expr*, unsigned> definition_indices;
    std::vector<positive_membership> memberships;

    for (unsigned index = 0; index < normalized_atoms.size(); ++index) {
        expr* atom = normalized_atoms.get(index);
        expr* raw_atom = raw_atoms.get(index);
        if (m_manager.is_eq(atom)) {
            expr* left = to_app(atom)->get_arg(0);
            expr* right = to_app(atom)->get_arg(1);
            if (m_seq.is_string(left->get_sort())
                && left->get_sort() == right->get_sort()) {
                string_equalities.push_back({left, right, raw_atom});
                if (is_string_symbol(m_seq, left)
                    && is_string_symbol(m_seq, right)) {
                    merge_string_aliases(string_aliases, left, right);
                }
            }

            expr* output = nullptr;
            expr* replacement_term = nullptr;
            if (is_string_symbol(m_seq, left)
                && m_seq.str.is_replace_all(right)) {
                output = left;
                replacement_term = right;
            } else if (is_string_symbol(m_seq, right)
                       && m_seq.str.is_replace_all(left)) {
                output = right;
                replacement_term = left;
            }
            if (output != nullptr) {
                expr* input = nullptr;
                expr* pattern_term = nullptr;
                expr* replacement = nullptr;
                zstring pattern;
                zstring replacement_value;
                VERIFY(m_seq.str.is_replace_all(
                    replacement_term,
                    input,
                    pattern_term,
                    replacement));
                if (is_string_symbol(m_seq, input)
                    && m_seq.str.is_string(pattern_term, pattern)
                    && m_seq.str.is_string(replacement, replacement_value)
                    && pattern.length() == 1) {
                    if (definition_indices.find(output)
                        != definition_indices.end()) {
                        return false;
                    }
                    definition_indices.emplace(output, definitions.size());
                    definitions.emplace_back(
                        output,
                        input,
                        pattern,
                        replacement_value,
                        raw_atom);
                }
            }
        }

        expr* subject = nullptr;
        std::set<unsigned> characters;
        if (get_positive_regex_character_class(
                m_seq, atom, subject, characters)
            && is_string_symbol(m_seq, subject)) {
            memberships.push_back({subject, std::move(characters), raw_atom});
        }
    }

    TRACE(transmt,
          tout << "PCP Parikh prepass: atoms=" << raw_atoms.size()
               << ", literal-aliases=" << literal_values.size()
               << ", string-equalities=" << string_equalities.size()
               << ", replace-definitions=" << definitions.size()
               << ", positive-classes=" << memberships.size() << "\n";);

    for (const string_equality& equality : string_equalities) {
        literal_replace_chain left_chain;
        literal_replace_chain right_chain;
        if (!build_literal_replace_chain(
                m_seq,
                equality.left,
                equality.premise,
                definitions,
                definition_indices,
                left_chain)
            || !build_literal_replace_chain(
                m_seq,
                equality.right,
                equality.premise,
                definitions,
                definition_indices,
                right_chain)
            || left_chain.steps.size() != m_options.pcp_selectors
            || right_chain.steps.size() != m_options.pcp_selectors
            || find_string_alias(string_aliases, left_chain.source)
                != find_string_alias(string_aliases, right_chain.source)) {
            continue;
        }

        std::set<unsigned> patterns;
        bool compatible_chains = true;
        bool distinct_chains = false;
        for (unsigned step = 0; step < m_options.pcp_selectors; ++step) {
            const literal_replace_step& left = left_chain.steps[step];
            const literal_replace_step& right = right_chain.steps[step];
            if (left.pattern != right.pattern
                || left.pattern.length() != 1) {
                compatible_chains = false;
                break;
            }
            distinct_chains = distinct_chains
                || left.replacement != right.replacement
                || left.premise != right.premise;
            patterns.insert(left.pattern[0]);
        }
        if (!compatible_chains || !distinct_chains || patterns.size() != m_options.pcp_selectors) {
            continue;
        }

        std::set<unsigned> output_alphabet;
        for (unsigned step = 0; step < m_options.pcp_selectors; ++step) {
            const literal_replace_step& left = left_chain.steps[step];
            const literal_replace_step& right = right_chain.steps[step];
            if (left.replacement.length() > 4096
                || right.replacement.length() > 4096
                || contains_any_character(left.replacement, patterns)
                || contains_any_character(right.replacement, patterns)) {
                compatible_chains = false;
                break;
            }
            for (unsigned index = 0; index < left.replacement.length(); ++index) {
                output_alphabet.insert(left.replacement[index]);
            }
            for (unsigned index = 0; index < right.replacement.length(); ++index) {
                output_alphabet.insert(right.replacement[index]);
            }
        }
        if (!compatible_chains || output_alphabet.empty()
            || output_alphabet.size() > m_options.pcp_output_symbols) {
            continue;
        }

        const positive_membership* source_membership = nullptr;
        expr* source_root = find_string_alias(string_aliases, left_chain.source);
        for (const positive_membership& membership : memberships) {
            if (membership.characters == patterns
                && find_string_alias(string_aliases, membership.subject)
                    == source_root) {
                source_membership = &membership;
                break;
            }
        }
        if (source_membership == nullptr) {
            continue;
        }

        std::vector<unsigned> alphabet(output_alphabet.begin(), output_alphabet.end());
        std::array<parikh_delta, 3> deltas{};
        std::vector<zstring> top_tiles(m_options.pcp_selectors);
        std::vector<zstring> bottom_tiles(m_options.pcp_selectors);
        bool nonempty_tiles = true;
        bool algebraic_parikh = m_options.pcp_selectors == 3 && alphabet.size() <= 2;
        for (unsigned step = 0; step < m_options.pcp_selectors; ++step) {
            const zstring& left = left_chain.steps[step].replacement;
            const zstring& right = right_chain.steps[step].replacement;
            top_tiles[step] = left;
            bottom_tiles[step] = right;
            nonempty_tiles = nonempty_tiles && !left.empty() && !right.empty();
            if (algebraic_parikh) {
                for (unsigned dimension = 0; dimension < alphabet.size(); ++dimension) {
                    deltas[step][dimension] =
                        static_cast<std::int64_t>(character_occurrences(left, alphabet[dimension]))
                        - static_cast<std::int64_t>(character_occurrences(right, alphabet[dimension]));
                }
            }
        }
        if (m_options.parikh_enabled()) {
            mark_recognized(transmt_producer::parikh);
        }
        if (m_options.factor_enabled() && nonempty_tiles) {
            mark_recognized(transmt_producer::factor);
        }
        TRACE(transmt,
              tout << "PCP matched tiles:";
              for (unsigned step = 0; step < m_options.pcp_selectors; ++step) {
                  tout << " " << left_chain.steps[step].pattern
                       << ":" << top_tiles[step] << "/" << bottom_tiles[step];
              }
              tout << "\n";);
        expr_ref_vector premises(m_manager);
        obj_hashtable<expr> seen_premises;
        auto add_premise = [&](expr* premise) {
            if (!seen_premises.contains(premise)) {
                seen_premises.insert(premise);
                premises.push_back(premise);
            }
        };
        for (expr* premise : literal_alias_premises) {
            add_premise(premise);
        }
        for (const string_equality& alias : string_equalities) {
            add_premise(alias.premise);
        }
        for (const literal_replace_step& step : left_chain.steps) {
            add_premise(step.premise);
        }
        for (const literal_replace_step& step : right_chain.steps) {
            add_premise(step.premise);
        }
        add_premise(source_membership->premise);

        expr_ref conjunction(m_manager.mk_and(premises), m_manager);
        expr_ref conflict(m_manager.mk_not(conjunction), m_manager);

        if (m_options.parikh_enabled()) {
            mark_attempted(transmt_producer::parikh);
        }
        if (m_options.parikh_enabled() && algebraic_parikh
            && !has_nonzero_nonnegative_kernel(deltas)) {
            conflicts.push_back(conflict);
            ++m_generated_lemmas;
            ++m_pcp_parikh_conflicts;
            mark_produced(transmt_producer::parikh);
            TRACE(transmt,
                  tout << "generated PCP Parikh conflict: "
                       << mk_pp(conflict, m_manager) << "\n";);
            return true;
        }
        unsigned order = m_options.factor_enabled() && nonempty_tiles ? m_options.pcp_order : 1;
        bool generic_parikh = m_options.parikh_enabled() && !algebraic_parikh;
        if (!(m_options.factor_enabled() && nonempty_tiles) && !generic_parikh) continue;
        m_arithmetic_is_parikh = generic_parikh && !(m_options.factor_enabled() && nonempty_tiles);
        expr_ref abstraction = build_pcp_kgram_abstraction(
            m_manager, m_arith, top_tiles, bottom_tiles, alphabet, order);
        kgram_abstractions.push_back(abstraction);
        kgram_conflicts.push_back(conflict);
        ++m_pcp_kgram_abstractions;
        TRACE(transmt,
              tout << "generated PCP factor-flow abstraction with "
                   << m_options.pcp_selectors << " selectors and alphabet size "
                   << output_alphabet.size() << "\n";);
        return true;
    }
    return false;
}

void transmt_extension::before_formula_decision_procedure(
    const final_check_view& view,
    expr_ref_vector& lemmas) {
    if (!m_options.local_enabled()) {
        return;
    }
    unsigned old_size = lemmas.size();
    if (!m_replace_all_terms.empty()) {
        mark_attempted(transmt_producer::local);
    }
    for (; m_processed_terms < m_replace_all_terms.size(); ++m_processed_terms) {
        expr* term = m_replace_all_terms.get(m_processed_terms);
        expr* source = nullptr;
        expr* pattern = nullptr;
        expr* replacement = nullptr;
        VERIFY(m_seq.str.is_replace_all(term, source, pattern, replacement));

        // The first integration deliberately mirrors TranSMT's checked literal
        // replacement rule. Symbolic patterns stay with Noodler's existing
        // handling until a provenance-aware fact resolver is ported.
        zstring pattern_value;
        zstring replacement_value;
        VERIFY(m_seq.str.is_string(pattern, pattern_value));
        VERIFY(m_seq.str.is_string(replacement, replacement_value));

        // Noodler already introduces an interface variable for every nested
        // replacement. Reasserting monotonicity over the unreduced nested AST
        // bypasses that interface and leaves arithmetic with an unsupported
        // string-valued subterm.
        if (m_seq.str.is_replace_all(source)) {
            TRACE(transmt,
                  tout << "skipped nested replace_all length lemma: "
                       << mk_pp(term, m_manager) << "\n";);
            continue;
        }

        expr_ref output_length(m_seq.str.mk_length(term), m_manager);
        expr_ref input_length(m_seq.str.mk_length(source), m_manager);
        expr_ref length_lemma(m_manager);
        if (replacement_value.length() < pattern_value.length()) {
            length_lemma = m_arith.mk_le(output_length, input_length);
        } else if (replacement_value.length() > pattern_value.length()) {
            length_lemma = m_arith.mk_ge(output_length, input_length);
        } else {
            length_lemma = m_manager.mk_eq(output_length, input_length);
        }
        lemmas.push_back(length_lemma);
        ++m_generated_lemmas;
        ++m_local_length_lemmas;

        TRACE(transmt,
              tout << "generated length lemma: " << mk_pp(length_lemma, m_manager) << "\n";);

        if (pattern_value.length() == 1 && replacement_value.empty()) {
            unsigned explicit_occurrences = explicit_character_occurrences(
                m_seq, source, pattern_value[0]);
            if (explicit_occurrences > 0) {
                expr_ref removed_length(
                    m_arith.mk_sub(input_length, output_length), m_manager);
                expr_ref lower_bound(
                    m_arith.mk_ge(
                        removed_length,
                        m_arith.mk_int(explicit_occurrences)),
                    m_manager);
                lemmas.push_back(lower_bound);
                ++m_generated_lemmas;
                ++m_delete_count_lemmas;
                TRACE(transmt,
                      tout << "generated explicit deletion-count lower bound: "
                           << mk_pp(lower_bound, m_manager) << "\n";);
            }
        }
    }

    add_assertion_aware_lemmas(view, lemmas);
    if (lemmas.size() != old_size) {
        mark_produced(transmt_producer::local);
    }
}

void transmt_extension::add_assertion_aware_lemmas(
    const final_check_view& view,
    expr_ref_vector& lemmas) {
    expr_ref asserted(view.build_asserted_formulas());
    ptr_vector<expr> atoms;
    flatten_conjunction(m_manager, asserted, atoms);
    expr_ref_vector presence_predicates(m_manager);
    expr_ref_vector absence_predicates(m_manager);
    std::vector<std::vector<expr*>> presence_guards;
    std::vector<std::vector<expr*>> absence_guards;

    for (expr* atom : atoms) {
        if (m_seq.str.is_contains(atom)) {
            presence_predicates.push_back(atom);
            presence_guards.push_back({atom});
        } else if (m_manager.is_not(atom)) {
            expr* inner = to_app(atom)->get_arg(0);
            if (m_seq.str.is_contains(inner)) {
                absence_predicates.push_back(inner);
                absence_guards.push_back({atom});
            }
        }
    }

    for (expr* atom : atoms) {
        if (!m_manager.is_eq(atom)) {
            continue;
        }
        expr* left = to_app(atom)->get_arg(0);
        expr* right = to_app(atom)->get_arg(1);
        expr* replacement_term = nullptr;
        expr* output = nullptr;
        if (m_seq.str.is_replace_all(left)) {
            replacement_term = left;
            output = right;
        } else if (m_seq.str.is_replace_all(right)) {
            replacement_term = right;
            output = left;
        } else {
            continue;
        }

        expr* input = nullptr;
        expr* pattern = nullptr;
        expr* replacement = nullptr;
        VERIFY(m_seq.str.is_replace_all(
            replacement_term, input, pattern, replacement));
        zstring pattern_value;
        zstring replacement_value;
        if (!m_seq.str.is_string(pattern, pattern_value)
            || !m_seq.str.is_string(replacement, replacement_value)
            || pattern_value.empty()) {
            continue;
        }

        if (!replacement_value.empty()
            && has_explicit_literal_substring(m_seq, output, replacement_value)) {
            expr_ref output_presence(
                m_seq.str.mk_contains(replacement_term, replacement), m_manager);
            presence_predicates.push_back(output_presence);
            presence_guards.push_back({atom});
            TRACE(transmt,
                  tout << "derived asserted-output replacement presence under: "
                       << mk_pp(atom, m_manager) << "\n";);

            expr* input_replacement_absence = find_asserted_not_contains(
                m_manager, m_seq, atoms, input, replacement);
            if (input_replacement_absence != nullptr) {
                expr_ref input_presence(
                    m_seq.str.mk_contains(input, pattern), m_manager);
                presence_predicates.push_back(input_presence);
                presence_guards.push_back({atom, input_replacement_absence});
                TRACE(transmt,
                      tout << "derived asserted-input pattern presence under: "
                           << mk_pp(atom, m_manager) << " and "
                           << mk_pp(input_replacement_absence, m_manager) << "\n";);
            }
        }

        if (pattern_value.length() != 1
            || replacement_value.contains(pattern_value)) {
            continue;
        }

        expr_ref output_contains(m_seq.str.mk_contains(output, pattern), m_manager);
        absence_predicates.push_back(output_contains);
        absence_guards.push_back({atom});
        TRACE(transmt,
              tout << "derived asserted-output pattern absence under: "
                   << mk_pp(atom, m_manager) << "\n";);

        ptr_vector<expr> components;
        flatten_concat(m_seq, output, components);
        for (expr* component : components) {
            zstring literal;
            if (m_seq.str.is_string(component, literal)) {
                continue;
            }
            expr_ref component_contains(
                m_seq.str.mk_contains(component, pattern), m_manager);
            absence_predicates.push_back(component_contains);
            absence_guards.push_back({atom});
            TRACE(transmt,
                  tout << "derived asserted concat-component absence under: "
                       << mk_pp(atom, m_manager) << "\n";);
        }
    }

    for (unsigned presence_index = 0;
         presence_index < presence_predicates.size();
         ++presence_index) {
        for (unsigned absence_index = 0;
             absence_index < absence_predicates.size();
             ++absence_index) {
            if (presence_predicates.get(presence_index)
                != absence_predicates.get(absence_index)) {
                continue;
            }

            expr_ref_vector disjuncts(m_manager);
            for (expr* guard : presence_guards[presence_index]) {
                disjuncts.push_back(m_manager.mk_not(guard));
            }
            for (expr* guard : absence_guards[absence_index]) {
                disjuncts.push_back(m_manager.mk_not(guard));
            }
            expr_ref conflict(m_manager.mk_or(disjuncts), m_manager);
            lemmas.push_back(conflict);
            ++m_generated_lemmas;
            ++m_local_presence_lemmas;
            ++m_output_absence_lemmas;
            TRACE(transmt,
                  tout << "generated asserted presence/absence conflict: "
                       << mk_pp(conflict, m_manager) << "\n";);
        }
    }

    for (expr* term : m_replace_all_terms) {
        expr* source = nullptr;
        expr* pattern = nullptr;
        expr* replacement = nullptr;
        VERIFY(m_seq.str.is_replace_all(term, source, pattern, replacement));
        zstring pattern_value;
        zstring replacement_value;
        VERIFY(m_seq.str.is_string(pattern, pattern_value));
        VERIFY(m_seq.str.is_string(replacement, replacement_value));
        if (pattern_value.length() != 1 || !replacement_value.empty()) {
            continue;
        }

        expr_ref source_presence(
            m_seq.str.mk_contains(source, pattern), m_manager);
        for (unsigned fact_index = 0;
             fact_index < presence_predicates.size();
             ++fact_index) {
            if (presence_predicates.get(fact_index) != source_presence) {
                continue;
            }

            expr_ref source_length(m_seq.str.mk_length(source), m_manager);
            expr_ref output_length(m_seq.str.mk_length(term), m_manager);
            expr_ref removed_length(
                m_arith.mk_sub(source_length, output_length), m_manager);
            expr_ref lower_bound(
                m_arith.mk_ge(removed_length, m_arith.mk_int(1)), m_manager);
            expr_ref_vector disjuncts(m_manager);
            for (expr* guard : presence_guards[fact_index]) {
                disjuncts.push_back(m_manager.mk_not(guard));
            }
            disjuncts.push_back(lower_bound);
            expr_ref guarded_lower_bound(m_manager.mk_or(disjuncts), m_manager);
            lemmas.push_back(guarded_lower_bound);
            ++m_generated_lemmas;
            ++m_delete_count_lemmas;
            TRACE(transmt,
                  tout << "generated asserted deletion-count lower bound: "
                       << mk_pp(guarded_lower_bound, m_manager) << "\n";);
        }
    }
}

void transmt_extension::add_split_candidates(
    expr* asserted,
    const ptr_vector<expr>& atoms,
    expr_ref_vector& candidates) {
    constexpr unsigned max_separator_count = 16;
    obj_hashtable<expr> candidate_sources;

    for (expr* term : m_replace_all_terms) {
        if (candidates.size() >= m_options.witness_budget) {
            return;
        }
        expr* source = nullptr;
        expr* separator = nullptr;
        expr* marker = nullptr;
        VERIFY(m_seq.str.is_replace_all(term, source, separator, marker));
        if (!is_app(source) || to_app(source)->get_num_args() != 0
            || m_seq.str.is_string(source)
            || candidate_sources.contains(source)) {
            continue;
        }

        zstring separator_value;
        zstring marker_value;
        if (!m_seq.str.is_string(separator, separator_value)
            || !m_seq.str.is_string(marker, marker_value)
            || separator_value.empty() || marker_value.empty()) {
            continue;
        }

        unsigned separator_count = 0;
        bool found_count = false;
        for (expr* atom : atoms) {
            expr* count_expression = nullptr;
            expr* numeral_expression = nullptr;
            bool is_exact_count = m_manager.is_eq(atom);
            if (is_exact_count) {
                expr* left = to_app(atom)->get_arg(0);
                expr* right = to_app(atom)->get_arg(1);
                unsigned value = 0;
                if (get_unsigned_numeral(m_arith, right, value)) {
                    count_expression = left;
                    numeral_expression = right;
                } else if (get_unsigned_numeral(m_arith, left, value)) {
                    count_expression = right;
                    numeral_expression = left;
                }
            } else {
                expr* left = nullptr;
                expr* right = nullptr;
                if (m_arith.is_ge(atom, left, right)) {
                    count_expression = left;
                    numeral_expression = right;
                }
            }

            unsigned value = 0;
            unsigned offset = 0;
            if (count_expression != nullptr
                && get_unsigned_numeral(m_arith, numeral_expression, value)
                && get_marker_count_offset(
                    m_manager,
                    m_seq,
                    m_arith,
                    count_expression,
                    term,
                    marker,
                    offset)
                && value >= offset) {
                separator_count = std::max(separator_count, value - offset);
                found_count = true;
                if (is_exact_count) {
                    break;
                }
            }
        }
        if (!found_count || separator_count < 2
            || separator_count > max_separator_count) {
            continue;
        }
        mark_recognized(transmt_producer::witness);
        mark_attempted(transmt_producer::witness);

        unsigned minimum_length = 0;
        for (expr* atom : atoms) {
            expr* left = nullptr;
            expr* right = nullptr;
            if (!m_arith.is_ge(atom, left, right)) {
                continue;
            }
            expr* length_arg = nullptr;
            unsigned value = 0;
            if (m_seq.str.is_length(left, length_arg) && length_arg == source
                && get_unsigned_numeral(m_arith, right, value)) {
                minimum_length = std::max(minimum_length, value);
            }
        }
        if (minimum_length > m_options.witness_length) {
            continue;
        }

        zstring required_literal;
        ptr_vector<expr> pending;
        obj_hashtable<expr> visited;
        pending.push_back(asserted);
        while (!pending.empty()) {
            expr* current = pending.back();
            pending.pop_back();
            if (!is_app(current) || visited.contains(current)) {
                continue;
            }
            visited.insert(current);
            if (m_seq.str.is_contains(current)) {
                zstring needle;
                expr* needle_term = to_app(current)->get_arg(1);
                if (m_seq.str.is_string(needle_term, needle)
                    && !needle.empty()
                    && !needle.contains(separator_value)
                    && !needle.contains(marker_value)) {
                    required_literal = needle;
                    break;
                }
            }
            for (expr* argument : *to_app(current)) {
                pending.push_back(argument);
            }
        }

        zstring filler("a");
        if (separator_value.contains(filler) || marker_value.contains(filler)) {
            filler = zstring("b");
        }
        unsigned field_count = separator_count + 1;
        std::vector<zstring> fields(field_count, filler);
        fields[1] = zstring();
        if (!required_literal.empty()) {
            fields[std::min(2u, field_count - 1)] = required_literal;
        }

        zstring candidate(fields[0]);
        for (unsigned index = 1; index < field_count; ++index) {
            candidate = candidate + separator_value + fields[index];
        }
        while (candidate.length() < minimum_length) {
            candidate = candidate + filler;
        }
        if (candidate.length() > m_options.witness_length) {
            continue;
        }

        expr_ref candidate_literal(m_seq.str.mk_string(candidate), m_manager);
        expr_ref candidate_equality(
            m_manager.mk_eq(source, candidate_literal), m_manager);
        candidate_sources.insert(source);
        candidates.push_back(candidate_equality);
        ++m_split_candidates;
        mark_produced(transmt_producer::witness);
        TRACE(transmt,
              tout << "generated split candidate: "
                   << mk_pp(candidate_equality, m_manager) << "\n";);
    }
}

bool transmt_extension::handle_non_chain_free_transducers(
    const final_check_view& view,
    expr_ref_vector& lemmas) {
    if (!m_options.local_enabled()) {
        return false;
    }

    ++m_non_chain_free_routes;
    TRACE(transmt,
          tout << "routing non-chain-free transducer constraints to TranSMT\n"
               << "routed formula:\n" << view.formula.to_string(););

    unsigned old_size = lemmas.size();
    before_formula_decision_procedure(view, lemmas);
    bool proposed_lemma = lemmas.size() != old_size;
    if (!proposed_lemma) {
        ++m_unhandled_non_chain_free_routes;
        TRACE(transmt,
              tout << "TranSMT did not handle non-chain-free transducer constraints; "
                      "falling back to unknown\n";);
    } else {
        TRACE(transmt,
              tout << "TranSMT proposed lemmas for non-chain-free transducer constraints; "
                      "restarting final_check\n";);
    }
    return proposed_lemma;
}

bool transmt_extension::handle_transducer_conversion(
    const final_check_view& view,
    expr_ref_vector& lemmas) {
    if (!m_options.local_enabled()) {
        return false;
    }

    ++m_transducer_conversion_routes;
    TRACE(transmt,
          tout << "routing transducer+integer/real conversion constraints to TranSMT\n"
               << "routed formula:\n" << view.formula.to_string(););

    unsigned old_size = lemmas.size();
    before_formula_decision_procedure(view, lemmas);
    bool proposed_lemma = lemmas.size() != old_size;
    if (!proposed_lemma) {
        ++m_unhandled_transducer_conversion_routes;
        TRACE(transmt,
              tout << "TranSMT produced no candidate lemmas for transducer+conversion constraints\n";);
    } else {
        TRACE(transmt,
              tout << "TranSMT produced candidate lemmas for transducer+conversion constraints; "
                      "the owning theory will deduplicate them\n";);
    }
    return proposed_lemma;
}

}
