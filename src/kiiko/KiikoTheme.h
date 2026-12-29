#pragma once

#include "components/themes/lyra/LyraTheme.h"

// Shape of the Kiiko look on every shared screen (settings sub-pages, popups,
// file browser): Lyra's drawing with roomier, rounder rows and centered titles.
namespace KiikoMetrics {
constexpr ThemeMetrics make() {
  ThemeMetrics m = LyraMetrics::values;
  m.headerHeight = 72;
  m.headerUnderlineSize = 1;
  m.headerTitleAlign = 1;  // centered
  m.verticalSpacing = 12;
  m.listRowHeight = 52;
  m.listWithSubtitleRowHeight = 68;
  m.listRowGap = 4;
  m.listRowRadius = 12;
  m.listInset = 16;
  m.listSidePadding = 14;
  m.popupCornerRadius = 12;
  m.controlRadius = 12;
  m.sheetRadius = 12;
  m.capsuleRadius = 12;
  return m;
}
constexpr ThemeMetrics values = make();
}  // namespace KiikoMetrics

class KiikoTheme final : public LyraTheme {};
