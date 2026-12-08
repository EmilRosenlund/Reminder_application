#include "store.h"

#include "json.h"

#include <fstream>

namespace store {

std::wstring DataDir() {
    static std::wstring dir = core::EnsureDir(core::LocalAppDataDir());
    return dir;
}

std::wstring EmailDir() {
    static std::wstring dir = core::EnsureDir(DataDir() + L"\\Emails");
    return dir;
}

std::wstring StatePath() {
    return DataDir() + L"\\state.json";
}

namespace {

std::wstring ReadTextFile(const std::wstring& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return {};
    std::string bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    return core::Utf8ToWide(bytes);
}

bool WriteTextFile(const std::wstring& path, const std::wstring& text) {
    std::wstring tmp = path + L".tmp";
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        if (!f) return false;
        std::string bytes = core::WideToUtf8(text);
        f.write(bytes.data(), (std::streamsize)bytes.size());
        if (!f) return false;
    }
    return ::MoveFileExW(tmp.c_str(), path.c_str(),
                         MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
}

std::wstring LowerExt(const std::wstring& path) {
    size_t dot = path.find_last_of(L'.');
    if (dot == std::wstring::npos) return {};
    std::wstring ext = path.substr(dot);
    for (auto& c : ext) c = (wchar_t)towlower(c);
    return ext;
}

std::wstring BaseName(const std::wstring& path) {
    size_t slash = path.find_last_of(L"\\/");
    return slash == std::wstring::npos ? path : path.substr(slash + 1);
}

std::wstring StripExt(const std::wstring& name) {
    size_t dot = name.find_last_of(L'.');
    return dot == std::wstring::npos ? name : name.substr(0, dot);
}

}  // namespace

AppState Load() {
    AppState s;
    std::wstring text = ReadTextFile(StatePath());
    if (text.empty()) return s;

    bool ok = false;
    Json root = Json::Parse(text, &ok);
    if (!ok || root.type != Json::Type::Obj) return s;

    s.lastBriefingDate = root.Str(L"lastBriefingDate", L"");
    s.edgeTabTop = root.Num(L"edgeTabTopOffset", 240.0);
    s.escalationHours = (int)root.Num(L"escalationHours", 24);
    if (s.escalationHours < 1) s.escalationHours = 24;
    s.winX = (int)root.Num(L"winX", 0);
    s.winY = (int)root.Num(L"winY", 0);
    s.winW = (int)root.Num(L"winW", 0);
    s.winH = (int)root.Num(L"winH", 0);
    s.startupConfigured = root.Bool(L"startupConfigured", false);

    if (const Json* tasks = root.Get(L"tasks"); tasks && tasks->type == Json::Type::Arr) {
        for (const Json& t : tasks->arr) {
            if (t.type != Json::Type::Obj) continue;
            ReminderItem item;
            item.id = t.Str(L"id");
            if (item.id.empty()) item.id = core::NewGuid();
            item.source = (t.Str(L"sourceType") == L"Email") ? SourceType::Email : SourceType::Manual;
            item.title = t.Str(L"title");
            item.notes = t.Str(L"notesOrSender");
            item.emailPath = t.Str(L"cachedEmailPath");
            item.strict = t.Bool(L"isStrict", false);
            item.completed = t.Bool(L"isCompleted", false);
            item.priority = (int)t.Num(L"priority", (double)Priority::Normal);
            if (item.priority < 0) item.priority = 0;
            if (item.priority > 3) item.priority = 3;
            item.createdAt = core::UnixFromIso(t.Str(L"createdAt"), core::NowUnix());
            item.deadlineAt = core::UnixFromIso(t.Str(L"deadlineAt"), 0);
            item.nextTriggerAt = core::UnixFromIso(t.Str(L"nextTriggerAt"), 0);
            item.repeatMinutes = (int)t.Num(L"repeatIntervalMinutes", 0);
            item.escalationHours = (int)t.Num(L"escalationHours", (double)s.escalationHours);
            if (item.escalationHours < 1) item.escalationHours = s.escalationHours;
            item.snoozeCount = (int)t.Num(L"snoozeCount", 0);
            if (!item.title.empty()) s.tasks.push_back(std::move(item));
        }
    }
    return s;
}

void Save(const AppState& state) {
    Json root = Json::MakeObj();
    root.Set(L"lastBriefingDate", Json::MakeStr(state.lastBriefingDate));
    root.Set(L"edgeTabTopOffset", Json::MakeNum(state.edgeTabTop));
    root.Set(L"escalationHours", Json::MakeNum(state.escalationHours));
    root.Set(L"winX", Json::MakeNum(state.winX));
    root.Set(L"winY", Json::MakeNum(state.winY));
    root.Set(L"winW", Json::MakeNum(state.winW));
    root.Set(L"winH", Json::MakeNum(state.winH));
    root.Set(L"startupConfigured", Json::MakeBool(state.startupConfigured));

    Json tasks = Json::MakeArr();
    for (const ReminderItem& t : state.tasks) {
        Json j = Json::MakeObj();
        j.Set(L"id", Json::MakeStr(t.id));
        j.Set(L"sourceType", Json::MakeStr(t.source == SourceType::Email ? L"Email" : L"Manual"));
        j.Set(L"title", Json::MakeStr(t.title));
        j.Set(L"notesOrSender", Json::MakeStr(t.notes));
        j.Set(L"cachedEmailPath", Json::MakeStr(t.emailPath));
        j.Set(L"isStrict", Json::MakeBool(t.strict));
        j.Set(L"priority", Json::MakeNum(t.priority));
        j.Set(L"createdAt", Json::MakeStr(core::IsoFromUnix(t.createdAt)));
        j.Set(L"deadlineAt", Json::MakeStr(t.deadlineAt > 0 ? core::IsoFromUnix(t.deadlineAt) : L""));
        j.Set(L"nextTriggerAt",
              Json::MakeStr(t.nextTriggerAt > 0 ? core::IsoFromUnix(t.nextTriggerAt) : L""));
        j.Set(L"repeatIntervalMinutes", Json::MakeNum(t.repeatMinutes));
        j.Set(L"escalationHours", Json::MakeNum(t.escalationHours));
        j.Set(L"snoozeCount", Json::MakeNum(t.snoozeCount));
        j.Set(L"isCompleted", Json::MakeBool(t.completed));
        tasks.arr.push_back(std::move(j));
    }
    root.Set(L"tasks", std::move(tasks));

    WriteTextFile(StatePath(), root.Dump());
}

std::wstring CacheEmailFile(const std::wstring& sourcePath) {
    std::wstring ext = LowerExt(sourcePath);
    if (ext != L".eml" && ext != L".msg") ext = L".eml";
    std::wstring dest = EmailDir() + L"\\" + core::NewGuid() + ext;

    // New Outlook renders the .eml asynchronously around drop time, so the path
    // can exist but not be readable yet (or not exist for a few hundred ms).
    for (int attempt = 0; attempt < 25; ++attempt) {
        if (::CopyFileW(sourcePath.c_str(), dest.c_str(), FALSE)) return dest;
        DWORD err = ::GetLastError();
        if (err != ERROR_FILE_NOT_FOUND && err != ERROR_PATH_NOT_FOUND &&
            err != ERROR_SHARING_VIOLATION && err != ERROR_ACCESS_DENIED &&
            err != ERROR_LOCK_VIOLATION && err != ERROR_BUSY) {
            break;
        }
        ::Sleep(100);
    }
    core::DropLog(core::Format(L"  CacheEmailFile failed src='%s' err=%lu", sourcePath.c_str(),
                               (unsigned long)::GetLastError()));
    ::DeleteFileW(dest.c_str());
    return {};
}

std::wstring CacheEmailBytes(const std::wstring& originalName, const std::vector<uint8_t>& bytes) {
    if (bytes.empty()) return {};
    std::wstring ext = LowerExt(originalName);
    if (ext != L".eml" && ext != L".msg") ext = L".eml";
    std::wstring dest = EmailDir() + L"\\" + core::NewGuid() + ext;
    std::ofstream f(dest, std::ios::binary | std::ios::trunc);
    if (!f) return {};
    f.write(reinterpret_cast<const char*>(bytes.data()), (std::streamsize)bytes.size());
    if (!f) return {};
    return dest;
}

void RemoveCachedEmail(const std::wstring& path) {
    if (path.empty()) return;
    // Only ever delete inside our own cache directory.
    std::wstring dir = EmailDir();
    if (path.size() > dir.size() &&
        _wcsnicmp(path.c_str(), dir.c_str(), dir.size()) == 0) {
        ::DeleteFileW(path.c_str());
    }
}

std::wstring BaseNameOf(const std::wstring& path) { return BaseName(path); }
std::wstring StripExtension(const std::wstring& name) { return StripExt(name); }

}  // namespace store
