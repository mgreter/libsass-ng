/*****************************************************************************/
/* Part of LibSass, released under the MIT license (See LICENSE.txt).        */
/*****************************************************************************/
#include "environment.hpp"

#include "ast_expressions.hpp"
#include "ast_statements.hpp"
#include "exceptions.hpp"
#include "compiler.hpp"

#include <algorithm>
#include <cstdint>
#ifdef _MSC_VER
#include <intrin.h>
#endif
#ifdef _WIN32
#include <windows.h>
#elif defined(__APPLE__) || defined(__linux__) || defined(__FreeBSD__)
#include <pthread.h>
#ifdef __FreeBSD__
#include <pthread_np.h>
#endif
#endif

namespace Sass {

  static uintptr_t currentStackAddress()
  {
#if defined(__GNUC__) || defined(__clang__)
    // ASan may move an address-taken local onto its fake stack. The frame
    // address stays on the real thread stack used to compute the bound.
    return reinterpret_cast<uintptr_t>(__builtin_frame_address(0));
#elif defined(_MSC_VER)
    return reinterpret_cast<uintptr_t>(_AddressOfReturnAddress());
#else
    char probe = 0;
    return reinterpret_cast<uintptr_t>(&probe);
#endif
  }

  /////////////////////////////////////////////////////////////////////////
  // Each parsed scope gets its own environment frame
  /////////////////////////////////////////////////////////////////////////

  const EnvRef nullidx{ 0xFFFFFFFF };

  // The root is used for all runtime state
  // Also contains parsed root scope stack
  EnvRoot::EnvRoot(
    Compiler& compiler) :
    compiler(compiler),
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable: 4355)
#endif
    idxs(new EnvRefs(
      *this,  // root
      nullptr,// pscope
      false,  // isImport
      true,   // isInternal
      false)) // isSemiGlobal
#ifdef _MSC_VER
#pragma warning(pop)
#endif
  {
    varStack.reserve(256);
    mixStack.reserve(128);
    fnStack.reserve(256);
    intVariables.reserve(256);
    intMixin.reserve(128);
    intFunction.reserve(256);
    // Push onto our stack
    compiler.envstack.push_back(this->idxs);
  }

  // Destructor

  EnvRoot::~EnvRoot() {
    // Pop from stack
    compiler.envstack.pop_back();
    // Take care of scope pointers
    for (EnvRefs* idx : scopes57) {
      delete idx;
    }
    // Delete our env
    delete idxs;
  }

  // Determine the lowest stack address of the current thread and keep a
  // safety margin for the code between two checks (expressions etc.) and
  // for unwinding. Stays zero (no check) if the platform can't tell us.
  // ToDo: check if the other fixed runtime limits could use this too,
  // e.g. NESTING_GUARD / VALUE_NESTING_GUARD (SassMaxNesting) for value
  // operations, the EnvFrame depth check, or the @extend size limits.
  void EnvRoot::setStackLimit()
  {
    stackLimit = 0;
    uintptr_t current = currentStackAddress();
    uintptr_t low = 0;
#if defined(_WIN32)
    // The allocation base of the region is the end of the reserved stack
    MEMORY_BASIC_INFORMATION mbi;
    char stackProbe = 0;
    if (VirtualQuery(&stackProbe, &mbi, sizeof(mbi)) != 0) {
      low = reinterpret_cast<uintptr_t>(mbi.AllocationBase);
    }
#elif defined(__APPLE__)
    pthread_t self = pthread_self();
    uintptr_t high = reinterpret_cast<uintptr_t>(pthread_get_stackaddr_np(self));
    size_t size = pthread_get_stacksize_np(self);
    if (high > size) low = high - size;
#elif defined(__linux__)
    pthread_attr_t attr;
    if (pthread_getattr_np(pthread_self(), &attr) == 0) {
      void* addr = nullptr; size_t size = 0;
      if (pthread_attr_getstack(&attr, &addr, &size) == 0) {
        low = reinterpret_cast<uintptr_t>(addr);
      }
      pthread_attr_destroy(&attr);
    }
#elif defined(__FreeBSD__)
    pthread_attr_t attr;
    if (pthread_attr_init(&attr) == 0) {
      if (pthread_attr_get_np(pthread_self(), &attr) == 0) {
        void* addr = nullptr; size_t size = 0;
        if (pthread_attr_getstack(&attr, &addr, &size) == 0) {
          low = reinterpret_cast<uintptr_t>(addr);
        }
      }
      pthread_attr_destroy(&attr);
    }
#endif
    if (low == 0 || low >= current) return;
    // Use a quarter of the remaining stack, but at most 256KB
    uintptr_t margin = std::min<uintptr_t>(
      (current - low) / 4, 256 * 1024);
    stackLimit = low + margin;
  }
  // EO setStackLimit

  // Runtime check to see if we are currently in global scope

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  // Value constructor
  EnvFrame::EnvFrame(
    Compiler& compiler,
    bool isSemiGlobal,
    bool isInternal,
    bool isImport) :
    stack55(compiler.envstack),
    idxs(new EnvRefs(
      compiler.varRoot,
      compiler.envstack.back(),
      isImport, isInternal, isSemiGlobal))
  {
    if (isInternal) {
      // Lives in built-in scope
      idxs->isInternal53 = true;
    }
    // Account for allocated memory first, so it's also released if we
    // throw below (the destructor isn't called if the constructor throws)
    try { idxs->root.scopes57.push_back(idxs); }
    catch (...) { delete idxs; throw; }
    // Check and prevent stack smashing
    if (stack55.size() > SassMaxNesting) {
      throw Exception::RecursionLimitError();
    }
    // Push onto our stack (last, nothing to undo if it throws)
    stack55.push_back(this->idxs);
  }
  // EO EnvFrame ctor
  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  // Remove frame from stack on destruction
  EnvFrame::~EnvFrame()
  {
    // Pop from stack
    stack55.pop_back();
  }

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  const EnvRefs* EnvRefs::nextScope() const
  {
    //return pscope;
    return pscope;
  }

  EnvRefs* EnvRoot::createInternalScope()
  {
    EnvRefs* scope = new EnvRefs(*this, nullptr, false, true, false);
    scopes57.push_back(scope);
    return scope;
  }

  bool EnvRefs::hoistsVariables() const
  {
    const EnvRefs* parent = pscope;
    while (parent && parent->isImport) parent = parent->pscope;
    return parent == nullptr || parent->isInternal53;
  }

  // Register new variable on local stack
  // Invoked mostly by stylesheet parser
  EnvRef EnvRefs::createVariable(
    const EnvKey& name)
  {
    if (isInternal53) {
      size_t offset = root.intVariables.size();
      root.intVariables.resize(offset + 1);
      varIdxs[name] = (uint32_t)offset;
      return { (uint32_t)offset };
    }
    // Get local offset to new variable
    size_t offset = varIdxs.size();
    // Remember the variable name
    varIdxs[name] = (uint32_t)offset;
    // Return stack index reference
    return { this, (uint32_t)offset };
  }
  // EO createVariable

  // Register new function on local stack
  // Mostly invoked by built-in functions
  // Then invoked for custom C-API function
  // Finally for every parsed function rule
  EnvRef EnvRefs::createFunction(
    const EnvKey& name, bool special)
  {
    if (isInternal53) {
      size_t offset = root.intFunction.size();
      // ToDo: why is this here, very weird!
      // if (!special)
      // ToDo: store in n_functions to count
      root.intFunction.resize(offset + 1);
      // if (offset == 127) std::cerr << "Resized the fucker\n";
      fnIdxs[name] = (uint32_t)offset;
      return { (uint32_t)offset };
    }
    // Get local offset to new function
    size_t offset = fnIdxs.size();
    // Remember the function name
    fnIdxs[name] = (uint32_t)offset;
    // Return stack index reference
    return { this, (uint32_t)offset };
  }
  // EO createFunction

  // Register new mixin on local stack
  // Only invoked for mixin rules
  // But also for content blocks
  EnvRef EnvRefs::createMixin(
    const EnvKey& name)
  {
    if (isInternal53) {
      size_t offset = root.intMixin.size();
      root.intMixin.resize(offset + 1);
      mixIdxs[name] = (uint32_t)offset;
      return { (uint32_t)offset };
    }
    // Get local offset to new mixin
    size_t offset = mixIdxs.size();
    // Remember the mixin name
    mixIdxs[name] = (uint32_t)offset;
    // Return stack index reference
    return { this, (uint32_t)offset };
  }
  // EO createMixin

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  // Get value instance by stack index reference
  // Just converting and returning reference to array offset
  //ValueObj& EnvRoot::getVariable(const EnvRef& vidx)
  //{
  //  if (vidx.idxs == nullptr || vidx.idxs->isInternal) {
  //    return intVariables[vidx.offset];
  //  }
  //  else {
  //    return varStack[vidx.idxs->varOffset + vidx.offset];
  //  }
  //}
  // EO getVariable


  Value* EnvRoot::getSlotValue(const VarSlot& slot) const
  {
    const auto& stack = slot.internal ? intVariables : varStack;
    if (slot.index >= stack.size()) return nullptr;
    return stack[slot.index].ptr();
  }

  // Get function instance by stack index reference
  // Just converting and returning reference to array offset
  ValueObj& EnvRoot::getModVar(const uint32_t offset)
  {
    return intVariables[offset];
  }
  // EO findFunction

  // Get function instance by stack index reference
  // Just converting and returning reference to array offset
  CallableObj& EnvRoot::getModFn(const uint32_t offset)
  {
    return intFunction[offset];
  }
  // EO findFunction

  // Get function instance by stack index reference
  // Just converting and returning reference to array offset
  CallableObj& EnvRoot::getModMix(const uint32_t offset)
  {
    return intMixin[offset];
  }
  // EO findFunction

  // Get function instance by stack index reference
  // Just converting and returning reference to array offset
  CallableObj& EnvRoot::getFunction(const EnvRef& fidx)
  {
    if (fidx.idxs == nullptr || fidx.idxs->isInternal53) {
      return intFunction[fidx.offset];
    }
    else {
      return fnStack[size_t(fidx.idxs->fnOffset) + fidx.offset];
    }
  }
  // EO findFunction

  // Get mixin instance by stack index reference
  // Just converting and returning reference to array offset
  CallableObj& EnvRoot::getMixin(const EnvRef& midx)
  {
    if (midx.idxs == nullptr || midx.idxs->isInternal53) {
      return intMixin[midx.offset];
    }
    else {
      return mixStack[size_t(midx.idxs->mixOffset) + midx.offset];
    }
  }
  // EO getMixin

  void EnvRoot::setModVar(const uint32_t offset, Value* value, bool guarded, const SourceSpan& pstate)
  {
    if (offset < privateVarOffset) {
      CallStackFrame frame(compiler, pstate);
      throw Exception::RuntimeException(compiler,
        "Cannot modify built-in variable.");
    }
    ValueObj& slot(intVariables[offset]);
    if (!guarded || !slot || slot->isaNull()) {
      slot = value;
    }
  }

  // Set items on runtime/evaluation phase via references
  // Just converting reference to array offset and assigning
  void EnvRoot::setVariable(const EnvRef& vidx, Value* value, bool guarded)
  {
    if (!vidx.isValid()) {
      return;
    }
    if (vidx.idxs == nullptr || vidx.idxs->isInternal53) {
      //if (value == nullptr)std::cerr << "SET VARIABLE " << vidx.offset << " to NULL\n";
      //else std::cerr << "SET VARIABLE " << vidx.offset << " to " << value->toString() << "\n";
      ValueObj& slot(intVariables[vidx.offset]);
      if (!guarded || !slot || slot->isaNull()) {
        slot = value;
      }
    }
    else {
      //if (value == nullptr)std::cerr << "SET SCOPE VARIABLE " << vidx.offset << " to NULL\n";
      //else std::cerr << "SET SCOPE VARIABLE " << vidx.offset << " to " << value->toString() << "\n";
      if (vidx.idxs->varOffset == NPOS) return;
      ValueObj& slot(varStack[vidx.idxs->varOffset + vidx.offset]);
      // Like the global/module branches above (and dart-sass), a
      // guarded `!default` assignment also replaces a `null` value.
      if (!guarded || !slot || slot->isaNull()) slot = value;
    }
  }
  // EO setVariable

  // Set items on runtime/evaluation phase via references
  // Just converting reference to array offset and assigning
  void EnvRoot::setFunction(const EnvRef& fidx, UserDefinedCallable* value, bool guarded)
  {
    if (!fidx.isValid()) {
      return;
    }
    if (fidx.idxs == nullptr || fidx.idxs->isInternal53) {
      if (!guarded || intFunction[fidx.offset] == nullptr)
        if (value != nullptr) intFunction[fidx.offset] = value;
    }
    else {
      if (fidx.idxs->fnOffset == NPOS) return;
      CallableObj& slot(fnStack[fidx.idxs->fnOffset + fidx.offset]);
      if (!guarded || !slot) slot = value;
    }
  }
  // EO setFunction

  // A nested import can add a function to a scope that is already active. The
  // scope's offset is the base of its contiguous frame, not the next slot.
  // Allocate each added slot before publishing its lexical index so allocation
  // failure leaves both the frame and its stack consistent.
  EnvRef EnvRoot::addFunctionToScope(EnvRefs* scope, const EnvKey& name)
  {
    auto found = scope->fnIdxs.find(name);
    if (found != scope->fnIdxs.end()) return EnvRef(scope, found->second);

    const size_t oldCount = scope->fnIdxs.size();
    const size_t oldOffset = scope->fnOffset;
    const size_t base = oldOffset == NPOS ? fnStack.size() : oldOffset;
    if (base > fnStack.max_size() || oldCount >= fnStack.max_size() - base) {
      throw std::length_error("Function scope is too large");
    }
    const size_t oldSize = base + oldCount;
    if (fnStack.size() != oldSize) {
      throw std::logic_error("Cannot extend a non-current function scope");
    }
    fnStack.resize(oldSize + 1);
    if (oldOffset == NPOS) scope->fnOffset = base;
    try {
      return scope->createFunction(name);
    }
    catch (...) {
      fnStack.resize(oldSize);
      if (oldOffset == NPOS) scope->fnOffset = NPOS;
      throw;
    }
  }

  // Mixin declarations have the same dynamic-scope allocation requirements.
  EnvRef EnvRoot::addMixinToScope(EnvRefs* scope, const EnvKey& name)
  {
    auto found = scope->mixIdxs.find(name);
    if (found != scope->mixIdxs.end()) return EnvRef(scope, found->second);

    const size_t oldCount = scope->mixIdxs.size();
    const size_t oldOffset = scope->mixOffset;
    const size_t base = oldOffset == NPOS ? mixStack.size() : oldOffset;
    if (base > mixStack.max_size() || oldCount >= mixStack.max_size() - base) {
      throw std::length_error("Mixin scope is too large");
    }
    const size_t oldSize = base + oldCount;
    if (mixStack.size() != oldSize) {
      throw std::logic_error("Cannot extend a non-current mixin scope");
    }
    mixStack.resize(oldSize + 1);
    if (oldOffset == NPOS) scope->mixOffset = base;
    try {
      return scope->createMixin(name);
    }
    catch (...) {
      mixStack.resize(oldSize);
      if (oldOffset == NPOS) scope->mixOffset = NPOS;
      throw;
    }
  }

  // Set items on runtime/evaluation phase via references
  // Just converting reference to array offset and assigning
  void EnvRoot::setMixin(const EnvRef& midx, UserDefinedCallable* value, bool guarded)
  {
    if (!midx.isValid()) {
      return;
    }
    if (midx.idxs == nullptr || midx.idxs->isInternal53) {
      if (!guarded || intMixin[midx.offset] == nullptr)
        intMixin[midx.offset] = value;
    }
    else {
      if (midx.idxs->mixOffset == NPOS) return;
      CallableObj& slot(mixStack[midx.idxs->mixOffset + midx.offset]);
      if (!guarded || !slot) slot = value;
    }
  }
  // EO setMixin

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  // Like dart-sass `_fromOneModule`, a member must not be available from
  // more than one global module (e.g. `@use "a" as *; @use "b" as *`),
  // unless both reference the same member. Only checked when the member
  // is used, so modules with conflicting members can be used together.
  template <typename IT>
  static void assertFromOneModule(const EnvRefs* current, IT it, IT end, const EnvKey& name,
    uint32_t offset, VidxEnvKeyMap EnvRefs::* local, VidxEnvKeyMap Module::* merged,
    Compiler& compiler, const char* kind)
  {
    // Members exposed by imports are never ambiguous
    if (current->isImportForward(*it)) return;
    for (++it; it != end; ++it) {
      const EnvRefs* fwds = *it;
      if (current->isImportForward(fwds)) continue;
      const auto& members(fwds->*local);
      auto fwd = members.find(name);
      if (fwd != members.end()) {
        if (fwd->second == offset) continue;
      }
      else {
        Module* mod = fwds->module;
        if (mod == nullptr || mod->idxs->isImport) continue;
        const auto& mergedMembers(mod->*merged);
        auto mfwd = mergedMembers.find(name);
        if (mfwd == mergedMembers.end()) continue;
        if (mfwd->second == offset) continue;
      }
      throw Exception::RuntimeException(compiler, sass::string("This ")
        + kind + " is available from multiple global modules.");
    }
  }

  // Get a function associated with the under [name].
  // Will lookup from the last runtime stack scope.
  // We will move up the runtime stack until we either
  // find a defined function or run out of parent scopes.
  EnvRef EnvRefs::findMixIdx(const EnvKey& named, bool localOnly, bool initializedOnly) const
  {
    EnvKey name(named);
    for (const EnvRefs* current = this; current; current = current->nextScope())
    {
      // Like dart-sass, a declared local mixin wins over global modules
      if (!localOnly && !current->isImport && !current->forwards.empty()) {
        const auto& it = current->mixIdxs.find(name);
        if (it != current->mixIdxs.end()) {
          EnvRef midx(current, it->second);
          if (root.getMixin(midx) != nullptr) return midx;
        }
      }
      if (!localOnly && !name.isPrivate()) {
        for (auto it = current->forwards.rbegin();
          it != current->forwards.rend(); it++)
        {
          const auto& fwds = *it;
          const auto& fwd = fwds->mixIdxs.find(name);
          if (fwd != fwds->mixIdxs.end()) {
            assertFromOneModule(current, it, current->forwards.rend(), name, fwd->second,
              &EnvRefs::mixIdxs, &Module::mergedFwdMix, root.compiler, "mixin");
            return { fwds, fwd->second };
          }
          if (Module* mod = fwds->module) {
            if (!mod->idxs->isImport) {
              const auto& merged = mod->mergedFwdMix.find(name);
              if (merged != mod->mergedFwdMix.end()) {
                assertFromOneModule(current, it, current->forwards.rend(), name, merged->second,
                  &EnvRefs::mixIdxs, &Module::mergedFwdMix, root.compiler, "mixin");
                return { merged->second };
              }
            }
          }
        }
      }
      // End of checking forwards
      if (current->isImport) continue; // MIDSTREAM
      const auto& it = current->mixIdxs.find(name);
      if (it != current->mixIdxs.end()) {
        EnvRef midx(current, it->second);
        if (!initializedOnly || root.getMixin(midx) != nullptr) return midx;
      }
      if (current->through != "") name =
        EnvKey(current->through + name.norm());
    }
    return nullidx;
  }
  // EO findFunction


  // Get a function associated with the under [name].
  // Will lookup from the last runtime stack scope.
  // We will move up the runtime stack until we either
  // find a defined function or run out of parent scopes.
  EnvRef EnvRefs::findFnIdx(const EnvKey& named, bool localOnly, bool initializedOnly) const
  {
    EnvKey name(named);
    for (const EnvRefs* current = this; current; current = current->nextScope())
    {
      // Like dart-sass, a declared local function wins over global modules
      if (!localOnly && !current->isImport && !current->forwards.empty()) {
        const auto& it = current->fnIdxs.find(name);
        if (it != current->fnIdxs.end()) {
          EnvRef fidx(current, it->second);
          if (root.getFunction(fidx) != nullptr) return fidx;
        }
      }
      if (!localOnly && !name.isPrivate()) {
        for (auto it = current->forwards.rbegin();
          it != current->forwards.rend(); it++)
        {
          const auto& fwds = *it;
          const auto& fwd = fwds->fnIdxs.find(name);
          if (fwd != fwds->fnIdxs.end()) {
            assertFromOneModule(current, it, current->forwards.rend(), name, fwd->second,
              &EnvRefs::fnIdxs, &Module::mergedFwdFn, root.compiler, "function");
            return { fwds, fwd->second };
          }
          if (Module* mod = fwds->module) {
            if (!mod->idxs->isImport) {
              const auto& merged = mod->mergedFwdFn.find(name);
              if (merged != mod->mergedFwdFn.end()) {
                assertFromOneModule(current, it, current->forwards.rend(), name, merged->second,
                  &EnvRefs::fnIdxs, &Module::mergedFwdFn, root.compiler, "function");
                return { merged->second };
              }
            }
          }
        }
      }
      // End of checking forwards
      if (current->isImport) continue; // MIDSTREAM
      const auto& it = current->fnIdxs.find(name);
      if (it != current->fnIdxs.end()) {
        EnvRef fidx(current, it->second);
        if (!initializedOnly || root.getFunction(fidx) != nullptr) return fidx;
      }
      if (current->through != "") name =
        EnvKey(current->through + name.norm());
    }
    return nullidx;
  }
  // EO findFunction

  // Get a value associated with the variable under [name].
  // If [global] flag is given, the lookup will be in the root.
  // Otherwise lookup will be from the last runtime stack scope.
  // We will move up the runtime stack until we either find a 
  // defined variable with a value or run out of parent scopes.
  EnvRef EnvRefs::findVarIdx(const EnvKey& named) const
  {
    EnvKey name(named);
    EnvRef fallback;
    for (const EnvRefs* current = this; current; current = current->nextScope())
    {
      // Like dart-sass, a variable only found in the root (or module)
      // scope is not assigned by nested imports (they create a local one).
      if (fallback.isValid() && current->isInternal53 && !current->isImport) {
        return fallback;
      }
      for (auto it = current->forwards.rbegin();
        it != current->forwards.rend(); it++)
      {
        const auto& fwds = *it;
        const auto& fwd = fwds->varIdxs.find(name);
        if (fwd != fwds->varIdxs.end()) {
          if (name.isPrivate()) {
            throw Exception::ParserException(root.compiler,
              "Private members can't be accessed "
              "from outside their modules.");
          }
          assertFromOneModule(current, it, current->forwards.rend(), name, fwd->second,
            &EnvRefs::varIdxs, &Module::mergedFwdVar, root.compiler, "variable");
          return { fwds, fwd->second }; // SPECED
        }
        if (Module* mod = fwds->module) {
          if (!mod->idxs->isImport) {
            const auto& merged = mod->mergedFwdVar.find(name);
            if (merged != mod->mergedFwdVar.end()) {
              if (name.isPrivate()) {
                throw Exception::ParserException(root.compiler,
                  "Private members can't be accessed "
                  "from outside their modules.");
              }
              assertFromOneModule(current, it, current->forwards.rend(), name, merged->second,
                &EnvRefs::varIdxs, &Module::mergedFwdVar, root.compiler, "variable");
              return { merged->second }; // SPECED
            }
          }
        }
      }
      // End of checking forwards
      if (current->isImport) {
        // Nested imports keep their variables, since the parent scope
        // already has its slots. Those are only used if no local outer
        // scope has the variable, so assignments still update those.
        if (!fallback.isValid() && !current->hoistsVariables()) {
          auto vit = current->varIdxs.find(name);
          if (vit != current->varIdxs.end()) {
            fallback = { current, vit->second };
          }
        }
        continue; // MIDSTREAM
      }
      auto vit = current->varIdxs.find(name);
      if (vit != current->varIdxs.end()) {
        return { current, vit->second }; // SPECED
      }
      for (const EnvRefs* imported : current->imports) {
        auto iit = imported->varIdxs.find(name);
        if (iit != imported->varIdxs.end()) {
          return { imported, iit->second };
        }
      }
      if (current->through != "") name =
        EnvKey(current->through + name.norm());
    }
    return fallback;
  }
  // EO findVarIdx

  // Get a value associated with the variable under [name].
  // If [global] flag is given, the lookup will be in the root.
  // Otherwise lookup will be from the last runtime stack scope.
  // We will move up the runtime stack until we either find a 
  // defined variable with a value or run out of parent scopes.
  void EnvRefs::findVarIdxs(sass::vector<EnvRef>& vidxs, const EnvKey& named, bool moduleOnly) const
  {
    EnvKey name(named);
    sass::vector<EnvRef> fallbacks;
    for (const EnvRefs* current = this; current; current = current->nextScope())
    {
      // See findVarIdx (preferred over the root or module scope)
      if (!fallbacks.empty() && current->isInternal53 && !current->isImport) {
        vidxs.insert(vidxs.end(), fallbacks.begin(), fallbacks.end());
        fallbacks.clear();
      }
      for (auto it = current->forwards.rbegin();
        it != current->forwards.rend(); it++)
      {
        const auto& fwds = *it;
        if (!name.isPrivate()) {
          const auto& fwd = fwds->varIdxs.find(name);
          if (fwd != fwds->varIdxs.end()) {
            assertFromOneModule(current, it, current->forwards.rend(), name, fwd->second,
              &EnvRefs::varIdxs, &Module::mergedFwdVar, root.compiler, "variable");
            vidxs.emplace_back(fwds, fwd->second);
          }
          if (Module* mod = fwds->module) {
            if (!mod->idxs->isImport)
            {
              const auto& merged = mod->mergedFwdVar.find(name);
              if (merged != mod->mergedFwdVar.end()) {
                assertFromOneModule(current, it, current->forwards.rend(), name, merged->second,
                  &EnvRefs::varIdxs, &Module::mergedFwdVar, root.compiler, "variable");
                vidxs.emplace_back(merged->second);
              }
            }
          }
        }
      }
      if (current->isImport) {
        // See findVarIdx (only used if no local outer scope has it)
        if (!current->hoistsVariables()) {
          auto vit = current->varIdxs.find(name);
          if (vit != current->varIdxs.end()) {
            fallbacks.emplace_back(current, vit->second);
          }
        }
        continue; // MIDSTREAM
      }
      auto vit = current->varIdxs.find(name);
      if (vit != current->varIdxs.end()) {
        vidxs.emplace_back(current, vit->second);
      }
      for (const EnvRefs* imported : current->imports) {
        auto iit = imported->varIdxs.find(name);
        if (iit != imported->varIdxs.end()) {
          vidxs.emplace_back(imported, iit->second);
        }
      }
      if (current->through != "") name =
        EnvKey(current->through + name.norm());
      // Module root scopes are internal (imports are not)
      if (moduleOnly && current->isInternal53) break;
    }
    vidxs.insert(vidxs.end(), fallbacks.begin(), fallbacks.end());
    //std::cerr << "-----------------------------------------\n";
  }
  // EO getVariable

  EnvRef EnvRefs::setModVar(const EnvKey& name, Value* value, bool guarded, const SourceSpan& pstate) const
  {
    auto it = varIdxs.find(name);
    if (it != varIdxs.end()) {
      root.setModVar(it->second, value, guarded, pstate);
      return { it->second };
    }
    for (const auto& fwds : forwards) {
      const auto forwarded = fwds->varIdxs.find(name);
      if (forwarded != fwds->varIdxs.end()) {
        root.setModVar(forwarded->second, value, guarded, pstate);
        return { forwarded->second };
      }
    }
    return nullidx;
  }


  bool EnvRefs::hasNameSpace(const sass::string& ns) const
  {
    for (const EnvRefs* current = this; current; current = current->nextScope())
    {
      // Imports may `@use` modules too (only visible within them)
      Module* mod = current->module;
      if (mod == nullptr) continue;
      // Check if the namespace was registered
      auto it = mod->moduse.find(ns);
      if (it == mod->moduse.end()) continue;
      // auto fwd = it->second.first->varIdxs.find(name);
      // if (fwd != it->second.first->varIdxs.end()) {
      //   ValueObj& slot(root.getVariable({ 0xFFFFFFFF, fwd->second }));
      //   return slot != nullptr;
      // }
      if (it->second.second) {
        return it->second.second->isCompiled;
      }
      else {
        return true;
      }
    }
    return false;
  }

  EnvRef EnvRefs::findVarIdx(const EnvKey& name, const sass::string& ns) const
  {
    for (const EnvRefs* current = this; current; current = current->nextScope())
    {
      // Imports may `@use` modules too (only visible within them)
      Module* mod = current->module;
      if (mod == nullptr) continue;
      auto it = mod->moduse.find(ns);
      if (it == mod->moduse.end()) continue;
      if (EnvRefs* idxs = it->second.first) {
        auto member = idxs->varIdxs.find(name);
        if (member != idxs->varIdxs.end()) {
          // std::cerr << "FOUND SCOPED\n";
          return { idxs, member->second };
        }
      }
      if (Module* usedModule = it->second.second) {
        auto fwd = usedModule->mergedFwdVar.find(name);
        if (fwd != usedModule->mergedFwdVar.end()) {
          EnvRef vidx{ fwd->second };
          //std::cerr << "FOUND MERGED -- wrongly\n";
          ValueObj& val = root.getVariable(vidx);
          if (val != nullptr) return vidx;
        }
      }
    }
    return nullidx;
  }


  EnvRef EnvRefs::findMixIdx(const EnvKey& name, const sass::string& ns) const
  {
    for (const EnvRefs* current = this; current; current = current->nextScope())
    {
      // Imports may `@use` modules too (only visible within them)
      Module* mod = current->module;
      if (mod == nullptr) continue;
      auto it = mod->moduse.find(ns);
      if (it == mod->moduse.end()) continue;
      if (EnvRefs* idxs = it->second.first) {
        auto member = idxs->mixIdxs.find(name);
        if (member != idxs->mixIdxs.end()) {
          return { idxs, member->second };
        }
      }
      if (Module* usedModule = it->second.second) {
        auto fwd = usedModule->mergedFwdMix.find(name);
        if (fwd != usedModule->mergedFwdMix.end()) {
          return { fwd->second };
        }
      }
    }
    return nullidx;
  }

  EnvRef EnvRefs::findFnIdx(const EnvKey& name, const sass::string& ns) const
  {
    for (const EnvRefs* current = this; current; current = current->nextScope())
    {
      //if (current->isImport) continue;
      Module* mod = current->module;
      if (mod == nullptr) continue;
      auto it = mod->moduse.find(ns);
      if (it == mod->moduse.end()) continue;
      if (EnvRefs* idxs = it->second.first) {
        auto member = idxs->fnIdxs.find(name);
        if (member != idxs->fnIdxs.end()) {
          return { idxs, member->second };
        }
      }
      //if (current->isImport) continue;
      if (Module* usedModule = it->second.second) {
        auto fwd = usedModule->mergedFwdFn.find(name);
        if (fwd != usedModule->mergedFwdFn.end()) {
          return { fwd->second };
        }
      }
    }
    return nullidx;
  }

  EnvRef EnvRoot::findVarIdx(const EnvKey& name, const sass::string& ns, bool global) const
  {
    if (compiler.envstack.empty()) return nullidx;
    auto& frame = global ? compiler.envstack.front() : compiler.envstack.back();
    if (ns.empty()) return frame->findVarIdx(name);
    else return frame->findVarIdx(name, ns);
  }

  // Find a function reference for [name] within the current scope stack.
  // If [ns] is not empty, we will only look within loaded modules.
  EnvRef EnvRoot::findFnIdx(const EnvKey& name, const sass::string& ns, bool initializedOnly) const
  {
    if (compiler.envstack.empty()) return nullidx;
    if (ns.empty()) return compiler.envstack.back()->findFnIdx(name, false, initializedOnly);
    else return compiler.envstack.back()->findFnIdx(name, ns);
  }

  // Find a function reference for [name] within the current scope stack.
  // If [ns] is not empty, we will only look within loaded modules.
  EnvRef EnvRoot::findMixIdx(const EnvKey& name, const sass::string& ns, bool initializedOnly) const
  {
    if (compiler.envstack.empty()) return nullidx;
    if (ns.empty()) return compiler.envstack.back()->findMixIdx(name, false, initializedOnly);
    else return compiler.envstack.back()->findMixIdx(name, ns);
  }

  void EnvRoot::findVarIdxs(sass::vector<EnvRef>& vidxs, const EnvKey& name) const
  {
    if (compiler.envstack.empty()) return;
    // Ordinary lexical lookups never cross a module boundary.
    compiler.envstack.back()->findVarIdxs(vidxs, name, true);
  }

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  EnvRef EnvRefs::setModVar(const EnvKey& name, const sass::string& ns, Value* value, bool guarded, const SourceSpan& pstate)
  {
    for (const EnvRefs* current = this; current; current = current->nextScope())
    {
      // Imports may `@use` modules too (only visible within them)
      Module* mod = current->module;
      if (mod == nullptr) continue;
      // Check if the namespace was registered
      auto it = mod->moduse.find(ns);
      if (it == mod->moduse.end()) continue;
      // We set forwarded vars first!
      if (Module* usedModule = it->second.second) {
        auto fwd = usedModule->mergedFwdVar.find(name);
        if (fwd != usedModule->mergedFwdVar.end()) {
          root.setModVar(fwd->second, value, guarded, pstate);
          return { fwd->second };
        }
      }
      if (EnvRefs* idxs = it->second.first) {
        EnvRef vidx = idxs->setModVar(name, value, guarded, pstate);
        if (vidx.isValid()) return vidx;
      }
    }
    return nullidx;
  }

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  // Imports are transparent for variables, functions and mixins
  // We always need to create entities inside the parent scope
  bool EnvRef::isImport() const {
    if (idxs == nullptr) return false;
    return idxs->isImport;
  }

  // Flag if this scope is considered internal
  bool EnvRef::isInternal() const {
    if (idxs == nullptr) return false;
    return idxs->isInternal53;
  }

  // Rules like `@if`, `@for` etc. are semi-global (permeable).
  // Assignments directly in those can bleed to the root scope.
  bool EnvRef::isSemiGlobal() const {
    if (idxs == nullptr) return false;
    return idxs->isSemiGlobal;
  }

  // Set to true once we are compiled via use or forward
  // An import does load the sheet, but does not compile it
  // Compiling it means hard-baking the config vars into it
  bool EnvRef::isCompiled() const {
    if (idxs == nullptr) return false;
    return idxs->isCompiled;
  }

  // Very small helper for debugging
  sass::string EnvRef::toString() const
  {
    sass::sstream strm;
    strm << offset;
    return strm.str();
  }
  // EO toString

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////


  // Put frame onto stack

  void captureEnvOffsets(sass::vector<EnvOffsets>& offsets, EnvRefs* idxs)
  {
    offsets.clear();
    for (EnvRefs* scope = idxs; scope; scope = scope->pscope) {
      offsets.push_back({ scope, scope->varOffset,
        scope->mixOffset, scope->fnOffset });
    }
  }

  EnvClosure::EnvClosure(const sass::vector<EnvOffsets>& offsets)
  {
    if (offsets.empty()) return;
    previous.reserve(offsets.size());
    for (const EnvOffsets& offset : offsets) {
      EnvRefs* scope = offset.idxs;
      previous.push_back({ scope, scope->varOffset,
        scope->mixOffset, scope->fnOffset });
      scope->varOffset = offset.varOffset;
      scope->mixOffset = offset.mixOffset;
      scope->fnOffset = offset.fnOffset;
    }
  }

  EnvClosure::~EnvClosure()
  {
    for (auto it = previous.rbegin(); it != previous.rend(); ++it) {
      it->idxs->varOffset = it->varOffset;
      it->idxs->mixOffset = it->mixOffset;
      it->idxs->fnOffset = it->fnOffset;
    }
  }

  EnvScope::EnvScope(EnvRoot& env, EnvRefs* idxs) :
    env(env),
    idxs(idxs),
    oldVarOffset(0),
    oldMixOffset(0),
    oldFnOffset(0)
  {

    // Every function, mixin and content block call creates a scope, so
    // runtime recursion (e.g. `@function f() { @return f(); }`) is caught
    // here before the native stack overflows (dart-sass just crashes).
    if (currentStackAddress() < env.stackLimit) {
      // Only report the innermost call (the full trace is huge)
      const BackTraces& stack = env.compiler.callStack;
      if (stack.empty()) throw Exception::RecursionLimitError();
      throw Exception::RecursionLimitError({ stack.back() });
    }

    // The frame might be fully empty
    // Meaning it no scoped items at all
    if (idxs == nullptr) return;

    if (!idxs->isInternal53) {

      // Check if we have scoped variables
      if (idxs->varIdxs.size() != 0) {
        // Get offset into variable vector
        size_t oldVarSize = env.varStack.size();
        // Remember previous frame "addresses"
        oldVarOffset = idxs->varOffset;
        // Update current frame offset address
        idxs->varOffset = oldVarSize;
        // Create space for variables in this frame scope
        env.varStack.resize(oldVarSize + idxs->varIdxs.size());
      }

      // Check if we have scoped mixins
      if (idxs->mixIdxs.size() != 0) {
        // Get offset into mixin vector
        size_t oldMixSize = env.mixStack.size();
        // Remember previous frame "addresses"
        oldMixOffset = idxs->mixOffset;
        // Update current frame offset address
        idxs->mixOffset = oldMixSize;
        // Create space for mixins in this frame scope
        env.mixStack.resize(oldMixSize + idxs->mixIdxs.size());
      }

      // Check if we have scoped functions
      if (idxs->fnIdxs.size() != 0) {
        // Get offset into function vector
        size_t oldFnSize = env.fnStack.size();
        // Remember previous frame "addresses"
        oldFnOffset = idxs->fnOffset;
        // Update current frame offset address
        idxs->fnOffset = oldFnSize;
        // Create space for functions in this frame scope
        env.fnStack.resize(oldFnSize + idxs->fnIdxs.size());
      }

    }

    // Push frame onto stack
    // Mostly for dynamic lookups
    env.compiler.envstack.push_back(idxs);

  }

  // Restore old state on destruction

  EnvScope::~EnvScope()
  {

    // The frame might be fully empty
    // Meaning it no scoped items at all
    if (idxs == nullptr) return;

    if (!idxs->isInternal53) {

      // Check if we had scoped variables
      if (idxs->varIdxs.size() != 0) {
        // Truncate variable vector
        env.varStack.resize(
          env.varStack.size()
          - idxs->varIdxs.size());
        // Restore old frame address
        idxs->varOffset = oldVarOffset;
      }

      // Check if we had scoped mixins
      if (idxs->mixIdxs.size() != 0) {
        // Truncate existing vector
        env.mixStack.resize(
          env.mixStack.size()
          - idxs->mixIdxs.size());
        // Restore old frame address
        idxs->mixOffset = oldMixOffset;
      }

      // Check if we had scoped functions
      if (idxs->fnIdxs.size() != 0) {
        // Truncate existing vector
        env.fnStack.resize(
          env.fnStack.size()
          - idxs->fnIdxs.size());
        // Restore old frame address
        idxs->fnOffset = oldFnOffset;
      }

    }

    // Pop frame from stack
    env.compiler.envstack.pop_back();

  }

}
