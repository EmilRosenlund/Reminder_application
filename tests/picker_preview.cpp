// Preview harness: shows the deadline picker on its own so it can be inspected
// without touching the running app or its data.
#include "../src/deadline_picker.h"
#include "../src/ui.h"

int APIENTRY wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    ::OleInitialize(nullptr);

    DeadlinePicker picker;
    if (!picker.Init([](int64_t) {})) return 1;

    RECT anchor{100, 100, 320, 140};
    picker.Open(core::NowUnix() + 3600, anchor);

    DWORD end = ::GetTickCount() + 5000;
    MSG msg{};
    while (::GetTickCount() < end) {
        while (::PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            ::TranslateMessage(&msg);
            ::DispatchMessageW(&msg);
        }
        ::Sleep(20);
    }
    picker.Hide();
    return 0;
}
