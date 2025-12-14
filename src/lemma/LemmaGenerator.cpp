#include "lemma/LemmaGenerator.h"
#include "utils/Logger.h"

namespace regsplit {

void LemmaGenerator::generateAndOptimize() {
    // TODO: Orchestrate sub-generators (split, length, etc.)
}

int LemmaGenerator::createLemma(ExprPtr expr, const std::string& type, const std::string& comment) {
    if (!expr) return -1;
    SMTLemma lemma;
    lemma.expr_tree = expr;
    lemma.type = type;
    lemma.comment = comment;
    int idx = info_manager_.add_lemma(lemma);
    LOG_D3("Created Lemma ", idx, " [", type, "]");
    return idx;
}

} // namespace regsplit
