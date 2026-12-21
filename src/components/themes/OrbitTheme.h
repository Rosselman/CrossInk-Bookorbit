#pragma once

#include <EpdFontFamily.h>

#include <cstdint>

#include "CrossPointSettings.h"
#include "components/UITheme.h"
#include "fontIds.h"

class GfxRenderer;
namespace freeink {
struct Icon;
}

// Zero-heap BookOrbit drawing primitives shared by BookOrbit Home and Orbit-styled
// sheets, cards, controls, and status clusters. Kept in a single translation unit
// to minimize ESP32-C3 flash duplication (no LTO on device builds).
namespace OrbitTheme {

inline bool isActive() { return SETTINGS.uiTheme == CrossPointSettings::UI_THEME::BOOKORBIT; }

// Pixel tokens anchored to BookOrbit Home (BookOrbitHomeLayout.h).
constexpr int kMargin = 12;
constexpr int kGap = 8;
constexpr int kPad = 12;
constexpr int kTileRadius = 10;
constexpr int kCardRadius = 12;
constexpr int kSheetRadius = 12;
constexpr int kBorderWidth = 1;
constexpr int kSheetBorderWidth = 2;
constexpr int kFocusRingWidth = 3;
constexpr int kFocusRingOutset = 4;
constexpr int kGrabberWidth = 72;
constexpr int kGrabberHeight = 5;
constexpr int kGrabberInset = 10;
constexpr int kGrabberMargin = 8;
constexpr int kGrabberBandHeight = kSheetBorderWidth + kGrabberInset + kGrabberHeight + kGrabberMargin;
constexpr int kDotStride = 4;
constexpr int kTopBarTitleRowTop = 27;
constexpr int kBatteryBodyWidth = 22;
constexpr int kBatteryHeight = 11;
constexpr int kBatteryNubWidth = 2;
constexpr int kBatteryNubHeight = 5;
constexpr int kBatteryTotalWidth = kBatteryBodyWidth + kBatteryNubWidth;
constexpr int kToggleWidth = 42;
constexpr int kToggleHeight = 22;
constexpr int kCheckBadgeSize = 20;

struct SheetMetrics {
  Rect sheetRect{0, 0, 0, 0};
  Rect contentRect{0, 0, 0, 0};
  Rect grabberHitRect{0, 0, 0, 0};
};

struct ListRowSpec {
  const char* label = nullptr;
  const char* value = nullptr;
  int labelFontId = UI_10_FONT_ID;
  int valueFontId = SMALL_FONT_ID;
  bool isToggle = false;
  bool toggleOn = false;
  bool checked = false;
  bool chevron = false;
  bool enabled = true;
  bool focused = false;
  bool drawTopDivider = false;
};

struct StatusClusterSpec {
  bool showBatteryIcon = true;
  bool showBatteryPercent = true;
  uint8_t batteryPercent = 0;
  bool batteryCharging = false;
  bool showClock = true;
  uint8_t utcOffsetQ = 48;
  bool use12Hour = false;
  const char* clockText = nullptr;
};

// Flush top-edge sheet: y = 0, square top corners, rounded bottom corners,
// explicit left+right+bottom borders inset inside the horizontal bezel safe area.
SheetMetrics drawTopSheet(const GfxRenderer& renderer, int panelBottomY, int cornerRadius = kSheetRadius,
                          int borderWidth = kSheetBorderWidth, bool showGrabber = true);

// Flush bottom-edge sheet: y + h = screenHeight, rounded top corners, square bottom
// corners, explicit left+right+top borders inset inside the horizontal bezel safe area.
SheetMetrics drawBottomSheet(const GfxRenderer& renderer, int panelHeight, int cornerRadius = kSheetRadius,
                             int borderWidth = kSheetBorderWidth, bool showGrabber = true);

void drawCard(const GfxRenderer& renderer, const Rect& rect, int radius = kTileRadius, int borderWidth = kBorderWidth,
              bool filledBlack = false);

// Exact half-pixel circular pill geometry shared with BookOrbit Home progress bars.
int pillInset(int height, int row);
void fillPill(const GfxRenderer& renderer, int x, int y, int width, int height, bool state = true);
void drawPill(const GfxRenderer& renderer, int x, int y, int width, int height, bool state = true);
void drawProgressBar(const GfxRenderer& renderer, int x, int y, int width, int height, float fraction,
                     bool black = true);

void drawFocusRing(const GfxRenderer& renderer, const Rect& rect, int radius = kTileRadius,
                   int outset = kFocusRingOutset, bool state = true);
void drawDottedFrame(const GfxRenderer& renderer, const Rect& rect);

// Zero-heap UTF-8 ellipsis truncation into caller-supplied buffer.
// Returns `text` directly when it already fits, otherwise `out`.
const char* fitText(const GfxRenderer& renderer, int fontId, const char* text, int maxWidth, char* out, size_t outSize,
                    bool bold = false);

// Zero-heap UTF-8 ellipsis truncation using a fixed stack buffer.
void drawFittedText(const GfxRenderer& renderer, int fontId, int x, int y, const char* text, int maxWidth,
                    bool bold = false, bool black = true);

void drawPillButton(const GfxRenderer& renderer, const Rect& rect, const char* label, int fontId, bool active,
                    bool focused = false, const freeink::Icon* icon = nullptr);

void drawSegmentedControl(const GfxRenderer& renderer, const Rect& rect, const char* const* labels, int count,
                          int activeIndex, int focusedIndex = -1, int fontId = UI_10_FONT_ID);

void drawSlider(const GfxRenderer& renderer, const Rect& rect, int value, int maxVal, bool enabled = true);

void drawTogglePill(const GfxRenderer& renderer, int x, int y, bool on);
void drawCheckBadge(const GfxRenderer& renderer, int x, int y);
void drawChevronRight(const GfxRenderer& renderer, int x, int y, bool black = true);
void drawListRow(const GfxRenderer& renderer, const Rect& rowRect, const ListRowSpec& spec);
void drawBatteryIcon(const GfxRenderer& renderer, int x, int y, uint8_t pct, bool charging,
                     bool foregroundBlack = true);

// Shared BookOrbit top-bar status cluster anchor so Home and global headers align identically.
int statusBarRightX(const GfxRenderer& renderer, const Rect* horizontalBounds = nullptr);
int statusBarCenterY(const GfxRenderer& renderer);

// Right-aligned graphic status cluster: [BatteryBar] 95%  12:43 (no middle dots).
// Returns the leftmost drawn x coordinate.
int drawStatusCluster(const GfxRenderer& renderer, int rightX, int centerY, const StatusClusterSpec& spec);

}  // namespace OrbitTheme
