#define WIN32_LEAN_AND_MEAN
#define _WIN32_WINNT 0x0a00
#include <windows.h>
#include <msctf.h>
#include <algorithm>
#include <new>
#include <wchar.h>
#include "code_table.h"

namespace {
constexpr CLSID clsid = {0x61302b90, 0xa047, 0x46fe, {0x82, 0x5c, 0x2c, 0x17, 0x77, 0xcb, 0x13, 0xf3}};
constexpr GUID profile = {0x0758e4ad, 0x12d1, 0x405e, {0xb1, 0xcb, 0x44, 0x0d, 0x5f, 0x09, 0x92, 0xd8}};
constexpr LANGID language = MAKELANGID(LANG_CHINESE, SUBLANG_CHINESE_SIMPLIFIED);
constexpr wchar_t name[] = L"FlyCode Prototype";
HINSTANCE module;
LONG server_refs;

class ServerReference {
public:
    ServerReference() { InterlockedIncrement(&server_refs); }
    ~ServerReference() { InterlockedDecrement(&server_refs); }
};

template<class T>
class ComPtr {
    T* ptr_ = nullptr;
public:
    ComPtr() = default;
    ComPtr(const ComPtr&) = delete;
    ComPtr& operator=(const ComPtr&) = delete;
    ~ComPtr() { reset(); }
    T* get() const { return ptr_; }
    T* operator->() const { return ptr_; }
    T** out() { reset(); return &ptr_; }
    void reset() {
        T* old = ptr_;
        ptr_ = nullptr;
        if (old) old->Release();
    }
};

template<class T>
HRESULT Advise(IUnknown* object, T* sink, DWORD* cookie) {
    ComPtr<ITfSource> source;
    HRESULT hr = object->QueryInterface(IID_PPV_ARGS(source.out()));
    if (FAILED(hr)) return hr;
    return source->AdviseSink(__uuidof(T), sink, cookie);
}

void Unadvise(IUnknown* object, DWORD& cookie) {
    if (cookie == TF_INVALID_COOKIE) return;
    DWORD old = cookie;
    cookie = TF_INVALID_COOKIE;
    ComPtr<ITfSource> source;
    if (SUCCEEDED(object->QueryInterface(IID_PPV_ARGS(source.out())))) source->UnadviseSink(old);
}

bool SameContext(ITfContext* first, ITfContext* second) {
    if (first == second) return true;
    if (!first || !second) return false;
    ComPtr<IUnknown> a, b;
    return SUCCEEDED(first->QueryInterface(IID_PPV_ARGS(a.out()))) &&
           SUCCEEDED(second->QueryInterface(IID_PPV_ARGS(b.out()))) && a.get() == b.get();
}

class Commit final : public ITfEditSession {
    ServerReference server_;
    ULONG refs_ = 1;
    ITfContext* context_;
    const wchar_t* text_;
public:
    Commit(ITfContext* context, const wchar_t* text) : context_(context), text_(text) {
        context_->AddRef();
    }
    ~Commit() { context_->Release(); }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** out) override {
        *out = nullptr;
        if (iid != IID_IUnknown && iid != __uuidof(ITfEditSession)) return E_NOINTERFACE;
        *out = static_cast<ITfEditSession*>(this);
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs_; }
    ULONG STDMETHODCALLTYPE Release() override {
        ULONG remaining = --refs_;
        if (!remaining) delete this;
        return remaining;
    }
    HRESULT STDMETHODCALLTYPE DoEditSession(TfEditCookie cookie) override {
        ComPtr<ITfInsertAtSelection> insert;
        HRESULT hr = context_->QueryInterface(IID_PPV_ARGS(insert.out()));
        if (FAILED(hr)) return hr;
        ComPtr<ITfRange> inserted;
        hr = insert->InsertTextAtSelection(cookie, 0, text_, static_cast<LONG>(wcslen(text_)), inserted.out());
        if (SUCCEEDED(hr) && inserted.get() && SUCCEEDED(inserted->Collapse(cookie, TF_ANCHOR_END))) {
            TF_SELECTION selection = {inserted.get(), {TF_AE_NONE, FALSE}};
            context_->SetSelection(cookie, 1, &selection);
        }
        return hr;
    }
};

class TextService final : public ITfTextInputProcessor, public ITfKeyEventSink,
                          public ITfThreadMgrEventSink, public ITfTextEditSink {
    ServerReference server_;
    ULONG refs_ = 1;
    ComPtr<ITfThreadMgr> manager_;
    ComPtr<ITfKeystrokeMgr> keys_;
    ComPtr<ITfContext> context_;
    TfClientId client_ = 0;
    DWORD manager_cookie_ = TF_INVALID_COOKIE;
    DWORD edit_cookie_ = TF_INVALID_COOKIE;
    bool keys_advised_ = false;
    HWND popup_ = nullptr;
    HWND input_window_ = nullptr;
    wchar_t code_[5] = {};
    unsigned length_ = 0;
    CodeTable table_;
    bool table_error_ = false;
    size_t page_ = 0;
    static constexpr size_t page_size = 3;

    void LoadTable() {
        table_error_ = true;
        wchar_t path[MAX_PATH];
        DWORD length = GetModuleFileNameW(module, path, ARRAYSIZE(path));
        if (!length || length >= ARRAYSIZE(path)) return;
        try {
            table_error_ = !table_.Load(std::filesystem::path(path).parent_path().parent_path() / L"flypy.tsv");
        } catch (const std::bad_alloc&) {
            // Keep the previously loaded table available.
        }
    }

    void Cancel() {
        length_ = 0;
        page_ = 0;
        code_[0] = 0;
        input_window_ = nullptr;
        if (popup_) {
            ShowWindow(popup_, SW_HIDE);
            SetWindowTextW(popup_, L"");
        }
        Unadvise(context_.get(), edit_cookie_);
        context_.reset();
    }

    static GUITHREADINFO GuiInfo() {
        GUITHREADINFO info = {};
        info.cbSize = sizeof(info);
        GetGUIThreadInfo(GetCurrentThreadId(), &info);
        return info;
    }

    const wchar_t* Candidate(size_t index) const {
        const auto* candidates = table_.Find(code_);
        size_t offset = page_ * page_size + index;
        return candidates && offset < candidates->size() ? (*candidates)[offset].c_str() : nullptr;
    }

    void ShowCandidates() {
        if (!popup_) {
            popup_ = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_TOPMOST,
                                     L"STATIC", L"", WS_POPUP | WS_BORDER | SS_CENTER | SS_NOPREFIX,
                                     0, 0, 0, 0, nullptr, nullptr, module, nullptr);
            if (!popup_) return;
            SendMessageW(popup_, WM_SETFONT, reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)), FALSE);
        }

        wchar_t line[256];
        const auto* candidates = table_.Find(code_);
        size_t pages = candidates ? (candidates->size() + page_size - 1) / page_size : 0;
        swprintf(line, ARRAYSIZE(line), L"%ls%ls", code_, table_error_ ? L"    码表读取失败" : L"");
        if (pages > 1) {
            size_t used = wcslen(line);
            swprintf(line + used, ARRAYSIZE(line) - used, L"    %zu/%zu", page_ + 1, pages);
        }
        if (!pages) wcscat(line, L"\n无候选");
        for (size_t index = 0; index < page_size; ++index) {
            const wchar_t* candidate = Candidate(index);
            if (!candidate) break;
            size_t used = wcslen(line);
            swprintf(line + used, ARRAYSIZE(line) - used, L"\n%zu. %.20ls%ls", index + 1, candidate,
                     wcslen(candidate) > 20 ? L"…" : L"");
        }
        SetWindowTextW(popup_, line);

        constexpr int width = 420, height = 80;
        GUITHREADINFO info = GuiInfo();
        POINT point = {};
        if (info.hwndCaret) {
            point = {info.rcCaret.left, info.rcCaret.bottom + 4};
            ClientToScreen(info.hwndCaret, &point);
        } else {
            // shortcut: 无 Win32 插入光标时贴近应用窗口底边, 实测需要精确跟随时再读取 TSF 位置.
            RECT window = {};
            if (GetWindowRect(GetAncestor(info.hwndFocus, GA_ROOT), &window)) {
                point = {window.right - width - 12, window.bottom - height - 30};
            } else {
                GetCursorPos(&point);
            }
        }
        MONITORINFO monitor = {};
        monitor.cbSize = sizeof(monitor);
        if (GetMonitorInfoW(MonitorFromPoint(point, MONITOR_DEFAULTTONEAREST), &monitor)) {
            const RECT& work = monitor.rcWork;
            point.x = std::max(work.left, std::min(point.x, work.right - width));
            point.y = std::max(work.top, std::min(point.y, work.bottom - height));
        }
        SetWindowPos(popup_, HWND_TOPMOST, point.x, point.y, width, height, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    }

    bool OwnsKey(ITfContext* context, WPARAM key) const {
        if (!context || GetKeyState(VK_CONTROL) < 0 || GetKeyState(VK_MENU) < 0 ||
            GetKeyState(VK_LWIN) < 0 || GetKeyState(VK_RWIN) < 0 || GetKeyState(VK_SHIFT) < 0) return false;
        if (key == VK_F5) return true;
        if (key >= 'A' && key <= 'Z') return (GetKeyState(VK_CAPITAL) & 1) == 0;
        return length_ && SameContext(context_.get(), context) && input_window_ == GuiInfo().hwndFocus &&
               (key == VK_BACK || key == VK_ESCAPE || key == VK_SPACE || key == VK_PRIOR || key == VK_NEXT || (key >= '1' && key <= '3'));
    }

    bool CommitCandidate(ITfContext* context, unsigned index) {
        const wchar_t* text = Candidate(index);
        if (!text) return false;

        ComPtr<ITfDocumentMgr> document;
        ComPtr<ITfContext> top;
        if (FAILED(manager_->GetFocus(document.out())) || !document.get() ||
            FAILED(document->GetTop(top.out())) || !SameContext(context, top.get())) {
            Cancel();
            return false;
        }
        auto* session = new (std::nothrow) Commit(context, text);
        if (!session) return false;
        HRESULT edit_result = E_FAIL;
        HRESULT hr = context->RequestEditSession(client_, session, TF_ES_SYNC | TF_ES_READWRITE, &edit_result);
        session->Release();
        if (hr != S_OK || edit_result != S_OK) return false;
        Cancel();
        return true;
    }

public:
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** out) override {
        *out = nullptr;
        if (iid == IID_IUnknown || iid == __uuidof(ITfTextInputProcessor)) {
            *out = static_cast<ITfTextInputProcessor*>(this);
        } else if (iid == __uuidof(ITfKeyEventSink)) {
            *out = static_cast<ITfKeyEventSink*>(this);
        } else if (iid == __uuidof(ITfThreadMgrEventSink)) {
            *out = static_cast<ITfThreadMgrEventSink*>(this);
        } else if (iid == __uuidof(ITfTextEditSink)) {
            *out = static_cast<ITfTextEditSink*>(this);
        } else {
            return E_NOINTERFACE;
        }
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs_; }
    ULONG STDMETHODCALLTYPE Release() override {
        ULONG remaining = --refs_;
        if (!remaining) delete this;
        return remaining;
    }

    HRESULT STDMETHODCALLTYPE Activate(ITfThreadMgr* manager, TfClientId client) override {
        manager->AddRef();
        *manager_.out() = manager;
        client_ = client;
        HRESULT hr = Advise<ITfThreadMgrEventSink>(manager, this, &manager_cookie_);
        if (SUCCEEDED(hr)) hr = manager->QueryInterface(IID_PPV_ARGS(keys_.out()));
        if (SUCCEEDED(hr)) hr = keys_->AdviseKeyEventSink(client, this, TRUE);
        if (FAILED(hr)) Deactivate();
        else {
            keys_advised_ = true;
            LoadTable();
        }
        return hr;
    }
    HRESULT STDMETHODCALLTYPE Deactivate() override {
        Cancel();
        if (popup_) {
            DestroyWindow(popup_);
            popup_ = nullptr;
        }
        if (keys_advised_) {
            keys_advised_ = false;
            keys_->UnadviseKeyEventSink(client_);
        }
        Unadvise(manager_.get(), manager_cookie_);
        keys_.reset();
        manager_.reset();
        client_ = 0;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE OnSetFocus(BOOL foreground) override {
        if (!foreground) Cancel();
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnSetFocus(ITfDocumentMgr*, ITfDocumentMgr*) override {
        Cancel();
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnInitDocumentMgr(ITfDocumentMgr*) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnUninitDocumentMgr(ITfDocumentMgr*) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnPushContext(ITfContext*) override {
        Cancel();
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnPopContext(ITfContext* context) override {
        if (SameContext(context_.get(), context)) Cancel();
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnEndEdit(ITfContext* context, TfEditCookie, ITfEditRecord* record) override {
        BOOL changed = FALSE;
        if (length_ && SameContext(context_.get(), context) &&
            SUCCEEDED(record->GetSelectionStatus(&changed)) && changed) Cancel();
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnTestKeyDown(ITfContext* context, WPARAM key, LPARAM, BOOL* eaten) override {
        *eaten = OwnsKey(context, key);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnKeyDown(ITfContext* context, WPARAM key, LPARAM, BOOL* eaten) override {
        *eaten = OwnsKey(context, key);
        if (!*eaten) {
            if (key == VK_RETURN || key == VK_TAB || key == VK_LEFT || key == VK_RIGHT ||
                key == VK_UP || key == VK_DOWN) Cancel();
            return S_OK;
        }
        if (key == VK_F5) {
            LoadTable();
            if (length_) {
                page_ = 0;
                ShowCandidates();
            }
        } else if (key == VK_ESCAPE) {
            Cancel();
        } else if (key == VK_PRIOR || key == VK_NEXT) {
            if (key == VK_PRIOR && page_) --page_;
            if (key == VK_NEXT) {
                const auto* candidates = table_.Find(code_);
                if (candidates && (page_ + 1) * page_size < candidates->size()) ++page_;
            }
            ShowCandidates();
        } else if (key == VK_BACK) {
            code_[--length_] = 0;
            page_ = 0;
            if (length_) ShowCandidates();
            else Cancel();
        } else if (key == VK_SPACE || (key >= '1' && key <= '3')) {
            // Keep the buffer available for correction when a candidate cannot be submitted.
            CommitCandidate(context, key == VK_SPACE ? 0 : static_cast<unsigned>(key - '1'));
        } else {
            HWND window = GuiInfo().hwndFocus;
            if (length_ == ARRAYSIZE(code_) - 1 || !SameContext(context_.get(), context) ||
                input_window_ != window) Cancel();
            if (!length_) {
                context->AddRef();
                *context_.out() = context;
                input_window_ = window;
                Advise<ITfTextEditSink>(context, this, &edit_cookie_);
            }
            page_ = 0;
            code_[length_++] = static_cast<wchar_t>(key - 'A' + 'a');
            code_[length_] = 0;
            if (length_ == ARRAYSIZE(code_) - 1) {
                const auto* candidates = table_.Find(code_);
                if (candidates && candidates->size() == 1 && CommitCandidate(context, 0)) return S_OK;
            }
            if (length_) ShowCandidates();
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnTestKeyUp(ITfContext*, WPARAM, LPARAM, BOOL* eaten) override {
        *eaten = FALSE;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnKeyUp(ITfContext*, WPARAM, LPARAM, BOOL* eaten) override {
        *eaten = FALSE;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnPreservedKey(ITfContext*, REFGUID, BOOL* eaten) override {
        *eaten = FALSE;
        return S_OK;
    }
};

class Factory final : public IClassFactory {
    ServerReference server_;
    LONG refs_ = 1;
public:
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** out) override {
        *out = nullptr;
        if (iid != IID_IUnknown && iid != IID_IClassFactory) return E_NOINTERFACE;
        *out = static_cast<IClassFactory*>(this);
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&refs_); }
    ULONG STDMETHODCALLTYPE Release() override {
        ULONG remaining = InterlockedDecrement(&refs_);
        if (!remaining) delete this;
        return remaining;
    }
    HRESULT STDMETHODCALLTYPE CreateInstance(IUnknown* outer, REFIID iid, void** out) override {
        *out = nullptr;
        if (outer) return CLASS_E_NOAGGREGATION;
        auto* service = new (std::nothrow) TextService;
        if (!service) return E_OUTOFMEMORY;
        HRESULT hr = service->QueryInterface(iid, out);
        service->Release();
        return hr;
    }
    HRESULT STDMETHODCALLTYPE LockServer(BOOL lock) override {
        if (lock) InterlockedIncrement(&server_refs);
        else InterlockedDecrement(&server_refs);
        return S_OK;
    }
};

constexpr wchar_t registry_key[] = L"Software\\Classes\\CLSID\\{61302B90-A047-46FE-825C-2C1777CB13F3}";
constexpr wchar_t inproc_key[] = L"Software\\Classes\\CLSID\\{61302B90-A047-46FE-825C-2C1777CB13F3}\\InprocServer32";

HRESULT RegisterCom() {
    wchar_t path[MAX_PATH];
    DWORD length = GetModuleFileNameW(module, path, ARRAYSIZE(path));
    if (!length) return HRESULT_FROM_WIN32(GetLastError());
    if (length == ARRAYSIZE(path)) return HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER);
    HKEY key;
    LSTATUS status = RegCreateKeyExW(HKEY_LOCAL_MACHINE, inproc_key, 0, nullptr, 0,
                                    KEY_SET_VALUE, nullptr, &key, nullptr);
    if (status != ERROR_SUCCESS) return HRESULT_FROM_WIN32(status);
    status = RegSetValueExW(key, nullptr, 0, REG_SZ, reinterpret_cast<const BYTE*>(path),
                            (length + 1) * sizeof(wchar_t));
    if (status == ERROR_SUCCESS) {
        constexpr wchar_t apartment[] = L"Apartment";
        status = RegSetValueExW(key, L"ThreadingModel", 0, REG_SZ,
                                reinterpret_cast<const BYTE*>(apartment), sizeof(apartment));
    }
    RegCloseKey(key);
    return HRESULT_FROM_WIN32(status);
}

HRESULT UpdateTsf(bool install) {
    ComPtr<ITfInputProcessorProfileMgr> profiles;
    HRESULT hr = CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_PPV_ARGS(profiles.out()));
    if (FAILED(hr)) return hr;
    ComPtr<ITfCategoryMgr> categories;
    HRESULT category_hr = CoCreateInstance(CLSID_TF_CategoryMgr, nullptr, CLSCTX_INPROC_SERVER,
                                           IID_PPV_ARGS(categories.out()));
    if (!install) {
        HRESULT profile_hr = profiles->UnregisterProfile(clsid, language, profile, 0);
        if (SUCCEEDED(category_hr)) category_hr = categories->UnregisterCategory(clsid, GUID_TFCAT_TIP_KEYBOARD, clsid);
        return FAILED(profile_hr) ? profile_hr : category_hr;
    }
    if (FAILED(category_hr)) return category_hr;
    hr = categories->RegisterCategory(clsid, GUID_TFCAT_TIP_KEYBOARD, clsid);
    if (SUCCEEDED(hr)) {
        hr = profiles->RegisterProfile(clsid, language, profile, name, ARRAYSIZE(name) - 1,
                                       L"", 0, 0, nullptr, 0, FALSE, 0);
    }
    return hr;
}
} // namespace

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) module = instance;
    return TRUE;
}

extern "C" __declspec(dllexport) HRESULT WINAPI DllGetClassObject(REFCLSID requested, REFIID iid, void** out) {
    *out = nullptr;
    if (requested != clsid) return CLASS_E_CLASSNOTAVAILABLE;
    auto* factory = new (std::nothrow) Factory;
    if (!factory) return E_OUTOFMEMORY;
    HRESULT hr = factory->QueryInterface(iid, out);
    factory->Release();
    return hr;
}

extern "C" __declspec(dllexport) HRESULT WINAPI DllCanUnloadNow() {
    return InterlockedCompareExchange(&server_refs, 0, 0) ? S_FALSE : S_OK;
}

extern "C" __declspec(dllexport) HRESULT WINAPI DllRegisterServer() {
    HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(hr)) return hr;
    hr = RegisterCom();
    if (SUCCEEDED(hr)) {
        hr = UpdateTsf(true);
        if (FAILED(hr)) UpdateTsf(false);
    }
    if (FAILED(hr)) RegDeleteTreeW(HKEY_LOCAL_MACHINE, registry_key);
    CoUninitialize();
    return hr;
}

extern "C" __declspec(dllexport) HRESULT WINAPI DllUnregisterServer() {
    HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(hr)) return hr;
    hr = UpdateTsf(false);
    CoUninitialize();
    LSTATUS status = RegDeleteTreeW(HKEY_LOCAL_MACHINE, registry_key);
    if (status != ERROR_SUCCESS && status != ERROR_FILE_NOT_FOUND) return HRESULT_FROM_WIN32(status);
    return hr;
}
