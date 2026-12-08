// dashboard.h - main task window: quick add / edit form + task list.
#pragma once

#include "core.h"
#include "model.h"

#include "deadline_picker.h"

#include <memory>

class DropTarget;

class Dashboard {
public:
    ~Dashboard();

    bool Init(HINSTANCE inst);
    void Show();
    void ShowAndFocusTitle();
    void BeginEdit(const std::wstring& id);
    // A dropped email/file opens the form prefilled so the user can pick a
    // priority and deadline before it becomes a reminder.
    void QueueDrop(const std::wstring& title, const std::wstring& notes,
                   const std::wstring& emailPath);
    void Refresh();
    bool visible() const { return hwnd_ && ::IsWindowVisible(hwnd_); }
    HWND hwnd() const { return hwnd_; }

private:
    static LRESULT CALLBACK StaticWndProc(HWND, UINT, WPARAM, LPARAM);
    LRESULT Handle(UINT msg, WPARAM wp, LPARAM lp);

    void EnsureTarget();
    void Paint();
    bool SaveForm();
    void CancelEdit();
    void AfterSave();
    void OpenDeadlinePicker();
    void EnsureVisibleTask(const std::wstring& id);

    void InsertText(const std::wstring& s);
    void DeleteBack();
    void DeleteForward();
    void PasteClipboard();
    void SetFocusField(int which);
    std::wstring& FieldText();
    size_t& Caret();
    int RepeatValue() const;
    std::wstring RepeatLabelText() const;

    std::vector<const ReminderItem*> BuildItems(int64_t now);
    D2D1_RECT_F RowRect(int index, float w) const;
    int RowAt(float y, int count) const;

    struct PendingDrop {
        std::wstring title;
        std::wstring notes;
        std::wstring emailPath;
    };
    void ShowNextPending();
    int64_t SuggestDeadline() const;
    void ShowSettingsMenu();
    void ShowRepeatMenu();

    std::vector<PendingDrop> pending_;
    std::wstring pendingEmailPath_;
    bool pendingIsEmail_ = false;

    struct Field {
        std::wstring text;
        size_t caret = 0;
    };

    HWND hwnd_ = nullptr;
    ComPtr<ID2D1HwndRenderTarget> rt_;
    UINT dpi_ = 96;

    Field title_;
    Field notes_;
    int focus_ = -1;  // -1 = none, 0 = title, 1 = notes

    int repeatIndex_ = 4;   // index into kRepeatValues (1 hour), -1 = custom
    int repeatCustom_ = 0;  // minutes, used when repeatIndex_ == -1
    int priority_ = (int)Priority::Normal;
    bool strict_ = false;
    int64_t deadline_ = 0;
    std::wstring editingId_;

    bool showCompleted_ = false;
    bool caretOn_ = true;
    bool dropHover_ = false;

    float scroll_ = 0.0f;
    int hover_ = 0;      // global control id
    int hoverRow_ = -1;  // row index
    int hoverBtn_ = 0;   // 1 done, 2 snooze, 3 open
    bool placed_ = false;
    DropTarget* drop_ = nullptr;
    std::unique_ptr<DeadlinePicker> picker_;
};
