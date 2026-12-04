/*****************************************************************************/
/* Part of LibSass, released under the MIT license (See LICENSE.txt).        */
/*****************************************************************************/
/* This file contains all ast operator functions in one compile unit.        */
/*****************************************************************************/
#include "ast_selectors.hpp"
#include "ast_statements.hpp"

namespace Sass {

  /////////////////////////////////////////////////////////////////////////
  // Getting the compare operators correctly is extremly important!
  // Otherwise we cat get undefined behavior from STL containers!
  // These bugs are hard to debug and give no indication at all!
  // The less than check is rather nasty to implement, and we use
  // std::tuples to help with the common cases. Gets complicated when
  // we have mixed objects to compare by ptr value and regular values.
  /////////////////////////////////////////////////////////////////////////
  // For equality operator we can also use the hash value.
  // If the hash is not equal, the values can't be either.
  // And use cheap pointer check to eliminate self compare.
  /////////////////////////////////////////////////////////////////////////

  bool SelectorList::operator==(const SelectorList& rhs) const
  {
    if (&rhs == this) return true;
    size_t len = size();
    size_t rlen = rhs.size();
    if (len != rlen) return false;
    #ifndef SASS_FORCE_CMP_HASH
    if (hashed() != 0 && rhs.hashed() != 0)
    #endif
      if (hash() != rhs.hash()) return false;
    // Compare the whole list by ptr value
    return std::equal(
      begin(), end(), rhs.begin(),
      ObjEqualityFn<ComplexSelectorObj>);
  }

  bool SelectorList::operator<(const SelectorList& rhs) const
  {
    // Do simple pointer compare first
    if (&rhs == this) return false;
    // Compare the whole list by ptr value
    return std::lexicographical_compare(
      begin(), end(), rhs.begin(), rhs.end(),
      ObjLessThanFn<ComplexSelectorObj>);
  }

  size_t SelectorList::hash() const
  {
    if (Selector::hash_ == 0 || Vectorized<ComplexSelector>::hash_ == 0) {
      size_t hash = 0;
      hash_start(hash, typeid(this).hash_code());
      hash_combine(hash, Vectorized<ComplexSelector>::hash());
      Selector::hash_ = hash;
    }
    return Selector::hash_;
  }

  Box* SelectorList::sealed()
  {
    ModifiableBox* mbox = SASS_MEMORY_NEW(ModifiableBox, this);
    return mbox->seal();
  }

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  // Like dart-sass, two complex selectors are only equal if both their
  // leading combinators and their components are equal. The leading
  // combinators used to be ignored, so e.g. `> .c` and `.c` were equal.
  bool ComplexSelector::operator==(const ComplexSelector& rhs) const
  {
    if (&rhs == this) return true;
    if (size() != rhs.size()) return false;
    if (leadingCombinators_.size() !=
      rhs.leadingCombinators_.size()) return false;
    #ifndef SASS_FORCE_CMP_HASH
    if (hashed() != 0 && rhs.hashed() != 0)
    #endif
      if (hash() != rhs.hash()) return false;
    // Compare leading combinators by value
    if (!std::equal(
      leadingCombinators_.begin(),
      leadingCombinators_.end(),
      rhs.leadingCombinators_.begin(),
      ObjEqualityFn<SelectorCombinatorObj>)) return false;
    // Compare the whole list by ptr value
    return std::equal(
      begin(), end(), rhs.begin(),
      ObjEqualityFn<CplxSelComponentObj>);
  }

  bool ComplexSelector::operator<(const ComplexSelector& rhs) const
  {
    // Do simple pointer compare first
    if (&rhs == this) return false;
    // Order by leading combinators first
    if (std::lexicographical_compare(
      leadingCombinators_.begin(), leadingCombinators_.end(),
      rhs.leadingCombinators_.begin(), rhs.leadingCombinators_.end(),
      ObjLessThanFn<SelectorCombinatorObj>)) return true;
    if (std::lexicographical_compare(
      rhs.leadingCombinators_.begin(), rhs.leadingCombinators_.end(),
      leadingCombinators_.begin(), leadingCombinators_.end(),
      ObjLessThanFn<SelectorCombinatorObj>)) return false;
    // Compare the whole list by ptr value
    return std::lexicographical_compare(
      begin(), end(), rhs.begin(), rhs.end(),
      ObjLessThanFn<CplxSelComponentObj>);
  }

  size_t ComplexSelector::hash() const
  {
    if (Selector::hash_ == 0 || Vectorized<CplxSelComponent>::hash_ == 0) {
      size_t hash = 0;
      hash_start(hash, typeid(this).hash_code());
      for (const auto& combinator : leadingCombinators_) {
        hash_combine(hash, combinator->hash());
      }
      hash_combine(hash, Vectorized<CplxSelComponent>::hash());
      Selector::hash_ = hash;
    }
    return Selector::hash_;
  }

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  bool CompoundSelector::operator==(const CompoundSelector& rhs) const
  {
    if (&rhs == this) return true;
    if (size() != rhs.size()) return false;
    #ifndef SASS_FORCE_CMP_HASH
    if (hashed() != 0 && rhs.hashed() != 0)
    #endif
      if (hash() != rhs.hash()) return false;
    // Compare the whole list by ptr value
    return std::equal(
      begin(), end(), rhs.begin(),
      ObjEqualityFn<SimpleSelectorObj>);
  }

  bool CompoundSelector::operator<(const CompoundSelector& rhs) const
  {
    // Do simple pointer compare first
    if (&rhs == this) return false;
    // Compare the whole list by ptr value
    return std::lexicographical_compare(
      begin(), end(), rhs.begin(), rhs.end(),
      ObjLessThanFn<SimpleSelectorObj>);
  }

  size_t CompoundSelector::hash() const
  {
    if (Selector::hash_ == 0 || Vectorized<SimpleSelector>::hash_ == 0) {
      size_t hash = 0;
      hash_start(hash, typeid(this).hash_code());
      hash_combine(hash, Vectorized<SimpleSelector>::hash());
      Selector::hash_ = hash;
    }
    return Selector::hash_;
  }

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  bool CplxSelComponent::operator==(const CplxSelComponent& rhs) const
  {
    if (&rhs == this) return true;
    // ToDo: has no hash interface?
    // Check that prefix size matches
    if (combinators_.size() !=
      rhs.combinators_.size())
        return false;
    #ifndef SASS_FORCE_CMP_HASH
//    if (hashed() != 0 && rhs.hashed() != 0)
    #endif
      if (hash() != rhs.hash()) return false;
    // Check if prefix is different
    if (!std::equal(
      combinators_.begin(),
      combinators_.end(),
      rhs.combinators_.begin(),
      ObjEqualityFn<SelectorCombinatorObj>)) return false;
    // Prefix proved to be equal, now go for the tie
    return ObjEqualityFn(selector_, rhs.selector_);
  }

  bool CplxSelComponent::operator<(const CplxSelComponent& rhs) const
  {
    // Do simple pointer compare first
    if (&rhs == this) return false;
    // ToDo: has no hash interface?
    // Check that prefix size matches
    if (combinators_.size() <
      rhs.combinators_.size())
        return false;
    // Check if prefix is less than right hand
    if (std::lexicographical_compare(
      combinators_.begin(), combinators_.end(),
      rhs.combinators_.begin(), rhs.combinators_.end(),
      ObjLessThanFn<SelectorCombinatorObj>)) return true;
    // Use inverted compare to determine equality
    // Could also use equality operator instead
    if (std::lexicographical_compare(
      rhs.combinators_.begin(), rhs.combinators_.end(),
      combinators_.begin(), combinators_.end(),
      ObjLessThanFn<SelectorCombinatorObj>)) return false;
    // Prefix proved to be equal, now go for the tie
    return ObjLessThanFn(selector_, rhs.selector_);
  }

  size_t CplxSelComponent::hash() const
  {
    if (hash_ == 0) {
      hash_start(hash_, typeid(this).hash_code());
      for (const auto& combinator : combinators_) {
        hash_combine(hash_, combinator->hash());
      }
      // Include the compound selector (`operator==` compares it too).
      // It used to be left out, so all complex selectors with the same
      // combinators hashed the same (e.g. `.a`, `.b` and `div`), which
      // made hash maps keyed by selectors (e.g. the extensions of a
      // target in the extender) degrade into linear lists.
      if (selector_) hash_combine(hash_, selector_->hash());
    }
    return hash_;
  }

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  bool SelectorCombinator::operator==(const SelectorCombinator& rhs) const
  {
    if (&rhs == this) return true;
    return combinator_ == rhs.combinator_;
  }

  bool SelectorCombinator::operator<(const SelectorCombinator& rhs) const
  {
    if (&rhs == this) return false;
    return combinator_ < rhs.combinator_;
  }

  size_t SelectorCombinator::hash() const
  {
    switch (combinator_) {
    case CHILD: return size_t(2329817243) + getHashSeed();
    case FOLLOWING: return size_t(24768578) + getHashSeed();
    case SIBLING: return size_t(2387651244) + getHashSeed();
    default: return size_t(7345484764) + getHashSeed();
    }
  }

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  // CSS pseudo names are ASCII case-insensitive; preserve spelling for output.
  // Use the same folding for equality, ordering, and hashing, not arguments.
  static sass::string pseudoComparisonName(const sass::string& name)
  {
    sass::string result(name);
    StringUtils::makeLowerCase(result);
    return result;
  }

  bool PseudoSelector::operator==(const PseudoSelector& rhs) const
  {
    if (&rhs == this) return true;
    #ifndef SASS_FORCE_CMP_HASH
    if (hashed() != 0 && rhs.hashed() != 0)
    #endif
      if (hash() != rhs.hash()) return false;
    if (!StringUtils::equalsIgnoreCase(name_, rhs.name_) ||
      std::tie(rhs.argument_, rhs.hasEmptyArguments_, rhs.isClass_) !=
      std::tie(argument_, hasEmptyArguments_, isClass_)) return false;
    return ObjEqualityFn(selector(), rhs.selector());
  }

  bool PseudoSelector::operator<(const PseudoSelector& rhs) const
  {
    if (&rhs == this) return false;
    const sass::string name = pseudoComparisonName(name_);
    const sass::string rhsName = pseudoComparisonName(rhs.name_);
    if (std::tie(name, argument_, hasEmptyArguments_, isClass_) <
      std::tie(rhsName, rhs.argument_, rhs.hasEmptyArguments_, rhs.isClass_)) return true;
    if (std::tie(rhsName, rhs.argument_, rhs.hasEmptyArguments_, rhs.isClass_) <
      std::tie(name, argument_, hasEmptyArguments_, isClass_)) return false;
    return ObjLessThanFn(selector_, rhs.selector_);
  }

  size_t PseudoSelector::hash() const
  {
    if (hash_ == 0) {
      hash_start(hash_, typeid(this).hash_code());
      hash_combine(hash_, pseudoComparisonName(name_));
      hash_combine(hash_, argument_);
      hash_combine(hash_, hasEmptyArguments_);
      hash_combine(hash_, isClass_);
      if (selector_) hash_combine(
        hash_, selector_->hash());
    }
    return hash_;
  }

  /////////////////////////////////////////////////////////////////////////
  // Could re-use "some" code from SelectorNS, but implement fully
  /////////////////////////////////////////////////////////////////////////

  bool AttributeSelector::operator==(const AttributeSelector& rhs) const
  {
    if (&rhs == this) return true;
    #ifndef SASS_FORCE_CMP_HASH
    if (hashed() != 0 && rhs.hashed() != 0)
    #endif
      if (hash() != rhs.hash()) return false;
    // Compare the set of values via tupple
    return std::tie(ns_, hasNs_, name_, value_, op_, modifier_, isIdentifier_) ==
      std::tie(rhs.ns_, rhs.hasNs_, rhs.name_, rhs.value_, rhs.op_, rhs.modifier_, rhs.isIdentifier_);
  }

  bool AttributeSelector::operator<(const AttributeSelector& rhs) const
  {
    // Do simple pointer compare first
    if (&rhs == this) return false;
    // Compare the set of values via tupple
    return std::tie(ns_, hasNs_, name_, value_, op_, modifier_) <
      std::tie(rhs.ns_, rhs.hasNs_, rhs.name_, rhs.value_, rhs.op_, rhs.modifier_);
  }

  size_t AttributeSelector::hash() const
  {
    if (hash_ == 0) {
      hash_start(hash_, typeid(this).hash_code());
      hash_combine(hash_, ns_);
      hash_combine(hash_, hasNs_);
      hash_combine(hash_, name_);
      hash_combine(hash_, value_);
      hash_combine(hash_, op_);
      hash_combine(hash_, static_cast<size_t>(modifier_));
      hash_combine(hash_, isIdentifier_);
    }
    return hash_;
  }

  /////////////////////////////////////////////////////////////////////////
  // Could re-use code from SelectorNS, but implement fully
  /////////////////////////////////////////////////////////////////////////

  bool TypeSelector::operator==(const TypeSelector& rhs) const
  {
    if (&rhs == this) return true;
    #ifndef SASS_FORCE_CMP_HASH
    if (hashed() != 0 && rhs.hashed() != 0)
    #endif
      if (hash() != rhs.hash()) return false;
    // Compare the set of values via tupple
    return std::tie(ns_, hasNs_, name_) ==
      std::tie(rhs.ns_, rhs.hasNs_, rhs.name_);
  }

  bool TypeSelector::operator<(const TypeSelector& rhs) const
  {
    // Do simple pointer compare first
    if (&rhs == this) return false;
    return std::tie(ns_, hasNs_, name_) <
      std::tie(rhs.ns_, rhs.hasNs_, rhs.name_);
  }

  size_t TypeSelector::hash() const
  {
    if (hash_ == 0) {
      hash_start(hash_, typeid(this).hash_code());
      hash_combine(hash_, ns_);
      hash_combine(hash_, hasNs_);
      hash_combine(hash_, name_);
    }
    return hash_;
  }

  /////////////////////////////////////////////////////////////////////////
  // Could re-use code from SimpleSelector, but implement fully
  /////////////////////////////////////////////////////////////////////////

  bool IDSelector::operator==(const IDSelector& rhs) const
  {
    if (&rhs == this) return true;
    #ifndef SASS_FORCE_CMP_HASH
    if (hashed() != 0 && rhs.hashed() != 0)
    #endif
      if (hash() != rhs.hash()) return false;
    // ID has no namespace
    return name() == rhs.name();
  }

  bool IDSelector::operator<(const IDSelector& rhs) const
  {
    if (&rhs == this) return false;
    // ID has no namespace
    return name() < rhs.name();
  }

  size_t IDSelector::hash() const
  {
    if (hash_ == 0) {
      hash_start(hash_, typeid(this).hash_code());
      hash_combine(hash_, name_);
    }
    return hash_;
  }

  /////////////////////////////////////////////////////////////////////////
  // Could re-use code from SimpleSelector, but implement fully
  /////////////////////////////////////////////////////////////////////////

  bool ClassSelector::operator==(const ClassSelector& rhs) const
  {
    if (&rhs == this) return true;
    #ifndef SASS_FORCE_CMP_HASH
    if (hashed() != 0 && rhs.hashed() != 0)
    #endif
      if (hash() != rhs.hash()) return false;
    // ID has no namespace
    return name() == rhs.name();
  }

  bool ClassSelector::operator<(const ClassSelector& rhs) const
  {
    if (&rhs == this) return false;
    // ID has no namespace
    return name() < rhs.name();
  }

  size_t ClassSelector::hash() const
  {
    if (hash_ == 0) {
      hash_start(hash_, typeid(this).hash_code());
      hash_combine(hash_, name_);
    }
    return hash_;
  }

  /////////////////////////////////////////////////////////////////////////
  // Could re-use code from SimpleSelector, but implement fully
  /////////////////////////////////////////////////////////////////////////

  bool PlaceholderSelector::operator==(const PlaceholderSelector& rhs) const
  {
    if (&rhs == this) return true;
    #ifndef SASS_FORCE_CMP_HASH
    if (hashed() != 0 && rhs.hashed() != 0)
    #endif
      if (hash() != rhs.hash()) return false;
    // ID has no namespace
    return name() == rhs.name();
  }

  bool PlaceholderSelector::operator<(const PlaceholderSelector& rhs) const
  {
    if (&rhs == this) return false;
    // ID has no namespace
    return name() < rhs.name();
  }

  size_t PlaceholderSelector::hash() const
  {
    if (hash_ == 0) {
      hash_start(hash_, typeid(this).hash_code());
      hash_combine(hash_, name_);
    }
    return hash_;
  }

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  // CSS Parent selectors have no distinction feature
  bool CssParentSelector::operator< (const CssParentSelector& rhs) const
  {
    return false;
  }

  // CSS Parent selectors have no distinction feature
  bool CssParentSelector::operator==(const CssParentSelector& rhs) const
  {
    return true;
  }

  size_t CssParentSelector::hash() const
  {
    if (hash_ == 0) {
      hash_start(hash_, typeid(this).hash_code());
    }
    return hash_;
  }

  /////////////////////////////////////////////////////////////////////////
  // Dont implement anything for abstract classes
  // Not sure typeid would work as expected for us
  // Although that is just a problem for `hash()`
  /////////////////////////////////////////////////////////////////////////

  // bool SimpleSelector::operator==(const SimpleSelector& rhs) const
  // {
  //   if (&rhs == this) return true;
  //   #ifndef SASS_FORCE_CMP_HASH
  //   if (hashed() != 0 && rhs.hashed() != 0)
  //   #endif
  //     if (hash() != rhs.hash()) return false;
  //   // ID has no namespace
  //   return name() == rhs.name();
  // }

  // bool SimpleSelector::operator<(const SimpleSelector& rhs) const
  // {
  //   if (&rhs == this) return false;
  //   // ID has no namespace
  //   return name() < rhs.name();
  // }

  // size_t SimpleSelector::hash() const
  // {
  //   if (hash_ == 0) {
  //     hash_start(hash_, typeid(this).hash_code());
  //     hash_combine(hash_, name_);
  //   }
  //   return hash_;
  // }

  /////////////////////////////////////////////////////////////////////////
  // Dont implement anything for abstract classes
  // Not sure typeid would work as expected for us
  // Although that is just a problem for `hash()`
  /////////////////////////////////////////////////////////////////////////

  // bool SelectorNS::operator==(const SelectorNS& rhs) const
  // {
  //   // Do simple pointer compare first
  //   if (&rhs == this) return false;
  //   // Compare the set of values via tupple
  //   return std::tie(ns_, hasNs_, name_) ==
  //     std::tie(rhs.ns_, rhs.hasNs_, rhs.name_);
  // }
  // 
  // bool SelectorNS::operator<(const SelectorNS& rhs) const
  // {
  //   // Do simple pointer compare first
  //   if (&rhs == this) return false;
  //   // Compare the set of values via tupple
  //   return std::tie(ns_, hasNs_, name_) <
  //     std::tie(rhs.ns_, rhs.hasNs_, rhs.name_);
  // }
  // 
  // size_t SelectorNS::hash() const
  // {
  //   if (hash_ == 0) {
  //     hash_start(hash_, typeid(this).hash_code());
  //     hash_combine(hash_, ns_);
  //     hash_combine(hash_, hasNs_);
  //     hash_combine(hash_, name_);
  //   }
  //   return hash_;
  // }

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

}
