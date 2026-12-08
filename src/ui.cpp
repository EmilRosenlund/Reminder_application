#include "ui.h"

#include <map>
#include <tuple>

namespace ui {

namespace {

ComPtr<ID2D1Factory> g_d2d;
ComPtr<IDWriteFactory> g_dw;

struct FormatKey {
    int size100;
    int weight;
    int align;
    int wrap;
    bool operator<(const FormatKey& o) const {
        return std::tie(size100, weight, align, wrap) <
               std::tie(o.size100, o.weight, o.align, o.wrap);
    }
};

std::map<FormatKey, ComPtr<IDWriteTextFormat>>& Formats() {
    static std::map<FormatKey, ComPtr<IDWriteTextFormat>> cache;
    return cache;
}

ComPtr<ID2D1SolidColorBrush> Brush(ID2D1RenderTarget* rt, const D2D1_COLOR_F& c) {
    ComPtr<ID2D1SolidColorBrush> b;
    rt->CreateSolidColorBrush(c, &b);
    return b;
}

}  // namespace

ID2D1Factory* Factory() {
    if (!g_d2d) {
        D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, g_d2d.GetAddressOf());
    }
    return g_d2d.Get();
}

IDWriteFactory* DWrite() {
    if (!g_dw) {
        DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                            reinterpret_cast<IUnknown**>(g_dw.GetAddressOf()));
    }
    return g_dw.Get();
}

void Shutdown() {
    Formats().clear();
    g_dw.Reset();
    g_d2d.Reset();
}

D2D1_COLOR_F Col(uint32_t rgb, float a) {
    return D2D1::ColorF(rgb, a);
}

D2D1_COLOR_F Alpha(const D2D1_COLOR_F& c, float a) {
    return D2D1::ColorF(c.r, c.g, c.b, a);
}

D2D1_COLOR_F Mix(const D2D1_COLOR_F& a, const D2D1_COLOR_F& b, float t) {
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    return D2D1::ColorF(a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t,
                        a.a + (b.a - a.a) * t);
}

IDWriteTextFormat* Fmt(float sizeDip, DWRITE_FONT_WEIGHT weight, DWRITE_TEXT_ALIGNMENT ha,
                       bool wrap) {
    FormatKey key{(int)std::lround(sizeDip * 100.0f), (int)weight, (int)ha, wrap ? 1 : 0};
    auto it = Formats().find(key);
    if (it != Formats().end()) return it->second.Get();

    ComPtr<IDWriteTextFormat> fmt;
    if (FAILED(DWrite()->CreateTextFormat(L"Segoe UI Variable Text", nullptr, weight,
                                          DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                                          sizeDip, L"en-us", &fmt))) {
        DWrite()->CreateTextFormat(L"Segoe UI", nullptr, weight, DWRITE_FONT_STYLE_NORMAL,
                                   DWRITE_FONT_STRETCH_NORMAL, sizeDip, L"en-us", &fmt);
    }
    if (!fmt) return nullptr;

    fmt->SetTextAlignment(ha);
    fmt->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    fmt->SetWordWrapping(wrap ? DWRITE_WORD_WRAPPING_WRAP : DWRITE_WORD_WRAPPING_NO_WRAP);

    if (!wrap) {
        DWRITE_TRIMMING trimming{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
        ComPtr<IDWriteInlineObject> sign;
        if (SUCCEEDED(DWrite()->CreateEllipsisTrimmingSign(fmt.Get(), &sign))) {
            fmt->SetTrimming(&trimming, sign.Get());
        }
    }

    Formats()[key] = fmt;
    return Formats()[key].Get();
}

void Text(ID2D1RenderTarget* rt, const std::wstring& s, const D2D1_RECT_F& r, float size,
          const D2D1_COLOR_F& c, DWRITE_FONT_WEIGHT weight, DWRITE_TEXT_ALIGNMENT ha,
          DWRITE_PARAGRAPH_ALIGNMENT va, bool wrap) {
    if (s.empty()) return;
    IDWriteTextFormat* fmt = Fmt(size, weight, ha, wrap);
    if (!fmt) return;
    fmt->SetParagraphAlignment(va);
    auto brush = Brush(rt, c);
    if (!brush) return;

    if (wrap) {
        rt->DrawTextW(s.c_str(), (UINT32)s.size(), fmt, r, brush.Get());
    } else {
        rt->PushAxisAlignedClip(r, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        rt->DrawTextW(s.c_str(), (UINT32)s.size(), fmt, r, brush.Get());
        rt->PopAxisAlignedClip();
    }
}

float TextW(const std::wstring& s, float size, DWRITE_FONT_WEIGHT weight) {
    if (s.empty()) return 0.0f;
    IDWriteTextFormat* fmt = Fmt(size, weight);
    if (!fmt) return 0.0f;
    ComPtr<IDWriteTextLayout> layout;
    if (FAILED(DWrite()->CreateTextLayout(s.c_str(), (UINT32)s.size(), fmt, 20000.0f, 2000.0f,
                                          &layout)))
        return 0.0f;
    DWRITE_TEXT_METRICS m{};
    layout->GetMetrics(&m);
    return m.widthIncludingTrailingWhitespace;
}

void Round(ID2D1RenderTarget* rt, const D2D1_RECT_F& r, float radius, const D2D1_COLOR_F& c) {
    auto b = Brush(rt, c);
    if (!b) return;
    if (radius <= 0.01f) {
        rt->FillRectangle(r, b.Get());
    } else {
        rt->FillRoundedRectangle(D2D1::RoundedRect(r, radius, radius), b.Get());
    }
}

void RoundGradient(ID2D1RenderTarget* rt, const D2D1_RECT_F& r, float radius,
                   const D2D1_COLOR_F& from, const D2D1_COLOR_F& to, bool horizontal) {
    if (r.right <= r.left || r.bottom <= r.top) return;

    D2D1_GRADIENT_STOP stops[2] = {{0.0f, from}, {1.0f, to}};
    ComPtr<ID2D1GradientStopCollection> collection;
    if (FAILED(rt->CreateGradientStopCollection(stops, 2, &collection)) || !collection) return;

    D2D1_POINT_2F p0 = D2D1::Point2F(r.left, r.top);
    D2D1_POINT_2F p1 = horizontal ? D2D1::Point2F(r.right, r.top)
                                  : D2D1::Point2F(r.left, r.bottom);
    ComPtr<ID2D1LinearGradientBrush> brush;
    if (FAILED(rt->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(p0, p1),
                                             collection.Get(), &brush)) ||
        !brush)
        return;

    if (radius <= 0.01f) {
        rt->FillRectangle(r, brush.Get());
        return;
    }
    ComPtr<ID2D1RoundedRectangleGeometry> geo;
    if (SUCCEEDED(Factory()->CreateRoundedRectangleGeometry(D2D1::RoundedRect(r, radius, radius),
                                                            &geo)) &&
        geo) {
        rt->FillGeometry(geo.Get(), brush.Get());
    }
}

void Glow(ID2D1RenderTarget* rt, float cx, float cy, float radius, const D2D1_COLOR_F& c) {
    if (radius <= 0.0f) return;
    D2D1_GRADIENT_STOP stops[2] = {{0.0f, c}, {1.0f, Alpha(c, 0.0f)}};
    ComPtr<ID2D1GradientStopCollection> collection;
    if (FAILED(rt->CreateGradientStopCollection(stops, 2, &collection)) || !collection) return;

    ComPtr<ID2D1RadialGradientBrush> brush;
    D2D1_RADIAL_GRADIENT_BRUSH_PROPERTIES props =
        D2D1::RadialGradientBrushProperties(D2D1::Point2F(cx, cy), D2D1::Point2F(0, 0), radius,
                                            radius);
    if (FAILED(rt->CreateRadialGradientBrush(props, collection.Get(), &brush)) || !brush) return;
    rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), radius, radius), brush.Get());
}

void RoundLine(ID2D1RenderTarget* rt, const D2D1_RECT_F& r, float radius, const D2D1_COLOR_F& c,
               float width) {
    auto b = Brush(rt, c);
    if (!b) return;
    if (radius <= 0.01f) {
        rt->DrawRectangle(r, b.Get(), width);
    } else {
        rt->DrawRoundedRectangle(D2D1::RoundedRect(r, radius, radius), b.Get(), width);
    }
}

void Circle(ID2D1RenderTarget* rt, float cx, float cy, float radius, const D2D1_COLOR_F& c) {
    auto b = Brush(rt, c);
    if (!b) return;
    rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), radius, radius), b.Get());
}

void Rect(ID2D1RenderTarget* rt, const D2D1_RECT_F& r, const D2D1_COLOR_F& c) {
    auto b = Brush(rt, c);
    if (!b) return;
    rt->FillRectangle(r, b.Get());
}

void Line(ID2D1RenderTarget* rt, float x1, float y1, float x2, float y2, const D2D1_COLOR_F& c,
          float width) {
    auto b = Brush(rt, c);
    if (!b) return;
    rt->DrawLine(D2D1::Point2F(x1, y1), D2D1::Point2F(x2, y2), b.Get(), width);
}

// Small rounded tag; returns the width it consumed.
float Tag(ID2D1RenderTarget* rt, float x, float y, const std::wstring& text, float size,
          const D2D1_COLOR_F& fg, const D2D1_COLOR_F& bg) {
    float width = TextW(text, size, DWRITE_FONT_WEIGHT_BOLD) + 16.0f;
    D2D1_RECT_F r = D2D1::RectF(x, y, x + width, y + 20.0f);
    Round(rt, r, 6.0f, bg);
    Text(rt, text, r, size, fg, DWRITE_FONT_WEIGHT_BOLD, DWRITE_TEXT_ALIGNMENT_CENTER);
    return width;
}

bool Inside(const D2D1_RECT_F& r, float x, float y) {
    return x >= r.left && x <= r.right && y >= r.top && y <= r.bottom;
}

}  // namespace ui
