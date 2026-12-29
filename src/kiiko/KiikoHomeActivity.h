#pragma once

#include <array>
#include <atomic>
#include <string>

#include "KiikoUi.h"
#include "RecentBooksStore.h"
#include "activities/Activity.h"
#include "util/ButtonNavigator.h"

// Home: the book being read, the next recent books, and shortcuts to files and
// transfers, over the shared tab bar.
class KiikoHomeActivity final : public Activity {
 public:
  KiikoHomeActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, HomeMenuItem initialItem,
                    bool cleanInitialRefresh);

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool isHomeActivity() const override { return true; }

 private:
  static constexpr int RECENT_COLUMNS = 3;
  static constexpr int MAX_BOOKS = 1 + RECENT_COLUMNS;
  static constexpr int MAX_TILES = 3;

  struct Book {
    std::string path;
    std::string title;
    std::string author;
    std::string thumb;
    bool coverPending = false;
  };

  void loadBooks();
  void appendFromLibrary();
  int itemCount() const { return bookCount + tileCount; }
  Rect itemRect(int item) const;
  Rect heroCoverRect() const;
  void drawFocus(int item, bool on) const;
  void paintAll();
  void paintHero();
  void paintTiles() const;
  // Makes one missing cover. True when a cover changed on screen.
  bool advanceCovers();
  void select(int item);
  void activate(int item);

  kiiko::CoverPainter painter;
  ButtonNavigator buttonNavigator;
  std::array<Book, MAX_BOOKS> books;
  std::array<HomeMenuItem, MAX_TILES> tiles{};
  int bookCount = 0;
  int tileCount = 0;
  int progress = -1;
  bool heroIsOpened = false;  // false when the card shows a new arrival instead
  const HomeMenuItem initialItem;
  bool cleanRefresh;

  std::atomic<int> selected{0};
  int drawnSelection = 0;
  // Set by anything but our own selection moves; those only redraw the marks.
  std::atomic<bool> selectionOnly{false};
  bool painted = false;
};
