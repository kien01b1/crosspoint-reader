#pragma once
#include "activities/Activity.h"
struct LibraryListActivity final : Activity {
  LibraryListActivity(GfxRenderer& r, MappedInputManager& m) : Activity("Stock", r, m) {}
};
