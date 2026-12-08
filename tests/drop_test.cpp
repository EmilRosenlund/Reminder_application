// Manual harness for the OLE drop extraction paths, without a real drag.
// Builds a fake IDataObject that mimics Chromium/New Outlook (one FileContents
// stream per lindex) and Classic Outlook (one concatenated stream at lindex -1).
#include "../src/core.h"
#include "../src/drop.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {

struct Blob {
    std::wstring name;
    std::string data;
};

class FakeData : public IDataObject {
public:
    FakeData(std::vector<Blob> blobs, bool perIndex, bool contents = true)
        : blobs_(std::move(blobs)), perIndex_(perIndex), contents_(contents) {}

    void SetCustomMime(const std::string& mime, const std::string& data) {
        custom_.clear();
        auto put32 = [&](uint32_t v) {
            custom_.push_back((uint8_t)(v & 0xFF));
            custom_.push_back((uint8_t)((v >> 8) & 0xFF));
            custom_.push_back((uint8_t)((v >> 16) & 0xFF));
            custom_.push_back((uint8_t)((v >> 24) & 0xFF));
        };
        put32((uint32_t)mime.size());
        custom_.insert(custom_.end(), mime.begin(), mime.end());
        put32((uint32_t)data.size());
        custom_.insert(custom_.end(), data.begin(), data.end());
    }

    // Mirrors New Outlook/Chromium: u32 total, u32 count, u32 nameChars,
    // WCHAR name+NUL, u32 dataChars, UTF-16 data.
    void SetOutlookPayload(const std::wstring& name, const std::wstring& json) {
        custom_.clear();
        auto put32 = [&](uint32_t v) {
            custom_.push_back((uint8_t)(v & 0xFF));
            custom_.push_back((uint8_t)((v >> 8) & 0xFF));
            custom_.push_back((uint8_t)((v >> 16) & 0xFF));
            custom_.push_back((uint8_t)((v >> 24) & 0xFF));
        };
        auto put16 = [&](uint16_t v) {
            custom_.push_back((uint8_t)(v & 0xFF));
            custom_.push_back((uint8_t)((v >> 8) & 0xFF));
        };
        put32(0);  // total, patched below
        put32(1);
        put32((uint32_t)name.size());
        for (wchar_t c : name) put16((uint16_t)c);
        put16(0);
        put32((uint32_t)json.size());
        for (wchar_t c : json) put16((uint16_t)c);
        uint32_t total = (uint32_t)custom_.size() - 4;
        custom_[0] = (uint8_t)(total & 0xFF);
        custom_[1] = (uint8_t)((total >> 8) & 0xFF);
        custom_[2] = (uint8_t)((total >> 16) & 0xFF);
        custom_[3] = (uint8_t)((total >> 24) & 0xFF);
    }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (riid == IID_IUnknown || riid == IID_IDataObject) {
            *ppv = static_cast<IDataObject*>(this);
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return (ULONG)::InterlockedIncrement(&refs_); }
    ULONG STDMETHODCALLTYPE Release() override {
        LONG n = ::InterlockedDecrement(&refs_);
        if (n == 0) delete this;
        return (ULONG)n;
    }

    HRESULT STDMETHODCALLTYPE GetData(FORMATETC* fmt, STGMEDIUM* med) override {
        if (!fmt || !med) return E_INVALIDARG;
        CLIPFORMAT cfFgd = (CLIPFORMAT)::RegisterClipboardFormatW(L"FileGroupDescriptorW");
        CLIPFORMAT cfFc = (CLIPFORMAT)::RegisterClipboardFormatW(L"FileContents");

        if (fmt->cfFormat == cfFgd && (fmt->tymed & TYMED_HGLOBAL)) {
            size_t bytes = sizeof(UINT) + blobs_.size() * sizeof(FILEDESCRIPTORW);
            HGLOBAL h = ::GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, bytes);
            if (!h) return E_OUTOFMEMORY;
            auto* fgd = (FILEGROUPDESCRIPTORW*)::GlobalLock(h);
            fgd->cItems = (UINT)blobs_.size();
            for (size_t i = 0; i < blobs_.size(); ++i) {
                wcscpy_s(fgd->fgd[i].cFileName, blobs_[i].name.c_str());
                fgd->fgd[i].dwFlags = FD_FILESIZE;
                fgd->fgd[i].nFileSizeLow = (DWORD)blobs_[i].data.size();
            }
            ::GlobalUnlock(h);
            med->tymed = TYMED_HGLOBAL;
            med->hGlobal = h;
            med->pUnkForRelease = nullptr;
            return S_OK;
        }

        if (fmt->cfFormat == cfFc) {
            if (!contents_) return DV_E_FORMATETC;
            std::string bytes;            if (perIndex_) {
                if (fmt->lindex < 0 || fmt->lindex >= (LONG)blobs_.size()) return DV_E_LINDEX;
                bytes = blobs_[(size_t)fmt->lindex].data;
            } else {
                if (fmt->lindex != -1) return DV_E_LINDEX;
                for (const auto& b : blobs_) bytes += b.data;
            }

            if (fmt->tymed & TYMED_ISTREAM) {
                HGLOBAL h = ::GlobalAlloc(GMEM_MOVEABLE, bytes.size() ? bytes.size() : 1);
                if (!h) return E_OUTOFMEMORY;
                void* p = ::GlobalLock(h);
                if (!bytes.empty()) std::memcpy(p, bytes.data(), bytes.size());
                ::GlobalUnlock(h);
                IStream* stream = nullptr;
                if (FAILED(::CreateStreamOnHGlobal(h, TRUE, &stream))) {
                    ::GlobalFree(h);
                    return E_FAIL;
                }
                med->tymed = TYMED_ISTREAM;
                med->pstm = stream;
                med->pUnkForRelease = nullptr;
                return S_OK;
            }
        }

        CLIPFORMAT cfCustom =
            (CLIPFORMAT)::RegisterClipboardFormatW(L"Chromium Web Custom MIME Data Format");
        if (fmt->cfFormat == cfCustom && !custom_.empty() && (fmt->tymed & TYMED_HGLOBAL)) {
            HGLOBAL h = ::GlobalAlloc(GMEM_MOVEABLE, custom_.size());
            if (!h) return E_OUTOFMEMORY;
            void* p = ::GlobalLock(h);
            if (!custom_.empty()) std::memcpy(p, custom_.data(), custom_.size());
            ::GlobalUnlock(h);
            med->tymed = TYMED_HGLOBAL;
            med->hGlobal = h;
            med->pUnkForRelease = nullptr;
            return S_OK;
        }
        return DV_E_FORMATETC;
    }

    HRESULT STDMETHODCALLTYPE GetDataHere(FORMATETC*, STGMEDIUM*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE QueryGetData(FORMATETC* fmt) override {
        if (!fmt) return E_INVALIDARG;
        CLIPFORMAT cfFgd = (CLIPFORMAT)::RegisterClipboardFormatW(L"FileGroupDescriptorW");
        CLIPFORMAT cfFc = (CLIPFORMAT)::RegisterClipboardFormatW(L"FileContents");
        if (fmt->cfFormat == cfFgd || fmt->cfFormat == cfFc) return S_OK;
        return DV_E_FORMATETC;
    }
    HRESULT STDMETHODCALLTYPE GetCanonicalFormatEtc(FORMATETC*, FORMATETC* out) override {
        if (out) out->ptd = nullptr;
        return E_NOTIMPL;
    }
    HRESULT STDMETHODCALLTYPE SetData(FORMATETC*, STGMEDIUM*, BOOL) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE EnumFormatEtc(DWORD, IEnumFORMATETC** out) override {
        if (out) *out = nullptr;
        return E_NOTIMPL;
    }
    HRESULT STDMETHODCALLTYPE DAdvise(FORMATETC*, DWORD, IAdviseSink*, DWORD*) override {
        return E_NOTIMPL;
    }
    HRESULT STDMETHODCALLTYPE DUnadvise(DWORD) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE EnumDAdvise(IEnumSTATDATA**) override { return E_NOTIMPL; }

private:
    LONG refs_ = 1;
    std::vector<Blob> blobs_;
    bool perIndex_;
    bool contents_ = true;
    std::vector<uint8_t> custom_;
};

DropPayload RunDrop(FakeData* data) {
    DropPayload captured;
    auto* target = new DropTarget(
        [] {}, [] {},
        [&captured](DropPayload p) { captured = std::move(p); });
    DWORD effect = 0;
    POINTL pt{0, 0};
    HRESULT hr = target->Drop(data, 0, pt, &effect);
    std::printf("  hr=0x%08lx effect=%lu\n", (unsigned long)hr, (unsigned long)effect);
    target->Detach();
    target->Release();
    return captured;
}

void Report(const char* label, const DropPayload& p) {
    std::printf("%s\n", label);
    std::printf("  files=%d virtual=%d textLen=%d\n", (int)p.files.size(),
                (int)p.virtualFiles.size(), (int)p.text.size());
    for (const auto& [name, bytes] : p.virtualFiles) {
        std::printf("  - '%s' %d bytes\n", core::WideToUtf8(name).c_str(), (int)bytes.size());
    }
    if (!p.text.empty()) {
        std::printf("  text: '%s'\n", core::WideToUtf8(p.text).c_str());
    }
    if (!p.textNotes.empty()) {
        std::printf("  notes: '%s'\n", core::WideToUtf8(p.textNotes).c_str());
    }
    for (const auto& m : p.mails) {
        std::printf("  mail: '%s' id='%s'\n", core::WideToUtf8(m.subject).c_str(),
                    core::WideToUtf8(m.itemId).c_str());
    }
}

}  // namespace

int main() {
    ::SetConsoleOutputCP(CP_UTF8);

    std::vector<Blob> blobs = {
        {L"Strato service window completed.eml",
         "From: claudia@hpc.dk\r\nSubject: Strato service window completed\r\n\r\nbody\r\n"},
        {L"Second mail.eml", "From: a@b.c\r\nSubject: Second mail\r\n\r\nhi\r\n"},
    };

    std::printf("Chromium / New Outlook (FileContents per lindex):\n");
    {
        FakeData* data = new FakeData(blobs, true);
        Report(" result:", RunDrop(data));
        data->Release();
    }

    std::printf("\nClassic Outlook (concatenated lindex -1):\n");
    {
        FakeData* data = new FakeData(blobs, false);
        Report(" result:", RunDrop(data));
        data->Release();
    }

    std::printf("\nDescriptor only (no FileContents):\n");
    {
        FakeData* data = new FakeData(blobs, true, false);
        Report(" result:", RunDrop(data));
        data->Release();
    }

    std::printf("\nNew Outlook custom payload (maillistrow JSON):\n");
    {
        FakeData* data = new FakeData({}, true, false);
        data->SetOutlookPayload(
            L"maillistrow",
            L"{\"itemType\":\"maillistrow\",\"subjects\":[\"Strato service window completed\","
            L"\"Exam\"],\"itemIds\":[\"ID1\",\"ID2\"],"
            L"\"mailboxInfos\":[{\"mailboxSmtpAddress\":\"erosen22@student.aau.dk\"}]}");
        Report(" result:", RunDrop(data));
        data->Release();
    }
    return 0;
}
