/*****************************************************************************/
/* Part of LibSass, released under the MIT license (See LICENSE.txt).        */
/*****************************************************************************/
#include "extender.hpp"

#include "permutate.hpp"
#include "callstack.hpp"
#include "extension.hpp"
#include "exceptions.hpp"
#include "dart_helpers.hpp"
#include "ast_selectors.hpp"
#include "ast_helpers.hpp"
#include "ast_css.hpp"

#include "debugger.hpp"
#include <algorithm>
#include <utility>

namespace Sass {



  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////


  bool Box::operator==(const Box& rhs) const {
    return &_inner == &rhs._inner;
  }

  bool Box::operator<(const Box& rhs) const {
    return &_inner < &rhs._inner;
  }

  bool ModifiableBox::operator==(const ModifiableBox& rhs) const {
    return false; // &_inner == &rhs._inner;
  }

  bool ModifiableBox::operator<(const ModifiableBox& rhs) const {
    return false; //  &_inner < &rhs._inner;
  }

  sass::string ModifiableBox::toString() const
  {
    sass::sstream str;
    str << "MBOX{" << id << "} ";
    if (value == nullptr) {
      str << "null";
    }
    else {
      str << value->toString();
    }
    return str.str();
  }

  size_t Box::hash() const {
    return (size_t)&_inner;
  }

  Box* ModifiableBox::seal() {
    return new Box(this);
  }

  Box::Box(ModifiableBoxObj mbox) {
    _inner = std::move(mbox);
  }



  /////////////////////////////////////////////////////////////////////////
  // Constructor with specific [mode].
  // [traces] are needed to throw errors.
  /////////////////////////////////////////////////////////////////////////
  ExtensionStore::ExtensionStore(ExtendMode mode, BackTraces& traces) :
    mode(mode),
    traces(&traces),
    selectors54(),
    extensionsByExtender(),
    mediaContexts(),
    sourceSpecificity(),
    originals91() // 1048576
  {
    // originals91.max_load_factor(2);
  }
  ExtensionStore::~ExtensionStore()
  {
    return;
    //std::map<int, int> histogram;
    //for (size_t i = 0; i < originals91.bucket_count(); ++i)
    //  ++histogram[originals91.bucket_size(i)];
    //for (auto& kv : histogram)
    //  std::cerr << ".bucket_size() " << kv.first << " seen "
    //  << kv.second << " times\n";
    //
    //std::cerr << "BUCKETS " << originals91.size() <<
    //  " in " << originals91.bucket_count() << "\n";
    // auto asd = originals91.bucket({});
    // std::cerr << "BUCKET SIZE IS " << originals91.bucket_size(asd) << "\n";
    // std::cerr << "load factor " << originals91.load_factor() << ", max " << originals91.max_load_factor() << "\n";
    // auto it = originals91.begin(asd);
    // while (it != originals91.end(asd)) {
    //   std::cerr << "HAVING INSIDE BUCKET\n";
    //   ++it;
    // }
    // originals91.find({});
    // bukts: 524288
    // items: 262145
  }

  // extensionsWhereTarget((target) = > !originalSelectors.contains(target))
  void ExtensionStore::addNonOriginalSelectors(
    const ExtSmplSelSet& originalSelectors,
    ExtSet& unsatisfiedExtensions) const
  {
    for (const auto& entry : extensionsBySelector) {
      // Skip if entry is known in original selectors (by ptr)
      if (originalSelectors.count(entry.first)) continue;
      for (const auto& extension : entry.second) {
        // ToDo: check why we have this here!?
        if (extension.second->isOptional) continue;
        if (extension.second->target.isNull()) {
          continue;
        }
        extension.second->AddAllTo(unsatisfiedExtensions);
      }
    }
  }

  // extensionsWhereTarget((target) = > !originalSelectors.contains(target))
  void ExtensionStore::delNonOriginalSelectors(
    const ExtSmplSelSet& originalSelectors,
    ExtSet& unsatisfiedExtensions) const
  {
    for (const auto& entry : extensionsBySelector) {
      if (!originalSelectors.count(entry.first)) continue;
      for (const auto& extension : entry.second) {
        if (extension.second.isNull()) continue;
        extension.second->EraseAllFrom(unsatisfiedExtensions);
      }
    }
  }

  /////////////////////////////////////////////////////////////////////////
  // Extends [selector] with [source] extender and [targets] extendees.
  // This works as though `source {@extend target}` were written in the
  // stylesheet, with the exception that [target] can contain compound
  // selectors which must be extended as a unit.
  /////////////////////////////////////////////////////////////////////////
  SelectorListObj ExtensionStore::extend(
    const SelectorListObj& selector,
    const SelectorListObj& source,
    const SelectorListObj& targets,
    Logger& logger)
  {
    return extendOrReplace(selector, source, targets, ExtendMode::TARGETS, logger);
  }
  // EO ExtensionStore::extend

  /////////////////////////////////////////////////////////////////////////
  // Returns a copy of [selector] with [targets] replaced by [source].
  /////////////////////////////////////////////////////////////////////////
  SelectorListObj ExtensionStore::replace(
    const SelectorListObj& selector,
    const SelectorListObj& source,
    const SelectorListObj& targets,
    Logger& logger)
  {
    return extendOrReplace(selector, source, targets, ExtendMode::REPLACE, logger);
  }
  // EO ExtensionStore::replace

  /////////////////////////////////////////////////////////////////////////
  // A helper function for [extend] and [replace].
  /////////////////////////////////////////////////////////////////////////
  SelectorListObj ExtensionStore::extendOrReplace(
    const SelectorListObj& selector,
    const SelectorListObj& source,
    const SelectorListObj& targets,
    const ExtendMode mode,
    Logger& logger)
  {

    ExtensionStoreObj extender = SASS_MEMORY_NEW(ExtensionStore, mode, logger);

    if (selector->isInvisible() == false) {
      for (auto& original : selector->elements()) {
        extender->originals91.insert(original);
      }
    }

    SelectorListObj results = selector; // SASS_MEMORY_COPY(selector);

    //std::cerr << "selector " << selector->inspect() << "\n";
    //std::cerr << "source " << source->inspect() << "\n";
    //std::cerr << "targets " << targets->inspect() << "\n";

    for (auto& complex : targets->elements()) {

      if (auto* compound = complex->getSingleCompound()) {

        ExtSelExtMap extensions;

        for (auto& simple : compound->elements()) {
          for (auto& src : source->elements()) {
            extensions[simple][src] = SASS_MEMORY_NEW(Extension,
              complex->pstate(), src, simple, {}, false, true);
          }
        }
        results = extender->extendList(results, extensions, {});

      }
      else {
        throw Exception::RuntimeException(logger,
          "Can't extend complex selector " +
          complex->inspect() + ".");
      }
    }

    return results;

  }
  // EO extendOrReplace

  /////////////////////////////////////////////////////////////////////////
  // The set of all simple selectors in style rules handled
  // by this extender. This includes simple selectors that
  // were added because of downstream extensions.
  /////////////////////////////////////////////////////////////////////////
  // ExtSmplSelSet ExtensionStore::getSimpleSelectors() const
  // {
  //   ExtSmplSelSet set;
  //   for (auto& entry : selectors54) {
  //     set.insert(entry.first);
  //   }
  //   return set;
  // }
  // EO getSimpleSelectors

  /////////////////////////////////////////////////////////////////////////
  // Check for extends that have not been satisfied.
  // Returns true if any non-optional extension did not
  // extend any selector. Updates the passed reference
  // to point to that Extension for further analysis.
  /////////////////////////////////////////////////////////////////////////

  /////////////////////////////////////////////////////////////////////////
  // Returns an extension that combines [left] and [right]. Throws
  // a [SassException] if [left] and [right] have incompatible
  // media contexts. Throws an [ArgumentError] if [left]
  // and [right] don't have the same extender and target.
  /////////////////////////////////////////////////////////////////////////
  Extension* ExtensionStore::mergeExtension(
    Extension* lhs, Extension* rhs, BackTraces& traces)
  {

    if (rhs == nullptr) return lhs;
    if (lhs == nullptr) return rhs;
    // Like dart-sass, extensions with different media contexts can't be merged
    if (!lhs->mediaContext.isNull() && !rhs->mediaContext.isNull() &&
      !ObjEqualityFn<CssMediaQueryVectorObj>(lhs->mediaContext, rhs->mediaContext)) {
      CallStackFrame frame(traces, rhs->pstate);
      throw Exception::RuntimeException(traces, "You may not @extend the same "
        "selector from within different media queries.");
    }

    // If one extension is optional and doesn't add a
    // special media context, it doesn't need to be merged.
    if (rhs->isOptional && rhs->mediaContext.isNull()) return lhs;
    if (lhs->isOptional && lhs->mediaContext.isNull()) return rhs;

    Extension* rv = SASS_MEMORY_NEW(Extension, *lhs);
    // ToDo: is this right?
    rv->isOptional = true;
    rv->isOriginal = false;
    return rv;
  }
  // EO mergeExtension

  /////////////////////////////////////////////////////////////////////////
  // Helper function to copy extension between maps
  /////////////////////////////////////////////////////////////////////////
  // Seems only relevant for sass 4.0 modules
  /////////////////////////////////////////////////////////////////////////
  /* void mapCopyExts(
    ExtSelExtMap& dest,
    const ExtSelExtMap& source)
  {
    for (auto it : source) {
      SimpleSelectorObj key = it.first;
      ExtSelExtMapEntry& inner = it.second;
      ExtSelExtMap::iterator dmap = dest.find(key);
      if (dmap == dest.end()) {
        dest.insert(std::make_pair(key, inner));
      }
      else {
        ExtSelExtMapEntry& imap = dmap->second;
        // ToDo: optimize ordered_map API!
        // ToDo: we iterate and fetch the value
        for (ComplexSelectorObj& it2 : inner) {
          imap.insert(it2, inner.get(it2));
        }
      }
    }
  } */
  // EO mapCopyExts

  /////////////////////////////////////////////////////////////////////////
  // Adds [selector] to this extender, with [selectorSpan] as the span covering
  // the selector and [ruleSpan] as the span covering the entire style rule.
  // Extends [selector] using any registered extensions, then returns an empty
  // [ModifiableCssStyleRule] with the resulting selector. If any more relevant
  // extensions are added, the returned rule is automatically updated.
  // The [mediaContext] is the media query context in which the selector was
  // defined, or `null` if it was defined at the top level of the document.
  /////////////////////////////////////////////////////////////////////////
  Box* ExtensionStore::addSelector(
    const SelectorListObj& input,
    CssMediaQueryVector* mediaContext)
  {

    SelectorList* selector = input;
    SelectorList* original = selector;

    if (!original->isInvisible()) {
      // originals91.reserve(originals91.size() + selector->size());
      // for (const auto& complex : *selector)
      originals91.insert(original->begin(), original->end());
    }

    if (!extensionsBySelector.empty()) {

      selector = extendList(selector, extensionsBySelector, mediaContext);

      // Dart-Sass upgrades error here
    }

    ModifiableBoxObj rv = new ModifiableBox(selector);
    if (mediaContext != nullptr && !mediaContext->empty()) {
      mediaContexts[rv] = mediaContext;
    }

    // std::cerr << "[ADD] Selector is now [" << rv->value->toString() << "] at box ref {" << rv->dbh() << "}\n";

    _registerSelector(selector, rv);

    return rv->seal();
    // Dart-Sass returns wrapped in modifiable
  }
  // EO addSelector (checked)

  /////////////////////////////////////////////////////////////////////////
  // Registers the [SimpleSelector]s in [list]
  // to point to [rule] in [selectors].
  /////////////////////////////////////////////////////////////////////////
  void ExtensionStore::_registerSelector(
    const SelectorListObj& list,
    const ModifiableBoxArg& rule,
    bool onlyPublic)
  {
    if (list.isNull() || list->empty()) return;
    // std::cerr << "Reg selector " << rule.ptr() << " - " << rule->value->inspect() << " => Box ref " << rule->dbh() << "\n";
    for (auto& complex : list->elements()) {
      // std::cerr << "REGISTER SELECTOR " << complex->inspect() << "\n";
      for (auto& component : complex->elements()) {
        if (auto& compound = component->selector()) {
          for (const SimpleSelectorObj& simple : compound->elements()) {
            // Creating this structure can take up to 5%
            // std::cerr << "+ Register " << simple->inspect() << "\n";
            selectors54[simple].insert(rule);
            if (const PseudoSelector* pseudo = simple->isaPseudoSelector()) {
              if (pseudo->selector() != nullptr) {
                _registerSelector(pseudo->selector(), rule);
              }
            }
          }
        }
      }
    }
  }


  // EO _registerSelector (checked)

  /////////////////////////////////////////////////////////////////////////
  // Adds an extension to this extender. The [extender] is the selector for the
  // style rule in which the extension is defined, and [target] is the selector
  // passed to `@extend`. The [extend] provides the extend span and indicates
  // whether the extension is optional. The [mediaContext] defines the media query
  // context in which the extension is defined. It can only extend selectors
  // within the same context. A `null` context indicates no media queries.
  /////////////////////////////////////////////////////////////////////////
  // ToDo: rename extender to parent, since it is not involved in extending stuff
  // ToDo: check why dart sass passes the ExtendRule around (is this the main selector?)
  /////////////////////////////////////////////////////////////////////////
  // Note: this function could need some logic cleanup
  /////////////////////////////////////////////////////////////////////////

  static void _simpleSelector(ComplexSelector* sel, sass::vector<SimpleSelector*>& simples) {
    for (const auto& component : sel->elements()) {
      if (component->selector() == nullptr) continue;
      for (const auto& simple : component->selector()->elements()) {
        simples.push_back(simple);
        if (auto pseudo = simple->isaPseudoSelector()) {
          if (pseudo->selector() == nullptr) continue;
          for (const auto& iner : pseudo->selector()->elements()) {
            _simpleSelector(iner, simples);
          }
        }
      }
    }
  }

  void ExtensionStore::addExtension(
    const SelectorListObj& extender,
    const SimpleSelectorObj& target,
    CssMediaQueryVector* mediaContext,
    const ExtendRuleObj& extend,
    bool is_optional)
  {

    // std::cerr << "ADD EXTENSION AT " << this << ": " << extender->inspect() << "\n";
    // std::cerr << " for target " + target->inspect() + "\n";
    // std::cerr << " with selectors " + ExtSelToStr(selectors54) + "\n";

    auto rules = selectors54.find(target);
    bool hasRule = rules != selectors54.end();

    ExtSelExtMapEntry newExtensions;

    // ToDo: we check this here first and fetch the same? item again after the loop!?
    bool hasExistingExtensions = extensionsByExtender.find(target) != extensionsByExtender.end();

    // Get existing extensions for the given target (SimpleSelector)
    ExtSelExtMapEntry& sources = extensionsBySelector[target];

    // std::cerr << "EXTENDER HAS " << extender->elements().size() << "\n";

    for (auto& complex : extender->elements()) {
      if (complex->isUseless()) continue;
      // std::cerr << "+++ " << complex->inspect() << "\n";
      ExtensionObj extension = SASS_MEMORY_NEW(Extension,
        extend->pstate(),
        complex, target, mediaContext, false, is_optional);
      auto existingExtension = sources.find(complex);
      if (existingExtension != sources.end()) {
        // If there's already an extend from [extender] to [target],
        // we don't need to re-run the extension. We may need to
        // mark the extension as mandatory, though.
        existingExtension.value() = mergeExtension(
          existingExtension.value(), extension, *traces);
        // ToDo: implement behavior once use case is found!?
        // ToDo: mergeExtension needs error checks etc.
        continue;
      }

      // std::cerr << "+HAS EXT FOR SMP " << extensionsBySimpleSelector[target].size() << "\n";

      sources[complex] = extension;

      // register inner selector here too
      sass::vector<SimpleSelector*> simples;
      _simpleSelector(complex, simples);
          for (auto& simple : simples) {
            //std::cerr << "ADD NEW [" << simple->toString() << "]\n";
            extensionsByExtender[simple].emplace_back(extension);
            if (sourceSpecificity.find(simple) == sourceSpecificity.end()) {
              // Only source specificity for the original selector is relevant.
              // Selectors generated by `@extend` don't get new specificity.
              // ToDo: two map structures with the same key is inefficient
              sourceSpecificity[simple] = complex->maxSpecificity();
            }
      }

      if (hasRule || hasExistingExtensions) {
        newExtensions[complex] = extension;
      }

    }
    // EO foreach complex

    // std::cerr << "+NOW EXT FOR SMP " << extensionsByExtender[target].size() << "\n";
    if (newExtensions.empty()) {
      return;
    }

    ExtSelExtMap newExtensionsByTarget;
    newExtensionsByTarget.insert(std::make_pair(target, newExtensions));
    // ToDo: do we really need to fetch again (see top off fn)
    auto existingExtensions = extensionsByExtender.find(target);
    if (existingExtensions != extensionsByExtender.end()) {
      if (hasExistingExtensions && !existingExtensions->second.empty()) {
        // Seems only relevant for sass 4.0 modules

        ExtSelExtMap additionalExtensions = _extendExistingExtensions(
          existingExtensions->second, newExtensionsByTarget);

        // Seems only relevant for sass 4.0 modules
        if (!additionalExtensions.empty()) {
          mapAddAllNested(newExtensionsByTarget, additionalExtensions);
        }
      }
    }

    if (hasRule) {
      _extendExistingSelectors(selectors54[target], newExtensionsByTarget);
    }

  }
  // EO addExtension (checked)


  /////////////////////////////////////////////////////////////////////////
  // Extend [extensions] using [newExtensions]. Note that this does duplicate
  // some work done by [_extendExistingStyleRules],  but it's necessary to
  // expand each extension's extender separately without reference to the full
  // selector list, so that relevant results don't get trimmed too early.
  //
  // Returns extensions that should be added to [newExtensions] before
  // extending selectors in order to properly handle extension loops such as:
  //
  //     .c {x: y; @extend .a}
  //     .x.y.a {@extend .b}
  //     .z.b {@extend .c}
  //
  // Returns `null` (Note: empty map) if there are no extensions to add.
  /////////////////////////////////////////////////////////////////////////
  // Note: maybe refactor to return `bool` (and pass reference)
  // Note: dart-sass throws an error in here
  /////////////////////////////////////////////////////////////////////////
  ExtSelExtMap ExtensionStore::_extendExistingExtensions(
    const sass::vector<ExtensionObj> oldExtensions, // must copy
    const ExtSelExtMap& newExtensions)
  {

    ExtSelExtMap additionalExtensions;

    // std::cerr << "_extendExistingExtensions << " << oldExtensions.size() << "\n";

    // During the loop `oldExtensions` vector might be changed.
    // Callers normally pass this from `extensionsByExtender` and
    // that points back to the `sources` vector from `extensions`.
    for (size_t i = 0, iL = oldExtensions.size(); i < iL; i += 1) {

      // std::cerr << "      A -> " << oldExtensions.size() << "\n";

      const ExtensionObj& extension = oldExtensions[i];
      if (extension == nullptr) continue;
      const Extender& extender = extension->extender;
      SimpleSelectorObj& target = extension->target;
      if (target == nullptr) continue;
      CssMediaQueryVector* mediaContext = extension->mediaContext;
      // if (mediaContext == nullptr) {
      //   std::cerr << "WHAT THE 3\n";
      //   continue;
      // }

      // Get all registered extensions for this (SimpleSelector) target
      ExtSelExtMapEntry& sources = extensionsBySelector[target];

      // std::cerr << "Got sources " << ExtSelToStr(sources) << "\n";

      // Do the actual extending of the selector on extender
      ComplexSelectors selectors(extendComplex(
        extender.selector, newExtensions, mediaContext));

      // std::cerr << "      B -> " << oldExtensions.size() << "\n";

      // Dart-sass upgrades error?

      if (selectors.empty()) {
        // Should not happen?
        continue;
      }

      bool first = false, containsExtension =
        ObjEqualityFn(selectors.front(), extender.selector);

      for (auto& complex : selectors) {

        // If the output contains the original complex
        // selector, there's no need to recreate it.
        if (containsExtension && first) {
          first = false;
          continue;
        }

        ExtensionObj withExtender =
          extension->withExtender(complex);
        auto it = sources.find(complex);
        if (it != sources.end()) {
          it.value() = mergeExtension(
            it.value(), withExtender, *traces);
          // std::cerr << "      C1 -> " << oldExtensions.size() << "\n";
        }
        else {
          sources[complex] = withExtender;
          // Seems only relevant for sass 4.0 modules
          for (const auto& component : complex->elements()) {
            if (const auto& compound = component->selector()) {
              for (const auto& simple : compound->elements()) {
                auto& foo = extensionsByExtender[simple];
                // std::cerr << "      C2 -> " << &oldExtensions << " vs " << &foo << "\n";
                // This may change oldExtensions!
                foo.emplace_back(withExtender);
                // std::cerr << "      C2 -> " << oldExtensions.size() << "\n";
              }
            }
          }
          if (newExtensions.find(target) != newExtensions.end()) {
            ExtSelExtMapEntry& entry = additionalExtensions[target];
            entry.emplace(std::make_pair(complex, withExtender));
            // std::cerr << "      C3 -> " << oldExtensions.size() << "\n";
          }
        }
      }
    }

    return additionalExtensions;

  }
  // EO _extendExistingExtensions (checked/complex)

  /////////////////////////////////////////////////////////////////////////
  // Extend [extensions] using [newExtensions].
  /////////////////////////////////////////////////////////////////////////
  // Note: dart-sass throws an error in here
  /////////////////////////////////////////////////////////////////////////
  void ExtensionStore::_extendExistingSelectors(
    const ExtListSelSet& selectors,
    const ExtSelExtMap& newExtensions)
  {
   // exit(1);
    // register may extend what we iterate
    //sass::vector<SelectorList*> copy(
    //  selectors.begin(), selectors.end());
    // Is a modifyableCssStyleRUle in dart sass
    for (ModifiableBox* selector : selectors) {
      CssMediaQueryVector* mediaContext = nullptr;
      auto it = mediaContexts.find(selector);
      if (it != mediaContexts.end()) {
        mediaContext = it->second;
      }

      //std::cerr << "Extend existing selector => " << selector->toString() << "\n";

      // If no extends happened (for example because unification
      // failed), we don't need to re-register the selector again.
      // LibSass Note: we pass the result instead of assigning
      // Instead it passes back if the extend succeeded therefore
      // we do not need the `identical` check that Dart-Sass has
      //std::cerr << "extend selector [" << selector->inspect() << "]\n";
//      if (extendList(selector->value, newExtensions, mediaContext, nullptr)) {
//        //std::cerr << "extended selector " << selector->inspect() << "\n";
//        //std::cerr << "Register existing selector " << selector->toString() << "\n";
//        _registerSelector(selector->value, selector);
//       // std::cerr << "REGGED EXISTING " << selector->inspect() << "\n";
//      }

      // Fast path: change a big list in place if this box is its only
      // owner (lists from `extendList` are only referenced by the box; the
      // original list of a rule is also on the selector stack etc.). Above
      // 250 items `_trim` returns its input, and lists only grow, so the
      // result is the same as the copy from `extendList`. This avoids
      // copying (and re-registering) the whole list on every `@extend`,
      // which made many extensions of one target quadratic.
      if (selector->value->refcount == 1 && selector->value->size() > 250) {
        // Index of the items, so we only look at those that may match
        BoxIndex& index = boxIndexes[selector];
        if (index.list != selector->value.ptr()) {
          index = BoxIndex();
          index.box = selector;
          index.list = selector->value.ptr();
          for (const ComplexSelectorObj& complex : selector->value->elements()) {
            index.add(complex);
          }
        }
        ComplexSelectors added;
        if (extendListInPlace(selector->value, newExtensions, mediaContext, index, added)) {
          // Only the new items need to be registered (the others already
          // are for this rule, registering is idempotent)
          SelectorListObj fresh = SASS_MEMORY_NEW(SelectorList,
            selector->value->pstate(), std::move(added));
          _registerSelector(fresh, selector);
        }
        continue;
      }

      SelectorList* old = selector->value;

      selector->value = extendList(selector->value, newExtensions, mediaContext);

      // The box may get a new list, an index for the old one is invalid
      if (old != selector->value) boxIndexes.erase(selector);

      // std::cerr << "[EXT] Box is now [" << selector->value->toString() << "] at box ref {" << selector->dbh() << "}\n";

      if (old != selector->value) {

        // std::cerr << "EXTENDED TO " << selector->value->toString() << "\n";
        _registerSelector(selector->value, selector);
      }

      // if (extendList(selector->value, newExtensions, mediaContext, nullptr)) {
      //   //std::cerr << "extended selector " << selector->inspect() << "\n";
      //   //std::cerr << "Register existing selector " << selector->toString() << "\n";
      //   _registerSelector(selector->value, selector);
      //   // std::cerr << "REGGED EXISTING " << selector->inspect() << "\n";
      // }

    }
  }
  // EO _extendExistingSelectors (checked)

  /////////////////////////////////////////////////////////////////////////
  /// Extends [this] with all the extensions in [extensions].
  /// These extensions will extend all selectors already in [this],
  /// but they will *not* extend other extensions from [extenders].
  /////////////////////////////////////////////////////////////////////////

  Extension* ExtensionStore::mergeExtension2(
    Extension* lhs, Extension* rhs, BackTraces& traces)
  {

    if (rhs == nullptr) return lhs;
    if (lhs == nullptr) return rhs;
    // Like dart-sass, extensions with different media contexts can't be merged
    if (!lhs->mediaContext.isNull() && !rhs->mediaContext.isNull() &&
      !ObjEqualityFn<CssMediaQueryVectorObj>(lhs->mediaContext, rhs->mediaContext)) {
      CallStackFrame frame(traces, rhs->pstate);
      throw Exception::RuntimeException(traces, "You may not @extend the same "
        "selector from within different media queries.");
    }

    // If one extension is optional and doesn't add a
    // special media context, it doesn't need to be merged.
    if (rhs->isOptional && rhs->mediaContext.isNull()) return lhs;
    if (lhs->isOptional && lhs->mediaContext.isNull()) return rhs;

    Extension* rv = SASS_MEMORY_NEW(Extension, *lhs);
    // ToDo: is this right?
    rv->isOptional = true;
    rv->isOriginal = false;
    rv->merged = rhs;
    return rv;
  }


  void ExtensionStore::addExtensions(
    sass::vector<ExtensionStoreObj>& extensionStores) {

    // Extensions already in [this] whose extenders are extended by
    // [extensions], and thus which need to be updated.
    sass::vector<ExtensionObj> extensionsToExtend;

    // Selectors that contain simple selectors that are extended by
    // [extensions], and thus which need to be extended themselves.
    ExtListSelSet selectorsToExtend;

    // An extension map with the same structure as [_extensions] that only
    // includes extensions from [extensionStores].
    ExtSelExtMap newExtensions;

    bool hasSelectors = false;
    bool hasExtensions = false;

    // std::cerr << "=======================\n";

    for (ExtensionStore* extensionStore : extensionStores) {

      // std::cerr << "add extensions " << extensionStore << "\n";

      if (extensionStore->isEmpty()) continue;

      mapAddAll(sourceSpecificity, extensionStore->sourceSpecificity);

      auto& extensions = extensionStore->extensionsBySelector;
      // for (auto& extension : extensions) {
      for (auto it = extensions.begin(); it != extensions.end(); ++it) {

        auto& target = it->first;
        // auto& newSources = it.value();
        ExtSelExtMapEntry& newSources = sass_map_itval(it); // .value();

        // Private selectors can't be extended across module boundaries.
        if (auto* placeholder = target->isaPlaceholderSelector()) {
          if (placeholder->isPrivate93()) continue; // continue?
        }

        // Find existing extensions to extend.
        auto extensionsForTargetIt = extensionsByExtender.find(target);
        if ((hasExtensions = (extensionsForTargetIt != extensionsByExtender.end()))) {
          auto& extensionsForTarget = extensionsForTargetIt->second;
          extensionsToExtend.insert(extensionsToExtend.end(),
            extensionsForTarget.begin(), extensionsForTarget.end());
        }

        // Find existing selectors to extend.
        /*std::cerr << "look for " << target->toString() << " " << target << "\n";
        for (auto& foo : selectors54) {
          std::cerr << "  candidate " << foo.first->toString() << " " << foo.first << "\n";
        }*/
        auto selectorsForTargetIt = selectors54.find(target);
        if ((hasSelectors = (selectorsForTargetIt != selectors54.end()))) {
          // std::cerr << "FOUND SOME " << selectorsForTargetIt->second.size() << "\n";
          const ExtListSelSet& selectorsForTarget = selectorsForTargetIt->second;
          /*for (auto& qwe : selectorsForTarget) {
            std::cerr << "+ append to extend " << qwe->toString() << "\n";
          }*/
          selectorsToExtend.insert(selectorsForTarget.begin(), selectorsForTarget.end());
        }

        // Add [newSources] to [_extensions].
        auto existingSourcesIt = extensionsBySelector.find(target);
        if (existingSourcesIt == extensionsBySelector.end()) {
          extensionsBySelector[target] = newSources;
          if (hasExtensions || hasSelectors) {
          //   for (auto& qwe : newSources) {
          //     std::cerr << "ADDDD " << qwe.first->toString() << "\n";
          //   }
            newExtensions[target] = newSources;
          }
        }
        else {
          auto& existingSources = sass_map_itval(existingSourcesIt);
          ExtSelExtMapEntry* pendingSources = nullptr;
          // auto& existingSources = existingSourcesIt.value();
          for (auto source = newSources.begin(); source != newSources.end(); ++source) {
          // for (auto& source : newSources) {
            auto& extender = source->first;
            // source is always hopscotch?
            auto& extension = source.value();

            // If [extender] already extends [target] in [_extensions], we don't
            // need to re-run the extension.
            auto existingSource = existingSources.find(extender);
            if (existingSource == existingSources.end()) {
              existingSources[extender] = extension;
            }
            else {
              extension = existingSource.value() =
                mergeExtension2(existingSource.value(), extension, *traces);
            }
            if (hasExtensions || hasSelectors) {
              if (pendingSources == nullptr) pendingSources = &newExtensions[target];
              (*pendingSources)[extender] = extension;
            }
          }
        }
      }
    }

    // We can ignore the return value here because it's only useful for extend
    // loops, which can't exist across module boundaries.
    _extendExistingExtensions(extensionsToExtend, newExtensions);
    _extendExistingSelectors(selectorsToExtend, newExtensions);

  }
  // EO addExtensions (checked/new)

  // Cheap pre-check for `extendComplex`: returns false if [complex] can't be
  // extended by [extensions], i.e. none of its simple selectors is a target
  // and it has no selector pseudos (like `:is(...)`, which are extended
  // recursively via `extendPseudo`). `extendComplex` returns an empty result
  // in that case too, but only after walking all compounds and simples
  // through `extendCompound` and `extendSimple`. When many selectors extend
  // the same target, the target's selector list grows with every `@extend`
  // and almost none of its items contain the target, so this was most of
  // the work (lookup is the same as in `extendWithoutPseudo`).
  // [targetHashes] are the (cached) hashes of the keys in [extensions].
  // Equal selectors have equal hashes, so only a matching hash needs the
  // real lookup (comparing selectors is much more expensive than this).
  static bool mayExtendComplex(
    const ComplexSelector* complex,
    const ExtSelExtMap& extensions,
    const sass::vector<size_t>& targetHashes)
  {
    for (const CplxSelComponentObj& component : complex->elements()) {
      const CompoundSelector* compound = component->selector();
      if (compound == nullptr) continue;
      for (const SimpleSelectorObj& simple : compound->elements()) {
        if (const PseudoSelector* pseudo = simple->isaPseudoSelector()) {
          if (pseudo->selector()) return true;
        }
        const size_t hash = simple->hash();
        for (size_t targetHash : targetHashes) {
          if (hash != targetHash) continue;
          if (extensions.find(simple) != extensions.end()) return true;
          break;
        }
      }
    }
    return false;
  }

  /////////////////////////////////////////////////////////////////////////
  // Extends [list] using [extensions].
  /////////////////////////////////////////////////////////////////////////
  SelectorList* ExtensionStore::extendList(
    const SelectorListObj& list,
    const ExtSelExtMap& extensions, // Move?
    CssMediaQueryVector* mqContext)
  {
    // Hashes of all targets for the cheap pre-check
    sass::vector<size_t> targetHashes;
    targetHashes.reserve(extensions.size());
    for (const auto& kv : extensions) {
      targetHashes.push_back(kv.first->hash());
    }
    // This could be written more simply using [List.map], but we want to
    // avoid any allocations in the common case where no extends apply.
    ComplexSelectors results;
    for (auto cur = list->begin(), end = list->end(); cur != end; cur ++)
    {
      const ComplexSelectorObj& complex = *cur;

      // std::cerr << " - extended in " << complex->toString() << "\n";
      // Skip the full extension if no target can match (same result)
      ComplexSelectors extended;
      if (mayExtendComplex(complex, extensions, targetHashes)) {
        extended = extendComplex(complex, extensions, mqContext);
      }
      // std::cerr << " + extended out " << VecToString2(extended) << "\n";

      if (extended.empty()) {
        // std::cerr << " => result was empty, abort\n";
        if (!results.empty()) {
          results.emplace_back(complex);
        }
      }
      else {
        if (results.empty()) {
          // Insert leading list items
          results.insert(results.end(),
            list->begin(), cur);
        }
        // Append results to extended
        results.insert(results.end(),
          std::make_move_iterator(extended.begin()),
          std::make_move_iterator(extended.end()));
        // Each extension may multiply the list (k^n after n steps)
        assertSelectorListLimit(results.size(), *traces, list->pstate());
      }
    }

    if (results.empty()) {
      // Indicate failure 
      return list;
    }

    // Trim extended by checking if it was an original selector
    results = _trim(results, [&](ComplexSelector* complex) ->
      bool { return this->originals91.count(complex) != 0; });

    auto rv = SASS_MEMORY_NEW(SelectorList, list->pstate(), std::move(results));

    // std::cerr << "result => " << rv->toString() << "\n";

    // Move extended back to results
    // Is a reference passed by caller
    // result = std::move(results);

    // Indicate success
    return rv;
  }
  // EO extendList (review)

  /////////////////////////////////////////////////////////////////////////
  // Add [complex] to the index (see `ExtensionStore::BoxIndex`).
  /////////////////////////////////////////////////////////////////////////
  void ExtensionStore::BoxIndex::add(const ComplexSelector* complex)
  {
    ++occurrences[complex];
    bool hasPseudo = false;
    for (const CplxSelComponentObj& component : complex->elements()) {
      const CompoundSelector* compound = component->selector();
      if (compound == nullptr) continue;
      for (const SimpleSelectorObj& simple : compound->elements()) {
        if (const PseudoSelector* pseudo = simple->isaPseudoSelector()) {
          if (pseudo->selector()) hasPseudo = true;
        }
        sass::vector<const ComplexSelector*>& items(byHash[simple->hash()]);
        if (items.empty() || items.back() != complex) items.push_back(complex);
      }
    }
    if (hasPseudo) withPseudo.push_back(complex);
  }
  // EO BoxIndex::add

  void ExtensionStore::BoxIndex::removeOccurrence(const ComplexSelector* complex)
  {
    auto it = occurrences.find(complex);
    assert(it != occurrences.end() && it->second != 0);
    if (--it->second == 0) occurrences.erase(it);
  }

  /////////////////////////////////////////////////////////////////////////
  // Remove [complex] from the index (once it is no longer in the list),
  // otherwise replaced items would accumulate as candidates.
  /////////////////////////////////////////////////////////////////////////
  void ExtensionStore::BoxIndex::remove(const ComplexSelector* complex)
  {
    for (const CplxSelComponentObj& component : complex->elements()) {
      const CompoundSelector* compound = component->selector();
      if (compound == nullptr) continue;
      for (const SimpleSelectorObj& simple : compound->elements()) {
        auto it = byHash.find(simple->hash());
        if (it == byHash.end()) continue;
        sass::vector<const ComplexSelector*>& items(it->second);
        items.erase(std::remove(items.begin(), items.end(), complex), items.end());
        if (items.empty()) byHash.erase(it);
      }
    }
    withPseudo.erase(std::remove(withPseudo.begin(),
      withPseudo.end(), complex), withPseudo.end());
  }
  // EO BoxIndex::remove

  /////////////////////////////////////////////////////////////////////////
  // Same result as `extendList`, but replaces the extended items of [list]
  // in place instead of copying all items into a new list, and only looks
  // at the items [index] lists for the targets. The new complex selectors
  // are appended to [added] and to [index]. The caller must ensure that it
  // is the only owner of [list] and that `_trim` would not change the
  // result (it doesn't above 250 items).
  /////////////////////////////////////////////////////////////////////////
  bool ExtensionStore::extendListInPlace(
    SelectorList* list,
    const ExtSelExtMap& extensions,
    CssMediaQueryVector* mqContext,
    BoxIndex& index,
    ComplexSelectors& added)
  {
    // Hashes of all targets for the cheap pre-check
    sass::vector<size_t> targetHashes;
    targetHashes.reserve(extensions.size());
    for (const auto& kv : extensions) {
      targetHashes.push_back(kv.first->hash());
    }
    // Items that may contain a target (or a selector pseudo)
    sass::vector<const ComplexSelector*> candidates(
      index.withPseudo.begin(), index.withPseudo.end());
    for (size_t hash : targetHashes) {
      auto it = index.byHash.find(hash);
      if (it == index.byHash.end()) continue;
      candidates.insert(candidates.end(),
        it->second.begin(), it->second.end());
    }
    if (candidates.empty()) return false;
    std::sort(candidates.begin(), candidates.end());
    candidates.erase(std::unique(candidates.begin(),
      candidates.end()), candidates.end());
    // Stop scanning once every occurrence of every candidate has been found.
    size_t remaining = 0;
    for (const ComplexSelector* candidate : candidates) {
      auto it = index.occurrences.find(candidate);
      if (it != index.occurrences.end()) remaining += it->second;
    }
    if (remaining == 0) return false;
    // Positions of all their occurrences (the same object may be in the
    // list more than once), in list order like `extendList` processes them
    ComplexSelectors& items(list->elements());
    sass::vector<size_t> positions;
    for (size_t i = 0; i < items.size(); i += 1) {
      if (std::binary_search(candidates.begin(),
        candidates.end(), items[i].ptr())) {
        positions.push_back(i);
        if (--remaining == 0) break;
      }
    }
    // Extend them, `offset` accounts for the items inserted so far
    bool changed = false;
    size_t offset = 0;
    // Items that were replaced (kept alive until removed from the index)
    ComplexSelectors replaced;
    for (size_t pos : positions) {
      size_t i = pos + offset;
      if (!mayExtendComplex(items[i], extensions, targetHashes)) continue;
      // Keep it alive while we replace it
      ComplexSelectorObj complex = items[i];
      ComplexSelectors extended = extendComplex(
        complex, extensions, mqContext);
      if (extended.empty()) continue;
      changed = true;
      replaced.push_back(complex);
      index.removeOccurrence(complex);
      // Replace the item with its extensions (same order as `extendList`)
      for (const ComplexSelectorObj& item : extended) index.add(item);
      added.insert(added.end(), extended.begin(), extended.end());
      items[i] = extended[0];
      items.insert(items.begin() + static_cast<ComplexSelectors::difference_type>(i) + 1,
        std::make_move_iterator(extended.begin() + 1),
        std::make_move_iterator(extended.end()));
      offset += extended.size() - 1;
      // Same check as `extendList` (prefix plus the extended items)
      assertSelectorListLimit(i + extended.size(), *traces, list->pstate());
    }
    // Remove replaced items from the index once their last occurrence is gone.
    if (!replaced.empty()) {
      std::sort(replaced.begin(), replaced.end(),
        [](const ComplexSelectorObj& a, const ComplexSelectorObj& b) {
          return a.ptr() < b.ptr(); });
      const ComplexSelector* last = nullptr;
      for (const ComplexSelectorObj& item : replaced) {
        if (item.ptr() == last) continue;
        last = item.ptr();
        if (index.occurrences.find(last) == index.occurrences.end()) {
          index.remove(last);
        }
      }
    }
    // Cached hash and specificity are now outdated
    if (changed) list->resetCaches();
    return changed;
  }
  // EO extendListInPlace

  static size_t equalityKey(const ComplexSelector* complex);

  /////////////////////////////////////////////////////////////////////////
  // Extends [complex] using [extensions], and
  // returns the contents of a [SelectorList].
  /////////////////////////////////////////////////////////////////////////
  ComplexSelectors ExtensionStore::extendComplex(
    // Taking in a reference here makes MSVC debug stuck!?
    const ComplexSelectorObj& complex,
    const ExtSelExtMap& extensions,
    CssMediaQueryVector* mediaQueryContext)
  {
    if (complex->leadingCombinators().size() > 1) return {};

      // The complex selectors that each compound selector in [complex.components]
    // can expand to.
    //
    // For example, given
    //
    //     .a .b {...}
    //     .x .y {@extend .b}
    //
    // this will contain
    //
    //     [
    //       [.a],
    //       [.b, .x .y]
    //     ]
    //
    // This could be written more simply using [List.map], but we want to avoid
    // any allocations in the common case where no extends apply.

    //if (complex->inspect() == "%x %y") {
      // std::cerr << "nope\n";
    //}

    //std::cerr << "extend complex [" << complex->inspect() << "]\n";

    //std::cerr << "_extendComplex\n";
    // bool addedToExtendedNotExpanded = false;
    ComplexSelectors result;
    sass::vector<size_t> resultKeys;
    sass::vector<ComplexSelectors> extendedNotExpanded;
    bool isOriginal = originals91.find(complex) != originals91.end();
    for (size_t i = 0; i < complex->size(); i += 1) {
      const CplxSelComponentObj& component = complex->get(i);
      if (/* CompoundSelector* compound = */ component->selector()) {
        // std::cerr << "extend compound [" << compound->inspect() << "]\n";
        // std::cerr << "+ extend compound [" << component->toString() << "]\n";
        // std::cerr << "+ with [" << ExtSelToStr(extensions) << "]\n";
        ComplexSelectors extended = extendCompound(
          component, extensions, mediaQueryContext,
          complex->leadingCombinators(), isOriginal);


        if (extended.empty()) {
          if (!extendedNotExpanded.empty()) {
            ComplexSelector* s = SASS_MEMORY_NEW(ComplexSelector, complex->pstate(),
              {}, { component }, complex->hasLineBreak());
            // std::cerr << "ADD 1 [" << s->inspect() << "]\n";
            extendedNotExpanded.push_back({

              s

              // compound->wrapInComplex(
              //   complex->leadingCombinators(),
              //   component->combinators())
            });
          }
        }
        else {

          // Note: dart-sass checks for null!?
          if (!extendedNotExpanded.empty()) {
            // std::cerr << "ADD 2 " << VecToString2(extended) << "\n";
            // addedToExtendedNotExpanded = true;
            extendedNotExpanded.push_back(extended);
            // for (size_t n = 0; n < i; n++) {
            //     extendedNotExpanded.push_back({
            //       // complex->at(n)->wrapInComplex2()
            //       complex->at(n)->wrapInComplex(
            //         complex->leadingCombinators())
            //     });
            // }
          }
          else if (i != 0) {
            sass::vector<CplxSelComponentObj> components;
            for (size_t n = 0; n < i; n++) {
              components.push_back(complex->get(n));
            }
            ComplexSelector* s = SASS_MEMORY_NEW(ComplexSelector, complex->pstate(),
              complex->leadingCombinators(), components,
              complex->hasLineBreak());
            // std::cerr << "ADD 3 [" << s->inspect() << "]\n";
            // addedToExtendedNotExpanded = true;
            extendedNotExpanded = { {
              s
            }, extended };
          }
          else if (complex->leadingCombinators().empty()) {
            //std::cerr << "ADD 4 " << VecToString22(extended) << "\n";
            // addedToExtendedNotExpanded = true;
            extendedNotExpanded = { extended }; //.emplace_back(extended);
          }
          else {
            //std::cerr << "ADD 5\n";
            // addedToExtendedNotExpanded = true;
            ComplexSelectors add;
            for (const auto& newComplex : extended) {
              if (newComplex->leadingCombinators().empty() ||
                ListEquality(complex->leadingCombinators(), newComplex->leadingCombinators(), PtrObjEqualityFn<SelectorCombinator>)) {
                if (complex->hasPreLineFeed() || newComplex->hasPreLineFeed()) {
                  // std::cerr << "has pre line feed\n";
                }
                add.push_back(SASS_MEMORY_NEW(ComplexSelector, complex->pstate(),
                  complex->leadingCombinators(), newComplex->elements(),
                  complex->hasLineBreak() || newComplex->hasLineBreak() ||
                  complex->hasPreLineFeed() || newComplex->hasPreLineFeed()));
              }
              else {
                //add.push_back(newComplex);
              }
            }
            extendedNotExpanded.emplace_back(add);
          }
        }
      }
      else {
        // std::cerr << "WHAT THE FUCK IS THIS?\n";
        // Note: dart-sass checks for null!?
        if (!extendedNotExpanded.empty()) {
          extendedNotExpanded.push_back({
            // component->wrapInComplex2()
            component->wrapInComplex(
              complex->leadingCombinators())
          });
        }
      }
    }

    // std::cerr << "=> extendedNotExpanded" << VecVecToString2(extendedNotExpanded) << "\n";

    // Note: dart-sass checks for null!?
    if (extendedNotExpanded.empty()) {
      return {};
    }

    bool first = true;

    // ToDo: either change weave or paths to work with the same data?
    sass::vector<ComplexSelectors>
      paths = permutate(extendedNotExpanded, *traces, complex->pstate());

    for (const ComplexSelectors& path : paths) {
      // Unpack the inner complex selector to component list
      //ComplexSelectors _paths;
      //for (const ComplexSelectorObj& sel : path) {
      //  _paths.insert(_paths.end(), sel);
      //}

      ComplexSelectors weaved = weave27(path, complex->hasPreLineFeed());

      for (ComplexSelectorObj& components : weaved) {

        //std::cerr << "woven [" << components->inspect() << "] " << components.ptr() << "\n";

        ComplexSelectorObj cplx;
        // if (!cplx->hasPreLineFeed() || )
        //cplx = SASS_MEMORY_NEW(ComplexSelector,
        //  complex->pstate(), components->leadingCombinators(), components->elements());

        cplx = components; // copy must not be done here!?

        // std::cerr << "woven 2 [" << cplx->inspect() << "] - " << cplx.ptr() << "\n";

        if (complex->hasPreLineFeed()) {
          cplx->hasPreLineFeed(true);
        }
        for (auto& pp : path) {
          if (pp->hasPreLineFeed()) {
            cplx->hasPreLineFeed(true);
          }
        }

        // Make sure that copies of [complex] retain their status
        // as "original" selectors. This includes selectors that
        // are modified because a :not() was extended into.
        if (first) {
          if (originals91.count(complex)) {
            originals91.insert(cplx);
          }
          first = false;
        }

        // Make sure we don't append any copies
        // For larger results, keys rule out unequal selectors before comparing.
        if (result.size() >= 8 && resultKeys.empty()) {
          resultKeys.reserve(result.size());
          for (const ComplexSelectorObj& item : result) {
            resultKeys.push_back(equalityKey(item));
          }
        }
        const size_t key = resultKeys.empty() ? 0 : equalityKey(cplx);
        size_t i = 0;
        for (; i < result.size(); ++i) {
          if ((resultKeys.empty() || resultKeys[i] == key) &&
              ObjEqualityFn(result[i], cplx)) break;
        }
        if (i == result.size()) {
          // std::cerr << "insert res [" << cplx->inspect() << "]\n";
          result.push_back(cplx);
          if (!resultKeys.empty()) resultKeys.push_back(key);
        }

        if (result.size() > 500) {
          traces->push_back(complex->pstate());
          throw Exception::EndlessExtendError(*traces);
        }

      }

    }

    // Here we must have two

    // std::cerr << "Complex: " << VecToString2(result) << "\n";

    return result;
  }
  // EO extendComplex (review)

  /////////////////////////////////////////////////////////////////////////
  // Extends [compound] using [extensions], and returns the
  // contents of a [SelectorList]. The [inOriginal] parameter
  // indicates whether this is in an original complex selector,
  // meaning that [compound] should not be trimmed out.
  /////////////////////////////////////////////////////////////////////////
  ComplexSelectors ExtensionStore::extendCompound(
    const CplxSelComponentObj& component,
    const ExtSelExtMap& extensions,
    CssMediaQueryVector* mediaQueryContext,
    const SelectorCombinatorVector& prefixes,
    bool inOriginal)
  {

    const auto& compound = component->selector();

    // std::cerr << "---------------------------- " << (inOriginal ? "true" : "false") << "\n";
    // std::cerr << " component " << component->inspect() << "\n";

    // If there's more than one target and they all need to
    // match, we track which targets are actually extended.
    std::unique_ptr<ExtSmplSelSet> targetsUsed;
    if (mode != ExtendMode::NORMAL && extensions.size() > 1) {
      targetsUsed.reset(new ExtSmplSelSet());
    }

    ComplexSelectors result;
    // The complex selectors produced from each component of [compound].
    sass::vector<sass::vector<Extender>> options;
    for (size_t i = 0; i < compound->size(); i++) {
      const SimpleSelectorObj& simple = compound->get(i);
      auto extended = extendSimple(simple, extensions,
        mediaQueryContext, targetsUsed.get());
      // for(auto ext : extended)
        // std::cerr << "+ simpled " << VecToString(ext) << "\n";
      if (extended.empty()) {
        if (!options.empty()) {
          auto foo = extenderForSimple(simple);
          //std::cerr << "Extended is nullptr "<< simple->toString() <<"\n";
          options.push_back({ foo });
          }
      }
      else {
        if (options.empty()) {
          if (i != 0) {
            SimpleSelectors children;
            children.insert(children.begin(),
              compound->begin(), compound->begin() + static_cast<SimpleSelectors::difference_type>(i));
            // std::cerr << "Options Add 2\n";
            Extender sel = extenderForCompound(SASS_MEMORY_NEW(
              CompoundSelector, compound->pstate(), std::move(children)),
              {}, component->combinators());
            //std::cerr << "extender for compound [" << sel.selector->inspect() << "]\n";
            options.push_back({ sel });
          }
        }
        //std::cerr << "PUT all extended\n";
        // std::cerr << "Options Add 3\n";
        options.insert(options.end(),
          extended.begin(), extended.end());
      }
    }

    if (options.empty()) {
      return {};
    }


    // If [_mode] isn't [ExtendMode.normal] and we didn't use all
    // the targets in [extensions], extension fails for [compound].
    if (targetsUsed != nullptr) {

      if (targetsUsed->size() != extensions.size()) {
        if (!targetsUsed->empty()) {
          return {};
        }
      }
    }

    // Optimize for the simple case of a single simple
    // selector that doesn't need any unification.
    if (options.size() == 1) {
      sass::vector<Extender>& exts = options[0];
      for (size_t n = 0; n < exts.size(); n += 1) {
        const auto& extender = exts[n];
        if (!extender.mediaContext.isNull()) {
          SourceSpan span(extender.pstate);
          CallStackFrame outer(*traces, BackTrace(span, Strings::extendRule));
          CallStackFrame inner(*traces, BackTrace(compound->pstate()));
          extender.assertCompatibleMediaContext(mediaQueryContext, *traces);
        }
        ComplexSelectorObj complex = extender.selector->
          withAdditionalCombinators(component->combinators());
        //std::cerr << "new complex " << complex->inspect() << "\n";
        if (complex->isUseless()) continue;
        result.emplace_back(complex);
      }

      //std::cerr << "!! Compound1: " << VecToString2(result) << "\n";

      return result;
    }

    // Find all paths through [options]. In this case, each path represents a
    // different unification of the base selector. For example, if we have:
    //
    //     .a.b {...}
    //     .w .x {@extend .a}
    //     .y .z {@extend .b}
    //
    // then [options] is `[[.a, .w .x], [.b, .y .z]]` and `paths(options)` is
    //
    //     [
    //       [.a, .b],
    //       [.a, .y .z],
    //       [.w .x, .b],
    //       [.w .y .x.z, .y .w .x.z]
    //     ]
    //
    // We then unify each path to get a list of complex selectors:
    //
    //     [
    //       [.a.b],
    //       [.y .a.z],
    //       [.w .x.b],
    //       [.w .y .x.z, .y .w .x.z]
    //     ]

    // bool first = mode != ExtendMode::REPLACE;
    // ComplexSelectors result;

    sass::vector<sass::vector<Extender>> extenderPaths =
      permutate(options, *traces, compound->pstate());

    size_t i = 0;
    result.clear();

    if (mode != ExtendMode::REPLACE) {
      // The first path is always the original selector. We can't just
      // return [compound] directly because pseudo selectors may be
      // modified, but we don't have to do any unification.
      SimpleSelectors simples;
      for (Extender& extender : extenderPaths[i]) {
        const auto& sel = extender.selector;
        const auto& lst = sel->elements().back();
        const auto& els = lst->selector()->elements();
        simples.insert(simples.end(), els.begin(), els.end());
      }
      const auto& pstate = component->selector()->pstate();
      auto comp = SASS_MEMORY_NEW(CplxSelComponent, component->pstate(),
        SelectorCombinatorVector(component->combinators()),
        SASS_MEMORY_NEW(CompoundSelector, pstate, std::move(simples)));
      result.push_back(SASS_MEMORY_NEW(ComplexSelector, component->pstate(), { comp }));
      i = 1; // move forward
    }

    for (; i < extenderPaths.size(); i += 1)
    {
      auto extended = _unifyExtenders(extenderPaths[i],
        mediaQueryContext, component->pstate());
      for (ComplexSelectorObj& complex : extended) {
        ComplexSelectorObj withCombinators = complex->
          withAdditionalCombinators(component->combinators());
        if (!withCombinators->isUseless()) {
          result.push_back(withCombinators);
        }
      }
    }

    if (inOriginal && mode != ExtendMode::REPLACE) {
      const auto& original = result.front();
      result = _trim(result, [original](ComplexSelector* complex)
        -> bool { return complex == original; });
    }
    else {
      result = _trim(result, [](ComplexSelector* complex)
        -> bool { return false; });
    }

    return result;
    
  }
  // EO extendCompound (review)


  ComplexSelectors ExtensionStore::_unifyExtenders(
    sass::vector<Extender>& extenders,
    CssMediaQueryVector* mediaQueryContext,
    const SourceSpan& pstate) const
  {

    ComplexSelectors toUnify;
    SimpleSelectors originals;
    auto originalsLineBreak = false;

    // std::cerr << "==============\n";

    for (auto& extender : extenders)
    {
      // std::cerr << "CHECK EXTENDER " << (extender.isOriginal ? "true" : "false") << " " << extender.selector->inspect() << "\n";
      if (extender.isOriginal)
      {
        const ComplexSelectorObj& sel = extender.selector;
        const auto& finalExtenderComponent = sel->last();
        if (CompoundSelector* compound = finalExtenderComponent->selector()) {
          // std::cerr << "ADD ORIGINAL " << compound->inspect() << "\n";
          originals.insert(originals.end(), compound->begin(), compound->end());
        }
        originalsLineBreak |= extender.selector->hasPreLineFeed();
      }
      else if (extender.selector->isUseless()) {
        return {};
      }
      else {
        // std::cerr << "++ add extender [" << extender.selector->inspect() << "]\n";
        toUnify.emplace_back(extender.selector);
      }
    }

    // std::cerr << "+!!+ orig " << VecToString2(originals) << "\n";

    if (!originals.empty()) {
      // std::cerr << "ORIGINALS " << VecToString2(originals) << "\n";
      CompoundSelectorObj merged = SASS_MEMORY_NEW(
        CompoundSelector, pstate, originals);
      ComplexSelectorObj nn = merged->wrapInComplex3();
      nn->hasPreLineFeed(originalsLineBreak);
      // std::cerr << "ADD FRONT " << merged->inspect() << "\n";
      toUnify.insert(toUnify.begin(), nn);
    }

    // std::cerr << "ToUnify " << VecToString2(toUnify) << "\n";

    auto complexes = _unifyComplex(toUnify, pstate);

    // Like dart-sass, a failed unification extends nothing, so it
    // doesn't matter if the media contexts are compatible (empty
    // also stands for `null`, i.e. failure, in `_unifyComplex`).
    if (complexes.empty()) return complexes;

    for (auto& extender : extenders) {
      if (extender.mediaContext.isNull()) continue;
      const SourceSpan& span(extender.pstate);
      CallStackFrame outer(*traces, BackTrace(span, Strings::extendRule));
      CallStackFrame inner(*traces, BackTrace(pstate));
      extender.assertCompatibleMediaContext(mediaQueryContext, *traces);
    }

    return complexes;
  }


  /////////////////////////////////////////////////////////////////////////
  // Extends [simple] without extending the
  // contents of any selector pseudos it contains.
  /////////////////////////////////////////////////////////////////////////
  sass::vector<Extender> ExtensionStore::extendWithoutPseudo(
    const SimpleSelectorObj& simple,
    const ExtSelExtMap& extensions,
    ExtSmplSelSet* targetsUsed) const
  {
    auto extensionIt = extensions.find(simple);
    if (extensionIt == extensions.end()) return {};
    auto& extensionsForSimple = extensionIt->second;

    // std::cerr << "HAS EXT FOR SMP " << extensionsForSimple.size() << "\n";

    if (targetsUsed != nullptr) {
      targetsUsed->insert(simple);
    }

    sass::vector<Extender> result;
    if (mode != ExtendMode::REPLACE) {
      result.emplace_back(extenderForSimple(simple));
    }

    for (auto& ext : extensionsForSimple) {
      result.push_back(ext.second->extender);
    }

    return result;
  }
  // EO extendWithoutPseudo

  /////////////////////////////////////////////////////////////////////////
  // Extends [simple] and also extending the
  // contents of any selector pseudos it contains.
  /////////////////////////////////////////////////////////////////////////
  sass::vector<sass::vector<Extender>> ExtensionStore::extendSimple(
    const SimpleSelectorObj& simple,
    const ExtSelExtMap& extensions,
    CssMediaQueryVector* mediaQueryContext,
    ExtSmplSelSet* targetsUsed)
  {
    if (PseudoSelector* pseudo = simple->isaPseudoSelector()) {
      if (pseudo->selector()) {
        sass::vector<sass::vector<Extender>> merged;
        PseudoSelectors extended(extendPseudo(
          pseudo, extensions, mediaQueryContext));
        for (PseudoSelectorObj& extend : extended) {
          SimpleSelectorObj extendedSimple = extend.ptr();
          sass::vector<Extender> result(extendWithoutPseudo(
            extendedSimple, extensions, targetsUsed));
          if (result.empty()) result.push_back(
            extenderForSimple(extend.ptr()));
          merged.push_back(result);
        }
        if (!extended.empty()) {
          return merged;
        }
      }
    }
    sass::vector<Extender> result = extendWithoutPseudo(
      simple, extensions, targetsUsed);
    // std::cerr << "Simple " << simple->inspect() << "\n";
    // std::cerr << "Without " << VecToString(result) << "\n";
    // std::cerr << "Exts " << ExtSelToStr(extensions) << "\n";
    if (result.empty()) return {};
    return { result };
  }
  // extendSimple

  /////////////////////////////////////////////////////////////////////////
  // Returns a one-off [Extension] whose extender is composed
  // solely of a compound selector containing [simples].
  /////////////////////////////////////////////////////////////////////////
  Extender ExtensionStore::extenderForCompound(
    const CompoundSelectorObj& compound,
    const SelectorCombinatorVector& prefixes,
    const SelectorCombinatorVector& postfixes) const
  {
    ComplexSelector* complex = compound->wrapInComplex(prefixes, {});
    return Extender{
      complex->pstate(),
      complex, maxSourceSpecificity(compound), true };
  }
  // EO extenderForCompound

  /////////////////////////////////////////////////////////////////////////
  // Returns a one-off [Extension] whose
  // extender is composed solely of [simple].
  /////////////////////////////////////////////////////////////////////////
  Extender ExtensionStore::extenderForSimple(
    const SimpleSelectorObj& simple) const
  {
    ComplexSelector* complex = simple->wrapInComplex({});
    return Extender{
      complex->pstate(),
      complex, maxSourceSpecificity(simple), true };
  }
  // ExtensionStore::extenderForSimple

  /////////////////////////////////////////////////////////////////////////
  // Inner loop helper for [extendPseudo] function
  /////////////////////////////////////////////////////////////////////////
  ComplexSelectors ExtensionStore::extendPseudoComplex(
    const ComplexSelectorObj& complex,
    const PseudoSelectorObj& pseudo,
    CssMediaQueryVector* mediaQueryContext)
  {

    if (complex->size() != 1) { return { complex }; }
    const auto& compound = complex->get(0)->selector();
    if (compound == nullptr) { return { complex }; }
    if (compound->size() != 1) { return { complex }; }
    auto innerPseudo = compound->get(0)->isaPseudoSelector();
    if (innerPseudo == nullptr) { return { complex }; }
    if (!innerPseudo->selector()) { return { complex }; }

    sass::string_view name = pseudo->normalized();

    if (name == "not") {
      // In theory, if there's a `:not` nested within another `:not`, the
      // inner `:not`'s contents should be unified with the return value.
      // For example, if `:not(.foo)` extends `.bar`, `:not(.bar)` should
      // become `.foo:not(.bar)`. However, this is a narrow edge case and
      // supporting it properly would make this code and the code calling it
      // a lot more complicated, so it's not supported for now.
      if (innerPseudo->normalized() != "matches" &&
        innerPseudo->normalized() != "where" &&
        innerPseudo->normalized() != "is") return {};
      return innerPseudo->selector()->elements();
    }
    else if (isSubselectorPseudo(name) || name == "current") {
      // As above, we could theoretically support :not within :matches, but
      // doing so would require this method and its callers to handle much
      // more complex cases that likely aren't worth the pain.
      if (innerPseudo->name() != pseudo->name()) return {};
      if (innerPseudo->argument() != pseudo->argument()) return {};
      return innerPseudo->selector()->elements();
    }
    else if (name == "has" || name == "host" || name == "host-context" || name == "slotted") {
      // We can't expand nested selectors here, because each layer adds an
      // additional layer of semantics. For example, `:has(:has(img))`
      // doesn't match `<div><img></div>` but `:has(img)` does.
      return { complex };
    }

    return {};

  }
  // EO extendPseudoComplex

  /////////////////////////////////////////////////////////////////////////
  // Extends [pseudo] using [extensions], and returns
  // a list of resulting pseudo selectors.
  /////////////////////////////////////////////////////////////////////////
  PseudoSelectors ExtensionStore::extendPseudo(
    const PseudoSelectorObj& pseudo,
    const ExtSelExtMap& extensions,
    CssMediaQueryVector* mediaQueryContext)
  {
    SelectorListObj extended = nullptr;;
    // Call extend and abort if nothing was extended
    if (!pseudo || !pseudo->selector()) return {};

    extended = extendList(pseudo->selector(), extensions, mediaQueryContext);

    if (extended == pseudo->selector()) return {};

    // For `:not()`, we usually want to get rid of any complex selectors because
    // that will cause the selector to fail to parse on all browsers at time of
    // writing. We can keep them if either the original selector had a complex
    // selector, or the result of extending has only complex selectors, because
    // either way we aren't breaking anything that isn't already broken.
    ComplexSelectors complexes = extended->elements();

    if (pseudo->normalized() == "not") {
      if (!hasAny(pseudo->selector()->elements(), hasMoreThanOne)) {
        if (hasAny(extended->elements(), hasExactlyOne)) {
          complexes.clear();
          for (auto& complex : extended->elements()) {
            if (complex->size() <= 1) {
              complexes.push_back(complex);
            }
          }
        }
      }
    }

    ComplexSelectors expanded = expand(
      complexes, extendPseudoComplex,
      pseudo, mediaQueryContext);

    // Older browsers support `:not`, but only with a single complex selector.
    // In order to support those browsers, we break up the contents of a `:not`
    // unless it originally contained a selector list.
    if (pseudo->normalized() == "not") {
      if (pseudo->selector()->size() == 1) {
        PseudoSelectors pseudos;
        for (size_t i = 0; i < expanded.size(); i += 1) {
          pseudos.push_back(pseudo->withSelector(
            expanded[i]->wrapInList()
          ));
        }
        return pseudos;
      }
    }

    SelectorListObj list = SASS_MEMORY_NEW(SelectorList,
      pseudo->pstate(), std::move(expanded));
    return { pseudo->withSelector(list) };

  }
  // EO extendPseudo

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////


  // Returns a key that is equal for all selectors that compare equal.
  // Only uses data `operator==` compares and no cached hashes (which
  // may be stale after in-place mutation), so it can be used to rule
  // out equality cheaply: different keys mean not equal.
  static size_t equalityKey(const ComplexSelector* complex)
  {
    // Cheap mixing is enough, collisions only cost a full compare
    size_t key = complex->size();
    auto mix = [&key](size_t value) { key = key * 1000003 ^ value; };
    for (const CplxSelComponentObj& component : complex->elements()) {
      mix(component->combinators().size());
      const CompoundSelector* compound = component->selector();
      if (compound == nullptr) continue;
      mix(compound->size());
      for (const SimpleSelectorObj& simple : compound->elements()) {
        // Parent selectors compare equal regardless of their name
        if (simple->isaCssParentSelector()) continue;
        // Use length and up to the last four chars of the name
        const sass::string& name = simple->name();
        mix(name.size());
        size_t tail = 0;
        for (size_t i = name.size() > 4 ? name.size() - 4 : 0; i < name.size(); i++) {
          tail = (tail << 8) | (unsigned char)name[i];
        }
        mix(tail);
      }
    }
    return key;
  }


  /////////////////////////////////////////////////////////////////////////
  // Removes elements from [selectors] if they're subselectors of other
  // elements. The [isOriginal] callback indicates which selectors are
  // original to the document, and thus should never be trimmed.
  /////////////////////////////////////////////////////////////////////////

  ComplexSelectors ExtensionStore::_trim(
    const ComplexSelectors& selectors,
    const std::function<bool(ComplexSelector* complex)>& isOriginal) const
  {

    // Avoid truly horrific quadratic behavior.
    // TODO(nweiz): I think there may be a way to get perfect trimming
    // without going quadratic by building some sort of trie-like
    // data structure that can be used to look up superselectors.
    // TODO(mgreter): Check how this performs in C++ (up the limit)
    if (selectors.size() > 250) return selectors;


    // This is n² on the sequences, but only comparing between separate
    // sequences should limit the quadratic behavior. We iterate from last to
    // first and reverse the result so that, if two selectors are identical, we
    // keep the first one.
    auto result = ComplexSelectors();
    size_t numOriginals = 0;

    // Keys for the selectors in [result] (same order). Equal selectors
    // have equal keys, so the quadratic duplicate scan below only needs
    // the full comparison if the keys match.
    sass::vector<size_t> keys;
    keys.reserve(selectors.size());

    for (size_t i = selectors.size(); i-- > 0;) {
      //std::cerr << "LOOP " << i << "\n";
      const auto& complex1 = selectors[i];
      //std::cerr << "CHECK ORG " << complex1 << " : " << complex1->inspect() << "\n";
      if (isOriginal(complex1)) {
        //std::cerr << "IS ORIGINAL " << complex1->inspect() << "\n";
        //if (count++ > 50) exit(1);
        // Make sure we don't include duplicate originals, which could happen if
        // a style rule extends a component of its own selector.
        bool skip = false;
        const size_t key1 = equalityKey(complex1);
        for (size_t j = 0; j < numOriginals; j++) {
          if (keys[j] == key1 && ObjEqualityFn(result[j], complex1)) {
            // std::cerr << "ROTATE SLICES\n";
            rotateSlice(result, 0, j + 1);
            // Same rotation as `rotateSlice` (last element to the front)
            auto middle = keys.begin() + static_cast<sass::vector<size_t>::difference_type>(j);
            std::rotate(keys.begin(), middle, middle + 1);
            //std::cerr << "SKIP SLICE\n";
            skip = true;
            break;
          }
        }
        if (skip) continue;

        numOriginals++;
        //std::cerr << "insert result " << complex1->inspect() << "\n";
        //std::cerr << "insert result 1 " << complex1->inspect() << "\n";
        result.insert(result.begin(), complex1);
        keys.insert(keys.begin(), key1);
        continue;
      }

      // The maximum specificity of the sources that caused [complex1] to be
      // generated. In order for [complex1] to be removed, there must be another
      // selector that's a superselector of it *and* that has specificity
      // greater or equal to this.
      size_t maxSpecificity = 0;
      for (const auto& component : complex1->elements()) {
        maxSpecificity = std::max(maxSpecificity,
          maxSourceSpecificity(component->selector()));
      }


      // Look in [result] rather than [selectors] for selectors after [i]. This
      // ensures we aren't comparing against a selector that's already been trimmed,
      // and thus that if there are two identical selectors only one is trimmed.
      //std::cerr << "HAS ANY IN " << VecToString2(result) << "\n";
      if (hasAny(result, dontTrimComplex, complex1, maxSpecificity)) {
        //std::cerr << "HAS ANY 1\n";
        continue;
      }

      // Check if any element (up to [i]) from [selector] returns true
      // when passed to [dontTrimComplex]. The arguments [complex1] and
      // [maxSepcificity] will be passed to the invoked function.
      if (hasSubAny(selectors, i, dontTrimComplex, complex1, maxSpecificity)) {
        continue;
      }

      // std::cerr << "insert front " << i << " " << complex1->inspect() << "\n";
      // std::cerr << "insert result 2 " << complex1->inspect() << "\n";
      // ToDo: Maybe use deque for front insert?
      result.insert(result.begin(), complex1);
      keys.insert(keys.begin(), equalityKey(complex1));

      // Look in [result] rather than [selectors] for selectors after [i]. This
      // ensures that we aren't comparing against a selector that's already been
      // trimmed, and thus that if there are two identical selectors only one is
      // trimmed.
      //if (result.any((complex2) = >
      //  complex2.specificity >= maxSpecificity &&
      //  complex2.isSuperselector(complex1))) {
      //  continue;
      //}
      //
      //if (selectors.take(i).any((complex2) = >
      //  complex2.specificity >= maxSpecificity &&
      //  complex2.isSuperselector(complex1))) {
      //  continue;
      //}
      //
      //result.addFirst(complex1);
    }

    // std::cerr << "return " << VecToString2(result) << "\n";

    return result;

  }
  // EO _trim

  /////////////////////////////////////////////////////////////////////////
  // Returns the maximum specificity of the given [simple] source selector.
  /////////////////////////////////////////////////////////////////////////
  size_t ExtensionStore::maxSourceSpecificity(const SimpleSelectorObj& simple) const
  {
    auto it = sourceSpecificity.find(simple);
    if (it == sourceSpecificity.end()) return 0;
    return it->second;
  }
  // EO maxSourceSpecificity(SimpleSelectorObj)

  /////////////////////////////////////////////////////////////////////////
  // Returns the maximum specificity for sources that went into producing [compound].
  /////////////////////////////////////////////////////////////////////////
  size_t ExtensionStore::maxSourceSpecificity(const CompoundSelectorObj& compound) const
  {
    size_t specificity = 0;
    for (auto& simple : compound->elements()) {
      size_t src = maxSourceSpecificity(simple);
      specificity = std::max(specificity, src);
    }
    return specificity;
  }
  // EO maxSourceSpecificity(CompoundSelectorObj)

  /////////////////////////////////////////////////////////////////////////
  // Helper function used as callbacks on lists
  /////////////////////////////////////////////////////////////////////////
  bool ExtensionStore::dontTrimComplex(
    const ComplexSelector* complex2,
    const ComplexSelector* complex1,
    const size_t maxSpecificity)
  {
    return complex2->minSpecificity() >= maxSpecificity &&
      complex2->isSuperselectorOf(complex1);
  }
  // EO dontTrimComplex

  /////////////////////////////////////////////////////////////////////////
  // Rotates the element in list from [start] (inclusive) to [end] (exclusive)
  // one index higher, looping the final element back to [start].
  /////////////////////////////////////////////////////////////////////////
  void ExtensionStore::rotateSlice(
    ComplexSelectors& list,
    size_t start, size_t end)
  {
    auto& element = list[end - 1];
    for (size_t i = start; i < end; i++) {
      std::swap(list[i], element);
    }
  }
  // EO rotateSlice

  /////////////////////////////////////////////////////////////////////////
  // Helper function used as callbacks on lists
  /////////////////////////////////////////////////////////////////////////
  bool ExtensionStore::hasExactlyOne(const ComplexSelectorObj& vec)
  {
    return vec->size() == 1;
  }
  // EO hasExactlyOne

  /////////////////////////////////////////////////////////////////////////
  // Helper function used as callbacks on lists
  /////////////////////////////////////////////////////////////////////////
  bool ExtensionStore::hasMoreThanOne(const ComplexSelectorObj& vec)
  {
    return vec->size() > 1;
  }

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////
  ExtensionStore* ExtensionStore::clone(sass::map::unordered::ptr<SelectorListObj, BoxObj>& oldToNewSelectors) const
  {

    ExtSelMap newSelectors;

    sass::stblmap::ptr<
      ModifiableBoxArg,
      CssMediaQueryVectorObj
    > newMediaContexts;

    // A map from the old to the new selector boxes. This ensures that
    // if a single box is referenced by multiple simple selectors, we
    // only create a single new box for it in the cloned structure.
    sass::map::unordered::ptr<
      ModifiableBoxObj,
      ModifiableBoxObj
    > newBoxes;

    for (const auto& entry : selectors54) {

      const auto& simple = entry.first;
      const auto& selectors = entry.second;

      // This will create the entry if missing
      auto& newSelectorSet = newSelectors[simple];

      for (const ModifiableBoxObj& selector : selectors) {

        ModifiableBoxObj newSelector;

        const auto srch = newBoxes.find(selector);

        if (srch == newBoxes.end()) {
          newBoxes[selector] = newSelector =
            SASS_MEMORY_NEW(ModifiableBox, selector->value);
        }
        else {
          newSelector = srch.value();
        }

        newSelectorSet.insert(newSelector);

        oldToNewSelectors[selector->value] = newSelector->seal();

        const auto media = mediaContexts.find(selector);
        if (media != mediaContexts.end()) {
          newMediaContexts[newSelector] = media->second;
        }

      }
      
      // newSelectors[simple] = std::move(newSelectorSet);

    }

    ExtensionStore* ext2 = SASS_MEMORY_NEW(
      ExtensionStore, NORMAL, *traces);

    ext2->selectors54 = newSelectors;
    ext2->mediaContexts = newMediaContexts;
    /// Returns a deep copy of a map that contains maps.
    ext2->extensionsBySelector = extensionsBySelector; // CopyMapOfMap
    /// Returns a deep copy of a map that contains lists.
    ext2->extensionsByExtender = extensionsByExtender; // CopyMapOfList
    ext2->sourceSpecificity = sourceSpecificity; // Map.identity()..addAll
    ext2->originals91 = originals91; // Set.identity()..addAll

    return ext2;
  }
  // hasMoreThanOne

}
