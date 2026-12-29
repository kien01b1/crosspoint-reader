#include "KiikoShelfActivity.h"

#include <GfxRenderer.h>
#include <HalDisplay.h>
#include <I18n.h>
#include <LibraryBuilder.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <cstdio>
#include <iterator>
#include <utility>

#include "CrossPointSettings.h"
#include "MappedInputManager.h"
#include "RecentBooksStore.h"
#include "activities/library/LibraryListActivity.h"
#include "activities/util/ConfirmationActivity.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "util/BookCacheUtils.h"

namespace {
constexpr unsigned long HOLD_MS = 700;
constexpr int INFO_HEIGHT = 52;
constexpr int RAIL_HEIGHT = 4;

// Where the shelf was left, so closing a book returns to it.
int lastSelected = 0;

struct SortChoice {
  library::SortOrder order;
  StrId label;
};
constexpr SortChoice SORTS[] = {
    {library::SortOrder::RecentDesc, StrId::STR_LIBRARY_TAB_RECENT},
    {library::SortOrder::TitleAsc, StrId::STR_LIBRARY_TAB_TITLE},
    {library::SortOrder::AuthorAsc, StrId::STR_LIBRARY_TAB_AUTHOR},
};
int sortIndex() { return std::min<int>(SETTINGS.kiikoShelfSort, std::size(SORTS) - 1); }
}  // namespace

KiikoShelfActivity::KiikoShelfActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : Activity("Library", renderer, mappedInput), painter(renderer) {}

library::SortOrder KiikoShelfActivity::sortOrder() const { return SORTS[sortIndex()].order; }

void KiikoShelfActivity::onEnter() {
  // The index walk needs the card to itself, and nothing may paint half-loaded state.
  RenderLock lock(*this);
  Activity::onEnter();
  reader = makeUniqueNoThrow<Reader>();
  if (!reader) LOG_ERR("SHELF", "OOM: library index");

  if (RECENT_BOOKS.pruneMissing()) RECENT_BOOKS.saveToFile();
  const bool stale = library::isLibraryIndexDirty() || !openIndex() ||
                     reader->index.header().metadataEnabled != (SETTINGS.libraryUseMetadata != 0);
  if (reader) {
    bookCount = reader->index.bookCount();
    reader->index.close();
  }
  if (stale) rebuild();
  selected = lastSelected;
  clampSelection();
  requestUpdate(true);
}

bool KiikoShelfActivity::openIndex() { return reader && reader->index.open(library::libraryIndexPath()); }

void KiikoShelfActivity::rebuild() {
  GUI.drawPopup(renderer, tr(STR_LIBRARY_REBUILDING));
  library::BuildStats stats;
  if (!library::buildLibraryIndex("/", stats, SETTINGS.libraryUseMetadata != 0)) {
    LOG_ERR("SHELF", "index build failed");
  }
  bookCount = openIndex() ? reader->index.bookCount() : 0;
  if (reader) reader->index.close();
  loadedPage = -1;
  clampSelection();
}

void KiikoShelfActivity::clampSelection() { selected = std::clamp(selected.load(), 0, std::max(0, bookCount - 1)); }

// The index must be open.
bool KiikoShelfActivity::readBook(const int item, Slot& out) {
  auto& index = reader->index;
  auto& record = reader->record;
  const uint16_t ordinal = index.ordinalForRow(sortOrder(), static_cast<uint16_t>(item));
  if (ordinal == 0xFFFF || !index.readRecord(ordinal, record) || !index.readPath(record, out.path)) return false;
  if (!index.readTitle(record, out.title) || out.title.empty()) index.readName(record, out.title);
  if (!index.readAuthor(record, out.author)) out.author.clear();
  return true;
}

void KiikoShelfActivity::loadPage(const int page) {
  loadedPage = page;
  const bool open = openIndex();
  for (int i = 0; i < PAGE_SIZE; ++i) {
    auto& slot = slots[i];
    slot.path.clear();
    slot.title.clear();
    slot.author.clear();
    const int item = page * PAGE_SIZE + i;
    if (open && item < bookCount && !readBook(item, slot)) LOG_ERR("SHELF", "cannot read book %d", item);
  }
  if (reader) reader->index.close();
  for (auto& slot : slots) {
    slot.thumb = slot.path.empty() ? std::string() : kiiko::thumbPathFor(slot.path, kiiko::COVER_HEIGHT);
    slot.coverPending = !slot.thumb.empty() && !kiiko::thumbExists(slot.thumb);
  }
}

int KiikoShelfActivity::infoTop() const { return kiiko::contentBottom(renderer) - INFO_HEIGHT; }

int KiikoShelfActivity::rowHeight() const { return (infoTop() - kiiko::contentTop()) / ROWS; }

Rect KiikoShelfActivity::coverRect(const int slot) const {
  constexpr int WIDTH = kiiko::coverWidth(kiiko::COVER_HEIGHT);
  const int cell = (renderer.getScreenWidth() - 2 * kiiko::SIDE_MARGIN) / COLUMNS;
  // Covers stand on the rail at the bottom of their row.
  const int bottom = kiiko::contentTop() + rowHeight() * (slot / COLUMNS + 1) - RAIL_HEIGHT;
  return Rect{kiiko::SIDE_MARGIN + cell * (slot % COLUMNS) + (cell - WIDTH) / 2, bottom - kiiko::COVER_HEIGHT, WIDTH,
              kiiko::COVER_HEIGHT};
}

void KiikoShelfActivity::paintRails() const {
  const int width = renderer.getScreenWidth() - 2 * kiiko::SIDE_MARGIN;
  for (int row = 0; row < ROWS; ++row) {
    const int y = kiiko::contentTop() + rowHeight() * (row + 1) - RAIL_HEIGHT;
    renderer.fillRect(kiiko::SIDE_MARGIN, y, width, RAIL_HEIGHT);
  }
}

// The line above the tab bar: the selected book and its position on the shelf.
void KiikoShelfActivity::paintInfo(const int item) const {
  const int top = infoTop();
  const int left = kiiko::SIDE_MARGIN;
  const int right = renderer.getScreenWidth() - kiiko::SIDE_MARGIN;
  renderer.fillRect(0, top + 1, renderer.getScreenWidth(), INFO_HEIGHT - 2, false);
  const auto& slot = slots[item % PAGE_SIZE];

  char position[24];
  snprintf(position, sizeof(position), "%d/%d", item + 1, bookCount);
  const int positionWidth = renderer.getTextWidth(SMALL_FONT_ID, position);
  renderer.drawText(SMALL_FONT_ID, right - positionWidth, top + 10, position);

  const auto title = renderer.truncatedText(UI_10_FONT_ID, slot.title.c_str(), right - left - positionWidth - 16,
                                            EpdFontFamily::BOLD);
  renderer.drawText(UI_10_FONT_ID, left, top + 6, title.c_str(), true, EpdFontFamily::BOLD);
  const auto author = renderer.truncatedText(SMALL_FONT_ID, slot.author.c_str(), right - left);
  renderer.drawText(SMALL_FONT_ID, left, top + 6 + renderer.getLineHeight(UI_10_FONT_ID), author.c_str());
}

void KiikoShelfActivity::paintAll(const int item) {
  renderer.clearScreen();
  kiiko::drawTitle(renderer, tr(STR_KIIKO_SHELF), I18N.get(SORTS[sortIndex()].label));
  if (bookCount == 0) {
    renderer.drawCenteredText(UI_10_FONT_ID, (kiiko::contentTop() + infoTop()) / 2, tr(STR_LIBRARY_EMPTY));
  } else {
    if (loadedPage != item / PAGE_SIZE) loadPage(item / PAGE_SIZE);
    for (int i = 0; i < PAGE_SIZE; ++i) {
      if (!slots[i].path.empty()) painter.paint(coverRect(i), slots[i].thumb, slots[i].title);
    }
    kiiko::drawCoverFocus(renderer, coverRect(item % PAGE_SIZE), true);
    paintRails();
    paintInfo(item);
  }
  kiiko::drawFooter(renderer, mappedInput, kiiko::Tab::Shelf, tr(STR_BACK),
                    bookCount > 0 ? tr(STR_OPEN) : tr(STR_KIIKO_MENU));
}

bool KiikoShelfActivity::advanceCovers() {
  for (int i = 0; i < PAGE_SIZE; ++i) {
    auto& slot = slots[i];
    if (!slot.coverPending) continue;
    slot.coverPending = false;
    if (!kiiko::makeThumb(slot.path, kiiko::COVER_HEIGHT)) return false;
    painter.paint(coverRect(i), slot.thumb, slot.title);
    return true;
  }
  return false;
}

void KiikoShelfActivity::render(RenderLock&&) {
  if (popup.isActive()) {
    // A menu opened from another menu needs the shelf back underneath it.
    if (std::exchange(popupNeedsBackdrop, false)) paintAll(selected.load());
    popup.processRender(renderer, mappedInput);
    painted = false;
    return;
  }

  const bool marksOnly = selectionOnly.exchange(false);
  const int target = selected.load();
  if (painted && marksOnly && target / PAGE_SIZE == loadedPage) {
    if (target != drawnSelection) {
      kiiko::drawCoverFocus(renderer, coverRect(drawnSelection % PAGE_SIZE), false);
      kiiko::drawCoverFocus(renderer, coverRect(target % PAGE_SIZE), true);
      paintRails();
      paintInfo(target);
      drawnSelection = target;
      renderer.displayBuffer(HalDisplay::FAST_REFRESH);
    }
  } else {
    paintAll(target);
    drawnSelection = target;
    renderer.displayBuffer(HalDisplay::FAST_REFRESH);
    painted = true;
  }

  // The page is up and usable; now fill in one missing cover per pass, so a
  // button press never waits for more than one book.
  if (bookCount == 0) return;
  if (advanceCovers()) renderer.displayBuffer(HalDisplay::FAST_REFRESH);
  if (std::any_of(slots.begin(), slots.end(), [](const Slot& slot) { return slot.coverPending; })) {
    selectionOnly = true;
    requestUpdate();
  }
}

void KiikoShelfActivity::select(const int item) {
  if (bookCount == 0) return;
  selected = item;
  selectionOnly = true;
  requestUpdate();
}

void KiikoShelfActivity::openBook(const int item) {
  Slot book;
  {
    RenderLock lock(*this);
    const bool ok = openIndex() && item < bookCount && readBook(item, book);
    if (reader) reader->index.close();
    if (!ok) {
      LOG_ERR("SHELF", "cannot open book %d", item);
      return;
    }
  }
  lastSelected = item;
  activityManager.goToReader(book.path);
}

void KiikoShelfActivity::showMenu() {
  enum : uint8_t { OPEN, SORT, LIST, REFRESH, REMOVE };
  static constexpr uint8_t FULL[] = {OPEN, SORT, LIST, REFRESH, REMOVE};
  static constexpr uint8_t EMPTY[] = {REFRESH};
  const uint8_t* actions = bookCount > 0 ? FULL : EMPTY;
  const int count = bookCount > 0 ? static_cast<int>(std::size(FULL)) : static_cast<int>(std::size(EMPTY));
  const auto labelFor = [](const uint8_t action) {
    switch (action) {
      case OPEN:
        return tr(STR_OPEN);
      case SORT:
        return tr(STR_KIIKO_SORT);
      case LIST:
        return tr(STR_KIIKO_LIST_VIEW);
      case REFRESH:
        return tr(STR_LIBRARY_REBUILD);
      default:
        return tr(STR_DELETE);
    }
  };
  const char* labels[std::size(FULL)] = {};
  for (int i = 0; i < count; ++i) labels[i] = labelFor(actions[i]);

  const int item = selected.load();
  RenderLock lock(*this);
  popup.show(tr(STR_KIIKO_SHELF), labels, count, 0, [this, actions, item](const int choice) {
    switch (actions[choice]) {
      case OPEN:
        openBook(item);
        break;
      case SORT:
        showSortMenu();
        break;
      case LIST:
        openListView();
        break;
      case REFRESH: {
        RenderLock lock(*this);
        rebuild();
        break;
      }
      default:
        confirmDelete(item);
        break;
    }
  });
  requestUpdate();
}

void KiikoShelfActivity::showSortMenu() {
  StrId labels[std::size(SORTS)];
  for (size_t i = 0; i < std::size(SORTS); ++i) labels[i] = SORTS[i].label;
  RenderLock lock(*this);
  popupNeedsBackdrop = true;
  popup.show(StrId::STR_KIIKO_SORT, labels, std::size(SORTS), sortIndex(), [this](const int choice) {
    RenderLock lock(*this);
    SETTINGS.kiikoShelfSort = static_cast<uint8_t>(choice);
    SETTINGS.saveToFile();
    loadedPage = -1;
    selected = 0;
  });
}

// The stock list keeps search and grouping by title or author.
void KiikoShelfActivity::openListView() {
  auto list = makeUniqueNoThrow<LibraryListActivity>(renderer, mappedInput);
  if (!list) {
    LOG_ERR("SHELF", "OOM: list view");
    return;
  }
  activityManager.replaceActivity(std::move(list));
}

void KiikoShelfActivity::confirmDelete(const int item) {
  Slot book;
  {
    RenderLock lock(*this);
    const bool ok = openIndex() && item < bookCount && readBook(item, book);
    if (reader) reader->index.close();
    if (!ok) return;
  }
  auto dialog = makeUniqueNoThrow<ConfirmationActivity>(renderer, mappedInput, tr(STR_DELETE_ITEM_CONFIRM), book.title);
  if (!dialog) {
    LOG_ERR("SHELF", "OOM: delete confirmation");
    return;
  }
  startActivityForResult(std::move(dialog), [this, path = book.path](const ActivityResult& result) {
    ignoreConfirmRelease = mappedInput.isPressed(MappedInputManager::Button::Confirm);
    ignoreBackRelease = mappedInput.isPressed(MappedInputManager::Button::Back);
    RenderLock lock(*this);
    painted = false;
    if (result.isCancelled) return;
    if (!removeBookFile(path)) LOG_ERR("SHELF", "cannot delete %s", path.c_str());
    RECENT_BOOKS.removeByPath(path);
    rebuild();
  });
}

void KiikoShelfActivity::loop() {
  if (popup.handleInput(mappedInput, [this] { requestUpdate(); })) return;
  if (ignoreConfirmRelease && mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    ignoreConfirmRelease = false;
    return;
  }
  if (ignoreBackRelease && mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    ignoreBackRelease = false;
    return;
  }

  if (kiiko::switchTab(mappedInput, kiiko::Tab::Shelf)) {
    lastSelected = selected.load();
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    lastSelected = selected.load();
    onGoHome();
    return;
  }
  if (mappedInput.wasLongPressed(MappedInputManager::Button::Confirm, HOLD_MS)) {
    showMenu();
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    if (bookCount > 0) {
      openBook(selected.load());
    } else {
      showMenu();
    }
    return;
  }

  // A press moves by one book, a hold turns whole pages.
  buttonNavigator.onPress({MappedInputManager::Button::Down},
                          [this] { select(ButtonNavigator::nextIndex(selected.load(), bookCount)); });
  buttonNavigator.onPress({MappedInputManager::Button::Up},
                          [this] { select(ButtonNavigator::previousIndex(selected.load(), bookCount)); });
  buttonNavigator.onContinuous({MappedInputManager::Button::Down}, [this] {
    select(ButtonNavigator::nextPageIndex(selected.load(), bookCount, PAGE_SIZE));
  });
  buttonNavigator.onContinuous({MappedInputManager::Button::Up}, [this] {
    select(ButtonNavigator::previousPageIndex(selected.load(), bookCount, PAGE_SIZE));
  });
}
