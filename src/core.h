// core.h - shared includes + small platform helpers used across the app.
#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <shlobj.h>
#include <d2d1.h>
#include <d2d1helper.h>
#include <dwrite.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cwchar>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

using Microsoft::WRL::ComPtr;

namespace core {

std::string  WideToUtf8(std::wstring_view w);
std::wstring Utf8ToWide(std::string_view s);

// printf-style formatting into a wstring.
std::wstring Format(const wchar_t* fmt, ...);

int64_t NowUnix();

std::wstring NewGuid();

std::wstring LocalAppDataDir();
std::wstring EnsureDir(const std::wstring& dir);
bool        FileExists(const std::wstring& path);
std::wstring ExePath();

// Local-time helpers.
std::wstring DateStamp(int64_t unixTime = 0);      // "2026-12-04" (local)
std::wstring ClockShort(int64_t unixTime);         // "14:30" (local)

// ISO-8601 UTC round-tripping for the JSON store.
std::wstring IsoFromUnix(int64_t unixTime);
int64_t      UnixFromIso(const std::wstring& iso, int64_t fallback = 0);

// "3d 4h", "18h 10m", "42m", "<1m"
std::wstring HumanDelta(int64_t seconds);

std::wstring Trim(const std::wstring& s);

// Appends a line to %LocalAppData%\PersistentReminder\drop.log (used for drag/drop
// diagnostics on machines where a source behaves unexpectedly).
void DropLog(const std::wstring& line);

}  // namespace core
