#include "deadline_picker.h"

#include "ui.h"

#include <ctime>

namespace {

constexpr int kW = 384;
constexpr int kH = 472;
constexpr int kPad = 20;
constexpr int kCellW = 49;
constexpr int kCellH = 38;
constexpr int kGridTop = 146;
constexpr int kDays = 100;  // day-cell hit ids are kDays + index

const wchar_t* kMonthNames[] = {L"January", L"February", L"March",     L"April",
                                L"May",     L"June",     L"July",      L"August",
                                L"September", L"October", L"November", L"December"};
const wchar_t* kWeekdays[] = {L"Mo", L"Tu", L"We", L"Th", L"Fr", L"Sa", L"Su"};

int64_t RoundUpQuarter(int64_t ts) {
    const int64_t q = 900;  // 15 min
    return ((ts + q - 1) / q) * q;
}

int64_t MakeLocal(int y, int mo, int d, int hh, int mm) {
    tm t{};
    t.tm_year = y - 1900;
    t.tm_mon = mo - 1;
    t.tm_mday = d;
    t.tm_hour = hh;
    t.tm_min = mm;
    t.tm_sec = 0;
    t.tm_isdst = -1;
    return (int64_t)_mktime64(&t);
}

int DaysInMonth(int y, int m) {
    static const int days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (m < 1 || m > 12) return 30;
    if (m == 2 && ((y % 4 == 0 && y % 100 != 0) || (y % 400 == 0))) return 29;
    return days[m - 1];
}

int FirstWeekdayMon(int y, int m) {
    tm t{};
    t.tm_year = y - 1900;
    t.tm_mon = m - 1;
    t.tm_mday = 1;
    t.tm_hour = 12;
    t.tm_isdst = -1;
    _mktime64(&t);
    return (t.tm_wday + 6) % 7;  // 0 = Monday
}

void SplitLocal(int64_t ts, int& y, int& mo, int& d, int& hh, int& mm) {
    time_t t = (time_t)ts;
    tm l{};
    _localtime64_s(&l, &t);
    y = l.tm_year + 1900;
    mo = l.tm_mon + 1;
    d = l.tm_mday;
    hh = l.tm_hour;
    mm = l.tm_min;
}

void DrawChoice(ID2D1RenderTarget* rt, const D2D1_RECT_F& r, const std::wstring& label, bool hot) {
    ui::Round(rt, r, 9.0f, ui::Col(hot ? 0x2C3546 : 0x1B2230));
    ui::RoundLine(rt, r, 9.0f, ui::Col(theme::Stroke, hot ? 1.0f : 0.7f), 1.0f);
    ui::Text(rt, label, r, 10.5f, ui::Col(hot ? theme::Text : 0xB8C4D6),
             DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_TEXT_ALIGNMENT_CENTER);
}

void DrawNav(ID2D1RenderTarget* rt, const D2D1_RECT_F& r, const wchar_t* glyph, bool hot) {
    ui::Round(rt, r, 8.0f, ui::Col(hot ? 0x2C3546 : 0x171D27));
    ui::Text(rt, glyph, r, 16.0f, ui::Col(hot ? theme::Text : theme::Muted),
             DWRITE_FONT_WEIGHT_NORMAL, DWRITE_TEXT_ALIGNMENT_CENTER);
}

}  // namespace

bool DeadlinePicker::Init(ApplyFn onApply) {
    onApply_ = std::move(onApply);
    if (!Create(kW, kH, WS_EX_NOACTIVATE, true)) return false;
    Hide();
    return true;
}

void DeadlinePicker::Open(int64_t current, const RECT& anchorPx) {
    pending_ = current > 0 ? current : RoundUpQuarter(core::NowUnix() + 3600);
    SetView(pending_);
    hover_ = 0;

    RECT wa{};
    ::SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    int x = anchorPx.left;
    int y = anchorPx.bottom + 8;
    if (x + WidthPx() > wa.right - 8) x = wa.right - 8 - WidthPx();
    if (x < wa.left + 8) x = wa.left + 8;
    if (y + HeightPx() > wa.bottom - 8) y = anchorPx.top - HeightPx() - 8;
    if (y < wa.top + 8) y = wa.top + 8;

    SetPosPx(x, y);
    Show();
    ::SetCapture(hwnd());
    Repaint();
}

void DeadlinePicker::SetView(int64_t ts) {
    int y = 1970, mo = 1, d = 1, hh = 0, mm = 0;
    SplitLocal(ts, y, mo, d, hh, mm);
    viewYear_ = y;
    viewMonth_ = mo;
}

void DeadlinePicker::ShiftMonth(int delta) {
    viewMonth_ += delta;
    while (viewMonth_ > 12) {
        viewMonth_ -= 12;
        ++viewYear_;
    }
    while (viewMonth_ < 1) {
        viewMonth_ += 12;
        --viewYear_;
    }
    Repaint();
}

void DeadlinePicker::Apply(int64_t value) {
    Hide();
    if (onApply_) onApply_(value);
}

void DeadlinePicker::OnHover(float x, float y) {
    int hov = 0;
    if (x >= 0.0f) {
        for (auto it = hits_.rbegin(); it != hits_.rend(); ++it) {
            if (ui::Inside(it->r, x, y)) {
                hov = it->id;
                break;
            }
        }
    }
    if (hov != hover_) {
        hover_ = hov;
        Repaint();
    }
}

void DeadlinePicker::OnMouseUp(float x, float y) {
    if (x < 0.0f || y < 0.0f || x > WidthDip() || y > HeightDip()) {
        Hide();  // click outside: cancel
        return;
    }

    int id = 0;
    for (auto it = hits_.rbegin(); it != hits_.rend(); ++it) {
        if (ui::Inside(it->r, x, y)) {
            id = it->id;
            break;
        }
    }
    if (id == 0) return;

    const int64_t now = core::NowUnix();
    int py, pm, pd, ph, pmin;
    SplitLocal(pending_, py, pm, pd, ph, pmin);

    if (id >= kDays && id < kDays + 42) {
        int index = id - kDays;
        int first = FirstWeekdayMon(viewYear_, viewMonth_);
        int day = index - first + 1;
        int dim = DaysInMonth(viewYear_, viewMonth_);
        if (day >= 1 && day <= dim) {
            pending_ = MakeLocal(viewYear_, viewMonth_, day, ph, pmin);
            Repaint();
        }
        return;
    }

    switch (id) {
        case 1: Apply(RoundUpQuarter(now + 3600)); break;
        case 2: {
            int cy, cmo, cd, chh, cmm;
            SplitLocal(now, cy, cmo, cd, chh, cmm);
            int64_t today17 = MakeLocal(cy, cmo, cd, 17, 0);
            if (today17 > now) {
                Apply(today17);
            } else {
                SplitLocal(now + 86400, cy, cmo, cd, chh, cmm);
                Apply(MakeLocal(cy, cmo, cd, 17, 0));
            }
            break;
        }
        case 3: {
            int cy, cmo, cd, chh, cmm;
            SplitLocal(now + 86400, cy, cmo, cd, chh, cmm);
            Apply(MakeLocal(cy, cmo, cd, 9, 0));
            break;
        }
        case 5: Hide(); break;
        case 10: ShiftMonth(-1); break;
        case 11: ShiftMonth(1); break;
        case 12: pending_ -= 900; Repaint(); break;
        case 13: pending_ += 900; Repaint(); break;
        case 20: Apply(0); break;
        case 21: Apply(pending_); break;
        default: break;
    }
}

void DeadlinePicker::OnPaint(ID2D1RenderTarget* rt, float w, float h) {
    hits_.clear();

    // Card
    ui::RoundGradient(rt, D2D1::RectF(0, 0, w, h), 16.0f, ui::Col(0x202733, 0.99f),
                      ui::Col(0x12161D, 0.99f));
    ui::Line(rt, 18.0f, 0.8f, w - 18.0f, 0.8f, ui::Col(0xFFFFFF, 0.07f), 1.0f);
    ui::RoundLine(rt, D2D1::RectF(0.75f, 0.75f, w - 0.75f, h - 0.75f), 16.0f,
                  ui::Col(theme::Stroke, 1.0f), 1.0f);

    // Title + close
    ui::Text(rt, L"Set deadline", D2D1::RectF(kPad, 12.0f, w - 60.0f, 38.0f), 13.0f,
             ui::Col(theme::Text), DWRITE_FONT_WEIGHT_SEMI_BOLD);
    D2D1_RECT_F close = D2D1::RectF(w - 38.0f, 10.0f, w - 16.0f, 34.0f);
    if (hover_ == 5) ui::Round(rt, close, 6.0f, ui::Col(0x3A2130, 0.9f));
    ui::Text(rt, L"\u00D7", close, 13.0f, ui::Col(hover_ == 5 ? 0xFFFFFF : theme::Muted),
             DWRITE_FONT_WEIGHT_NORMAL, DWRITE_TEXT_ALIGNMENT_CENTER);
    hits_.push_back({close, 5});

    // Quick presets
    DrawChoice(rt, D2D1::RectF(kPad, 48.0f, kPad + 108.0f, 80.0f), L"In 1 hour", hover_ == 1);
    hits_.push_back({D2D1::RectF(kPad, 48.0f, kPad + 108.0f, 80.0f), 1});
    DrawChoice(rt, D2D1::RectF(kPad + 116.0f, 48.0f, kPad + 224.0f, 80.0f), L"Today 17:00",
               hover_ == 2);
    hits_.push_back({D2D1::RectF(kPad + 116.0f, 48.0f, kPad + 224.0f, 80.0f), 2});
    DrawChoice(rt, D2D1::RectF(kPad + 232.0f, 48.0f, kPad + 344.0f, 80.0f), L"Tomorrow 09:00",
               hover_ == 3);
    hits_.push_back({D2D1::RectF(kPad + 232.0f, 48.0f, kPad + 344.0f, 80.0f), 3});

    // Month header
    D2D1_RECT_F prev = D2D1::RectF(kPad, 92.0f, kPad + 28.0f, 120.0f);
    D2D1_RECT_F next = D2D1::RectF(w - kPad - 28.0f, 92.0f, w - kPad, 120.0f);
    DrawNav(rt, prev, L"\u2039", hover_ == 10);
    DrawNav(rt, next, L"\u203A", hover_ == 11);
    hits_.push_back({prev, 10});
    hits_.push_back({next, 11});
    {
        std::wstring label = core::Format(L"%s %d", kMonthNames[viewMonth_ - 1], viewYear_);
        ui::Text(rt, label, D2D1::RectF(kPad + 32.0f, 92.0f, w - kPad - 32.0f, 120.0f), 12.5f,
                 ui::Col(theme::Text), DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_TEXT_ALIGNMENT_CENTER);
    }

    // Weekday headers
    for (int i = 0; i < 7; ++i) {
        float x = (float)(kPad + i * kCellW);
        ui::Text(rt, kWeekdays[i], D2D1::RectF(x, 124.0f, x + kCellW, 142.0f), 9.0f,
                 ui::Col(theme::Faint), DWRITE_FONT_WEIGHT_SEMI_BOLD,
                 DWRITE_TEXT_ALIGNMENT_CENTER);
    }

    // Day grid
    const int first = FirstWeekdayMon(viewYear_, viewMonth_);
    const int dim = DaysInMonth(viewYear_, viewMonth_);
    const int64_t now = core::NowUnix();
    int ty, tmo, td, th, tmin;
    SplitLocal(now, ty, tmo, td, th, tmin);
    int py, pmo, pd, ph, pmin;
    SplitLocal(pending_, py, pmo, pd, ph, pmin);

    for (int idx = 0; idx < 42; ++idx) {
        int day = idx - first + 1;
        if (day < 1 || day > dim) continue;

        float x = (float)(kPad + (idx % 7) * kCellW);
        float y = (float)kGridTop + (idx / 7) * kCellH;
        D2D1_RECT_F cell = D2D1::RectF(x + 2.0f, y + 2.0f, x + kCellW - 2.0f, y + kCellH - 2.0f);
        bool selected = (viewYear_ == py && viewMonth_ == pmo && day == pd);
        bool today = (viewYear_ == ty && viewMonth_ == tmo && day == td);
        bool sunday = ((idx % 7) == 6);

        if (selected) {
            ui::Round(rt, cell, 8.0f, ui::Col(theme::Accent));
        } else {
            if (hover_ == kDays + idx) ui::Round(rt, cell, 8.0f, ui::Col(0xFFFFFF, 0.06f));
            if (today) ui::RoundLine(rt, cell, 8.0f, ui::Col(theme::Accent, 0.75f), 1.2f);
        }

        D2D1_COLOR_F fg = selected ? ui::Col(0xFFFFFF)
                                   : (today ? ui::Col(theme::Accent)
                                            : ui::Col(sunday ? theme::Muted : theme::Text));
        ui::Text(rt, std::to_wstring(day), cell, 11.5f, fg,
                 selected ? DWRITE_FONT_WEIGHT_BOLD : DWRITE_FONT_WEIGHT_NORMAL,
                 DWRITE_TEXT_ALIGNMENT_CENTER);
        hits_.push_back({cell, kDays + idx});
    }

    // Time stepper
    D2D1_RECT_F timeBox = D2D1::RectF(kPad, 382.0f, w - kPad, 416.0f);
    ui::Round(rt, timeBox, 9.0f, ui::Col(theme::Field));
    ui::RoundLine(rt, timeBox, 9.0f, ui::Col(theme::Stroke), 1.0f);
    D2D1_RECT_F minus = D2D1::RectF(timeBox.left + 4.0f, timeBox.top + 4.0f, timeBox.left + 34.0f,
                                    timeBox.bottom - 4.0f);
    D2D1_RECT_F plus = D2D1::RectF(timeBox.right - 34.0f, timeBox.top + 4.0f,
                                   timeBox.right - 4.0f, timeBox.bottom - 4.0f);
    ui::Round(rt, minus, 6.0f, ui::Col(hover_ == 12 ? 0x33405A : 0x1F2735));
    ui::Text(rt, L"\u2212", minus, 14.0f, ui::Col(theme::Muted), DWRITE_FONT_WEIGHT_BOLD,
             DWRITE_TEXT_ALIGNMENT_CENTER);
    ui::Round(rt, plus, 6.0f, ui::Col(hover_ == 13 ? 0x33405A : 0x1F2735));
    ui::Text(rt, L"+", plus, 14.0f, ui::Col(theme::Muted), DWRITE_FONT_WEIGHT_BOLD,
             DWRITE_TEXT_ALIGNMENT_CENTER);
    hits_.push_back({minus, 12});
    hits_.push_back({plus, 13});

    ui::Text(rt, L"TIME", D2D1::RectF(timeBox.left + 44.0f, timeBox.top, timeBox.left + 100.0f,
                                      timeBox.bottom),
             9.0f, ui::Col(theme::Faint), DWRITE_FONT_WEIGHT_SEMI_BOLD);
    ui::Text(rt, core::ClockShort(pending_),
             D2D1::RectF(timeBox.left + 100.0f, timeBox.top, timeBox.right - 44.0f, timeBox.bottom),
             11.5f, ui::Col(theme::Text), DWRITE_FONT_WEIGHT_SEMI_BOLD);

    // Footer
    D2D1_RECT_F clear = D2D1::RectF(kPad, 428.0f, 130.0f, 460.0f);
    D2D1_RECT_F set = D2D1::RectF(w - 132.0f, 428.0f, w - kPad, 460.0f);
    ui::Round(rt, clear, 9.0f, ui::Col(hover_ == 20 ? 0x3A2331 : 0x2A2030));
    ui::Text(rt, L"Clear", clear, 11.0f, ui::Col(hover_ == 20 ? 0xFFFFFF : 0xC7A9B6),
             DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_TEXT_ALIGNMENT_CENTER);
    hits_.push_back({clear, 20});

    if (hover_ == 21) {
        ui::RoundGradient(rt, set, 9.0f, ui::Mix(ui::Col(theme::Accent), ui::Col(0xFFFFFF), 0.16f),
                          ui::Mix(ui::Col(theme::Accent2), ui::Col(0xFFFFFF), 0.10f), true);
    } else {
        ui::RoundGradient(rt, set, 9.0f, ui::Col(theme::Accent), ui::Col(theme::Accent2), true);
    }
    ui::Text(rt, L"Set deadline", set, 11.0f, ui::Col(0xFFFFFF), DWRITE_FONT_WEIGHT_SEMI_BOLD,
             DWRITE_TEXT_ALIGNMENT_CENTER);
    hits_.push_back({set, 21});
}
