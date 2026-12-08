# Building

## Prerequisites

| Tool | Minimum | Notes |
|---|---|---|
| Windows | 10 1607 / 11 | x64 |
| Visual Studio Build Tools | 2022 (17.x) with **Desktop development with C++** | MSVC + Windows SDK |
| Windows SDK | 10.0.19041+ | Direct2D, DirectWrite, WTS API |
| CMake | 3.20+ | Visual Studio generator |

No NuGet, vcpkg, .NET or third-party libraries are used. The project was developed and
verified with MSVC 19.44, Windows SDK 10.0.26100 and CMake 4.4.

If `cl.exe` is not on your PATH that is fine — CMake locates MSVC through the Visual Studio
installation.

---

## Build

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

Output:

```
build\Release\PersistentReminder.exe
```

Or use the helper script, which does both steps and prints the result size:

```powershell
.\build.ps1          # configure + build
.\build.ps1 -Clean   # wipe build\ first
```

### What the build configures

- C++20, `/W4 /permissive- /utf-8`, `UNICODE`, `_WIN32_WINNT=0x0A00`.
- **Static CRT** (`MSVC_RUNTIME_LIBRARY = MultiThreaded`), so the exe does not depend on
  `VCRUNTIME140.dll`.
- `res/app.manifest` embedded with `/MANIFEST:EMBED /MANIFESTINPUT` — PerMonitorV2 DPI and
  supported-OS declarations.
- Links only: `d2d1 dwrite user32 gdi32 ole32 oleaut32 shell32 shlwapi dwmapi wtsapi32
  advapi32 uxtheme`.

Verify portability at any time:

```powershell
dumpbin /dependents build\Release\PersistentReminder.exe
```

You should see only system DLLs (`d2d1`, `DWrite`, `USER32`, `GDI32`, `ole32`, `SHELL32`,
`dwmapi`, `WTSAPI32`, `ADVAPI32`, `KERNEL32`).

---

## Tests

The `tests/` folder contains small standalone harnesses that do not need the full app:

```powershell
# .eml header parsing (subject/sender, RFC 2047)
cl /nologo /std:c++20 /EHsc /utf-8 /DUNICODE /D_UNICODE /Isrc `
   tests\eml_test.cpp src\core.cpp src\eml.cpp `
   /Fe:tests\eml_test.exe /link ole32.lib shell32.lib

# OLE drop extraction (Classic, Chromium per-index, New Outlook JSON)
cl /nologo /std:c++20 /EHsc /utf-8 /DUNICODE /D_UNICODE /Isrc `
   tests\drop_test.cpp src\drop.cpp src\core.cpp src\json.cpp `
   /Fe:tests\drop_test.exe /link ole32.lib shell32.lib advapi32.lib user32.lib

# Deadline calendar preview (standalone window)
cl /nologo /std:c++20 /EHsc /utf-8 /DUNICODE /D_UNICODE /Isrc `
   tests\picker_preview.cpp src\deadline_picker.cpp src\layered.cpp src\ui.cpp src\core.cpp `
   /Fe:tests\picker_preview.exe /link d2d1.lib dwrite.lib user32.lib gdi32.lib ole32.lib shell32.lib advapi32.lib
```

Run them from the repository root (`.\tests\eml_test.exe` etc.). The drop harness prints
the extracted payloads; the picker opens for five seconds.

---

## Clean rebuild

```powershell
Remove-Item build -Recurse -Force
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

---

## Troubleshooting

**`LINK : fatal error LNK1104: cannot open file …PersistentReminder.exe`**
The app is running. Exit it from the tray menu (or `Stop-Process -Name PersistentReminder`)
and build again.

**CMake cannot find a compiler**
Install the *Desktop development with C++* workload in the Visual Studio Installer, or run
CMake from a “Developer Command Prompt for VS 2022”.

**`MSB8020` / missing Windows SDK**
Install a Windows 10/11 SDK component in the Visual Studio Installer.

**Black or empty icons / missing glyphs**
The UI uses “Segoe UI Variable Text” with a fallback to “Segoe UI”. Windows 10 uses the
fallback automatically.

**Antivirus flags the exe**
The binary is unsigned, writes one per-user registry value and accepts drag-and-drop. If
your organisation requires it, sign the exe (see below).

---

## Packaging and distribution

The exe is self-contained and portable:

1. Build Release.
2. Copy `build\Release\PersistentReminder.exe` anywhere (e.g.
   `%LocalAppData%\Programs\PersistentReminder\`).
3. Optionally create a desktop shortcut.

Notes:

- First launch registers a per-user startup entry (Settings → Apps → Startup). Use
  `PersistentReminder.exe --no-startup` for a machine where it should not autostart.
- Data stays in `%LocalAppData%\PersistentReminder\`; nothing is written next to the exe.
- **Code signing:** unsigned binaries get a SmartScreen warning when downloaded. A standard
  Authenticode signature (e.g. `signtool sign /fd SHA256 /a /tr <timestamp-url> exe`) removes
  it; EV certificates give immediate reputation.

---

## Versioning

`CMakeLists.txt` has the project name only; bump a version in your release notes and tag
the commit, e.g.:

```powershell
git tag v1.0.0
git push origin v1.0.0
```
