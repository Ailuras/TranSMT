#pragma once

#include <string>
#include <vector>
#include <memory>
#include "core/Expression.h"

namespace regsplit {

class Parser {
public:
    static ExprPtr parse(const std::string& input);

private:
    static std::vector<std::string> tokenize(const std::string& input);
    static ExprPtr parseExpr(const std::vector<std::string>& tokens, size_t& pos);
};

} // namespace regsplit
