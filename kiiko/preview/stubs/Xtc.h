#pragma once
#include "Epub.h"
struct Xtc {
  Xtc(std::string, const std::string&) {}
  std::string getThumbBmpPath(int) const { return {}; }
  bool load() { return false; }
  bool generateThumbBmp(int) const { return false; }
};
