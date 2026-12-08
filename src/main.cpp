// main.cpp - entry point: single instance guard, OLE init, message loop.
#include "app.h"
#include "core.h"

namespace {

const wchar_t* kMutexName = L"Local\\PersistentReminder.SingleInstance";
const wchar_t* kControllerClass = L"PRController";
constexpr UINT WM_APP_SHOW = WM_APP + 2;

void EnablePerMonitorDpi() {
    // The manifest already declares PerMonitorV2; this is a fallback for hosts
    // that ignore manifests (e.g. some debuggers).
    using SetCtxFn = BOOL(WINAPI*)(DPI_AWARENESS_CONTEXT);
    HMODULE user32 = ::GetModuleHandleW(L"user32.dll");
    if (!user32) return;
    auto fn = reinterpret_cast<SetCtxFn>(
        reinterpret_cast<void*>(::GetProcAddress(user32, "SetProcessDpiAwarenessContext")));
    if (fn) fn(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
}

}  // namespace

int APIENTRY wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR, int) {
    HANDLE mutex = ::CreateMutexW(nullptr, TRUE, kMutexName);
    bool alreadyRunning = mutex != nullptr && ::GetLastError() == ERROR_ALREADY_EXISTS;

    if (alreadyRunning) {
        HWND existing = ::FindWindowW(kControllerClass, nullptr);
        if (existing) ::PostMessageW(existing, WM_APP_SHOW, 0, 0);
        if (mutex) ::CloseHandle(mutex);
        return 0;
    }

    EnablePerMonitorDpi();

    HRESULT ole = ::OleInitialize(nullptr);

    int code = 0;
    if (App::I().Init(hInstance)) {
        code = App::I().Run();
        App::I().Shutdown();
    }

    if (SUCCEEDED(ole)) ::OleUninitialize();
    if (mutex) ::CloseHandle(mutex);
    return code;
}
