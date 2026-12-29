#pragma once

#include <LibraryIndexFile.h>

#include <array>
#include <atomic>
#include <memory>
#include <string>

#include "KiikoUi.h"
#include "activities/Activity.h"
#include "components/OptionPopup.h"
#include "util/ButtonNavigator.h"

// Shelf: every indexed book as a 3 x 3 page of covers. Holding Confirm opens a
// menu with sorting, search (the stock list view), refresh and delete.
class KiikoShelfActivity final : public Activity {
 public:
  KiikoShelfActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  static constexpr int COLUMNS = 3;
  static constexpr int ROWS = 3;
  static constexpr int PAGE_SIZE = COLUMNS * ROWS;

  struct Slot {
    std::string path;
    std::string title;
    std::string author;
    std::string thumb;
    bool coverPending = false;
  };
  // The index and one record together exceed the stack budget. The file is only
  // open while a page is read: covers and books need the card too.
  struct Reader {
    library::LibraryIndexFile index;
    library::ClixRecord record;
  };

  library::SortOrder sortOrder() const;
  bool openIndex();
  bool readBook(int item, Slot& out);
  void loadPage(int page);
  void rebuild();
  void clampSelection();

  Rect coverRect(int slot) const;
  int rowHeight() const;
  int infoTop() const;
  int pageCount() const { return (bookCount + PAGE_SIZE - 1) / PAGE_SIZE; }
  void paintAll(int item);
  void paintRails() const;
  void paintInfo(int item) const;
  bool advanceCovers();

  void select(int item);
  void openBook(int item);
  void showMenu();
  void showSortMenu();
  void openListView();
  void confirmDelete(int item);

  kiiko::CoverPainter painter;
  ButtonNavigator buttonNavigator;
  std::unique_ptr<Reader> reader;
  std::array<Slot, PAGE_SIZE> slots;
  int bookCount = 0;
  int loadedPage = -1;

  std::atomic<int> selected{0};
  int drawnSelection = 0;
  std::atomic<bool> selectionOnly{false};
  bool painted = false;
  bool ignoreConfirmRelease = false;
  bool ignoreBackRelease = false;
  bool popupNeedsBackdrop = false;
  OptionPopup popup;
};
