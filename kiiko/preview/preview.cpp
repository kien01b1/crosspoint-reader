// Runs the Kiiko screens on a simulated X4 (800x480 panel, buttons only) with a
// made-up library, and saves what the panel would show as BMP files.
#include <EpdFont.h>
#include <FontCacheManager.h>
#include <FontDecompressor.h>
#include <HalClock.h>
#include <HalDisplay.h>
#include <HalMemory.h>
#include <HalPowerManager.h>
#include <HalStorage.h>
#include <I18n.h>
#include <LibraryBuilder.h>
#include <LibraryIndexFile.h>
#include <builtinFonts/all.h>
#include <sys/stat.h>

#include <functional>
#include <map>
#include <vector>

#include "CrossPointSettings.h"
#include "RecentBooksStore.h"
#include "activities/Activity.h"
#include "activities/ActivityManager.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "kiiko/KiikoHomeActivity.h"
#include "kiiko/KiikoSettingsActivity.h"
#include "kiiko/KiikoShelfActivity.h"
#include "util/BookProgress.h"
#include "util/ButtonNavigator.h"

// ---- Made-up books ----
struct Sample {
  const char* title;
  const char* author;
  bool cover;
};
static std::vector<Sample> library_ = {
    {"Dế Mèn phiêu lưu ký", "Tô Hoài", true},
    {"Những người khốn khổ - Trọn bộ ba tập, bản dịch đầy đủ", "Victor Hugo", true},
    {"Số đỏ", "Vũ Trọng Phụng", false},
    {"Tắt đèn", "Ngô Tất Tố", true},
    {"Nhà giả kim", "Paulo Coelho", true},
    {"Truyện Kiều", "Nguyễn Du", false},
    {"Pride and Prejudice", "Jane Austen", true},
    {"Chiến tranh và hoà bình", "Lev Tolstoy", true},
    {"Nghìn lẻ một đêm: Tuyển tập truyện cổ Ba Tư và Ả Rập", "", false},
    {"Tuổi thơ dữ dội", "Phùng Quán", true},
    {"Cánh đồng bất tận", "Nguyễn Ngọc Tư", true},
};
static int recentCount = 5;
static std::string pathOf(size_t i) { return "/Books/" + std::to_string(i) + ".epub"; }

// ---- Card: memory files ----
static std::map<std::string, std::string> files;
class HalFile::Impl {
 public:
  std::string data;
  size_t pos = 0;
};
HalFile::HalFile() = default;
HalFile::~HalFile() = default;
HalFile::HalFile(HalFile&&) = default;
HalFile& HalFile::operator=(HalFile&&) = default;
bool HalFile::close() {
  impl.reset();
  return true;
}
bool HalFile::isOpen() const { return impl != nullptr; }
HalFile::operator bool() const { return isOpen(); }
size_t HalFile::size() { return impl ? impl->data.size() : 0; }
size_t HalFile::fileSize() { return size(); }
size_t HalFile::position() const { return impl->pos; }
int HalFile::available() const { return static_cast<int>(impl->data.size() - impl->pos); }
bool HalFile::seek(size_t p) {
  if (!impl || p > impl->data.size()) return false;
  impl->pos = p;
  return true;
}
bool HalFile::seekSet(size_t p) { return seek(p); }
bool HalFile::seekCur(int64_t d) { return seek(impl->pos + d); }
int HalFile::read(void* out, size_t n) {
  n = std::min(n, impl->data.size() - impl->pos);
  memcpy(out, impl->data.data() + impl->pos, n);
  impl->pos += n;
  return static_cast<int>(n);
}
int HalFile::read() {
  uint8_t c;
  return read(&c, 1) == 1 ? c : -1;
}
void HalFile::flush() {}
size_t HalFile::write(const uint8_t*, size_t) { return 0; }
size_t HalFile::write(uint8_t) { return 0; }
HalStorage HalStorage::instance;
HalStorage::HalStorage() = default;
bool HalStorage::exists(const char* path) { return files.count(path) > 0; }
bool HalStorage::openFileForRead(const char*, const std::string& path, HalFile& file) {
  const auto found = files.find(path);
  if (found == files.end()) return false;
  file.impl = std::make_unique<HalFile::Impl>();
  file.impl->data = found->second;
  return true;
}
bool HalStorage::openFileForRead(const char* m, const char* path, HalFile& file) {
  return openFileForRead(m, std::string(path), file);
}

std::string previewCachePath(const std::string& book) { return "/.crosspoint" + book + "_"; }
bool previewMakeThumb(const std::string& book, const int height) {
  const size_t id = std::stoul(book.substr(7));
  if (!library_[id].cover) return false;
  // A dithered 1-bit cover of 3:5 (some 2:3) with a plain title band.
  const int w = id % 3 ? height * 3 / 5 : height * 2 / 3;
  const int stride = (w + 31) / 32 * 4;
  std::string bmp(62 + stride * height, '\0');
  const auto put32 = [&](size_t at, uint32_t v) { memcpy(&bmp[at], &v, 4); };
  bmp[0] = 'B', bmp[1] = 'M';
  put32(2, bmp.size()), put32(10, 62), put32(14, 40), put32(18, w), put32(22, -height);
  bmp[26] = 1, bmp[28] = 1;
  put32(34, stride * height), put32(46, 2), put32(58, 0xffffff);
  static const int bayer[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < w; ++x) {
      int tone = (id * 5 + (id & 1 ? y : height - y) * 16 / height) % 17;
      if (y > height / 5 && y < height / 2 && x > w / 8 && x < w * 7 / 8) tone = 16;
      if (y > height / 4 && y < height / 4 + 6 && x > w / 5 && x < w * 4 / 5) tone = 0;
      if (tone > bayer[y & 3][x & 3]) bmp[62 + y * stride + x / 8] |= 0x80 >> (x & 7);
    }
  }
  files[previewCachePath(book) + std::to_string(height) + ".bmp"] = bmp;
  return true;
}

// ---- Library index ----
namespace library {
static bool indexed = true;
LibraryIndexFile::~LibraryIndexFile() = default;
bool LibraryIndexFile::open(const char*) {
  opened = indexed;
  head.bookCount = library_.size();
  head.metadataEnabled = SETTINGS.libraryUseMetadata != 0;
  return opened;
}
void LibraryIndexFile::close() { opened = false; }
uint16_t LibraryIndexFile::ordinalForRow(SortOrder, uint16_t row) { return row < library_.size() ? row : 0xFFFF; }
bool LibraryIndexFile::readRecord(uint16_t ordinal, ClixRecord& out) {
  out.fileSize = ordinal;
  return true;
}
bool LibraryIndexFile::readPath(const ClixRecord& r, std::string& out) {
  out = pathOf(r.fileSize);
  return true;
}
bool LibraryIndexFile::readTitle(const ClixRecord& r, std::string& out) {
  out = library_[r.fileSize].title;
  return true;
}
bool LibraryIndexFile::readName(const ClixRecord& r, std::string& out) { return readTitle(r, out); }
bool LibraryIndexFile::readAuthor(const ClixRecord& r, std::string& out) {
  out = library_[r.fileSize].author;
  return true;
}
const char* libraryIndexPath() { return "/index"; }
bool isLibraryIndexDirty() { return !indexed; }
bool buildLibraryIndex(const char*, BuildStats&, bool) { return indexed = true; }
}  // namespace library

// ---- Stores ----
bool RecentBooksStore::isMissing(const RecentBook&) { return false; }
bool RecentBooksStore::pruneMissing() { return false; }
void RecentBooksStore::addBook(const std::string& p, const std::string& t, const std::string& a, const std::string& c) {
  recentBooks.push_back({p, t, a, c});
}
bool RecentBooksStore::removeByPath(const std::string&) {
  recentBooks.clear();
  return true;
}
void RecentBooksStore::toJson(JsonDocument&) const {}
void CrossPointSettings::toJson(JsonDocument&) const {}
int loadBookProgress(const std::string&) { return 37; }
bool PersistableStoreBase::writeDocToFile(const char*, const JsonDocument&) { return true; }

// ---- Hardware ----
static uint8_t frame[100 * 480];
freeink::FreeInkDisplay::FreeInkDisplay(int8_t, int8_t, int8_t, int8_t, int8_t, int8_t) {}
HalDisplay::HalDisplay() : einkDisplay(0, 0, 0, 0, 0, 0) {}
HalDisplay::~HalDisplay() = default;
uint8_t* HalDisplay::getFrameBuffer() const { return frame; }
uint16_t HalDisplay::getDisplayWidth() const { return 800; }
uint16_t HalDisplay::getDisplayHeight() const { return 480; }
uint16_t HalDisplay::getDisplayWidthBytes() const { return 100; }
uint32_t HalDisplay::getBufferSize() const { return sizeof(frame); }
void HalDisplay::clearScreen(uint8_t c) const { memset(frame, c, sizeof(frame)); }
static int refreshes = 0;
void HalDisplay::displayBuffer(RefreshMode, bool) { ++refreshes; }
void HalDisplay::waitRefreshComplete() {}
bool HalDisplay::isInverted() const { return false; }

HalClock halClock;
bool HalClock::formatTime(char*, size_t, bool) const { return false; }  // the X4 has no clock chip
bool HalClock::localTime(struct tm&) const { return false; }
HalPowerManager powerManager;
uint16_t HalPowerManager::getBatteryPercentage() const { return 78; }

HalGPIO gpio;
static uint8_t down = 0xff, pressed = 0xff, released = 0xff;
static unsigned long held = 0;
bool HalGPIO::isPressed(uint8_t b) const { return b == down; }
bool HalGPIO::wasPressed(uint8_t b) const { return b == pressed; }
bool HalGPIO::wasReleased(uint8_t b) const { return b == released; }
unsigned long HalGPIO::getHeldTime() const { return held; }
void HalGPIO::update() {}
bool HalGPIO::hasTouch() const { return false; }
bool HalGPIO::hasHomeKey() const { return false; }
bool HalGPIO::hasEdgeSideButtons() const { return false; }
bool HalGPIO::isXteinkDevice() const { return true; }

bool HalGPIO::wasAnyPressed() const { return pressed != 0xff; }
bool HalGPIO::wasAnyReleased() const { return released != 0xff; }
bool HalGPIO::isUsbConnected() const { return false; }
unsigned long HalGPIO::getPowerButtonHeldTime() const { return 0; }
bool HalGPIO::wasHomeKeyTapped() const { return false; }
bool HalGPIO::wasHomeKeyPressed() const { return false; }
bool HalGPIO::wasHomeKeyLongPressed() const { return false; }
bool HalGPIO::wasTouchTap(float&, float&) const { return false; }
bool HalGPIO::wasTouchDown(float&, float&) const { return false; }
bool HalGPIO::wasTouchReleased() const { return false; }
bool HalGPIO::wasTouchLongPress(float&, float&) const { return false; }
bool HalGPIO::isTouchHeldAt(float&, float&) const { return false; }
bool HalGPIO::isTouchTapCandidate(float&, float&, unsigned long&) const { return false; }
bool HalGPIO::wasSwipe(float&, float&, float&, float&) const { return false; }

HalMemory::HeapStats HalMemory::getPsramHeap() { return {}; }  // the X4 has no PSRAM
void HalMemory::PsramDeleter::operator()(uint8_t*) const {}
HalMemory::PsramBuffer HalMemory::allocatePsram(size_t) { return {}; }
extern "C" void* fiFontMalloc(size_t n) { return malloc(n); }
extern "C" void* fiFontRealloc(void* p, size_t n) { return realloc(p, n); }
extern "C" void fiFontFree(void* p) { free(p); }

HalDisplay display;
GfxRenderer renderer(display);
MappedInputManager input(gpio, renderer);

// ---- Activity manager: one screen at a time plus a stack ----
static std::unique_ptr<Activity> screen, next;
static std::vector<std::unique_ptr<Activity>> below;
static bool wantsRender = false;
ActivityManager activityManager(renderer, input);
ActivityManager::ActivityManager(GfxRenderer& r, MappedInputManager& m) : renderer(r), mappedInput(m) {}
ActivityManager::~ActivityManager() = default;
void ActivityManager::renderTaskLoop() { abort(); }
void ActivityManager::requestUpdate(bool) { wantsRender = true; }
void ActivityManager::replaceActivity(std::unique_ptr<Activity>&& a) { next = std::move(a); }
void ActivityManager::pushActivity(std::unique_ptr<Activity>&& a) { printf("  opens %s\n", typeid(*a).name()); }
void ActivityManager::goHome(HomeMenuItem item, bool) {
  replaceActivity(std::make_unique<KiikoHomeActivity>(renderer, input, item, false));
}
void ActivityManager::goToLibrary() { replaceActivity(std::make_unique<KiikoShelfActivity>(renderer, input)); }
void ActivityManager::goToSettings(SettingsSection s) {
  replaceActivity(std::make_unique<KiikoSettingsActivity>(renderer, input, s));
}
void ActivityManager::goToReader(std::string path, bool) { printf("  opens book %s\n", path.c_str()); }
void ActivityManager::goToFileBrowser(std::string) { puts("  opens files"); }
void ActivityManager::goToFileTransfer() { puts("  opens transfer"); }
void ActivityManager::goToPlugins() { puts("  opens plugins"); }
void ActivityManager::goToBrowser() { puts("  opens OPDS"); }
RenderLock::RenderLock(Mode) {}
RenderLock::RenderLock(Activity&) {}
RenderLock::~RenderLock() = default;

static void settle() {
  for (int guard = 0; guard < 100 && (next || wantsRender); ++guard) {
    if (next) {
      screen = std::move(next);
      wantsRender = false;
      screen->onEnter();
    }
    if (wantsRender) {
      wantsRender = false;
      screen->render(RenderLock());
    }
  }
}
static void press(uint8_t button, unsigned long ms = 50) {
  down = pressed = button;
  held = 0;
  screen->loop();
  pressed = 0xff;
  held = ms;
  if (!next) screen->loop();
  settle();
  down = 0xff;
  released = button;
  input.update();
  if (!input.consumeSuppressedRelease()) screen->loop();  // as the main loop does
  released = 0xff;
  settle();
}

static std::string outDir;
static void save(const char* name) {
  // Portrait: x runs up the panel's rows, y along its columns.
  constexpr int W = 480, H = 800, STRIDE = W * 3;
  std::string bmp(54 + STRIDE * H, '\0');
  const auto put32 = [&](size_t at, uint32_t v) { memcpy(&bmp[at], &v, 4); };
  bmp[0] = 'B', bmp[1] = 'M';
  put32(2, bmp.size()), put32(10, 54), put32(14, 40), put32(18, W), put32(22, H);
  bmp[26] = 1, bmp[28] = 24;
  for (int y = 0; y < H; ++y) {
    for (int x = 0; x < W; ++x) {
      const bool white = frame[(479 - x) * 100 + y / 8] & (0x80 >> (y & 7));
      memset(&bmp[54 + (H - 1 - y) * STRIDE + x * 3], white ? 0xff : 0, 3);
    }
  }
  const std::string path = outDir + "/" + name + ".bmp";
  FILE* f = fopen(path.c_str(), "wb");
  fwrite(bmp.data(), 1, bmp.size(), f);
  fclose(f);
  printf("%s (%d refreshes)\n", name, refreshes);
  refreshes = 0;
}

// Moving the selection only redraws marks. The result must match a full paint.
static bool check(const char* what, const bool expectMove = true) {
  static uint8_t partial[sizeof(frame)];
  memcpy(partial, frame, sizeof(frame));
  screen->requestUpdate();
  settle();
  // The selection has to have moved since the last check, or this proves nothing.
  static uint8_t before[sizeof(frame)];
  const bool moved = !expectMove || memcmp(before, frame, sizeof(frame)) != 0;
  memcpy(before, frame, sizeof(frame));
  const bool same = moved && memcmp(partial, frame, sizeof(frame)) == 0;
  printf("%s %s: selection move vs full paint\n", same ? "ok  " : "FAIL", what);
  return same;
}

EpdFont small_(&ubuntu_8_regular), ui10r(&ubuntu_10_regular), ui10b(&ubuntu_10_bold), ui12r(&ubuntu_12_regular),
    ui12b(&ubuntu_12_bold);

int main(int argc, char** argv) {
  outDir = argc > 1 ? argv[1] : ".";
  const bool english = argc > 2 && !strcmp(argv[2], "en");
  ButtonNavigator::setMappedInputManager(input);
  renderer.begin();
  FontDecompressor decompressor;
  decompressor.init();
  FontCacheManager cache(renderer.getFontMap(), renderer.getSdCardFonts(), renderer.getTtfFonts());
  cache.setFontDecompressor(&decompressor);
  renderer.setFontCacheManager(&cache);
  renderer.insertFont(SMALL_FONT_ID, EpdFontFamily(8, &small_));
  renderer.insertFont(UI_10_FONT_ID, EpdFontFamily(10, &ui10r, &ui10b));
  renderer.insertFont(UI_12_FONT_ID, EpdFontFamily(12, &ui12r, &ui12b));
  I18N.setLanguage(I18n::languageFromCode(english ? "EN" : "VI"));
  UITheme::getInstance().reload();
  bool ok = kiiko::active();

  for (int i = 0; i < recentCount; ++i) {
    RECENT_BOOKS.addBook(pathOf(i), library_[i].title, library_[i].author, "");
  }
  activityManager.goHome();
  settle();
  save("home");
  for (int i = 0; i < 6; ++i) {
    press(HalGPIO::BTN_DOWN);
    ok &= check("home");
    if (i == 1) save("home-cover-selected");
    if (i == 3) save("home-tile-selected");
  }

  press(HalGPIO::BTN_RIGHT);
  save("shelf");
  for (int i = 0; i < 9; ++i) {
    press(HalGPIO::BTN_DOWN);
    if (i == 1) save("shelf-third");
    ok &= check("shelf");
  }
  save("shelf-page-2");
  press(HalGPIO::BTN_CONFIRM);
  press(HalGPIO::BTN_CONFIRM, 900);
  save("shelf-menu");
  press(HalGPIO::BTN_DOWN);
  press(HalGPIO::BTN_CONFIRM);
  save("shelf-sort");
  press(HalGPIO::BTN_BACK);
  ok &= check("shelf after menu", false);

  press(HalGPIO::BTN_RIGHT);
  save("settings");
  for (int i = 0; i < 6; ++i) {
    press(HalGPIO::BTN_DOWN);
    ok &= check("settings");
  }
  press(HalGPIO::BTN_CONFIRM);

  library_.clear();
  RECENT_BOOKS.removeByPath("");
  press(HalGPIO::BTN_RIGHT);
  save("home-empty");
  press(HalGPIO::BTN_RIGHT);
  save("shelf-empty");
  fflush(stdout);
  _Exit(ok ? 0 : 1);  // skip the hardware destructors
}
