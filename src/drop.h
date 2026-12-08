// drop.h - OLE drop target: real files (.eml/.msg via CF_HDROP) from New Outlook / Explorer,
// virtual files from Classic Outlook (FileGroupDescriptorW + FileContents), and plain text.
#pragma once

#include "core.h"

struct DroppedMail {
    std::wstring subject;
    std::wstring itemId;
};

struct DropPayload {
    std::vector<std::wstring> files;                          // real on-disk paths
    std::vector<std::pair<std::wstring, std::vector<uint8_t>>> virtualFiles;  // name + bytes
    std::vector<DroppedMail> mails;                           // New Outlook row metadata
    std::wstring text;
    std::wstring textNotes;
    bool fromOutlook = false;
    bool empty() const {
        return files.empty() && virtualFiles.empty() && text.empty() && mails.empty();
    }
};

class DropTarget : public IDropTarget {
public:
    using EnterFn = std::function<void()>;
    using LeaveFn = std::function<void()>;
    using DropFn = std::function<void(DropPayload)>;

    DropTarget(EnterFn onEnter, LeaveFn onLeave, DropFn onDrop);
    ~DropTarget();

    bool Attach(HWND hwnd);
    void Detach();

    // IUnknown
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override;
    ULONG STDMETHODCALLTYPE AddRef() override;
    ULONG STDMETHODCALLTYPE Release() override;

    // IDropTarget
    HRESULT STDMETHODCALLTYPE DragEnter(IDataObject* obj, DWORD keys, POINTL pt, DWORD* effect) override;
    HRESULT STDMETHODCALLTYPE DragOver(DWORD keys, POINTL pt, DWORD* effect) override;
    HRESULT STDMETHODCALLTYPE DragLeave() override;
    HRESULT STDMETHODCALLTYPE Drop(IDataObject* obj, DWORD keys, POINTL pt, DWORD* effect) override;

private:
    static DropPayload Extract(IDataObject* obj);

    LONG refs_ = 1;
    HWND hwnd_ = nullptr;
    EnterFn onEnter_;
    LeaveFn onLeave_;
    DropFn onDrop_;
    bool entered_ = false;
    DropPayload cached_;
    bool hasCache_ = false;
};
