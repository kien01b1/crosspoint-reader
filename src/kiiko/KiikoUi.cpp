#include "KiikoUi.h"

#include <BoardConfig.h>
#include <Epub.h>
#include <FsHelpers.h>
#include <GfxRenderer.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <Xtc.h>

#include <algorithm>
#include <iterator>

#include "CrossPointSettings.h"
#include "MappedInputManager.h"
#include "activities/ActivityManager.h"
#include "components/UITheme.h"
#include "components/icons/book.h"
#include "components/icons/library.h"
#include "components/icons/settings2.h"
#include "fontIds.h"

namespace kiiko {
namespace {

constexpr int TAB_BAR_HEIGHT = 64;
constexpr int TAB_COUNT = 3;
constexpr int ICON_SIZE = 32;
constexpr int FOCUS_GAP = 3;
constexpr int FOCUS_STROKE = 4;
constexpr int CARD_RADIUS = 12;

struct TabInfo {
  StrId label;
  const uint8_t* icon;
};
const TabInfo& tabInfo(const int index) {
  static const TabInfo TABS[TAB_COUNT] = {
      {StrId::STR_KIIKO_HOME, BookIcon},
      {StrId::STR_KIIKO_SHELF, LibraryIcon},
      {StrId::STR_SETTINGS_TITLE, Settings2Icon},
  };
  return TABS[index];
}

int neighbour(const Tab tab, const int direction) {
  return (static_cast<int>(tab) + direction + TAB_COUNT) % TAB_COUNT;
}

void open(const int index) {
  switch (static_cast<Tab>(index)) {
    case Tab::Home:
      activityManager.goHome();
      break;
    case Tab::Shelf:
      activityManager.goToLibrary();
      break;
    case Tab::Settings:
      activityManager.goToSettings();
      break;
  }
}

// Books whose cover could not be made since boot, as path hashes in a small ring.
uint32_t failedCovers[32] = {};
uint8_t failedNext = 0;

uint32_t pathHash(const std::string& path) {
  uint32_t hash = 2166136261u;
  for (const char c : path) hash = (hash ^ static_cast<uint8_t>(c)) * 16777619u;
  return hash ? hash : 1;
}

}  // namespace

bool active() { return SETTINGS.uiTheme == CrossPointSettings::KIIKO && !BoardConfig::hasTouch(); }

int contentTop() {
  const auto& metrics = UITheme::getInstance().getMetrics();
  return metrics.topPadding + metrics.headerHeight + metrics.verticalSpacing;
}

int contentBottom(const GfxRenderer& renderer) {
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true);
  return safe.y + safe.height - TAB_BAR_HEIGHT;
}

void drawTitle(const GfxRenderer& renderer, const char* title, const char* detail) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, renderer.getScreenWidth(), metrics.headerHeight}, title, detail,
                 false);
}

void drawTabBar(const GfxRenderer& renderer, const Tab tab) {
  const int width = renderer.getScreenWidth();
  const int top = contentBottom(renderer);
  renderer.drawLine(0, top, width - 1, top);
  const int slot = width / TAB_COUNT;
  for (int i = 0; i < TAB_COUNT; ++i) {
    const TabInfo& info = tabInfo(i);
    const bool selected = i == static_cast<int>(tab);
    const auto style = selected ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
    const int center = slot * i + slot / 2;
    if (selected) renderer.fillRect(center - 28, top, 56, 5);
    renderer.drawIcon(info.icon, center - ICON_SIZE / 2, top + 8, ICON_SIZE);
    const auto label = renderer.truncatedText(SMALL_FONT_ID, I18N.get(info.label), slot - 8, style);
    renderer.drawText(SMALL_FONT_ID, center - renderer.getTextWidth(SMALL_FONT_ID, label.c_str(), style) / 2, top + 41,
                      label.c_str(), true, style);
  }
}

void drawFooter(GfxRenderer& renderer, const MappedInputManager& input, const Tab tab, const char* back,
                const char* confirm) {
  drawTabBar(renderer, tab);
  const auto labels = input.mapLabels(back, confirm, I18N.get(tabInfo(neighbour(tab, -1)).label),
                                      I18N.get(tabInfo(neighbour(tab, +1)).label));
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
}

bool switchTab(const MappedInputManager& input, const Tab tab) {
  if (input.wasPressed(MappedInputManager::Button::Left)) {
    open(neighbour(tab, -1));
    return true;
  }
  if (input.wasPressed(MappedInputManager::Button::Right)) {
    open(neighbour(tab, +1));
    return true;
  }
  return false;
}

void drawCoverFocus(const GfxRenderer& renderer, const Rect cover, const bool on) {
  constexpr int GROW = FOCUS_GAP + FOCUS_STROKE;
  renderer.drawRoundedRect(cover.x - GROW, cover.y - GROW, cover.width + 2 * GROW, cover.height + 2 * GROW,
                           FOCUS_STROKE, 8, on);
}

void drawCardFocus(const GfxRenderer& renderer, const Rect card, const bool on) {
  renderer.drawRoundedRect(card.x, card.y, card.width, card.height, FOCUS_STROKE, CARD_RADIUS, on);
  if (!on) renderer.drawRoundedRect(card.x, card.y, card.width, card.height, 1, CARD_RADIUS, true);
}

void CoverPainter::paint(const Rect rect, const std::string& thumbPath, const std::string& title) {
  renderer.fillRect(rect.x, rect.y, rect.width, rect.height, false);
  bool drawn = false;
  // A zero-byte thumbnail marks a book known to have no cover; it fails to parse.
  if (!thumbPath.empty() && Storage.exists(thumbPath.c_str()) && Storage.openFileForRead("KII", thumbPath, file)) {
    if (bitmap.parseHeaders() == BmpReaderError::Ok && bitmap.getWidth() > 0 && bitmap.getHeight() > 0) {
      drawn = BaseTheme::drawCoverThumbFill(renderer, bitmap, rect);
    }
    file.close();
  }
  if (!drawn) {
    constexpr int PADDING = 8;
    const int font = rect.height > COVER_HEIGHT ? UI_10_FONT_ID : SMALL_FONT_ID;
    const int lineHeight = renderer.getLineHeight(font);
    const int maxLines = std::max(1, (rect.height - 4 * PADDING) / lineHeight);
    const auto lines = renderer.wrappedText(font, title.c_str(), rect.width - 2 * PADDING, std::min(maxLines, 6),
                                            EpdFontFamily::BOLD);
    int y = rect.y + (rect.height - static_cast<int>(lines.size()) * lineHeight) / 2;
    for (const auto& line : lines) {
      const int w = renderer.getTextWidth(font, line.c_str(), EpdFontFamily::BOLD);
      renderer.drawText(font, rect.x + (rect.width - w) / 2, y, line.c_str(), true, EpdFontFamily::BOLD);
      y += lineHeight;
    }
    renderer.drawRect(rect.x + 4, rect.y + 4, rect.width - 8, rect.height - 8);
  }
  renderer.drawRect(rect.x, rect.y, rect.width, rect.height);
}

std::string thumbPathFor(const std::string& bookPath, const int height) {
  // Constructors only derive cache paths. The objects are too large for the stack.
  if (FsHelpers::hasReflowableBookExtension(bookPath)) {
    const auto epub = makeUniqueNoThrow<Epub>(bookPath, "/.crosspoint");
    if (epub) return epub->getThumbBmpPath(height);
    LOG_ERR("KII", "OOM: thumbnail path");
  } else if (FsHelpers::hasXtcExtension(bookPath)) {
    const auto xtc = makeUniqueNoThrow<Xtc>(bookPath, "/.crosspoint");
    if (xtc) return xtc->getThumbBmpPath(height);
    LOG_ERR("KII", "OOM: thumbnail path");
  }
  return {};
}

bool thumbExists(const std::string& thumbPath) { return !thumbPath.empty() && Storage.exists(thumbPath.c_str()); }

bool makeThumb(const std::string& bookPath, const int height) {
  const uint32_t hash = pathHash(bookPath);
  if (std::find(std::begin(failedCovers), std::end(failedCovers), hash) != std::end(failedCovers)) return false;

  bool ok = false;
  if (FsHelpers::hasReflowableBookExtension(bookPath)) {
    const auto epub = makeUniqueNoThrow<Epub>(bookPath, "/.crosspoint");
    ok = epub && epub->generateThumbBmpFromSource(height);
  } else if (FsHelpers::hasXtcExtension(bookPath)) {
    const auto xtc = makeUniqueNoThrow<Xtc>(bookPath, "/.crosspoint");
    ok = xtc && xtc->load() && xtc->generateThumbBmp(height);
  }
  if (!ok) {
    failedCovers[failedNext] = hash;
    failedNext = (failedNext + 1) % std::size(failedCovers);
  }
  return ok;
}

}  // namespace kiiko
