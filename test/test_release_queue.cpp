#include "../src/shared_ptr.hpp"

#include <atomic>
#include <cassert>
#include <cstdlib>
#include <new>
#include <thread>
#include <vector>

#if defined(__unix__) || defined(__APPLE__)
#include <pthread.h>
#endif

namespace {
bool countAllocations = false;
bool failAllocations = false;
size_t allocations = 0;
size_t allocationFailures = 0;
std::atomic<size_t> destroyed(0);

struct Node : Sass::RefCounted {
  // Count queue allocations independently of the pooled allocator.
  static void* operator new(size_t size) { return ::operator new(size); }
  static void operator delete(void* ptr) { ::operator delete(ptr); }
  Sass::SharedPtr<Node> next;
  std::vector<Sass::SharedPtr<Node>> children;
  ~Node() { ++destroyed; }
};

Sass::SharedPtr<Node> chain(size_t depth)
{
  Sass::SharedPtr<Node> root;
  while (depth--) {
    Sass::SharedPtr<Node> parent = new Node;
    parent->next = std::move(root);
    root = std::move(parent);
  }
  return root;
}

void late_thread_work()
{
  static thread_local Sass::SharedPtr<Node> late;
  late = chain(10000);
  chain(1);
}

#if defined(__unix__) || defined(__APPLE__)
void* late_thread_entry(void*)
{
  late_thread_work();
  return nullptr;
}
#endif

void run_late_thread()
{
#if defined(__unix__) || defined(__APPLE__)
  pthread_attr_t attributes;
  assert(pthread_attr_init(&attributes) == 0);
  assert(pthread_attr_setstacksize(&attributes, 64u * 1024u * 1024u) == 0);
  pthread_t worker;
  const int created = pthread_create(&worker, &attributes, late_thread_entry, nullptr);
  assert(pthread_attr_destroy(&attributes) == 0);
  assert(created == 0);
  assert(pthread_join(worker, nullptr) == 0);
#else
  std::thread worker(late_thread_work);
  worker.join();
#endif
}

Sass::SharedPtr<Node> staticRoot;
}

void* operator new(size_t size)
{
  if (countAllocations) ++allocations;
  if (failAllocations) {
    ++allocationFailures;
    throw std::bad_alloc();
  }
  if (void* ptr = std::malloc(size ? size : 1)) return ptr;
  throw std::bad_alloc();
}

void operator delete(void* ptr) noexcept
{
  std::free(ptr);
}

int main()
{
  TEST_BEGIN();
  libsass_test::run_case("release cascades drain without queue allocation", [] {
#if defined(__MINGW32__)
    {
      Sass::SharedPtr<Node> root = new Node;
      for (int i = 0; i < 8; ++i) root->children.emplace_back(new Node);
      root = nullptr;
      destroyed = 0;
    }
#endif
    Sass::SharedPtr<Node> root = new Node;
    for (int i = 0; i < 4; ++i) root->children.emplace_back(new Node);
    countAllocations = true;
    root = nullptr;
    countAllocations = false;
    assert(allocations == 0);
    assert(destroyed == 5);
  });
  TEST_CASE("large and deep ownership graphs release across threads", [] {
    {
      Sass::SharedPtr<Node> root = new Node;
      for (int i = 0; i < 1000; ++i) root->children.emplace_back(new Node);
    }
    assert(destroyed == 1006);
    chain(100000);
    assert(destroyed == 101006);
    run_late_thread();
    assert(destroyed == 111007);
  });
  TEST_CASE("release queue survives allocation failure and defers static teardown", [] {
    {
      Sass::SharedPtr<Node> root = new Node;
      for (int i = 0; i < 8192; ++i) root->children.emplace_back(new Node);
      failAllocations = true;
      root = nullptr;
      failAllocations = false;
    }
    assert(allocationFailures > 0);
    assert(destroyed == 119200);
    staticRoot = chain(10000);
    assert(staticRoot);
  });
  return TEST_END();
}
