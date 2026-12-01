#ifndef SASS_MEMORY_SHARED_PTR_HPP
#define SASS_MEMORY_SHARED_PTR_HPP

// sass.hpp must go before all system headers
// to get the __EXTENSIONS__ fix on Solaris.
#include "capi_sass.hpp"
#include "memory_allocator.hpp"

#include <cstddef>
#include <iostream>
#include <string>
#include <type_traits>
#include <vector>

#ifdef DEBUG_SHARED_PTR
#include <unordered_set>
#endif

// https://lokiastari.com/blog/2014/12/30/c-plus-plus-by-example-smart-pointer/index.html
// https://lokiastari.com/blog/2015/01/15/c-plus-plus-by-example-smart-pointer-part-ii/index.html
// https://lokiastari.com/blog/2015/01/23/c-plus-plus-by-example-smart-pointer-part-iii/index.html
// https://www.youtube.com/watch?v=LIb3L4vKZ7U - allocator composition (freelist and bucketizer)

namespace Sass {

  template <class T>
  class SharedPtr;

  ///////////////////////////////////////////////////////////////////////////
  // Use macros for the allocation task, since overloading operator `new`
  // has been proven to be flaky under certain compilers. This allows us
  // to track memory issues better by adding the source location for every
  // memory allocation, so once it leaks we know where it was created.
  ///////////////////////////////////////////////////////////////////////////

  #ifdef DEBUG_SHARED_PTR

    // Macro to call the constructor
    // Attach file/line in debug mode
    #define SASS_MEMORY_NEW(Class, ...) \
      ((Class*)(new Class(__VA_ARGS__))->trace(__FILE__, __LINE__)) \

    #define SASS_MEMORY_NEW0(Class) \
      ((Class*)(new Class())->trace(__FILE__, __LINE__)) \

    // Macro to call the constructor
    // Attach file/line in debug mode
    #define SASS_MEMORY_NEW_DBG(Class, ...) \
      ((Class*)(new Class(__VA_ARGS__))->trace(file, line)) \

    // Macro to call the constructor
    // Attach file/line in debug mode
    #define SASS_MEMORY_NEW(Class, ...) \
      ((Class*)(new Class(__VA_ARGS__))->trace(__FILE__, __LINE__)) \

    // Copy object and zero children
    // The children array is empty
    #define SASS_MEMORY_RESECT(obj) \
      ((obj)->copy(__FILE__, __LINE__, true)) \

    // Full copy but same children
    // Children are the same reference
    #define SASS_MEMORY_COPY(obj) \
      ((obj)->copy(__FILE__, __LINE__, false)) \

    // Full copy but same children
    // Children are the same reference
    #define SASS_MEMORY_CLONE(obj) \
      ((obj)->clone(__FILE__, __LINE__, false)) \

  #else

    // Macro to call the constructor
    // Attach file/line in debug mode
    #define SASS_MEMORY_NEW(Class, ...) \
      new Class(__VA_ARGS__) \

    #define SASS_MEMORY_NEW0(Class) \
      new Class() \

    // Macro to call the constructor
    // Attach file/line in debug mode
    #define SASS_MEMORY_NEW_DBG(Class, ...) \
      new Class(__VA_ARGS__) \

    // Copy object and zero children
    // The children array is empty
    // Or whatever counts as children
    #define SASS_MEMORY_RESECT(obj) \
      ((obj)->copy(true)) \

    // Full copy but same children
    // Children are the same reference
    #define SASS_MEMORY_COPY(obj) \
      ((obj)->copy(false)) \

    // Full copy but same children
    // Children are the same reference
    #define SASS_MEMORY_CLONE(obj) \
      ((obj)->clone(false)) \

  #endif

  ///////////////////////////////////////////////////////////////////////////
  // RefCounted is the base class for all objects that can be stored as a shared object
  // It adds the reference counter and other values directly to the objects
  // This gives a slight overhead when directly used as a stack object, but has some
  // advantages for our code. It is safe to create two shared pointers from the same
  // object, as the "control block" is directly attached to it. This would lead
  // to undefined behavior with std::shared_ptr. This also avoids the need to
  // allocate additional control blocks and/or the need to dereference two
  // pointers on each operation. This can be optimized in `std::shared_ptr`
  // too by using `std::make_shared` (where the control block and the actual
  // object are allocated in one continuous memory block via one single call).
  // ToDo: maybe add virtual `toString` as a requirement to mimic JS?
  /////////////////////////////////////////////////////////////////////////
  class RefCounted {

   public:
    RefCounted() : refcount(0) {
      #ifdef DEBUG_SHARED_PTR
      this->line = 0;
      this->objId = ++objCount;
      if (taint) {
        all.emplace_back(this);
      }
      #endif
    }
    RefCounted(const RefCounted&) = default;
    RefCounted& operator=(const RefCounted&) = default;
    virtual ~RefCounted() {
      #ifdef DEBUG_SHARED_PTR
      for (size_t i = 0; i < all.size(); i++) {
        if (all[i] == this) {
          all.erase(all.begin() + i);
          break;
        }
      }
      erased = true;
      #endif
    }


    #ifdef DEBUG_SHARED_PTR
    static void reportRefCounts() {
      std::cerr << "Max refcount: " <<
        RefCounted::maxRefCount << "\n";
    }
    static void dumpMemLeaks();
    RefCounted* trace(const sass::string& file, size_t line) {
      this->file = file;
      this->line = line;
      return this;
    }
    sass::string getDbgFile() { return file; }
    size_t getDbgLine() { return line; }
    void setDbg(bool dbg) { this->dbg = dbg; }
    size_t getRefCount() const { return refcount; }
    #endif

    static void setTaint(bool val) { taint = val; }

    // Delete an object whose reference count dropped to zero. Deleting an
    // object releases its members, which may in turn drop to zero. Doing
    // this recursively overflows the stack for deeply nested structures
    // (e.g. a list nested thousands of levels deep, built in a loop).
    // Therefore any deletion triggered while another one is already in
    // progress (on the same thread) is queued and processed iteratively.
    static void release(const RefCounted* obj) noexcept;

    #ifdef SASS_CUSTOM_ALLOCATOR
    inline void* operator new(size_t nbytes) {
      return allocateMem(nbytes);
    }
    inline void operator delete(void* ptr) {
      return deallocateMem(ptr);
    }
    #endif

   protected:
    friend class MemoryPool;
  public:
  public:
    mutable uint32_t refcount;
  public:
    static bool taint;
#ifdef DEBUG_SHARED_PTR
    static size_t maxRefCount;
    sass::string file;
    size_t line;
  public:
    size_t objId;
  public:
    mutable bool dbg = false;
    mutable bool erased = false;
    static size_t objCount;
    static sass::vector<RefCounted*> all;
    static std::unordered_set<size_t> deleted;
#endif
  };

  // SharedPtr is a intermediate (template-less) base class for SharedPtr.
  // ToDo: there should be a way to include this in SharedPtr and to get
  // ToDo: rid of all the static_cast that are now needed in SharedPtr.
  template <class T>
  class SharedPtr {

  protected:

    // We could also use `RefCounted*` instead, which would make life
    // a bit easier with headers. Using `T*` means the implementation
    // off that class must be known when using this in other classes.
    T* node;

  private:

    static const uint32_t SET_DETACHED_BITMASK = (uint32_t(1) << (sizeof(uint32_t) * 8 - 1));
    static const uint32_t UNSET_DETACHED_BITMASK = ~(uint32_t(1) << (sizeof(uint32_t) * 8 - 1));

  public:
    SharedPtr() : node(nullptr) {}
    SharedPtr(T* ptr) : node(ptr) { incRefCount(); }
    SharedPtr(const SharedPtr<T>& obj) : node(obj.node) { incRefCount(); }
    SharedPtr(SharedPtr<T>&& obj) noexcept : node(std::move(obj.node)) {
      obj.node = nullptr; // reset old node pointer
    }
    ~SharedPtr() {
      decRefCount();
    }

    // Note: we must take the new reference before releasing the old one.
    // The new target may only be owned by the old node (e.g. `p = p->child`),
    // so releasing first would destroy the target before we reference it.
    SharedPtr<T>& operator=(T* other)
    {
      if (node != other) {
        T* old = node;
        node = other;
        incRefCount();
        decRefCount(old);
      } else if (node != nullptr) {
        node->refcount &= UNSET_DETACHED_BITMASK;
      }
      return *this;
    }

    SharedPtr<T>& operator=(const SharedPtr<T>& obj)
    {
      return *this = obj.node;
    }

    SharedPtr<T>& operator=(SharedPtr<T>&& obj) noexcept
    {
      if (node != obj.node) {
        // Take over the reference before releasing the old node, since
        // `obj` may live inside it (e.g. `p = std::move(p->child)`).
        T* old = node;
        node = obj.node;
        obj.node = nullptr;
        decRefCount(old);
      }
      else if (node != nullptr) {
        node->refcount &= UNSET_DETACHED_BITMASK;
      }
      return *this;
    }

    static T* detach(T* ptr)
    {
      if (ptr != nullptr) {
        ptr->refcount |= SET_DETACHED_BITMASK;
      }
      return ptr;
    }

    // Prevents all SharedPtrs from freeing this node
    // until it is assigned to any other SharedPtr.
    T* detach()
    {
      if (node != nullptr) {
        node->refcount |= SET_DETACHED_BITMASK;
      }
      #ifdef DEBUG_SHARED_PTR
      if (node && node->dbg) {
        std::cerr << "DETACHING NODE\n";
      }
      #endif
      return node;
    }

    void clear() {
      if (node != nullptr) {
        // Reset first, as releasing may re-enter
        T* old = node;
        node = nullptr;
        decRefCount(old);
      }
    }

    inline T* ptr() const {
      #ifdef DEBUG_SHARED_PTR
      if (node && node->deleted.size() && node->deleted.count(node->objId) == 1) {
        std::cerr << "ACCESSING DELETED " << node << "\n";
      }
      #endif
      return node;
    }

    inline T* operator->() const {
      #ifdef DEBUG_SHARED_PTR
      if (node && node->deleted.size() && node->deleted.count(node->objId) == 1) {
        std::cerr << "ACCESSING DELETED " << node << "\n";
      }
      #endif
      return node;
    }

    inline operator T* () const { return ptr(); }
    inline operator T& () const { return *ptr(); }
    inline T& operator* () const { return *ptr(); };

    inline bool isNull() const { return node == nullptr; }

    operator sass::string() const {
      if (node == nullptr) return "null";
      else return node->toString();
    }

  protected:

    // ##__declspec(noinline)
    inline void decRefCount() noexcept {
      decRefCount(node);
    }
    // Release one reference of the given node (may be other than `node`)
    inline void decRefCount(T* ptr) noexcept {
      if (ptr == nullptr) return;
      #ifdef DEBUG_SHARED_PTR
      if (ptr->dbg) {
        std::cerr << "- " << ptr << " X " << ((ptr->refcount & SET_DETACHED_BITMASK) ? "detached " : "")
          << (ptr->refcount - (ptr->refcount  & SET_DETACHED_BITMASK)) << " (" << this << ") " << "\n";
      }
      #endif
      if (--ptr->refcount == 0) {
        #ifdef DEBUG_SHARED_PTR
          if (ptr->dbg) {
            std::cerr << "DELETE NODE " << ptr << "\n";
          }
          // ptr->deleted.insert(ptr->objId);
        #endif
        RefCounted::release(ptr);
      }
      #ifdef DEBUG_SHARED_PTR
      else if (ptr->refcount & SET_DETACHED_BITMASK) {
        if (ptr->dbg) {
          std::cerr << "NODE EVADED DELETE " << ptr << "\n";
        }
      }
      #endif
    }
    inline void incRefCount() noexcept {
      if (node == nullptr) return;
      node->refcount &= UNSET_DETACHED_BITMASK;
      ++node->refcount;
      #ifdef DEBUG_SHARED_PTR
      if (RefCounted::maxRefCount < node->refcount) {
        RefCounted::maxRefCount = node->refcount;
      }
      if (node->dbg) {
        std::cerr << "+ " << node << " X " << node->refcount << " (" << this << ") " << "\n";
      }
      #endif
    }

  public:

    // Not sure this does anything, but it doesn't hurt
    // Maybe compiler is able to deduce a faster way ...
    // template <class U>
    // SharedPtr<T>& operator=(U *rhs) {
    //   return static_cast<SharedPtr<T>&>(
    //     SharedPtr<T>::operator=(static_cast<T*>(rhs)));
    // }
    // 
    // template <class U>
    // SharedPtr<T>& operator=(SharedPtr<U>&& rhs) {
    //   return static_cast<SharedPtr<T>&>(
    //     SharedPtr<T>::operator=(std::move(static_cast<SharedPtr<T>&>(rhs))));
    // }
    
    // template <class U>
    // SharedPtr<T>& operator=(const SharedPtr<U>& rhs) {
    //   return static_cast<SharedPtr<T>&>(
    //     SharedPtr<T>::operator=(static_cast<const SharedPtr<T>&>(rhs)));
    // }

  };

  // Comparison operators, based on:
  // https://en.cppreference.com/w/cpp/memory/unique_ptr/operator_cmp

  // Helper for string concatenation
  template<typename T>
  sass::string operator+ (const char* lhs, const SharedPtr<T>& rhs) {
    return lhs + (sass::string)rhs;
  }

  // Helper for string concatenation
  template<typename T>
  sass::string operator+ (const sass::string& lhs, const SharedPtr<T>& rhs) {
    return lhs + (sass::string)rhs;
  }

}  // namespace Sass

#endif
