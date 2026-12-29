#pragma once
#include "activities/Activity.h"
#include "activities/settings/SettingsSection.h"
// The stock sections are not part of the preview.
struct SettingsActivity final : Activity {
  SettingsActivity(GfxRenderer& r, MappedInputManager& m, SettingsSection) : Activity("Stock", r, m) {}
};
