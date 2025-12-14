#pragma once

#include <string>
#include <vector>
#include <memory>
#include <sstream>
#include "core/Types.h"

namespace regsplit {

class Expr {
public:
    virtual ~Expr() = default;
    virtual ExprType type() const = 0;
    virtual std::string toString() const = 0;
    
    // Convenience casting
    template <typename T>
    const T* as() const {
        return dynamic_cast<const T*>(this);
    }
    
    template <typename T>
    T* as() {
        return dynamic_cast<T*>(this);
    }
};

using ExprPtr = std::shared_ptr<Expr>;

class AtomExpr : public Expr {
public:
    explicit AtomExpr(std::string val) : value(std::move(val)) {}

    ExprType type() const override { return ExprType::Atom; }
    
    std::string toString() const override {
        return value;
    }

    std::string value;
};

class ListExpr : public Expr {
public:
    ListExpr() = default;
    explicit ListExpr(std::vector<ExprPtr> elems) : elements(std::move(elems)) {}

    ExprType type() const override { return ExprType::List; }
    
    std::string toString() const override {
        std::ostringstream oss;
        oss << "(";
        for (size_t i = 0; i < elements.size(); ++i) {
            oss << elements[i]->toString();
            if (i < elements.size() - 1) {
                oss << " ";
            }
        }
        oss << ")";
        return oss.str();
    }

    std::vector<ExprPtr> elements;
};

// Start of factory functions
inline ExprPtr makeAtom(std::string val) {
    return std::make_shared<AtomExpr>(std::move(val));
}

inline ExprPtr makeList(std::vector<ExprPtr> elems = {}) {
    return std::make_shared<ListExpr>(std::move(elems));
}

} // namespace regsplit
