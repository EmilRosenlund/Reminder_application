#include "app.h"

#include "dashboard.h"
#include "drop.h"
#include "edge_tab.h"
#include "eml.h"
#include "popups.h"
#include "store.h"
#include "ui.h"
#include "urgency.h"

#include <wtsapi32.h>

#include <algorithm>
#include <ctime>

namespace {

const wchar_t* kControllerClass = L"PRController";
constexpr UINT kTrayId = 1;
constexpr UINT kTickTimer = 1;

constexpr UINT WM_APP_TRAY = WM_APP + 1;
constexpr UINT WM_APP_SHOW = WM_APP + 2;

constexpr int kMenuOpen = 2001;
constexpr int kMenuQuickAdd = 2002;
constexpr int kMenuBriefing = 2003;
constexpr int kMenuAutostart = 2004;
constexpr int kMenuEscalation = 2005;
constexpr int kMenuExit = 2006;

const wchar_t* kRunKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
const wchar_t* kRunValue = L"PersistentReminder";

HICON MakeTrayIcon() {
    const int S = 32;
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = S;
    bi.bmiHeader.biHeight = -S;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;

    HDC dc = ::CreateCompatibleDC(nullptr);
    void* bits = nullptr;
    HBITMAP color = ::CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!color || !bits) {
        if (color) ::DeleteObject(color);
        if (dc) ::DeleteDC(dc);
        return ::LoadIconW(nullptr, IDI_APPLICATION);
    }

    auto* px = reinterpret_cast<uint32_t*>(bits);
    const float c = S / 2.0f;
    const float br = 0x4C / 255.0f, bg = 0x8D / 255.0f, bb = 0xF6 / 255.0f;

    for (int y = 0; y < S; ++y) {
        for (int x = 0; x < S; ++x) {
            float dx = x + 0.5f - c;
            float dy = y + 0.5f - c;
            float d = std::sqrt(dx * dx + dy * dy);
            float cover = std::clamp(13.5f - d + 0.5f, 0.0f, 1.0f);
            float inner = std::clamp(4.0f - d + 0.5f, 0.0f, 1.0f);
            float r = br * (1.0f - inner) + inner;
            float g = bg * (1.0f - inner) + inner;
            float b = bb * (1.0f - inner) + inner;
            uint8_t a = (uint8_t)std::lround(cover * 255.0f);
            uint8_t rr = (uint8_t)std::lround(r * a);
            uint8_t gg = (uint8_t)std::lround(g * a);
            uint8_t bl = (uint8_t)std::lround(b * a);
            px[y * S + x] = ((uint32_t)a << 24) | ((uint32_t)rr << 16) | ((uint32_t)gg << 8) | bl;
        }
    }

    HBITMAP mask = ::CreateBitmap(S, S, 1, 1, nullptr);
    ICONINFO ii{};
    ii.fIcon = TRUE;
    ii.hbmColor = color;
    ii.hbmMask = mask;
    HICON icon = ::CreateIconIndirect(&ii);
    ::DeleteObject(color);
    ::DeleteObject(mask);
    ::DeleteDC(dc);
    return icon ? icon : ::LoadIconW(nullptr, IDI_APPLICATION);
}

std::wstring LowerExt(const std::wstring& path) {
    size_t dot = path.find_last_of(L'.');
    if (dot == std::wstring::npos) return {};
    std::wstring ext = path.substr(dot);
    for (auto& ch : ext) ch = (wchar_t)towlower(ch);
    return ext;
}

std::wstring BaseName(const std::wstring& path) {
    size_t slash = path.find_last_of(L"\\/");
    return slash == std::wstring::npos ? path : path.substr(slash + 1);
}

bool HasCommandLineArg(const wchar_t* name) {
    int argc = 0;
    LPWSTR* argv = ::CommandLineToArgvW(::GetCommandLineW(), &argc);
    if (!argv) return false;
    bool found = false;
    for (int i = 1; i < argc; ++i) {
        if (_wcsicmp(argv[i], name) == 0) {
            found = true;
            break;
        }
    }
    ::LocalFree(argv);
    return found;
}

}  // namespace

App& App::I() {
    static App instance;
    return instance;
}

LRESULT CALLBACK ControllerProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    App& app = App::I();
    switch (msg) {
        case WM_CREATE:
            return 0;

        case WM_TIMER:
            if (wp == kTickTimer) app.OnTick();
            return 0;

        case WM_HOTKEY:
            if (wp == 1) app.FocusQuickAdd();
            return 0;

        case WM_WTSSESSION_CHANGE:
            if (wp == WTS_SESSION_UNLOCK || wp == WTS_SESSION_LOGON) {
                app.OnTick();
                app.ShowBriefing(false);
            }
            return 0;

        case WM_POWERBROADCAST:
            if (wp == PBT_APMRESUMEAUTOMATIC || wp == PBT_APMRESUMESUSPEND) {
                app.OnTick();
                app.ShowBriefing(false);
            }
            return 0;

        case WM_APP_TRAY:
            if (lp == WM_LBUTTONUP || lp == WM_LBUTTONDBLCLK) {
                app.ShowDashboard();
            } else if (lp == WM_RBUTTONUP || lp == WM_CONTEXTMENU) {
                app.ShowTrayMenu();
            }
            return 0;

        case WM_APP_SHOW:
            app.ShowDashboard();
            return 0;

        case WM_DESTROY:
            ::PostQuitMessage(0);
            return 0;

        default:
            break;
    }
    return ::DefWindowProcW(hwnd, msg, wp, lp);
}

bool App::Init(HINSTANCE inst) {
    inst_ = inst;
    state_ = store::Load();
    if (state_.escalationHours < 1) state_.escalationHours = 24;

    // First run: register the app to start with Windows. It appears in
    // Settings > Apps > Startup, and turning it off there or in our menu is
    // respected (we only auto-enable once).
    bool firstRun = !state_.startupConfigured;
    if (firstRun && HasCommandLineArg(L"--no-startup")) {
        // Handing the exe to someone else: remember the opt-out instead of
        // adding a startup entry on their machine.
        state_.startupConfigured = true;
        Save();
        firstRun = false;
    } else if (firstRun) {
        SetStartWithWindows(true);
        state_.startupConfigured = true;
        Save();
    } else if (StartsWithWindows()) {
        // Keep the registry path in sync if the exe was moved/renamed.
        SetStartWithWindows(true);
    }

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = ControllerProc;
    wc.hInstance = inst;
    wc.lpszClassName = kControllerClass;
    if (!::RegisterClassExW(&wc) && ::GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return false;

    controller_ = ::CreateWindowExW(WS_EX_TOOLWINDOW, kControllerClass, L"Persistent Reminder",
                                    WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, inst, nullptr);
    if (!controller_) return false;

    if (!::RegisterHotKey(controller_, 1, MOD_CONTROL | MOD_ALT, 'R')) {
        hotkeyRegistered_ = false;
    } else {
        hotkeyRegistered_ = true;
    }
    ::WTSRegisterSessionNotification(controller_, NOTIFY_FOR_THIS_SESSION);

    trayIcon_ = MakeTrayIcon();
    if (trayIcon_) {
        NOTIFYICONDATAW nid{};
        nid.cbSize = sizeof(nid);
        nid.hWnd = controller_;
        nid.uID = kTrayId;
        nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
        nid.uCallbackMessage = WM_APP_TRAY;
        nid.hIcon = trayIcon_;
        wcscpy_s(nid.szTip, L"Persistent Reminder");
        trayAdded_ = ::Shell_NotifyIconW(NIM_ADD, &nid) != FALSE;

        if (firstRun && trayAdded_) {
            NOTIFYICONDATAW info{};
            info.cbSize = sizeof(info);
            info.hWnd = controller_;
            info.uID = kTrayId;
            info.uFlags = NIF_INFO;
            info.dwInfoFlags = NIIF_INFO;
            wcscpy_s(info.szInfoTitle, L"Persistent Reminder");
            wcscpy_s(info.szInfo,
                     L"Starting with Windows is on. Turn it off any time from the menu.");
            ::Shell_NotifyIconW(NIM_MODIFY, &info);
        }
    }

    edge_ = std::make_unique<EdgeTab>();
    if (!edge_->Init()) return false;

    dash_ = std::make_unique<Dashboard>();
    if (!dash_->Init(inst)) return false;

    briefing_ = std::make_unique<Briefing>();
    if (!briefing_->Init()) return false;

    ::SetTimer(controller_, kTickTimer, 10000, nullptr);

    OnTick();
    ShowBriefing(false);
    return true;
}

int App::Run() {
    MSG msg{};
    while (::GetMessageW(&msg, nullptr, 0, 0) > 0) {
        ::TranslateMessage(&msg);
        ::DispatchMessageW(&msg);
    }
    return (int)msg.wParam;
}

void App::Shutdown() {
    Save();
    if (trayAdded_) {
        NOTIFYICONDATAW nid{};
        nid.cbSize = sizeof(nid);
        nid.hWnd = controller_;
        nid.uID = kTrayId;
        ::Shell_NotifyIconW(NIM_DELETE, &nid);
        trayAdded_ = false;
    }
    if (trayIcon_) {
        ::DestroyIcon(trayIcon_);
        trayIcon_ = nullptr;
    }
    if (controller_) ::KillTimer(controller_, kTickTimer);
    if (hotkeyRegistered_) ::UnregisterHotKey(controller_, 1);
    ::WTSUnRegisterSessionNotification(controller_);

    popups_.clear();
    briefing_.reset();
    dash_.reset();
    edge_.reset();

    if (controller_) {
        ::DestroyWindow(controller_);
        controller_ = nullptr;
    }
    ui::Shutdown();
}

void App::Save() {
    store::Save(state_);
}

ReminderItem* App::Find(const std::wstring& id) {
    for (auto& t : state_.tasks)
        if (t.id == id) return &t;
    return nullptr;
}

std::wstring App::AddManual(const std::wstring& title, const std::wstring& notes, int repeatMinutes,
                            bool strict, int priority, int64_t deadlineAt) {
    ReminderItem item;
    item.id = core::NewGuid();
    item.source = SourceType::Manual;
    item.title = title;
    item.notes = notes;
    item.strict = strict;
    item.priority = std::clamp(priority, 0, 3);
    item.createdAt = core::NowUnix();
    item.deadlineAt = deadlineAt;
    item.repeatMinutes = repeatMinutes;
    item.escalationHours = state_.escalationHours;
    item.nextTriggerAt = repeatMinutes > 0 ? item.createdAt + (int64_t)repeatMinutes * 60
                                           : item.createdAt;
    std::wstring id = item.id;
    state_.tasks.push_back(std::move(item));
    Save();
    NotifyChanged();
    return id;
}

bool App::UpdateTask(const std::wstring& id, const std::wstring& title, const std::wstring& notes,
                     int repeatMinutes, bool strict, int priority, int64_t deadlineAt) {
    ReminderItem* t = Find(id);
    if (!t) return false;
    t->title = title;
    t->notes = notes;
    t->strict = strict;
    t->priority = std::clamp(priority, 0, 3);
    t->deadlineAt = deadlineAt;
    t->repeatMinutes = repeatMinutes;
    t->escalationHours = state_.escalationHours;
    t->snoozeCount = 0;
    Save();
    NotifyChanged();
    return true;
}

void App::Restore(const std::wstring& id) {
    ReminderItem* t = Find(id);
    if (!t) return;
    t->completed = false;
    t->nextTriggerAt = core::NowUnix();
    Save();
    NotifyChanged();
}

void App::Duplicate(const std::wstring& id) {
    ReminderItem* src = Find(id);
    if (!src) return;
    ReminderItem copy = *src;
    copy.id = core::NewGuid();
    copy.completed = false;
    copy.snoozeCount = 0;
    copy.createdAt = core::NowUnix();
    copy.nextTriggerAt = copy.createdAt;
    if (copy.deadlineAt > 0 && copy.deadlineAt < copy.createdAt) copy.deadlineAt = 0;
    state_.tasks.push_back(std::move(copy));
    Save();
    NotifyChanged();
}

void App::SnoozeUntil(const std::wstring& id, int64_t when) {
    ReminderItem* t = Find(id);
    if (!t) return;
    t->nextTriggerAt = when;
    ++t->snoozeCount;
    ClosePopup(id);
    Save();
    NotifyChanged();
}

void App::EditTask(const std::wstring& id) {
    if (!dash_) return;
    dash_->Show();
    dash_->BeginEdit(id);
}

std::wstring App::AddEmail(const std::wstring& subject, const std::wstring& sender,
                           const std::wstring& cachedPath, int repeatMinutes, bool strict,
                           int priority, int64_t deadlineAt) {
    ReminderItem item;
    item.id = core::NewGuid();
    item.source = SourceType::Email;
    item.title = subject.empty() ? L"(no subject)" : subject;
    item.notes = sender;
    item.emailPath = cachedPath;
    item.strict = strict;
    item.priority = std::clamp(priority, 0, 3);
    item.createdAt = core::NowUnix();
    item.deadlineAt = deadlineAt;
    item.repeatMinutes = repeatMinutes;
    item.escalationHours = state_.escalationHours;
    item.nextTriggerAt = repeatMinutes > 0 ? item.createdAt + (int64_t)repeatMinutes * 60
                                           : item.createdAt;
    std::wstring id = item.id;
    state_.tasks.push_back(std::move(item));
    Save();
    NotifyChanged();
    return id;
}

void App::Complete(const std::wstring& id) {
    ReminderItem* t = Find(id);
    if (!t) return;
    t->completed = true;
    t->nextTriggerAt = 0;
    ClosePopup(id);
    Save();
    NotifyChanged();
}

void App::Snooze(const std::wstring& id, int minutes) {
    ReminderItem* t = Find(id);
    if (!t) return;
    t->nextTriggerAt = core::NowUnix() + (int64_t)minutes * 60;
    ++t->snoozeCount;
    ClosePopup(id);
    Save();
    NotifyChanged();
}

void App::ToggleStrict(const std::wstring& id) {
    ReminderItem* t = Find(id);
    if (!t) return;
    t->strict = !t->strict;
    Save();
    NotifyChanged();
}

void App::Delete(const std::wstring& id) {
    for (size_t i = 0; i < state_.tasks.size(); ++i) {
        if (state_.tasks[i].id == id) {
            store::RemoveCachedEmail(state_.tasks[i].emailPath);
            state_.tasks.erase(state_.tasks.begin() + (ptrdiff_t)i);
            ClosePopup(id);
            Save();
            NotifyChanged();
            return;
        }
    }
}

void App::OpenEmail(const std::wstring& id) {
    ReminderItem* t = Find(id);
    if (!t) return;
    if (t->emailPath.empty() || !core::FileExists(t->emailPath)) {
        ::MessageBoxW(controller_, L"The cached copy of this email is no longer on disk.",
                      L"Persistent Reminder", MB_OK | MB_ICONINFORMATION);
        return;
    }
    HINSTANCE r = ::ShellExecuteW(nullptr, L"open", t->emailPath.c_str(), nullptr, nullptr,
                                  SW_SHOWNORMAL);
    if ((INT_PTR)r <= 32) {
        ::MessageBoxW(controller_, L"Windows could not find an app to open this .eml/.msg file.",
                      L"Persistent Reminder", MB_OK | MB_ICONWARNING);
    }
}

void App::ShowDashboard() {
    if (dash_) dash_->Show();
}

void App::FocusQuickAdd() {
    if (dash_) dash_->ShowAndFocusTitle();
}

void App::ShowBriefing(bool force) {
    if (!briefing_) return;
    auto ranked = urgency::Ranked(state_, core::NowUnix());
    std::wstring today = core::DateStamp();
    bool due = state_.lastBriefingDate != today;
    if (!force && (!due || ranked.empty())) return;
    state_.lastBriefingDate = today;
    Save();
    briefing_->Present();
}

void App::OpenPopup(const std::wstring& id) {
    for (auto& p : popups_)
        if (p->taskId() == id) return;

    auto p = std::make_unique<ReminderPopup>(id);
    if (!p->Init()) return;
    popups_.push_back(std::move(p));
    LayoutPopups();
}

void App::ClosePopup(const std::wstring& id) {
    auto it = std::remove_if(popups_.begin(), popups_.end(),
                             [&](const std::unique_ptr<ReminderPopup>& p) { return p->taskId() == id; });
    if (it != popups_.end()) {
        popups_.erase(it, popups_.end());
        LayoutPopups();
    }
}

void App::LayoutPopups() {
    RECT wa{};
    ::SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    int y = (int)wa.top + 20;
    const int maxVisible = 5;
    for (int i = 0; i < (int)popups_.size(); ++i) {
        ReminderPopup& p = *popups_[(size_t)i];
        if (i >= maxVisible) {
            p.Hide();
            continue;
        }
        int x = (int)wa.right - p.WidthPx() - 20;
        p.SetPosPx(x, y);
        p.Show();
        y += p.HeightPx() + 12;
    }
}

void App::HandleDrop(DropPayload payload) {
    int queued = 0;

    core::DropLog(core::Format(L"HandleDrop: files=%d virtual=%d mails=%d text=%d",
                               (int)payload.files.size(), (int)payload.virtualFiles.size(),
                               (int)payload.mails.size(), (int)payload.text.size()));

    auto queue = [&](const std::wstring& title, const std::wstring& notes,
                     const std::wstring& emailPath) {
        core::DropLog(core::Format(L"  queue '%s' notes='%s' mail=%d", title.c_str(), notes.c_str(),
                                   (int)!emailPath.empty()));
        if (dash_) dash_->QueueDrop(title, notes, emailPath);
        ++queued;
    };

    for (const DroppedMail& mail : payload.mails) {
        std::wstring title = mail.subject.empty() ? L"Outlook email" : mail.subject;
        std::wstring notes = payload.textNotes.empty() ? L"Dragged from Outlook" : payload.textNotes;
        queue(title, notes, L"");
    }

    for (const std::wstring& path : payload.files) {
        std::wstring ext = LowerExt(path);
        core::DropLog(core::Format(L"  file '%s' ext=%s exists=%d", path.c_str(), ext.c_str(),
                                   (int)core::FileExists(path)));
        if (ext == L".eml" || ext == L".msg") {
            std::wstring subject;
            std::wstring sender;
            if (ext == L".eml") {
                eml::Meta meta = eml::ReadEml(path);
                subject = meta.subject;
                sender = meta.from;
            } else {
                subject = eml::SubjectFromFileName(path);
            }
            std::wstring cached = store::CacheEmailFile(path);
            core::DropLog(core::Format(L"  cached='%s' subject='%s'", cached.c_str(),
                                       subject.c_str()));
            queue(subject, sender, cached);
        } else {
            queue(eml::SubjectFromFileName(path), L"Dropped file: " + BaseName(path), L"");
        }
    }

    for (auto& [name, bytes] : payload.virtualFiles) {
        std::wstring ext = LowerExt(name);

        // Non-mail virtual files (e.g. Chromium link drags produce "<title>.url")
        // become manual tasks instead of fake email copies.
        if (ext != L".eml" && ext != L".msg") {
            std::wstring title = eml::SubjectFromFileName(name);
            std::wstring notes;
            if (ext == L".url" && !bytes.empty()) {
                std::string text(bytes.begin(), bytes.end());
                size_t p = text.find("URL=");
                if (p != std::string::npos) {
                    size_t e = text.find_first_of("\r\n", p);
                    size_t start = p + 4;
                    size_t len = (e == std::string::npos) ? std::string::npos : e - start;
                    notes = core::Utf8ToWide(text.substr(start, len));
                }
            }
            core::DropLog(core::Format(L"  virtual '%s' (%d bytes) -> manual task", name.c_str(),
                                       (int)bytes.size()));
            queue(title, notes, L"");
            continue;
        }

        std::wstring cached = store::CacheEmailBytes(name, bytes);
        std::wstring subject;
        std::wstring sender;
        if (ext == L".eml" && !cached.empty()) {
            eml::Meta meta = eml::ReadEml(cached);
            subject = meta.subject;
            sender = meta.from;
        } else {
            subject = eml::SubjectFromFileName(name);
        }
        core::DropLog(core::Format(L"  virtual '%s' bytes=%d cached='%s'", name.c_str(),
                                   (int)bytes.size(), cached.c_str()));
        queue(subject, sender, cached);
    }

    if (!payload.text.empty()) {
        std::wstring text = core::Trim(payload.text);
        // Keep the first line only; a whole email body is not a title.
        size_t nl = text.find_first_of(L"\r\n");
        if (nl != std::wstring::npos) text = core::Trim(text.substr(0, nl));
        if (text.size() > 160) text = text.substr(0, 160) + L"\u2026";
        core::DropLog(core::Format(L"  text title='%s'", text.c_str()));
        if (!text.empty()) queue(text, payload.textNotes, L"");
    }

    core::DropLog(core::Format(L"  queued=%d", queued));
}

void App::NotifyChanged() {
    int active = 0;
    for (const auto& t : state_.tasks)
        if (!t.completed) ++active;

    if (edge_) edge_->Refresh();
    if (dash_ && dash_->visible()) dash_->Refresh();
    for (auto& p : popups_) p->Refresh();
    if (briefing_ && briefing_->isOpen()) briefing_->Refresh();
    RefreshTray();
}

void App::RefreshTray() {
    if (!trayAdded_) return;
    int active = 0;
    for (const auto& t : state_.tasks)
        if (!t.completed) ++active;
    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = controller_;
    nid.uID = kTrayId;
    nid.uFlags = NIF_TIP;
    if (active == 0)
        wcscpy_s(nid.szTip, L"Persistent Reminder — nothing scheduled");
    else
        swprintf_s(nid.szTip, L"Persistent Reminder — %d active", active);
    ::Shell_NotifyIconW(NIM_MODIFY, &nid);
}

void App::OnTick() {
    int64_t now = core::NowUnix();
    bool changed = false;

    for (auto& t : state_.tasks) {
        if (t.completed || t.nextTriggerAt == 0) continue;
        if (t.nextTriggerAt > now) continue;
        OpenPopup(t.id);
        if (t.repeatMinutes > 0) {
            do {
                t.nextTriggerAt += (int64_t)t.repeatMinutes * 60;
            } while (t.nextTriggerAt <= now);
        } else {
            t.nextTriggerAt = 0;
        }
        changed = true;
    }

    if (changed) Save();

    // Drop popups whose task disappeared or was completed.
    for (int i = (int)popups_.size() - 1; i >= 0; --i) {
        ReminderItem* t = Find(popups_[(size_t)i]->taskId());
        if (!t || t->completed) {
            popups_.erase(popups_.begin() + i);
            LayoutPopups();
        }
    }

    if (edge_) {
        edge_->EnsurePlacement();
        edge_->Refresh();
    }
    if (dash_ && dash_->visible()) dash_->Refresh();

    ShowBriefing(false);
    RefreshTray();
}

void App::ShowTrayMenu() {
    HMENU menu = ::CreatePopupMenu();
    ::AppendMenuW(menu, MF_STRING, kMenuOpen, L"Open dashboard");
    ::AppendMenuW(menu, MF_STRING, kMenuQuickAdd, L"Quick add task…\tCtrl+Alt+R");
    ::AppendMenuW(menu, MF_STRING, kMenuBriefing, L"Show daily briefing");
    ::AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    ::AppendMenuW(menu, MF_STRING | (StartsWithWindows() ? MF_CHECKED : 0), kMenuAutostart,
                  L"Start with Windows");
    std::wstring esc = core::Format(L"Escalation window: %d h", state_.escalationHours);
    ::AppendMenuW(menu, MF_STRING, kMenuEscalation, esc.c_str());
    ::AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    ::AppendMenuW(menu, MF_STRING, kMenuExit, L"Exit");

    POINT pt{};
    ::GetCursorPos(&pt);
    ::SetForegroundWindow(controller_);
    int cmd = ::TrackPopupMenu(menu, TPM_RIGHTBUTTON | TPM_RETURNCMD, pt.x, pt.y, 0, controller_, nullptr);
    ::PostMessageW(controller_, WM_NULL, 0, 0);
    ::DestroyMenu(menu);

    switch (cmd) {
        case kMenuOpen: ShowDashboard(); break;
        case kMenuQuickAdd: FocusQuickAdd(); break;
        case kMenuBriefing: ShowBriefing(true); break;
        case kMenuAutostart: SetStartWithWindows(!StartsWithWindows()); break;
        case kMenuEscalation: CycleEscalation(); break;
        case kMenuExit: Quit(); break;
        default: break;
    }
}

bool App::StartsWithWindows() {
    HKEY key = nullptr;
    if (::RegOpenKeyExW(HKEY_CURRENT_USER, kRunKey, 0, KEY_READ, &key) != ERROR_SUCCESS) return false;
    DWORD type = 0;
    DWORD size = 0;
    LSTATUS s = ::RegQueryValueExW(key, kRunValue, nullptr, &type, nullptr, &size);
    ::RegCloseKey(key);
    return s == ERROR_SUCCESS;
}

void App::SetStartWithWindows(bool on) {
    HKEY key = nullptr;
    if (::RegOpenKeyExW(HKEY_CURRENT_USER, kRunKey, 0, KEY_SET_VALUE, &key) != ERROR_SUCCESS) return;
    if (on) {
        std::wstring quoted = L"\"" + core::ExePath() + L"\"";
        ::RegSetValueExW(key, kRunValue, 0, REG_SZ, reinterpret_cast<const BYTE*>(quoted.c_str()),
                         (DWORD)((quoted.size() + 1) * sizeof(wchar_t)));
    } else {
        ::RegDeleteValueW(key, kRunValue);
    }
    ::RegCloseKey(key);
}

void App::OpenDataFolder() {
    ::ShellExecuteW(nullptr, L"open", store::DataDir().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

int64_t App::TomorrowNineAm() {
    time_t now = std::time(nullptr);
    tm l{};
    _localtime64_s(&l, &now);
    l.tm_mday += 1;
    l.tm_hour = 9;
    l.tm_min = 0;
    l.tm_sec = 0;
    return (int64_t)_mktime64(&l);
}

void App::CycleEscalation() {
    static const int kValues[] = {8, 12, 24, 48, 72};
    int next = 24;
    for (int i = 0; i < 5; ++i) {
        if (kValues[i] == state_.escalationHours) {
            next = kValues[(i + 1) % 5];
            break;
        }
    }
    state_.escalationHours = next;
    for (auto& t : state_.tasks)
        if (!t.completed) t.escalationHours = next;
    Save();
    NotifyChanged();
}

void App::Quit() {
    Save();
    if (controller_) ::PostMessageW(controller_, WM_CLOSE, 0, 0);
}

Dashboard& App::dashboard() {
    return *dash_;
}

EdgeTab& App::edgeTab() {
    return *edge_;
}
