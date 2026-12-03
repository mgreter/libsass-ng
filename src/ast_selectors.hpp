/*****************************************************************************/
/* Part of LibSass, released under the MIT license (See LICENSE.txt).        */
/*****************************************************************************/
#ifndef SASS_AST_SELECTORS_HPP
#define SASS_AST_SELECTORS_HPP

// sass.hpp must go before all system headers
// to get the __EXTENSIONS__ fix on Solaris.
#include "capi_sass.hpp"

#include "ast_nodes.hpp"
#include "constants.hpp"
#include "character.hpp"
#include "visitor_selector.hpp"
#include "string_utils.hpp"

namespace Sass {

  /////////////////////////////////////////////////////////////////////////
  // Some helpers for superselector and weave parts
  /////////////////////////////////////////////////////////////////////////

  CompoundSelector* unifyCompound(
    CompoundSelector* compound1,
    CompoundSelector* compound2);

  // super selector
  bool compoundIsSuperselector(
    const SimpleSelectors& compound1,
    const SimpleSelectors& compound2,
    const CplxSelComponentVector& parents = {});

  // selector weave
  bool complexIsParentSuperselector(
    const CplxSelComponentVector& complex1,
    const CplxSelComponentVector& complex2);

  ComplexSelectors weave27(
    const ComplexSelectors& complexes,
    bool forceLineBreak = false);

  // ToDo: What happens if we modify our parent?
  ComplexSelectors weaveParents(
    ComplexSelector* prefix, ComplexSelector* base);

  ComplexSelectors _unifyComplex(
    const ComplexSelectors& complexes,
    const SourceSpan& pstate);

  /////////////////////////////////////////////////////////////////////////
  // Abstract base class for CSS selectors.
  /////////////////////////////////////////////////////////////////////////

  class Selector : public AstNode,
    public SelectorVisitable<void>,
    public SelectorVisitable<bool>,
    public Equatable<Selector>,
    public Comparable<Selector>,
    public Hashable
  {
  public:

    // Base value constructor
    Selector(const SourceSpan& pstate);

    // Base copy constructor
    Selector(const Selector* ptr);

    bool isUseless() const;

    bool isBogusStrict() const;
    bool isBogusLenient() const;

    bool isInvisibleOtherThanBogusCombinators() const;
    bool isBogusOtherThanLeadingCombinator() const;

    bool isInvisible() const;

    void assertNotBogus(Logger& logger, const sass::string& name) const;

    // To be implemented by specialization
    virtual unsigned long specificity() const = 0;
    // By default we return the regular specificity
    // Override this for selectors with children
    virtual unsigned long maxSpecificity() const { return specificity(); }
    virtual unsigned long minSpecificity() const { return specificity(); }

    // Specialized by CompoundSelector
    virtual bool hasPlaceholder() const { return false; }

    // Convert the selector to string, mostly for debugging
    sass::string inspect(int precision = SassDefaultPrecision) const;

    // Returns if any compound selector has an explicit parent `&` selector.
    // Only compound selectors are allowed to have this beside interpolations,
    // which are handled very different and separately. Pseudo-selector like
    // `:not` can also have an impact here, which is currently the sole use
    // for having this as a virtual function. It is certainly questionable
    // why a list returns true here if only one compound selector has it!?
    virtual const Selector* hasAnyExplicitParent() const { return nullptr; }

    // Calls the appropriate visit method on [visitor].
    // Needed here to avoid ambiguity from base-classes!??
    void accept(SelectorVisitor<void>* visitor) override = 0;
    bool accept(SelectorVisitor<bool>* visitor) override = 0;

    // Make these explicitly unambigous to the compiler (even if fully abstract)
    // Compiler may not know if it should use `Equatable<Selector>` of parent
    bool operator==(const Selector& rhs) const override = 0;
    bool operator<(const Selector& rhs) const override = 0;

    // Base copy method with [childless] being void most of the times
    virtual Selector* copy(SASS_MEMORY_ARGS bool childless = false) const = 0;

    // Declare up-casting methods
    DECLARE_ISA_CASTER(IDSelector);
    DECLARE_ISA_CASTER(TypeSelector);
    DECLARE_ISA_CASTER(PseudoSelector);
    DECLARE_ISA_CASTER(ClassSelector);
    DECLARE_ISA_CASTER(AttributeSelector);
    DECLARE_ISA_CASTER(PlaceholderSelector);
    DECLARE_ISA_CASTER(SelectorNS);
    DECLARE_ISA_CASTER(CssParentSelector);
    DECLARE_ISA_CASTER(SimpleSelector);
    DECLARE_ISA_CASTER(ComplexSelector);
    //DECLARE_ISA_CASTER(SelectorCombinator);
    DECLARE_ISA_CASTER(CompoundSelector);
    DECLARE_ISA_CASTER(SelectorList);
    FINALIZE_AST_NODE(Selector);
  };

  /////////////////////////////////////////////////////////////////////////
  // Abstract base class for simple selectors.
  /////////////////////////////////////////////////////////////////////////

  class SimpleSelector : public Selector,
    public Equatable<SimpleSelector>,
    public Comparable<SimpleSelector>
  {
  private:

    ADD_CONSTREF(sass::string, name);

  public:

    // Value constructor
    SimpleSelector(
      const SourceSpan& pstate,
      const sass::string& name);

    // Value constructor
    SimpleSelector(
      const SourceSpan& pstate,
      sass::string&& name);

    // Copy constructor
    SimpleSelector(
      const SimpleSelector* ptr);

    // Wrap inside another selector type
    ComplexSelector* wrapInComplex(SelectorCombinatorVector prefixes);
    CompoundSelector* wrapInCompound();

    // Implement hash functionality
    size_t hash() const override = 0;

    // Implement for cleanup phase
    virtual bool empty() const {
      return name().empty();
    }

    // Unify simple selector with multiple simple selectors
    virtual SimpleSelectors unify(
      const SimpleSelectors& other);

    // Returns true if name equals '*'
    bool isUniversal() const {
      return name_ == "*";
    }

    virtual bool isPseudoElement() const { return false; }

    // Checker if the name
    virtual bool nsMatch(const SimpleSelector& /* r */) const { return true; }

    virtual bool hasInvisible() const { return false; }

    virtual bool isSuperselector(SimpleSelector* other) const;

    virtual bool isSuperselectorAF(SimpleSelector* other) const;

    // This is a very interesting line, as it seems pointless, since the base class
    // already marks this as an unimplemented interface methods, but by defining this
    // line here, we make sure that callers know the return is a bit more specific.
    SimpleSelector* copy(SASS_MEMORY_ARGS bool childless = false) const override = 0;

    // Make these explicitly unambigous to the compiler (even if fully abstract)
    // Compiler may not know if it should use `Equatable<Selector>` of parent
    bool operator==(const SimpleSelector& rhs) const override = 0;
    bool operator<(const SimpleSelector& rhs) const override = 0;

    //IMPLEMENT_BASE_CMP_OPERATOR(Selector, SimpleSelector);

    IMPLEMENT_ISA_CASTER(SimpleSelector);
    FINALIZE_AST_NODE(SimpleSelector);
  };

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  class CssParentSelector : public SimpleSelector,
    public Equatable<CssParentSelector>,
    public Comparable<CssParentSelector>
  {
  public:
    CssParentSelector(const SourceSpan& pstate);

    CssParentSelector(const CssParentSelector* ptr);

    // Implement hash functionality
    size_t hash() const final;

    // This is a very interesting line, as it seems pointless, since the base class
// already marks this as an unimplemented interface methods, but by defining this
// line here, we make sure that callers know the return is a bit more specific.
    // virtual SelectorNS* copy(SASS_MEMORY_ARGS bool childless = false) const override = 0;

    // Implement specialized specificity function
    unsigned long specificity() const override {
      return Constants::Specificity::ID;
    }

    // Unify ID selector with multiple simple selectors
    // CompoundSelector* unifyWith(CompoundSelector*);
    SimpleSelectors unify(
      const SimpleSelectors& other)
      final;

    IMPLEMENT_SEL_COPY_IGNORE(CssParentSelector);
    IMPLEMENT_ACCEPT(void, Selector, CssParentSelector);
    IMPLEMENT_ACCEPT(bool, Selector, CssParentSelector);

    OVERRIDE_CMP_OPERATOR(CssParentSelector, override);
    IMPLEMENT_BASE_CMP_OPERATOR(Selector, CssParentSelector);
    IMPLEMENT_BASE_CMP_OPERATOR(SimpleSelector, CssParentSelector);

    IMPLEMENT_ISA_CASTER(CssParentSelector);
    FINALIZE_AST_NODE(CssParentSelector);
  };

  /////////////////////////////////////////////////////////////////////////
  // Base class for all selectors that support name-spaces
  /////////////////////////////////////////////////////////////////////////

  struct QualifiedName {
    sass::string name;
    sass::string ns;
    bool hasNs;
  };

  class SelectorNS : public SimpleSelector,
    public Equatable<SelectorNS>,
    public Comparable<SelectorNS>
  {
  private:

    ADD_CONSTREF(bool, hasNs);
    ADD_CONSTREF(sass::string, ns);

  public:

    // Value constructor
    SelectorNS(
      const SourceSpan& pstate,
      sass::string&& name,
      sass::string&& ns,
      bool hasNs = false);

    // Copy constructor
    SelectorNS(
      const SelectorNS* ptr);

    // Implement hash functionality
    size_t hash() const override = 0;

    // Implement for cleanup phase
    bool empty() const override {
      return ns().empty() && SimpleSelector::empty();
    }

    // Returns true if namespaces match exactly
    bool nsEqual(const SelectorNS& rhs) const {
      return hasNs_ == rhs.hasNs_ && ns_ == rhs.ns_;
    }

    // Returns true if namespaces are considered compatible
    inline bool nsMatch(const SelectorNS& rhs) const {
      return isUniversalNs() || nsEqual(rhs);
    }

    // Returns true if namespace was explicitly set to '*'
    inline bool isUniversalNs() const {
      return hasNs_ && ns_ == "*";
    }

    // Up-casts the right hand side first to find specialization
    bool nsMatch(const SimpleSelector& rhs) const final;

    // This is a very interesting line, as it seems pointless, since the base class
    // already marks this as an unimplemented interface methods, but by defining this
    // line here, we make sure that callers know the return is a bit more specific.
    SelectorNS* copy(SASS_MEMORY_ARGS bool childless = false) const override = 0;

    // Make these explicitly unambigous to the compiler (even if fully abstract)
    // Compiler may not know if it should use `Equatable<Selector>` of parent
    bool operator==(const SelectorNS& rhs) const override = 0;
    bool operator<(const SelectorNS& rhs) const override = 0;

    IMPLEMENT_ISA_CASTER(SelectorNS);
    FINALIZE_AST_NODE(SelectorNS);

    SelectorNS* unity(SelectorNS* rhs);
  };

  /////////////////////////////////////////////////////////////////////////
  // A placeholder selector. (e.g. `%foo`). This doesn't match any elements.
  // It's intended to be extended using `@extend`. It's not a plain CSS
  // selector — it should be removed before emitting a CSS document.
  /////////////////////////////////////////////////////////////////////////
  class PlaceholderSelector final : public SimpleSelector,
    public Equatable<PlaceholderSelector>,
    public Comparable<PlaceholderSelector>
  {
  public:

    // Value constructor
    PlaceholderSelector(
      const SourceSpan& pstate,
      sass::string name);

    // Copy constructor
    PlaceholderSelector(
      const PlaceholderSelector* ptr);

    // Implement specialized specificity function
    unsigned long specificity() const final {
      return Constants::Specificity::Base;
    }

    bool hasPlaceholder() const final { return true; }


    // Returns whether this is a private selector.
    // That is, whether it begins with `-` or `_`.
    bool isPrivate93() const {
      if (name_[1] == 0) return false;
      return name_[1] == Character::$minus
        || name_[1] == Character::$underscore;
    }

    IMPLEMENT_SEL_COPY_IGNORE(PlaceholderSelector);
    IMPLEMENT_ACCEPT(void, Selector, PlaceholderSelector);
    IMPLEMENT_ACCEPT(bool, Selector, PlaceholderSelector);

    OVERRIDE_CMP_OPERATOR(PlaceholderSelector, override);
    IMPLEMENT_BASE_CMP_OPERATOR(Selector, PlaceholderSelector);
    IMPLEMENT_BASE_CMP_OPERATOR(SimpleSelector, PlaceholderSelector);

    size_t hash() const final;

    // Implement final up-casting method
    IMPLEMENT_ISA_CASTER(PlaceholderSelector);
    FINALIZE_AST_NODE(PlaceholderSelector);
  };

  /////////////////////////////////////////////////////////////////////////
  // A type selector. (e.g., `div`, `span` or `*`).
  // This selects elements whose name equals the given name.
  /////////////////////////////////////////////////////////////////////////

  class TypeSelector final : public SelectorNS,
    public Equatable<TypeSelector>,
    public Comparable<TypeSelector>
  {
  public:

    // Value constructor
    TypeSelector(
      const SourceSpan& pstate,
      sass::string&& name,
      sass::string&& ns,
      bool hasNs = false);

    // Copy constructor
    TypeSelector(
      const TypeSelector* ptr);

    bool isSuperselectorAF(SimpleSelector* other) const final;

    // Implement specialized specificity function
    unsigned long specificity() const override {
      return isUniversal() ? 0 : Constants::Specificity::Element;
    }

    SimpleSelectors unifyUniversal(const SimpleSelectors& compound);

    // Unify Type selector with multiple simple selectors
    // CompoundSelector* unifyWith(CompoundSelector*);
    SimpleSelectors unify(
      const SimpleSelectors& other)
        final;

    // Unify two simple selectors with each other
    // SimpleSelector* unifyWith(const SimpleSelector*);

    size_t hash() const final;

    IMPLEMENT_SEL_COPY_IGNORE(TypeSelector);
    IMPLEMENT_ACCEPT(void, Selector, TypeSelector);
    IMPLEMENT_ACCEPT(bool, Selector, TypeSelector);

    OVERRIDE_CMP_OPERATOR(TypeSelector, override);
    IMPLEMENT_BASE_CMP_OPERATOR(Selector, TypeSelector);
    IMPLEMENT_BASE_CMP_OPERATOR(SelectorNS, TypeSelector);
    IMPLEMENT_BASE_CMP_OPERATOR(SimpleSelector, TypeSelector);

    // bool operator==(const TypeSelector& rhs) const;
    // bool operator==(const TypeSelector& rhs) const;

    // Implement final up-casting method
    IMPLEMENT_ISA_CASTER(TypeSelector);
    FINALIZE_AST_NODE(TypeSelector);
  };

  /////////////////////////////////////////////////////////////////////////
  // Class selectors  -- i.e., .foo.
  /////////////////////////////////////////////////////////////////////////

  class ClassSelector final : public SimpleSelector,
    public Equatable<ClassSelector>,
    public Comparable<ClassSelector>
  {
  public:

    // Value constructor
    ClassSelector(
      const SourceSpan& pstate,
      sass::string name);

    // Copy constructor
    ClassSelector(
      const ClassSelector* ptr);

    // Implement specialized specificity function
    unsigned long specificity() const override {
      return Constants::Specificity::Class;
    }

    size_t hash() const final;

    IMPLEMENT_SEL_COPY_IGNORE(ClassSelector);
    IMPLEMENT_ACCEPT(void, Selector, ClassSelector);
    IMPLEMENT_ACCEPT(bool, Selector, ClassSelector);

    OVERRIDE_CMP_OPERATOR(ClassSelector, override);
    IMPLEMENT_BASE_CMP_OPERATOR(Selector, ClassSelector);
    IMPLEMENT_BASE_CMP_OPERATOR(SimpleSelector, ClassSelector);

    // Implement final up-casting method
    IMPLEMENT_ISA_CASTER(ClassSelector);
    FINALIZE_AST_NODE(ClassSelector);
  };

  /////////////////////////////////////////////////////////////////////////
  // An ID selector (i.e. `#foo`). This selects elements 
  // whose `id` attribute exactly matches the given name.
  /////////////////////////////////////////////////////////////////////////

  class IDSelector final : public SimpleSelector,
    public Equatable<IDSelector>,
    public Comparable<IDSelector>
  {
  public:

    // Value constructor
    IDSelector(
      const SourceSpan& pstate,
      sass::string name);

    // Copy constructor
    IDSelector(
      const IDSelector* ptr);

    // Implement specialized specificity function
    unsigned long specificity() const override {
      return Constants::Specificity::ID;
    }

    // Unify ID selector with multiple simple selectors
    // CompoundSelector* unifyWith(CompoundSelector*);
    SimpleSelectors unify(
      const SimpleSelectors& other)
        final;

    size_t hash() const final;

    IMPLEMENT_SEL_COPY_IGNORE(IDSelector);
    IMPLEMENT_ACCEPT(void, Selector, IDSelector);
    IMPLEMENT_ACCEPT(bool, Selector, IDSelector);

    OVERRIDE_CMP_OPERATOR(IDSelector, override);
    IMPLEMENT_BASE_CMP_OPERATOR(Selector, IDSelector);
    IMPLEMENT_BASE_CMP_OPERATOR(SimpleSelector, IDSelector);

    // Implement final up-casting method
    IMPLEMENT_ISA_CASTER(IDSelector);
    FINALIZE_AST_NODE(IDSelector);
  };

  /////////////////////////////////////////////////////////////////////////
  // An attribute selector. This selects for elements
  // with the given attribute, and optionally with a
  // value matching certain conditions as well.
  /////////////////////////////////////////////////////////////////////////

  class AttributeSelector final : public SelectorNS,
    public Equatable<AttributeSelector>,
    public Comparable<AttributeSelector>
  {

    // The operator that defines the semantics of [value].
    // If this is empty, this matches any element with the given property,
    // regardless of this value. It's empty if and only if [value] is empty.
    ADD_CONSTREF(sass::string, op);

    // An assertion about the value of [name].
    // The precise semantics of this string are defined by [op].
    // If this is `null`, this matches any element with the given property,
    // regardless of this value. It's `null` if and only if [op] is `null`.
    ADD_CONSTREF(sass::string, value);

      // The modifier which indicates how the attribute selector should be
    // processed. See for example [case-sensitivity][] modifiers.
    // [case-sensitivity]: https://www.w3.org/TR/selectors-4/#attribute-case
    // If [op] is empty, this is always empty as well.
    ADD_CONSTREF(char, modifier);

    // Defines if we parsed an identifier value. Dart-sass
    // does this check again in serialize.visitAttributeSelector.
    // We want to avoid this and do the check at parser stage.
    ADD_CONSTREF(bool, isIdentifier);

  public:

    // Implement hash functionality
    size_t hash() const final;

    // By value constructor
    AttributeSelector(
      const SourceSpan& pstate,
      struct QualifiedName&& name,
      sass::string&& op = "",
      sass::string&& value = "",
      bool isIdentifier = false,
      char modifier = 0);

    // Copy constructor
    AttributeSelector(
      const AttributeSelector* ptr);

    // Implement specialized specificity function
    unsigned long specificity() const override {
      return Constants::Specificity::Attr;
    }

    IMPLEMENT_SEL_COPY_IGNORE(AttributeSelector);
    IMPLEMENT_ACCEPT(void, Selector, AttributeSelector);
    IMPLEMENT_ACCEPT(bool, Selector, AttributeSelector);

    OVERRIDE_CMP_OPERATOR(AttributeSelector, override);
    IMPLEMENT_BASE_CMP_OPERATOR(Selector, AttributeSelector);
    IMPLEMENT_BASE_CMP_OPERATOR(SelectorNS, AttributeSelector);
    IMPLEMENT_BASE_CMP_OPERATOR(SimpleSelector, AttributeSelector);

    // Implement final up-casting method
    IMPLEMENT_ISA_CASTER(AttributeSelector);
    FINALIZE_AST_NODE(AttributeSelector);
  };

  /////////////////////////////////////////////////////////////////////////
  // A pseudo-class or pseudo-element selector (e.g., `:content`
  // or `:nth-child`). The semantics of a specific pseudo selector
  // depends on its name. Some selectors take arguments, including
  // other selectors. Sass manually encodes logic for each pseudo
  // selector that takes a selector as an argument, to ensure that
  // extension and other selector operations work properly.
  /////////////////////////////////////////////////////////////////////////

  class PseudoSelector final : public SimpleSelector,
    public Equatable<PseudoSelector>,
    public Comparable<PseudoSelector>
  {

  public:
    // Derive the borrowed suffix on access so copies never retain another node's bytes.
    sass::string_view normalized() const {
      return StringUtils::unvendorView(name_);
    }

  private:

    // The non-selector argument passed to this selector. This is
    // `null` if there's no argument. If [argument] and [selector]
    // are both non-`null`, the selector follows the argument.
    ADD_CONSTREF(sass::string, argument);

    // Whether the pseudo was written with empty parentheses.
    ADD_CONSTREF(bool, hasEmptyArguments);

    // The selector argument passed to this selector. This is `null`
    // if there's no selector. If [argument] and [selector] are
    // both non-`null`, the selector follows the argument.
    ADD_CONSTREF(SelectorListObj, selector);

    // Whether this is syntactically a pseudo-class selector. This is
    // the same as [isClass] unless this selector is a pseudo-element
    // that was written syntactically as a pseudo-class (`:before`,
    // `:after`, `:first-line`, or `:first-letter`). This is
    // `true` if and only if [isSyntacticElement] is `false`.
    ADD_CONSTREF(bool, isSyntacticClass);

    // Whether this is a pseudo-class selector.
    // This is `true` if and only if [isPseudoElement] is `false`.
    ADD_CONSTREF(bool, isClass);

  public:

    bool isElement() const { return !isClass_; }

    // Value constructor
    PseudoSelector(
      const SourceSpan& pstate,
      sass::string name,
      bool element = false);

    // Copy constructor
    PseudoSelector(
      const PseudoSelector* ptr);

    bool isSuperSelector(PseudoSelector* other) const;

    bool isSuperselectorAF(SimpleSelector* other) const final;

    // Returns true if there is a wrapped selector with an
    // explicit `&` parent selector. Certainly questionable
    // since the selector list may have compound selectors
    // with and some without explicit parent selector!?
    const Selector* hasAnyExplicitParent() const final;

    bool hasInvisible() const final;

    // Implement hash functionality
    size_t hash() const final;

    // Implement for cleanup phase
    // Only considered empty if selector is
    // available but has no items in it.
    bool empty() const final;

    // Whether this is a pseudo-element selector.
    // This is `true` if and only if [isClass] is `false`.
    // A pseudo-element is made of two colons (::) followed by the name.
    // The `::` notation is introduced by the current document in order to
    // establish a discrimination between pseudo-classes and pseudo-elements.
    // For compatibility with existing style sheets, user agents must also
    // accept the previous one-colon notation for pseudo-elements introduced
    // in CSS levels 1 and 2 (namely, :first-line, :first-letter, :before and
    // :after). This compatibility is not allowed for the new pseudo-elements
    // introduced in this specification.
    bool isPseudoElement() const final { return !isClass(); }

    // Whether this is syntactically a pseudo-element selector.
    // This is `true` if and only if [isSyntacticClass] is `false`.
    bool isSyntacticElement() const { return !isSyntacticClass(); }

    bool isHost() const { return isClass_ && name_ == "host"; }

    bool isHostContext() const;

    // Returns a new [PseudoSelector] based on ourself,
    // but with the selector replaced with [selector].
    PseudoSelector* withSelector(SelectorList* selector) const;

    // Implement specialized specificity function
    // Takes the selector argument into account
    unsigned long specificity() const override;

    // Unify Pseudo selector with multiple simple selectors
    // CompoundSelector* unifyWith(CompoundSelector*);
    SimpleSelectors unify(
      const SimpleSelectors& other)
        final;

    IMPLEMENT_SEL_COPY_IGNORE(PseudoSelector);
    IMPLEMENT_ACCEPT(void, Selector, PseudoSelector);
    IMPLEMENT_ACCEPT(bool, Selector, PseudoSelector);

    OVERRIDE_CMP_OPERATOR(PseudoSelector, override);
    IMPLEMENT_BASE_CMP_OPERATOR(Selector, PseudoSelector);
    IMPLEMENT_BASE_CMP_OPERATOR(SimpleSelector, PseudoSelector);

    // Implement final up-casting method
    IMPLEMENT_ISA_CASTER(PseudoSelector);
    FINALIZE_AST_NODE(PseudoSelector);
  };

  /////////////////////////////////////////////////////////////////////////
  // Complex Selectors are the most important class of selectors.
  // A Selector List consists of Complex Selectors (separated by comma)
  // Complex Selectors are itself a list of Compounds and Combinators
  // Between each item there is an implicit ancestor of combinator
  /////////////////////////////////////////////////////////////////////////

  class ComplexSelector final : public Selector,
    public Vectorized<CplxSelComponent>,
    public Equatable<ComplexSelector>,
    public Comparable<ComplexSelector>
  {
  protected:
    SelectorCombinatorVector leadingCombinators_;
  public:
    const SelectorCombinatorVector& leadingCombinators() const { return leadingCombinators_; }
    // The leading combinators are part of `hash()` and `==`,
    // so changing them must invalidate the cached hash value.
    void leadingCombinators(SelectorCombinatorVector&& combinators)
    { leadingCombinators_ = std::move(combinators); Selector::hash_ = 0; }
    void leadingCombinators(const SelectorCombinatorVector& combinators)
    { leadingCombinators_ = combinators; Selector::hash_ = 0; }

    // Calculate specificity only once
    mutable unsigned long specificity_ = 0xFFFFFFFF;
    mutable unsigned long maxSpecificity_ = 0xFFFFFFFF;
    mutable unsigned long minSpecificity_ = 0xFFFFFFFF;

    ADD_CONSTREF(bool, chroots);
    // line break before list separator
    ADD_CONSTREF(bool, hasPreLineFeed);

    // line break after the selector?
    ADD_CONSTREF(bool, hasLineBreak);

  public:

    // bool isUseless() const;

    bool hasOneLeadingCombinators() const;
    SelectorCombinator* getLeadingCombinator() const;

    CompoundSelector* getSingleCompound() const;

    // const SelectorCombinatorVector& leadingCombinators() const;

      // Value constructor
    ComplexSelector(
      const SourceSpan& pstate,
      CplxSelComponentVector&& components = {});

    // Value constructor
    ComplexSelector(
      const SourceSpan& pstate,
      const SelectorCombinatorVector& leadingCombinators,
      const CplxSelComponentVector& components,
      bool hasLineBreak = false);

    // Value constructor
    ComplexSelector(
      const SourceSpan& pstate,
      SelectorCombinatorVector&& leadingCombinators,
      CplxSelComponentVector&& components,
      bool hasLineBreak = false);

    // Copy constructor
    ComplexSelector(
      const ComplexSelector* ptr,
      bool childless = false);

    ComplexSelector* withAdditionalCombinators(SelectorCombinatorVector&& combinators);
    ComplexSelector* withAdditionalCombinators(const SelectorCombinatorVector& combinators)
    { return withAdditionalCombinators(SelectorCombinatorVector(combinators)); }


    ComplexSelector* withAdditionalComponent(CplxSelComponent* component, const SourceSpan& span, bool forceLineBreak) const;

    ComplexSelector* concatenate(ComplexSelector* child, const SourceSpan& span, bool forceLineBreak);

    // Returns true if the first components
    // is a compound selector and fulfills
    // a few other criteria.
    bool hasInvisible() const;

    // Check if any of the selectors is/has a placeholder
    bool hasPlaceholder() const final;

    // Wrap inside another selector type
    SelectorList* wrapInList();

    // Implement hash functionality
    size_t hash() const final;

    const Selector* getExplicitParent() const;

    // Convert to value list
    List* toList() const;

    ComplexSelectors
      resolveParentSelectors(
        SelectorList* parent,
        BackTraces& traces,
        bool implicit_parent = true,
        bool preserve_parent = false);


    // Unify two complex selectors with each other
    SelectorList* unifyList(ComplexSelector* rhs);

    // Determine if given `this` is a sub-selector of `sub`
    bool isSuperselectorOf(const ComplexSelector* sub) const;

    // Specialize all specificity functions
    unsigned long specificity() const final;
    unsigned long maxSpecificity() const final;
    unsigned long minSpecificity() const final;

    IMPLEMENT_SEL_COPY_CHILDREN(ComplexSelector);
    IMPLEMENT_ACCEPT(void, Selector, ComplexSelector);
    IMPLEMENT_ACCEPT(bool, Selector, ComplexSelector);
    OVERRIDE_EQ_OPERATOR(Selector, ComplexSelector)

    // Implement final up-casting method
    IMPLEMENT_ISA_CASTER(ComplexSelector);
    FINALIZE_AST_NODE(ComplexSelector);

  };

  /////////////////////////////////////////////////////////////////////////
  // Base class for complex selector components
  /////////////////////////////////////////////////////////////////////////

  // Enumerate all possible selector combinators. There is some
  // discrepancy with dart-sass. Opted to name them as in CSS33
  enum SelectorPrefix : unsigned char { CHILD /* > */, FOLLOWING /* ~ */, SIBLING /* + */ };

  class CplxSelComponent : public AstNode,
    public Equatable<CplxSelComponent>,
    public Comparable<CplxSelComponent>,
    public Hashable
  {

    ADD_CONSTREF(SelectorCombinatorVector, combinators);

    // This component's compound selector.
    ADD_CONSTREF(CompoundSelectorObj, selector);

    // line break after list separator
    ADD_CONSTREF(bool, hasPostLineBreak);

  public:

    sass::string inspect() const;

    sass::string inspecter() const;

    void appendCombinators(const SelectorCombinatorVector& trails);

    CplxSelComponent* withAdditionalCombinators(const SelectorCombinatorVector& combinators);

    // Value constructor
    //CplxSelComponent(
    //  const SourceSpan& pstate,
    //  bool hasPostLineBreak = false);

    // Value constructor
    CplxSelComponent(
      const SourceSpan& pstate,
      SelectorCombinatorVector&& combinators,
      CompoundSelector* selector = nullptr,
      bool hasPostLineBreak = false);

    // Copy constructor
    CplxSelComponent(
      const CplxSelComponent* ptr);

    // Implement hash functionality
    size_t hash() const override;
    //void cloneChildren(const Selector*) override;

    // By default we consider instances not empty
    virtual bool empty() const { return false; }

    virtual bool hasInvisible() const { return false; }

    // Wrap inside another selector type
    ComplexSelector* wrapInComplex2();

    ComplexSelector* wrapInComplex(SelectorCombinatorVector);

    ComplexSelector* wrapInComplex(const SourceSpan& pstate, SelectorCombinatorVector);

    // To be implemented by specialization
    bool operator==(const CplxSelComponent& rhs) const override;
    bool operator<(const CplxSelComponent& rhs) const override;

    const Selector* hasAnyExplicitParent() const;

    bool hasPlaceholder() const;


    // This is a very interesting line, as it seems pointless, since the base class
    // already marks this as an unimplemented interface methods, but by defining this
    // line here, we make sure that callers know the return is a bit more specific.
    // virtual CplxSelComponent* copy(SASS_MEMORY_ARGS bool childless = false) const override = 0;

    FINALIZE_AST_NODE(CplxSelComponent);
  };

  /////////////////////////////////////////////////////////////////////////
  // A specific combinator between compound selectors
  /////////////////////////////////////////////////////////////////////////

  class SelectorCombinator : public AstNode,
    public Equatable<SelectorCombinator>,
    public Comparable<SelectorCombinator>,
    public HashCodeProvider
  {

    ADD_CONSTREF(SelectorPrefix, combinator);

    ADD_CONSTREF(bool, hasPostLineBreak);

  public:

    // Value constructor
    SelectorCombinator(
      const SourceSpan& pstate,
      SelectorPrefix combinator,
      bool hasPostLineBreak = false);

    // Copy constructor
    SelectorCombinator(
      const SelectorCombinator* ptr);

  public:

    // Some convenient boolean checkers
    bool isChild() const { return combinator_ == CHILD; }
    bool isNextSibling() const { return combinator_ == SIBLING; }
    bool isFollowingSibling() const { return combinator_ == FOLLOWING; }

    // Simple equality operators
    bool operator==(const SelectorCombinator& rhs) const final;
    bool operator<(const SelectorCombinator& rhs) const final;
    size_t hash() const final;

    sass::string toString() const override {
      switch (combinator_) {
        case CHILD: return ">";
        case SIBLING: return "+";
        case FOLLOWING: return "~";
        default: return "[NA]";
      }
    }


    FINALIZE_AST_NODE(SelectorCombinator);
  };

  /*
  class SelectorCombinator final : public CplxSelComponent
  {
  public:

    // Enumerate all possible selector combinators. There is some
    // discrepancy with dart-sass. Opted to name them as in CSS33

  private:

    // Store the type of this combinator
    ADD_CONSTREF(Combinator, combinator);

  public:

    // Value constructor
    SelectorCombinator(
      const SourceSpan& pstate,
      Combinator combinator,
      bool hasPostLineBreak = false);

    // Copy constructor
    SelectorCombinator(
      const SelectorCombinator* ptr);

    // Matches the right-hand selector if it's a direct child of the left-
    // hand selector in the DOM tree. Dart-sass also calls this `child`
    // https://developer.mozilla.org/en-US/docs/Web/CSS/Child_combinator
    bool isChildCombinator() const { return combinator_ == CHILD; } // >

    // Matches the right-hand selector if it comes after the left-hand
    // selector in the DOM tree. Dart-sass class this `followingSibling`
    // https://developer.mozilla.org/en-US/docs/Web/CSS/General_sibling_combinator
    bool isGeneralCombinator() const { return combinator_ == GENERAL; } // ~

    // Matches the right-hand selector if it's immediately adjacent to the
    // left-hand selector in the DOM tree. Dart-sass calls this `nextSibling`
    // https://developer.mozilla.org/en-US/docs/Web/CSS/Adjacent_sibling_combinator
    bool isAdjacentCombinator() const { return combinator_ == ADJACENT; } // +

    // The combinators do not add anything to the specificity
    unsigned long specificity() const final { return 0; }

    // Implement hash functionality
    size_t hash() const final;

    IMPLEMENT_SEL_COPY_IGNORE(SelectorCombinator);
    IMPLEMENT_ACCEPT(void, Selector, SelectorCombinator);
    IMPLEMENT_ACCEPT(bool, Selector, SelectorCombinator);
    IMPLEMENT_EQ_OPERATOR(Selector, SelectorCombinator);

    // Implement final up-casting method
    IMPLEMENT_ISA_CASTER(SelectorCombinator);
  };
  */
  /////////////////////////////////////////////////////////////////////////
  // A compound selector consists of multiple simple selectors. It will be
  // either implicitly or explicitly connected to its parent sass selector.
  // According to the specs we could also unify the tag selector into this,
  // as AFAICT only one tag selector is ever allowed. Further we could free
  // up the pseudo selectors from being virtual, as they must be last always.
  // https://github.com/sass/libsass/pull/3101
  /////////////////////////////////////////////////////////////////////////
  class CompoundSelector final : public Selector,
    public Vectorized<SimpleSelector>,
    public Equatable<CompoundSelector>,
    public Comparable<CompoundSelector>
  {

    // This is one of the most important flags for selectors.
    // The `&` parent selector can only occur at the start of
    // a compound selector. Interpolations `#{&}` are handle in
    // another code-path. If an explicit parent is given we will
    // not implicitly connect the selector to its scoped parent.
    ADD_CONSTREF(bool, withExplicitParent);

    ADD_CONSTREF(bool, hasPostLineBreak);

    // Calculate specificity only once
    mutable unsigned long specificity_ = 0xFFFFFFFF;
    mutable unsigned long maxSpecificity_ = 0xFFFFFFFF;
    mutable unsigned long minSpecificity_ = 0xFFFFFFFF;

  public:

    // Value Constructor
    CompoundSelector(
      const SourceSpan& pstate,
      bool hasPostLineBreak = false);

    // Value move Constructor
    CompoundSelector(
      const SourceSpan& pstate,
      SimpleSelectors&& selectors,
      bool hasPostLineBreak = false);

    CompoundSelector(
      const SourceSpan& pstate,
      const SimpleSelectors& selectors,
      bool hasPostLineBreak = false);

    // Copy constructor
    CompoundSelector(
      const CompoundSelector* ptr,
      bool childless = false);

    // Returns true if any selector is invisible.
    bool hasInvisible() const;

    // Implement for cleanup phase
    // Dispatch to underlying list
    // bool empty() const {
    //   return Vectorized::empty();
    // }

    // Implement hash functionality
    size_t hash() const final;

    // Unify two lists of simple selectors (not in dart)
    // CompoundSelector* unifyWith(CompoundSelector* rhs);

    const Selector* hasAnyExplicitParent() const final;

    bool hasPlaceholder() const final;

    // Like dart-sass, returns this compound with parent selectors resolved
    // in the selector arguments of pseudo selectors. Returns `this` if none
    // were changed, otherwise a copy (selectors may be shared, e.g. by the
    // compiled css of a module, so they must never be changed in place).
    CompoundSelector* withResolvedPseudos(
      SelectorList* parents, BackTraces& traces);

    // Resolve parents and form the final selector
    ComplexSelectors
      resolveParentSelectors2(
        SelectorList* parent,
        BackTraces& traces,
        const SelectorCombinatorVector& prefixes,
        const SelectorCombinatorVector& tails,
        bool implicit_parent = true);

    // Determine if given `this` is a sub-selector of `sub`
    bool isSuperselectorOf(const CompoundSelector* sub) const;

    // Specialize all specificity functions
    unsigned long specificity() const final;
    unsigned long maxSpecificity() const final;
    unsigned long minSpecificity() const final;

    ComplexSelector* wrapInComplex3();

    ComplexSelector* wrapInComplex(SelectorCombinatorVector prefixes, SelectorCombinatorVector tails);

    CplxSelComponent* wrapInComponent(SelectorCombinatorVector postfixes);

    IMPLEMENT_SEL_COPY_CHILDREN(CompoundSelector);
    IMPLEMENT_ACCEPT(void, Selector, CompoundSelector);
    IMPLEMENT_ACCEPT(bool, Selector, CompoundSelector);
    OVERRIDE_EQ_OPERATOR(Selector, CompoundSelector);

    // Implement final up-casting method
    IMPLEMENT_ISA_CASTER(CompoundSelector);
    FINALIZE_AST_NODE(CompoundSelector);
  };

  /////////////////////////////////////////////////////////////////////////
  // Comma-separated selector groups.
  /////////////////////////////////////////////////////////////////////////
  class SelectorList final : public Selector,
    public Vectorized<ComplexSelector>,
    public Equatable<SelectorList>,
    public Comparable<SelectorList>
  {
  private:

    // Calculate specificity only once
    mutable unsigned long maxSpecificity_ = 0xFFFFFFFF;
    mutable unsigned long minSpecificity_ = 0xFFFFFFFF;

  public:

    // Reset all cached values after the items were changed in place
    // (used by the extender, see `ExtensionStore::extendListInPlace`)
    void resetCaches() {
      maxSpecificity_ = 0xFFFFFFFF;
      minSpecificity_ = 0xFFFFFFFF;
      Selector::hash_ = 0;
      Vectorized<ComplexSelector>::hash_ = 0;
    }

    // Value move constructor
    SelectorList(
      const SourceSpan& pstate,
      ComplexSelectors && = {});

    // Copy constructor
    SelectorList(const SelectorList* ptr,
      bool childless = false);

    // Implement hash functionality
    size_t hash() const final;

    Box* sealed();

    // Unify two selector lists with each other
    SelectorList* unifyWith(SelectorList*) const;

    const Selector* getExplicitParent() const;

    // Convert to `List` or `Null`
    Value* toValue() const;

    SelectorList* resolveParentSelectors(
      SelectorList* parent,
      BackTraces& traces,
      bool implicit_parent = true,
      bool preserve_parent = false);

    // Check if any of the selectors is/has a placeholder
    bool hasPlaceholder() const final;

    // Determine if given `this` is a sub-selector of `sub`
    bool isSuperselectorOf(const SelectorList* sub) const;

    // This implementation is not available, don't call
    unsigned long specificity() const final {
      throw std::runtime_error("specificity not implemented");
    }

    // Specialize min and max specificity functions
    unsigned long maxSpecificity() const final;
    unsigned long minSpecificity() const final;

    sass::string toString() const override {
      return toValue()->toCss();
    }

    IMPLEMENT_SEL_COPY_CHILDREN(SelectorList);
    IMPLEMENT_ACCEPT(void, Selector, SelectorList);
    IMPLEMENT_ACCEPT(bool, Selector, SelectorList);
    OVERRIDE_EQ_OPERATOR(Selector, SelectorList);

    // Implement final up-casting method
    IMPLEMENT_ISA_CASTER(SelectorList);
    FINALIZE_AST_NODE(SelectorList);
  };

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  static size_t ids = 0;

  class ModifiableBox : public RefCounted, public Equatable<ModifiableBox>, Comparable<ModifiableBox> {
  public:

    size_t id = 0;

    SelectorListObj value;

    ModifiableBox() {
      // std::cerr << "## NEW EMPTY BOX " << dbh() << "\n";
      id = ++ids;
    };

    ModifiableBox(SelectorList* list)
      : value(list)
    {
      id = ++ids;
      // std::cerr << "## NEW MODIFIABLE BOX " << dbh() << "\n";
    };

    size_t dbh() const {
      return id;
    }

    bool operator==(const ModifiableBox& rhs) const final;
    bool operator<(const ModifiableBox& rhs) const final;

    size_t hash() const {
      return value->hash();
      // return (size_t)(this);
    }

    sass::string toString() const;

    Box* seal();

  };

  class Box : public RefCounted, public Equatable<Box>, public Comparable<Box>  {
  public:

    ModifiableBoxObj _inner;

    Box() : _inner() {};

    Box(ModifiableBoxObj mbox);

    bool operator==(const Box& rhs) const final;
    bool operator<(const Box& rhs) const final;


    //bool operator==(Box& rhs);

    size_t hash() const;

  };

}

#endif
