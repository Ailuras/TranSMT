/**
 * @file SemiLinearSet.h
 * @brief Data structures for semi-linear sets (Parikh image representation)
 *
 * A semi-linear set is a union of linear sets.
 * Each linear set (b, g, E) represents: {n : n >= b, n ≡ b (mod g), n ∉ E}
 * where:
 *   - b: base (minimum value)
 *   - g: period (0 means singleton set {b})
 *   - E: finite exception set
 */

#ifndef SEMILINEARSET_H
#define SEMILINEARSET_H

#include <set>
#include <string>
#include <vector>

/**
 * @brief Linear set (b, g, E)
 * Represents: {n : n >= b ∧ n ≡ b (mod g) ∧ n ∉ E}
 */
struct LinearSet {
  int base;                   // b: minimum value (base point)
  int period;                 // g: period (0 = singleton)
  std::set<int> exceptions;   // E: finite exception set

  // Constructors
  LinearSet();
  LinearSet(int b, int g);
  LinearSet(int b, int g, const std::set<int>& exc);

  // Factory methods
  static LinearSet singleton(int n);
  static LinearSet universal();  // All non-negative integers

  // Query
  bool contains(int n) const;
  bool is_empty() const;
  bool is_singleton() const;
  int min_value() const;  // Minimum value in the set

  // String representation
  std::string to_string() const;

  // Equality
  bool operator==(const LinearSet& other) const;
};

/**
 * @brief Semi-linear set (disjunctive normal form)
 * Represents: L1 ∪ L2 ∪ ... ∪ Ln
 */
struct SemiLinearSet {
  std::vector<LinearSet> disjuncts;

  // Constructors
  SemiLinearSet();
  explicit SemiLinearSet(const LinearSet& single);
  explicit SemiLinearSet(const std::vector<LinearSet>& disj);

  // Factory methods
  static SemiLinearSet empty();
  static SemiLinearSet singleton(int n);
  static SemiLinearSet universal();

  // Modifiers
  void add_disjunct(const LinearSet& linear);
  void merge(const SemiLinearSet& other);

  // Query
  bool contains(int n) const;
  bool is_empty() const;
  int min_value() const;  // Minimum value across all disjuncts

  // Complexity control
  void simplify(int max_disjuncts = 16, int max_exceptions = 50);

  // String representation
  std::string to_string() const;

  // Equality
  bool operator==(const SemiLinearSet& other) const;
};

#endif // SEMILINEARSET_H
