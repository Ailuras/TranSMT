/**
 * @file SemiLinearSet.cpp
 * @brief Implementation of semi-linear set data structures
 */

#include "SemiLinearSet.h"
#include <algorithm>
#include <sstream>
#include <limits>

// =============================================================================
// LinearSet Implementation
// =============================================================================

LinearSet::LinearSet() : base(0), period(0), exceptions() {}

LinearSet::LinearSet(int b, int g) : base(b), period(g), exceptions() {}

LinearSet::LinearSet(int b, int g, const std::set<int>& exc)
    : base(b), period(g), exceptions(exc) {}

LinearSet LinearSet::singleton(int n) {
  return LinearSet(n, 0);
}

LinearSet LinearSet::universal() {
  return LinearSet(0, 1);  // All non-negative integers
}

bool LinearSet::contains(int n) const {
  if (n < base) {
    return false;
  }

  if (period == 0) {
    // Singleton: only base is in the set
    return n == base;
  }

  // Check modulo constraint
  if ((n - base) % period != 0) {
    return false;
  }

  // Check exceptions
  return exceptions.find(n) == exceptions.end();
}

bool LinearSet::is_empty() const {
  if (period == 0) {
    return exceptions.find(base) != exceptions.end();
  }
  // A more precise check would require checking all values up to some bound
  // For now, we assume non-empty if period > 0
  return false;
}

bool LinearSet::is_singleton() const {
  return period == 0 && exceptions.find(base) == exceptions.end();
}

int LinearSet::min_value() const {
  if (period == 0) {
    return exceptions.find(base) == exceptions.end() ? base : -1;
  }

  // Find minimum value not in exceptions
  for (int n = base; n < base + period * 1000; n += period) {
    if (exceptions.find(n) == exceptions.end()) {
      return n;
    }
  }
  return base;  // Fallback
}

std::string LinearSet::to_string() const {
  std::ostringstream oss;
  oss << "(base=" << base << ", period=" << period;

  if (!exceptions.empty()) {
    oss << ", exceptions={";
    bool first = true;
    for (int e : exceptions) {
      if (!first) oss << ",";
      oss << e;
      first = false;
    }
    oss << "}";
  }

  oss << ")";
  return oss.str();
}

bool LinearSet::operator==(const LinearSet& other) const {
  return base == other.base &&
         period == other.period &&
         exceptions == other.exceptions;
}

// =============================================================================
// SemiLinearSet Implementation
// =============================================================================

SemiLinearSet::SemiLinearSet() : disjuncts() {}

SemiLinearSet::SemiLinearSet(const LinearSet& single) {
  disjuncts.push_back(single);
}

SemiLinearSet::SemiLinearSet(const std::vector<LinearSet>& disj)
    : disjuncts(disj) {}

SemiLinearSet SemiLinearSet::empty() {
  return SemiLinearSet();
}

SemiLinearSet SemiLinearSet::singleton(int n) {
  return SemiLinearSet(LinearSet::singleton(n));
}

SemiLinearSet SemiLinearSet::universal() {
  return SemiLinearSet(LinearSet::universal());
}

void SemiLinearSet::add_disjunct(const LinearSet& linear) {
  disjuncts.push_back(linear);
}

void SemiLinearSet::merge(const SemiLinearSet& other) {
  for (const auto& disj : other.disjuncts) {
    disjuncts.push_back(disj);
  }
}

bool SemiLinearSet::contains(int n) const {
  for (const auto& disj : disjuncts) {
    if (disj.contains(n)) {
      return true;
    }
  }
  return false;
}

bool SemiLinearSet::is_empty() const {
  return disjuncts.empty() ||
         std::all_of(disjuncts.begin(), disjuncts.end(),
                     [](const LinearSet& l) { return l.is_empty(); });
}

int SemiLinearSet::min_value() const {
  if (disjuncts.empty()) {
    return -1;
  }

  int min_val = std::numeric_limits<int>::max();
  for (const auto& disj : disjuncts) {
    int val = disj.min_value();
    if (val >= 0 && val < min_val) {
      min_val = val;
    }
  }

  return min_val == std::numeric_limits<int>::max() ? -1 : min_val;
}

void SemiLinearSet::simplify(int max_disjuncts, int max_exceptions) {
  // Remove empty disjuncts
  disjuncts.erase(
    std::remove_if(disjuncts.begin(), disjuncts.end(),
                   [](const LinearSet& l) { return l.is_empty(); }),
    disjuncts.end()
  );

  // Truncate exceptions that are too large
  for (auto& disj : disjuncts) {
    if (static_cast<int>(disj.exceptions.size()) > max_exceptions) {
      // Keep only the smallest exceptions
      std::set<int> truncated;
      int count = 0;
      for (int e : disj.exceptions) {
        if (count++ >= max_exceptions) break;
        truncated.insert(e);
      }
      disj.exceptions = truncated;
    }
  }

  // If too many disjuncts, keep only the first max_disjuncts
  if (static_cast<int>(disjuncts.size()) > max_disjuncts) {
    disjuncts.resize(max_disjuncts);
  }
}

std::string SemiLinearSet::to_string() const {
  if (disjuncts.empty()) {
    return "{}";
  }

  std::ostringstream oss;
  oss << "{";
  for (size_t i = 0; i < disjuncts.size(); ++i) {
    if (i > 0) oss << " ∪ ";
    oss << disjuncts[i].to_string();
  }
  oss << "}";
  return oss.str();
}

bool SemiLinearSet::operator==(const SemiLinearSet& other) const {
  if (disjuncts.size() != other.disjuncts.size()) {
    return false;
  }

  // Simple comparison (order matters for now)
  for (size_t i = 0; i < disjuncts.size(); ++i) {
    if (!(disjuncts[i] == other.disjuncts[i])) {
      return false;
    }
  }

  return true;
}
