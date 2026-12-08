#include "dashboard.h"

#include "app.h"
#include "deadline_picker.h"
#include "drop.h"
#include "ui.h"
#include "urgency.h"

#include <dwmapi.h>
#include <algorithm>
#include <ctime>

namespace {

const wchar_t* kClass = L"PRDashboardWindow";
constexpr UINT_PTR kCaretTimer = 1;

const int kRepeatValues[] = {5,    10,   15,   30,   60,    120,   180,
                             240,  480,  720,  1440, 10080, 0};
const wchar_t* kRepeatLabels[] = {L"5 min",  L"10 min", L"15 min", L"30 min", L"1 hour",
                                  L"2 hours", L"3 hours", L"4 hours", L"8 hours", L"12 hours",
                                  L"Daily",  L"Weekly", L"No repeat"};
constexpr int kRepeatCount = 13;

constexpr float kPad = 24.0f;
constexpr float kRowH = 88.0f;
constexpr float kRowStep = 98.0f;
constexpr float kListTop = 292.0f;
constexpr float kListBottomPad = 24.0f;

enum {
    CtlNone = 0,
    CtlSave,
    CtlCancel,
    CtlRepeat,
    CtlPriority,
    CtlDeadline,
    CtlStrict,
    CtlBriefing,
    CtlCompleted,
    CtlSettings,
    CtlTitle,
    CtlNotes
};

struct Geo {
    float w = 0, h = 0;
    D2D1_RECT_F card{}, titleField{}, notesField{}, saveBtn{}, cancelBtn{}, repeatChip{},
        priorityChip{}, deadlineChip{}, strictChip{}, briefingBtn{}, completedChip{}, settingsBtn{},
        listArea{};
};

Geo MakeGeo(float w, float h, bool editing) {
    Geo g;
    g.w = w;
    g.h = h;
    float right = w - kPad;
    g.card = D2D1::RectF(kPad, 100.0f, right, 252.0f);
    g.settingsBtn = D2D1::RectF(right - 44.0f, 28.0f, right, 64.0f);
    g.briefingBtn = D2D1::RectF(right - 184.0f, 28.0f, right - 52.0f, 64.0f);
    g.completedChip = D2D1::RectF(right - 332.0f, 28.0f, right - 192.0f, 64.0f);

    g.saveBtn = D2D1::RectF(right - 96.0f, 128.0f, right, 166.0f);
    float titleRight = g.saveBtn.left - 12.0f;
    if (editing) {
        g.cancelBtn = D2D1::RectF(g.saveBtn.left - 8.0f - 76.0f, 128.0f, g.saveBtn.left - 8.0f, 166.0f);
        titleRight = g.cancelBtn.left - 12.0f;
    }
    g.titleField = D2D1::RectF(kPad + 16.0f, 128.0f, titleRight, 166.0f);
    g.notesField = D2D1::RectF(kPad + 16.0f, 172.0f, right - 16.0f, 204.0f);

    g.repeatChip = D2D1::RectF(40.0f, 212.0f, 152.0f, 244.0f);
    g.priorityChip = D2D1::RectF(160.0f, 212.0f, 292.0f, 244.0f);
    g.deadlineChip = D2D1::RectF(300.0f, 212.0f, 496.0f, 244.0f);
    g.strictChip = D2D1::RectF(504.0f, 212.0f, 620.0f, 244.0f);

    g.listArea = D2D1::RectF(kPad, kListTop, right, h - kListBottomPad);
    return g;
}

struct RowBtns {
    D2D1_RECT_F done{}, snooze{}, mail{};
    float start = 0.0f;
};

RowBtns RowButtons(const D2D1_RECT_F& row) {
    RowBtns b;
    float right = row.right - 16.0f;
    b.mail = D2D1::RectF(right - 84.0f, row.top + 28.0f, right, row.top + 60.0f);
    b.snooze = D2D1::RectF(b.mail.left - 86.0f, row.top + 28.0f, b.mail.left - 8.0f, row.top + 60.0f);
    b.done = D2D1::RectF(b.snooze.left - 70.0f, row.top + 28.0f, b.snooze.left - 8.0f,
                         row.top + 60.0f);
    b.start = b.done.left;
    return b;
}

void DrawButton(ID2D1RenderTarget* rt, const D2D1_RECT_F& r, const std::wstring& label, bool hot,
                uint32_t hotColor = 0x3A4460) {
    if (hot) {
        ui::Round(rt, r, 9.0f, ui::Col(hotColor, 0.92f));
        ui::Text(rt, label, r, 11.5f, ui::Col(0xFFFFFF), DWRITE_FONT_WEIGHT_SEMI_BOLD,
                 DWRITE_TEXT_ALIGNMENT_CENTER);
    } else {
        ui::Round(rt, r, 9.0f, ui::Col(0x252D3A));
        ui::RoundLine(rt, r, 9.0f, ui::Col(0xFFFFFF, 0.05f), 1.0f);
        ui::Text(rt, label, r, 11.5f, ui::Col(0xC9D3E3), DWRITE_FONT_WEIGHT_SEMI_BOLD,
                 DWRITE_TEXT_ALIGNMENT_CENTER);
    }
}

void DrawChip(ID2D1RenderTarget* rt, const D2D1_RECT_F& r, const std::wstring& label, bool hot,
              bool active, uint32_t activeColor) {
    D2D1_COLOR_F bg;
    D2D1_COLOR_F border;
    if (active) {
        bg = ui::Col(activeColor, 0.16f);
        border = ui::Col(activeColor, 0.70f);
    } else {
        bg = ui::Col(hot ? theme::CardHover : theme::Field);
        border = ui::Col(theme::Stroke, hot ? 1.0f : 0.75f);
    }
    ui::Round(rt, r, 11.0f, bg);
    ui::RoundLine(rt, r, 11.0f, border, 1.0f);
    ui::Text(rt, label, D2D1::RectF(r.left + 12.0f, r.top, r.right - 8.0f, r.bottom), 11.0f,
             ui::Col(active ? 0xF2F6FF : theme::Muted), DWRITE_FONT_WEIGHT_SEMI_BOLD);
}

// Small rounded tag; returns the width it consumed.
float DrawTag(ID2D1RenderTarget* rt, float x, float y, const std::wstring& text, float size,
              const D2D1_COLOR_F& fg, const D2D1_COLOR_F& bg) {
    float width = ui::TextW(text, size, DWRITE_FONT_WEIGHT_BOLD) + 16.0f;
    D2D1_RECT_F r = D2D1::RectF(x, y, x + width, y + 20.0f);
    ui::Round(rt, r, 6.0f, bg);
    ui::Text(rt, text, r, size, fg, DWRITE_FONT_WEIGHT_BOLD, DWRITE_TEXT_ALIGNMENT_CENTER);
    return width;
}

void DrawField(ID2D1RenderTarget* rt, const D2D1_RECT_F& r, const std::wstring& text,
               size_t caret, bool focused, bool caretOn, const wchar_t* placeholder) {
    ui::Round(rt, r, 11.0f, ui::Col(theme::Field));
    if (focused) {
        D2D1_RECT_F ring = D2D1::RectF(r.left - 2.0f, r.top - 2.0f, r.right + 2.0f, r.bottom + 2.0f);
        ui::RoundLine(rt, ring, 13.0f, ui::Col(theme::Accent, 0.22f), 1.4f);
    }
    ui::RoundLine(rt, r, 11.0f, ui::Col(focused ? theme::Accent : theme::Stroke, focused ? 1.0f : 0.8f),
                  1.0f);
    float padX = 12.0f;
    D2D1_RECT_F inner = D2D1::RectF(r.left + padX, r.top, r.right - padX, r.bottom);
    if (text.empty()) {
        ui::Text(rt, placeholder, inner, 12.0f, ui::Col(theme::Faint));
    } else {
        ui::Text(rt, text, inner, 12.5f, ui::Col(theme::Text));
    }
    if (focused && caretOn) {
        std::wstring prefix = text.substr(0, std::min(caret, text.size()));
        float x = r.left + padX + ui::TextW(prefix, 12.5f);
        x = std::min(x, r.right - padX);
        ui::Rect(rt, D2D1::RectF(x, r.top + 9.0f, x + 1.6f, r.bottom - 9.0f),
                 ui::Col(theme::Accent, 0.95f));
    }
}

void SetDarkTitleBar(HWND hwnd) {
    BOOL dark = TRUE;
    if (FAILED(::DwmSetWindowAttribute(hwnd, 20, &dark, sizeof(dark)))) {
        ::DwmSetWindowAttribute(hwnd, 19, &dark, sizeof(dark));
    }
}

std::wstring FormatWhen(int64_t ts) {
    if (ts <= 0) return L"";
    time_t t = (time_t)ts;
    tm l{};
    _localtime64_s(&l, &t);
    static const wchar_t* kDays[] = {L"Sun", L"Mon", L"Tue", L"Wed", L"Thu", L"Fri", L"Sat"};
    static const wchar_t* kMonths[] = {L"Jan", L"Feb", L"Mar", L"Apr", L"May", L"Jun",
                                       L"Jul", L"Aug", L"Sep", L"Oct", L"Nov", L"Dec"};
    int wd = l.tm_wday < 0 || l.tm_wday > 6 ? 0 : l.tm_wday;
    int mo = l.tm_mon < 0 || l.tm_mon > 11 ? 0 : l.tm_mon;
    return core::Format(L"%s %d %s %s", kDays[wd], l.tm_mday, kMonths[mo],
                        core::ClockShort(ts).c_str());
}

}  // namespace

Dashboard::~Dashboard() {
    if (drop_) {
        drop_->Detach();
        drop_->Release();
        drop_ = nullptr;
    }
    picker_.reset();
    if (hwnd_) {
        ::DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
}

LRESULT CALLBACK Dashboard::StaticWndProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    Dashboard* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
        self = reinterpret_cast<Dashboard*>(cs->lpCreateParams);
        if (self) {
            self->hwnd_ = h;
            ::SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        }
    } else {
        self = reinterpret_cast<Dashboard*>(::GetWindowLongPtrW(h, GWLP_USERDATA));
    }
    if (self) return self->Handle(msg, wp, lp);
    return ::DefWindowProcW(h, msg, wp, lp);
}

bool Dashboard::Init(HINSTANCE inst) {
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = &Dashboard::StaticWndProc;
    wc.hInstance = inst;
    wc.hCursor = ::LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kClass;
    if (!::RegisterClassExW(&wc) && ::GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return false;

    hwnd_ = ::CreateWindowExW(0, kClass, L"Persistent Reminder", WS_OVERLAPPEDWINDOW,
                              CW_USEDEFAULT, CW_USEDEFAULT, 980, 760, nullptr, nullptr, inst, this);
    if (!hwnd_) return false;

    dpi_ = ::GetDpiForWindow(hwnd_);
    if (dpi_ == 0) dpi_ = 96;
    SetDarkTitleBar(hwnd_);
    if (HICON icon = App::I().icon()) {
        ::SendMessageW(hwnd_, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(icon));
        ::SendMessageW(hwnd_, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(icon));
    }

    picker_ = std::make_unique<DeadlinePicker>();
    picker_->Init([this](int64_t value) {
        deadline_ = value;
        ::InvalidateRect(hwnd_, nullptr, FALSE);
    });

    drop_ = new DropTarget(
        [this] {
            dropHover_ = true;
            ::InvalidateRect(hwnd_, nullptr, FALSE);
        },
        [this] {
            dropHover_ = false;
            ::InvalidateRect(hwnd_, nullptr, FALSE);
        },
        [this](DropPayload payload) {
            dropHover_ = false;
            App::I().HandleDrop(std::move(payload));
        });
    drop_->Attach(hwnd_);
    return true;
}

void Dashboard::Show() {
    if (!hwnd_) return;
    if (!placed_) {
        RECT wa{};
        ::SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
        AppState& st = App::I().state();
        bool restored = false;
        if (st.winW >= 640 && st.winH >= 480) {
            int x = st.winX;
            int y = st.winY;
            int w = st.winW;
            int h = st.winH;
            // Keep the whole window inside the work area (monitor changes,
            // taskbar moves and DPI changes can otherwise push it off-screen).
            int maxW = wa.right - wa.left;
            int maxH = wa.bottom - wa.top;
            if (w > maxW) w = maxW;
            if (h > maxH) h = maxH;
            if (x < wa.left) x = wa.left;
            if (y < wa.top) y = wa.top;
            if (x + w > wa.right) x = wa.right - w;
            if (y + h > wa.bottom) y = wa.bottom - h;
            if (x < wa.right - 240 && y < wa.bottom - 160) {
                ::SetWindowPos(hwnd_, nullptr, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
                restored = true;
            }
        }
        if (!restored) {
            RECT r{};
            ::GetWindowRect(hwnd_, &r);
            int w = r.right - r.left;
            int h = r.bottom - r.top;
            int x = wa.left + ((wa.right - wa.left) - w) / 2;
            int y = wa.top + ((wa.bottom - wa.top) - h) / 2;
            ::SetWindowPos(hwnd_, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
        }
        placed_ = true;
    }
    ::ShowWindow(hwnd_, SW_SHOWNORMAL);

    HWND fg = ::GetForegroundWindow();
    if (fg != hwnd_) {
        DWORD fgThread = fg ? ::GetWindowThreadProcessId(fg, nullptr) : 0;
        DWORD me = ::GetCurrentThreadId();
        if (fgThread && fgThread != me) ::AttachThreadInput(me, fgThread, TRUE);
        ::BringWindowToTop(hwnd_);
        ::SetForegroundWindow(hwnd_);
        if (fgThread && fgThread != me) ::AttachThreadInput(me, fgThread, FALSE);
    }
    EnsureTarget();
    ::InvalidateRect(hwnd_, nullptr, FALSE);
}

void Dashboard::ShowAndFocusTitle() {
    Show();
    SetFocusField(0);
    ::SetFocus(hwnd_);
    ::SetTimer(hwnd_, kCaretTimer, 530, nullptr);
    caretOn_ = true;
    ::InvalidateRect(hwnd_, nullptr, FALSE);
}

void Dashboard::BeginEdit(const std::wstring& id) {
    ReminderItem* t = App::I().Find(id);
    if (!t) return;
    Show();
    pending_.clear();
    pendingEmailPath_.clear();
    pendingIsEmail_ = false;
    editingId_ = id;
    title_.text = t->title;
    title_.caret = title_.text.size();
    notes_.text = t->notes;
    notes_.caret = notes_.text.size();
    strict_ = t->strict;
    priority_ = t->priority;
    deadline_ = t->deadlineAt;
    repeatIndex_ = -1;
    repeatCustom_ = t->repeatMinutes;
    for (int i = 0; i < kRepeatCount; ++i) {
        if (kRepeatValues[i] == t->repeatMinutes) {
            repeatIndex_ = i;
            break;
        }
    }
    focus_ = 0;
    EnsureVisibleTask(id);
    ::SetFocus(hwnd_);
    ::SetTimer(hwnd_, kCaretTimer, 530, nullptr);
    caretOn_ = true;
    ::InvalidateRect(hwnd_, nullptr, FALSE);
}

void Dashboard::Refresh() {
    if (hwnd_) ::InvalidateRect(hwnd_, nullptr, FALSE);
}

void Dashboard::QueueDrop(const std::wstring& title, const std::wstring& notes,
                          const std::wstring& emailPath) {
    bool formFree =
        title_.text.empty() && notes_.text.empty() && editingId_.empty() && !pendingIsEmail_;
    pending_.push_back(PendingDrop{title, notes, emailPath});
    if (formFree) ShowNextPending();
    Show();
}

void Dashboard::ShowNextPending() {
    if (pending_.empty()) return;
    PendingDrop d = std::move(pending_.front());
    pending_.erase(pending_.begin());

    title_.text = d.title;
    title_.caret = title_.text.size();
    notes_.text = d.notes;
    notes_.caret = 0;
    editingId_.clear();
    pendingEmailPath_ = d.emailPath;
    pendingIsEmail_ = !d.emailPath.empty();
    priority_ = (int)Priority::Normal;
    strict_ = false;
    deadline_ = SuggestDeadline();
    repeatIndex_ = kRepeatCount - 1;  // email reminders are one-shot by default
    repeatCustom_ = 0;
    focus_ = 0;
    scroll_ = 0.0f;
    ::SetFocus(hwnd_);
    ::SetTimer(hwnd_, kCaretTimer, 530, nullptr);
    caretOn_ = true;
    ::InvalidateRect(hwnd_, nullptr, FALSE);
}

int64_t Dashboard::SuggestDeadline() const {
    time_t nowT = std::time(nullptr);
    tm l{};
    _localtime64_s(&l, &nowT);
    tm endOfDay = l;
    endOfDay.tm_hour = 17;
    endOfDay.tm_min = 0;
    endOfDay.tm_sec = 0;
    int64_t today17 = (int64_t)_mktime64(&endOfDay);
    if ((int64_t)nowT < today17) return today17;

    tm tomorrow = l;
    tomorrow.tm_mday += 1;
    tomorrow.tm_hour = 9;
    tomorrow.tm_min = 0;
    tomorrow.tm_sec = 0;
    return (int64_t)_mktime64(&tomorrow);
}

void Dashboard::ShowRepeatMenu() {
    if (!hwnd_) return;

    HMENU menu = ::CreatePopupMenu();
    for (int i = 0; i < kRepeatCount; ++i) {
        ::AppendMenuW(menu, MF_STRING | (repeatIndex_ == i ? MF_CHECKED : 0), 100 + i,
                      kRepeatLabels[i]);
    }

    RECT rc{};
    ::GetClientRect(hwnd_, &rc);
    float w = (float)rc.right * 96.0f / (float)dpi_;
    float h = (float)rc.bottom * 96.0f / (float)dpi_;
    Geo g = MakeGeo(w, h, !editingId_.empty());
    POINT p{(LONG)(g.repeatChip.left * dpi_ / 96.0f), (LONG)(g.repeatChip.bottom * dpi_ / 96.0f)};
    ::ClientToScreen(hwnd_, &p);

    ::SetForegroundWindow(hwnd_);
    int cmd = ::TrackPopupMenu(menu, TPM_LEFTALIGN | TPM_TOPALIGN | TPM_RETURNCMD, p.x, p.y + 4, 0,
                               hwnd_, nullptr);
    ::PostMessageW(hwnd_, WM_NULL, 0, 0);
    ::DestroyMenu(menu);

    if (cmd >= 100 && cmd < 100 + kRepeatCount) {
        repeatIndex_ = cmd - 100;
        repeatCustom_ = 0;
        ::InvalidateRect(hwnd_, nullptr, FALSE);
    }
}

void Dashboard::ShowSettingsMenu() {
    if (!hwnd_) return;

    const bool startup = App::I().StartsWithWindows();
    std::wstring escalation =
        core::Format(L"Escalation window: %d h", App::I().state().escalationHours);

    HMENU menu = ::CreatePopupMenu();
    ::AppendMenuW(menu, MF_STRING | (startup ? MF_CHECKED : 0), 1, L"Start with Windows");
    ::AppendMenuW(menu, MF_STRING, 2, escalation.c_str());
    ::AppendMenuW(menu, MF_STRING, 3, L"Show daily briefing");
    ::AppendMenuW(menu, MF_STRING, 4, L"Open data folder");
    ::AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    ::AppendMenuW(menu, MF_STRING, 5, L"Exit");

    RECT rc{};
    ::GetClientRect(hwnd_, &rc);
    float w = (float)rc.right * 96.0f / (float)dpi_;
    float h = (float)rc.bottom * 96.0f / (float)dpi_;
    Geo g = MakeGeo(w, h, !editingId_.empty());
    POINT p{(LONG)(g.settingsBtn.left * dpi_ / 96.0f),
            (LONG)(g.settingsBtn.bottom * dpi_ / 96.0f)};
    ::ClientToScreen(hwnd_, &p);

    ::SetForegroundWindow(hwnd_);
    int cmd = ::TrackPopupMenu(menu, TPM_LEFTALIGN | TPM_TOPALIGN | TPM_RETURNCMD, p.x, p.y + 4, 0,
                               hwnd_, nullptr);
    ::PostMessageW(hwnd_, WM_NULL, 0, 0);
    ::DestroyMenu(menu);

    switch (cmd) {
        case 1: App::I().SetStartWithWindows(!startup); break;
        case 2: App::I().CycleEscalation(); break;
        case 3: App::I().ShowBriefing(true); break;
        case 4: App::I().OpenDataFolder(); break;
        case 5: App::I().Quit(); break;
        default: break;
    }
    ::InvalidateRect(hwnd_, nullptr, FALSE);
}

void Dashboard::EnsureVisibleTask(const std::wstring& id) {
    auto items = BuildItems(core::NowUnix());
    int idx = -1;
    for (int i = 0; i < (int)items.size(); ++i) {
        if (items[(size_t)i]->id == id) {
            idx = i;
            break;
        }
    }
    if (idx < 0) return;
    RECT rc{};
    ::GetClientRect(hwnd_, &rc);
    float h = (float)rc.bottom * 96.0f / (float)dpi_;
    float top = kListTop + idx * kRowStep - scroll_;
    float bottom = top + kRowH;
    if (top < kListTop) scroll_ -= (kListTop - top);
    if (bottom > h - kListBottomPad) scroll_ += (bottom - (h - kListBottomPad));
    if (scroll_ < 0.0f) scroll_ = 0.0f;
}

void Dashboard::SetFocusField(int which) {
    focus_ = which;
    Field& f = which == 0 ? title_ : notes_;
    f.caret = f.text.size();
    caretOn_ = true;
    ::SetTimer(hwnd_, kCaretTimer, 530, nullptr);
    ::InvalidateRect(hwnd_, nullptr, FALSE);
}

std::wstring& Dashboard::FieldText() {
    return focus_ == 1 ? notes_.text : title_.text;
}

size_t& Dashboard::Caret() {
    return focus_ == 1 ? notes_.caret : title_.caret;
}

int Dashboard::RepeatValue() const {
    if (repeatIndex_ >= 0 && repeatIndex_ < kRepeatCount) return kRepeatValues[repeatIndex_];
    return repeatCustom_;
}

std::wstring Dashboard::RepeatLabelText() const {
    if (repeatIndex_ >= 0 && repeatIndex_ < kRepeatCount) {
        return core::Format(L"Repeat · %s", kRepeatLabels[repeatIndex_]);
    }
    return core::Format(L"Repeat · %d min", repeatCustom_);
}

void Dashboard::InsertText(const std::wstring& s) {
    std::wstring& text = FieldText();
    size_t& caret = Caret();
    if (caret > text.size()) caret = text.size();
    text.insert(caret, s);
    caret += s.size();
    ::InvalidateRect(hwnd_, nullptr, FALSE);
}

void Dashboard::DeleteBack() {
    std::wstring& text = FieldText();
    size_t& caret = Caret();
    if (caret == 0 || text.empty()) return;
    if (caret > text.size()) caret = text.size();
    text.erase(caret - 1, 1);
    --caret;
    ::InvalidateRect(hwnd_, nullptr, FALSE);
}

void Dashboard::DeleteForward() {
    std::wstring& text = FieldText();
    size_t& caret = Caret();
    if (caret >= text.size()) return;
    text.erase(caret, 1);
    ::InvalidateRect(hwnd_, nullptr, FALSE);
}

void Dashboard::PasteClipboard() {
    if (!::OpenClipboard(hwnd_)) return;
    HANDLE h = ::GetClipboardData(CF_UNICODETEXT);
    if (h) {
        auto* p = (const wchar_t*)::GlobalLock(h);
        if (p) {
            std::wstring text(p);
            ::GlobalUnlock(h);
            for (auto& c : text)
                if (c == L'\r' || c == L'\n' || c == L'\t') c = L' ';
            InsertText(text);
        }
    }
    ::CloseClipboard();
}

void Dashboard::AfterSave() {
    title_.text.clear();
    title_.caret = 0;
    notes_.text.clear();
    notes_.caret = 0;
    editingId_.clear();
    pendingEmailPath_.clear();
    pendingIsEmail_ = false;
    deadline_ = 0;
    strict_ = false;
    priority_ = (int)Priority::Normal;
    focus_ = 0;
    ::SetFocus(hwnd_);
    ::InvalidateRect(hwnd_, nullptr, FALSE);
}

void Dashboard::CancelEdit() {
    title_.text.clear();
    title_.caret = 0;
    notes_.text.clear();
    notes_.caret = 0;
    editingId_.clear();
    pending_.clear();
    pendingEmailPath_.clear();
    pendingIsEmail_ = false;
    deadline_ = 0;
    strict_ = false;
    priority_ = (int)Priority::Normal;
    focus_ = -1;
    ::InvalidateRect(hwnd_, nullptr, FALSE);
}

bool Dashboard::SaveForm() {
    std::wstring title = core::Trim(title_.text);
    if (title.empty()) {
        SetFocusField(0);
        return false;
    }
    int repeat = RepeatValue();

    if (!editingId_.empty()) {
        if (!App::I().UpdateTask(editingId_, title, core::Trim(notes_.text), repeat, strict_,
                                 priority_, deadline_)) {
            CancelEdit();
            return false;
        }
        AfterSave();
        return true;
    }

    if (pendingIsEmail_) {
        App::I().AddEmail(title, core::Trim(notes_.text), pendingEmailPath_, repeat, strict_,
                          priority_, deadline_);
        pendingIsEmail_ = false;
        pendingEmailPath_.clear();
    } else {
        App::I().AddManual(title, core::Trim(notes_.text), repeat, strict_, priority_, deadline_);
    }

    if (!pending_.empty()) {
        ShowNextPending();
        return true;
    }

    AfterSave();
    return true;
}

void Dashboard::OpenDeadlinePicker() {
    if (!picker_) return;
    RECT rc{};
    ::GetClientRect(hwnd_, &rc);
    float w = (float)rc.right * 96.0f / (float)dpi_;
    float h = (float)rc.bottom * 96.0f / (float)dpi_;
    Geo g = MakeGeo(w, h, !editingId_.empty());
    POINT p{(LONG)(g.deadlineChip.left * dpi_ / 96.0f),
            (LONG)(g.deadlineChip.bottom * dpi_ / 96.0f)};
    ::ClientToScreen(hwnd_, &p);
    RECT anchor{p.x, p.y, p.x + (LONG)(g.deadlineChip.right - g.deadlineChip.left), p.y};
    picker_->Open(deadline_, anchor);
}

std::vector<const ReminderItem*> Dashboard::BuildItems(int64_t now) {
    AppState& st = App::I().state();
    auto active = urgency::Ranked(st, now);
    if (!showCompleted_) return active;

    std::vector<const ReminderItem*> done;
    for (const auto& t : st.tasks)
        if (t.completed) done.push_back(&t);
    std::sort(done.begin(), done.end(),
              [](const ReminderItem* a, const ReminderItem* b) { return a->createdAt > b->createdAt; });
    active.insert(active.end(), done.begin(), done.end());
    return active;
}

D2D1_RECT_F Dashboard::RowRect(int index, float w) const {
    float top = kListTop + index * kRowStep - scroll_;
    return D2D1::RectF(kPad, top, w - kPad, top + kRowH);
}

int Dashboard::RowAt(float y, int count) const {
    float rel = y - kListTop + scroll_;
    if (rel < 0.0f) return -1;
    int idx = (int)std::floor(rel / kRowStep);
    if (idx < 0 || idx >= count) return -1;
    if (rel - idx * kRowStep > kRowH) return -1;
    return idx;
}

void Dashboard::EnsureTarget() {
    RECT rc{};
    ::GetClientRect(hwnd_, &rc);
    if (rc.right <= 0 || rc.bottom <= 0) return;
    if (!rt_) {
        D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties();
        D2D1_SIZE_U size = D2D1::SizeU((UINT32)rc.right, (UINT32)rc.bottom);
        if (FAILED(ui::Factory()->CreateHwndRenderTarget(props,
                                                         D2D1::HwndRenderTargetProperties(hwnd_, size),
                                                         &rt_)))
            return;
        rt_->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        rt_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_CLEARTYPE);
        rt_->SetDpi((float)dpi_, (float)dpi_);
    }
}

void Dashboard::Paint() {
    EnsureTarget();
    if (!rt_) return;

    RECT rc{};
    ::GetClientRect(hwnd_, &rc);
    if (rc.right <= 0 || rc.bottom <= 0) return;
    D2D1_SIZE_U px = D2D1::SizeU((UINT32)rc.right, (UINT32)rc.bottom);
    if (rt_->GetPixelSize() != px) rt_->Resize(px);
    rt_->SetDpi((float)dpi_, (float)dpi_);

    float w = (float)rc.right * 96.0f / (float)dpi_;
    float h = (float)rc.bottom * 96.0f / (float)dpi_;
    bool editing = !editingId_.empty();
    Geo g = MakeGeo(w, h, editing);

    AppState& st = App::I().state();
    int64_t now = core::NowUnix();
    auto items = BuildItems(now);

    int activeCount = 0, overdueCount = 0, strictCount = 0, completedCount = 0;
    for (const auto& t : st.tasks) {
        if (t.completed) {
            ++completedCount;
            continue;
        }
        ++activeCount;
        if (t.strict) ++strictCount;
        if (urgency::IsOverdue(t, now)) ++overdueCount;
    }

    rt_->BeginDraw();
    rt_->SetTransform(D2D1::Matrix3x2F::Identity());

    // Backdrop: vertical gradient with soft accent blooms for depth.
    ui::RoundGradient(rt_.Get(), D2D1::RectF(0.0f, 0.0f, w, h), 0.0f, ui::Col(0x151B25),
                      ui::Col(theme::BgDeep));
    ui::Glow(rt_.Get(), 60.0f, 0.0f, 380.0f, ui::Col(theme::Accent, 0.11f));
    ui::Glow(rt_.Get(), w - 30.0f, h + 40.0f, 340.0f, ui::Col(theme::Accent2, 0.07f));

    // ---- header -------------------------------------------------------
    D2D1_RECT_F logo = D2D1::RectF(kPad, 24.0f, kPad + 34.0f, 58.0f);
    ui::RoundGradient(rt_.Get(), logo, 10.0f, ui::Col(0x7FA8FF), ui::Col(0x3E63DF));
    ui::Circle(rt_.Get(), kPad + 17.0f, 41.0f, 4.6f, ui::Col(0xFFFFFF, 0.95f));

    ui::Text(rt_.Get(), L"Persistent Reminder",
             D2D1::RectF(kPad + 46.0f, 18.0f, w - 380.0f, 50.0f), 22.0f, ui::Col(theme::Text),
             DWRITE_FONT_WEIGHT_BOLD);

    std::wstring subtitle = core::Format(L"%d active  ·  %d overdue  ·  %d strict", activeCount,
                                         overdueCount, strictCount);
    ui::Text(rt_.Get(), subtitle, D2D1::RectF(kPad + 47.0f, 52.0f, w - 380.0f, 74.0f), 11.5f,
             ui::Col(theme::Muted));

    auto ghostButton = [&](const D2D1_RECT_F& r, const std::wstring& label, bool hot, bool active) {
        if (active) {
            ui::Round(rt_.Get(), r, 11.0f, ui::Col(theme::Accent, 0.16f));
            ui::RoundLine(rt_.Get(), r, 11.0f, ui::Col(theme::Accent, 0.55f), 1.0f);
        } else {
            ui::Round(rt_.Get(), r, 11.0f, ui::Col(hot ? theme::CardHover : theme::Card));
            ui::RoundLine(rt_.Get(), r, 11.0f, ui::Col(theme::Stroke, hot ? 1.0f : 0.75f), 1.0f);
        }
        ui::Text(rt_.Get(), label, r, 11.5f,
                 ui::Col(active ? 0xDCE8FF : (hot ? theme::Text : theme::Muted)),
                 DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_TEXT_ALIGNMENT_CENTER);
    };

    {
        std::wstring label = showCompleted_ ? L"Hide completed"
                                            : core::Format(L"Completed · %d", completedCount);
        ghostButton(g.completedChip, label, hover_ == CtlCompleted, showCompleted_);
    }
    ghostButton(g.briefingBtn, L"Daily briefing", hover_ == CtlBriefing, false);

    {
        // Settings: a compact hamburger button that opens the menu.
        bool hot = hover_ == CtlSettings;
        ui::Round(rt_.Get(), g.settingsBtn, 11.0f, ui::Col(hot ? theme::CardHover : theme::Card));
        ui::RoundLine(rt_.Get(), g.settingsBtn, 11.0f, ui::Col(theme::Stroke, hot ? 1.0f : 0.75f),
                      1.0f);
        float cx = (g.settingsBtn.left + g.settingsBtn.right) * 0.5f;
        float cy = (g.settingsBtn.top + g.settingsBtn.bottom) * 0.5f;
        for (int i = -1; i <= 1; ++i) {
            ui::Round(rt_.Get(),
                      D2D1::RectF(cx - 7.0f, cy + i * 5.0f - 1.0f, cx + 7.0f, cy + i * 5.0f + 1.0f),
                      1.0f, ui::Col(hot ? theme::Text : theme::Muted));
        }
    }

    // ---- form card ----------------------------------------------------
    ui::RoundGradient(rt_.Get(), g.card, 18.0f, ui::Col(0x222A36), ui::Col(0x181D26));
    ui::RoundLine(rt_.Get(), g.card, 18.0f, ui::Col(0x333D4E, 0.95f), 1.0f);
    ui::Line(rt_.Get(), g.card.left + 20.0f, g.card.top + 0.6f, g.card.right - 20.0f,
             g.card.top + 0.6f, ui::Col(0xFFFFFF, 0.07f), 1.0f);

    const wchar_t* cardLabel =
        editing ? L"EDIT REMINDER" : (pendingIsEmail_ ? L"NEW EMAIL REMINDER" : L"NEW REMINDER");
    ui::Text(rt_.Get(), cardLabel,
             D2D1::RectF(g.card.left + 18.0f, 108.0f, g.card.right - 16.0f, 122.0f), 9.0f,
             ui::Col(editing || pendingIsEmail_ ? theme::Accent : theme::Faint),
             DWRITE_FONT_WEIGHT_SEMI_BOLD);
    if (pendingIsEmail_) {
        ui::Text(rt_.Get(), L"Set a deadline and priority, then Add",
                 D2D1::RectF(g.card.left + 180.0f, 108.0f, g.card.right - 16.0f, 122.0f), 9.0f,
                 ui::Col(theme::Accent, 0.9f), DWRITE_FONT_WEIGHT_SEMI_BOLD,
                 DWRITE_TEXT_ALIGNMENT_TRAILING);
    }

    DrawField(rt_.Get(), g.titleField, title_.text, title_.caret,
              focus_ == 0 && ::GetFocus() == hwnd_, caretOn_, L"What do you need to remember?");
    DrawField(rt_.Get(), g.notesField, notes_.text, notes_.caret,
              focus_ == 1 && ::GetFocus() == hwnd_, caretOn_, L"Notes or sender (optional)");

    {
        bool hot = hover_ == CtlSave;
        D2D1_COLOR_F a = hot ? ui::Mix(ui::Col(theme::Accent), ui::Col(0xFFFFFF), 0.16f)
                             : ui::Col(theme::Accent);
        D2D1_COLOR_F b = hot ? ui::Mix(ui::Col(theme::Accent2), ui::Col(0xFFFFFF), 0.12f)
                             : ui::Col(theme::Accent2);
        ui::RoundGradient(rt_.Get(), g.saveBtn, 11.0f, a, b, true);
        ui::Line(rt_.Get(), g.saveBtn.left + 12.0f, g.saveBtn.top + 1.0f, g.saveBtn.right - 12.0f,
                 g.saveBtn.top + 1.0f, ui::Col(0xFFFFFF, 0.22f), 1.0f);
        ui::Text(rt_.Get(), editing ? L"Save" : L"Add task", g.saveBtn, 12.5f, ui::Col(0xFFFFFF),
                 DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_TEXT_ALIGNMENT_CENTER);
    }
    if (editing) {
        bool hot = hover_ == CtlCancel;
        ui::Round(rt_.Get(), g.cancelBtn, 11.0f, ui::Col(hot ? 0x3A2530 : 0x2A2130));
        ui::RoundLine(rt_.Get(), g.cancelBtn, 11.0f, ui::Col(0x533040, 0.9f), 1.0f);
        ui::Text(rt_.Get(), L"Cancel", g.cancelBtn, 11.5f, ui::Col(0xD9B6C2),
                 DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_TEXT_ALIGNMENT_CENTER);
    }

    // Repeat
    DrawChip(rt_.Get(), g.repeatChip, RepeatLabelText(), hover_ == CtlRepeat, false, theme::Accent);

    // Priority (dot + label)
    {
        bool hot = hover_ == CtlPriority;
        D2D1_COLOR_F pc = urgency::PriorityColor(priority_);
        ui::Round(rt_.Get(), g.priorityChip, 11.0f,
                  ui::Col(hot ? theme::CardHover : theme::Field));
        ui::RoundLine(rt_.Get(), g.priorityChip, 11.0f,
                      priority_ != (int)Priority::Normal ? ui::Alpha(pc, 0.85f)
                                                         : ui::Col(theme::Stroke, 0.75f),
                      1.0f);
        ui::Circle(rt_.Get(), g.priorityChip.left + 15.0f,
                   (g.priorityChip.top + g.priorityChip.bottom) / 2.0f, 3.6f, pc);
        std::wstring label = L"Priority · ";
        const wchar_t* pl = urgency::PriorityLabel(priority_);
        std::wstring pretty;
        for (const wchar_t* c = pl; *c; ++c) pretty.push_back((wchar_t)towlower(*c));
        if (!pretty.empty()) pretty[0] = (wchar_t)towupper(pretty[0]);
        label += pretty;
        ui::Text(rt_.Get(), label,
                 D2D1::RectF(g.priorityChip.left + 26.0f, g.priorityChip.top,
                             g.priorityChip.right - 6.0f, g.priorityChip.bottom),
                 11.0f, ui::Col(theme::Text), DWRITE_FONT_WEIGHT_SEMI_BOLD);
    }

    // Deadline
    {
        bool hot = hover_ == CtlDeadline;
        bool set = deadline_ > 0;
        bool late = set && deadline_ <= now;
        ui::Round(rt_.Get(), g.deadlineChip, 11.0f,
                  ui::Col(set ? (late ? 0x3A1D22 : 0x1D2C40) : (hot ? theme::CardHover : theme::Field)));
        ui::RoundLine(rt_.Get(), g.deadlineChip, 11.0f,
                      ui::Col(set ? (late ? theme::Danger : theme::Accent) : theme::Stroke, 0.8f), 1.0f);
        std::wstring label = set ? core::Format(L"Due %s", FormatWhen(deadline_).c_str())
                                 : L"No deadline";
        ui::Text(rt_.Get(), label,
                 D2D1::RectF(g.deadlineChip.left + 13.0f, g.deadlineChip.top,
                             g.deadlineChip.right - 8.0f, g.deadlineChip.bottom),
                 11.0f, ui::Col(set ? (late ? 0xFF9B9B : 0xBFD4EF) : theme::Muted),
                 DWRITE_FONT_WEIGHT_SEMI_BOLD);
    }

    // Strict
    {
        bool hot = hover_ == CtlStrict;
        ui::Round(rt_.Get(), g.strictChip, 11.0f,
                  ui::Col(strict_ ? 0x4A1F22 : (hot ? theme::CardHover : theme::Field)));
        ui::RoundLine(rt_.Get(), g.strictChip, 11.0f,
                      ui::Col(strict_ ? theme::Danger : theme::Stroke, strict_ ? 1.0f : 0.75f), 1.0f);
        D2D1_RECT_F box = D2D1::RectF(g.strictChip.left + 11.0f, g.strictChip.top + 8.0f,
                                      g.strictChip.left + 29.0f, g.strictChip.top + 26.0f);
        ui::Round(rt_.Get(), box, 5.0f, ui::Col(strict_ ? theme::Danger : 0x121722));
        ui::RoundLine(rt_.Get(), box, 5.0f, ui::Col(strict_ ? theme::Danger : theme::Stroke), 1.2f);
        if (strict_) {
            ui::Text(rt_.Get(), L"!", box, 11.0f, ui::Col(0xFFFFFF), DWRITE_FONT_WEIGHT_BOLD,
                     DWRITE_TEXT_ALIGNMENT_CENTER);
        }
        ui::Text(rt_.Get(), L"Strict", D2D1::RectF(g.strictChip.left + 35.0f, g.strictChip.top,
                                                  g.strictChip.right - 6.0f, g.strictChip.bottom),
                 11.0f, ui::Col(strict_ ? 0xFFD7D7 : theme::Muted), DWRITE_FONT_WEIGHT_SEMI_BOLD);
    }

    // ---- task list ----------------------------------------------------
    ui::Text(rt_.Get(), L"TASKS", D2D1::RectF(kPad + 2.0f, 264.0f, 120.0f, 280.0f), 9.0f,
             ui::Col(theme::Faint), DWRITE_FONT_WEIGHT_SEMI_BOLD);
    {
        std::wstring rightLabel =
            showCompleted_ ? core::Format(L"%d shown", (int)items.size())
                           : core::Format(L"%d open", (int)items.size());
        ui::Text(rt_.Get(), rightLabel,
                 D2D1::RectF(w - kPad - 140.0f, 264.0f, w - kPad - 2.0f, 280.0f), 9.0f,
                 ui::Col(theme::Faint), DWRITE_FONT_WEIGHT_SEMI_BOLD,
                 DWRITE_TEXT_ALIGNMENT_TRAILING);
    }

    float viewH = g.listArea.bottom - g.listArea.top;
    float contentH = items.empty() ? 0.0f : (items.size() * kRowStep - (kRowStep - kRowH));
    float maxScroll = std::max(0.0f, contentH - viewH);
    if (scroll_ > maxScroll) scroll_ = maxScroll;
    if (scroll_ < 0.0f) scroll_ = 0.0f;

    if (items.empty() && !showCompleted_) {
        float cx = w * 0.5f;
        ui::Circle(rt_.Get(), cx, g.listArea.top + 62.0f, 26.0f, ui::Col(0xFFFFFF, 0.035f));
        ui::RoundLine(rt_.Get(), D2D1::RectF(cx - 26.0f, g.listArea.top + 36.0f, cx + 26.0f,
                                             g.listArea.top + 88.0f),
                      26.0f, ui::Col(0xFFFFFF, 0.06f), 1.0f);
        ui::Text(rt_.Get(), L"+", D2D1::RectF(cx - 30.0f, g.listArea.top + 34.0f, cx + 30.0f,
                                              g.listArea.top + 90.0f),
                 24.0f, ui::Col(theme::Accent, 0.85f), DWRITE_FONT_WEIGHT_NORMAL,
                 DWRITE_TEXT_ALIGNMENT_CENTER);
        ui::Text(rt_.Get(), L"No tasks yet",
                 D2D1::RectF(g.listArea.left, g.listArea.top + 108.0f, g.listArea.right,
                             g.listArea.top + 140.0f),
                 16.0f, ui::Col(theme::Muted), DWRITE_FONT_WEIGHT_SEMI_BOLD,
                 DWRITE_TEXT_ALIGNMENT_CENTER);
        ui::Text(rt_.Get(), L"Drop an email on the edge tab, or add a reminder above.",
                 D2D1::RectF(g.listArea.left, g.listArea.top + 142.0f, g.listArea.right,
                             g.listArea.top + 166.0f),
                 12.0f, ui::Col(theme::Faint), DWRITE_FONT_WEIGHT_NORMAL,
                 DWRITE_TEXT_ALIGNMENT_CENTER);
    }

    rt_->PushAxisAlignedClip(g.listArea, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);

    for (int i = 0; i < (int)items.size(); ++i) {
        float top = kListTop + i * kRowStep - scroll_;
        if (top > g.listArea.bottom) break;
        if (top + kRowH < g.listArea.top) continue;

        const ReminderItem* t = items[(size_t)i];
        bool done = t->completed;
        bool rowHot = hoverRow_ == i && !done;
        D2D1_RECT_F row = D2D1::RectF(kPad, top, w - kPad, top + kRowH);
        ui::Round(rt_.Get(), row, 16.0f,
                  ui::Col(done ? 0x181D25 : (rowHot ? theme::CardHover : theme::Card)));
        ui::RoundLine(rt_.Get(), row, 16.0f,
                      ui::Col(0xFFFFFF, done ? 0.03f : (rowHot ? 0.10f : 0.05f)), 1.0f);

        D2D1_COLOR_F accent = done ? ui::Col(0x3A4252) : urgency::Color(*t, now);
        D2D1_COLOR_F accentTop = ui::Mix(accent, ui::Col(0xFFFFFF), 0.25f);
        ui::RoundGradient(rt_.Get(),
                          D2D1::RectF(row.left + 14.0f, top + 18.0f, row.left + 18.0f, top + 70.0f),
                          2.0f, accentTop, accent);

        RowBtns btns = RowButtons(row);
        float titleRight = btns.start - 14.0f;

        ui::Text(rt_.Get(), t->title,
                 D2D1::RectF(row.left + 28.0f, top + 12.0f, titleRight, top + 40.0f), 15.0f,
                 ui::Col(done ? theme::Faint : theme::Text), DWRITE_FONT_WEIGHT_SEMI_BOLD);

        float metaX = row.left + 28.0f;
        if (!done && t->priority != (int)Priority::Normal) {
            D2D1_COLOR_F pc = urgency::PriorityColor(t->priority);
            metaX += ui::Tag(rt_.Get(), metaX, top + 45.0f, urgency::PriorityLabel(t->priority),
                             8.5f, ui::Mix(pc, ui::Col(0xFFFFFF), 0.45f), ui::Alpha(pc, 0.20f));
            metaX += 8.0f;
        }
        if (!done && t->hasDeadline()) {
            std::wstring dt = urgency::DeadlineText(*t, now);
            bool over = urgency::IsOverdue(*t, now);
            bool soon = !over && (t->deadlineAt - now) <= 7200;
            D2D1_COLOR_F fg = ui::Col(over ? 0xFF9FA5 : (soon ? 0xFFC46B : 0xA9C0DB));
            D2D1_COLOR_F bg = ui::Col(over ? 0x3B1C20 : (soon ? 0x3A2E16 : 0x1E2A3C), 0.95f);
            metaX += ui::Tag(rt_.Get(), metaX, top + 45.0f, dt, 10.0f, fg, bg);
            metaX += 8.0f;
        }

        std::wstring meta;
        if (done) {
            meta = L"Completed";
            if (!t->notes.empty()) meta += L"  ·  " + t->notes;
            meta += L"  ·  " + urgency::AgeText(*t, now);
        } else {
            if (!t->notes.empty()) meta += t->notes + L"  ·  ";
            meta += urgency::AgeText(*t, now);
            if (t->snoozeCount > 0) meta += core::Format(L"  ·  snoozed %dx", t->snoozeCount);
            meta += L"  ·  ";
            meta += urgency::NextTriggerText(*t, now);
            if (t->repeatMinutes > 0) meta += core::Format(L"  ·  every %dm", t->repeatMinutes);
        }

        bool showBadge = t->strict && !done;
        float metaRight = titleRight;
        if (showBadge) {
            D2D1_RECT_F badge = D2D1::RectF(btns.start - 8.0f - 104.0f, top + 44.0f,
                                            btns.start - 8.0f, top + 66.0f);
            ui::Round(rt_.Get(), badge, 7.0f, ui::Col(0x4A1F22, 0.95f));
            ui::Text(rt_.Get(), L"MUST DO TODAY", badge, 8.5f, ui::Col(0xFF9B9B),
                     DWRITE_FONT_WEIGHT_BOLD, DWRITE_TEXT_ALIGNMENT_CENTER);
            metaRight = badge.left - 10.0f;
        }
        if (metaX < metaRight) {
            ui::Text(rt_.Get(), meta, D2D1::RectF(metaX, top + 44.0f, metaRight, top + 66.0f), 11.0f,
                     ui::Col(done ? theme::Faint : theme::Muted));
        }

        bool rh = hoverRow_ == i;
        if (done) {
            DrawButton(rt_.Get(), btns.done, L"Restore", rh && hoverBtn_ == 1, theme::Good);
        } else {
            DrawButton(rt_.Get(), btns.done, L"Done", rh && hoverBtn_ == 1, theme::Good);
            DrawButton(rt_.Get(), btns.snooze, L"Snooze", rh && hoverBtn_ == 2);
        }
        if (t->isEmail()) DrawButton(rt_.Get(), btns.mail, L"Open", rh && hoverBtn_ == 3, theme::Accent);
    }

    rt_->PopAxisAlignedClip();

    // Slim scroll indicator.
    if (contentH > viewH) {
        float trackX = w - 12.0f;
        float trackTop = g.listArea.top;
        float trackH = viewH;
        float thumbH = std::max(36.0f, trackH * viewH / contentH);
        float range = std::max(1.0f, contentH - viewH);
        float thumbY = trackTop + (trackH - thumbH) * (scroll_ / range);
        ui::Round(rt_.Get(), D2D1::RectF(trackX - 2.0f, trackTop, trackX + 2.0f, trackTop + trackH),
                  2.0f, ui::Col(0xFFFFFF, 0.04f));
        ui::Round(rt_.Get(), D2D1::RectF(trackX - 2.0f, thumbY, trackX + 2.0f, thumbY + thumbH),
                  2.0f, ui::Col(0xFFFFFF, 0.18f));
    }

    if (dropHover_) {
        D2D1_RECT_F border = D2D1::RectF(4.0f, 4.0f, w - 4.0f, h - 4.0f);
        ui::RoundLine(rt_.Get(), border, 18.0f, ui::Col(theme::Accent, 0.9f), 2.0f);
    }

    HRESULT hr = rt_->EndDraw();
    if (hr == D2DERR_RECREATE_TARGET) {
        rt_.Reset();
        ::InvalidateRect(hwnd_, nullptr, FALSE);
    }
}

LRESULT Dashboard::Handle(UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE:
            return 0;

        case WM_ERASEBKGND:
            return 1;

        case WM_PAINT: {
            PAINTSTRUCT ps{};
            ::BeginPaint(hwnd_, &ps);
            Paint();
            ::EndPaint(hwnd_, &ps);
            return 0;
        }

        case WM_SIZE: {
            if (rt_) rt_->Resize(D2D1::SizeU((UINT32)LOWORD(lp), (UINT32)HIWORD(lp)));
            ::InvalidateRect(hwnd_, nullptr, FALSE);
            return 0;
        }

        case WM_EXITSIZEMOVE: {
            RECT r{};
            ::GetWindowRect(hwnd_, &r);
            AppState& st = App::I().state();
            st.winX = r.left;
            st.winY = r.top;
            st.winW = r.right - r.left;
            st.winH = r.bottom - r.top;
            App::I().Save();
            return 0;
        }

        case WM_DPICHANGED: {
            dpi_ = HIWORD(wp);
            if (rt_) rt_->SetDpi((float)dpi_, (float)dpi_);
            RECT* suggested = reinterpret_cast<RECT*>(lp);
            if (suggested) {
                ::SetWindowPos(hwnd_, nullptr, suggested->left, suggested->top,
                               suggested->right - suggested->left, suggested->bottom - suggested->top,
                               SWP_NOZORDER | SWP_NOACTIVATE);
            }
            ::InvalidateRect(hwnd_, nullptr, FALSE);
            return 0;
        }

        case WM_GETMINMAXINFO: {
            auto* mmi = reinterpret_cast<MINMAXINFO*>(lp);
            mmi->ptMinTrackSize.x = (LONG)(780 * dpi_ / 96);
            mmi->ptMinTrackSize.y = (LONG)(600 * dpi_ / 96);
            return 0;
        }

        case WM_SETFOCUS:
            ::SetTimer(hwnd_, kCaretTimer, 530, nullptr);
            caretOn_ = true;
            ::InvalidateRect(hwnd_, nullptr, FALSE);
            return 0;

        case WM_KILLFOCUS:
            ::KillTimer(hwnd_, kCaretTimer);
            caretOn_ = false;
            ::InvalidateRect(hwnd_, nullptr, FALSE);
            return 0;

        case WM_TIMER:
            if (wp == kCaretTimer) {
                caretOn_ = !caretOn_;
                ::InvalidateRect(hwnd_, nullptr, FALSE);
            }
            return 0;

        case WM_MOUSEMOVE: {
            TRACKMOUSEEVENT tme{};
            tme.cbSize = sizeof(tme);
            tme.dwFlags = TME_LEAVE;
            tme.hwndTrack = hwnd_;
            ::TrackMouseEvent(&tme);

            float x = (float)GET_X_LPARAM(lp) * 96.0f / (float)dpi_;
            float y = (float)GET_Y_LPARAM(lp) * 96.0f / (float)dpi_;
            RECT rc{};
            ::GetClientRect(hwnd_, &rc);
            float w = (float)rc.right * 96.0f / (float)dpi_;
            float h = (float)rc.bottom * 96.0f / (float)dpi_;
            Geo g = MakeGeo(w, h, !editingId_.empty());

            int hov = CtlNone;
            int rowIdx = -1;
            int btn = 0;

            if (ui::Inside(g.saveBtn, x, y)) hov = CtlSave;
            else if (editingId_.empty() ? false : ui::Inside(g.cancelBtn, x, y)) hov = CtlCancel;
            else if (ui::Inside(g.repeatChip, x, y)) hov = CtlRepeat;
            else if (ui::Inside(g.priorityChip, x, y)) hov = CtlPriority;
            else if (ui::Inside(g.deadlineChip, x, y)) hov = CtlDeadline;
            else if (ui::Inside(g.strictChip, x, y)) hov = CtlStrict;
            else if (ui::Inside(g.briefingBtn, x, y)) hov = CtlBriefing;
            else if (ui::Inside(g.completedChip, x, y)) hov = CtlCompleted;
            else if (ui::Inside(g.settingsBtn, x, y)) hov = CtlSettings;
            else if (ui::Inside(g.titleField, x, y)) hov = CtlTitle;
            else if (ui::Inside(g.notesField, x, y)) hov = CtlNotes;
            else if (ui::Inside(g.listArea, x, y)) {
                auto items = BuildItems(core::NowUnix());
                int idx = RowAt(y, (int)items.size());
                if (idx >= 0) {
                    rowIdx = idx;
                    D2D1_RECT_F rr = RowRect(idx, w);
                    RowBtns b = RowButtons(rr);
                    if (ui::Inside(b.done, x, y)) btn = 1;
                    else if (!items[(size_t)idx]->completed && ui::Inside(b.snooze, x, y)) btn = 2;
                    else if (items[(size_t)idx]->isEmail() && ui::Inside(b.mail, x, y)) btn = 3;
                }
            }

            if (hov != hover_ || rowIdx != hoverRow_ || btn != hoverBtn_) {
                hover_ = hov;
                hoverRow_ = rowIdx;
                hoverBtn_ = btn;
                ::InvalidateRect(hwnd_, nullptr, FALSE);
            }
            return 0;
        }

        case WM_SETCURSOR: {
            if (hover_ != CtlNone || hoverBtn_ != 0) {
                ::SetCursor(::LoadCursorW(nullptr, IDC_HAND));
                return TRUE;
            }
            break;
        }

        case WM_MOUSELEAVE:
            hover_ = CtlNone;
            hoverRow_ = -1;
            hoverBtn_ = 0;
            ::InvalidateRect(hwnd_, nullptr, FALSE);
            return 0;

        case WM_MOUSEWHEEL: {
            int delta = GET_WHEEL_DELTA_WPARAM(wp);
            scroll_ -= (float)delta / 120.0f * 72.0f;
            if (scroll_ < 0.0f) scroll_ = 0.0f;
            ::InvalidateRect(hwnd_, nullptr, FALSE);
            return 0;
        }

        case WM_LBUTTONUP: {
            float x = (float)GET_X_LPARAM(lp) * 96.0f / (float)dpi_;
            float y = (float)GET_Y_LPARAM(lp) * 96.0f / (float)dpi_;
            RECT rc{};
            ::GetClientRect(hwnd_, &rc);
            float w = (float)rc.right * 96.0f / (float)dpi_;
            float h = (float)rc.bottom * 96.0f / (float)dpi_;
            bool editing = !editingId_.empty();
            Geo g = MakeGeo(w, h, editing);

            if (ui::Inside(g.saveBtn, x, y)) {
                SaveForm();
            } else if (editing && ui::Inside(g.cancelBtn, x, y)) {
                CancelEdit();
            } else if (ui::Inside(g.repeatChip, x, y)) {
                ShowRepeatMenu();
            } else if (ui::Inside(g.priorityChip, x, y)) {
                priority_ = (priority_ + 1) % 4;
                ::InvalidateRect(hwnd_, nullptr, FALSE);
            } else if (ui::Inside(g.deadlineChip, x, y)) {
                OpenDeadlinePicker();
            } else if (ui::Inside(g.strictChip, x, y)) {
                strict_ = !strict_;
                ::InvalidateRect(hwnd_, nullptr, FALSE);
            } else if (ui::Inside(g.briefingBtn, x, y)) {
                App::I().ShowBriefing(true);
            } else if (ui::Inside(g.settingsBtn, x, y)) {
                ShowSettingsMenu();
            } else if (ui::Inside(g.completedChip, x, y)) {
                showCompleted_ = !showCompleted_;
                scroll_ = 0.0f;
                ::InvalidateRect(hwnd_, nullptr, FALSE);
            } else if (ui::Inside(g.titleField, x, y)) {
                SetFocusField(0);
                ::SetFocus(hwnd_);
            } else if (ui::Inside(g.notesField, x, y)) {
                SetFocusField(1);
                ::SetFocus(hwnd_);
            } else if (ui::Inside(g.listArea, x, y)) {
                auto items = BuildItems(core::NowUnix());
                int idx = RowAt(y, (int)items.size());
                if (idx >= 0) {
                    D2D1_RECT_F rr = RowRect(idx, w);
                    RowBtns b = RowButtons(rr);
                    const ReminderItem* t = items[(size_t)idx];
                    std::wstring id = t->id;
                    if (ui::Inside(b.done, x, y)) {
                        if (t->completed) {
                            App::I().Restore(id);
                        } else {
                            App::I().Complete(id);
                        }
                    } else if (!t->completed && ui::Inside(b.snooze, x, y)) {
                        App::I().Snooze(id, 60);
                    } else if (t->isEmail() && ui::Inside(b.mail, x, y)) {
                        App::I().OpenEmail(id);
                    }
                }
            }
            return 0;
        }

        case WM_LBUTTONDBLCLK: {
            float x = (float)GET_X_LPARAM(lp) * 96.0f / (float)dpi_;
            float y = (float)GET_Y_LPARAM(lp) * 96.0f / (float)dpi_;
            RECT rc{};
            ::GetClientRect(hwnd_, &rc);
            float w = (float)rc.right * 96.0f / (float)dpi_;
            float h = (float)rc.bottom * 96.0f / (float)dpi_;
            Geo g = MakeGeo(w, h, !editingId_.empty());
            if (!ui::Inside(g.listArea, x, y)) return 0;
            auto items = BuildItems(core::NowUnix());
            int idx = RowAt(y, (int)items.size());
            if (idx >= 0) BeginEdit(items[(size_t)idx]->id);
            return 0;
        }

        case WM_RBUTTONUP: {
            float x = (float)GET_X_LPARAM(lp) * 96.0f / (float)dpi_;
            float y = (float)GET_Y_LPARAM(lp) * 96.0f / (float)dpi_;
            RECT rc{};
            ::GetClientRect(hwnd_, &rc);
            float w = (float)rc.right * 96.0f / (float)dpi_;
            float h = (float)rc.bottom * 96.0f / (float)dpi_;
            Geo g = MakeGeo(w, h, !editingId_.empty());
            if (!ui::Inside(g.listArea, x, y)) return 0;
            auto items = BuildItems(core::NowUnix());
            int idx = RowAt(y, (int)items.size());
            if (idx < 0) return 0;
            const ReminderItem* t = items[(size_t)idx];
            std::wstring id = t->id;
            std::wstring title = t->title;
            bool done = t->completed;

            HMENU menu = ::CreatePopupMenu();
            ::AppendMenuW(menu, MF_STRING, 1, L"Edit…");
            ::AppendMenuW(menu, MF_STRING, 2, L"Duplicate");
            ::AppendMenuW(menu, MF_STRING, 3, t->strict ? L"Clear strict flag" : L"Mark strict");
            ::AppendMenuW(menu, MF_STRING, 4, L"Snooze 1 hour");
            ::AppendMenuW(menu, MF_STRING, 5, L"Snooze until tomorrow 09:00");
            ::AppendMenuW(menu, MF_STRING, 6, L"Open email");
            ::AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
            if (done) ::AppendMenuW(menu, MF_STRING, 7, L"Restore task");
            ::AppendMenuW(menu, MF_STRING, 8, L"Delete task");
            ::EnableMenuItem(menu, 6, t->isEmail() ? MF_ENABLED : MF_GRAYED);
            ::EnableMenuItem(menu, 2, done ? MF_GRAYED : MF_ENABLED);
            ::EnableMenuItem(menu, 4, done ? MF_GRAYED : MF_ENABLED);
            ::EnableMenuItem(menu, 5, done ? MF_GRAYED : MF_ENABLED);
            ::EnableMenuItem(menu, 7, done ? MF_ENABLED : MF_GRAYED);

            POINT pt{};
            ::GetCursorPos(&pt);
            int cmd = ::TrackPopupMenu(menu, TPM_RIGHTBUTTON | TPM_RETURNCMD, pt.x, pt.y, 0, hwnd_, nullptr);
            ::DestroyMenu(menu);

            if (cmd == 1) App::I().EditTask(id);
            else if (cmd == 2) App::I().Duplicate(id);
            else if (cmd == 3) App::I().ToggleStrict(id);
            else if (cmd == 4) App::I().Snooze(id, 60);
            else if (cmd == 5) App::I().SnoozeUntil(id, App::I().TomorrowNineAm());
            else if (cmd == 6) App::I().OpenEmail(id);
            else if (cmd == 7) App::I().Restore(id);
            else if (cmd == 8) {
                std::wstring q = core::Format(L"Delete \"%s\"?", title.c_str());
                if (::MessageBoxW(hwnd_, q.c_str(), L"Persistent Reminder",
                                  MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) == IDYES) {
                    App::I().Delete(id);
                }
            }
            return 0;
        }

        case WM_KEYDOWN: {
            if (focus_ < 0) {
                focus_ = 0;
                title_.caret = title_.text.size();
            }
            bool ctrl = (::GetKeyState(VK_CONTROL) & 0x8000) != 0;
            switch (wp) {
                case VK_RETURN: SaveForm(); return 0;
                case VK_ESCAPE:
                    if (!editingId_.empty())
                        CancelEdit();
                    else {
                        focus_ = -1;
                        ::InvalidateRect(hwnd_, nullptr, FALSE);
                    }
                    return 0;
                case VK_TAB:
                    focus_ = focus_ == 0 ? 1 : 0;
                    SetFocusField(focus_);
                    return 0;
                case VK_BACK: DeleteBack(); return 0;
                case VK_DELETE: DeleteForward(); return 0;
                case VK_LEFT:
                    if (Caret() > 0) --Caret();
                    caretOn_ = true;
                    ::InvalidateRect(hwnd_, nullptr, FALSE);
                    return 0;
                case VK_RIGHT:
                    if (Caret() < FieldText().size()) ++Caret();
                    caretOn_ = true;
                    ::InvalidateRect(hwnd_, nullptr, FALSE);
                    return 0;
                case VK_HOME: Caret() = 0; ::InvalidateRect(hwnd_, nullptr, FALSE); return 0;
                case VK_END: Caret() = FieldText().size(); ::InvalidateRect(hwnd_, nullptr, FALSE); return 0;
                case 'V':
                    if (ctrl) {
                        PasteClipboard();
                        return 0;
                    }
                    break;
                case 'A':
                    if (ctrl) {
                        FieldText().clear();
                        Caret() = 0;
                        ::InvalidateRect(hwnd_, nullptr, FALSE);
                        return 0;
                    }
                    break;
                default: break;
            }
            return 0;
        }

        case WM_CHAR: {
            wchar_t ch = (wchar_t)wp;
            if (ch >= 32 && ch != 127) {
                if (focus_ < 0) {
                    focus_ = 0;
                    title_.caret = title_.text.size();
                }
                InsertText(std::wstring(1, ch));
            }
            return 0;
        }

        case WM_CLOSE:
            if (picker_) picker_->Hide();
            ::ShowWindow(hwnd_, SW_HIDE);
            return 0;

        case WM_DESTROY:
            ::KillTimer(hwnd_, kCaretTimer);
            if (rt_) rt_.Reset();
            return 0;

        default:
            break;
    }
    return ::DefWindowProcW(hwnd_, msg, wp, lp);
}
