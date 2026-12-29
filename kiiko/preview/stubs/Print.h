#pragma once
#include "WString.h"
#include <cstddef>
#include <cstdint>
class Print {
 public:
  virtual ~Print() = default;
  virtual size_t write(uint8_t) = 0;
  virtual size_t write(const uint8_t* data, size_t n) {
    for (size_t i = 0; i < n; ++i) write(data[i]);
    return n;
  }
  virtual void flush() {}
  virtual int availableForWrite() { return 0; }
};
