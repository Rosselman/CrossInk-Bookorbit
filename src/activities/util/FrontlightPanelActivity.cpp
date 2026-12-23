#include "FrontlightPanelActivity.h"

#include <CrossInkHalFrontlight.h>
#include <FsHelpers.h>
#include <GfxRenderer.h>
#include <HalClock.h>
#include <HalGPIO.h>
#include <HalPowerManager.h>
#include <I18n.h>
#include <Memory.h>

#include <algorithm>
#include <cstdio>

#include "CrossPointSettings.h"
#include "FilenameFontSystem.h"
#include "MappedInputManager.h"
#include "activities/ActivityManager.h"
#include "activities/RenderLock.h"
#include "activities/home/BookActions.h"
#include "activities/settings/SettingsActivity.h"
#include "components/DrawerHandle.h"
#include "components/HeaderDate.h"
#include "components/ReaderBookSummary.h"
#include "components/TouchHeaderBackButton.h"
#include "components/UITheme.h"
#include "components/UIThemeTokens.h"
#include "components/UiAppHelpers.h"
#include "components/icons/frontlightHeaderIcons.h"
#include "components/icons/listIcons.h"
#include "components/icons/readingStatsIcons.h"
#include "components/icons/tablerIcons.h"
#include "components/icons/touchscreenStateIcons.h"
#include "components/themes/OrbitTheme.h"
#include "util/ReaderBookProgress.h"

namespace fui = freeink::ui;

namespace {
constexpr fui::ActionId ACTION_BRIGHTNESS = 1;
constexpr fui::ActionId ACTION_WARMTH = 2;
constexpr fui::ActionId ACTION_TOGGLE = 3;
constexpr fui::ActionId ACTION_BRIGHTNESS_STEP = 4;
constexpr fui::ActionId ACTION_WARMTH_STEP = 5;
constexpr fui::ActionId ACTION_QUICK = 6;
constexpr fui::ActionId ACTION_DISMISS = 7;
constexpr int BRIGHTNESS_STEP = 5;
constexpr int FINE_STEP = 1;
constexpr int HEADER_ICON_SIZE = 24;
constexpr int HEADER_BUTTON_WIDTH = 64;
constexpr int HEADER_CONTENT_BOTTOM_GAP = 8;
constexpr int ACTION_BAR_HEIGHT = 58;
constexpr int ORBIT_SIDE_PAD = 14;
constexpr int ORBIT_HOME_PILL_W = 44;
constexpr int ORBIT_HOME_PILL_H = 34;
constexpr int ORBIT_BULB_PILL_W = 56;
constexpr int ORBIT_BULB_PILL_H = 32;
constexpr int ORBIT_STEP_PILL_W = 38;
constexpr int ORBIT_STEP_PILL_H = 34;
constexpr int ORBIT_ACTION_CARD_H = 46;
constexpr int ORBIT_SUMMARY_BAR_GAP = 12;
constexpr int ORBIT_SUMMARY_BAR_H = 10;

void drawOrbitSummaryProgressRow(const GfxRenderer& renderer, const int rowX, const int rowY, const int availW,
                                 const int textFontId, const int textLineH, const char* text, const int progressPct) {
  const int rowH = std::max(textLineH, ORBIT_SUMMARY_BAR_H);
  const int rowRight = rowX + availW;
  const int minBarW = (renderer.getScreenWidth() > renderer.getScreenHeight()) ? 160 : 112;
  const int maxTextW = std::max(60, availW - ORBIT_SUMMARY_BAR_GAP - minBarW);
  const int rawTextW = renderer.getTextWidth(textFontId, text);
  OrbitTheme::drawFittedText(renderer, textFontId, rowX, rowY + (rowH - textLineH) / 2, text, maxTextW, false, true);
  const int drawnTextW = std::min(rawTextW, maxTextW);
  const int barX = rowX + drawnTextW + ORBIT_SUMMARY_BAR_GAP;
  const int barW = std::min(std::max(minBarW, rowRight - barX), std::max(0, rowRight - barX));
  if (barW > 2) {
    OrbitTheme::drawProgressBar(renderer, barX, rowY + (rowH - ORBIT_SUMMARY_BAR_H) / 2, barW, ORBIT_SUMMARY_BAR_H,
                                static_cast<float>(progressPct) / 100.0f, true);
  }
}

fui::Rect toFuiRect(const Rect& rect) {
  return fui::Rect{static_cast<int16_t>(rect.x), static_cast<int16_t>(rect.y), static_cast<int16_t>(rect.width),
                   static_cast<int16_t>(rect.height)};
}

OrbitTheme::StatusClusterSpec buildOrbitStatusSpec() {
  OrbitTheme::StatusClusterSpec status;
  status.showBatteryIcon = true;
  status.showBatteryPercent = true;
  status.batteryPercent = static_cast<uint8_t>(std::min<uint16_t>(powerManager.getBatteryPercentage(), 100));
  status.batteryCharging = gpio.isUsbConnected();
  status.showClock = halClock.canDisplayTime();
  status.utcOffsetQ = SETTINGS.clockUtcOffsetQ;
  status.use12Hour = SETTINGS.clockFormat == 1;
  return status;
}

uint8_t percentFromPermille(const int16_t permille) {
  int value = (static_cast<int>(permille) * 100 + 500) / 1000;
  if (value < 0) value = 0;
  if (value > 100) value = 100;
  return static_cast<uint8_t>(value);
}

fui::SheetProps frontlightSheetProps() {
  fui::SheetProps sheet;
  sheet.anchor = fui::SheetEdge::Top;
  sheet.dismissAction = ACTION_DISMISS;
  sheet.radius = 0;
  return sheet;
}
}  // namespace

FrontlightPanelActivity::FrontlightPanelActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                                 FrontlightPanelContext context)
    : Activity("FrontlightPanel", renderer, mappedInput),
      context(std::move(context)),
      drawerState(this->context.drawerState),
      uiTarget(makeUiTarget(renderer)),
      app(uiTarget, uiTarget.deviceContext()) {}

void FrontlightPanelActivity::onEnter() {
  Activity::onEnter();
  if (context.activeReaderBook) {
    RenderLock lock(*this);
    filenameFontSystem.ensureLoaded(renderer);
  }

  // The HAL is the live source of truth; SETTINGS only mirrors it for boot.
  brightness = Frontlight.brightness();
  warmth = Frontlight.warmth();
  observedLightOn = Frontlight.isOn();
  initialInversion = SETTINGS.screenInverted;
  initialTouchscreenDisabled = SETTINGS.disableReaderTouchscreen;
  mappedInput.setReaderTouchscreenOverride(true);
  // Picco also locks touch outside readers. Keep this recovery panel usable,
  // preserving an outer recovery session when the drawer is nested.
  previousTouchscreenRecoveryOverride = mappedInput.isTouchscreenRecoveryOverrideEnabled();
  mappedInput.setTouchscreenRecoveryOverride(true);

  uiReady = false;
  applySharedUiTheme(app, uiTarget);
  app.on(ACTION_BRIGHTNESS, &FrontlightPanelActivity::onBrightnessEvent, this);
  app.on(ACTION_WARMTH, &FrontlightPanelActivity::onWarmthEvent, this);
  app.on(ACTION_TOGGLE, &FrontlightPanelActivity::onToggleEvent, this);
  app.on(ACTION_BRIGHTNESS_STEP, &FrontlightPanelActivity::onBrightnessStepEvent, this);
  app.on(ACTION_WARMTH_STEP, &FrontlightPanelActivity::onWarmthStepEvent, this);
  app.on(ACTION_QUICK, &FrontlightPanelActivity::onQuickActionEvent, this);
  app.on(ACTION_DISMISS, &FrontlightPanelActivity::onDismissEvent, this);
  app.setScreen(&FrontlightPanelActivity::panelScreen, this);
  prepareReaderDetailsLayout();
  requestUpdate();
}

void FrontlightPanelActivity::onExit() {
  // Debounced persistence: one SPIFFS write on close, never per slider tick.
  const bool inversionChanged = initialInversion != static_cast<bool>(SETTINGS.screenInverted);
  const bool touchscreenChanged = initialTouchscreenDisabled != static_cast<bool>(SETTINGS.disableReaderTouchscreen);
  const bool frontlightChanged = !context.showReaderDetails &&
                                 (SETTINGS.frontlightBrightness != brightness || SETTINGS.frontlightWarmth != warmth ||
                                  SETTINGS.frontlightOn != (Frontlight.isOn() ? 1 : 0));
  if (frontlightChanged || inversionChanged || touchscreenChanged) {
    if (!context.showReaderDetails) {
      SETTINGS.frontlightBrightness = brightness;
      SETTINGS.frontlightWarmth = warmth;
      SETTINGS.frontlightOn = Frontlight.isOn() ? 1 : 0;
    }
    // The drawer can be opened over a dictionary or another reader child.
    // Find the owning reader so its per-book values stay out of the global file.
    activityManager.persistGlobalSettings();
  }
  mappedInput.setReaderTouchscreenOverride(false);
  mappedInput.setTouchscreenRecoveryOverride(previousTouchscreenRecoveryOverride);
  Activity::onExit();
}

void FrontlightPanelActivity::onExternalFrontlightChange() {
  brightness = Frontlight.brightness();
  warmth = Frontlight.warmth();
  observedLightOn = Frontlight.isOn();
  requestUpdate();
}

void FrontlightPanelActivity::onBrightnessEvent(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<FrontlightPanelActivity*>(user);
  if (event.dragPermille < 0) return;
  self->brightness = percentFromPermille(event.dragPermille);
  Frontlight.setBrightness(self->brightness);
  // Adjusting brightness while off is an obvious "I want light" intent.
  Frontlight.setOn(true);
  self->observedLightOn = true;
}

void FrontlightPanelActivity::onWarmthEvent(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<FrontlightPanelActivity*>(user);
  if (event.dragPermille < 0) return;
  self->warmth = percentFromPermille(event.dragPermille);
  Frontlight.setWarmth(self->warmth);
}

void FrontlightPanelActivity::onBrightnessStepEvent(const fui::ActionEvent& event, void* user) {
  static_cast<FrontlightPanelActivity*>(user)->adjustBrightness(event.value * FINE_STEP);
}

void FrontlightPanelActivity::onWarmthStepEvent(const fui::ActionEvent& event, void* user) {
  static_cast<FrontlightPanelActivity*>(user)->adjustWarmth(event.value * FINE_STEP);
}

void FrontlightPanelActivity::onToggleEvent(const fui::ActionEvent&, void* user) {
  static_cast<FrontlightPanelActivity*>(user)->toggleLight();
}

void FrontlightPanelActivity::onQuickActionEvent(const fui::ActionEvent& event, void* user) {
  static_cast<FrontlightPanelActivity*>(user)->activateQuickAction(event.value);
}

void FrontlightPanelActivity::onDismissEvent(const fui::ActionEvent&, void* user) {
  static_cast<FrontlightPanelActivity*>(user)->close();
}

void FrontlightPanelActivity::adjustBrightness(const int delta) {
  int next = static_cast<int>(brightness) + delta;
  if (next < 0) next = 0;
  if (next > 100) next = 100;
  if (next == brightness) return;
  brightness = static_cast<uint8_t>(next);
  Frontlight.setBrightness(brightness);
  Frontlight.setOn(true);
  observedLightOn = true;
  requestUpdate();
}

void FrontlightPanelActivity::adjustWarmth(const int delta) {
  int next = static_cast<int>(warmth) + delta;
  if (next < 0) next = 0;
  if (next > 100) next = 100;
  if (next == warmth) return;
  warmth = static_cast<uint8_t>(next);
  Frontlight.setWarmth(warmth);
  requestUpdate();
}

void FrontlightPanelActivity::toggleLight() {
  Frontlight.setOn(!Frontlight.isOn());
  observedLightOn = Frontlight.isOn();
  requestUpdate();
}

void FrontlightPanelActivity::toggleReaderTouchscreen() {
  SETTINGS.disableReaderTouchscreen = SETTINGS.disableReaderTouchscreen ? 0 : 1;
  BookActions::showTouchscreenToast(renderer, activityManager.isReaderActivity(),
                                    BookActions::TouchscreenToggleSource::FrontlightDrawer);
  requestUpdate();
}

void FrontlightPanelActivity::close() {
  FrontlightPanelResult result;
  result.state = drawerState;
  result.activeEpub = context.activeEpub;
  result.ttfRenderingChanged = ttfRenderingChanged;
  result.bookPath = context.bookPath;
  setResult(ActivityResult(std::move(result)));
  finish();
}

void FrontlightPanelActivity::openReadingStats() {
  if (!context.showReadingStatsAction || !SETTINGS.shouldTrackReadingStats()) return;
  if (!context.readingStatsActivity && context.sourceActivity) {
    context.readingStatsActivity = context.sourceActivity->createFrontlightReadingStatsActivity();
  }
  if (!context.readingStatsActivity) return;
  startActivityForResult(std::move(context.readingStatsActivity), [this](const ActivityResult&) { close(); });
}

void FrontlightPanelActivity::openGlobalSettings() {
  // A drawer over Settings must not end the outer screen's edit session.
  const bool startedGlobalEdit = activityManager.beginGlobalSettingsEdit();
  auto settings = makeUniqueNoThrow<SettingsActivity>(renderer, mappedInput, true, true);
  if (!settings) {
    LOG_ERR("LIGHT", "OOM opening Settings from frontlight panel");
    if (startedGlobalEdit) activityManager.endGlobalSettingsEdit();
    return;
  }
  startActivityForResult(std::move(settings), [this, startedGlobalEdit](const ActivityResult& result) {
    if (const auto* options = std::get_if<TtfRenderOptionsResult>(&result.data)) {
      ttfRenderingChanged = ttfRenderingChanged || options->activeFamilyChanged;
    }
    if (startedGlobalEdit) activityManager.endGlobalSettingsEdit();
    close();
  });
}

void FrontlightPanelActivity::openSyncDialog() {
  // BookOrbit is this fork's sync provider; upstream's KOReader entry keeps its
  // guard so the list follows the CROSSINK_APP_CAP_KOREADER_SYNC build switch
  // (preprocessor-only: the macro is not defined on every environment).
#if CROSSINK_APP_CAP_KOREADER_SYNC
  static constexpr std::array<StrId, 4> OPTIONS = {StrId::STR_BOOKORBIT_SYNC, StrId::STR_SYNC_BOOK,
                                                   StrId::STR_NEARBY_POSITION_SYNC, StrId::STR_SEND_NEARBY_BOOK};
  static constexpr std::array<FrontlightPanelAction, 4> ACTIONS = {
      FrontlightPanelAction::BookOrbitSync, FrontlightPanelAction::SyncProgress,
      FrontlightPanelAction::NearbyPositionSync, FrontlightPanelAction::SendNearbyBook};
#else
  static constexpr std::array<StrId, 3> OPTIONS = {StrId::STR_BOOKORBIT_SYNC, StrId::STR_NEARBY_POSITION_SYNC,
                                                   StrId::STR_SEND_NEARBY_BOOK};
  static constexpr std::array<FrontlightPanelAction, 3> ACTIONS = {FrontlightPanelAction::BookOrbitSync,
                                                                   FrontlightPanelAction::NearbyPositionSync,
                                                                   FrontlightPanelAction::SendNearbyBook};
#endif
  drawerState.syncDialogOpen = true;
  // Upstream keeps every row visible and greys out what the context cannot serve;
  // the fork's row set differs (BookOrbit first, KOReader behind its build switch),
  // so the flags are derived from ACTIONS instead of hard-coded by index. Book-bound
  // actions need a book path (the reader passes its own, the other screens the
  // highlighted book's); the KOReader and Nearby position syncs additionally need
  // that book to be an EPUB.
  const bool hasBook = !context.bookPath.empty();
  const bool canSyncBookProgress = FsHelpers::hasEpubExtension(context.bookPath);
  std::vector<bool> disabled;
  disabled.reserve(ACTIONS.size());
  for (const FrontlightPanelAction action : ACTIONS) {
    const bool needsEpub =
        action == FrontlightPanelAction::SyncProgress || action == FrontlightPanelAction::NearbyPositionSync;
    disabled.push_back(needsEpub ? !canSyncBookProgress : !hasBook);
  }
  optionPopup.show(StrId::STR_SYNC_AND_TRANSFER, OPTIONS.data(), OPTIONS.size(), 0, [this](const int index) {
    drawerState.syncDialogOpen = false;
    FrontlightPanelResult panelResult;
    panelResult.state = drawerState;
    panelResult.activeEpub = context.activeEpub;
    panelResult.bookPath = context.bookPath;
    if (index >= 0 && index < static_cast<int>(ACTIONS.size())) panelResult.action = ACTIONS[index];
    setResult(ActivityResult(std::move(panelResult)));
    finish();
  });
  optionPopup.setDisabledOptions(std::move(disabled));
  optionPopup.setCancelCallback([this] { closeSyncDialog(); });
  requestUpdate();
}

void FrontlightPanelActivity::closeSyncDialog() {
  drawerState.syncDialogOpen = false;
  close();
}

void FrontlightPanelActivity::activateQuickAction(const int index) {
  if (index < 0 || index >= 5) return;
  if (index == 0 && !context.showReadingStatsAction) return;
  drawerState.selectedAction = static_cast<int8_t>(index);
  switch (index) {
    case 0:
      openReadingStats();
      return;
    case 1:
      openSyncDialog();
      return;
    case 2:
      SETTINGS.screenInverted = SETTINGS.screenInverted ? 0 : 1;
      display.setInverted(SETTINGS.screenInverted != 0);
      requestUpdate();
      return;
    case 3:
      openGlobalSettings();
      return;
    case 4:
      toggleReaderTouchscreen();
      return;
  }
}

bool FrontlightPanelActivity::handleHomeGesture() {
  if (context.activeReaderBook) {
    activityManager.goHome();
    return true;
  }
  close();
  return true;
}

void FrontlightPanelActivity::loop() {
  if (optionPopup.handleInput(mappedInput, [this] { requestUpdate(); })) return;

  // A power-button shortcut can change the light globally while this panel is
  // open. Keep the panel's state and eventual persistence in sync.
  if (!context.showReaderDetails && observedLightOn != Frontlight.isOn()) {
    observedLightOn = Frontlight.isOn();
    requestUpdate();
  }

  const Rect homeButton = homeButtonRect();
  if (context.activeReaderBook &&
      mappedInput.wasTapInRect(homeButton.x, homeButton.y, homeButton.width, homeButton.height)) {
    activityManager.goHome();
    return;
  }

  if (DrawerHandle::wasDismissSwipe(mappedInput, drawerHandleRect, fui::SheetEdge::Top)) {
    close();
    return;
  }

  fui::InputSnapshot snap{};
  if (uiReady) {
    snap = touchSnapshotFrom(mappedInput);
    if (snap.touchPressed || snap.touchHeld || snap.touchReleased) {
      const auto event = app.route(snap);
      if (app.invalidated()) requestUpdate();
      if (event) {
        if (event.dragPermille >= 0) draggingSlider = true;
        return;
      }
    }
    if (draggingSlider) {
      // Drag ended (possibly off the slider): swallow the release's swipe so
      // it can't double as the left-edge back gesture and close the panel.
      if (!snap.touchHeld) draggingSlider = false;
      return;
    }
  }

  if (OrbitTheme::isActive()) {
    MappedInputManager::SwipeDir dir = MappedInputManager::SwipeDir::None;
    int sx = 0;
    int sy = 0;
    int ex = 0;
    int ey = 0;
    if (mappedInput.wasSwipeWithPoints(dir, sx, sy, ex, ey) && dir == MappedInputManager::SwipeDir::Up &&
        sy <= panelBottom) {
      close();
      return;
    }
  }

  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    close();
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    if (!context.showReaderDetails) toggleLight();
    return;
  }

  if (context.showReaderDetails) return;

  buttonNavigator.onPressAndContinuous({MappedInputManager::Button::Left},
                                       [this] { adjustBrightness(-BRIGHTNESS_STEP); });
  buttonNavigator.onPressAndContinuous({MappedInputManager::Button::Right},
                                       [this] { adjustBrightness(BRIGHTNESS_STEP); });
}

Rect FrontlightPanelActivity::homeButtonRect() const {
  if (OrbitTheme::isActive()) return orbitHomeRect;
  const Rect header = TouchHeaderBackButton::headerRect(renderer, mappedInput);
  return Rect{header.x + header.width - HEADER_BUTTON_WIDTH, header.y, HEADER_BUTTON_WIDTH, header.height};
}

int FrontlightPanelActivity::computeOrbitPanelBottom() {
  int topInset = 0;
  int rightInset = 0;
  int bottomInset = 0;
  int leftInset = 0;
  renderer.getOrientedViewableTRBL(&topInset, &rightInset, &bottomInset, &leftInset);
  const int screenW = renderer.getScreenWidth();
  const int screenH = renderer.getScreenHeight();
  const bool portrait = screenW < screenH;
  const int maxBottom = screenH - bottomInset;

  const int headerH = portrait ? 44 : 40;
  const int ui10Lh = renderer.getLineHeight(UI_10_FONT_ID);
  const int ui12Lh = renderer.getLineHeight(UI_12_FONT_ID);
  const int smallLh = renderer.getLineHeight(SMALL_FONT_ID);
  const int chapterLh = renderer.getLineHeight(renderer.filenameFontId(UI_10_FONT_ID));
  const bool hasSummary = showsBookProgress();
  showChapterLine = hasSummary && !context.bookDetails.chapter.empty();

  const int actionCount = context.showReadingStatsAction ? 5 : 4;
  const int actionRows = portrait ? (actionCount + 1) / 2 : 1;

  int gap = portrait ? 8 : 6;
  int topPad = portrait ? 6 : 4;
  int cardPad = portrait ? 10 : 8;
  int sliderRowH = portrait ? 40 : 38;
  int actionH = ORBIT_ACTION_CARD_H;
  const int minActionH = 40;

  const auto summaryH = [&] {
    if (!hasSummary) return 0;
    const int chH = showChapterLine ? (chapterLh + 2) : 0;
    return 4 + 1 + 4 + chH + std::max(smallLh, ORBIT_SUMMARY_BAR_H) + 4;
  };
  const auto cardH = [&] {
    if (context.showReaderDetails) {
      int h = cardPad * 2;
      h += ui12Lh * static_cast<int>(readerTitleLines.size());
      if (!readerTitleLines.empty()) h += 4;
      if (!context.bookDetails.chapter.empty() || !context.bookDetails.author.empty()) {
        h += ui10Lh + 4;
      }
      h += std::max(smallLh, ORBIT_SUMMARY_BAR_H);
      return h;
    }
    const int warmthRows = Frontlight.hasColorTemperature() ? 1 : 0;
    return cardPad * 2 + std::max(ORBIT_BULB_PILL_H, ui10Lh) + 4 + sliderRowH +
           warmthRows * (gap + ui10Lh + 4 + sliderRowH);
  };
  const auto totalBottom = [&] {
    const int gridH = actionRows * actionH + (actionRows - 1) * OrbitTheme::kGap;
    return topInset + topPad + headerH + summaryH() + gap + cardH() + gap + gridH + gap +
           OrbitTheme::kGrabberBandHeight;
  };

  while (totalBottom() > maxBottom && gap > 2) --gap;
  while (totalBottom() > maxBottom && topPad > 2) --topPad;
  while (totalBottom() > maxBottom && cardPad > 4) --cardPad;
  while (totalBottom() > maxBottom && sliderRowH > 34) --sliderRowH;
  while (totalBottom() > maxBottom && actionH > minActionH) --actionH;
  if (totalBottom() > maxBottom && showChapterLine) {
    showChapterLine = false;
  }

  panelSpaceLg = static_cast<int16_t>(gap);
  panelSpaceSm = static_cast<int16_t>(topPad);
  panelRowHeight = static_cast<int16_t>(sliderRowH);
  return std::min(totalBottom(), maxBottom);
}

int FrontlightPanelActivity::computePanelBottom() {
  if (OrbitTheme::isActive()) return computeOrbitPanelBottom();
  // Mirror buildPanelScreen's takeTop/spacer sequence so the frame, content
  // margin, and dismiss threshold land on the same edge.
  const auto tokens = uiThemeTokens(uiTarget);
  const int16_t lh = uiTarget.lineHeight(tokens.bodyText.font);
  int y = TouchHeaderBackButton::contentTop(renderer, mappedInput);
  showChapterLine = showsBookProgress() && !context.bookDetails.chapter.empty();
  if (context.showReaderDetails) {
    const int16_t titleLh = uiTarget.lineHeight(tokens.titleText.font);
    y += tokens.spaceLg * 2;
    y += titleLh * static_cast<int>(readerTitleLines.size());
    if (!readerTitleLines.empty()) y += tokens.spaceLg;
    if (!context.bookDetails.chapter.empty() || !context.bookDetails.author.empty()) {
      y += lh + tokens.spaceLg;
    }
    y += lh;
    y += tokens.spaceLg * 3 + ACTION_BAR_HEIGHT;
    const auto sheet = frontlightSheetProps();
    return y + DrawerHandle::bandHeight(sheet);
  }
  // The warmth row adds one row, its label line, and one gap of each size.
  const int warmthRows = static_cast<int>(Frontlight.hasColorTemperature());
  const int rowCount = 2 + warmthRows;
  const int largeGapCount = 3 + warmthRows;
  const int smallGapCount = 1 + warmthRows;
  const auto sheet = frontlightSheetProps();
  const auto safe = uiTarget.deviceContext().safeArea;
  const int maxBottom = renderer.getScreenHeight() - safe.bottom;
  const auto bottom = [&] {
    return y + bookSummaryHeight() + rowCount * panelRowHeight + warmthRows * lh + largeGapCount * panelSpaceLg +
           smallGapCount * panelSpaceSm + ACTION_BAR_HEIGHT + DrawerHandle::bandHeight(sheet);
  };
  const int minRowHeight = std::max<int>(tokens.minTouchSize, lh);
  const auto fit = [&] {
    panelRowHeight = tokens.rowHeight;
    panelSpaceSm = tokens.spaceSm;
    panelSpaceLg = tokens.spaceLg;
    // Preserve Large text, the action bar, and the close handle. Spend less on
    // blank spacing first, then on the two-line list padding these single-line
    // controls inherited from the shared theme.
    while (bottom() > maxBottom && panelSpaceLg > 2) --panelSpaceLg;
    while (bottom() > maxBottom && panelSpaceSm > 2) --panelSpaceSm;
    while (bottom() > maxBottom && panelRowHeight > minRowHeight) --panelRowHeight;
  };
  fit();
  // The chapter line is the only optional content; give it up before the
  // handle would be pushed off screen.
  if (bottom() > maxBottom && showChapterLine) {
    showChapterLine = false;
    fit();
  }
  return std::min(bottom(), maxBottom);
}

void FrontlightPanelActivity::prepareReaderDetailsLayout() {
  readerTitleLines.clear();
  if (!context.showReaderDetails || context.bookDetails.title.empty()) return;
  const auto tokens = uiThemeTokens(uiTarget);
  const int16_t sideInset = static_cast<int16_t>(tokens.spaceLg * 2);
  const int width = std::max<int>(1, renderer.getScreenWidth() - sideInset * 2);
  readerTitleLines = renderer.wrappedText(renderer.filenameFontId(uiScaleSpec().titleFontId),
                                          context.bookDetails.title.c_str(), width, 2, EpdFontFamily::BOLD);
}

void FrontlightPanelActivity::drawReaderDetails(fui::Screen<20>& screen) {
  FilenameUiFontScope fonts(uiTarget, renderer);
  const auto& theme = screen.theme();
  const fui::Insets sideInset{0, static_cast<int16_t>(theme.spaceLg * 2), 0, static_cast<int16_t>(theme.spaceLg * 2)};
  screen.spacer(static_cast<int16_t>(theme.spaceLg * 2));

  fui::TextStyle title = theme.titleText;
  title.bold = true;
  title.align = fui::TextAlign::Center;
  const int16_t titleLh = screen.target().lineHeight(title.font);
  for (const std::string& line : readerTitleLines) {
    screen.target().text(screen.takeTop(titleLh).inset(sideInset), line.c_str(), title);
  }
  if (!readerTitleLines.empty()) screen.spacer(theme.spaceLg);

  const char* subtitle =
      !context.bookDetails.chapter.empty() ? context.bookDetails.chapter.c_str() : context.bookDetails.author.c_str();
  fui::TextStyle body = theme.bodyText;
  body.align = fui::TextAlign::Center;
  const int16_t bodyLh = screen.target().lineHeight(body.font);
  if (subtitle[0] != '\0') {
    const std::string visible = renderer.truncatedText(renderer.filenameFontId(uiScaleSpec().bodyFontId), subtitle,
                                                       screen.body().width - sideInset.left - sideInset.right);
    screen.target().text(screen.takeTop(bodyLh, theme.spaceLg).inset(sideInset), visible.c_str(), body);
  }

  char progress[48];
  std::snprintf(progress, sizeof(progress), "%d%% %s", context.bookDetails.progressPercent, tr(STR_COMPLETE));
  screen.target().text(screen.takeTop(bodyLh).inset(sideInset), progress, body);
  screen.spacer(static_cast<int16_t>(theme.spaceLg * 3));
}

void FrontlightPanelActivity::panelScreen(UiApp::ScreenType& screen, void* user) {
  static_cast<FrontlightPanelActivity*>(user)->buildPanelScreen(screen);
}

void FrontlightPanelActivity::drawOrbitStepSlider(UiApp::ScreenType& screen, const Rect& row, const uint8_t value,
                                                  const bool enabled, const fui::ActionId sliderAction,
                                                  const fui::ActionId stepAction) {
  const int stepY = row.y + (row.height - ORBIT_STEP_PILL_H) / 2;
  const Rect minusRect{row.x, stepY, ORBIT_STEP_PILL_W, ORBIT_STEP_PILL_H};
  const Rect plusRect{row.x + row.width - ORBIT_STEP_PILL_W, stepY, ORBIT_STEP_PILL_W, ORBIT_STEP_PILL_H};

  OrbitTheme::drawPillButton(renderer, minusRect, "-", UI_10_FONT_ID, false, false, nullptr);
  OrbitTheme::drawPillButton(renderer, plusRect, "+", UI_10_FONT_ID, false, false, nullptr);

  const fui::Rect minusHit{static_cast<int16_t>(row.x), static_cast<int16_t>(row.y),
                           static_cast<int16_t>(ORBIT_STEP_PILL_W), static_cast<int16_t>(row.height)};
  const fui::Rect plusHit{static_cast<int16_t>(plusRect.x), static_cast<int16_t>(row.y),
                          static_cast<int16_t>(ORBIT_STEP_PILL_W), static_cast<int16_t>(row.height)};
  screen.frame().hit(minusHit, stepAction, -1, fui::InputTouch);
  screen.frame().hit(plusHit, stepAction, +1, fui::InputTouch);

  const int sliderX = minusRect.x + minusRect.width + OrbitTheme::kGap;
  const int sliderW = std::max(1, plusRect.x - OrbitTheme::kGap - sliderX);
  const Rect sliderRect{sliderX, row.y, sliderW, row.height};
  OrbitTheme::drawSlider(renderer, sliderRect, value, 100, enabled);

  const int16_t hitH = static_cast<int16_t>(std::max<int>(row.height, screen.theme().minTouchSize));
  const int16_t hitY = static_cast<int16_t>(row.y + (row.height - hitH) / 2);
  screen.frame().hit(fui::Rect{static_cast<int16_t>(sliderX), hitY, static_cast<int16_t>(sliderW), hitH}, sliderAction,
                     0, fui::InputTouch | fui::InputDrag);
}

void FrontlightPanelActivity::drawOrbitQuickActions(UiApp::ScreenType& screen, const Rect& area) {
#ifdef SIMULATOR
  simulatorActionBarTop = area.y;
#endif
  int indices[5];
  int count = 0;
  if (context.showReadingStatsAction) indices[count++] = 0;
  indices[count++] = 1;
  indices[count++] = 2;
  indices[count++] = 3;
  indices[count++] = 4;

  const bool portrait = renderer.getScreenWidth() < renderer.getScreenHeight();
  const int cols = portrait ? 2 : count;
  const int rows = portrait ? (count + 1) / 2 : 1;
  const int tileH = std::max(1, (area.height - (rows - 1) * OrbitTheme::kGap) / rows);
  const int ui10Lh = renderer.getLineHeight(UI_10_FONT_ID);
  const bool showFocus = !mappedInput.hasTouch();

  const auto iconFor = [&](const int actionIdx) -> const freeink::Icon& {
    switch (actionIdx) {
      case 0:
        return icon_reading_stats_24;
      case 1:
        return icon_transfer_24;
      case 2:
        return icon_tabler_moon_filled_24;
      case 3:
        return icon_sliders_horizontal_24;
      default:
        return SETTINGS.disableReaderTouchscreen ? icon_device_tablet_off_24 : icon_device_tablet_24;
    }
  };
  const auto labelFor = [](const int actionIdx) -> const char* {
    switch (actionIdx) {
      case 0:
        return tr(STR_READING_STATS);
      case 1:
        return tr(STR_SYNC_AND_TRANSFER);
      case 2:
        return tr(STR_READER_DARK_MODE);
      case 3:
        return tr(STR_SETTINGS_TITLE);
      default:
        return tr(STR_DISABLE_TOUCHSCREEN);
    }
  };
  const auto activeFor = [](const int actionIdx) -> bool {
    if (actionIdx == 2) return SETTINGS.screenInverted != 0;
    if (actionIdx == 4) return SETTINGS.disableReaderTouchscreen != 0;
    return false;
  };

  for (int i = 0; i < count; ++i) {
    const int actionIdx = indices[i];
    int rx = area.x;
    int ry = area.y;
    int rw = area.width;
    if (portrait) {
      const int row = i / cols;
      const int col = i % cols;
      const bool spanFull = (count % 2 == 1) && (i == count - 1);
      ry = area.y + row * (tileH + OrbitTheme::kGap);
      if (!spanFull) {
        const int colW = (area.width - OrbitTheme::kGap) / 2;
        rx = area.x + col * (colW + OrbitTheme::kGap);
        rw = col == 1 ? (area.x + area.width - rx) : colW;
      }
    } else {
      const int colW = (area.width - (cols - 1) * OrbitTheme::kGap) / cols;
      rx = area.x + i * (colW + OrbitTheme::kGap);
      rw = (i == count - 1) ? (area.x + area.width - rx) : colW;
    }

    const Rect tileRect{rx, ry, rw, tileH};
    const bool active = activeFor(actionIdx);
    const freeink::Icon& icon = iconFor(actionIdx);
    OrbitTheme::drawCard(renderer, tileRect, OrbitTheme::kTileRadius, OrbitTheme::kBorderWidth, active);

    const int iconX = tileRect.x + 12;
    const int iconY = tileRect.y + (tileRect.height - icon.h) / 2;
    drawLucideIcon(renderer, icon, iconX, iconY, !active);

    const int textX = iconX + icon.w + 8;
    const int maxTextW = std::max(0, tileRect.x + tileRect.width - 10 - textX);
    const int textY = tileRect.y + (tileRect.height - ui10Lh) / 2;
    OrbitTheme::drawFittedText(renderer, UI_10_FONT_ID, textX, textY, labelFor(actionIdx), maxTextW, active, !active);

    if (showFocus && drawerState.selectedAction == actionIdx) {
      OrbitTheme::drawFocusRing(renderer, tileRect, OrbitTheme::kTileRadius, 3, true);
    }
    screen.frame().hit(toFuiRect(tileRect), ACTION_QUICK, static_cast<int16_t>(actionIdx));
  }
}

void FrontlightPanelActivity::buildOrbitPanelScreen(UiApp::ScreenType& screen) {
  const OrbitTheme::SheetMetrics sheet = OrbitTheme::drawTopSheet(renderer, panelBottom);
  const auto safe = screen.device().safeRect();
  const int16_t outsideY = static_cast<int16_t>(sheet.sheetRect.y + sheet.sheetRect.height);
  const int16_t outsideH = static_cast<int16_t>(safe.bottom() - outsideY);
  if (outsideH > 0) {
    screen.frame().hit(fui::Rect{safe.x, outsideY, safe.width, outsideH}, ACTION_DISMISS, 0, fui::InputTouch);
  }
  drawerHandleRect = toFuiRect(sheet.grabberHitRect);
  screen.frame().hit(drawerHandleRect, ACTION_DISMISS, 0, fui::InputTouch);

  const int innerX = sheet.contentRect.x + ORBIT_SIDE_PAD;
  const int innerW = std::max(0, sheet.contentRect.width - 2 * ORBIT_SIDE_PAD);
  const bool portrait = renderer.getScreenWidth() < renderer.getScreenHeight();
  const int gap = panelSpaceLg;
  const int topPad = panelSpaceSm;
  const int headerH = portrait ? 44 : 40;
  const int sliderRowH = panelRowHeight;
  const int ui10Lh = renderer.getLineHeight(UI_10_FONT_ID);
  const int ui12Lh = renderer.getLineHeight(UI_12_FONT_ID);
  const int smallLh = renderer.getLineHeight(SMALL_FONT_ID);

  int y = sheet.contentRect.y + topPad;

  // Header row: Home pill + title (reader) or bold Frontlight title on left;
  // BookOrbit graphic status cluster ([BatteryBar] pct% HH:MM) on right.
  const int statusLeftX =
      OrbitTheme::drawStatusCluster(renderer, innerX + innerW, y + headerH / 2, buildOrbitStatusSpec());
  const int leftRightEdge = statusLeftX - OrbitTheme::kGap;

  if (context.activeReaderBook) {
    orbitHomeRect = Rect{innerX, y, ORBIT_HOME_PILL_W, headerH};
    const Rect pillRect{innerX, y + (headerH - ORBIT_HOME_PILL_H) / 2, ORBIT_HOME_PILL_W, ORBIT_HOME_PILL_H};
    OrbitTheme::drawPillButton(renderer, pillRect, nullptr, UI_10_FONT_ID, false, false, &icon_home_24);

    const int titleX = innerX + ORBIT_HOME_PILL_W + 10;
    const int titleW = std::max(0, leftRightEdge - titleX);
    if (!context.bookTitle.empty() && titleW > 0) {
      const int titleFontId = renderer.filenameFontId(UI_10_FONT_ID);
      const int titleY = y + (headerH - renderer.getLineHeight(titleFontId)) / 2;
      OrbitTheme::drawFittedText(renderer, titleFontId, titleX, titleY, context.bookTitle.c_str(), titleW, true, true);
    }
  } else {
    orbitHomeRect = Rect{0, 0, 0, 0};
    char date[32] = {};
    const char* title = context.showReaderDetails ? "" : tr(STR_FRONTLIGHT);
    int titleFontId = UI_12_FONT_ID;
    if (context.showReaderDetails && formatHeaderDateText(date, sizeof(date))) {
      title = date;
      titleFontId = UI_10_FONT_ID;
    }
    const int titleW = std::max(0, leftRightEdge - innerX);
    const int titleY = y + (headerH - renderer.getLineHeight(titleFontId)) / 2;
    OrbitTheme::drawFittedText(renderer, titleFontId, innerX, titleY, title, titleW, true, true);
  }
  y += headerH;

  // Compact reader summary below header when in an active frontlit book.
  if (showsBookProgress()) {
    y += 4;
    renderer.fillRect(innerX, y, innerW, 1, true);
    y += 4;
    if (showChapterLine && !context.bookDetails.chapter.empty()) {
      const int chapterFontId = renderer.filenameFontId(UI_10_FONT_ID);
      OrbitTheme::drawFittedText(renderer, chapterFontId, innerX, y, context.bookDetails.chapter.c_str(), innerW, false,
                                 true);
      y += renderer.getLineHeight(chapterFontId) + 2;
    }
    char progress[96];
    formatReaderBookProgress(progress, sizeof(progress), context.bookDetails.chapterPage,
                             context.bookDetails.chapterPageCount, context.bookDetails.chapterPageCountEstimated,
                             context.bookDetails.progressPercent);
    const int rowH = std::max(smallLh, ORBIT_SUMMARY_BAR_H);
    drawOrbitSummaryProgressRow(renderer, innerX, y, innerW, SMALL_FONT_ID, smallLh, progress,
                                context.bookDetails.progressPercent);
    y += rowH + 4;
  }

  y += gap;

  // Main card: either Sticky reader details or frontlight sliders + bulb pill.
  const int cardPad = std::max(4, portrait ? std::min(10, gap + 2) : std::min(8, gap + 2));
  const int cardInnerX = innerX + OrbitTheme::kPad;
  const int cardInnerW = std::max(0, innerW - 2 * OrbitTheme::kPad);

  if (context.showReaderDetails) {
    int cardH = cardPad * 2 + ui12Lh * static_cast<int>(readerTitleLines.size());
    if (!readerTitleLines.empty()) cardH += 4;
    const char* subtitle =
        !context.bookDetails.chapter.empty() ? context.bookDetails.chapter.c_str() : context.bookDetails.author.c_str();
    if (subtitle[0] != '\0') cardH += ui10Lh + 4;
    cardH += std::max(smallLh, ORBIT_SUMMARY_BAR_H);

    const Rect cardRect{innerX, y, innerW, cardH};
    OrbitTheme::drawCard(renderer, cardRect, OrbitTheme::kTileRadius, OrbitTheme::kBorderWidth, false);
    int cy = y + cardPad;
    const int titleFontId = renderer.filenameFontId(UI_12_FONT_ID);
    const int subtitleFontId = renderer.filenameFontId(UI_10_FONT_ID);
    for (const std::string& line : readerTitleLines) {
      OrbitTheme::drawFittedText(renderer, titleFontId, cardInnerX, cy, line.c_str(), cardInnerW, true, true);
      cy += ui12Lh;
    }
    if (!readerTitleLines.empty()) cy += 4;
    if (subtitle[0] != '\0') {
      OrbitTheme::drawFittedText(renderer, subtitleFontId, cardInnerX, cy, subtitle, cardInnerW, false, true);
      cy += ui10Lh + 4;
    }
    char progress[48];
    std::snprintf(progress, sizeof(progress), "%d%% %s", context.bookDetails.progressPercent, tr(STR_COMPLETE));
    drawOrbitSummaryProgressRow(renderer, cardInnerX, cy, cardInnerW, SMALL_FONT_ID, smallLh, progress,
                                context.bookDetails.progressPercent);
    y += cardH;
  } else {
    const int warmthRows = Frontlight.hasColorTemperature() ? 1 : 0;
    const int headerRowH = std::max(ORBIT_BULB_PILL_H, ui10Lh);
    const int cardH = cardPad * 2 + headerRowH + 4 + sliderRowH + warmthRows * (gap + ui10Lh + 4 + sliderRowH);
    const Rect cardRect{innerX, y, innerW, cardH};
    OrbitTheme::drawCard(renderer, cardRect, OrbitTheme::kTileRadius, OrbitTheme::kBorderWidth, false);

    int cy = y + cardPad;
    char line[48];
    const bool lightOn = Frontlight.isOn();

    snprintf(line, sizeof(line), "%s  %u%%", tr(STR_BRIGHTNESS), static_cast<unsigned>(brightness));
    OrbitTheme::drawFittedText(renderer, UI_10_FONT_ID, cardInnerX, cy + (headerRowH - ui10Lh) / 2, line,
                               std::max(0, cardInnerW - ORBIT_BULB_PILL_W - OrbitTheme::kGap), true, true);

    const Rect bulbRect{cardInnerX + cardInnerW - ORBIT_BULB_PILL_W, cy + (headerRowH - ORBIT_BULB_PILL_H) / 2,
                        ORBIT_BULB_PILL_W, ORBIT_BULB_PILL_H};
    OrbitTheme::drawPillButton(renderer, bulbRect, nullptr, UI_10_FONT_ID, lightOn, false,
                               lightOn ? &icon_lightbulb_28 : &icon_lightbulb_off_28);
    // Keep at least 2 px clearance above the brightness slider/+ row below.
    const int16_t maxToggleBottom = static_cast<int16_t>(cy + headerRowH + 2);
    const int16_t toggleHitH = static_cast<int16_t>(
        std::min<int>(std::max<int>(headerRowH + cardPad + 2, 44), maxToggleBottom - (cy - cardPad)));
    const int16_t toggleHitY = static_cast<int16_t>(maxToggleBottom - toggleHitH);
    screen.frame().hit(fui::Rect{static_cast<int16_t>(bulbRect.x - 10), toggleHitY,
                                 static_cast<int16_t>(ORBIT_BULB_PILL_W + 10 + OrbitTheme::kPad), toggleHitH},
                       ACTION_TOGGLE);
    cy += headerRowH + 4;

    drawOrbitStepSlider(screen, Rect{cardInnerX, cy, cardInnerW, sliderRowH}, brightness, lightOn, ACTION_BRIGHTNESS,
                        ACTION_BRIGHTNESS_STEP);
    cy += sliderRowH;

    if (Frontlight.hasColorTemperature()) {
      cy += gap;
      snprintf(line, sizeof(line), "%s  %u%%", tr(STR_WARMTH), static_cast<unsigned>(warmth));
      OrbitTheme::drawFittedText(renderer, UI_10_FONT_ID, cardInnerX, cy, line, cardInnerW, true, true);
      cy += ui10Lh + 4;
      drawOrbitStepSlider(screen, Rect{cardInnerX, cy, cardInnerW, sliderRowH}, warmth, true, ACTION_WARMTH,
                          ACTION_WARMTH_STEP);
    }
    y += cardH;
  }

#ifdef SIMULATOR
  simulatorContentBottom = y;
#endif
  y += gap;

  const int actionCount = context.showReadingStatsAction ? 5 : 4;
  const int actionRows = portrait ? (actionCount + 1) / 2 : 1;
  const int availableGridH = std::max(1, sheet.contentRect.y + sheet.contentRect.height - gap - y);
  const int targetGridH = actionRows * ORBIT_ACTION_CARD_H + (actionRows - 1) * OrbitTheme::kGap;
  const int gridH = std::min(availableGridH, targetGridH);
  drawOrbitQuickActions(screen, Rect{innerX, y, innerW, gridH});
}

void FrontlightPanelActivity::buildPanelScreen(UiApp::ScreenType& screen) {
  if (OrbitTheme::isActive()) {
    buildOrbitPanelScreen(screen);
    return;
  }
  const auto& theme = screen.theme();
  const fui::SheetProps sheet = frontlightSheetProps();
  const auto safe = screen.device().safeRect();
  const fui::Rect sheetRect{safe.x, safe.y, safe.width,
                            static_cast<int16_t>(std::max(0, std::min<int>(panelBottom, safe.bottom()) - safe.y))};
  fui::sheet(screen.frame(), sheetRect, sheet);
  // Body spans from below the header to the sheet's content edge. The grabber
  // owns the remaining band at the bottom of this top-anchored drawer.
  const fui::Rect sheetContent = fui::sheetContentRect(sheetRect, sheet);
  drawerHandleRect = DrawerHandle::registerTap(screen.frame(), sheetContent, sheet, ACTION_DISMISS);
  const int16_t bottomInset = static_cast<int16_t>(renderer.getScreenHeight() - sheetContent.bottom());
  setUiContentMargin(
      screen, renderer,
      fui::Insets{static_cast<int16_t>(TouchHeaderBackButton::contentTop(renderer, mappedInput) + bookSummaryHeight()),
                  0, bottomInset, 0});

  const fui::Rect actionBar = screen.takeBottom(ACTION_BAR_HEIGHT);
#ifdef SIMULATOR
  simulatorActionBarTop = actionBar.y;
#endif
  const bool showStats = context.showReadingStatsAction;
  const int16_t slotCount = showStats ? 5 : 4;
  const int16_t slotWidth = static_cast<int16_t>(actionBar.width / slotCount);
  const std::array<fui::BitmapRef, 5> icons = {
      fui::bitmapFromIcon(icon_reading_stats_24), fui::bitmapFromIcon(icon_transfer_24),
      fui::bitmapFromIcon(icon_tabler_moon_filled_24), fui::bitmapFromIcon(icon_sliders_horizontal_24),
      fui::bitmapFromIcon(SETTINGS.disableReaderTouchscreen ? icon_device_tablet_off_24 : icon_device_tablet_24)};
  for (int16_t slotIndex = 0; slotIndex < slotCount; ++slotIndex) {
    const int16_t i = showStats ? slotIndex : slotIndex + 1;
    const int16_t x = static_cast<int16_t>(actionBar.x + slotIndex * slotWidth);
    const int16_t width = slotIndex == slotCount - 1 ? static_cast<int16_t>(actionBar.right() - x) : slotWidth;
    const fui::Rect slot{x, actionBar.y, width, actionBar.height};
    screen.frame().hit(slot, ACTION_QUICK, i);
    screen.target().bitmap(slot, icons[static_cast<size_t>(i)], fui::BitmapMode::Center);
  }
  screen.target().fill(fui::Rect{actionBar.x, actionBar.y, actionBar.width, 1}, fui::Paint::solid(fui::Color::Black));

  if (context.showReaderDetails) {
    drawReaderDetails(screen);
    return;
  }

  const int16_t lh = screen.target().lineHeight(theme.bodyText.font);
  const int16_t rowH = panelRowHeight;
  const fui::Insets sideInset{0, static_cast<int16_t>(theme.spaceLg * 2), 0, static_cast<int16_t>(theme.spaceLg * 2)};
  char line[48];

  screen.spacer(panelSpaceLg);

  // Header row: "Brightness NN%" on the left, a tappable bulb icon on the right
  // that toggles the light — `lightbulb` when on, `lightbulb-off` when off (the
  // icon itself is the state indicator). Sharing a row with the label frees the
  // whole bottom toggle row, shrinking the panel.
  const fui::Rect headerRow = screen.takeTop(rowH, panelSpaceSm).inset(sideInset);
  snprintf(line, sizeof(line), "%s  %u%%", tr(STR_BRIGHTNESS), static_cast<unsigned>(brightness));
  const fui::BitmapRef lightIcon = fui::bitmapFromIcon(Frontlight.isOn() ? icon_lightbulb_28 : icon_lightbulb_off_28);
  const int16_t iconW = static_cast<int16_t>(lightIcon.width);
  const int16_t iconH = static_cast<int16_t>(lightIcon.height);
  const fui::Rect iconRect{static_cast<int16_t>(headerRow.x + headerRow.width - iconW),
                           static_cast<int16_t>(headerRow.y + (rowH - iconH) / 2), iconW, iconH};
  const fui::Rect labelRect{headerRow.x, static_cast<int16_t>(headerRow.y + (rowH - lh) / 2),
                            static_cast<int16_t>(headerRow.width - iconW - theme.spaceMd), lh};
  screen.target().text(labelRect, line, theme.bodyText);
  // Keep the visible glyph aligned to the content inset, but let its touch
  // target fill the otherwise blank right edge and the adjacent row gaps.
  // This makes the control more forgiving without reaching the brightness
  // slider below.
  const int16_t hitW = static_cast<int16_t>(iconW + panelSpaceLg * 4);
  const fui::Rect hitRect{static_cast<int16_t>(headerRow.right() - hitW),
                          static_cast<int16_t>(headerRow.y - panelSpaceSm),
                          static_cast<int16_t>(hitW + sideInset.right), static_cast<int16_t>(rowH + panelSpaceSm * 2)};
  screen.frame().hit(hitRect, ACTION_TOGGLE);
  screen.target().bitmap(iconRect, lightIcon, fui::BitmapMode::Center);

  addStepSlider(screen, screen.takeTop(rowH, panelSpaceLg).inset(sideInset), brightness, ACTION_BRIGHTNESS,
                ACTION_BRIGHTNESS_STEP);

  if (Frontlight.hasColorTemperature()) {
    snprintf(line, sizeof(line), "%s  %u%%", tr(STR_WARMTH), static_cast<unsigned>(warmth));
    screen.target().text(screen.takeTop(lh, panelSpaceSm).inset(sideInset), line, theme.bodyText);
    addStepSlider(screen, screen.takeTop(rowH, panelSpaceLg).inset(sideInset), warmth, ACTION_WARMTH,
                  ACTION_WARMTH_STEP);
  }

  screen.spacer(panelSpaceLg);
#ifdef SIMULATOR
  simulatorContentBottom = screen.contentRect().y;
#endif
}

void FrontlightPanelActivity::drawHeader() {
  if (OrbitTheme::isActive()) return;
  const Rect header = TouchHeaderBackButton::headerRect(renderer, mappedInput);

  char date[32] = {};
  const char* title = context.showReaderDetails ? "" : tr(STR_FRONTLIGHT);
  int titleFontId = UI_12_FONT_ID;
  if (context.showReaderDetails) {
    if (formatHeaderDateText(date, sizeof(date))) title = date;
    titleFontId = UI_10_FONT_ID;
  } else if (context.activeReaderBook && !context.bookTitle.empty()) {
    title = context.bookTitle.c_str();
    titleFontId = renderer.filenameFontId(UI_10_FONT_ID);
  } else if (formatHeaderDateText(date, sizeof(date))) {
    title = date;
    titleFontId = UI_10_FONT_ID;
  }

  // Reuse the normal header chrome so the drawer retains its separator, clock,
  // and battery indicator. The date remains deliberately smaller than a page
  // title, matching its secondary status role.
  // The panel is a global overlay even when it was opened from a reader. Its
  // clock and battery therefore follow the outside-reader visibility settings.
  GUI.drawHeader(renderer, header, "", nullptr, false);
  // Keep the title/date in the header's lower lane. The status chrome above
  // owns the clock and battery, so centering across the whole header crowds it.
  const int headerBottom = header.y + header.height;
  const int titleY = headerBottom - HEADER_CONTENT_BOTTOM_GAP - renderer.getLineHeight(titleFontId);
  const bool showBookTitle = !context.showReaderDetails && context.activeReaderBook && !context.bookTitle.empty();
  if (showBookTitle) {
    const auto tokens = uiThemeTokens(uiTarget);
    const Rect homeButton = homeButtonRect();
    const int titleX = header.x + tokens.headerSidePadding;
    const int titleRight = homeButton.x - tokens.spaceSm;
    const int titleWidth = std::max(0, titleRight - titleX);
    const std::string visibleTitle = renderer.truncatedText(titleFontId, title, titleWidth, EpdFontFamily::BOLD);
    renderer.drawText(titleFontId, titleX, titleY, visibleTitle.c_str(), true, EpdFontFamily::BOLD);
  } else {
    UITheme::drawCenteredText(renderer, header, titleFontId, titleY, title, true);
  }

  if (context.activeReaderBook) {
    const Rect button = homeButtonRect();
    uiTarget.bitmap(fui::Rect{static_cast<int16_t>(button.x + (button.width - HEADER_ICON_SIZE) / 2),
                              static_cast<int16_t>(headerBottom - HEADER_CONTENT_BOTTOM_GAP - HEADER_ICON_SIZE),
                              HEADER_ICON_SIZE, HEADER_ICON_SIZE},
                    fui::bitmapFromIcon(icon_home_24), fui::BitmapMode::Center);
  }
}

bool FrontlightPanelActivity::showsBookProgress() const {
  return context.activeReaderBook && !context.showReaderDetails && !context.bookDetails.title.empty();
}

const char* FrontlightPanelActivity::bookSummaryChapter() const {
  return showChapterLine ? context.bookDetails.chapter.c_str() : nullptr;
}

int FrontlightPanelActivity::bookSummaryHeight() const {
  return showsBookProgress() ? ReaderBookSummary::height(renderer, bookSummaryChapter()) : 0;
}

void FrontlightPanelActivity::drawBookProgress() {
  if (OrbitTheme::isActive() || !showsBookProgress()) return;
  const int y = TouchHeaderBackButton::contentTop(renderer, mappedInput);
  char progress[96];
  formatReaderBookProgress(progress, sizeof(progress), context.bookDetails.chapterPage,
                           context.bookDetails.chapterPageCount, context.bookDetails.chapterPageCountEstimated,
                           context.bookDetails.progressPercent);
  const auto safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  ReaderBookSummary::draw(renderer, Rect{safe.x, y, safe.width, 0}, bookSummaryChapter(), progress);
}

void FrontlightPanelActivity::addStepSlider(UiApp::ScreenType& screen, const fui::Rect& row, const uint8_t value,
                                            const fui::ActionId sliderAction, const fui::ActionId stepAction) {
  const auto& theme = screen.theme();
  const int16_t stepWidth = row.height;
  const fui::Rect minusHit{row.x, row.y, stepWidth, row.height};
  const fui::Rect plusHit{static_cast<int16_t>(row.right() - stepWidth), row.y, stepWidth, row.height};

  fui::TextStyle glyph = theme.bodyText;
  glyph.align = fui::TextAlign::Center;
  const int16_t lineHeight = screen.target().lineHeight(glyph.font);
  const int16_t glyphY = static_cast<int16_t>(row.y + (row.height - lineHeight) / 2);
  screen.target().text(fui::Rect{minusHit.x, glyphY, stepWidth, lineHeight}, "-", glyph);
  screen.target().text(fui::Rect{plusHit.x, glyphY, stepWidth, lineHeight}, "+", glyph);
  screen.frame().hit(minusHit, stepAction, -1, fui::InputTouch);
  screen.frame().hit(plusHit, stepAction, +1, fui::InputTouch);

  fui::SliderProps slider;
  slider.value = value;
  slider.max = 100;
  slider.action = sliderAction;
  slider.inputMask = fui::InputTouch | fui::InputDrag;
  const int16_t sideGap = static_cast<int16_t>(stepWidth + theme.spaceSm);
  fui::slider(screen.frame(), row.inset(fui::Insets{0, sideGap, 0, sideGap}), slider);
}

void FrontlightPanelActivity::render(RenderLock&&) {
  // Overlay drop-down: keep the framebuffer content (the reader/menu we opened
  // over) intact below the panel; only the fitted panel is repainted. No full
  // clearScreen — same as the theme popups draw over the current frame.
  panelBottom = computePanelBottom();
  uiReady = false;
  renderUiApp(app, uiTarget);
  uiReady = true;
  drawHeader();
  drawBookProgress();

  // The dialog is the topmost layer.
  if (optionPopup.isActive()) optionPopup.render(renderer);

  renderer.displayBuffer();
}

#ifdef SIMULATOR
freeink::ui::Rect FrontlightPanelActivity::simulatorQuickActionRect(const int index) const {
  freeink::ui::Interaction hit;
  for (int y = simulatorActionBarTop; y < renderer.getScreenHeight(); y += 4) {
    for (int x = 0; x < renderer.getScreenWidth(); x += 4) {
      if (app.hitPublished(x, y, ACTION_QUICK, hit) && hit.value == index) return hit.rect;
    }
  }
  return {};
}
#endif
