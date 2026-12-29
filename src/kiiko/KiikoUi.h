#pragma once

#include <Bitmap.h>
#include <HalStorage.h>

#include <string>

#include "components/themes/BaseTheme.h"

class GfxRenderer;
class MappedInputManager;

// Shared chrome of the three Kiiko root screens: Home, Shelf and Settings.
//
// Buttons work the same on all three: front Left/Right switch screens, side
// Up/Down move the selection, Confirm opens, Back returns.
namespace kiiko {

// The Kiiko screens are laid out for buttons; touch boards keep the stock ones.
bool active();

enum class Tab : uint8_t { Home, Shelf, Settings };

// Height shared by shelf covers and Home's recent row, so each book needs one thumbnail.
inline constexpr int COVER_HEIGHT = 168;
// Same height as the stock Lyra Home, whose cached thumbnail is reused.
inline constexpr int HERO_COVER_HEIGHT = 226;
constexpr int coverWidth(const int height) { return height * 3 / 5; }

inline constexpr int SIDE_MARGIN = 20;

// First free row under the title band, and the row where the tab bar starts.
int contentTop();
int contentBottom(const GfxRenderer& renderer);

void drawTitle(const GfxRenderer& renderer, const char* title, const char* detail = nullptr);
void drawTabBar(const GfxRenderer& renderer, Tab tab);
// Tab bar plus button hints. The Left/Right hints name the neighbouring screens.
void drawFooter(GfxRenderer& renderer, const MappedInputManager& input, Tab tab, const char* back,
                const char* confirm);
// Handles front Left/Right. True when another screen was requested.
bool switchTab(const MappedInputManager& input, Tab tab);

// Selection marks. Both can be erased in place (on = false), so moving the
// selection does not reload covers from the SD card.
void drawCoverFocus(const GfxRenderer& renderer, Rect cover, bool on);
void drawCardFocus(const GfxRenderer& renderer, Rect card, bool on);

// Draws cached cover thumbnails, one at a time. Keep it in the activity: the
// bitmap reader is too large for the render task's stack.
class CoverPainter {
 public:
  explicit CoverPainter(GfxRenderer& renderer) : renderer(renderer) {}
  // Draws the cached cover, or a card carrying the title when there is none.
  void paint(Rect rect, const std::string& thumbPath, const std::string& title);

 private:
  GfxRenderer& renderer;
  HalFile file;
  Bitmap bitmap{file};
};

// Path of the book's cached thumbnail; empty for formats without covers.
std::string thumbPathFor(const std::string& bookPath, int height);
bool thumbExists(const std::string& thumbPath);
// Extracts the cover. Slow (up to seconds); a failure is not retried until the next boot.
bool makeThumb(const std::string& bookPath, int height);

}  // namespace kiiko
