#include "core.h"

#include <cstdarg>
#include <ctime>
#include <fstream>

namespace core {

std::string WideToUtf8(std::wstring_view w) {
    if (w.empty()) return {};
    int n = ::WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return {};
    std::string out((size_t)n, '\0');
    ::WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), out.data(), n, nullptr, nullptr);
    return out;
}

std::wstring Utf8ToWide(std::string_view s) {
    if (s.empty()) return {};
    int n = ::MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    if (n <= 0) return {};
    std::wstring out((size_t)n, L'\0');
    ::MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), out.data(), n);
    return out;
}

std::wstring Format(const wchar_t* fmt, ...) {
    wchar_t buf[2048];
    va_list ap;
    va_start(ap, fmt);
    int n = _vsnwprintf_s(buf, _TRUNCATE, fmt, ap);
    va_end(ap);
    if (n < 0) return {};
    return std::wstring(buf, (size_t)n);
}

int64_t NowUnix() {
    return (int64_t)std::time(nullptr);
}

std::wstring NewGuid() {
    GUID g{};
    if (FAILED(::CoCreateGuid(&g))) {
        // Extremely unlikely; fall back to a time+random-ish string.
        wchar_t tmp[64];
        swprintf_s(tmp, L"%08llx-%08llx", (unsigned long long)::GetTickCount64(),
                   (unsigned long long)std::rand());
        return tmp;
    }
    wchar_t tmp[64];
    swprintf_s(tmp, L"%08lx-%04hx-%04hx-%02x%02x-%02x%02x%02x%02x%02x%02x",
               g.Data1, g.Data2, g.Data3,
               g.Data4[0], g.Data4[1], g.Data4[2], g.Data4[3],
               g.Data4[4], g.Data4[5], g.Data4[6], g.Data4[7]);
    return tmp;
}

std::wstring LocalAppDataDir() {
    PWSTR p = nullptr;
    std::wstring result;
    if (SUCCEEDED(::SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &p))) {
        result = p;
        ::CoTaskMemFree(p);
    } else {
        wchar_t buf[MAX_PATH]{};
        ::GetEnvironmentVariableW(L"LOCALAPPDATA", buf, MAX_PATH);
        result = buf;
    }
    if (!result.empty() && result.back() == L'\\') result.pop_back();
    return result + L"\\PersistentReminder";
}

std::wstring EnsureDir(const std::wstring& dir) {
    ::SHCreateDirectoryExW(nullptr, dir.c_str(), nullptr);
    return dir;
}

bool FileExists(const std::wstring& path) {
    return ::GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

std::wstring ExePath() {
    wchar_t buf[32768]{};
    DWORD n = ::GetModuleFileNameW(nullptr, buf, 32768);
    return std::wstring(buf, n);
}

std::wstring DateStamp(int64_t unixTime) {
    time_t t = unixTime == 0 ? std::time(nullptr) : (time_t)unixTime;
    tm local{};
    _localtime64_s(&local, &t);
    wchar_t buf[32];
    swprintf_s(buf, L"%04d-%02d-%02d", local.tm_year + 1900, local.tm_mon + 1, local.tm_mday);
    return buf;
}

std::wstring ClockShort(int64_t unixTime) {
    time_t t = (time_t)unixTime;
    tm local{};
    _localtime64_s(&local, &t);
    wchar_t buf[16];
    swprintf_s(buf, L"%02d:%02d", local.tm_hour, local.tm_min);
    return buf;
}

std::wstring IsoFromUnix(int64_t unixTime) {
    time_t t = (time_t)unixTime;
    tm utc{};
    _gmtime64_s(&utc, &t);
    wchar_t buf[40];
    swprintf_s(buf, L"%04d-%02d-%02dT%02d:%02d:%02dZ",
               utc.tm_year + 1900, utc.tm_mon + 1, utc.tm_mday,
               utc.tm_hour, utc.tm_min, utc.tm_sec);
    return buf;
}

int64_t UnixFromIso(const std::wstring& iso, int64_t fallback) {
    int y = 0, mo = 0, d = 0, h = 0, mi = 0, s = 0;
    if (swscanf_s(iso.c_str(), L"%d-%d-%dT%d:%d:%d", &y, &mo, &d, &h, &mi, &s) < 3) return fallback;
    tm utc{};
    utc.tm_year = y - 1900;
    utc.tm_mon = mo - 1;
    utc.tm_mday = d;
    utc.tm_hour = h;
    utc.tm_min = mi;
    utc.tm_sec = s;
    __time64_t t = _mkgmtime64(&utc);
    return t < 0 ? fallback : (int64_t)t;
}

std::wstring HumanDelta(int64_t seconds) {
    if (seconds < 0) seconds = 0;
    int64_t d = seconds / 86400;
    int64_t h = (seconds % 86400) / 3600;
    int64_t m = (seconds % 3600) / 60;
    if (d > 0) return Format(L"%lldd %lldh", (long long)d, (long long)h);
    if (h > 0) return Format(L"%lldh %lldm", (long long)h, (long long)m);
    if (m > 0) return Format(L"%lldm", (long long)m);
    return L"<1m";
}

std::wstring Trim(const std::wstring& s) {
    size_t a = s.find_first_not_of(L" \t\r\n");
    if (a == std::wstring::npos) return {};
    size_t b = s.find_last_not_of(L" \t\r\n");
    return s.substr(a, b - a + 1);
}

void DropLog(const std::wstring& line) {
    static std::wstring path;
    if (path.empty()) {
        path = LocalAppDataDir() + L"\\drop.log";
        WIN32_FILE_ATTRIBUTE_DATA fad{};
        if (::GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fad) &&
            fad.nFileSizeHigh == 0 && fad.nFileSizeLow > 256 * 1024) {
            ::DeleteFileW(path.c_str());
        }
    }
    std::ofstream f(path, std::ios::binary | std::ios::app);
    if (!f) return;
    time_t now = std::time(nullptr);
    tm l{};
    _localtime64_s(&l, &now);
    wchar_t stamp[32];
    swprintf_s(stamp, L"%02d:%02d:%02d ", l.tm_hour, l.tm_min, l.tm_sec);
    std::string bytes = WideToUtf8(std::wstring(stamp) + line + L"\r\n");
    f.write(bytes.data(), (std::streamsize)bytes.size());
}

}  // namespace core
