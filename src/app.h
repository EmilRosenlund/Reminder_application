// app.h - application controller: state, scheduling, tray, window ownership.
#pragma once

#include "core.h"
#include "drop.h"
#include "model.h"

#include <memory>

class EdgeTab;
class Dashboard;
class Briefing;
class ReminderPopup;

class App {
public:
    static App& I();

    bool Init(HINSTANCE inst);
    int Run();
    void Shutdown();

    HINSTANCE instance() const { return inst_; }
    HWND controller() const { return controller_; }
    HICON icon() const { return trayIcon_; }
    AppState& state() { return state_; }

    void Save();
    void NotifyChanged();

    // Task operations.
    std::wstring AddManual(const std::wstring& title, const std::wstring& notes,
                           int repeatMinutes, bool strict, int priority, int64_t deadlineAt);
    bool UpdateTask(const std::wstring& id, const std::wstring& title, const std::wstring& notes,
                    int repeatMinutes, bool strict, int priority, int64_t deadlineAt);
    std::wstring AddEmail(const std::wstring& subject, const std::wstring& sender,
                          const std::wstring& cachedPath, int repeatMinutes, bool strict,
                          int priority, int64_t deadlineAt);
    ReminderItem* Find(const std::wstring& id);
    void Complete(const std::wstring& id);
    void Restore(const std::wstring& id);
    void Duplicate(const std::wstring& id);
    void Snooze(const std::wstring& id, int minutes);
    void SnoozeUntil(const std::wstring& id, int64_t when);
    void ToggleStrict(const std::wstring& id);
    void Delete(const std::wstring& id);
    void OpenEmail(const std::wstring& id);
    void EditTask(const std::wstring& id);

    // Windows / UX.
    void ShowDashboard();
    void FocusQuickAdd();
    void ShowBriefing(bool force);
    void OpenPopup(const std::wstring& id);
    void ClosePopup(const std::wstring& id);
    void HandleDrop(DropPayload payload);

    bool StartsWithWindows();
    void SetStartWithWindows(bool on);
    void CycleEscalation();
    int64_t TomorrowNineAm();
    void OpenDataFolder();
    void Quit();

    Dashboard& dashboard();
    EdgeTab& edgeTab();

private:
    friend LRESULT CALLBACK ControllerProc(HWND, UINT, WPARAM, LPARAM);
    void OnTick();
    void LayoutPopups();
    void RefreshTray();
    void ShowTrayMenu();

    HINSTANCE inst_ = nullptr;
    HWND controller_ = nullptr;
    AppState state_;
    bool briefingShownYet_ = false;

    std::unique_ptr<EdgeTab> edge_;
    std::unique_ptr<Dashboard> dash_;
    std::unique_ptr<Briefing> briefing_;
    std::vector<std::unique_ptr<ReminderPopup>> popups_;

    HICON trayIcon_ = nullptr;
    bool trayAdded_ = false;
    bool hotkeyRegistered_ = false;
};
