// edge_tab.h - the idle right-edge docked pill.
#pragma once

#include "layered.h"

class DropTarget;

class EdgeTab : public LayeredWindow {
public:
    EdgeTab() = default;
    ~EdgeTab() override;

    bool Init();
    void Refresh();
    void EnsurePlacement();

private:
    void OnPaint(ID2D1RenderTarget* rt, float w, float h) override;
    void OnHover(float x, float y) override;
    void OnMouseDown(float x, float y) override;
    void OnMouseMove(float x, float y) override;
    void OnMouseUp(float x, float y) override;
    void OnRightClick(float x, float y) override;
    void OnTimer(UINT_PTR id) override;
    void OnCaptureLost() override;
    void OnDpiChanged() override;
    bool HitTestClient(int px, int py) override;

    void SetExpanded(bool expanded);
    void UpdateAnimation();

    DropTarget* drop_ = nullptr;

    bool pressed_ = false;
    bool moved_ = false;
    POINT pressCursor_{};
    int pressTop_ = 0;
    bool hover_ = false;
    bool dropHover_ = false;

    float expand_ = 0.0f;  // 0 = collapsed, 1 = drop panel
    float phase_ = 0.0f;
    bool animating_ = false;

    D2D1_COLOR_F color_ = D2D1::ColorF(0x4A5568, 0.45f);
    int count_ = 0;
    bool critical_ = false;
};
