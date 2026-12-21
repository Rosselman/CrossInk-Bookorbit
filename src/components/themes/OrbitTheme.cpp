#include "OrbitTheme.h"

#include <GfxRenderer.h>
#include <HalClock.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "components/UiAppHelpers.h"

namespace OrbitTheme {
namespace {
constexpr int kClusterGap = 10;
constexpr int kBatteryPercentGap = 5;
constexpr int kSliderTrackHeight = 8;
constexpr int kSliderKnobDiameter = 18;
constexpr int kSliderHaloDiameter = 22;
constexpr int kSliderHorizontalPad = 10;
constexpr int kPillIconTextGap = 6;
constexpr int kPillHorizontalPad = 12;

// 6x7 charging bolt inverted against pixels under (x+8, y+2).
static const uint8_t kChargingBoltRows[7] = {
    0b000110,  //    ##
    0b001100,  //   ##
    0b011111,  //  #####
    0b000110,  //    ##
    0b001100,  //   ##
    0b011000,  //  ##
    0b100000,  // #
};

void drawCenteredLabel(const GfxRenderer& renderer, const Rect& rect, const int fontId, const char* text,
                       const bool bold, const bool black, const int maxWidth) {
  if (text == nullptr || text[0] == '\0' || maxWidth <= 0) return;
  const auto style = bold ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
  const int textWidth = renderer.getTextWidth(fontId, text, style);
  const int drawW = std::min(textWidth, maxWidth);
  const int textX = rect.x + (rect.width - drawW) / 2;
  const int textY = rect.y + (rect.height - renderer.getLineHeight(fontId)) / 2;
  drawFittedText(renderer, fontId, textX, textY, text, maxWidth, bold, black);
}
}  // namespace

SheetMetrics drawTopSheet(const GfxRenderer& renderer, const int panelBottomY, const int cornerRadius,
                          const int borderWidth, const bool showGrabber) {
  int topInset = 0;
  int rightInset = 0;
  int bottomInset = 0;
  int leftInset = 0;
  renderer.getOrientedViewableTRBL(&topInset, &rightInset, &bottomInset, &leftInset);

  const int screenW = renderer.getScreenWidth();
  const int screenH = renderer.getScreenHeight();
  const int x = leftInset;
  const int w = std::max(0, screenW - leftInset - rightInset);
  const int h = std::clamp(panelBottomY, topInset + 1, std::max(topInset + 1, screenH - bottomInset));
  if (w <= 0 || h <= 0) return {};

  const int r = std::max(0, std::min({cornerRadius, w / 2, h}));
  const int bw = std::max(1, std::min(borderWidth, r > 0 ? r : 1));

  // Solid white interior flush to y = 0 so no page pixels peek above the bezel.
  renderer.fillRoundedRect(x, 0, w, h, r, false, false, true, true, Color::White);

  // Explicit left, right, and bottom border (bypasses GfxRenderer::drawRoundedRect's
  // 2-corner vertical gap bug) with no border stroke across the flush y = 0 edge.
  if (h > r) {
    renderer.fillRect(x, 0, bw, h - r, true);
    renderer.fillRect(x + w - bw, 0, bw, h - r, true);
  }
  if (w > 2 * r) {
    renderer.fillRect(x + r, h - bw, w - 2 * r, bw, true);
  }
  if (r > 0) {
    renderer.drawArc(r, x + r, h - 1 - r, -1, 1, bw, true);
    renderer.drawArc(r, x + w - 1 - r, h - 1 - r, 1, 1, bw, true);
  }

  if (showGrabber && w > kGrabberWidth + 2 * bw) {
    const int grabberX = x + (w - kGrabberWidth) / 2;
    const int grabberY = h - bw - kGrabberInset - kGrabberHeight;
    if (grabberY >= topInset) {
      fillPill(renderer, grabberX, grabberY, kGrabberWidth, kGrabberHeight, true);
    }
  }

  const int grabberBand = showGrabber ? (bw + kGrabberInset + kGrabberHeight + kGrabberMargin) : bw;
  const int innerX = x + bw;
  const int innerW = std::max(0, w - 2 * bw);
  const int contentH = std::max(0, h - topInset - grabberBand);
  const int handleY = std::max(topInset, h - grabberBand);
  const int handleH = std::min(grabberBand, std::max(0, h - topInset));
  return SheetMetrics{Rect{x, 0, w, h}, Rect{innerX, topInset, innerW, contentH},
                      Rect{innerX, handleY, innerW, handleH}};
}

SheetMetrics drawBottomSheet(const GfxRenderer& renderer, const int panelHeight, const int cornerRadius,
                             const int borderWidth, const bool showGrabber) {
  int topInset = 0;
  int rightInset = 0;
  int bottomInset = 0;
  int leftInset = 0;
  renderer.getOrientedViewableTRBL(&topInset, &rightInset, &bottomInset, &leftInset);

  const int screenW = renderer.getScreenWidth();
  const int screenH = renderer.getScreenHeight();
  const int x = leftInset;
  const int w = std::max(0, screenW - leftInset - rightInset);
  const int h = std::clamp(panelHeight, bottomInset + 1, std::max(bottomInset + 1, screenH - topInset));
  const int y = screenH - h;
  if (w <= 0 || h <= 0) return {};

  const int r = std::max(0, std::min({cornerRadius, w / 2, h}));
  const int bw = std::max(1, std::min(borderWidth, r > 0 ? r : 1));

  renderer.fillRoundedRect(x, y, w, h, r, true, true, false, false, Color::White);

  if (h > r) {
    renderer.fillRect(x, y + r, bw, h - r, true);
    renderer.fillRect(x + w - bw, y + r, bw, h - r, true);
  }
  if (w > 2 * r) {
    renderer.fillRect(x + r, y, w - 2 * r, bw, true);
  }
  if (r > 0) {
    renderer.drawArc(r, x + r, y + r, -1, -1, bw, true);
    renderer.drawArc(r, x + w - 1 - r, y + r, 1, -1, bw, true);
  }

  if (showGrabber && w > kGrabberWidth + 2 * bw) {
    const int grabberX = x + (w - kGrabberWidth) / 2;
    const int grabberY = y + bw + kGrabberInset;
    if (grabberY + kGrabberHeight <= screenH - bottomInset) {
      fillPill(renderer, grabberX, grabberY, kGrabberWidth, kGrabberHeight, true);
    }
  }

  const int grabberBand = showGrabber ? (bw + kGrabberInset + kGrabberHeight + kGrabberMargin) : bw;
  const int innerX = x + bw;
  const int innerW = std::max(0, w - 2 * bw);
  const int contentY = y + grabberBand;
  const int contentH = std::max(0, screenH - bottomInset - contentY);
  const int handleH = std::min(grabberBand, std::max(0, screenH - bottomInset - y));
  return SheetMetrics{Rect{x, y, w, h}, Rect{innerX, contentY, innerW, contentH}, Rect{innerX, y, innerW, handleH}};
}

void drawCard(const GfxRenderer& renderer, const Rect& rect, const int radius, const int borderWidth,
              const bool filledBlack) {
  if (rect.width <= 0 || rect.height <= 0) return;
  if (filledBlack) {
    renderer.fillRoundedRect(rect.x, rect.y, rect.width, rect.height, radius, Color::Black);
    return;
  }
  renderer.fillRoundedRect(rect.x, rect.y, rect.width, rect.height, radius, Color::White);
  if (borderWidth > 0) {
    renderer.drawRoundedRect(rect.x, rect.y, rect.width, rect.height, borderWidth, radius, true);
  }
}

// How far in from either end a pill's row starts: the first pixel whose centre falls in the
// end's half circle, counted in half pixels so that odd and even heights both stay exact.
int pillInset(const int height, const int row) {
  const int dy = 2 * row + 1 - height;
  int inset = 0;
  for (; inset < height / 2; inset++) {
    const int dx = height - 2 * inset - 1;
    if (dx * dx + dy * dy <= height * height) break;
  }
  return inset;
}

void fillPill(const GfxRenderer& renderer, const int x, const int y, const int width, const int height,
              const bool state) {
  if (width <= 0 || height <= 0) return;
  for (int row = 0; row < height; row++) {
    const int inset = std::min(pillInset(height, row), width / 2);
    renderer.fillRect(x + inset, y + row, width - 2 * inset, 1, state);
  }
}

// A one-pixel outline: each row of the pill, less the pill one pixel inside it.
void drawPill(const GfxRenderer& renderer, const int x, const int y, const int width, const int height,
              const bool state) {
  if (width <= 0 || height <= 0) return;
  for (int row = 0; row < height; row++) {
    const int outer = std::min(pillInset(height, row), width / 2);
    if (row == 0 || row == height - 1) {
      renderer.fillRect(x + outer, y + row, width - 2 * outer, 1, state);
      continue;
    }
    const int inner = 1 + std::min(pillInset(height - 2, row - 1), (width - 2) / 2);
    const int edge = std::max(1, inner - outer);
    renderer.fillRect(x + outer, y + row, edge, 1, state);
    renderer.fillRect(x + width - outer - edge, y + row, edge, 1, state);
  }
}

void drawProgressBar(const GfxRenderer& renderer, const int x, const int y, const int width, const int height,
                     const float fraction, const bool black) {
  if (width <= 2 || height <= 2) return;
  drawPill(renderer, x, y, width, height, black);
  const float clamped = std::clamp(fraction, 0.0f, 1.0f);
  if (clamped <= 0.0f) return;
  const int fill = std::max(height, static_cast<int>(static_cast<float>(width - 2) * clamped + 0.5f));
  fillPill(renderer, x + 1, y + 1, std::min(fill, width - 2), height - 2, black);
}

void drawFocusRing(const GfxRenderer& renderer, const Rect& rect, const int radius, const int outset,
                   const bool state) {
  if (rect.width <= 0 || rect.height <= 0) return;
  renderer.drawRoundedRect(rect.x - outset, rect.y - outset, rect.width + 2 * outset, rect.height + 2 * outset,
                           kFocusRingWidth, radius + outset, state);
}

void drawDottedFrame(const GfxRenderer& renderer, const Rect& rect) {
  if (rect.width <= 4 || rect.height <= 4) return;
  for (int x = rect.x + 2; x < rect.x + rect.width - 2; x += kDotStride) {
    renderer.drawPixel(x, rect.y);
    renderer.drawPixel(x, rect.y + rect.height - 1);
  }
  for (int y = rect.y + 2; y < rect.y + rect.height - 2; y += kDotStride) {
    renderer.drawPixel(rect.x, y);
    renderer.drawPixel(rect.x + rect.width - 1, y);
  }
}

const char* fitText(const GfxRenderer& renderer, const int fontId, const char* text, const int maxWidth, char* out,
                    const size_t outSize, const bool bold) {
  if (out != nullptr && outSize > 0) out[0] = '\0';
  if (text == nullptr || text[0] == '\0' || maxWidth <= 0) return "";
  const auto style = bold ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
  if (renderer.getTextWidth(fontId, text, style) <= maxWidth) return text;

  static constexpr char kEllipsis[] = "\xe2\x80\xa6";
  constexpr size_t kEllipsisLen = 3;
  if (out == nullptr || outSize <= kEllipsisLen + 1) return "";

  size_t len = std::min(std::strlen(text), outSize - kEllipsisLen - 1);
  while (len > 0 && (static_cast<uint8_t>(text[len]) & 0xC0) == 0x80) --len;
  std::memcpy(out, text, len);

  while (len > 0) {
    std::memcpy(out + len, kEllipsis, kEllipsisLen + 1);
    if (renderer.getTextWidth(fontId, out, style) <= maxWidth) return out;
    --len;
    while (len > 0 && (static_cast<uint8_t>(out[len]) & 0xC0) == 0x80) --len;
  }
  if (renderer.getTextWidth(fontId, kEllipsis, style) <= maxWidth) {
    std::memcpy(out, kEllipsis, kEllipsisLen + 1);
    return out;
  }
  out[0] = '\0';
  return "";
}

void drawFittedText(const GfxRenderer& renderer, const int fontId, const int x, const int y, const char* text,
                    const int maxWidth, const bool bold, const bool black) {
  if (text == nullptr || text[0] == '\0' || maxWidth <= 0) return;
  char buf[128];
  const char* fitted = fitText(renderer, fontId, text, maxWidth, buf, sizeof(buf), bold);
  if (fitted[0] == '\0') return;
  const auto style = bold ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
  renderer.drawText(fontId, x, y, fitted, black, style);
}

void drawPillButton(const GfxRenderer& renderer, const Rect& rect, const char* label, const int fontId,
                    const bool active, const bool focused, const freeink::Icon* icon) {
  if (rect.width <= 0 || rect.height <= 0) return;
  if (active) {
    fillPill(renderer, rect.x, rect.y, rect.width, rect.height, true);
  } else {
    fillPill(renderer, rect.x, rect.y, rect.width, rect.height, false);
    drawPill(renderer, rect.x, rect.y, rect.width, rect.height, true);
  }

  const bool textBlack = !active;
  const bool hasLabel = label != nullptr && label[0] != '\0';
  const int maxInnerW = std::max(0, rect.width - 2 * kPillHorizontalPad);
  if (icon != nullptr && !hasLabel) {
    drawLucideIcon(renderer, *icon, rect.x + (rect.width - icon->w) / 2, rect.y + (rect.height - icon->h) / 2,
                   textBlack);
  } else if (icon != nullptr) {
    const auto style = active ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
    const int labelMaxW = std::max(0, maxInnerW - icon->w - kPillIconTextGap);
    const int drawnLabelW = std::min(renderer.getTextWidth(fontId, label, style), labelMaxW);
    const int totalW = icon->w + kPillIconTextGap + drawnLabelW;
    const int startX = rect.x + (rect.width - totalW) / 2;
    drawLucideIcon(renderer, *icon, startX, rect.y + (rect.height - icon->h) / 2, textBlack);
    const int textY = rect.y + (rect.height - renderer.getLineHeight(fontId)) / 2;
    drawFittedText(renderer, fontId, startX + icon->w + kPillIconTextGap, textY, label, labelMaxW, active, textBlack);
  } else {
    drawCenteredLabel(renderer, rect, fontId, label, active, textBlack, maxInnerW);
  }

  if (focused) {
    drawFocusRing(renderer, rect, rect.height / 2, 3, true);
  }
}

void drawSegmentedControl(const GfxRenderer& renderer, const Rect& rect, const char* const* labels, const int count,
                          const int activeIndex, const int focusedIndex, const int fontId) {
  if (labels == nullptr || count <= 0 || rect.width <= 4 || rect.height <= 4) return;
  fillPill(renderer, rect.x, rect.y, rect.width, rect.height, false);
  drawPill(renderer, rect.x, rect.y, rect.width, rect.height, true);

  const int innerX = rect.x + 1;
  const int innerY = rect.y + 1;
  const int innerW = rect.width - 2;
  const int innerH = rect.height - 2;
  const int segW = innerW / count;
  constexpr int kActiveInset = 2;

  for (int i = 0; i < count; ++i) {
    const int sx = innerX + i * segW;
    const int sw = (i == count - 1) ? (innerX + innerW - sx) : segW;
    const Rect segRect{sx, innerY, sw, innerH};
    const bool active = i == activeIndex;
    if (active) {
      fillPill(renderer, sx + kActiveInset, innerY + kActiveInset, std::max(0, sw - 2 * kActiveInset),
               std::max(0, innerH - 2 * kActiveInset), true);
    } else if (i > 0 && i - 1 != activeIndex) {
      const int dividerH = innerH / 2;
      renderer.fillRect(sx, innerY + (innerH - dividerH) / 2, 1, dividerH, true);
    }
    drawCenteredLabel(renderer, segRect, fontId, labels[i], active, !active, std::max(0, sw - 10));
    if (i == focusedIndex) {
      drawFocusRing(renderer, segRect, innerH / 2, 1, true);
    }
  }
}

void drawSlider(const GfxRenderer& renderer, const Rect& rect, const int value, const int maxVal, const bool enabled) {
  if (rect.width <= 0 || rect.height <= 0) return;
  const int safeMax = maxVal > 0 ? maxVal : 1;
  const int clamped = std::clamp(value, 0, safeMax);
  const int hPad = rect.width > 2 * kSliderHorizontalPad ? kSliderHorizontalPad : 0;
  const int trackX = rect.x + hPad;
  const int trackW = std::max(1, rect.width - 2 * hPad);
  const int trackY = rect.y + (rect.height - kSliderTrackHeight) / 2;

  // Unfilled rounded trough: subtle LightGray checkerboard + 1-px pill outline.
  renderer.fillRoundedRect(trackX, trackY, trackW, kSliderTrackHeight, kSliderTrackHeight / 2, Color::LightGray);
  drawPill(renderer, trackX, trackY, trackW, kSliderTrackHeight, true);

  const int travelPx = static_cast<int>((static_cast<int64_t>(trackW) * clamped + safeMax / 2) / safeMax);
  if (enabled && clamped > 0 && trackW > 2) {
    const int fillW = std::min(trackW, std::max(kSliderTrackHeight, travelPx));
    fillPill(renderer, trackX, trackY, fillW, kSliderTrackHeight, true);
  }

  const int knobCenterX = trackX + travelPx;
  const int knobCenterY = rect.y + rect.height / 2;
  fillPill(renderer, knobCenterX - kSliderHaloDiameter / 2, knobCenterY - kSliderHaloDiameter / 2, kSliderHaloDiameter,
           kSliderHaloDiameter, false);
  if (enabled) {
    fillPill(renderer, knobCenterX - kSliderKnobDiameter / 2, knobCenterY - kSliderKnobDiameter / 2,
             kSliderKnobDiameter, kSliderKnobDiameter, true);
  } else {
    drawPill(renderer, knobCenterX - kSliderKnobDiameter / 2, knobCenterY - kSliderKnobDiameter / 2,
             kSliderKnobDiameter, kSliderKnobDiameter, true);
  }
}

void drawTogglePill(const GfxRenderer& renderer, const int x, const int y, const bool on) {
  constexpr int kKnobSize = 14;
  constexpr int kKnobPad = 4;
  if (on) {
    fillPill(renderer, x, y, kToggleWidth, kToggleHeight, true);
    fillPill(renderer, x + kToggleWidth - kKnobPad - kKnobSize, y + kKnobPad, kKnobSize, kKnobSize, false);
  } else {
    fillPill(renderer, x, y, kToggleWidth, kToggleHeight, false);
    drawPill(renderer, x, y, kToggleWidth, kToggleHeight, true);
    fillPill(renderer, x + kKnobPad, y + kKnobPad, kKnobSize, kKnobSize, true);
  }
}

void drawCheckBadge(const GfxRenderer& renderer, const int x, const int y) {
  fillPill(renderer, x, y, kCheckBadgeSize, kCheckBadgeSize, true);
  // Crisp 2-px white checkmark inside the 20x20 black badge.
  renderer.drawLine(x + 5, y + 10, x + 8, y + 13, false);
  renderer.drawLine(x + 5, y + 11, x + 8, y + 14, false);
  renderer.drawLine(x + 8, y + 13, x + 15, y + 6, false);
  renderer.drawLine(x + 8, y + 14, x + 15, y + 7, false);
}

void drawChevronRight(const GfxRenderer& renderer, const int x, const int y, const bool black) {
  renderer.drawLine(x, y, x + 5, y + 5, black);
  renderer.drawLine(x + 1, y, x + 6, y + 5, black);
  renderer.drawLine(x + 5, y + 6, x, y + 11, black);
  renderer.drawLine(x + 6, y + 6, x + 1, y + 11, black);
}

void drawListRow(const GfxRenderer& renderer, const Rect& rowRect, const ListRowSpec& spec) {
  if (rowRect.width <= 0 || rowRect.height <= 0) return;
  constexpr int kRowPadX = 12;
  constexpr int kValGap = 10;

  if (spec.drawTopDivider) {
    renderer.fillRect(rowRect.x + kRowPadX, rowRect.y, std::max(0, rowRect.width - 2 * kRowPadX), 1, true);
  }
  if (spec.focused) {
    renderer.drawRoundedRect(rowRect.x + 4, rowRect.y + 2, std::max(0, rowRect.width - 8),
                             std::max(0, rowRect.height - 4), 2, 8, true);
  }

  int rightX = rowRect.x + rowRect.width - kRowPadX;
  const int midY = rowRect.y + rowRect.height / 2;
  if (spec.isToggle) {
    rightX -= kToggleWidth;
    drawTogglePill(renderer, rightX, midY - kToggleHeight / 2, spec.toggleOn);
    rightX -= kValGap;
  } else {
    if (spec.chevron) {
      rightX -= 7;
      drawChevronRight(renderer, rightX, midY - 6, true);
      rightX -= kValGap;
    }
    if (spec.checked) {
      rightX -= kCheckBadgeSize;
      drawCheckBadge(renderer, rightX, midY - kCheckBadgeSize / 2);
      rightX -= kValGap;
    }
  }

  const int leftX = rowRect.x + kRowPadX;
  int availW = std::max(0, rightX - leftX);
  const bool labelBold = spec.focused || spec.checked;
  const bool hasValue = !spec.isToggle && !spec.checked && spec.value != nullptr && spec.value[0] != '\0';
  if (hasValue && availW > 0) {
    const auto labelStyle = labelBold ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
    const int labelFullW = spec.label != nullptr ? renderer.getTextWidth(spec.labelFontId, spec.label, labelStyle) : 0;
    const int valFullW = renderer.getTextWidth(spec.valueFontId, spec.value, EpdFontFamily::REGULAR);
    const int usableW = std::max(0, availW - kValGap);
    const int minLabelShare = usableW * 55 / 100;
    const int maxValW = std::min(valFullW, std::max(usableW - std::min(labelFullW, minLabelShare), usableW / 3));
    const int drawnValW = std::min(valFullW, maxValW);
    const int valX = rightX - drawnValW;
    const int valY = rowRect.y + (rowRect.height - renderer.getLineHeight(spec.valueFontId)) / 2;
    drawFittedText(renderer, spec.valueFontId, valX, valY, spec.value, maxValW, false, true);
    availW = std::max(0, valX - kValGap - leftX);
  }

  if (spec.label != nullptr && spec.label[0] != '\0' && availW > 0) {
    const int labelY = rowRect.y + (rowRect.height - renderer.getLineHeight(spec.labelFontId)) / 2;
    drawFittedText(renderer, spec.labelFontId, leftX, labelY, spec.label, availW, labelBold, true);
  }

  if (!spec.enabled && rowRect.width > 4 && rowRect.height > 2) {
    namespace fui = freeink::ui;
    static constexpr uint8_t dimMask[] = {0x80, 0x40};
    fui::GfxRendererTarget target(renderer);
    target.bitmap(fui::Rect{static_cast<int16_t>(rowRect.x + 2), static_cast<int16_t>(rowRect.y + 1),
                            static_cast<int16_t>(rowRect.width - 4), static_cast<int16_t>(rowRect.height - 2)},
                  fui::BitmapRef{dimMask, 2, 2, fui::BitmapFormat::BW1}, fui::BitmapMode::Tile,
                  fui::Paint::solid(fui::Color::White));
  }
}

void drawBatteryIcon(const GfxRenderer& renderer, const int x, const int y, const uint8_t pct, const bool charging,
                     const bool foregroundBlack) {
  renderer.fillRoundedRect(x, y, kBatteryBodyWidth, kBatteryHeight, 2, foregroundBlack ? Color::White : Color::Black);
  renderer.drawRoundedRect(x, y, kBatteryBodyWidth, kBatteryHeight, 1, 2, foregroundBlack);
  renderer.fillRect(x + kBatteryBodyWidth, y + (kBatteryHeight - kBatteryNubHeight) / 2, kBatteryNubWidth,
                    kBatteryNubHeight, foregroundBlack);

  const int clamped = std::min<int>(pct, 100);
  constexpr int kMaxFillW = kBatteryBodyWidth - 4;
  constexpr int kFillH = kBatteryHeight - 4;
  const int fillW = clamped > 0 ? std::max(1, (kMaxFillW * clamped + 50) / 100) : 0;
  if (fillW > 0) {
    renderer.fillRect(x + 2, y + 2, fillW, kFillH, foregroundBlack);
  }
  if (charging) {
    for (int row = 0; row < 7; ++row) {
      const uint8_t bits = kChargingBoltRows[row];
      for (int col = 0; col < 6; ++col) {
        if ((bits & (1u << (5 - col))) == 0) continue;
        const int px = x + 8 + col;
        const int py = y + 2 + row;
        renderer.drawPixel(px, py, !renderer.isPixelBlack(px, py));
      }
    }
  }
}

int statusBarRightX(const GfxRenderer& renderer, const Rect* horizontalBounds) {
  int topInset = 0;
  int rightInset = 0;
  int bottomInset = 0;
  int leftInset = 0;
  renderer.getOrientedViewableTRBL(&topInset, &rightInset, &bottomInset, &leftInset);
  const auto corners = renderer.getViewableInsets().corners(static_cast<unsigned>(renderer.getOrientation()));
  int rightX = renderer.getScreenWidth() - std::max({rightInset, static_cast<int>(corners[1]), kMargin});
  if (horizontalBounds != nullptr) {
    rightX = std::min(rightX, horizontalBounds->x + horizontalBounds->width - kMargin);
  }
  return rightX;
}

int statusBarCenterY(const GfxRenderer& renderer) {
  int topInset = 0;
  int rightInset = 0;
  int bottomInset = 0;
  int leftInset = 0;
  renderer.getOrientedViewableTRBL(&topInset, &rightInset, &bottomInset, &leftInset);
  const int titleY = kTopBarTitleRowTop + UITheme::getTopStatusBarInset(renderer);
  return topInset + std::max(10, (titleY - topInset) / 2);
}

int drawStatusCluster(const GfxRenderer& renderer, const int rightX, const int centerY, const StatusClusterSpec& spec) {
  int cursorX = rightX;
  bool drewAny = false;
  const int textY = centerY - renderer.getLineHeight(UI_10_FONT_ID) / 2;

  if (spec.showClock) {
    char clockBuf[16] = {};
    const char* clockText = nullptr;
    if (spec.clockText != nullptr && spec.clockText[0] != '\0') {
      clockText = spec.clockText;
    } else if (halClock.formatCurrentTime(clockBuf, sizeof(clockBuf), spec.utcOffsetQ, spec.use12Hour)) {
      clockText = clockBuf;
    }
    if (clockText != nullptr && clockText[0] != '\0') {
      const int clockW = renderer.getTextWidth(UI_10_FONT_ID, clockText, EpdFontFamily::BOLD);
      cursorX -= clockW;
      renderer.drawText(UI_10_FONT_ID, cursorX, textY, clockText, true, EpdFontFamily::BOLD);
      drewAny = true;
    }
  }

  if (spec.showBatteryIcon || spec.showBatteryPercent) {
    if (drewAny) cursorX -= kClusterGap;
    if (spec.showBatteryPercent) {
      char pctBuf[8];
      snprintf(pctBuf, sizeof(pctBuf), "%u%%", static_cast<unsigned>(std::min<uint8_t>(spec.batteryPercent, 100)));
      const int pctW = renderer.getTextWidth(UI_10_FONT_ID, pctBuf, EpdFontFamily::REGULAR);
      cursorX -= pctW;
      renderer.drawText(UI_10_FONT_ID, cursorX, textY, pctBuf, true, EpdFontFamily::REGULAR);
      if (spec.showBatteryIcon) cursorX -= kBatteryPercentGap;
    }
    if (spec.showBatteryIcon) {
      cursorX -= kBatteryTotalWidth;
      drawBatteryIcon(renderer, cursorX, centerY - kBatteryHeight / 2, spec.batteryPercent, spec.batteryCharging);
    }
  }

  return cursorX;
}

}  // namespace OrbitTheme
