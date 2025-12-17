/**
 * @file CharBitSet.h
 * @brief Efficient bitset-based character set implementation
 */

#ifndef REGSPLIT_COMMON_CHARBITSET_H
#define REGSPLIT_COMMON_CHARBITSET_H

#include <bitset>
#include <set>
#include <string>
#include <vector>

namespace REGSplit {

class CharBitSet {
public:
  CharBitSet() = default;

  void set(char c) { bits_.set(static_cast<unsigned char>(c)); }

  bool test(char c) const { return bits_.test(static_cast<unsigned char>(c)); }

  void reset() { bits_.reset(); }

  bool none() const { return bits_.none(); }

  bool any() const { return bits_.any(); }

  size_t count() const { return bits_.count(); }

  // Set union (OR)
  CharBitSet &operator|=(const CharBitSet &other) {
    bits_ |= other.bits_;
    return *this;
  }

  // Set intersection (AND)
  CharBitSet &operator&=(const CharBitSet &other) {
    bits_ &= other.bits_;
    return *this;
  }

  // Check subset: this <= other (All bits in this are also in other)
  bool isSubsetOf(const CharBitSet &other) const {
    return (bits_ & ~other.bits_).none();
  }

  // Convert to std::set<char> for backward compatibility/debugging
  std::set<char> toSet() const {
    std::set<char> chars;
    for (int i = 0; i < 256; ++i) {
      if (bits_.test(i)) {
        chars.insert(static_cast<char>(i));
      }
    }
    return chars;
  }

  // Populate from std::set<char>
  static CharBitSet fromSet(const std::set<char> &s) {
    CharBitSet bs;
    for (char c : s) {
      bs.set(c);
    }
    return bs;
  }

  // Iteration helper using callback
  template <typename Func> void forEach(Func f) const {
    for (int i = 0; i < 256; ++i) {
      if (bits_.test(i)) {
        f(static_cast<char>(i));
      }
    }
  }

private:
  std::bitset<256> bits_;
};

} // namespace REGSplit

#endif // REGSPLIT_COMMON_CHARBITSET_H
