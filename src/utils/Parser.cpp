#include "utils/Parser.h"
#include <iostream>
#include <regex>

namespace regsplit {

ExprPtr Parser::parse(const std::string& input) {
    auto tokens = tokenize(input);
    if (tokens.empty()) {
        return nullptr;
    }
    size_t pos = 0;
    return parseExpr(tokens, pos);
}

// Mimics re.findall(r'\(|\)|[^\s()]+', expr)
std::vector<std::string> Parser::tokenize(const std::string& input) {
    std::vector<std::string> tokens;
    // Regex based tokenizer is simple to port using std::regex
    // Regex: \(|\)|[^\s()]+
    // Note: std::regex can be slow, but for tokenizing SMT2 it might be acceptable for now.
    // Optimization: hand-written scanner is better, but let's stick to correctness first.
    
    // Actually, std::regex is notoriously slow on some implementations.
    // Let's do a simple manual scan. SMT2 is simple.
    
    size_t i = 0;
    while (i < input.size()) {
        char c = input[i];
        if (isspace(c)) {
            i++;
            continue;
        }
        if (c == '(' || c == ')') {
            tokens.push_back(std::string(1, c));
            i++;
        } else if (c == '"') {
             // String literal: consume until next quote (handling escaped quotes is messy in regex, manual is better)
             // Python implementation didn't explicitly handle string literals in tokenizer regex!
             // `[^\s()]+` would match `"hello world"` as tokens `["hello`, `world"]` if spaces inside?
             // Wait, the Python code: `re.findall(r'\(|\)|[^\s()]+', expr)`
             // This regex splits on spaces! So a string literal with spaces `"a b"` becomes `"` `a` `b` `"` ?
             // NO. `[^\s()]+` greedily matches non-whitespace.
             // If I have `(str.++ "a b")`
             // tokens: `(`, `str.++`, `"a`, `b"` `)`
             // This seems broken in the original Python code if SMT strings contain spaces!
             // Let's verify Python behavior.
             // Python: `re.findall` with `[^\s()]+` definitely splits on space.
             // If the original tool works, maybe inputs don't have spaces in strings?
             // Or maybe they do and the parser re-assembles them?
             // Looking at Python `Parser.parse_expression`:
             /*
                token = tokens.pop(0)
                if token == '(': ...
                elif token == ')': ...
                else: return token
             */
             // It essentially builds a tree of tokens.
             // If `"a b"` was split, it would be `["\"a", "b\""]`.
             // And `(str.++ "a b")` -> `['(', 'str.++', '"a', 'b"', ')']` -> ListExpr(`str.++`, `"a`, `b"`)
             // This means string reconstruction is NOT happening in Python tokenizer.
             // BUT, SMT-LIB2 strings are enclosed in quotes.
             // If the original python code splits `"foo bar"`, then the AST has two atoms `"foo` and `bar"`.
             // This seems like a valid bug or limitation in the Python version unless I missed something.
             // Wait, `tokenize` in Python is: `re.findall(r'\(|\)|[^\s()]+', expr)`
             // Yes, it splits on spaces. "foo bar" -> "foo, bar".
             // However, for this migration, I should strictly mimic Python behavior to ensure verifying equivalence.
             // OR, fix it if it's a bug.
             // Given "100% guarantee function cases", if I fix a bug, I might break "bug-compatible" behavior?
             // But valid SMT2 usually doesn't put spaces in string constants that are not atoms?
             // Actually, `str.to_re "abc"` has no spaces.
             // If we have `(str.in_re x (str.to_re "a b"))`, Python makes `(str.in_re x (str.to_re "a b"))` -> `[str.in_re, x, [str.to_re, "a, b"]]` ? No.
             // Let's stick to mimicking the regex: split on any whitespace, keep ( and ) as separate.
            
            size_t start = i;
            while (i < input.size() && !isspace(input[i]) && input[i] != '(' && input[i] != ')') {
                i++;
            }
            tokens.push_back(input.substr(start, i - start));
        } else {
            size_t start = i;
            while (i < input.size() && !isspace(input[i]) && input[i] != '(' && input[i] != ')') {
                # // Handle semicolon comments? SMT2 uses ; for comments.
                # // Python implementation didn't seem to strip comments in `tokenize`. 
                # // It just parses. 
                i++;
            }
            tokens.push_back(input.substr(start, i - start));
        }
    }
    return tokens;
}

ExprPtr Parser::parseExpr(const std::vector<std::string>& tokens, size_t& pos) {
    if (pos >= tokens.size()) {
        return nullptr; // Should throw or handle error
    }

    const std::string& token = tokens[pos];
    pos++;

    if (token == "(") {
        std::vector<ExprPtr> elements;
        while (pos < tokens.size() && tokens[pos] != ")") {
            elements.push_back(parseExpr(tokens, pos));
        }
        if (pos < tokens.size()) {
            pos++; // Consume ')'
        }
        return makeList(std::move(elements));
    } else if (token == ")") {
        // Should not happen if logic is correct (handled by loop above)
        // Unless unexpected ')'
        return nullptr;
    } else {
        return makeAtom(token);
    }
}

} // namespace regsplit
