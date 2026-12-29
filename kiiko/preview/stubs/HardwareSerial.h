#pragma once
#include "Print.h"
class HWCDC : public Print {
 public:
  size_t write(uint8_t) override { return 1; }
  void begin(unsigned long) {}
  void flush() {}
  operator bool() const { return true; }
};
using HardwareSerial = HWCDC;
inline HWCDC Serial;
