#include "../src/shared_ptr.hpp"
#include "assert.hpp"

#include <iostream>
#include <memory>
#include <sstream>
#include <string>

class TestObj : public Sass::RefCounted {
 public:
  TestObj(bool *destroyed) : destroyed_(destroyed) {}
  ~TestObj() { *destroyed_ = true; }
  sass::string toString() const {
    sass::sstream result;
    result << "refcount=" << refcount << " destroyed=" << *destroyed_;
    return result.str();
  }
 private:
  bool *destroyed_;
};

using SharedTestObj = Sass::SharedPtr<TestObj>;

bool TestOneSharedPtr() {
  bool destroyed = false;
  {
    SharedTestObj a = new TestObj(&destroyed);
  }
  ASSERT(destroyed);
  return true;
}

bool TestTwoSharedPtrs() {
  bool destroyed = false;
  {
    SharedTestObj a = new TestObj(&destroyed);
    {
      SharedTestObj b = a;
    }
    ASSERT(!destroyed);
  }
  ASSERT(destroyed);
  return true;
}

bool TestSelfAssignment() {
  bool destroyed = false;
  {
    SharedTestObj a = new TestObj(&destroyed);
    a = a;
    ASSERT(!destroyed);
  }
  ASSERT(destroyed);
  return true;
}

bool TestPointerAssignment() {
  bool destroyed = false;
  std::unique_ptr<TestObj> ptr(new TestObj(&destroyed));
  {
    SharedTestObj a = ptr.get();
  }
  ASSERT(destroyed);
  ptr.release();
  return true;
}

bool TestOneSharedPtrDetach() {
  bool destroyed = false;
  std::unique_ptr<TestObj> ptr(new TestObj(&destroyed));
  {
    SharedTestObj a = ptr.get();
    a.detach();
  }
  ASSERT(!destroyed);
  return true;
}

bool TestTwoSharedPtrsDetach() {
  bool destroyed = false;
  std::unique_ptr<TestObj> ptr(new TestObj(&destroyed));
  {
    SharedTestObj a = ptr.get();
    {
      SharedTestObj b = a;
      b.detach();
    }
    ASSERT(!destroyed);
    a.detach();
  }
  ASSERT(!destroyed);
  return true;
}

bool TestSelfAssignDetach() {
  bool destroyed = false;
  std::unique_ptr<TestObj> ptr(new TestObj(&destroyed));
  {
    SharedTestObj a = ptr.get();
    a = a.detach();
    ASSERT(!destroyed);
  }
  ASSERT(destroyed);
  ptr.release();
  return true;
}

bool TestDetachedPtrIsNotDestroyedUntilAssignment() {
  bool destroyed = false;
  std::unique_ptr<TestObj> ptr(new TestObj(&destroyed));
  {
    SharedTestObj a = ptr.get();
    SharedTestObj b = a;
    ASSERT(a.detach() == ptr.get());
    ASSERT(!destroyed);
  }
  ASSERT(!destroyed);
  {
    SharedTestObj c = ptr.get();
    ASSERT(!destroyed);
  }
  ASSERT(destroyed);
  ptr.release();
  return true;
}

bool TestDetachNull() {
  SharedTestObj a;
  ASSERT(a.detach() == nullptr);
  return true;
}

class EmptyTestObj : public Sass::RefCounted {
  public:
    sass::string toString() const { return ""; }
};

bool TestComparisonWithSharedPtr() {
  Sass::SharedPtr<EmptyTestObj> a = new EmptyTestObj();
  ASSERT(a == a);
  Sass::SharedPtr<EmptyTestObj> b = a;
  ASSERT(a == b);
  Sass::SharedPtr<EmptyTestObj> c = new EmptyTestObj();
  ASSERT(a != c);
  Sass::SharedPtr<EmptyTestObj> nullobj;
  ASSERT(a != nullobj);
  ASSERT(nullobj == nullobj);
  return true;
}

bool TestComparisonWithNullptr() {
  Sass::SharedPtr<EmptyTestObj> a = new EmptyTestObj();
  ASSERT(a != nullptr);
  Sass::SharedPtr<EmptyTestObj> nullobj;
  ASSERT(nullobj == nullptr);
  return true;
}

int main()
{
  TEST_BEGIN();
  TEST_CASE("single shared-pointer ownership", [] { TEST_REQUIRE(TestOneSharedPtr(), "ownership check failed"); });
  TEST_CASE("shared-pointer reference counting", [] { TEST_REQUIRE(TestTwoSharedPtrs(), "reference count check failed"); });
  TEST_CASE("shared-pointer self assignment", [] { TEST_REQUIRE(TestSelfAssignment(), "self assignment check failed"); });
  TEST_CASE("raw pointer assignment", [] { TEST_REQUIRE(TestPointerAssignment(), "pointer assignment check failed"); });
  TEST_CASE("single pointer detach", [] { TEST_REQUIRE(TestOneSharedPtrDetach(), "detach check failed"); });
  TEST_CASE("multiple pointer detach", [] { TEST_REQUIRE(TestTwoSharedPtrsDetach(), "detach check failed"); });
  TEST_CASE("self assignment after detach", [] { TEST_REQUIRE(TestSelfAssignDetach(), "detach self-assignment check failed"); });
  TEST_CASE("detached object lifetime", [] { TEST_REQUIRE(TestDetachedPtrIsNotDestroyedUntilAssignment(), "detached lifetime check failed"); });
  TEST_CASE("detaching null pointer", [] { TEST_REQUIRE(TestDetachNull(), "null detach check failed"); });
  TEST_CASE("shared pointer comparisons", [] { TEST_REQUIRE(TestComparisonWithSharedPtr(), "shared pointer comparison failed"); });
  TEST_CASE("shared pointer nullptr comparisons", [] { TEST_REQUIRE(TestComparisonWithNullptr(), "nullptr comparison failed"); });
  return TEST_END();
}
