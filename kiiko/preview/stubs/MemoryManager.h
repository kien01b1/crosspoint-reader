#pragma once
#include <cstddef>
#include <functional>
// No memory pressure on the host, so nothing is ever evicted.
namespace freeink {
enum class MemPool : unsigned char { Internal, Psram, Default };
struct EvictableSink {
  const char* name;
  int priority;
  std::function<size_t(size_t)> evict;
};
class MemoryManager {
 public:
  static MemoryManager& instance() {
    static MemoryManager manager;
    return manager;
  }
  bool ensureFree(size_t, MemPool = MemPool::Default) { return true; }
  size_t freeBytes() const { return 1u << 30; }
  void registerSink(const EvictableSink&) {}
};
}  // namespace freeink
