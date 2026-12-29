#include "KiikoSettingsActivity.h"

#include <FreeInkUIIcon.h>
#include <GfxRenderer.h>
#include <HalDisplay.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include <string>

#include "MappedInputManager.h"
#include "activities/settings/SettingsActivity.h"
#include "components/UITheme.h"
#include "components/UiAppHelpers.h"
#include "fontIds.h"

namespace {
constexpr int CARD_GAP = 8;
constexpr int CARD_PADDING = 18;
constexpr int ICON_SIZE = 32;

struct Card {
  const freeink::Icon* icon;
  StrId summary[3];
};
// Indexed by SettingsSection.
const Card CARDS[SETTINGS_SECTION_COUNT] = {
    {&icon_settings_32, {StrId::STR_LANGUAGE, StrId::STR_SD_FIRMWARE_UPDATE, StrId::STR_ABOUT}},
    {&icon_smartphone_32, {StrId::STR_SLEEP_SCREEN, StrId::STR_REFRESH_FREQ, StrId::STR_UI_THEME}},
    {&icon_book_open_32, {StrId::STR_TEXT_SETTINGS, StrId::STR_MANAGE_FONTS, StrId::STR_CUSTOMISE_STATUS_BAR}},
    {&icon_pointer_32, {StrId::STR_POWER_BUTTON, StrId::STR_FRONT_BUTTONS, StrId::STR_SIDE_BUTTONS}},
    {&icon_library_32, {StrId::STR_LIBRARY_USE_METADATA, StrId::STR_LIBRARY_REBUILD, StrId::STR_NONE_OPT}},
    {&icon_wifi_32, {StrId::STR_WIFI_NETWORKS, StrId::STR_BT_PAGE_TURNER, StrId::STR_OPDS_SERVERS}},
};

// The section left last, so a tab round trip returns to it.
int lastSelected = 0;
}  // namespace

KiikoSettingsActivity::KiikoSettingsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                             const SettingsSection openSection)
    : Activity("SettingsList", renderer, mappedInput), pendingSection(openSection) {}

void KiikoSettingsActivity::onEnter() {
  Activity::onEnter();
  selected = lastSelected;
  requestUpdate();
}

Rect KiikoSettingsActivity::cardRect(const int index) const {
  const int top = kiiko::contentTop();
  const int step = (kiiko::contentBottom(renderer) - 4 - top) / CARD_COUNT;
  return Rect{kiiko::SIDE_MARGIN, top + step * index, renderer.getScreenWidth() - 2 * kiiko::SIDE_MARGIN,
              step - CARD_GAP};
}

void KiikoSettingsActivity::paintCard(const int index) const {
  const Rect card = cardRect(index);
  const Card& info = CARDS[index];
  const int iconY = card.y + (card.height - ICON_SIZE) / 2;
  freeink::ui::GfxRendererTarget target = makeUiTarget(renderer);
  target.bitmap(freeink::ui::Rect{static_cast<int16_t>(card.x + CARD_PADDING), static_cast<int16_t>(iconY), ICON_SIZE,
                                  ICON_SIZE},
                freeink::ui::bitmapFromIcon(*info.icon), freeink::ui::BitmapMode::Center,
                freeink::ui::Paint::solid(freeink::ui::Color::Black));

  const int x = card.x + CARD_PADDING + ICON_SIZE + 18;
  const int width = card.x + card.width - 44 - x;
  const int titleHeight = renderer.getLineHeight(UI_12_FONT_ID);
  const int summaryHeight = renderer.getLineHeight(SMALL_FONT_ID);
  const int y = card.y + (card.height - titleHeight - summaryHeight - 2) / 2;
  const auto title =
      renderer.truncatedText(UI_12_FONT_ID, I18N.get(SETTINGS_SECTION_TITLES[index]), width, EpdFontFamily::BOLD);
  renderer.drawText(UI_12_FONT_ID, x, y, title.c_str(), true, EpdFontFamily::BOLD);

  std::string summary;
  summary.reserve(160);
  for (const StrId id : info.summary) {
    if (id == StrId::STR_NONE_OPT) continue;
    if (!summary.empty()) summary += ", ";
    summary += I18N.get(id);
  }
  summary = renderer.truncatedText(SMALL_FONT_ID, summary.c_str(), width);
  renderer.drawText(SMALL_FONT_ID, x, y + titleHeight + 2, summary.c_str());

  // Chevron
  const int tip = card.x + card.width - CARD_PADDING;
  const int middle = card.y + card.height / 2;
  renderer.drawLine(tip - 8, middle - 8, tip, middle, 2, true);
  renderer.drawLine(tip - 8, middle + 8, tip, middle, 2, true);
}

void KiikoSettingsActivity::render(RenderLock&&) {
  const bool marksOnly = selectionOnly.exchange(false);
  const int target = selected.load();
  if (painted && marksOnly) {
    if (target == drawnSelection) return;
    kiiko::drawCardFocus(renderer, cardRect(drawnSelection), false);
  } else {
    renderer.clearScreen();
    kiiko::drawTitle(renderer, tr(STR_SETTINGS_TITLE), CROSSPOINT_VERSION);
    for (int i = 0; i < CARD_COUNT; ++i) {
      kiiko::drawCardFocus(renderer, cardRect(i), false);
      paintCard(i);
    }
    kiiko::drawFooter(renderer, mappedInput, kiiko::Tab::Settings, tr(STR_BACK), tr(STR_OPEN));
    painted = true;
  }
  kiiko::drawCardFocus(renderer, cardRect(target), true);
  drawnSelection = target;
  renderer.displayBuffer(HalDisplay::FAST_REFRESH);
}

void KiikoSettingsActivity::select(const int index) {
  selected = index;
  selectionOnly = true;
  requestUpdate();
}

void KiikoSettingsActivity::openSection(const int index) {
  selected = index;
  auto section = makeUniqueNoThrow<SettingsActivity>(renderer, mappedInput, static_cast<SettingsSection>(index));
  if (!section) {
    LOG_ERR("SETTINGS", "OOM: SettingsActivity");
    return;
  }
  startActivityForResult(std::move(section), [this](const ActivityResult&) {
    painted = false;
    // Another theme was chosen: its own Settings screen takes over.
    if (!kiiko::active()) activityManager.goToSettings();
  });
}

void KiikoSettingsActivity::loop() {
  if (pendingSection != SettingsSection::End) {
    const int index = static_cast<int>(pendingSection);
    pendingSection = SettingsSection::End;
    openSection(index);
    return;
  }
  lastSelected = selected.load();
  if (kiiko::switchTab(mappedInput, kiiko::Tab::Settings)) return;
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    onGoHome();
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    openSection(selected.load());
    return;
  }
  buttonNavigator.onPressAndContinuous({MappedInputManager::Button::Down},
                                       [this] { select(ButtonNavigator::nextIndex(selected.load(), CARD_COUNT)); });
  buttonNavigator.onPressAndContinuous(
      {MappedInputManager::Button::Up},
      [this] { select(ButtonNavigator::previousIndex(selected.load(), CARD_COUNT)); });
}
