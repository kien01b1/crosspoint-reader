#pragma once
#include <string>
// Conversions from std::string are explicit, as on Arduino.
class String : public std::string {
 public:
  String() = default;
  String(const char* s) : std::string(s) {}
  explicit String(const std::string& s) : std::string(s) {}
  explicit String(int v) : std::string(std::to_string(v)) {}
  bool isEmpty() const { return empty(); }
};
