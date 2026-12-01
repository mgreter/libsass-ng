#ifndef SASS_AST_CONTAINERS_H
#define SASS_AST_CONTAINERS_H

#include "hashing.hpp"
#include "ast_helpers.hpp"
#include "containers.hpp"

namespace Sass {

  /////////////////////////////////////////////////////////////////////////
  // Base class/container for AST nodes that should behave like vectors.
  /////////////////////////////////////////////////////////////////////////



  template <typename V>
  class Vectorized2 {

  protected:

    typedef SharedPtr<V> T;
    typedef Vectorized2 Klass;

    // The main underlying container
    sass::vector<T> elements_;

    // Hash is only calculated once and afterwards the value
    // must not be mutated, which is the case with how sass
    // works, although we must be a bit careful not to alter
    // any value that has already been added to a set or map.
    // Must create a copy if you need to alter such an object.
    mutable size_t hash_ = 0;

  public:

    // Reserve constructor
    Vectorized2(size_t s = 0)
    {
      elements_.reserve(s);
    }

    // Copy constructor from other Vectorized
    Vectorized2(const Vectorized2<V>* vec, bool childless = false)
    {
      if (!childless) {
        hash_ = vec->hash_;
        elements_ = vec->elements_;
      }
    }

    // Copy constructor from other base vector
    Vectorized2(const Vectorized2<V>& vec, bool childless = false)
    {
      if (!childless) {
        hash_ = vec.hash_;
        elements_ = vec.elements_;
      }
    }

    // Copy constructor from other base vector
    Vectorized2(const sass::vector<T>& vec, bool childless = false)
    {
      if (!childless) {
        elements_ = vec;
      }
    }

    // Move constructor from other base Vectorized2
    Vectorized2(Vectorized2<T>&& vec, bool childless = false)
    {
      if (!childless) {
        hash_ = vec.hash_;
        elements_ = std::move(vec.elements_);
      }
    }

    // Move constructor from other base vector
    Vectorized2(sass::vector<T>&& vec, bool childless = false)
    {
      if (!childless) {
        elements_ = std::move(vec);
      }
    }

    // Copy constructor from other base Vectorized2
    Vectorized2<V>& operator=(const Vectorized2<V>& other)
    {
      this->hash_ = other.hash_;
      this->elements_ = other.elements_;
      return *this;
    }

    // Copy constructor from other base vector
    Vectorized2<V>& operator=(const sass::vector<T>& other)
    {
      this->hash_ = 0;
      this->elements_ = other;
      return *this;
    }

    // Move constructor from other base Vectorized2
    Vectorized2<V>& operator=(Vectorized2<V>&& other) noexcept
    {
      this->hash_ = other.hash_;
      this->elements_ = std::move(other.elements_);
      return *this;
    }

    // Move constructor from other base vector
    Vectorized2<V>& operator=(sass::vector<T>&& other)
    {
      this->hash_ = 0;
      this->elements_ = std::move(other);
      return *this;
    }

    // Some simple method delegations
    void clear() { hash_ = 0; return elements_.clear(); }
    size_t size() const { return elements_.size(); }
    void reserve(size_t n) { return elements_.reserve(n); }
    bool empty() const { return elements_.empty(); }

    // Check underlying containers for equality
    bool operator==(const Vectorized2<V>& rhs) const
    {
      // Abort early if sizes do not match
      if (size() != rhs.size()) return false;
      // Abort early if hashes exist and don't match
      if (hash_ && rhs.hash_ && hash_ != rhs.hash_) return false;
      // Otherwise test each node for object equality in order
      return std::equal(begin(), end(), rhs.begin(), ObjEqualityFn<T>);
    }

    // Derive unequal operator from equality check
    bool operator!= (const Vectorized2<V>& rhs) const
    {
      return !(*this == rhs);
    }

    // Explicitly request all elements as a real sass::vector
    // You are responsible to make a copy if needed
    // Note: since this returns the real object, we can't
    // Note: guarantee that the hash will not get out of sync
    sass::vector<T>& elements() { hash_ = 0;  return elements_; }
    const sass::vector<T>& elements() const { return elements_; }


    typename sass::vector<T>::iterator end() { return elements_.end(); }
    typename sass::vector<T>::iterator begin() { return elements_.begin(); }
    typename sass::vector<T>::const_iterator end() const { return elements_.end(); }
    typename sass::vector<T>::const_iterator begin() const { return elements_.begin(); }

  };



  template <typename V>
  class Vectorized {

  protected:

    typedef SharedPtr<V> T;
    typedef Vectorized Klass;

    // The main underlying container
    sass::vector<T> elements_;

    // Hash is only calculated once and afterwards the value
    // must not be mutated, which is the case with how sass
    // works, although we must be a bit careful not to alter
    // any value that has already been added to a set or map.
    // Must create a copy if you need to alter such an object.
    mutable size_t hash_ = 0;
    // Mutable references and iterators may outlive a call to hash().
    bool hashCacheable_ = true;

  public:

    // Reserve constructor
    Vectorized(size_t s = 0)
    {
      elements_.reserve(s);
    }

    // Copy constructor from other Vectorized
    Vectorized(const Vectorized<V>* vec, bool childless = false)
    {
      if (!childless) {
        hash_ = vec->hash_;
        elements_ = vec->elements_;
      }
    }

    // Copy constructor from other base vector
    Vectorized(const Vectorized<V>& vec, bool childless = false)
    {
      if (!childless) {
        hash_ = vec.hash_;
        elements_ = vec.elements_;
      }
    }

    // Copy constructor from other base vector
    Vectorized(const sass::vector<T>& vec, bool childless = false)
    {
      if (!childless) {
        elements_ = vec;
      }
    }

    // Move constructor from other base Vectorized
    Vectorized(Vectorized<V>&& vec, bool childless = false)
    {
      if (!childless) {
        hash_ = vec.hash_;
        hashCacheable_ = vec.hashCacheable_;
        elements_ = std::move(vec.elements_);
        vec.hash_ = 0;
      }
    }

    // Move constructor from other base vector
    Vectorized(sass::vector<T>&& vec, bool childless = false)
    {
      if (!childless) {
        elements_ = std::move(vec);
      }
    }

    // Copy constructor from other base Vectorized
    Vectorized<V>& operator=(const Vectorized<V>& other)
    {
      this->hash_ = 0;
      this->elements_ = other.elements_;
      return *this;
    }

    // Copy constructor from other base vector
    Vectorized<V>& operator=(const sass::vector<T>& other)
    {
      this->hash_ = 0;
      this->elements_ = other;
      return *this;
    }

    // Move constructor from other base Vectorized
    Vectorized<V>& operator=(Vectorized<V>&& other) noexcept
    {
      hashCacheable_ = hashCacheable_ && other.hashCacheable_;
      this->hash_ = 0;
      this->elements_ = std::move(other.elements_);
      other.hash_ = 0;
      return *this;
    }

    // Move constructor from other base vector
    Vectorized<V>& operator=(sass::vector<T>&& other)
    {
      this->hash_ = 0;
      this->elements_ = std::move(other);
      return *this;
    }

    // Some simple method delegations
    void clear() { hash_ = 0; return elements_.clear(); }
    size_t size() const { return elements_.size(); }
    void reserve(size_t n) { return elements_.reserve(n); }
    bool empty() const { return elements_.empty(); }
    const T& at(size_t i) const { return elements_.at(i); }
    const T& get(size_t i) const { return elements_[i]; }
    const T& last() const { return elements_.back(); }
    const T& first() const { return elements_.front(); }

    // Setter to ensure we reset hash value
    void set(size_t i, const T& value) {
      hash_ = 0; // reset hash
      elements_.at(i) = value;
    }

    // Setter to ensure we reset hash value
    void setLast(const T& value) {
      hash_ = 0; // reset hash
      elements_.back() = value;
    }
    /*
    // Check underlying containers for equality
    bool operator==(const Vectorized<V>& rhs) const
    {
      // Abort early if sizes do not match
      if (size() != rhs.size()) return false;
      // Abort early if hashes exist and don't match
      if (hash_ && rhs.hash_ && hash_ != rhs.hash_) return false;
      // Otherwise test each node for object equality in order
      return std::equal(begin(), end(), rhs.begin(), ObjEqualityFn<T>);
    }

    // Derive unequal operator from equality check
    bool operator!= (const Vectorized<V>& rhs) const
    {
      return !(*this == rhs);
    }
    */

    // Implicitly get the sass::vector from our object
    // Makes the Vector directly assignable to sass::vector
    // You are responsible to make a copy if needed
    // Note: since this returns the real object, we can't
    // Note: guarantee that the hash will not get out of sync
    // operator sass::vector<T>& () { hash_ = 0; return elements_; }
    // operator const sass::vector<T>& () const { return elements_; }

    // Explicitly request all elements as a real sass::vector
    // Disable caching because the reference may be retained and mutated.
    sass::vector<T>& elements() { hash_ = 0; hashCacheable_ = false; return elements_; }
    const sass::vector<T>& elements() const { return elements_; }

    // Insert all items from compatible vector
    void concat(const sass::vector<T>& v)
    {
      if (v.empty()) return;
      hash_ = 0; // reset hash
      elements_.insert(elements_.end(),
        v.begin(), v.end());
    }

    // Insert all items from compatible vector
    void concat(sass::vector<T>&& v)
    {
      if (v.empty()) return;
      hash_ = 0; // reset hash
      elements_.insert(elements_.end(),
        std::make_move_iterator(v.begin()),
        std::make_move_iterator(v.end()));
    }

    // Syntactic sugar for pointers
    void concat(const Vectorized<V>* v)
    {
      if (v != nullptr) {
        return concat(v->elements_);
      }
    }

    // Insert one item on the front
    void unshift(const T& element)
    {
      hash_ = 0; // reset hash
      elements_.insert(elements_.begin(),
        std::copy(element));
    }

    // Insert one item on the front
    void unshift(T&& element)
    {
      hash_ = 0; // reset hash
      elements_.insert(elements_.begin(),
        std::move(element));
    }

    // Remove and return item on the front
    T shift() {
      T head = first();
      hash_ = 0; // reset hash
      elements_.erase(elements_.begin());
      return head;
    }

    // Remove and return item on the back
    T pop() {
      T tail = last();
      hash_ = 0; // reset hash
      elements_.pop_back();
      return tail;
    }

    // Insert one item on the back
    // ToDo: rename this to push?
    void append(const T& element)
    {
      hash_ = 0; // reset hash
      elements_.emplace_back(element);
    }

    // Insert one item on the back
    // ToDo: rename this to push?
    void append(T&& element)
    {
      hash_ = 0; // reset hash
      elements_.emplace_back(std::move(element));
    }

    // Check if an item already exists
    // Uses underlying object `operator==`
    // E.g. compares the actual objects
    bool contains(const T& el) const
    {
      for (const T& rhs : elements_) {
        // Test the underlying objects for equality
        // A std::find checks for pointer equality
        if (ObjEqualityFn(el, rhs)) {
          return true;
        }
      }
      return false;
    }

    // Check if an item already exists
    // Uses underlying object `operator==`
    // E.g. compares the actual objects
    bool contains(const V* el) const
    {
      for (const T& rhs : elements_) {
        // Test the underlying objects for equality
        // A std::find checks for pointer equality
        if (PtrObjEqualityFn(el, rhs.ptr())) {
          return true;
        }
      }
      return false;
    }

    template <typename P>
    typename sass::vector<T>::iterator insert(P position, const T& val) {
      hash_ = 0;
      hashCacheable_ = false;
      return elements_.insert(position, val);
    }

    template <typename P>
    typename sass::vector<T>::iterator insert(P position, T&& val) {
      hash_ = 0;
      hashCacheable_ = false;
      return elements_.insert(position, std::move(val));
    }

    template<class UnaryPredicate>
    void eraseIf(UnaryPredicate* predicate)
    {
      hash_ = 0;
      elements_.erase(
        std::remove_if(
          elements_.begin(),
          elements_.end(),
          predicate),
        elements_.end());
    }

    size_t hash() const
    {
      if (hash_ == 0) {
        // Compute into a local and only cache the complete hash, since
        // children may throw (e.g. too deeply nested values), which
        // would otherwise leave a partial hash cached for good.
        size_t hash = 0;
        hash_start(hash, typeid(Vectorized<V>).hash_code());
        for (auto& child : elements_) {
          hash_combine(hash, child->hash());
        }
        if (hashCacheable_) hash_ = hash;
        return hash;
      }
      return hash_;
    }

    typename sass::vector<T>::iterator end() { hash_ = 0; hashCacheable_ = false; return elements_.end(); }
    typename sass::vector<T>::iterator begin() { hash_ = 0; hashCacheable_ = false; return elements_.begin(); }
    typename sass::vector<T>::const_iterator end() const { return elements_.end(); }
    typename sass::vector<T>::const_iterator begin() const { return elements_.begin(); }
    typename sass::vector<T>::iterator erase(typename sass::vector<T>::iterator el) { hash_ = 0; hashCacheable_ = false; return elements_.erase(el); }
    typename sass::vector<T>::const_iterator erase(typename sass::vector<T>::const_iterator el) { hash_ = 0; hashCacheable_ = false; return elements_.erase(el); }
    typename sass::vector<T>::iterator erase(typename sass::vector<T>::iterator beg, typename sass::vector<T>::iterator end) { hash_ = 0; hashCacheable_ = false; return elements_.erase(beg, end); }
    typename sass::vector<T>::const_iterator erase(typename sass::vector<T>::const_iterator beg, typename sass::vector<T>::const_iterator end) { hash_ = 0; hashCacheable_ = false; return elements_.erase(beg, end); }
    typename sass::vector<T>::iterator insert(typename sass::vector<T>::iterator el, typename sass::vector<T>::iterator beg, typename sass::vector<T>::iterator end) { hash_ = 0; hashCacheable_ = false; return elements_.insert(el, beg, end); }
    typename sass::vector<T>::const_iterator insert(typename sass::vector<T>::iterator el, typename sass::vector<T>::const_iterator beg, typename sass::vector<T>::const_iterator end) { hash_ = 0; hashCacheable_ = false; return elements_.insert(el, beg, end); }

    // typename sass::vector<T>::iterator prepend(typename sass::vector<T>::iterator from, typename sass::vector<T>::iterator to) { hash_ = 0; return elements_.insert(begin(), from, to); }
    // typename sass::vector<T>::iterator append(typename sass::vector<T>::iterator from, typename sass::vector<T>::iterator to) { hash_ = 0; return elements_.insert(end(), from, to); }

  };

  /////////////////////////////////////////////////////////////////////////
  // Mixin class for AST nodes that should behave like a hash table. Uses an
  // extra <std::vector> internally to maintain insertion order for iteration.
  /////////////////////////////////////////////////////////////////////////

  template <typename K, typename T>
  class Hashed {

  public:

    using ordered_map_type = typename sass::stblmap::obj<K, T>;

  protected:

    // The main underlying container
    ordered_map_type elements_;

    // Hash is only calculated once and afterwards the value
    // must not be mutated, which is the case with how sass
    // works, although we must be a bit careful not to alter
    // any value that has already been added to a set or map.
    // Must create a copy if you need to alter such an object.
    mutable size_t hash_;
    // Mutable references and iterators may outlive a call to hash().
    bool hashCacheable_ = true;

  public:

    Hashed() :
      elements_(),
      hash_(0)
    {}

    // Copy constructor
    Hashed(const Hashed<K, T>& copy) :
      elements_(), hash_(0)
    {
      elements_ = copy.elements_;
    };

    // Move constructor
    Hashed(Hashed<K, T>&& move) noexcept :
      elements_(std::move(move.elements_)),
      hash_(move.hash_),
      hashCacheable_(move.hashCacheable_) { move.hash_ = 0; };

    // Move constructor
    Hashed(ordered_map_type&& values) :
      elements_(std::move(values)),
      hash_(0) {};

    Hashed& operator=(const Hashed& other)
    {
      if (this != &other) {
        hash_ = 0;
        elements_ = other.elements_;
      }
      return *this;
    }

    Hashed& operator=(Hashed&& other)
    {
      if (this != &other) {
        hash_ = 0;
        other.hash_ = 0;
        // Exposed iterators may follow moved elements into this container.
        hashCacheable_ = hashCacheable_ && other.hashCacheable_;
        elements_ = std::move(other.elements_);
      }
      return *this;
    }

    size_t size() const { return elements_.size(); }
    bool empty() const { return elements_.empty(); }

    bool has(const K& k) const {
      return elements_.count(k) == 1;
    }

    T at(const K& k) const {
      auto it = elements_.find(k);
      if (it == elements_.end()) return {};
      else return it->second;
    }

    bool erase(const K& key)
    {
      hash_ = 0;
      // Would be faster by quite a bit (2% for bolt)
      // Note: but it wouldn't preserve order (it swaps)
      // return elements_.unordered_erase(key) != 0;
      return elements_.erase(key) != 0;
    }

    bool erase(const K& key, size_t hash)
    {
      hash_ = 0;
      // Would be faster by quite a bit (2% for bolt)
      // Note: but it wouldn't preserve order (it swaps)
      // return elements_.unordered_erase(key, hash) != 0;
      return elements_.erase(key, hash) != 0;
    }

    typename ordered_map_type::const_iterator find(const K& key) const
    {
      return elements_.find(key);
    }

    typename ordered_map_type::iterator find(const K& key)
    {
      hash_ = 0;
      hashCacheable_ = false;
      return elements_.find(key);
    }

    void insert(typename ordered_map_type::iterator from, typename ordered_map_type::iterator to)
    {
      hash_ = 0;
      elements_.insert(from, to);
    }

    void insert(std::pair<K, T>&& kv)
    {
      hash_ = 0;
      elements_.insert(kv);
    }

    void insert(const std::pair<K, T>& kv)
    {
      hash_ = 0;
      elements_.insert(kv);
    }

    void insert(const K& key, const T& val)
    {
      insert(std::make_pair(key, val));
    }

    inline void insertOrSet(const std::pair<K, T>& kv)
    {
      hash_ = 0;
      auto exists = elements_.find(kv.first);
      if (exists == elements_.end()) {
        // Insert a new entry
        elements_.insert(kv);
      }
      else {
        // Update existing entry
        exists.value() = kv.second;
      }
    }

    inline void insertOrSet(const K& key, const T& val)
    {
      hash_ = 0;
      elements_[key] = val;
    }

    inline void insertOrSet(const K& key, T&& val)
    {
      hash_ = 0;
      elements_[key] = std::move(val);
    }

    // Return modifiable reference
    ordered_map_type& elements() {
      hash_ = 0;
      hashCacheable_ = false;
      return elements_;
    }

    sass::vector<K> keys() const {
      sass::vector<T> list;
      for (auto& kv : elements_) {
        list.emplace_back(kv.first);
      }
      return list;
    }
    sass::vector<T> values() const {
      sass::vector<T> list;
      for (auto& kv : elements_) {
        list.emplace_back(kv.second);
      }
      return list;
    }

    size_t hash() const
    {
      if (hash_ == 0) {
        // Compute into a local and only cache the complete hash (see
        // `Vectorized::hash`, children may throw)
        size_t hash = 0;
        hash_start(hash, typeid(this).hash_code());
        // Must not depend on insertion order, since maps with the
        // same entries in different order compare equal (Map::operator==).
        // Hash each pair, then combine pairs commutatively (by summing).
        std::size_t entries = 0;
        for (auto& kv : elements_) {
          std::size_t pair = 0;
          hash_combine(pair, kv.first->hash());
          hash_combine(pair, kv.second->hash());
          entries += pair;
        }
        hash_combine(hash, entries);
        if (hashCacheable_) hash_ = hash;
        return hash;
      }
      return hash_;
    }

    typename ordered_map_type::iterator end() { hash_ = 0; hashCacheable_ = false; return elements_.end(); }
    typename ordered_map_type::iterator begin() { hash_ = 0; hashCacheable_ = false; return elements_.begin(); }
    typename ordered_map_type::const_iterator end() const { return elements_.end(); }
    typename ordered_map_type::const_iterator begin() const { return elements_.begin(); }

  };

};

#endif
