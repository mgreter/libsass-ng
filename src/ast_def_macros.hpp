#ifndef SASS_AST_DEF_MACROS_H
#define SASS_AST_DEF_MACROS_H

#include "thread_local.hpp"
#include "memory_allocator.hpp"

#include <utility>

// Helper class to switch a flag
// and revert once we go out of scope
template <class T>
class LocalOption final {
  private:
    T* var; // pointer to original variable
    T orig; // copy of the original option
  public:
    LocalOption(T& var, T current) :
      var(&var), orig(var)
    {
      *(this->var) = std::move(current);
    }
    // One guard owns restoration of the previous value.
    LocalOption(const LocalOption&) = delete;
    LocalOption& operator=(const LocalOption&) = delete;
    ~LocalOption() {
      *(this->var) = this->orig;
    }
};

// Helper class to put something on a vector
// and revert once we go out of scope.
template <class T>
class LocalStack final {
private:
  sass::vector<T>& cnt; // container
public:
  LocalStack(sass::vector<T>& cnt, T push) :
    cnt(cnt)
  {
    cnt.emplace_back(std::move(push));
  }
  // Copying the guard would pop the same stack entry twice.
  LocalStack(const LocalStack&) = delete;
  LocalStack& operator=(const LocalStack&) = delete;
  ~LocalStack() {
    cnt.pop_back();
  }
};

// Macros to help create and maintain local and recursive flag states
#define RAII_INT(name,opt) LocalOption<int> flag_##name(name, opt)
#define RAII_FLAG(name,opt) LocalOption<bool> flag_##name(name, opt)
#define RAII_SIZE(name,opt) LocalOption<size_t> flag_##name(name, opt)
#define RAII_PTR(var,name,opt) LocalOption<var*> flag_##name(name, opt)
#define RAII_OBJ(var,name,opt) LocalOption<SharedPtr<var>> flag_##name(name, (var*)opt)
// #define RAII_VEC(var,name,opt) LocalOption<sass::vector<var*>> flag_##name(name, opt)
#define RAII_SELECTOR(name,opt) LocalStack<SelectorListObj> stack_##name(name, opt)
#define RAII_MODULE(name,opt) LocalStack<StylesheetObj> stack_##name(name, opt)

// Macro to help impose maximum nesting to avoid stack overflow
#define NESTING_GUARD(name) \
  LocalOption<size_t> cnt_##name(name, name + 1); \
  if (name > SassMaxNesting) throw Exception::RecursionLimitError(); \

// Values can be nested to any depth at runtime (e.g. a list wrapped into
// itself inside a loop), so parser guards don't protect recursive value
// operations (equality, hashing, inspection, merging). Those share this
// per-thread depth counter (defined in ast_values.cpp). Native thread_local
// is fine for PODs on all supported compilers (avoids the THREAD_LOCAL shim).
namespace Sass { extern thread_local size_t valueNestingDepth; }
#define VALUE_NESTING_GUARD() \
  LocalOption<size_t> cnt_valueNestingDepth(valueNestingDepth, valueNestingDepth + 1); \
  if (valueNestingDepth > SassMaxNesting) throw Exception::RecursionLimitError(); \

/////////////////////////////////////////////////////////////////////////
/////////////////////////////////////////////////////////////////////////

#define ADD_REF(type, name) \
protected: \
  type name##_; \
public: \
  type& name() { return name##_; } \
  const type& name() const { return name##_; } \
  void name(type&& name##__) { name##_ = std::move(name##__); } \
  void name(const type& name##__) { name##_ = name##__; } \
private:

#define ADD_CONSTREF(type, name)\
protected:\
  type name##_;\
public:\
  const type& name() const { return name##_; } \
  void name(type&& name##__) { name##_ = std::move(name##__); } \
  void name(const type& name##__) { name##_ = name##__; } \
private:

#define ADD_PROPERTY(type, name)\
protected:\
  type name##_;\
public:\
  type name() const { return name##_; }\
  void name(type name##__) { name##_ = name##__; }\
private:

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  #ifdef DEBUG_SHARED_PTR

    #define SASS_MEMORY_PARAMS file, line,
    #define SASS_MEMORY_PARAMS_VOID file, line
    #define SASS_MEMORY_POS __FILE__, __LINE__
    #define SASS_MEMORY_POS_VOID __FILE__, __LINE__
    #define SASS_MEMORY_ARGS sass::string file, size_t line,
    #define SASS_MEMORY_ARGS_VOID sass::string file, size_t line

  #else

    #define SASS_MEMORY_PARAMS
    #define SASS_MEMORY_PARAMS_VOID
    #define SASS_MEMORY_POS
    #define SASS_MEMORY_POS_VOID
    #define SASS_MEMORY_ARGS
    #define SASS_MEMORY_ARGS_VOID

  #endif

  /////////////////////////////////////////////////////////////////////////
  /////////////////////////////////////////////////////////////////////////

  #define DECLARE_ISA_CASTER(klass) \
    public: virtual klass* isa##klass() { return nullptr; } \
    public: virtual const klass* isa##klass() const { return nullptr; } \

  #define OVERRIDE_ISA_CASTER(klass) \
    public: klass* isa##klass() override { return nullptr; } \
    public: const klass* isa##klass() const override { return nullptr; } \

  #define IMPLEMENT_ISA_CASTER(klass) \
    public: klass* isa##klass() final { return this; } \
    public: const klass* isa##klass() const final { return this; } \

  #define IMPLEMENT_ACCEPT(type, visitor, klass) \
    public: type accept(visitor##Visitor<type>* visitor) final { \
      return visitor->visit##klass(this); \
    } \

  #define IMPLEMENT_BASE_CMP_OPERATOR(subklass, klass) \
    public: bool operator==(const subklass& rhs) const final { \
      auto sel = rhs.isa##klass(); \
      return sel ? *this == *sel : false; \
    } \
    public: bool operator<(const subklass& rhs) const final { \
      auto sel = rhs.isa##klass(); \
      return sel ? *this < *sel : typeid(*this).before(typeid(rhs)); \
    }

  #define DECLARE_CMP_OPERATOR(klass) \
    public: bool operator==(const klass& rhs) const; \
    public: bool operator<(const klass& rhs) const; \

  #define OVERRIDE_CMP_OPERATOR(klass, kwd) \
    public: bool operator==(const klass& rhs) const kwd; \
    public: bool operator<(const klass& rhs) const kwd; \

  #define IMPLEMENT_EQ_OPERATOR(subklass, klass) \
    public: bool operator==(const subklass& rhs) const final { \
      auto sel = rhs.isa##klass(); \
      return sel ? *this == *sel : false; \
    } \
    public: bool operator<(const subklass& rhs) const final { \
      auto sel = rhs.isa##klass(); \
      return sel ? *this < *sel : typeid(*this).before(typeid(rhs)); \
    } \
    public: bool operator==(const klass& rhs) const; \
    public: bool operator<(const klass& rhs) const; \

  #define OVERRIDE_EQ_OPERATOR(subklass, klass) \
    public: bool operator==(const subklass& rhs) const override { \
      auto sel = rhs.isa##klass(); \
      return sel ? *this == *sel : false; \
    } \
    public: bool operator<(const subklass& rhs) const override { \
      auto sel = rhs.isa##klass(); \
      return sel ? *this < *sel : typeid(*this).before(typeid(rhs)); \
    } \
    public: bool operator==(const klass& rhs) const override; \
    public: bool operator<(const klass& rhs) const override; \


  #define IMPLEMENT_EQ_OPERATOR2(subklass, klass, kwd) \
    public: bool operator==(const subklass& rhs) const kwd { \
      auto sel = rhs.isa##klass(); \
      return sel ? *this == *sel : false; \
    } \
    public: bool operator<(const subklass& rhs) const kwd { \
      auto sel = rhs.isa##klass(); \
      return sel ? *this < *sel : typeid(*this).before(typeid(rhs)); \
    } \
    public: bool operator==(const klass& rhs) const; \
    public: bool operator<(const klass& rhs) const; \

  #define IMPLEMENT_CMP_OPERATOR(klass, val) \
    bool klass::operator<(const klass& rhs) const { \
      return val < rhs.val; \
    } \

  // Childless argument is passed to ctor
  #define IMPLEMENT_SEL_COPY_CHILDREN(klass) \
    public: klass* copy(SASS_MEMORY_ARGS bool childless) const final { \
      return SASS_MEMORY_NEW_DBG(klass, this, childless); \
    } \

  // Childless argument is ignored on ctor
  #define IMPLEMENT_SEL_COPY_IGNORE(klass) \
    public: klass* copy(SASS_MEMORY_ARGS bool /* childless */) const final { \
      return SASS_MEMORY_NEW_DBG(klass, this); \
    } \

  // Macro to safely upcast objects via virtual isa methods
  // This should be a tad bit faster than using dynamic_cast
  #define SASS_CAST(type, ptr) (ptr ? ptr->isa##type() : nullptr)

  #define FINALIZE_AST_NODE(name) \
    public: virtual ~name() {}
    // protected: friend class SharedPtr<name>; virtual ~name() {}


  /////////////////////////////////////////////////////////////////////////
  /* Wrap c++ pointers for C-API to anon-structs */
  /////////////////////////////////////////////////////////////////////////
  #define CAPI_WRAPPER(klass, strukt) \
  struct strukt* wrap() \
  { \
    /* This is a compile time cast and doesn't cost anything */ \
    return reinterpret_cast<struct strukt*>(this); \
  }; \
  /* Wrap the pointer for C-API */ \
  const struct strukt* wrap() const \
  { \
    /* This is a compile time cast and doesn't cost anything */ \
    return reinterpret_cast<const struct strukt*>(this); \
  }; \
  /* Wrap the pointer for C-API */ \
  static struct strukt* wrap(klass* unwrapped) \
  { \
    /* Ensure we at least catch the most obvious stuff */ \
    if (unwrapped == nullptr) throw std::runtime_error( \
      "Null-Pointer passed to " #klass "::unwrap"); \
    /* Just delegate to wrap */ \
    return unwrapped->wrap(); \
  }; \
  /* Wrap the pointer for C-API */ \
  static const struct strukt* wrap(const klass* unwrapped) \
  { \
    /* Ensure we at least catch the most obvious stuff */ \
    if (unwrapped == nullptr) throw std::runtime_error( \
      "Null-Pointer passed to " #klass "::unwrap"); \
    /* Just delegate to wrap */ \
    return unwrapped->wrap(); \
  }; \
  /* Unwrap the pointer for C-API (potentially unsafe). */ \
  /* You must pass in a pointer you've got via wrap API. */ \
  /* Passing anything else will result in undefined behavior! */ \
  static klass& unwrap(struct strukt* wrapped) \
  { \
    /* Ensure we at least catch the most obvious stuff */ \
    if (wrapped == nullptr) throw std::runtime_error( \
      "Null-Pointer passed to " #klass "::unwrap"); \
    /* This is a compile time cast and doesn't cost anything */ \
    return *reinterpret_cast<klass*>(wrapped); \
  }; \
  /* Unwrap the pointer for C-API (potentially unsafe). */ \
  /* You must pass in a pointer you've got via wrap API. */ \
  /* Passing anything else will result in undefined behavior! */ \
  static const klass& unwrap(const struct strukt* wrapped) \
  { \
    /* Ensure we at least catch the most obvious stuff */ \
    if (wrapped == nullptr) throw std::runtime_error( \
      "Null-Pointer passed to " #klass "::unwrap"); \
    /* This is a compile time cast and doesn't cost anything */ \
    return *reinterpret_cast<const klass*>(wrapped); \
  }; \


/////////////////////////////////////////////////////////////////////////
/////////////////////////////////////////////////////////////////////////

#endif
