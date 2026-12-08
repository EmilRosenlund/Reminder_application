// ui.h - Direct2D / DirectWrite palette + drawing helpers.
#pragma once

#include "core.h"

namespace theme {
inline constexpr uint32_t Bg = 0x0F1319;
inline constexpr uint32_t BgDeep = 0x0A0D12;
inline constexpr uint32_t BgElevated = 0x171C25;
inline constexpr uint32_t Card = 0x1C222C;
inline constexpr uint32_t CardHover = 0x242C39;
inline constexpr uint32_t Field = 0x11161E;
inline constexpr uint32_t Stroke = 0x2B3342;
inline constexpr uint32_t Text = 0xF2F5FA;
inline constexpr uint32_t Muted = 0x9BA7B9;
inline constexpr uint32_t Faint = 0x687384;
inline constexpr uint32_t Accent = 0x5B8CFF;
inline constexpr uint32_t Accent2 = 0x8B5CF6;
inline constexpr uint32_t AccentDim = 0x2B4E86;
inline constexpr uint32_t Good = 0x2FBF7F;
inline constexpr uint32_t Danger = 0xE5484D;
}  // namespace theme

namespace ui {

ID2D1Factory* Factory();
IDWriteFactory* DWrite();
void Shutdown();

D2D1_COLOR_F Col(uint32_t rgb, float a = 1.0f);
D2D1_COLOR_F Alpha(const D2D1_COLOR_F& c, float a);
D2D1_COLOR_F Mix(const D2D1_COLOR_F& a, const D2D1_COLOR_F& b, float t);

IDWriteTextFormat* Fmt(float sizeDip, DWRITE_FONT_WEIGHT weight = DWRITE_FONT_WEIGHT_NORMAL,
                       DWRITE_TEXT_ALIGNMENT ha = DWRITE_TEXT_ALIGNMENT_LEADING,
                       bool wrap = false);

void Text(ID2D1RenderTarget* rt, const std::wstring& s, const D2D1_RECT_F& r, float size,
          const D2D1_COLOR_F& c, DWRITE_FONT_WEIGHT weight = DWRITE_FONT_WEIGHT_NORMAL,
          DWRITE_TEXT_ALIGNMENT ha = DWRITE_TEXT_ALIGNMENT_LEADING,
          DWRITE_PARAGRAPH_ALIGNMENT va = DWRITE_PARAGRAPH_ALIGNMENT_CENTER, bool wrap = false);

float TextW(const std::wstring& s, float size,
            DWRITE_FONT_WEIGHT weight = DWRITE_FONT_WEIGHT_NORMAL);

void Round(ID2D1RenderTarget* rt, const D2D1_RECT_F& r, float radius, const D2D1_COLOR_F& c);
// Rounded rect filled with a linear gradient (vertical unless horizontal is true).
void RoundGradient(ID2D1RenderTarget* rt, const D2D1_RECT_F& r, float radius,
                   const D2D1_COLOR_F& from, const D2D1_COLOR_F& to, bool horizontal = false);
// Soft radial glow (fake bloom for accents / critical states).
void Glow(ID2D1RenderTarget* rt, float cx, float cy, float radius, const D2D1_COLOR_F& c);
void RoundLine(ID2D1RenderTarget* rt, const D2D1_RECT_F& r, float radius, const D2D1_COLOR_F& c,
               float width = 1.0f);
void Circle(ID2D1RenderTarget* rt, float cx, float cy, float radius, const D2D1_COLOR_F& c);
void Rect(ID2D1RenderTarget* rt, const D2D1_RECT_F& r, const D2D1_COLOR_F& c);
void Line(ID2D1RenderTarget* rt, float x1, float y1, float x2, float y2, const D2D1_COLOR_F& c,
          float width = 1.0f);

// Rounded label chip; returns the width it consumed.
float Tag(ID2D1RenderTarget* rt, float x, float y, const std::wstring& text, float size,
          const D2D1_COLOR_F& fg, const D2D1_COLOR_F& bg);

bool Inside(const D2D1_RECT_F& r, float x, float y);

}  // namespace ui
