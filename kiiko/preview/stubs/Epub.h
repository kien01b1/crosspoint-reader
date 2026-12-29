#pragma once
#include <functional>
#include <string>
#include <utility>
std::string previewCachePath(const std::string& book);
bool previewMakeThumb(const std::string& book, int height);
struct Epub {
  std::string path;
  Epub(std::string p, const std::string&) : path(std::move(p)) {}
  std::string getThumbBmpPath(int h) const { return previewCachePath(path) + std::to_string(h) + ".bmp"; }
  bool generateThumbBmpFromSource(int h) { return previewMakeThumb(path, h); }
};
