#pragma once

#include "core/InfoManager.h"

namespace regsplit {

class LemmaGenerator {
public:
    explicit LemmaGenerator(InfoManager& info_mgr) : info_manager_(info_mgr) {}
    virtual ~LemmaGenerator() = default;

    // Orchestrator method
    virtual void generateAndOptimize();

protected:
    InfoManager& info_manager_;
    
    // Helper to create lemma given an Expr tree
    int createLemma(ExprPtr expr, const std::string& type, const std::string& comment = "");
};

} // namespace regsplit
