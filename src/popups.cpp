#include "popups.h"

#include "app.h"
#include "ui.h"
#include "urgency.h"

namespace {

constexpr UINT_PTR kPulseTimer = 1;

std::wstring MetaLine(const ReminderItem& t, int64_t now) {
    std::wstring s;
    if (!t.notes.empty()) s += t.notes + L"  ·  ";
    s += urgency::AgeText(t, now);
    if (t.snoozeCount > 0) s += core::Format(L"  ·  snoozed %dx", t.snoozeCount);
    return s;
}

void DrawPillButton(ID2D1RenderTarget* rt, const D2D1_RECT_F& r, const std::wstring& label, bool hot,
                    uint32_t hotColor) {
    if (hot) {
        ui::RoundGradient(rt, r, 9.0f, ui::Mix(ui::Col(hotColor), ui::Col(0xFFFFFF), 0.18f),
                          ui::Col(hotColor), true);
        ui::Text(rt, label, r, 11.5f, ui::Col(0xFFFFFF), DWRITE_FONT_WEIGHT_SEMI_BOLD,
                 DWRITE_TEXT_ALIGNMENT_CENTER);
    } else {
        ui::Round(rt, r, 9.0f, ui::Col(0x252D3A));
        ui::RoundLine(rt, r, 9.0f, ui::Col(0xFFFFFF, 0.05f), 1.0f);
        ui::Text(rt, label, r, 11.5f, ui::Col(0xC9D3E3), DWRITE_FONT_WEIGHT_SEMI_BOLD,
                 DWRITE_TEXT_ALIGNMENT_CENTER);
    }
}

}  // namespace

// ---------------------------------------------------------------------------
// ReminderPopup
// ---------------------------------------------------------------------------

ReminderPopup::ReminderPopup(std::wstring taskId) : id_(std::move(taskId)) {}

bool ReminderPopup::Init() {
    if (!Create(420, 176, WS_EX_NOACTIVATE, true)) return false;
    Refresh();
    return true;
}

void ReminderPopup::Refresh() {
    const ReminderItem* t = App::I().Find(id_);
    if (!t || t->completed) {
        Hide();
        return;
    }
    bool critical = urgency::IsCritical(*t, core::NowUnix());
    if (critical && !animating_) {
        animating_ = true;
        ::SetTimer(hwnd(), kPulseTimer, 45, nullptr);
    } else if (!critical && animating_) {
        animating_ = false;
        ::KillTimer(hwnd(), kPulseTimer);
    }
    Repaint();
}

void ReminderPopup::OnTimer(UINT_PTR id) {
    if (id != kPulseTimer) return;
    phase_ += 0.16f;
    if (phase_ > 6.28318f) phase_ -= 6.28318f;
    Repaint();
}

void ReminderPopup::OnHover(float x, float y) {
    int hov = 0;
    if (x >= 0.0f) {
        for (const Hit& hit : hits_) {
            if (ui::Inside(hit.r, x, y)) {
                hov = hit.id;
                break;
            }
        }
    }
    if (hov != hover_) {
        hover_ = hov;
        Repaint();
    }
}

void ReminderPopup::OnMouseUp(float x, float y) {
    int id = 0;
    for (const Hit& hit : hits_) {
        if (ui::Inside(hit.r, x, y)) {
            id = hit.id;
            break;
        }
    }
    if (id == 0) return;

    const std::wstring taskId = id_;
    switch (id) {
        case 1: App::I().OpenEmail(taskId); break;
        case 2: App::I().Snooze(taskId, 15); break;
        case 3: App::I().Snooze(taskId, 60); break;
        case 4: App::I().Complete(taskId); break;
        case 5: App::I().ClosePopup(taskId); break;
        default: break;
    }
}

void ReminderPopup::OnRightClick(float x, float y) {
    (void)x;
    (void)y;
    HMENU menu = ::CreatePopupMenu();
    ::AppendMenuW(menu, MF_STRING, 1, L"Open dashboard");
    ::AppendMenuW(menu, MF_STRING, 2, L"Edit…");
    ::AppendMenuW(menu, MF_STRING, 3, L"Snooze until tomorrow 09:00");
    ::AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    ::AppendMenuW(menu, MF_STRING, 4, L"Dismiss reminder");

    POINT pt{};
    ::GetCursorPos(&pt);
    ::SetForegroundWindow(hwnd());
    int cmd = ::TrackPopupMenu(menu, TPM_RIGHTBUTTON | TPM_RETURNCMD, pt.x, pt.y, 0, hwnd(), nullptr);
    ::PostMessageW(hwnd(), WM_NULL, 0, 0);
    ::DestroyMenu(menu);

    switch (cmd) {
        case 1: App::I().ShowDashboard(); break;
        case 2: App::I().EditTask(id_); break;
        case 3: App::I().SnoozeUntil(id_, App::I().TomorrowNineAm()); break;
        case 4: App::I().ClosePopup(id_); break;
        default: break;
    }
}

void ReminderPopup::OnPaint(ID2D1RenderTarget* rt, float w, float h) {
    hits_.clear();
    const ReminderItem* t = App::I().Find(id_);
    if (!t || t->completed) return;

    int64_t now = core::NowUnix();
    D2D1_COLOR_F accent = urgency::Color(*t, now);
    bool critical = urgency::IsCritical(*t, now);
    float pulse = 0.45f + 0.35f * (0.5f + 0.5f * std::sin(phase_));

    // Card: gradient with a hairline highlight along the top edge.
    ui::RoundGradient(rt, D2D1::RectF(0.0f, 0.0f, w, h), 17.0f, ui::Col(0x202733, 0.99f),
                      ui::Col(0x131820, 0.99f));
    ui::Line(rt, 18.0f, 0.7f, w - 18.0f, 0.7f, ui::Col(0xFFFFFF, 0.07f), 1.0f);
    D2D1_COLOR_F border = critical ? accent : ui::Col(theme::Stroke, 1.0f);
    if (critical) border.a = pulse;
    ui::RoundLine(rt, D2D1::RectF(0.75f, 0.75f, w - 0.75f, h - 0.75f), 17.0f, border,
                  critical ? 2.0f : 1.0f);

    // Accent bar (gradient capsule).
    ui::RoundGradient(rt, D2D1::RectF(14.0f, 16.0f, 19.0f, h - 16.0f), 2.5f,
                      ui::Mix(accent, ui::Col(0xFFFFFF), 0.30f), accent);

    // Top label / strict pill.
    if (t->strict) {
        D2D1_RECT_F pill = D2D1::RectF(30.0f, 11.0f, 150.0f, 33.0f);
        ui::Round(rt, pill, 7.0f, ui::Col(0x4A1F22, 0.96f));
        ui::Text(rt, L"MUST DO TODAY", pill, 8.5f, ui::Col(0xFF9B9B), DWRITE_FONT_WEIGHT_BOLD,
                 DWRITE_TEXT_ALIGNMENT_CENTER);
    } else {
        ui::Text(rt, L"REMINDER", D2D1::RectF(30.0f, 11.0f, 200.0f, 33.0f), 9.0f,
                 ui::Col(theme::Faint), DWRITE_FONT_WEIGHT_SEMI_BOLD);
    }

    // Close.
    D2D1_RECT_F close = D2D1::RectF(w - 36.0f, 10.0f, w - 12.0f, 34.0f);
    if (hover_ == 5) ui::Round(rt, close, 6.0f, ui::Col(0x3A2130, 0.9f));
    ui::Text(rt, L"\u00D7", close, 13.0f, ui::Col(hover_ == 5 ? 0xFFFFFF : theme::Muted),
             DWRITE_FONT_WEIGHT_NORMAL, DWRITE_TEXT_ALIGNMENT_CENTER);
    hits_.push_back({close, 5});

    // Title.
    ui::Text(rt, t->title, D2D1::RectF(30.0f, 36.0f, w - 28.0f, 90.0f), 15.0f, ui::Col(theme::Text),
             DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_TEXT_ALIGNMENT_LEADING,
             DWRITE_PARAGRAPH_ALIGNMENT_NEAR, true);

    // Meta: priority tag, deadline tag, then sender/age/snooze text.
    float mx = 30.0f;
    if (t->priority != (int)Priority::Normal) {
        D2D1_COLOR_F pc = urgency::PriorityColor(t->priority);
        mx += ui::Tag(rt, mx, 92.0f, urgency::PriorityLabel(t->priority), 8.0f,
                      ui::Mix(pc, ui::Col(0xFFFFFF), 0.45f), ui::Alpha(pc, 0.22f)) + 8.0f;
    }
    if (t->hasDeadline()) {
        bool over = urgency::IsOverdue(*t, now);
        bool soon = !over && (t->deadlineAt - now) <= 7200;
        mx += ui::Tag(rt, mx, 92.0f, urgency::DeadlineText(*t, now), 9.5f,
                      ui::Col(over ? 0xFF9B9B : (soon ? 0xFFC46B : 0xA9C0DB)),
                      ui::Col(over ? 0x4A1F22 : (soon ? 0x3A2C18 : 0x22303F), 0.95f)) + 8.0f;
    }
    if (mx < w - 34.0f) {
        ui::Text(rt, MetaLine(*t, now), D2D1::RectF(mx, 92.0f, w - 28.0f, 114.0f), 11.0f,
                 ui::Col(theme::Muted));
    }

    // Buttons, right aligned.
    float x = w - 24.0f;
    D2D1_RECT_F done = D2D1::RectF(x - 72.0f, 122.0f, x, 156.0f);
    x = done.left - 8.0f;
    D2D1_RECT_F snooze60 = D2D1::RectF(x - 88.0f, 122.0f, x, 156.0f);
    x = snooze60.left - 8.0f;
    D2D1_RECT_F snooze15 = D2D1::RectF(x - 96.0f, 122.0f, x, 156.0f);
    x = snooze15.left - 8.0f;
    D2D1_RECT_F open = D2D1::RectF(x - 92.0f, 122.0f, x, 156.0f);

    if (t->isEmail()) {
        DrawPillButton(rt, open, L"Open email", hover_ == 1, theme::Accent);
        hits_.push_back({open, 1});
    }
    DrawPillButton(rt, snooze15, L"Snooze 15m", hover_ == 2, 0x3A4460);
    hits_.push_back({snooze15, 2});
    DrawPillButton(rt, snooze60, L"Snooze 1h", hover_ == 3, 0x3A4460);
    hits_.push_back({snooze60, 3});
    DrawPillButton(rt, done, L"Done", hover_ == 4, theme::Good);
    hits_.push_back({done, 4});
}

// ---------------------------------------------------------------------------
// Briefing
// ---------------------------------------------------------------------------

bool Briefing::Init() {
    return Create(580, 300, WS_EX_NOACTIVATE, true);
}

void Briefing::Layout(int rows) {
    float h = rows <= 0 ? 268.0f : (146.0f + rows * 76.0f + 24.0f + 42.0f + 24.0f);
    SetDipSize(580.0f, h);
    RECT wa{};
    ::SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    int x = wa.left + ((wa.right - wa.left) - WidthPx()) / 2;
    int y = wa.top + ((wa.bottom - wa.top) - HeightPx()) / 2;
    SetPosPx(std::max((int)wa.left, x), std::max((int)wa.top, y));
}

void Briefing::Rebuild() {
    AppState& st = App::I().state();
    auto ranked = urgency::Ranked(st, core::NowUnix());
    ids_.clear();
    for (size_t i = 0; i < ranked.size() && i < limit_; ++i) ids_.push_back(ranked[i]->id);
    Layout((int)ids_.size());
    Repaint();
}

void Briefing::Present() {
    Rebuild();
    Show();
}

void Briefing::Refresh() {
    if (visible()) Repaint();
}

void Briefing::OnHover(float x, float y) {
    int hov = 0;
    if (x >= 0.0f) {
        for (const Hit& hit : hits_) {
            if (ui::Inside(hit.r, x, y)) {
                hov = hit.id;
                break;
            }
        }
    }
    if (hov != hover_) {
        hover_ = hov;
        Repaint();
    }
}

void Briefing::OnMouseUp(float x, float y) {
    int id = 0;
    for (const Hit& hit : hits_) {
        if (ui::Inside(hit.r, x, y)) {
            id = hit.id;
            break;
        }
    }
    if (id == 0) return;

    if (id == 1) {  // Start my day
        Hide();
        return;
    }
    if (id == 2) {  // Close
        Hide();
        return;
    }
    if (id < 100) return;

    int row = (id / 10) - 10;
    int action = id % 10;
    if (row < 0 || row >= (int)ids_.size()) return;
    std::wstring taskId = ids_[(size_t)row];

    if (action == 1) {
        App::I().Complete(taskId);
        Rebuild();
        if (ids_.empty()) Hide();
    } else if (action == 2) {
        App::I().Snooze(taskId, 60);
        Rebuild();
    } else if (action == 3) {
        App::I().OpenEmail(taskId);
    }
}

void Briefing::OnPaint(ID2D1RenderTarget* rt, float w, float h) {
    hits_.clear();
    AppState& st = App::I().state();
    int64_t now = core::NowUnix();

    auto ranked = urgency::Ranked(st, now);
    int total = (int)ranked.size();
    int high = 0, strict = 0;
    for (auto* t : ranked) {
        if (urgency::Progress(*t, now) >= 0.66) ++high;
        if (t->strict) ++strict;
    }

    ui::RoundGradient(rt, D2D1::RectF(0.0f, 0.0f, w, h), 18.0f, ui::Col(0x202733, 0.99f),
                      ui::Col(0x12161D, 0.99f));
    ui::Line(rt, 20.0f, 0.8f, w - 20.0f, 0.8f, ui::Col(0xFFFFFF, 0.07f), 1.0f);
    ui::RoundLine(rt, D2D1::RectF(0.75f, 0.75f, w - 0.75f, h - 0.75f), 18.0f,
                  ui::Col(theme::Stroke, 1.0f), 1.0f);

    time_t tt = (time_t)now;
    tm local{};
    _localtime64_s(&local, &tt);
    const wchar_t* greeting = local.tm_hour < 12 ? L"Good morning" : (local.tm_hour < 18 ? L"Good afternoon" : L"Good evening");

    ui::Text(rt, greeting, D2D1::RectF(28.0f, 20.0f, w - 220.0f, 52.0f), 21.0f, ui::Col(theme::Text),
             DWRITE_FONT_WEIGHT_BOLD);

    {
        std::wstring date;
        static const wchar_t* kDays[] = {L"Sunday", L"Monday", L"Tuesday", L"Wednesday",
                                         L"Thursday", L"Friday", L"Saturday"};
        static const wchar_t* kMonths[] = {L"January", L"February", L"March", L"April", L"May",
                                           L"June", L"July", L"August", L"September", L"October",
                                           L"November", L"December"};
        int wd = local.tm_wday;
        int mo = local.tm_mon;
        if (wd < 0 || wd > 6) wd = 0;
        if (mo < 0 || mo > 11) mo = 0;
        date = core::Format(L"%s, %s %d", kDays[wd], kMonths[mo], local.tm_mday);
        ui::Text(rt, date, D2D1::RectF(w - 300.0f, 24.0f, w - 56.0f, 48.0f), 11.0f,
                 ui::Col(theme::Muted), DWRITE_FONT_WEIGHT_NORMAL, DWRITE_TEXT_ALIGNMENT_TRAILING);
    }

    ui::Round(rt, D2D1::RectF(w - 36.0f, 20.0f, w - 16.0f, 40.0f), 6.0f, ui::Col(0x2A3142));
    {
        D2D1_RECT_F close = D2D1::RectF(w - 36.0f, 20.0f, w - 16.0f, 40.0f);
        ui::Text(rt, L"\u00D7", close, 13.0f, ui::Col(hover_ == 2 ? 0xFFFFFF : theme::Muted),
                 DWRITE_FONT_WEIGHT_NORMAL, DWRITE_TEXT_ALIGNMENT_CENTER);
        hits_.push_back({close, 2});
    }

    std::wstring summary;
    if (total == 0) {
        summary = L"Nothing scheduled right now. Add a reminder or drop an email on the edge tab.";
    } else {
        summary = core::Format(
            L"You have %d task%s scheduled, %d %s in the high importance category, and %d %s.",
            total, total == 1 ? L"" : L"s", high, high == 1 ? L"is" : L"are", strict,
            L"must be done today");
    }
    ui::Text(rt, summary, D2D1::RectF(28.0f, 62.0f, w - 28.0f, 128.0f), 12.5f, ui::Col(theme::Muted),
             DWRITE_FONT_WEIGHT_NORMAL, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_NEAR,
             true);

    ui::Rect(rt, D2D1::RectF(28.0f, 136.0f, w - 28.0f, 137.0f), ui::Col(theme::Stroke, 0.8f));

    float top = 146.0f;
    for (size_t i = 0; i < ids_.size(); ++i) {
        const ReminderItem* t = App::I().Find(ids_[i]);
        if (!t) continue;
        bool hot = hover_ >= (int)(100 + i * 10) && hover_ < (int)(100 + i * 10 + 10);
        D2D1_RECT_F row = D2D1::RectF(24.0f, top, w - 24.0f, top + 70.0f);
        if (hot) ui::Round(rt, row, 12.0f, ui::Col(theme::Card, 0.85f));

        D2D1_COLOR_F accent = urgency::Color(*t, now);
        ui::Circle(rt, 40.0f, top + 35.0f, 5.0f, accent);

        float btnRight = w - 28.0f;
        D2D1_RECT_F bOpen = D2D1::RectF(btnRight - 64.0f, top + 20.0f, btnRight, top + 50.0f);
        D2D1_RECT_F bSnooze = D2D1::RectF(bOpen.left - 8.0f - 80.0f, top + 20.0f, bOpen.left - 8.0f,
                                          top + 50.0f);
        D2D1_RECT_F bDone = D2D1::RectF(bSnooze.left - 8.0f - 62.0f, top + 20.0f, bSnooze.left - 8.0f,
                                        top + 50.0f);

        float textRight = bDone.left - 14.0f;
        ui::Text(rt, t->title, D2D1::RectF(54.0f, top + 8.0f, textRight, top + 32.0f), 13.5f,
                 ui::Col(theme::Text), DWRITE_FONT_WEIGHT_SEMI_BOLD);

        std::wstring meta;
        if (t->strict)
            meta = L"MUST DO TODAY  ·  " + urgency::AgeText(*t, now);
        else
            meta = MetaLine(*t, now);
        if (t->hasDeadline())
            meta = urgency::DeadlineText(*t, now) + L"  ·  " + meta;
        ui::Text(rt, meta, D2D1::RectF(54.0f, top + 34.0f, textRight, top + 56.0f), 10.5f,
                 ui::Col(t->strict ? 0xFF9B9B : theme::Muted));

        DrawPillButton(rt, bDone, L"Done", hover_ == (int)(100 + i * 10 + 1), theme::Good);
        hits_.push_back({bDone, (int)(100 + i * 10 + 1)});
        DrawPillButton(rt, bSnooze, L"Snooze 1h", hover_ == (int)(100 + i * 10 + 2), 0x3A4460);
        hits_.push_back({bSnooze, (int)(100 + i * 10 + 2)});
        if (t->isEmail()) {
            DrawPillButton(rt, bOpen, L"Open", hover_ == (int)(100 + i * 10 + 3), theme::Accent);
            hits_.push_back({bOpen, (int)(100 + i * 10 + 3)});
        }
        top += 76.0f;
    }

    if (ids_.empty()) {
        ui::Text(rt, L"No open tasks.", D2D1::RectF(28.0f, 150.0f, w - 28.0f, 190.0f), 13.0f,
                 ui::Col(theme::Faint), DWRITE_FONT_WEIGHT_NORMAL, DWRITE_TEXT_ALIGNMENT_CENTER);
    }

    D2D1_RECT_F start = D2D1::RectF(28.0f, h - 66.0f, w - 28.0f, h - 24.0f);
    D2D1_COLOR_F a = hover_ == 1 ? ui::Mix(ui::Col(theme::Accent), ui::Col(0xFFFFFF), 0.16f)
                                 : ui::Col(theme::Accent);
    D2D1_COLOR_F b = hover_ == 1 ? ui::Mix(ui::Col(theme::Accent2), ui::Col(0xFFFFFF), 0.12f)
                                 : ui::Col(theme::Accent2);
    ui::RoundGradient(rt, start, 11.0f, a, b, true);
    ui::Line(rt, start.left + 16.0f, start.top + 1.0f, start.right - 16.0f, start.top + 1.0f,
             ui::Col(0xFFFFFF, 0.22f), 1.0f);
    ui::Text(rt, L"Start my day", start, 13.0f, ui::Col(0xFFFFFF), DWRITE_FONT_WEIGHT_SEMI_BOLD,
             DWRITE_TEXT_ALIGNMENT_CENTER);
    hits_.push_back({start, 1});
}
