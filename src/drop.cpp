#include "drop.h"

#include "json.h"

#include <cstring>
#include <ctime>
#include <fstream>

namespace {

// ---------------------------------------------------------------------------
// Diagnostics go to %LocalAppData%\PersistentReminder\drop.log via core::DropLog.
// ---------------------------------------------------------------------------
void Log(const std::wstring& line) {
    core::DropLog(line);
}

std::wstring FormatName(CLIPFORMAT cf) {
    wchar_t buf[128]{};
    int n = ::GetClipboardFormatNameW(cf, buf, 128);
    if (n > 0) return std::wstring(buf, (size_t)n);
    switch (cf) {
        case CF_TEXT: return L"CF_TEXT";
        case CF_UNICODETEXT: return L"CF_UNICODETEXT";
        case CF_HDROP: return L"CF_HDROP";
        case CF_BITMAP: return L"CF_BITMAP";
        case CF_DIB: return L"CF_DIB";
        default: return core::Format(L"clipfmt#%u", (unsigned)cf);
    }
}

std::wstring FeText(const FORMATETC& fe) {
    return core::Format(L"%s lindex=%d tymed=0x%x aspect=%u", FormatName(fe.cfFormat).c_str(),
                        (int)fe.lindex, (unsigned)fe.tymed, (unsigned)fe.dwAspect);
}

std::vector<FORMATETC> Enumerate(IDataObject* obj) {
    std::vector<FORMATETC> out;
    if (!obj) return out;
    ComPtr<IEnumFORMATETC> en;
    if (FAILED(obj->EnumFormatEtc(DATADIR_GET, &en)) || !en) return out;
    FORMATETC fe{};
    while (en->Next(1, &fe, nullptr) == S_OK) {
        out.push_back(fe);
        if (out.size() >= 64) break;
    }
    return out;
}

bool LooksLikePending(HRESULT hr) {
    return hr == HRESULT_FROM_WIN32(ERROR_IO_PENDING) || hr == E_PENDING;
}

// GetData that tolerates asynchronously rendered content: on E_PENDING, pump the
// queue briefly and retry (the source often finishes while the drag is still live).
HRESULT GetDataWithRetry(IDataObject* obj, const FORMATETC& fe, STGMEDIUM* med, int* tries) {
    FORMATETC copy = fe;
    HRESULT hr = obj->GetData(&copy, med);
    int n = 1;
    while (LooksLikePending(hr) && n < 20) {
        MSG msg;
        while (::PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            ::TranslateMessage(&msg);
            ::DispatchMessageW(&msg);
        }
        ::Sleep(50);
        ::ZeroMemory(med, sizeof(*med));
        hr = obj->GetData(&copy, med);
        ++n;
    }
    if (tries) *tries = n;
    return hr;
}

bool ReadStream(IStream* stream, std::vector<uint8_t>& out) {
    if (!stream) return false;
    out.clear();
    uint8_t buf[64 * 1024];
    for (;;) {
        ULONG read = 0;
        HRESULT hr = stream->Read(buf, (ULONG)sizeof(buf), &read);
        if (read > 0) out.insert(out.end(), buf, buf + read);
        if (hr != S_OK || read == 0) break;
    }
    LARGE_INTEGER zero{};
    stream->Seek(zero, STREAM_SEEK_SET, nullptr);
    return !out.empty();
}

bool ReadHGlobal(HGLOBAL h, std::vector<uint8_t>& out) {
    out.clear();
    if (!h) return false;
    SIZE_T size = ::GlobalSize(h);
    void* p = ::GlobalLock(h);
    if (!p || size == 0) {
        if (p) ::GlobalUnlock(h);
        return false;
    }
    const uint8_t* bytes = reinterpret_cast<const uint8_t*>(p);
    out.assign(bytes, bytes + size);
    ::GlobalUnlock(h);
    while (!out.empty() && out.back() == 0) out.pop_back();
    return !out.empty();
}

// Binary-exact copy (no trailing-NUL trimming) for struct payloads.
std::vector<uint8_t> ReadHGlobalRaw(HGLOBAL h) {
    std::vector<uint8_t> out;
    if (!h) return out;
    SIZE_T size = ::GlobalSize(h);
    void* p = ::GlobalLock(h);
    if (!p || size == 0) {
        if (p) ::GlobalUnlock(h);
        return out;
    }
    const uint8_t* bytes = reinterpret_cast<const uint8_t*>(p);
    out.assign(bytes, bytes + size);
    ::GlobalUnlock(h);
    return out;
}

std::wstring HexPreview(const std::vector<uint8_t>& bytes, size_t maxBytes) {
    std::wstring hex;
    std::wstring ascii;
    size_t n = std::min(bytes.size(), maxBytes);
    for (size_t i = 0; i < n; ++i) {
        hex += core::Format(L"%02x ", (unsigned)bytes[i]);
        unsigned char c = bytes[i];
        ascii.push_back(c >= 32 && c < 127 ? (wchar_t)c : L'.');
    }
    return hex + L"  |" + ascii + L"|";
}

// Chromium ("Chromium Web Custom MIME Data Format") payload:
//   u32 totalSize, u32 count, then per entry:
//   u32 nameChars, WCHAR name[nameChars+1], u32 dataLen, data (UTF-16 usually).
bool ReadU32(const std::vector<uint8_t>& b, size_t& off, uint32_t& v) {
    if (off + 4 > b.size()) return false;
    v = (uint32_t)b[off] | ((uint32_t)b[off + 1] << 8) | ((uint32_t)b[off + 2] << 16) |
        ((uint32_t)b[off + 3] << 24);
    off += 4;
    return true;
}

std::wstring WideFrom(const uint8_t* p, size_t chars) {
    std::wstring out(chars, L'\0');
    if (chars) std::memcpy(out.data(), p, chars * sizeof(wchar_t));
    while (!out.empty() && out.back() == 0) out.pop_back();
    return out;
}

bool ExtractCustomJson(const std::vector<uint8_t>& b, std::wstring& out, std::wstring& name) {
    size_t off = 0;
    uint32_t total = 0, count = 0;
    if (!ReadU32(b, off, total) || !ReadU32(b, off, count)) return false;
    (void)total;
    if (count == 0 || count > 64) return false;

    for (uint32_t i = 0; i < count; ++i) {
        uint32_t nameChars = 0;
        if (!ReadU32(b, off, nameChars)) return false;
        if (nameChars > 4096) return false;
        size_t nameBytes = ((size_t)nameChars + 1) * sizeof(wchar_t);
        if (off + nameBytes > b.size()) return false;
        std::wstring entryName = WideFrom(b.data() + off, nameChars);
        off += nameBytes;

        uint32_t dataLen = 0;
        if (!ReadU32(b, off, dataLen)) return false;
        if (off >= b.size()) return false;

        bool utf16 = (b[off] == '{' && off + 1 < b.size() && b[off + 1] == 0);
        bool utf8 = (b[off] == '{');
        if (!utf16 && !utf8) {
            // Not JSON: skip this entry's payload and try the next one.
            size_t skip = 0;
            if (dataLen <= b.size() - off) skip = dataLen;
            else if ((size_t)dataLen * 2 <= b.size() - off) skip = (size_t)dataLen * 2;
            if (skip == 0) return false;
            off += skip;
            continue;
        }

        size_t pick = 0;
        if ((size_t)dataLen * 2 <= b.size() - off) pick = (size_t)dataLen * 2;
        else if (dataLen <= b.size() - off) pick = dataLen;
        if (pick == 0) return false;

        if (utf16) {
            out = WideFrom(b.data() + off, pick / 2);
        } else {
            out = core::Utf8ToWide(std::string(reinterpret_cast<const char*>(b.data() + off), pick));
        }
        off += pick;
        while (!out.empty() && out.back() == 0) out.pop_back();
        if (!out.empty()) {
            name = entryName;
            return true;
        }
    }
    return false;
}

// Recursive search for the first string value under one of the given keys.
const Json* FindField(const Json& v, const std::wstring& key) {
    if (v.type == Json::Type::Obj) {
        for (const auto& kv : v.obj) {
            if (_wcsicmp(kv.first.c_str(), key.c_str()) == 0 && kv.second.type == Json::Type::Str &&
                !kv.second.str.empty())
                return &kv.second;
        }
        for (const auto& kv : v.obj)
            if (const Json* found = FindField(kv.second, key)) return found;
    } else if (v.type == Json::Type::Arr) {
        for (const Json& e : v.arr)
            if (const Json* found = FindField(e, key)) return found;
    }
    return nullptr;
}

// First value of any type for a key (so arrays such as "subjects" are found).
const Json* FindValue(const Json& v, const std::wstring& key) {
    if (v.type == Json::Type::Obj) {
        for (const auto& kv : v.obj)
            if (_wcsicmp(kv.first.c_str(), key.c_str()) == 0) return &kv.second;
        for (const auto& kv : v.obj)
            if (const Json* found = FindValue(kv.second, key)) return found;
    } else if (v.type == Json::Type::Arr) {
        for (const Json& e : v.arr)
            if (const Json* found = FindValue(e, key)) return found;
    }
    return nullptr;
}

std::vector<std::wstring> JsonStringList(const Json& root, const std::wstring& key) {
    std::vector<std::wstring> out;
    const Json* v = FindValue(root, key);
    if (!v) return out;
    if (v->type == Json::Type::Str) {
        if (!v->str.empty()) out.push_back(v->str);
    } else if (v->type == Json::Type::Arr) {
        for (const Json& e : v->arr)
            if (e.type == Json::Type::Str && !e.str.empty()) out.push_back(e.str);
    }
    return out;
}

std::wstring JsonString(const Json& root, std::initializer_list<const wchar_t*> keys) {
    for (const wchar_t* k : keys)
        if (const Json* f = FindField(root, k)) return f->str;
    return {};
}

std::wstring TopKeys(const Json& v) {
    std::wstring out;
    if (v.type == Json::Type::Obj) {
        for (const auto& kv : v.obj) {
            if (!out.empty()) out += L", ";
            out += kv.first;
        }
    } else if (v.type == Json::Type::Arr) {
        out = core::Format(L"[array of %d]", (int)v.arr.size());
        if (!v.arr.empty()) out += L" " + TopKeys(v.arr.front());
    }
    return out;
}

std::string HtmlToText(const std::string& html) {
    std::string body;
    size_t i = 0;
    std::string lower = html;
    for (auto& c : lower) c = (char)tolower((unsigned char)c);
    while (i < html.size()) {
        if (lower.compare(i, 6, "<style") == 0) {
            size_t end = lower.find("</style>", i);
            i = end == std::string::npos ? html.size() : end + 8;
            continue;
        }
        if (lower.compare(i, 7, "<script") == 0) {
            size_t end = lower.find("</script>", i);
            i = end == std::string::npos ? html.size() : end + 9;
            continue;
        }
        if (html[i] == '<') {
            size_t end = html.find('>', i);
            if (end == std::string::npos) break;
            body.push_back(' ');
            i = end + 1;
            continue;
        }
        body.push_back(html[i++]);
    }

    const struct {
        const char* from;
        const char* to;
    } kEntities[] = {
        {"&amp;", "&"},  {"&lt;", "<"},   {"&gt;", ">"},    {"&quot;", "\""},
        {"&#39;", "'"},  {"&apos;", "'"}, {"&nbsp;", " "},  {"&ndash;", "-"},
        {"&mdash;", "-"}, {"&hellip;", "..."},
    };
    std::string text;
    for (size_t p = 0; p < body.size();) {
        bool matched = false;
        if (body[p] == '&') {
            for (const auto& e : kEntities) {
                size_t len = std::strlen(e.from);
                if (body.compare(p, len, e.from) == 0) {
                    text += e.to;
                    p += len;
                    matched = true;
                    break;
                }
            }
        }
        if (!matched) text.push_back(body[p++]);
    }

    std::string out;
    bool space = false;
    for (char c : text) {
        if (c == '\r' || c == '\n' || c == '\t' || c == ' ') {
            space = true;
            continue;
        }
        if (space && !out.empty()) out.push_back(' ');
        space = false;
        out.push_back(c);
    }
    return out;
}

bool IsMailName(const std::wstring& name) {
    size_t dot = name.find_last_of(L'.');
    if (dot == std::wstring::npos) return false;
    std::wstring ext = name.substr(dot);
    for (auto& c : ext) c = (wchar_t)towlower(c);
    return ext == L".eml" || ext == L".msg";
}

struct Entry {
    std::wstring name;
    uint64_t size = 0;
};

}  // namespace

DropTarget::DropTarget(EnterFn onEnter, LeaveFn onLeave, DropFn onDrop)
    : onEnter_(std::move(onEnter)), onLeave_(std::move(onLeave)), onDrop_(std::move(onDrop)) {}

DropTarget::~DropTarget() {
    Detach();
}

bool DropTarget::Attach(HWND hwnd) {
    if (hwnd_) return false;
    if (FAILED(::RegisterDragDrop(hwnd, this))) {
        Log(L"Attach: RegisterDragDrop failed");
        return false;
    }
    hwnd_ = hwnd;
    return true;
}

void DropTarget::Detach() {
    if (hwnd_) {
        ::RevokeDragDrop(hwnd_);
        hwnd_ = nullptr;
    }
}

HRESULT DropTarget::QueryInterface(REFIID riid, void** ppv) {
    if (!ppv) return E_POINTER;
    *ppv = nullptr;
    if (riid == IID_IUnknown || riid == IID_IDropTarget) {
        *ppv = static_cast<IDropTarget*>(this);
        AddRef();
        return S_OK;
    }
    return E_NOINTERFACE;
}

ULONG DropTarget::AddRef() {
    return (ULONG)::InterlockedIncrement(&refs_);
}

ULONG DropTarget::Release() {
    LONG n = ::InterlockedDecrement(&refs_);
    if (n == 0) delete this;
    return (ULONG)n;
}

HRESULT DropTarget::DragEnter(IDataObject* obj, DWORD keys, POINTL pt, DWORD* effect) {
    (void)keys;
    (void)pt;
    if (!obj) return E_INVALIDARG;

    auto formats = Enumerate(obj);
    std::wstring summary = core::Format(L"DragEnter: %d format(s)", (int)formats.size());
    Log(summary);
    int shown = 0;
    for (const FORMATETC& fe : formats) {
        if (shown++ >= 10) break;
        Log(L"  " + FeText(fe));
    }

    bool ok = false;
    bool hasHDrop = false;
    for (const FORMATETC& fe : formats) {
        if (fe.cfFormat == CF_HDROP) {
            ok = true;
            hasHDrop = true;
        }
        wchar_t name[128]{};
        if (::GetClipboardFormatNameW(fe.cfFormat, name, 128) > 0) {
            std::wstring n = name;
            if (n == L"FileGroupDescriptorW" || n == L"FileGroupDescriptor" ||
                n == L"FileContents" || n == L"HTML Format")
                ok = true;
        }
        if (fe.cfFormat == CF_UNICODETEXT || fe.cfFormat == CF_TEXT) ok = true;
    }

    // If the object does not enumerate (some proxies do not), fall back to queries.
    if (formats.empty()) {
        FORMATETC fes[] = {
            {CF_HDROP, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL},
            {(CLIPFORMAT)::RegisterClipboardFormatW(L"FileGroupDescriptorW"), nullptr,
             DVASPECT_CONTENT, -1, TYMED_HGLOBAL},
            {CF_UNICODETEXT, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL},
        };
        for (FORMATETC& fe : fes)
            if (obj->QueryGetData(&fe) == S_OK) ok = true;
    }

    *effect = ok ? DROPEFFECT_COPY : DROPEFFECT_NONE;

    // Cache what we can while the drag is freshly started; some sources only
    // render their content once and not again at drop time. Only do this for
    // CF_HDROP drags (small .eml files), so big attachment streams are not
    // read twice.
    if (hasHDrop) {
        cached_ = Extract(obj);
        hasCache_ = !cached_.empty();
        Log(core::Format(L"  DragEnter extraction: %s", hasCache_ ? L"ok" : L"empty"));
    }

    // Resize the target only once the drag is latched (first DragOver).
    entered_ = false;
    return S_OK;
}

HRESULT DropTarget::DragOver(DWORD keys, POINTL pt, DWORD* effect) {
    (void)keys;
    (void)pt;
    *effect = DROPEFFECT_COPY;
    if (!entered_) {
        entered_ = true;
        if (onEnter_) onEnter_();
    }
    return S_OK;
}

HRESULT DropTarget::DragLeave() {
    Log(L"DragLeave");
    cached_ = DropPayload{};
    hasCache_ = false;
    if (entered_) {
        entered_ = false;
        if (onLeave_) onLeave_();
    }
    return S_OK;
}

HRESULT DropTarget::Drop(IDataObject* obj, DWORD keys, POINTL pt, DWORD* effect) {
    (void)keys;
    (void)pt;
    *effect = DROPEFFECT_NONE;
    Log(L"Drop: begin");

    DropPayload payload = Extract(obj);
    if (payload.empty() && hasCache_) {
        payload = cached_;
        Log(L"Drop: using payload cached at DragEnter");
    }
    cached_ = DropPayload{};
    hasCache_ = false;

    if (entered_) {
        entered_ = false;
        if (onLeave_) onLeave_();
    }

    if (payload.empty()) {
        Log(L"Drop: payload empty -> ignored");
        return S_OK;
    }
    Log(core::Format(L"Drop: files=%d virtual=%d mails=%d text=%d", (int)payload.files.size(),
                     (int)payload.virtualFiles.size(), (int)payload.mails.size(),
                     (int)payload.text.size()));
    if (onDrop_) onDrop_(std::move(payload));
    *effect = DROPEFFECT_COPY;
    return S_OK;
}

DropPayload DropTarget::Extract(IDataObject* obj) {
    DropPayload payload;
    if (!obj) return payload;

    auto formats = Enumerate(obj);

    // --- 1) CF_HDROP -------------------------------------------------------
    {
        std::vector<FORMATETC> candidates;
        for (const FORMATETC& fe : formats)
            if (fe.cfFormat == CF_HDROP) candidates.push_back(fe);
        candidates.push_back({CF_HDROP, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL});
        candidates.push_back({CF_HDROP, nullptr, DVASPECT_CONTENT, 0, TYMED_HGLOBAL});

        for (const FORMATETC& fe : candidates) {
            STGMEDIUM med{};
            int tries = 0;
            HRESULT hr = GetDataWithRetry(obj, fe, &med, &tries);
            if (tries > 1)
                Log(core::Format(L"  CF_HDROP retried %d times (pending)", tries));
            if (FAILED(hr)) {
                Log(core::Format(L"  GetData(CF_HDROP lindex=%d) hr=0x%08lx", (int)fe.lindex,
                                 (unsigned long)hr));
                continue;
            }
            if (med.tymed != TYMED_HGLOBAL) {
                Log(core::Format(L"  CF_HDROP returned tymed=0x%x", (unsigned)med.tymed));
                ::ReleaseStgMedium(&med);
                continue;
            }
            HDROP drop = (HDROP)::GlobalLock(med.hGlobal);
            if (drop) {
                UINT count = ::DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0);
                for (UINT i = 0; i < count; ++i) {
                    UINT len = ::DragQueryFileW(drop, i, nullptr, 0);
                    if (len == 0) continue;
                    std::wstring path(len + 1, L'\0');
                    ::DragQueryFileW(drop, i, path.data(), len + 1);
                    path.resize(len);
                    if (!path.empty()) payload.files.push_back(path);
                }
                ::GlobalUnlock(med.hGlobal);
            }
            ::ReleaseStgMedium(&med);
            Log(core::Format(L"  CF_HDROP: %d file(s)", (int)payload.files.size()));
            if (!payload.files.empty()) break;
        }

        // A download-backed drag (New Outlook/Chromium) may only materialise the
        // file a moment after the drop. Give it one short second chance.
        if (payload.files.empty()) {
            for (int i = 0; i < 8 && payload.files.empty(); ++i) {
                MSG msg;
                while (::PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
                    ::TranslateMessage(&msg);
                    ::DispatchMessageW(&msg);
                }
                ::Sleep(50);
                STGMEDIUM med{};
                FORMATETC fe{CF_HDROP, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
                if (FAILED(obj->GetData(&fe, &med))) continue;
                if (med.tymed != TYMED_HGLOBAL) {
                    ::ReleaseStgMedium(&med);
                    continue;
                }
                HDROP drop = (HDROP)::GlobalLock(med.hGlobal);
                if (drop) {
                    UINT count = ::DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0);
                    for (UINT k = 0; k < count; ++k) {
                        UINT len = ::DragQueryFileW(drop, k, nullptr, 0);
                        if (len == 0) continue;
                        std::wstring path(len + 1, L'\0');
                        ::DragQueryFileW(drop, k, path.data(), len + 1);
                        path.resize(len);
                        if (!path.empty()) payload.files.push_back(path);
                    }
                    ::GlobalUnlock(med.hGlobal);
                }
                ::ReleaseStgMedium(&med);
                if (!payload.files.empty())
                    Log(L"  CF_HDROP succeeded on retry (download settled)");
            }
        }
    }

    // --- 2) FileGroupDescriptor(W) + FileContents --------------------------
    if (payload.files.empty()) {
        CLIPFORMAT cfFgdW = (CLIPFORMAT)::RegisterClipboardFormatW(L"FileGroupDescriptorW");
        CLIPFORMAT cfFgdA = (CLIPFORMAT)::RegisterClipboardFormatW(L"FileGroupDescriptor");
        CLIPFORMAT cfContents = (CLIPFORMAT)::RegisterClipboardFormatW(L"FileContents");

        std::vector<Entry> entries;

        std::vector<FORMATETC> dCands;
        for (const FORMATETC& fe : formats)
            if (fe.cfFormat == cfFgdW || fe.cfFormat == cfFgdA) dCands.push_back(fe);
        // Always also probe the common index variants: some Chromium/OWA drags
        // register the descriptor at lindex 0 rather than -1.
        dCands.push_back({cfFgdW, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL});
        dCands.push_back({cfFgdW, nullptr, DVASPECT_CONTENT, 0, TYMED_HGLOBAL});
        dCands.push_back({cfFgdA, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL});
        dCands.push_back({cfFgdA, nullptr, DVASPECT_CONTENT, 0, TYMED_HGLOBAL});

        for (const FORMATETC& fe : dCands) {
            STGMEDIUM med{};
            int tries = 0;
            HRESULT hr = GetDataWithRetry(obj, fe, &med, &tries);
            if (FAILED(hr)) {
                Log(core::Format(L"  GetData(%s) hr=0x%08lx", FormatName(fe.cfFormat).c_str(),
                                 (unsigned long)hr));
                continue;
            }
            if (med.tymed != TYMED_HGLOBAL) {
                ::ReleaseStgMedium(&med);
                continue;
            }
            if (fe.cfFormat == cfFgdW) {
                auto* fgd = (FILEGROUPDESCRIPTORW*)::GlobalLock(med.hGlobal);
                if (fgd) {
                    for (UINT i = 0; i < fgd->cItems; ++i) {
                        Entry e;
                        e.name = std::wstring(fgd->fgd[i].cFileName);
                        e.size = ((uint64_t)fgd->fgd[i].nFileSizeHigh << 32) |
                                 fgd->fgd[i].nFileSizeLow;
                        entries.push_back(std::move(e));
                    }
                    ::GlobalUnlock(med.hGlobal);
                }
            } else {
                auto* fgd = (FILEGROUPDESCRIPTORA*)::GlobalLock(med.hGlobal);
                if (fgd) {
                    for (UINT i = 0; i < fgd->cItems; ++i) {
                        Entry e;
                        e.name = core::Utf8ToWide(std::string(fgd->fgd[i].cFileName));
                        e.size = ((uint64_t)fgd->fgd[i].nFileSizeHigh << 32) |
                                 fgd->fgd[i].nFileSizeLow;
                        entries.push_back(std::move(e));
                    }
                    ::GlobalUnlock(med.hGlobal);
                }
            }
            ::ReleaseStgMedium(&med);
            if (!entries.empty()) break;
        }

        if (!entries.empty()) {
            Log(core::Format(L"  FileGroupDescriptor: %d entr(ies), first='%s' size=%llu",
                             (int)entries.size(), entries.front().name.c_str(),
                             (unsigned long long)entries.front().size));

            bool any = false;

            // 2a) Per-index FileContents (New Outlook / Chromium).
            for (size_t i = 0; i < entries.size(); ++i) {
                std::vector<uint8_t> bytes;
                std::vector<FORMATETC> cCands;
                for (const FORMATETC& fe : formats)
                    if (fe.cfFormat == cfContents && (fe.lindex == (LONG)i || fe.lindex == -1))
                        cCands.push_back(fe);
                cCands.push_back({cfContents, nullptr, DVASPECT_CONTENT, (LONG)i, TYMED_ISTREAM});
                cCands.push_back({cfContents, nullptr, DVASPECT_CONTENT, (LONG)i, TYMED_HGLOBAL});
                for (const FORMATETC& fe : cCands) {
                    STGMEDIUM med{};
                    int tries = 0;
                    HRESULT hr = GetDataWithRetry(obj, fe, &med, &tries);
                    if (FAILED(hr)) continue;
                    if (med.tymed == TYMED_ISTREAM) {
                        ReadStream(med.pstm, bytes);
                    } else if (med.tymed == TYMED_HGLOBAL) {
                        ReadHGlobal(med.hGlobal, bytes);
                    }
                    ::ReleaseStgMedium(&med);
                    if (!bytes.empty()) break;
                }
                if (!bytes.empty()) {
                    Log(core::Format(L"    lindex=%d: %d bytes", (int)i, (int)bytes.size()));
                    payload.virtualFiles.emplace_back(entries[i].name, std::move(bytes));
                    any = true;
                }
            }

            // 2b) Classic Outlook: one concatenated stream at lindex -1.
            if (!any) {
                std::vector<FORMATETC> cCands;
                for (const FORMATETC& fe : formats)
                    if (fe.cfFormat == cfContents) cCands.push_back(fe);
                cCands.push_back({cfContents, nullptr, DVASPECT_CONTENT, -1, TYMED_ISTREAM});
                cCands.push_back({cfContents, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL});
                for (const FORMATETC& fe : cCands) {
                    std::vector<uint8_t> all;
                    STGMEDIUM med{};
                    int tries = 0;
                    HRESULT hr = GetDataWithRetry(obj, fe, &med, &tries);
                    if (FAILED(hr)) continue;
                    if (med.tymed == TYMED_ISTREAM) {
                        ReadStream(med.pstm, all);
                    } else if (med.tymed == TYMED_HGLOBAL) {
                        ReadHGlobal(med.hGlobal, all);
                    }
                    ::ReleaseStgMedium(&med);
                    if (all.empty()) continue;
                    size_t offset = 0;
                    for (const Entry& e : entries) {
                        if (offset >= all.size()) break;
                        size_t take = (size_t)e.size;
                        if (take == 0 || offset + take > all.size()) take = all.size() - offset;
                        std::vector<uint8_t> slice(all.begin() + (ptrdiff_t)offset,
                                                   all.begin() + (ptrdiff_t)(offset + take));
                        payload.virtualFiles.emplace_back(e.name, std::move(slice));
                        offset += take;
                    }
                    any = !payload.virtualFiles.empty();
                    if (any)
                        Log(core::Format(L"    concatenated: %d bytes -> %d file(s)",
                                         (int)all.size(), (int)payload.virtualFiles.size()));
                }
            }

            // 2c) Names only: still create trackable tasks instead of doing nothing.
            if (!any) {
                for (const Entry& e : entries) {
                    if (!IsMailName(e.name)) continue;
                    payload.virtualFiles.emplace_back(e.name, std::vector<uint8_t>{});
                }
                Log(core::Format(L"    no content -> %d name-only task(s)",
                                 (int)payload.virtualFiles.size()));
            }
        }
    }

    // --- 3) Plain text -----------------------------------------------------
    if (payload.empty()) {
        // Chromium/OWA link drags expose "<url>\n<title>" as text/x-moz-url.
        CLIPFORMAT cfMozUrl = (CLIPFORMAT)::RegisterClipboardFormatW(L"text/x-moz-url");
        FORMATETC moz{cfMozUrl, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
        STGMEDIUM medMoz{};
        if (SUCCEEDED(GetDataWithRetry(obj, moz, &medMoz, nullptr)) &&
            medMoz.tymed == TYMED_HGLOBAL) {
            auto* wide = (const wchar_t*)::GlobalLock(medMoz.hGlobal);
            if (wide) {
                std::wstring both(wide);
                ::GlobalUnlock(medMoz.hGlobal);
                size_t nl = both.find_first_of(L"\r\n");
                std::wstring title = nl == std::wstring::npos ? both : core::Trim(both.substr(nl));
                if (!title.empty()) {
                    payload.text = title;
                    Log(core::Format(L"  moz-url title: %d chars", (int)title.size()));
                }
            }
            ::ReleaseStgMedium(&medMoz);
        }
    }

    if (payload.empty()) {
        FORMATETC candidates[] = {
            {CF_UNICODETEXT, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL},
            {CF_TEXT, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL},
        };
        for (const FORMATETC& fe : candidates) {
            STGMEDIUM med{};
            int tries = 0;
            if (FAILED(GetDataWithRetry(obj, fe, &med, &tries))) continue;
            if (med.tymed != TYMED_HGLOBAL) {
                ::ReleaseStgMedium(&med);
                continue;
            }
            if (fe.cfFormat == CF_UNICODETEXT) {
                auto* text = (const wchar_t*)::GlobalLock(med.hGlobal);
                if (text) {
                    payload.text.assign(text);
                    ::GlobalUnlock(med.hGlobal);
                }
            } else {
                auto* text = (const char*)::GlobalLock(med.hGlobal);
                if (text) {
                    payload.text = core::Utf8ToWide(std::string(text));
                    ::GlobalUnlock(med.hGlobal);
                }
            }
            ::ReleaseStgMedium(&med);
            if (!payload.text.empty()) {
                Log(core::Format(L"  text: %d chars", (int)payload.text.size()));
                break;
            }
        }
    }

    // --- 4) HTML-only drag -------------------------------------------------
    if (payload.empty()) {
        CLIPFORMAT cfHtml = (CLIPFORMAT)::RegisterClipboardFormatW(L"HTML Format");
        FORMATETC etc{cfHtml, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
        STGMEDIUM med{};
        int tries = 0;
        if (SUCCEEDED(GetDataWithRetry(obj, etc, &med, &tries)) && med.tymed == TYMED_HGLOBAL) {
            std::vector<uint8_t> bytes;
            ReadHGlobal(med.hGlobal, bytes);
            ::ReleaseStgMedium(&med);
            if (!bytes.empty()) {
                std::string html(bytes.begin(), bytes.end());
                size_t body = 0;
                size_t frag = html.find("<!--StartFragment-->");
                if (frag != std::string::npos) body = frag + 20;
                std::string text = HtmlToText(html.substr(body));
                if (text.size() > 400) text.resize(400);
                payload.text = core::Utf8ToWide(text);
                Log(core::Format(L"  html: %d chars -> %d text chars", (int)html.size(),
                                 (int)payload.text.size()));
            }
        }
    }

    // --- 5) Chromium custom MIME payload (web / New Outlook drags) ---------
    // New Outlook attaches no file here: it sends UTF-16 JSON describing the
    // dragged conversation row(s), under a custom Chromium format.
    if (payload.empty()) {
        CLIPFORMAT cfCustom =
            (CLIPFORMAT)::RegisterClipboardFormatW(L"Chromium Web Custom MIME Data Format");
        std::vector<FORMATETC> candidates;
        for (const FORMATETC& fe : formats)
            if (fe.cfFormat == cfCustom) candidates.push_back(fe);
        candidates.push_back({cfCustom, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL});

        for (const FORMATETC& fe : candidates) {
            FORMATETC copy = fe;
            STGMEDIUM med{};
            if (FAILED(GetDataWithRetry(obj, copy, &med, nullptr))) continue;
            std::vector<uint8_t> bytes;
            if (med.tymed == TYMED_HGLOBAL) bytes = ReadHGlobalRaw(med.hGlobal);
            ::ReleaseStgMedium(&med);
            if (bytes.empty()) continue;

            std::wstring json, name;
            if (!ExtractCustomJson(bytes, json, name)) {
                Log(core::Format(L"  custom payload %d bytes: no JSON entry", (int)bytes.size()));
                continue;
            }
            Log(core::Format(L"  custom payload '%s' %d chars", name.c_str(), (int)json.size()));

            bool ok = false;
            Json root = Json::Parse(json, &ok);
            if (!ok) {
                Log(L"  custom json parse failed: " + json.substr(0, 400));
                continue;
            }
            Log(L"  custom keys: " + TopKeys(root));

            std::wstring subject =
                JsonString(root, {L"subject", L"displaySubject", L"conversationTopic", L"title"});
            std::wstring sender = JsonString(
                root, {L"from", L"sender", L"displayName", L"fromDisplayName", L"fromAddress"});
            std::wstring preview =
                JsonString(root, {L"preview", L"bodyPreview", L"abstract", L"previewText"});

            // New Outlook sends list rows: subjects + itemIds arrays.
            std::vector<std::wstring> subjects =
                JsonStringList(root, L"subjects");
            if (subjects.empty() && !subject.empty()) subjects.push_back(subject);
            std::vector<std::wstring> ids = JsonStringList(root, L"itemIds");

            Log(core::Format(L"  parsed subjects=%d ids=%d first='%s'", (int)subjects.size(),
                             (int)ids.size(), subjects.empty() ? L"" : subjects.front().c_str()));

            for (size_t i = 0; i < subjects.size() && i < 20; ++i) {
                DroppedMail mail;
                mail.subject = subjects[i];
                if (i < ids.size()) mail.itemId = ids[i];
                payload.mails.push_back(std::move(mail));
            }
            if (!payload.mails.empty()) {
                payload.textNotes = sender.empty() ? L"Dragged from Outlook" : sender;
                if (!preview.empty()) payload.textNotes += L"  ·  " + preview;
                payload.fromOutlook = true;
                break;
            }
            // Unknown schema: keep the raw JSON in the log and still surface a task
            // so the drag is not silently ignored.
            Log(L"  json: " + json.substr(0, 1200));
            payload.text = L"Outlook email";
            payload.textNotes = json.substr(0, 300);
            break;
        }
    }

    // --- 6) Still nothing: dump the remaining formats to the log -----------
    if (payload.empty()) {
        int dumped = 0;
        for (const FORMATETC& fe : formats) {
            if (fe.cfFormat == CF_HDROP) continue;
            if (dumped++ >= 4) break;
            std::wstring name = FormatName(fe.cfFormat);
            FORMATETC copy = fe;
            STGMEDIUM med{};
            if (FAILED(GetDataWithRetry(obj, copy, &med, nullptr))) {
                Log(L"  dump " + name + L": GetData failed");
                continue;
            }
            if (med.tymed == TYMED_HGLOBAL) {
                auto bytes = ReadHGlobalRaw(med.hGlobal);
                Log(core::Format(L"  dump %s: %d bytes %s", name.c_str(), (int)bytes.size(),
                                 HexPreview(bytes, 160).c_str()));
            } else {
                Log(core::Format(L"  dump %s: tymed=0x%x", name.c_str(), (unsigned)med.tymed));
            }
            ::ReleaseStgMedium(&med);
        }
    }

    return payload;
}
