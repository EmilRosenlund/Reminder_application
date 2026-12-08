// popups.h - due-task popups and the daily briefing window.
#pragma once

#include "layered.h"

class ReminderPopup : public LayeredWindow {
public:
    explicit ReminderPopup(std::wstring taskId);
    ~ReminderPopup() override = default;

    bool Init();
    void Refresh();
    const std::wstring& taskId() const { return id_; }

private:
    void OnPaint(ID2D1RenderTarget* rt, float w, float h) override;
    void OnHover(float x, float y) override;
    void OnMouseUp(float x, float y) override;
    void OnRightClick(float x, float y) override;
    void OnTimer(UINT_PTR id) override;

    std::wstring id_;
    int hover_ = 0;
    float phase_ = 0.0f;
    bool animating_ = false;

    struct Hit {
        D2D1_RECT_F r{};
        int id = 0;
    };
    std::vector<Hit> hits_;
};

class Briefing : public LayeredWindow {
public:
    Briefing() = default;
    ~Briefing() override = default;

    bool Init();
    void Present();
    void Refresh();
    bool isOpen() const { return visible(); }

private:
    void OnPaint(ID2D1RenderTarget* rt, float w, float h) override;
    void OnHover(float x, float y) override;
    void OnMouseUp(float x, float y) override;

    void Rebuild();
    void Layout(int rows);

    std::vector<std::wstring> ids_;
    size_t limit_ = 6;
    int hover_ = 0;
    struct Hit {
        D2D1_RECT_F r{};
        int id = 0;
    };
    std::vector<Hit> hits_;
};
