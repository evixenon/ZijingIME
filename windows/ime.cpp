#define WIN32_LEAN_AND_MEAN
#define _WIN32_WINNT 0x0a00
#include "installed_table.h"
#include <windows.h>
#include <msctf.h>
#include <initguid.h>
#include <inputscope.h>
#include <olectl.h>
#include <algorithm>
#include <memory>
#include <new>
#include <optional>
#include <cstdio>
#include <wchar.h>
#include "candidate_window.h"
#include "mode_indicator.h"

#ifndef ZIJING_BUILD_VERSION
#define ZIJING_BUILD_VERSION L"local " __DATE__ L" " __TIME__
#endif

namespace {
constexpr CLSID clsid = {0x6be772bc, 0x05d0, 0x4beb, {0x96, 0x70, 0xff, 0xbc, 0x44, 0x6f, 0x8d, 0x6b}};
constexpr GUID profile = {0x4707287c, 0xc2a6, 0x4b48, {0xbc, 0xf1, 0x45, 0x37, 0x6a, 0x7d, 0x65, 0xde}};
constexpr LANGID language = MAKELANGID(LANG_CHINESE, SUBLANG_CHINESE_SIMPLIFIED);
constexpr wchar_t name[] = L"字径 · Zijing IME";
constexpr wchar_t build_version[] = L"Zijing IME " ZIJING_BUILD_VERSION;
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

bool ProtectedScope(ITfContext* context, TfEditCookie cookie) {
    ComPtr<ITfReadOnlyProperty> property;
    if (FAILED(context->GetAppProperty(GUID_PROP_INPUTSCOPE, property.out())) || !property.get()) return false;
    TF_SELECTION selection = {};
    ULONG fetched = 0;
    if (FAILED(context->GetSelection(cookie, TF_DEFAULT_SELECTION, 1, &selection, &fetched)) || !fetched) return true;
    ComPtr<ITfRange> range;
    *range.out() = selection.range;
    VARIANT value = {};
    bool sensitive = false;
    if (SUCCEEDED(property->GetValue(cookie, range.get(), &value)) && value.vt == VT_UNKNOWN && value.punkVal) {
        ComPtr<ITfInputScope> scope;
        if (SUCCEEDED(value.punkVal->QueryInterface(IID_PPV_ARGS(scope.out())))) {
            InputScope* scopes = nullptr;
            UINT count = 0;
            if (SUCCEEDED(scope->GetInputScopes(&scopes, &count))) {
                for (UINT i = 0; i < count; ++i) {
                    if (scopes[i] == IS_PASSWORD || scopes[i] == IS_PRIVATE ||
                        scopes[i] == IS_NUMERIC_PASSWORD || scopes[i] == IS_NUMERIC_PIN) sensitive = true;
                }
            }
            CoTaskMemFree(scopes);
        }
    }
    VariantClear(&value);
    return sensitive;
}

class EditSession : public ITfEditSession {
    ServerReference server_;
    ULONG refs_ = 1;
protected:
    ITfContext* context_;
public:
    explicit EditSession(ITfContext* context) : context_(context) { context_->AddRef(); }
    virtual ~EditSession() { context_->Release(); }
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
};

class ScopeCheck final : public EditSession {
public:
    using EditSession::EditSession;
    HRESULT STDMETHODCALLTYPE DoEditSession(TfEditCookie cookie) override {
        return ProtectedScope(context_, cookie) ? E_ACCESSDENIED : S_OK;
    }
};

class CaretPosition final : public EditSession {
public:
    using EditSession::EditSession;
    RECT rect = {};

    HRESULT STDMETHODCALLTYPE DoEditSession(TfEditCookie cookie) override {
        ComPtr<ITfContextView> view;
        HRESULT hr = context_->GetActiveView(view.out());
        if (FAILED(hr)) return hr;
        TF_SELECTION selection = {};
        ULONG fetched = 0;
        hr = context_->GetSelection(cookie, TF_DEFAULT_SELECTION, 1, &selection, &fetched);
        if (FAILED(hr) || !fetched) return E_FAIL;
        ComPtr<ITfRange> range;
        *range.out() = selection.range;
        hr = range->Collapse(cookie, selection.style.ase == TF_AE_START ? TF_ANCHOR_START : TF_ANCHOR_END);
        if (FAILED(hr)) return hr;
        BOOL clipped = FALSE;
        return view->GetTextExt(cookie, range.get(), &rect, &clipped);
    }
};

class Commit final : public EditSession {
    std::wstring text_;
    const unsigned& epoch_;
    unsigned original_epoch_;
    HWND window_;
    bool blocked_ = false;

    bool TargetChanged() const {
        GUITHREADINFO info = {};
        info.cbSize = sizeof(info);
        GetGUIThreadInfo(GetCurrentThreadId(), &info);
        return epoch_ != original_epoch_ || info.hwndFocus != window_;
    }
public:
    Commit(ITfContext* context, const wchar_t* text, const unsigned& epoch, HWND window)
        : EditSession(context), text_(text), epoch_(epoch), original_epoch_(epoch), window_(window) {}
    bool Blocked() const { return blocked_; }
    HRESULT STDMETHODCALLTYPE DoEditSession(TfEditCookie cookie) override {
        if (ProtectedScope(context_, cookie) || TargetChanged()) {
            blocked_ = true;
            return E_ACCESSDENIED;
        }
        ComPtr<ITfInsertAtSelection> insert;
        HRESULT hr = context_->QueryInterface(IID_PPV_ARGS(insert.out()));
        if (FAILED(hr)) return hr;
        ComPtr<ITfRange> inserted;
        hr = insert->InsertTextAtSelection(cookie, 0, text_.c_str(), static_cast<LONG>(text_.size()), inserted.out());
        if (SUCCEEDED(hr) && inserted.get() && SUCCEEDED(inserted->Collapse(cookie, TF_ANCHOR_END))) {
            TF_SELECTION selection = {inserted.get(), {TF_AE_NONE, FALSE}};
            context_->SetSelection(cookie, 1, &selection);
        }
        return hr;
    }
};

class TextService;

class ModeIndicator final : public ITfLangBarItemButton, public ITfSource {
    ServerReference server_;
    ULONG refs_ = 1;
    TextService* service_;
    bool chinese_;
    bool visible_ = true;
    ComPtr<ITfLangBarItemSink> sink_;
    const wchar_t* Label() const { return chinese_ ? L"中" : L"英"; }
    static constexpr DWORD update_content = 0x00000007; // TF_LBI_ICON | TF_LBI_TEXT | TF_LBI_TOOLTIP
    static constexpr DWORD update_status = 0x00010000; // TF_LBI_STATUS
    static constexpr DWORD tray_button = 0x00030002; // TF_LBI_STYLE_BTN_BUTTON | TF_LBI_STYLE_BTN_MENU | TF_LBI_STYLE_SHOWNINTRAY
    static constexpr UINT open_editor = 1;
    static constexpr wchar_t editor_label[] = L"码表编辑器";
    void ToggleMode();
    static constexpr DWORD hidden = 0x00000001; // TF_LBI_STATUS_HIDDEN

public:
    ModeIndicator(TextService& service, bool chinese) : service_(&service), chinese_(chinese) {}
    void DetachService() { service_ = nullptr; }
    void SetMode(bool chinese) {
        if (chinese_ == chinese) return;
        chinese_ = chinese;
        if (sink_.get()) sink_->OnUpdate(update_content);
    }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** out) override {
        static constexpr IID button = {0x28c7f1d0, 0xde25, 0x11d2, {0xaf, 0xdd, 0x00, 0x10, 0x5a, 0x27, 0x99, 0xb5}};
        *out = nullptr;
        if (iid == IID_IUnknown || iid == __uuidof(ITfLangBarItem) || iid == button) {
            *out = static_cast<ITfLangBarItemButton*>(this);
        } else if (iid == __uuidof(ITfSource)) {
            *out = static_cast<ITfSource*>(this);
        } else return E_NOINTERFACE;
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs_; }
    ULONG STDMETHODCALLTYPE Release() override {
        ULONG remaining = --refs_;
        if (!remaining) delete this;
        return remaining;
    }
    HRESULT STDMETHODCALLTYPE GetInfo(TF_LANGBARITEMINFO* info) override {
        *info = {};
        info->clsidService = clsid;
        info->guidItem = input_mode_item;
        info->dwStyle = tray_button;
        info->ulSort = 1;
        lstrcpyW(info->szDescription, name);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetStatus(DWORD* status) override {
        *status = visible_ ? 0 : hidden;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Show(BOOL show) override {
        visible_ = show != FALSE;
        if (sink_.get()) sink_->OnUpdate(update_status);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetTooltipString(BSTR* text) override {
        *text = SysAllocString(chinese_ ? L"字径 · 中文" : L"字径 · 英文");
        return *text ? S_OK : E_OUTOFMEMORY;
    }
    HRESULT STDMETHODCALLTYPE GetText(BSTR* text) override {
        *text = SysAllocString(Label());
        return *text ? S_OK : E_OUTOFMEMORY;
    }
    HRESULT STDMETHODCALLTYPE GetIcon(HICON* icon) override {
        *icon = nullptr;
        const int size = GetSystemMetrics(SM_CXSMICON);
        HDC dc = CreateCompatibleDC(nullptr);
        if (!dc) return E_OUTOFMEMORY;
        BITMAPINFO bitmap = {};
        bitmap.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bitmap.bmiHeader.biWidth = size;
        bitmap.bmiHeader.biHeight = -size;
        bitmap.bmiHeader.biPlanes = 1;
        bitmap.bmiHeader.biBitCount = 32;
        void* pixels = nullptr;
        HBITMAP color = CreateDIBSection(dc, &bitmap, DIB_RGB_COLORS, &pixels, nullptr, 0);
        HBITMAP mask = CreateBitmap(size, size, 1, 1, nullptr);
        if (color && mask) {
            HGDIOBJ previous = SelectObject(dc, mask);
            PatBlt(dc, 0, 0, size, size, BLACKNESS);
            SelectObject(dc, color);
            PatBlt(dc, 0, 0, size, size, BLACKNESS);
            HFONT font = CreateFontW(2 - size, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                     OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
                                     DEFAULT_PITCH, L"Microsoft YaHei UI");
            HGDIOBJ old_font = SelectObject(dc, font ? font : GetStockObject(DEFAULT_GUI_FONT));
            SetBkMode(dc, TRANSPARENT);
            SetTextColor(dc, RGB(255, 255, 255));
            RECT bounds = {0, 0, size, size};
            DrawTextW(dc, Label(), 1, &bounds, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            SelectObject(dc, old_font);
            if (font) DeleteObject(font);
            SelectObject(dc, previous);
            GdiFlush();
            const COLORREF ink = GetSysColor(COLOR_BTNTEXT);
            auto* argb = static_cast<DWORD*>(pixels);
            for (int i = 0; i < size * size; ++i) {
                DWORD alpha = argb[i] & 0xff;
                argb[i] = (alpha << 24) | ((GetRValue(ink) * alpha / 255) << 16) |
                          ((GetGValue(ink) * alpha / 255) << 8) | (GetBValue(ink) * alpha / 255);
            }
            ICONINFO info = {TRUE, 0, 0, mask, color};
            *icon = CreateIconIndirect(&info);
        }
        if (mask) DeleteObject(mask);
        if (color) DeleteObject(color);
        DeleteDC(dc);
        return *icon ? S_OK : E_OUTOFMEMORY;
    }
    HRESULT STDMETHODCALLTYPE OnClick(TfLBIClick click, POINT point, const RECT*) override {
        if (click == TF_LBI_CLK_LEFT) {
            ToggleMode();
            return S_OK;
        }
        if (click != TF_LBI_CLK_RIGHT) return S_OK;
        HWND owner = GetActiveWindow();
        if (!owner) owner = GetForegroundWindow();
        if (!owner) return E_FAIL;

        HMENU menu = CreatePopupMenu();
        if (!menu) return HRESULT_FROM_WIN32(GetLastError());
        if (!AppendMenuW(menu, MF_STRING, open_editor, editor_label)) {
            HRESULT result = HRESULT_FROM_WIN32(GetLastError());
            DestroyMenu(menu);
            return result;
        }
        UINT selected = TrackPopupMenuEx(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON,
                                         point.x, point.y, owner, nullptr);
        DestroyMenu(menu);
        return selected ? OnMenuSelect(selected) : S_OK;
    }
    HRESULT STDMETHODCALLTYPE InitMenu(ITfMenu* menu) override {
        return menu->AddMenuItem(open_editor, 0, nullptr, nullptr, editor_label,
                                 ARRAYSIZE(editor_label) - 1, nullptr);
    }
    HRESULT STDMETHODCALLTYPE OnMenuSelect(UINT id) override {
        if (id != open_editor) return E_INVALIDARG;
        try {
            wchar_t binary[MAX_PATH];
            DWORD length = GetModuleFileNameW(module, binary, ARRAYSIZE(binary));
            if (!length) return HRESULT_FROM_WIN32(GetLastError());
            if (length >= ARRAYSIZE(binary)) return HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER);

            auto editor = std::filesystem::path(binary).replace_filename(L"ZijingTableEditor.exe");
            STARTUPINFOW startup{};
            startup.cb = sizeof(startup);
            PROCESS_INFORMATION process{};
            if (!CreateProcessW(editor.c_str(), nullptr, nullptr, nullptr, FALSE, 0,
                                nullptr, nullptr, &startup, &process)) {
                DWORD error = GetLastError();
                auto message = std::wstring(L"无法打开码表编辑器。\n") + editor.wstring() +
                               L"\nWindows 错误 " + std::to_wstring(error);
                MessageBoxW(GetActiveWindow(), message.c_str(), name, MB_OK | MB_ICONERROR);
                return HRESULT_FROM_WIN32(error);
            }
            CloseHandle(process.hThread);
            CloseHandle(process.hProcess);
            return S_OK;
        } catch (const std::bad_alloc&) {
            return E_OUTOFMEMORY;
        }
    }
    HRESULT STDMETHODCALLTYPE AdviseSink(REFIID iid, IUnknown* unknown, DWORD* cookie) override {
        if (iid != __uuidof(ITfLangBarItemSink) || !unknown || !cookie) return E_INVALIDARG;
        if (sink_.get()) return CONNECT_E_ADVISELIMIT;
        HRESULT hr = unknown->QueryInterface(IID_PPV_ARGS(sink_.out()));
        if (SUCCEEDED(hr)) *cookie = 1;
        return hr;
    }
    HRESULT STDMETHODCALLTYPE UnadviseSink(DWORD cookie) override {
        if (cookie != 1 || !sink_.get()) return CONNECT_E_NOCONNECTION;
        sink_.reset();
        return S_OK;
    }
};

class TextService final : public ITfTextInputProcessor, public ITfKeyEventSink,
                          public ITfThreadMgrEventSink, public ITfTextEditSink, public ITfCompartmentEventSink {
    ServerReference server_;
    ULONG refs_ = 1;
    ComPtr<ITfThreadMgr> manager_;
    ComPtr<ITfKeystrokeMgr> keys_;
    ComPtr<ITfLangBarItemMgr> indicator_manager_;
    ComPtr<ModeIndicator> indicator_;
    ComPtr<ITfContext> context_;
    TfClientId client_ = 0;
    DWORD manager_cookie_ = TF_INVALID_COOKIE;
    DWORD edit_cookie_ = TF_INVALID_COOKIE;
    bool keys_advised_ = false;
    ComPtr<ITfCompartment> system_mode_;
    DWORD system_mode_cookie_ = TF_INVALID_COOKIE;
    bool system_open_ = false;
    CandidateWindow popup_;
    HWND input_window_ = nullptr;
    CodeTable table_;
    SearchTable search_;
    std::filesystem::path search_path_;
    InputState input_{table_};
    std::filesystem::path table_path_;
    std::optional<WIN32_FILE_ATTRIBUTE_DATA> table_stamp_;
    std::filesystem::path local_dir_;
    bool diagnostics_ = false;
    bool committing_ = false;
    unsigned target_epoch_ = 0;
    using CommitResult = InputState::CommitResult;

    void Log(const char* event, const char* result, HRESULT error) {
        if (!diagnostics_) return;
        HANDLE file = CreateFileW((local_dir_ / L"diagnostics.log").c_str(), FILE_APPEND_DATA,
                                  FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE) return;
        char line[128];
        int length = snprintf(line, sizeof(line), "%s %s 0x%08lx\r\n", event, result, static_cast<unsigned long>(error));
        DWORD written;
        WriteFile(file, line, static_cast<DWORD>(length), &written, nullptr);
        CloseHandle(file);
    }

    static bool SameTableStamp(const WIN32_FILE_ATTRIBUTE_DATA& first, const WIN32_FILE_ATTRIBUTE_DATA& second) {
        return CompareFileTime(&first.ftLastWriteTime, &second.ftLastWriteTime) == 0 &&
               CompareFileTime(&first.ftCreationTime, &second.ftCreationTime) == 0 &&
               first.nFileSizeHigh == second.nFileSizeHigh && first.nFileSizeLow == second.nFileSizeLow;
    }

    void LoadTable(bool force = true) {
        HRESULT result = E_FAIL;
        try {
            wchar_t path[MAX_PATH];
            if (table_path_.empty()) {
                DWORD length = GetModuleFileNameW(module, path, ARRAYSIZE(path));
                if (length && length < ARRAYSIZE(path)) {
                    table_path_ = InstalledTablePath(path);
                    search_path_ = InstalledSearchPath(path);
                }
            }
            if (force) {
                if (local_dir_.empty()) {
                    DWORD length = GetEnvironmentVariableW(L"LOCALAPPDATA", path, ARRAYSIZE(path));
                    if (length && length < ARRAYSIZE(path)) local_dir_ = std::filesystem::path(path) / L"ZijingIME";
                }
                if (!local_dir_.empty()) diagnostics_ = GetFileAttributesW((local_dir_ / L"diagnostics.on").c_str()) != INVALID_FILE_ATTRIBUTES;
            }
            WIN32_FILE_ATTRIBUTE_DATA stamp;
            if (GetFileAttributesExW(table_path_.c_str(), GetFileExInfoStandard, &stamp)) {
                if (!force && table_stamp_ && SameTableStamp(stamp, *table_stamp_)) return;
                // Hold a read handle while parsing to exclude in-place writers and replacements.
                HANDLE table_file = CreateFileW(table_path_.c_str(), GENERIC_READ, FILE_SHARE_READ,
                                                nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
                if (table_file != INVALID_HANDLE_VALUE) {
                    std::unique_ptr<void, decltype(&CloseHandle)> read_lock(table_file, CloseHandle);
                    if (table_.Load(table_path_, build_version)) {
                        table_stamp_ = stamp;
                        result = S_OK;
                        input_.ResetPage();
                    }
                }
            } else {
                table_stamp_.reset();
                if (!force) return;
            }
        } catch (const std::bad_alloc&) {
            result = E_OUTOFMEMORY;
        }
        Log("table_load", FAILED(result) ? "failed" : "ok", result);
    }

    void DetachTarget() {
        input_window_ = nullptr;
        popup_.Hide();
        if (context_.get()) Unadvise(context_.get(), edit_cookie_);
        context_.reset();
    }

    void Cancel() {
        ++target_epoch_;
        input_.Cancel();
        DetachTarget();
    }

    static GUITHREADINFO GuiInfo() {
        GUITHREADINFO info = {};
        info.cbSize = sizeof(info);
        GetGUIThreadInfo(GetCurrentThreadId(), &info);
        return info;
    }

    static RECT CandidateAnchor(ITfContext* context, TfClientId client, const GUITHREADINFO& gui, bool& above) {
        above = false;
        if (gui.hwndCaret) {
            RECT rect = gui.rcCaret;
            MapWindowPoints(gui.hwndCaret, nullptr, reinterpret_cast<POINT*>(&rect), 2);
            return rect;
        }
        if (context) {
            auto* session = new (std::nothrow) CaretPosition(context);
            if (session) {
                HRESULT result = E_FAIL;
                HRESULT hr = context->RequestEditSession(client, session, TF_ES_SYNC | TF_ES_READ, &result);
                const RECT rect = session->rect;
                session->Release();
                if (hr == S_OK && result == S_OK && rect.top < rect.bottom) return rect;
            }
        }
        RECT host = {};
        if (GetWindowRect(GetAncestor(gui.hwndFocus, GA_ROOT), &host)) {
            above = true;
            return {host.left + 16, host.bottom - 16, host.left + 16, host.bottom - 16};
        }
        POINT cursor = {};
        GetCursorPos(&cursor);
        return {cursor.x, cursor.y, cursor.x, cursor.y};
    }

    static bool ModifierHeld() {
        return GetKeyState(VK_CONTROL) < 0 || GetKeyState(VK_MENU) < 0 ||
               GetKeyState(VK_LWIN) < 0 || GetKeyState(VK_RWIN) < 0;
    }

    static bool ReloadKey(WPARAM key) {
        return key == VK_F12 && GetKeyState(VK_CONTROL) < 0 && GetKeyState(VK_LMENU) < 0 &&
               GetKeyState(VK_SHIFT) >= 0 && GetKeyState(VK_LWIN) >= 0 && GetKeyState(VK_RWIN) >= 0;
    }

    bool Protected(ITfContext* context, HWND window) {
        if (!context) return true;
        wchar_t klass[32] = {};
        if (GetClassNameW(window, klass, ARRAYSIZE(klass)) &&
            (_wcsicmp(klass, L"Edit") == 0 || _wcsnicmp(klass, L"RichEdit", 8) == 0) &&
            (GetWindowLongPtrW(window, GWL_STYLE) & ES_PASSWORD)) return true;
        TF_STATUS status = {};
        if (SUCCEEDED(context->GetStatus(&status)) && (status.dwDynamicFlags & TF_SD_READONLY)) return true;
        ComPtr<ITfCompartmentMgr> compartments;
        if (SUCCEEDED(context->QueryInterface(IID_PPV_ARGS(compartments.out())))) {
            for (const GUID* guid : {&GUID_COMPARTMENT_KEYBOARD_DISABLED, &GUID_COMPARTMENT_EMPTYCONTEXT}) {
                ComPtr<ITfCompartment> compartment;
                VARIANT value = {};
                const bool blocked = SUCCEEDED(compartments->GetCompartment(*guid, compartment.out())) &&
                    SUCCEEDED(compartment->GetValue(&value)) && value.vt == VT_I4 && value.lVal != 0;
                VariantClear(&value);
                if (blocked) return true;
            }
        }
        auto* check = new (std::nothrow) ScopeCheck(context);
        if (!check) return true;
        HRESULT result = E_FAIL;
        HRESULT hr = context->RequestEditSession(client_, check, TF_ES_SYNC | TF_ES_READ, &result);
        check->Release();
        return hr != S_OK || result != S_OK;
    }

    static bool SymbolKey(WPARAM key, bool shift) {
        return (key >= VK_OEM_1 && key <= VK_OEM_3) || (key >= VK_OEM_4 && key <= VK_OEM_8) ||
            key == VK_OEM_102 || (key >= VK_MULTIPLY && key <= VK_DIVIDE) ||
            (shift && key >= '0' && key <= '9');
    }

    enum class KeyAction { pass, handle, ignore, search, separate, page_up, page_down, commit_then_pass };

    KeyAction RouteKey(ITfContext* context, WPARAM key, bool test) {
        HWND window = GuiInfo().hwndFocus;
        if (input_.Pending() && (!SameContext(context_.get(), context) || input_window_ != window)) Cancel();
        const bool reload = ReloadKey(key);
        const bool shift = GetKeyState(VK_SHIFT) < 0;
        const bool shortcut = ModifierHeld();
        const bool chinese = input_.Chinese();
        const bool pending = chinese && input_.Pending();
        const bool chinese_key = chinese && !shortcut && !shift;
        const bool letter = chinese_key && key >= 'A' && key <= 'Z' && (GetKeyState(VK_CAPITAL) & 1) == 0;
        const bool pending_key = chinese_key && pending &&
            (key == VK_BACK || key == VK_RETURN || key == VK_SPACE || (key >= '1' && key <= '3'));
        KeyAction pending_action = KeyAction::pass;
        const bool symbol = pending && SymbolKey(key, shift);
        if (pending && !shortcut) {
            if ((!shift && (key == VK_PRIOR || key == VK_OEM_MINUS)) || key == VK_SUBTRACT)
                pending_action = KeyAction::page_up;
            else if ((!shift && key == VK_NEXT) || key == VK_OEM_PLUS || key == VK_ADD)
                pending_action = KeyAction::page_down;
            else if (!shift && key == VK_OEM_3)
                pending_action = KeyAction::search;
            else if (!shift && key == VK_OEM_7 && input_.Searching())
                pending_action = KeyAction::separate;
            else if (symbol)
                pending_action = KeyAction::ignore;
        }
        const bool handled = reload || letter || pending_key || (chinese_key && key == VK_ESCAPE) ||
            pending_action != KeyAction::pass;
        const bool modifier = key == VK_SHIFT || key == VK_CONTROL || key == VK_MENU || key == VK_LWIN ||
            key == VK_RWIN || (key >= VK_LSHIFT && key <= VK_RMENU);
        const bool commit_then_pass = !handled && !modifier && !symbol && input_.HasFullCodeCandidate();
        if (test && !handled && !commit_then_pass &&
            (key == VK_RETURN || key == VK_TAB || key == VK_LEFT || key == VK_RIGHT ||
             key == VK_UP || key == VK_DOWN || key == VK_HOME || key == VK_END)) Cancel();
        if (!input_.Pending() && !handled) return KeyAction::pass;
        if (Protected(context, window)) {
            Cancel();
            return KeyAction::pass;
        }
        if (letter) {
            if (!table_.Available()) LoadTable(false);
            return table_.Available() ? KeyAction::handle : KeyAction::pass;
        }
        if (pending_action != KeyAction::pass) return pending_action;
        if (handled) return KeyAction::handle;
        return commit_then_pass ? KeyAction::commit_then_pass : KeyAction::pass;
    }

    CommitResult Submit(ITfContext* context, const wchar_t* text) {
        ComPtr<ITfDocumentMgr> document;
        ComPtr<ITfContext> top;
        if (!SameContext(context_.get(), context) || input_window_ != GuiInfo().hwndFocus ||
            !manager_.get() || FAILED(manager_->GetFocus(document.out())) || !document.get() ||
            FAILED(document->GetTop(top.out())) || !SameContext(context, top.get())) {
            Log("commit", "target_lost", E_ABORT);
            return CommitResult::target_lost;
        }
        Commit* session;
        try {
            session = new Commit(context, text, target_epoch_, input_window_);
        } catch (const std::bad_alloc&) {
            Log("commit", "retry", E_OUTOFMEMORY);
            return CommitResult::retry;
        }
        HRESULT edit_result = E_FAIL;
        const unsigned epoch = target_epoch_;
        committing_ = true;
        HRESULT hr = context->RequestEditSession(client_, session, TF_ES_SYNC | TF_ES_READWRITE, &edit_result);
        committing_ = false;
        const bool blocked = session->Blocked();
        session->Release();
        if (epoch != target_epoch_ || blocked || input_window_ != GuiInfo().hwndFocus) {
            Log("commit", "target_lost", edit_result);
            return CommitResult::target_lost;
        }
        if (hr != S_OK || edit_result != S_OK) {
            Log("commit", "retry", hr != S_OK ? hr : edit_result);
            return CommitResult::retry;
        }
        Log("commit", "ok", S_OK);
        return CommitResult::submitted;
    }

    void UpdateCandidates(ITfContext* context) {
        if (!input_.Pending()) {
            DetachTarget();
            return;
        }
        const GUITHREADINFO gui = GuiInfo();
        const unsigned epoch = target_epoch_;
        bool above;
        const RECT anchor = CandidateAnchor(context, client_, gui, above);
        if (target_epoch_ == epoch && GuiInfo().hwndFocus == gui.hwndFocus) {
            popup_.Show(module, gui.hwndFocus, anchor, above, input_);
        }
    }

    friend class ModeIndicator;
    void ToggleFromTaskbar() {
        ComPtr<ITfDocumentMgr> document;
        ComPtr<ITfContext> context;
        if (manager_.get() && SUCCEEDED(manager_->GetFocus(document.out())) && document.get()) {
            document->GetTop(context.out());
        }
        if (context.get() && Protected(context.get(), GuiInfo().hwndFocus)) {
            Cancel();
            return;
        }
        if (!context.get()) Cancel();
        ToggleMode(context.get());
    }

    void ToggleMode(ITfContext* context) {
        input_.Toggle([this, context](const wchar_t* text) { return Submit(context, text); });
        if (indicator_.get()) indicator_->SetMode(input_.Chinese());
        UpdateCandidates(context);
    }

    bool SystemOpen() const {
        VARIANT value = {};
        const bool open = SUCCEEDED(system_mode_->GetValue(&value)) && value.vt == VT_I4 && value.lVal != 0;
        VariantClear(&value);
        return open;
    }

    void WatchSystemMode() {
        ComPtr<ITfCompartmentMgr> compartments;
        if (FAILED(manager_->QueryInterface(IID_PPV_ARGS(compartments.out()))) ||
            FAILED(compartments->GetCompartment(GUID_COMPARTMENT_KEYBOARD_OPENCLOSE, system_mode_.out()))) return;
        system_open_ = SystemOpen();
        Advise<ITfCompartmentEventSink>(system_mode_.get(), this, &system_mode_cookie_);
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
        } else if (iid == __uuidof(ITfCompartmentEventSink)) {
            *out = static_cast<ITfCompartmentEventSink*>(this);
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
            WatchSystemMode();
            LoadTable();
            if (SUCCEEDED(manager->QueryInterface(IID_PPV_ARGS(indicator_manager_.out())))) {
                *indicator_.out() = new (std::nothrow) ModeIndicator(*this, input_.Chinese());
                if (indicator_.get() && FAILED(indicator_manager_->AddItem(indicator_.get()))) indicator_.reset();
            }
        }
        return hr;
    }
    HRESULT STDMETHODCALLTYPE Deactivate() override {
        Cancel();
        popup_.Destroy();
        if (indicator_.get()) {
            indicator_->DetachService();
            indicator_manager_->RemoveItem(indicator_.get());
        }
        indicator_.reset();
        indicator_manager_.reset();
        if (system_mode_.get()) Unadvise(system_mode_.get(), system_mode_cookie_);
        system_mode_.reset();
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
    HRESULT STDMETHODCALLTYPE OnEndEdit(ITfContext* context, TfEditCookie cookie, ITfEditRecord* record) override {
        BOOL changed = FALSE;
        if (!committing_ && input_.Pending() && SameContext(context_.get(), context) &&
            ((SUCCEEDED(record->GetSelectionStatus(&changed)) && changed) || ProtectedScope(context, cookie))) Cancel();
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnTestKeyDown(ITfContext* context, WPARAM key, LPARAM, BOOL* eaten) override {
        *eaten = RouteKey(context, key, true) != KeyAction::pass;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnKeyDown(ITfContext* context, WPARAM key, LPARAM data, BOOL* eaten) override {
        const auto action = RouteKey(context, key, false);
        *eaten = action != KeyAction::pass;
        if (!*eaten || action == KeyAction::ignore) return S_OK;
        if (ReloadKey(key)) {
            if (!(data & 0x40000000)) {
                LoadTable();
                UpdateCandidates(context);
            }
            return S_OK;
        }
        const auto submit = [this, context](const wchar_t* text) { return Submit(context, text); };
        if (action == KeyAction::commit_then_pass) {
            // Keep the key from reaching the application before a pending commit can be retried.
            *eaten = input_.FinishFullCode(submit) == CommitResult::retry;
        } else if (action == KeyAction::search) {
            if (search_.Available() || search_.Load(search_path_)) input_.BeginSearch(search_);
            else Log("search", "unavailable", E_FAIL);
        } else if (action == KeyAction::separate) {
            input_.SeparateSound();
        } else if (key == VK_ESCAPE) {
            if (data & 0x40000000) return S_OK;
            if (input_.Searching()) Cancel();
            else ToggleMode(context);
            return S_OK;
        } else if (action == KeyAction::page_up || action == KeyAction::page_down) {
            input_.TurnPage(action == KeyAction::page_down);
        } else if (key == VK_BACK) {
            input_.Backspace();
        } else if (key == VK_RETURN) {
            input_.CommitCode(submit);
        } else if (key == VK_SPACE || (key >= '1' && key <= '3')) {
            input_.Select(key == VK_SPACE ? 0 : key - '1', key == VK_SPACE, submit);
        } else {
            if (!input_.Pending()) {
                context->AddRef();
                *context_.out() = context;
                input_window_ = GuiInfo().hwndFocus;
                if (FAILED(Advise<ITfTextEditSink>(context, this, &edit_cookie_))) {
                    Cancel();
                    *eaten = FALSE;
                    return S_OK;
                }
            }
            input_.Letter(static_cast<wchar_t>(key - 'A' + 'a'), submit, [this] { LoadTable(false); });
        }
        UpdateCandidates(context);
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
    HRESULT STDMETHODCALLTYPE OnChange(REFGUID id) override {
        if (id != GUID_COMPARTMENT_KEYBOARD_OPENCLOSE || !system_mode_.get()) return S_OK;
        const bool open = SystemOpen();
        if (system_open_ == open) return S_OK;
        // Windows may consume Ctrl+Space and change this compartment instead of forwarding the key.
        system_open_ = open;
        CLSID foreground = {};
        ComPtr<ITfDocumentMgr> document;
        ComPtr<ITfContext> context;
        if (FAILED(keys_->GetForeground(&foreground)) || foreground != clsid ||
            FAILED(manager_->GetFocus(document.out())) || !document.get() ||
            FAILED(document->GetTop(context.out())) || !context.get()) return S_OK;
        if (Protected(context.get(), GuiInfo().hwndFocus)) Cancel();
        else ToggleMode(context.get());
        return S_OK;
    }
};

void ModeIndicator::ToggleMode() {
    auto* service = service_;
    if (!service) return;
    service->AddRef();
    service->ToggleFromTaskbar();
    service->Release();
}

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

constexpr wchar_t registry_key[] = L"Software\\Classes\\CLSID\\{6BE772BC-05D0-4BEB-9670-FFBC446F8D6B}";
constexpr wchar_t inproc_key[] = L"Software\\Classes\\CLSID\\{6BE772BC-05D0-4BEB-9670-FFBC446F8D6B}\\InprocServer32";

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
        if (SUCCEEDED(category_hr)) {
            categories->UnregisterCategory(clsid, tray_support, clsid);
            category_hr = categories->UnregisterCategory(clsid, GUID_TFCAT_TIP_KEYBOARD, clsid);
        }
        return FAILED(profile_hr) ? profile_hr : category_hr;
    }
    if (FAILED(category_hr)) return category_hr;
    hr = categories->RegisterCategory(clsid, GUID_TFCAT_TIP_KEYBOARD, clsid);
    if (SUCCEEDED(hr)) hr = categories->RegisterCategory(clsid, tray_support, clsid);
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
