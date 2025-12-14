#pragma once

#include "core/InfoManager.h"
#include "lemma/LemmaGenerator.h"

namespace regsplit {

class ArithmeticLemma {
public:
    explicit ArithmeticLemma(InfoManager& info_mgr);

    // Main entry for processing a literal for length constraints
    void process(const SMTLit& lit);

private:
    InfoManager& info_manager_;
    LemmaGenerator lemma_gen_;

    ExprPtr getLengthExpr(const SMTLit& lit);
    ExprPtr getStrLengthExpr(ExprPtr expr);
    // ... other helpers mimicking Python ArithmeticProcessor
};

} // namespace regsplit
