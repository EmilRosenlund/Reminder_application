#include "layered.h"

#include "ui.h"

namespace {
const wchar_t* kClass = L"PRLayeredWindow";
bool g_registered = false;
}

LayeredWindow::~LayeredWindow() {
    Close();
    ReleaseSurfaces();
}

LRESULT CALLBACK LayeredWindow::StaticWndProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    LayeredWindow* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
        self = reinterpret_cast<LayeredWindow*>(cs->lpCreateParams);
        if (self) {
            self->hwnd_ = h;
            ::SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        }
    } else {
        self = reinterpret_cast<LayeredWindow*>(::GetWindowLongPtrW(h, GWLP_USERDATA));
    }
    if (self) return self->WndProc(msg, wp, lp);
    return ::DefWindowProcW(h, msg, wp, lp);
}

bool LayeredWindow::Create(int dipW, int dipH, DWORD extraExStyle, bool topmost) {
    if (!g_registered) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.style = CS_DBLCLKS;
        wc.lpfnWndProc = &LayeredWindow::StaticWndProc;
        wc.hInstance = ::GetModuleHandleW(nullptr);
        wc.hCursor = ::LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = kClass;
        ::RegisterClassExW(&wc);
        g_registered = true;
    }

    dipW_ = (float)dipW;
    dipH_ = (float)dipH;

    DWORD ex = WS_EX_LAYERED | WS_EX_TOOLWINDOW | extraExStyle;
    if (topmost) ex |= WS_EX_TOPMOST;

    hwnd_ = ::CreateWindowExW(ex, kClass, L"", WS_POPUP, 0, 0, dipW, dipH, nullptr, nullptr,
                              ::GetModuleHandleW(nullptr), this);
    if (!hwnd_) return false;

    dpi_ = ::GetDpiForWindow(hwnd_);
    if (dpi_ == 0) dpi_ = 96;
    pxW_ = (int)std::lround(dipW_ * dpi_ / 96.0f);
    pxH_ = (int)std::lround(dipH_ * dpi_ / 96.0f);
    ::SetWindowPos(hwnd_, nullptr, 0, 0, pxW_, pxH_, SWP_NOZORDER | SWP_NOACTIVATE);
    RecreateSurfaces();
    return true;
}

void LayeredWindow::Close() {
    if (hwnd_) {
        ::DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
}

void LayeredWindow::Show(bool topmost) {
    if (!hwnd_) return;
    ::SetWindowPos(hwnd_, topmost ? HWND_TOPMOST : HWND_TOP, 0, 0, 0, 0,
                   SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    Repaint();
}

void LayeredWindow::Hide() {
    if (hwnd_) ::ShowWindow(hwnd_, SW_HIDE);
}

RECT LayeredWindow::RectPx() const {
    RECT r{0, 0, 0, 0};
    if (hwnd_) ::GetWindowRect(hwnd_, &r);
    return r;
}

void LayeredWindow::SetPosPx(int x, int y) {
    if (!hwnd_) return;
    ::SetWindowPos(hwnd_, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

void LayeredWindow::SetDipSize(float w, float h) {
    dipW_ = w;
    dipH_ = h;
    if (!hwnd_) return;
    int nw = (int)std::lround(w * dpi_ / 96.0f);
    int nh = (int)std::lround(h * dpi_ / 96.0f);
    if (nw == pxW_ && nh == pxH_) return;
    pxW_ = nw;
    pxH_ = nh;
    ::SetWindowPos(hwnd_, nullptr, 0, 0, nw, nh, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    RecreateSurfaces();
    Repaint();
}

void LayeredWindow::RecreateSurfaces() {
    ReleaseSurfaces();
    if (!hwnd_ || pxW_ <= 0 || pxH_ <= 0) return;

    HDC screen = ::GetDC(nullptr);
    memdc_ = ::CreateCompatibleDC(screen);
    ::ReleaseDC(nullptr, screen);

    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = pxW_;
    bi.bmiHeader.biHeight = -pxH_;  // top-down
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    bitmap_ = ::CreateDIBSection(memdc_, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!bitmap_) return;
    bits_ = bits;
    oldBitmap_ = ::SelectObject(memdc_, bitmap_);

    D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties(
        D2D1_RENDER_TARGET_TYPE_DEFAULT,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96.0f, 96.0f,
        D2D1_RENDER_TARGET_USAGE_NONE, D2D1_FEATURE_LEVEL_DEFAULT);

    if (SUCCEEDED(ui::Factory()->CreateDCRenderTarget(&props, &rt_)) && rt_) {
        rt_->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        rt_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        RECT rc{0, 0, pxW_, pxH_};
        rt_->BindDC(memdc_, &rc);
        rt_->SetDpi((float)dpi_, (float)dpi_);
    }
}

void LayeredWindow::ReleaseSurfaces() {
    rt_.Reset();
    if (memdc_) {
        if (oldBitmap_) ::SelectObject(memdc_, oldBitmap_);
        oldBitmap_ = nullptr;
    }
    if (bitmap_) {
        ::DeleteObject(bitmap_);
        bitmap_ = nullptr;
    }
    if (memdc_) {
        ::DeleteDC(memdc_);
        memdc_ = nullptr;
    }
    bits_ = nullptr;
}

void LayeredWindow::Repaint() {
    RepaintInternal(true);
}

void LayeredWindow::RepaintInternal(bool allowRetry) {
    if (!hwnd_ || pxW_ <= 0 || pxH_ <= 0) return;
    if (!::IsWindowVisible(hwnd_)) return;
    if (!rt_) RecreateSurfaces();
    if (!rt_) {
        core::DropLog(L"Repaint: no render target");
        return;
    }

    RECT wr{};
    ::GetWindowRect(hwnd_, &wr);
    RECT rc{0, 0, pxW_, pxH_};
    HRESULT bind = rt_->BindDC(memdc_, &rc);
    if (FAILED(bind)) {
        core::DropLog(core::Format(L"Repaint: BindDC hr=0x%08lx", (unsigned long)bind));
        if (allowRetry) {
            RecreateSurfaces();
            RepaintInternal(false);
        }
        return;
    }
    rt_->SetDpi((float)dpi_, (float)dpi_);

    rt_->BeginDraw();
    rt_->SetTransform(D2D1::Matrix3x2F::Identity());
    rt_->Clear(D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.0f));
    OnPaint(rt_.Get(), dipW_, dipH_);
    HRESULT end = rt_->EndDraw();
    if (FAILED(end)) {
        core::DropLog(core::Format(L"Repaint: EndDraw hr=0x%08lx", (unsigned long)end));
        RecreateSurfaces();
        if (allowRetry) RepaintInternal(false);
        return;
    }

    // Detect a blank surface (this is what makes the tab "disappear").
    size_t nonzero = 0;
    {
        auto* px = reinterpret_cast<const uint32_t*>(bits_);
        if (px) {
            size_t n = (size_t)pxW_ * (size_t)pxH_;
            for (size_t i = 0; i < n; ++i)
                if (px[i] != 0) ++nonzero;
        }
    }
    if (nonzero == 0) {
        core::DropLog(core::Format(L"Repaint: blank surface at %d,%d (%dx%d)", (int)wr.left,
                                   (int)wr.top, pxW_, pxH_));
        RecreateSurfaces();
        if (allowRetry) RepaintInternal(false);
        return;
    }

    POINT dst{wr.left, wr.top};
    SIZE size{pxW_, pxH_};
    POINT src{0, 0};
    BLENDFUNCTION bf{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    if (!::UpdateLayeredWindow(hwnd_, nullptr, &dst, &size, memdc_, &src, 0, &bf, ULW_ALPHA)) {
        DWORD err = ::GetLastError();
        core::DropLog(core::Format(L"Repaint: UpdateLayeredWindow failed err=%lu (px=%dx%d)",
                                   (unsigned long)err, pxW_, pxH_));
        RecreateSurfaces();
        if (allowRetry) RepaintInternal(false);
        return;
    }

    if (!paintedOnce_) {
        paintedOnce_ = true;
        core::DropLog(core::Format(L"Repaint: first paint %dx%d at %d,%d", pxW_, pxH_, (int)wr.left,
                                   (int)wr.top));
    }
}

void LayeredWindow::TrackLeave() {
    if (trackingLeave_) return;
    TRACKMOUSEEVENT tme{};
    tme.cbSize = sizeof(tme);
    tme.dwFlags = TME_LEAVE;
    tme.hwndTrack = hwnd_;
    if (::TrackMouseEvent(&tme)) trackingLeave_ = true;
}

LRESULT LayeredWindow::WndProc(UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_NCCREATE:
            return TRUE;

        case WM_ERASEBKGND:
            return 1;

        case WM_PAINT: {
            ::ValidateRect(hwnd_, nullptr);
            Repaint();
            return 0;
        }

        case WM_DISPLAYCHANGE:
            Repaint();
            return 0;

        case WM_DPICHANGED: {
            UINT nd = HIWORD(wp);
            if (nd && nd != dpi_) {
                dpi_ = nd;
                float w = dipW_, h = dipH_;
                int nw = (int)std::lround(w * dpi_ / 96.0f);
                int nh = (int)std::lround(h * dpi_ / 96.0f);
                pxW_ = nw;
                pxH_ = nh;
                ::SetWindowPos(hwnd_, nullptr, 0, 0, nw, nh, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
                RecreateSurfaces();
                OnDpiChanged();
                Repaint();
            }
            return 0;
        }

        case WM_NCHITTEST: {
            POINT p{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            ::ScreenToClient(hwnd_, &p);
            if (HitTestClient(p.x, p.y)) return HTCLIENT;
            return HTTRANSPARENT;
        }

        case WM_MOUSEACTIVATE:
            return MA_NOACTIVATE;

        case WM_SETCURSOR:
            if (LOWORD(lp) == HTCLIENT) {
                ::SetCursor(::LoadCursorW(nullptr, IDC_ARROW));
                return TRUE;
            }
            break;

        case WM_MOUSEMOVE: {
            TrackLeave();
            float x = (float)GET_X_LPARAM(lp) / scale();
            float y = (float)GET_Y_LPARAM(lp) / scale();
            OnMouseMove(x, y);
            OnHover(x, y);
            return 0;
        }

        case WM_MOUSELEAVE:
            trackingLeave_ = false;
            OnHover(-1.0f, -1.0f);
            return 0;

        case WM_LBUTTONDOWN: {
            float x = (float)GET_X_LPARAM(lp) / scale();
            float y = (float)GET_Y_LPARAM(lp) / scale();
            ::SetCapture(hwnd_);
            OnMouseDown(x, y);
            return 0;
        }

        case WM_CAPTURECHANGED:
            if ((HWND)lp != hwnd_) OnCaptureLost();
            return 0;

        case WM_LBUTTONUP: {
            float x = (float)GET_X_LPARAM(lp) / scale();
            float y = (float)GET_Y_LPARAM(lp) / scale();
            // Deliver the click before releasing capture: ReleaseCapture fires
            // WM_CAPTURECHANGED synchronously, which would clear press state.
            OnMouseUp(x, y);
            if (::GetCapture() == hwnd_) ::ReleaseCapture();
            return 0;
        }

        case WM_RBUTTONUP: {
            float x = (float)GET_X_LPARAM(lp) / scale();
            float y = (float)GET_Y_LPARAM(lp) / scale();
            OnRightClick(x, y);
            return 0;
        }

        case WM_TIMER:
            OnTimer((UINT_PTR)wp);
            return 0;

        case WM_DESTROY:
            hwnd_ = nullptr;
            return 0;

        default:
            break;
    }
    return ::DefWindowProcW(hwnd_, msg, wp, lp);
}
