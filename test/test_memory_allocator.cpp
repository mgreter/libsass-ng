#include "../src/memory_allocator.hpp"

#include <atomic>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <mutex>
#include <thread>
#include <vector>

#ifndef SASS_CUSTOM_ALLOCATOR
int main()
{
  std::cout << "SKIP: custom allocator disabled; allocator test unavailable\n";
  return 77;
}
#else

namespace {

void require(bool condition)
{
  TEST_REQUIRE(condition, "allocator thread test failed");
}

struct Block {
  void* data;
  size_t size;
  unsigned char value;
};

struct SharedBlocks {
  std::mutex mutex;
  std::vector<Block> blocks;
  bool ready = false;
  bool freed = false;
};

std::atomic<int> lateFrees(0);

struct LateFree {
  void* ptr = nullptr;
  ~LateFree() {
    if (ptr) {
      Sass::deallocateMem(ptr);
      ++lateFrees;
    }
  }
};

LateFree lateStatic;

}

int main()
{
  TEST_BEGIN();
  TEST_CASE("custom allocator transfers and frees blocks across threads", [] {
  lateStatic.ptr = Sass::allocateMem(64);
  SharedBlocks shared;

  std::thread producer([&] {
    for (size_t i = 1; i <= 256; ++i) {
      size_t size = i * 31;
      unsigned char value = static_cast<unsigned char>(i);
      void* data = Sass::allocateMem(size);
      std::memset(data, value, size);
      shared.blocks.push_back({data, size, value});
    }
    {
      std::lock_guard<std::mutex> lock(shared.mutex);
      shared.ready = true;
    }
    for (;;) {
      {
        std::lock_guard<std::mutex> lock(shared.mutex);
        if (shared.freed) break;
      }
      std::this_thread::yield();
    }
    void* data = Sass::allocateMem(128);
    std::memset(data, 0x5a, 128);
    Sass::deallocateMem(data);
  });

  std::thread consumer([&] {
    for (;;) {
      {
        std::lock_guard<std::mutex> lock(shared.mutex);
        if (shared.ready) break;
      }
      std::this_thread::yield();
    }
    for (const Block& block : shared.blocks) {
      const unsigned char* data = static_cast<const unsigned char*>(block.data);
      for (size_t i = 0; i < block.size; ++i) require(data[i] == block.value);
      Sass::deallocateMem(block.data);
    }
    {
      std::lock_guard<std::mutex> lock(shared.mutex);
      shared.freed = true;
    }
  });

  producer.join();
  consumer.join();

  for (int i = 0; i < 32; ++i) {
    std::thread worker([] {
      static thread_local LateFree late;
      late.ptr = Sass::allocateMem(64);
      std::memset(late.ptr, 0x3c, 64);
    });
    worker.join();
  }
  require(lateFrees.load() == 32);
  });
  return TEST_END();
}
#endif
