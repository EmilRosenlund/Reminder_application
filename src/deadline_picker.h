// deadline_picker.h - month calendar + time stepper for choosing a deadline.
#pragma once

#include "layered.h"

#include <functional>

class DeadlinePicker : public LayeredWindow {
public:
    using ApplyFn = std::function<void(int64_t)>;

    bool Init(ApplyFn onApply);
    void Open(int64_t current, const RECT& anchorPx);
    bool isOpen() const { return visible(); }

private:
    void OnPaint(ID2D1RenderTarget* rt, float w, float h) override;
    void OnHover(float x, float y) override;
    void OnMouseUp(float x, float y) override;

    void Apply(int64_t value);
    void SetView(int64_t ts);
    void ShiftMonth(int delta);

    ApplyFn onApply_;
    int64_t pending_ = 0;
    int viewYear_ = 1970;
    int viewMonth_ = 1;  // 1..12
    int hover_ = 0;

    struct Hit {
        D2D1_RECT_F r{};
        int id = 0;
    };
    std::vector<Hit> hits_;
};
