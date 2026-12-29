#pragma once

#include <atomic>

#include "KiikoUi.h"
#include "activities/Activity.h"
#include "activities/settings/SettingsSection.h"
#include "util/ButtonNavigator.h"

// Settings root: one card per section with a summary of what it holds. The
// sections themselves are the stock SettingsActivity in the Kiiko theme.
class KiikoSettingsActivity final : public Activity {
 public:
  KiikoSettingsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, SettingsSection openSection);

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  static constexpr int CARD_COUNT = static_cast<int>(SETTINGS_SECTION_COUNT);

  Rect cardRect(int index) const;
  void paintCard(int index) const;
  void openSection(int index);
  void select(int index);

  // Section opened on the first pass (End = none), e.g. back to Network after
  // the restart its Wi-Fi rows perform.
  SettingsSection pendingSection;
  ButtonNavigator buttonNavigator;
  std::atomic<int> selected{0};
  int drawnSelection = 0;
  std::atomic<bool> selectionOnly{false};
  bool painted = false;
};
