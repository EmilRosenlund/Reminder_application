// layered.h - base class for per-pixel-alpha (UpdateLayeredWindow) Direct2D windows.
#pragma once

#include "core.h"

class LayeredWindow {
public:
    virtual ~LayeredWindow();

    bool Create(int dipW, int dipH, DWORD extraExStyle, bool topmost);
    void Close();

    HWND hwnd() const { return hwnd_; }
    bool valid() const { return hwnd_ != nullptr; }
    bool visible() const { return hwnd_ && ::IsWindowVisible(hwnd_) != 0; }

    float scale() const { return (float)dpi_ / 96.0f; }
    int WidthPx() const { return pxW_; }
    int HeightPx() const { return pxH_; }
    float WidthDip() const { return dipW_; }
    float HeightDip() const { return dipH_; }

    void SetDipSize(float w, float h);
    void SetPosPx(int x, int y);
    RECT RectPx() const;

    void Show(bool topmost = true);
    void Hide();
    void Repaint();

    // Hooks.
    virtual void OnPaint(ID2D1RenderTarget* rt, float w, float h) = 0;
    virtual void OnHover(float x, float y) { (void)x; (void)y; }
    virtual void OnMouseDown(float x, float y) { (void)x; (void)y; }
    virtual void OnMouseMove(float x, float y) { (void)x; (void)y; }
    virtual void OnMouseUp(float x, float y) { (void)x; (void)y; }
    virtual void OnRightClick(float x, float y) { (void)x; (void)y; }
    virtual void OnTimer(UINT_PTR id) { (void)id; }
    virtual void OnDpiChanged() {}
    virtual void OnCaptureLost() {}
    virtual bool HitTestClient(int px, int py) { (void)px; (void)py; return true; }

protected:
    static LRESULT CALLBACK StaticWndProc(HWND, UINT, WPARAM, LPARAM);
    LRESULT WndProc(UINT msg, WPARAM wp, LPARAM lp);

    void RecreateSurfaces();
    void ReleaseSurfaces();
    void RepaintInternal(bool allowRetry);
    void TrackLeave();

    HWND hwnd_ = nullptr;
    UINT dpi_ = 96;
    float dipW_ = 0.0f;
    float dipH_ = 0.0f;
    int pxW_ = 0;
    int pxH_ = 0;

    HDC memdc_ = nullptr;
    HBITMAP bitmap_ = nullptr;
    HGDIOBJ oldBitmap_ = nullptr;
    void* bits_ = nullptr;
    ComPtr<ID2D1DCRenderTarget> rt_;
    bool trackingLeave_ = false;
    bool paintedOnce_ = false;
};
