#include "KiikoHomeActivity.h"

#include <GfxRenderer.h>
#include <HalDisplay.h>
#include <I18n.h>
#include <LibraryBuilder.h>
#include <LibraryIndexFile.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <cstdio>

#include "CrossPointSettings.h"
#include "MappedInputManager.h"
#include "OpdsServerStore.h"
#include "components/UITheme.h"
#include "components/icons/blocks.h"
#include "components/icons/book.h"
#include "components/icons/folder.h"
#include "components/icons/transfer.h"
#include "fontIds.h"
#include "util/BookProgress.h"

namespace {
constexpr int STATUS_HEIGHT = 44;  // clock and battery
constexpr int CARD_PADDING = 12;
constexpr int CARD_HEIGHT = kiiko::HERO_COVER_HEIGHT + 2 * CARD_PADDING;
constexpr int SECTION_GAP = 14;
constexpr int COVER_TOP_GAP = 10;
constexpr int TILE_GAP = 10;
constexpr int ICON_SIZE = 32;

int recentLabelTop() { return STATUS_HEIGHT + CARD_HEIGHT + SECTION_GAP; }
int recentCoverTop(const GfxRenderer& renderer) {
  return recentLabelTop() + renderer.getLineHeight(UI_10_FONT_ID) + COVER_TOP_GAP;
}
}  // namespace

KiikoHomeActivity::KiikoHomeActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                     const HomeMenuItem initialItem, const bool cleanInitialRefresh)
    : Activity("Home", renderer, mappedInput),
      painter(renderer),
      initialItem(initialItem),
      cleanRefresh(cleanInitialRefresh) {}

void KiikoHomeActivity::onEnter() {
  Activity::onEnter();
  loadBooks();

  tileCount = 0;
  tiles[tileCount++] = HomeMenuItem::FILE_BROWSER;
  tiles[tileCount++] = HomeMenuItem::FILE_TRANSFER;
  if (SETTINGS.pluginsEnabled) {
    tiles[tileCount++] = HomeMenuItem::PLUGINS;
  } else if (OPDS_STORE.hasServers()) {
    tiles[tileCount++] = HomeMenuItem::OPDS_BROWSER;
  }

  const auto tile = std::find(tiles.begin(), tiles.begin() + tileCount, initialItem);
  selected = tile == tiles.begin() + tileCount ? 0 : bookCount + static_cast<int>(tile - tiles.begin());
  requestUpdate();
}

void KiikoHomeActivity::loadBooks() {
  bookCount = 0;
  for (const auto& recent : RECENT_BOOKS.getBooks()) {
    if (bookCount == MAX_BOOKS) break;
    if (RecentBooksStore::isMissing(recent)) continue;
    auto& book = books[bookCount++];
    book.path = recent.path;
    book.title = recent.title;
    book.author = recent.author;
  }
  heroIsOpened = bookCount > 0;
  appendFromLibrary();
  progress = heroIsOpened ? loadBookProgress(books[0].path) : -1;

  for (int i = 0; i < bookCount; ++i) {
    auto& book = books[i];
    book.thumb = kiiko::thumbPathFor(book.path, i == 0 ? kiiko::HERO_COVER_HEIGHT : kiiko::COVER_HEIGHT);
    book.coverPending = !book.thumb.empty() && !kiiko::thumbExists(book.thumb);
  }
}

// Fills free slots with the newest books on the card. Never builds the index
// here, so starting up stays quick; the Shelf builds it on its first visit.
void KiikoHomeActivity::appendFromLibrary() {
  if (bookCount == MAX_BOOKS) return;
  struct Reader {
    library::LibraryIndexFile index;
    library::ClixRecord record;
  };
  const auto reader = makeUniqueNoThrow<Reader>();
  if (!reader) {
    LOG_ERR("HOME", "OOM: library index");
    return;
  }
  auto& index = reader->index;
  auto& record = reader->record;
  if (!index.open(library::libraryIndexPath())) return;
  for (uint16_t row = 0; row < index.bookCount() && bookCount < MAX_BOOKS; ++row) {
    RecentBook found;
    const uint16_t ordinal = index.ordinalForRow(library::SortOrder::RecentDesc, row);
    if (ordinal == 0xFFFF || !index.readRecord(ordinal, record) || !index.readPath(record, found.path)) {
      if (index.ioFailed()) break;
      continue;
    }
    const bool shown = std::any_of(books.begin(), books.begin() + bookCount,
                                   [&](const Book& book) { return book.path == found.path; });
    if (shown || RecentBooksStore::isMissing(found)) continue;
    if (!index.readTitle(record, found.title) || found.title.empty()) index.readName(record, found.title);
    index.readAuthor(record, found.author);
    auto& book = books[bookCount++];
    book.path = std::move(found.path);
    book.title = std::move(found.title);
    book.author = std::move(found.author);
  }
}

Rect KiikoHomeActivity::heroCoverRect() const {
  return Rect{kiiko::SIDE_MARGIN + CARD_PADDING, STATUS_HEIGHT + CARD_PADDING,
              kiiko::coverWidth(kiiko::HERO_COVER_HEIGHT), kiiko::HERO_COVER_HEIGHT};
}

Rect KiikoHomeActivity::itemRect(const int item) const {
  const int width = renderer.getScreenWidth() - 2 * kiiko::SIDE_MARGIN;
  if (item < bookCount) {
    if (item == 0) return Rect{kiiko::SIDE_MARGIN, STATUS_HEIGHT, width, CARD_HEIGHT};
    constexpr int COVER_WIDTH = kiiko::coverWidth(kiiko::COVER_HEIGHT);
    const int cell = width / RECENT_COLUMNS;
    return Rect{kiiko::SIDE_MARGIN + cell * (item - 1) + (cell - COVER_WIDTH) / 2, recentCoverTop(renderer),
                COVER_WIDTH, kiiko::COVER_HEIGHT};
  }
  const int top = recentCoverTop(renderer) + kiiko::COVER_HEIGHT + renderer.getLineHeight(SMALL_FONT_ID) + 26;
  const int tileWidth = (width - (tileCount - 1) * TILE_GAP) / tileCount;
  return Rect{kiiko::SIDE_MARGIN + (item - bookCount) * (tileWidth + TILE_GAP), top, tileWidth,
              kiiko::contentBottom(renderer) - top - 16};
}

void KiikoHomeActivity::drawFocus(const int item, const bool on) const {
  if (item < 0 || item >= itemCount()) return;
  if (item > 0 && item < bookCount) {
    kiiko::drawCoverFocus(renderer, itemRect(item), on);
  } else {
    kiiko::drawCardFocus(renderer, itemRect(item), on);
  }
}

void KiikoHomeActivity::paintHero() {
  const auto& book = books[0];
  const Rect card = itemRect(0);
  const Rect cover = heroCoverRect();
  painter.paint(cover, book.thumb, book.title);

  const int x = cover.x + cover.width + 18;
  const int width = card.x + card.width - CARD_PADDING - 4 - x;
  int y = cover.y + 2;
  renderer.drawText(SMALL_FONT_ID, x, y, heroIsOpened ? tr(STR_CONTINUE_READING) : tr(STR_KIIKO_NEW_BOOK));
  y += renderer.getLineHeight(SMALL_FONT_ID) + 8;
  for (const auto& line : renderer.wrappedText(UI_12_FONT_ID, book.title.c_str(), width, 4, EpdFontFamily::BOLD)) {
    renderer.drawText(UI_12_FONT_ID, x, y, line.c_str(), true, EpdFontFamily::BOLD);
    y += renderer.getLineHeight(UI_12_FONT_ID);
  }
  if (!book.author.empty()) {
    const auto author = renderer.truncatedText(UI_10_FONT_ID, book.author.c_str(), width);
    renderer.drawText(UI_10_FONT_ID, x, y + 6, author.c_str());
  }
  if (progress < 0) return;
  char percent[8];
  snprintf(percent, sizeof(percent), "%d%%", progress);
  const int barY = cover.y + cover.height - 12;
  renderer.drawText(UI_10_FONT_ID, x, barY - renderer.getLineHeight(UI_10_FONT_ID) - 4, percent, true,
                    EpdFontFamily::BOLD);
  renderer.drawRoundedRect(x, barY, width, 10, 1, 5, true);
  const int fill = (width - 4) * std::min(progress, 100) / 100;
  if (fill > 0) renderer.fillRoundedRect(x + 2, barY + 2, fill, 6, 3, Color::Black);
}

void KiikoHomeActivity::paintTiles() const {
  for (int i = 0; i < tileCount; ++i) {
    const char* label = nullptr;
    const uint8_t* icon = nullptr;
    switch (tiles[i]) {
      case HomeMenuItem::FILE_BROWSER:
        label = tr(STR_BROWSE_FILES);
        icon = FolderIcon;
        break;
      case HomeMenuItem::FILE_TRANSFER:
        label = tr(STR_FILE_TRANSFER);
        icon = TransferIcon;
        break;
      case HomeMenuItem::PLUGINS:
        label = tr(STR_PLUGINS);
        icon = BlocksIcon;
        break;
      default:
        label = "OPDS";
        icon = BookIcon;
        break;
    }
    const Rect tile = itemRect(bookCount + i);
    const int lineHeight = renderer.getLineHeight(UI_10_FONT_ID);
    const auto text = renderer.truncatedText(UI_10_FONT_ID, label, tile.width - 16);
    const int y = tile.y + (tile.height - ICON_SIZE - 6 - lineHeight) / 2;
    renderer.drawIcon(icon, tile.x + (tile.width - ICON_SIZE) / 2, y, ICON_SIZE);
    renderer.drawText(UI_10_FONT_ID,
                      tile.x + (tile.width - renderer.getTextWidth(UI_10_FONT_ID, text.c_str())) / 2,
                      y + ICON_SIZE + 6, text.c_str());
  }
}

void KiikoHomeActivity::paintAll() {
  renderer.clearScreen();
  const auto& metrics = UITheme::getInstance().getMetrics();
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, renderer.getScreenWidth(), metrics.batteryBarHeight}, nullptr,
                 nullptr, false);

  if (bookCount > 0) {
    paintHero();
  } else {
    const Rect card{kiiko::SIDE_MARGIN, STATUS_HEIGHT, renderer.getScreenWidth() - 2 * kiiko::SIDE_MARGIN,
                    CARD_HEIGHT};
    renderer.drawRoundedRect(card.x, card.y, card.width, card.height, 1, 12, true);
    const int middle = card.y + card.height / 2;
    renderer.drawIcon(BookIcon, card.x + (card.width - ICON_SIZE) / 2, middle - 60, ICON_SIZE);
    renderer.drawCenteredText(UI_12_FONT_ID, middle - 14, tr(STR_NO_OPEN_BOOK), true, EpdFontFamily::BOLD);
    renderer.drawCenteredText(UI_10_FONT_ID, middle + 20, tr(STR_KIIKO_EMPTY_HINT));
  }

  if (bookCount > 1) {
    renderer.drawText(UI_10_FONT_ID, kiiko::SIDE_MARGIN, recentLabelTop(), tr(STR_LIBRARY_TAB_RECENT), true,
                      EpdFontFamily::BOLD);
    for (int i = 1; i < bookCount; ++i) {
      const Rect cover = itemRect(i);
      painter.paint(cover, books[i].thumb, books[i].title);
      const int cell = (renderer.getScreenWidth() - 2 * kiiko::SIDE_MARGIN) / RECENT_COLUMNS;
      const auto title = renderer.truncatedText(SMALL_FONT_ID, books[i].title.c_str(), cell - 10);
      renderer.drawText(SMALL_FONT_ID,
                        cover.x + (cover.width - renderer.getTextWidth(SMALL_FONT_ID, title.c_str())) / 2,
                        cover.y + cover.height + 9, title.c_str());
    }
  }
  paintTiles();
  for (int i = 0; i < itemCount(); ++i) {
    if (i == 0 || i >= bookCount) drawFocus(i, false);  // card outlines
  }
  kiiko::drawFooter(renderer, mappedInput, kiiko::Tab::Home, heroIsOpened ? tr(STR_RESUME) : "", tr(STR_OPEN));
}

bool KiikoHomeActivity::advanceCovers() {
  for (int i = 0; i < bookCount; ++i) {
    auto& book = books[i];
    if (!book.coverPending) continue;
    book.coverPending = false;
    if (!kiiko::makeThumb(book.path, i == 0 ? kiiko::HERO_COVER_HEIGHT : kiiko::COVER_HEIGHT)) return false;
    painter.paint(i == 0 ? heroCoverRect() : itemRect(i), book.thumb, book.title);
    return true;
  }
  return false;
}

void KiikoHomeActivity::render(RenderLock&&) {
  const bool marksOnly = selectionOnly.exchange(false);
  const int target = selected.load();
  if (painted && marksOnly) {
    if (target != drawnSelection) {
      drawFocus(drawnSelection, false);
      drawFocus(target, true);
      drawnSelection = target;
      renderer.displayBuffer(HalDisplay::FAST_REFRESH);
    }
  } else {
    paintAll();
    drawFocus(target, true);
    drawnSelection = target;
    renderer.displayBuffer(cleanRefresh ? HalDisplay::HALF_REFRESH : HalDisplay::FAST_REFRESH);
    cleanRefresh = false;
    painted = true;
  }

  // The screen is up and usable; now fill in one missing cover per pass.
  if (advanceCovers()) renderer.displayBuffer(HalDisplay::FAST_REFRESH);
  if (std::any_of(books.begin(), books.begin() + bookCount, [](const Book& book) { return book.coverPending; })) {
    selectionOnly = true;
    requestUpdate();
  }
}

void KiikoHomeActivity::select(const int item) {
  selected = item;
  selectionOnly = true;
  requestUpdate();
}

void KiikoHomeActivity::activate(const int item) {
  if (item < bookCount) {
    activityManager.goToReader(books[item].path);
    return;
  }
  switch (tiles[item - bookCount]) {
    case HomeMenuItem::FILE_BROWSER:
      activityManager.goToFileBrowser();
      break;
    case HomeMenuItem::FILE_TRANSFER:
      activityManager.goToFileTransfer();
      break;
    case HomeMenuItem::PLUGINS:
      activityManager.goToPlugins();
      break;
    case HomeMenuItem::OPDS_BROWSER:
      activityManager.goToBrowser();
      break;
    default:
      break;
  }
}

void KiikoHomeActivity::loop() {
  if (kiiko::switchTab(mappedInput, kiiko::Tab::Home)) return;
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    if (heroIsOpened) activate(0);
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    activate(selected.load());
    return;
  }
  buttonNavigator.onPressAndContinuous({MappedInputManager::Button::Down},
                                       [this] { select(ButtonNavigator::nextIndex(selected.load(), itemCount())); });
  buttonNavigator.onPressAndContinuous(
      {MappedInputManager::Button::Up},
      [this] { select(ButtonNavigator::previousIndex(selected.load(), itemCount())); });
}
