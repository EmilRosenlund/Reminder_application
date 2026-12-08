#include "edge_tab.h"

#include "app.h"
#include "drop.h"
#include "ui.h"
#include "urgency.h"

namespace {
constexpr int kCollapsedW = 48;
constexpr int kExpandedW = 300;
constexpr int kHeight = 68;
constexpr UINT_PTR kAnimTimer = 1;

constexpr int kMenuQuickAdd = 1001;
constexpr int kMenuBriefing = 1002;
constexpr int kMenuAutostart = 1003;
constexpr int kMenuEscalation = 1004;
constexpr int kMenuOpen = 1005;
constexpr int kMenuExit = 1006;

RECT WorkArea() {
    RECT r{};
    ::SystemParametersInfoW(SPI_GETWORKAREA, 0, &r, 0);
    if (r.right <= r.left) {
        r = RECT{0, 0, ::GetSystemMetrics(SM_CXSCREEN), ::GetSystemMetrics(SM_CYSCREEN)};
    }
    return r;
}
}  // namespace

EdgeTab::~EdgeTab() {
    if (drop_) {
        drop_->Detach();
        drop_->Release();
        drop_ = nullptr;
    }
}

bool EdgeTab::Init() {
    if (!Create(kCollapsedW, kHeight, WS_EX_NOACTIVATE, true)) return false;

    drop_ = new DropTarget(
        [this] {
            dropHover_ = true;
            SetExpanded(true);
        },
        [this] {
            dropHover_ = false;
            SetExpanded(false);
        },
        [this](DropPayload payload) {
            dropHover_ = false;
            SetExpanded(false);
            App::I().HandleDrop(std::move(payload));
        });
    drop_->Attach(hwnd());

    Refresh();
    Show();
    return true;
}

void EdgeTab::EnsurePlacement() {
    if (!hwnd_) return;
    RECT wa = WorkArea();
    int w = WidthPx();
    int h = HeightPx();
    int x = wa.right - w;
    double offset = App::I().state().edgeTabTop;
    int y = wa.top + (int)std::lround(offset);
    if (y < wa.top) y = wa.top;
    if (y + h > wa.bottom) y = std::max((int)wa.top, (int)wa.bottom - h);

    RECT cur{};
    ::GetWindowRect(hwnd_, &cur);
    bool moved = cur.left != x || cur.top != y;

    // Re-assert topmost on every tick. A fullscreen/always-on-top window can
    // otherwise sit above us and make the tab look like it disappeared.
    ::SetWindowPos(hwnd_, HWND_TOPMOST, x, y, w, h, SWP_NOACTIVATE);

    if (moved) Repaint();
}

void EdgeTab::Refresh() {
    AppState& st = App::I().state();
    int64_t now = core::NowUnix();

    count_ = 0;
    critical_ = false;
    for (const auto& t : st.tasks) {
        if (t.completed) continue;
        ++count_;
        if (urgency::IsCritical(t, now)) critical_ = true;
    }

    if (count_ == 0) {
        color_ = urgency::IdleColor();
    } else {
        auto ranked = urgency::Ranked(st, now);
        if (!ranked.empty()) {
            color_ = urgency::Color(*ranked.front(), now);
            color_.a = 0.94f;
        }
    }

    if ((critical_ || expand_ > 0.001f) && !animating_) {
        animating_ = true;
        ::SetTimer(hwnd_, kAnimTimer, 40, nullptr);
    }
    Repaint();
}

void EdgeTab::SetExpanded(bool expanded) {
    dropHover_ = expanded;
    if (!animating_) {
        animating_ = true;
        ::SetTimer(hwnd_, kAnimTimer, 40, nullptr);
    }
    Repaint();
}

void EdgeTab::UpdateAnimation() {
    float target = dropHover_ ? 1.0f : 0.0f;
    float diff = target - expand_;
    bool changed = false;
    if (std::fabs(diff) < 0.06f) {
        if (expand_ != target) {
            expand_ = target;
            changed = true;
        }
    } else {
        expand_ += diff * 0.22f;
        changed = true;
    }

    phase_ += 0.11f;
    if (phase_ > 6.28318f) phase_ -= 6.28318f;

    int wantDip = (int)std::lround(kCollapsedW + (kExpandedW - kCollapsedW) * expand_);
    if (changed && wantDip != (int)std::lround(WidthDip())) {
        SetDipSize((float)wantDip, (float)kHeight);
        EnsurePlacement();
    }

    bool settled = std::fabs(target - expand_) < 0.001f;
    if (settled && !critical_) {
        animating_ = false;
        ::KillTimer(hwnd_, kAnimTimer);
    }
    Repaint();
}

void EdgeTab::OnTimer(UINT_PTR id) {
    if (id == kAnimTimer) UpdateAnimation();
}

void EdgeTab::OnDpiChanged() {
    EnsurePlacement();
}

void EdgeTab::OnPaint(ID2D1RenderTarget* rt, float w, float h) {
    (void)h;
    // Idle is clearly visible; hover/critical go opaque.
    float alpha = count_ > 0 ? 1.0f : (hover_ ? 1.0f : 0.92f);
    D2D1_COLOR_F base = color_;
    base.a = 1.0f;

    // Critical tasks pulse a soft halo behind the pill.
    if (critical_ && count_ > 0) {
        float pulse = 0.20f + 0.20f * (0.5f + 0.5f * std::sin(phase_));
        ui::Glow(rt, w - 22.0f, h * 0.5f, 46.0f, ui::Alpha(base, pulse));
    }

    // Pill: rounded on the left, flush with the screen edge on the right.
    float edgeInset = (hover_ && expand_ < 0.3f) ? 2.0f : 0.0f;
    D2D1_RECT_F pill = D2D1::RectF(w - 40.0f - edgeInset, 8.0f, w + 20.0f, h - 6.0f);
    D2D1_COLOR_F top = ui::Mix(base, ui::Col(0xFFFFFF), 0.26f);
    D2D1_COLOR_F bottom = ui::Mix(base, ui::Col(0x000000), 0.14f);
    top.a = 0.96f * alpha;
    bottom.a = 0.96f * alpha;
    ui::RoundGradient(rt, pill, 16.0f, top, bottom);
    ui::RoundLine(rt, pill, 16.0f, ui::Col(0xFFFFFF, 0.24f * alpha), 1.0f);
    ui::Line(rt, pill.left + 14.0f, pill.top + 1.2f, w - 8.0f, pill.top + 1.2f,
             ui::Col(0xFFFFFF, 0.16f * alpha), 1.0f);

    if (expand_ > 0.15f) {
        // Expanded drop panel.
        float eased = expand_;
        D2D1_RECT_F panel = D2D1::RectF(4.0f, 6.0f, w + 20.0f, h - 4.0f);
        ui::RoundGradient(rt, panel, 18.0f, ui::Col(0x1E2431, 0.98f), ui::Col(0x12161D, 0.98f));
        ui::RoundLine(rt, panel, 18.0f, ui::Col(theme::Accent, 0.55f * eased), 1.5f);
        ui::Line(rt, panel.left + 18.0f, panel.top + 0.8f, panel.right - 18.0f, panel.top + 0.8f,
                 ui::Col(0xFFFFFF, 0.07f), 1.0f);

        float textAlpha = std::max(0.0f, (expand_ - 0.35f) / 0.65f);
        if (textAlpha > 0.01f) {
            D2D1_COLOR_F ink = ui::Col(theme::Accent, textAlpha);
            D2D1_RECT_F env = D2D1::RectF(26.0f, 25.0f, 47.0f, 43.0f);
            ui::RoundLine(rt, env, 4.0f, ink, 1.6f);
            ui::Line(rt, 26.0f, 27.0f, 36.5f, 36.0f, ink, 1.4f);
            ui::Line(rt, 47.0f, 27.0f, 36.5f, 36.0f, ink, 1.4f);

            ui::Text(rt, L"Drop email to track",
                     D2D1::RectF(56.0f, 18.0f, w - 30.0f, 40.0f), 13.0f,
                     ui::Col(theme::Text, textAlpha), DWRITE_FONT_WEIGHT_SEMI_BOLD);
            ui::Text(rt, L"Release to create a reminder",
                     D2D1::RectF(56.0f, 38.0f, w - 30.0f, 56.0f), 10.5f,
                     ui::Col(theme::Muted, textAlpha));
        }

        // Colour swatch pinned to the edge.
        D2D1_RECT_F sw = D2D1::RectF(w - 16.0f, 16.0f, w - 6.0f, h - 12.0f);
        ui::RoundGradient(rt, sw, 5.0f, ui::Mix(base, ui::Col(0xFFFFFF), 0.30f), base);
    } else {
        // Grip dots.
        float cx = w - 20.0f;
        for (int i = 0; i < 3; ++i)
            ui::Circle(rt, cx, 26.0f + i * 9.0f, 1.9f, ui::Col(0xFFFFFF, 0.90f * alpha));
    }

    // Count badge with a separating ring so it reads as a sticker.
    if (count_ > 0) {
        D2D1_COLOR_F badgeTop = ui::Mix(base, ui::Col(0xFFFFFF), 0.35f);
        ui::Circle(rt, 14.0f, 14.0f, 11.0f, ui::Col(0x0A0D12, 0.85f));
        ui::RoundGradient(rt, D2D1::RectF(5.0f, 5.0f, 23.0f, 23.0f), 9.0f, badgeTop, base);
        std::wstring label = count_ > 9 ? L"9+" : std::to_wstring(count_);
        ui::Text(rt, label, D2D1::RectF(4.0f, 5.0f, 23.0f, 23.0f), count_ > 9 ? 8.0f : 9.5f,
                 ui::Col(0xFFFFFF, 0.98f), DWRITE_FONT_WEIGHT_BOLD, DWRITE_TEXT_ALIGNMENT_CENTER);
    }
}

bool EdgeTab::HitTestClient(int px, int py) {
    (void)py;
    return px > 2;
}

void EdgeTab::OnHover(float x, float y) {
    (void)y;
    bool inside = x >= 0.0f;
    if (inside != hover_) {
        hover_ = inside;
        Repaint();
    }
}

void EdgeTab::OnMouseDown(float x, float y) {
    (void)x;
    (void)y;
    pressed_ = true;
    moved_ = false;
    ::GetCursorPos(&pressCursor_);
    RECT r = RectPx();
    pressTop_ = r.top;
}

void EdgeTab::OnMouseMove(float x, float y) {
    (void)x;
    (void)y;
    if (!pressed_) return;
    POINT p{};
    ::GetCursorPos(&p);
    int dy = p.y - pressCursor_.y;
    if (std::abs(dy) > 2 || std::abs(p.x - pressCursor_.x) > 2) moved_ = true;
    if (!moved_) return;

    RECT wa = WorkArea();
    int h = HeightPx();
    int top = pressTop_ + dy;
    if (top < wa.top) top = wa.top;
    if (top + h > wa.bottom) top = wa.bottom - h;
    SetPosPx(RectPx().left, top);
}

void EdgeTab::OnMouseUp(float x, float y) {
    (void)x;
    (void)y;
    bool wasPress = pressed_;
    bool wasMoved = moved_;
    pressed_ = false;
    if (!wasPress) return;

    if (wasMoved) {
        RECT wa = WorkArea();
        RECT r = RectPx();
        App::I().state().edgeTabTop = (double)(r.top - wa.top);
        App::I().Save();
        EnsurePlacement();
    } else {
        App::I().ShowDashboard();
    }
}

void EdgeTab::OnCaptureLost() {
    pressed_ = false;
}

void EdgeTab::OnRightClick(float x, float y) {
    (void)x;
    (void)y;
    HMENU menu = ::CreatePopupMenu();
    ::AppendMenuW(menu, MF_STRING, kMenuOpen, L"Open dashboard");
    ::AppendMenuW(menu, MF_STRING, kMenuQuickAdd, L"Quick add task…\tCtrl+Alt+R");
    ::AppendMenuW(menu, MF_STRING, kMenuBriefing, L"Show daily briefing");
    ::AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    ::AppendMenuW(menu, MF_STRING | (App::I().StartsWithWindows() ? MF_CHECKED : 0), kMenuAutostart,
                  L"Start with Windows");
    std::wstring esc = core::Format(L"Escalation window: %d h",
                                    App::I().state().escalationHours);
    ::AppendMenuW(menu, MF_STRING, kMenuEscalation, esc.c_str());
    ::AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    ::AppendMenuW(menu, MF_STRING, kMenuExit, L"Exit");

    POINT pt{};
    ::GetCursorPos(&pt);
    ::SetForegroundWindow(hwnd());
    int cmd = ::TrackPopupMenu(menu, TPM_RIGHTBUTTON | TPM_RETURNCMD, pt.x, pt.y, 0, hwnd(), nullptr);
    ::PostMessageW(hwnd(), WM_NULL, 0, 0);
    ::DestroyMenu(menu);

    switch (cmd) {
        case kMenuOpen: App::I().ShowDashboard(); break;
        case kMenuQuickAdd: App::I().FocusQuickAdd(); break;
        case kMenuBriefing: App::I().ShowBriefing(true); break;
        case kMenuAutostart: App::I().SetStartWithWindows(!App::I().StartsWithWindows()); break;
        case kMenuEscalation: App::I().CycleEscalation(); break;
        case kMenuExit: App::I().Quit(); break;
        default: break;
    }
}
