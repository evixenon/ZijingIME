#include "installed_table.h"
#include "code_table.h"
#include <windows.h>
#include <commctrl.h>
#include "editor_resource.h"
#include "table_draft.h"
#include "table_file.h"
#include <algorithm>
#include <limits>
#include <system_error>

namespace {
constexpr wchar_t title[] = L"字径 · 码表编辑器";

std::wstring ControlText(HWND control) {
    std::wstring text(GetWindowTextLengthW(control) + 1, L'\0');
    text.resize(GetWindowTextW(control, text.data(), static_cast<int>(text.size())));
    return text;
}

std::string Utf8(const std::wstring& text) {
    if (text.empty()) return {};
    int length = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text.data(),
                                     static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
    if (!length) return std::string(1, '\0');
    std::string bytes(length, '\0');
    WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()),
                        bytes.data(), length, nullptr, nullptr);
    return bytes;
}

std::wstring DisplayText(std::wstring text) {
    std::replace(text.begin(), text.end(), L'\r', L'␍');
    return text;
}

bool IsCode(std::wstring_view text) {
    return !text.empty() && text.size() <= 4 &&
           std::all_of(text.begin(), text.end(), [](wchar_t ch) { return ch >= L'a' && ch <= L'z'; });
}

struct EntryForm {
    TableDraft& draft;
    std::optional<size_t> row;
    std::wstring word;
    std::wstring code;
    size_t edited_row = 0;

    static INT_PTR CALLBACK Dialog(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam);
};

INT_PTR CALLBACK EntryForm::Dialog(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
    if (message == WM_INITDIALOG) {
        auto& form = *reinterpret_cast<EntryForm*>(lparam);
        SetWindowLongPtrW(hwnd, DWLP_USER, lparam);
        SendDlgItemMessageW(hwnd, IDC_WORD, EM_SETLIMITTEXT, std::numeric_limits<int>::max(), 0);
        SetDlgItemTextW(hwnd, IDC_WORD, form.word.c_str());
        SetDlgItemTextW(hwnd, IDC_CODE, form.code.c_str());
        if (form.row) {
            SetWindowTextW(hwnd, L"修改编码");
            SendDlgItemMessageW(hwnd, IDC_WORD, EM_SETREADONLY, TRUE, 0);
        }
        HWND field = GetDlgItem(hwnd, form.word.empty() ? IDC_WORD : IDC_CODE);
        SetFocus(field);
        SendMessageW(field, EM_SETSEL, 0, -1);
        return FALSE;
    }
    if (message != WM_COMMAND) return FALSE;
    if (LOWORD(wparam) == IDCANCEL) {
        EndDialog(hwnd, IDCANCEL);
        return TRUE;
    }
    if (LOWORD(wparam) != IDOK) return FALSE;

    auto& form = *reinterpret_cast<EntryForm*>(GetWindowLongPtrW(hwnd, DWLP_USER));
    form.code = ControlText(GetDlgItem(hwnd, IDC_CODE));
    auto code = Utf8(form.code);
    auto result = form.row ? form.draft.Recode(*form.row, code)
                           : form.draft.Add(Utf8(ControlText(GetDlgItem(hwnd, IDC_WORD))), code);
    if (result.error != TableDraft::EditError::none) {
        const wchar_t* error = result.error == TableDraft::EditError::duplicate
            ? L"这个编码已有相同的字词。"
            : L"请填写字词和一到四个小写英文字母。";
        MessageBoxW(hwnd, error, title, MB_OK | MB_ICONWARNING);
        return TRUE;
    }
    form.edited_row = result.row;
    EndDialog(hwnd, IDOK);
    return TRUE;
}

class Editor {
public:
    explicit Editor(const std::filesystem::path& exe) : path_(InstalledTablePath(exe)) {
        search_.Load(InstalledSearchPath(exe));
    }
    INT_PTR Handle(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam);

private:
    HWND Control(int id) const { return GetDlgItem(hwnd_, id); }
    LRESULT Send(int id, UINT message, WPARAM wparam = 0, LPARAM lparam = 0) const {
        return SendDlgItemMessageW(hwnd_, id, message, wparam, lparam);
    }
    void Set(int id, const std::wstring& value) const { SetDlgItemTextW(hwnd_, id, value.c_str()); }
    void Enable(int id, bool enabled) const { EnableWindow(Control(id), enabled); }
    void Error(const std::wstring& message) const { MessageBoxW(hwnd_, message.c_str(), title, MB_OK | MB_ICONERROR); }
    void FileError(const wchar_t* action, const std::system_error& error) const;

    void SetupAppearance();
    void PaintBackground(HDC dc) const;
    INT_PTR Notify(NMHDR& notification);
    INT_PTR DrawResult(NMLVCUSTOMDRAW& draw) const;
    void FileMenu();
    void Load();
    bool Save();
    bool ConfirmDiscard();
    const TableDraft::Match* Selected() const;
    void RefreshQuery(std::optional<size_t> row = std::nullopt);
    void RefreshButtons();
    void RefreshStatus(const std::wstring& detail = {});
    void ShowGroup(const std::wstring& code, size_t row);
    void Edit(int command);
    void EditEntry(const TableDraft::Match* selected);

    HWND hwnd_ = nullptr;
    std::filesystem::path path_;
    SearchTable search_;
    HFONT code_font_ = nullptr;
    HIMAGELIST row_height_ = nullptr;
    bool exact_code_ = false;
    bool updating_results_ = false;
    std::optional<TableDraft> draft_;
    std::vector<TableDraft::Match> results_;
};

void Editor::FileError(const wchar_t* action, const std::system_error& error) const {
    wchar_t reason[512]{};
    DWORD code = error.code().value();
    FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
                   nullptr, code, 0, reason, ARRAYSIZE(reason), nullptr);
    Error(std::wstring(action) + L"\n" + path_.wstring() + L"\n\n" + reason +
          L"\nWindows 错误 " + std::to_wstring(code));
}

void Editor::Load() {
    try {
        draft_.emplace(ReadTable(path_));
        RefreshQuery();
        RefreshStatus();
    } catch (const std::system_error& error) {
        FileError(L"无法读取码表。", error);
    }
}

bool Editor::Save() {
    if (!draft_) return false;
    auto bytes = draft_->Bytes();
    if (bytes == draft_->SavedBytes()) return true;
    try {
        TableDraft saved(std::move(bytes));
        if (!SaveTable(path_, draft_->SavedBytes(), saved.SavedBytes())) {
            Error(L"磁盘上的码表已变化。当前草稿仍在窗口中。\n" + path_.wstring());
            return false;
        }
        draft_ = std::move(saved);
        RefreshStatus();
        Set(IDC_STATUS, L"已保存 · 下一组打码时生效");
        return true;
    } catch (const std::system_error& error) {
        FileError(L"无法保存码表。当前草稿仍在窗口中。", error);
        return false;
    }
}

bool Editor::ConfirmDiscard() {
    if (!draft_ || draft_->Bytes() == draft_->SavedBytes()) return true;
    int choice = MessageBoxW(hwnd_, L"码表有未保存的改动。\n是：保存　否：放弃改动　取消：返回编辑",
                             title, MB_YESNOCANCEL | MB_ICONWARNING | MB_DEFBUTTON3);
    return choice == IDNO || (choice == IDYES && Save());
}

void Editor::SetupAppearance() {
    LOGFONTW font{};
    auto body = reinterpret_cast<HFONT>(Send(IDC_RESULTS, WM_GETFONT));
    if (GetObjectW(body, sizeof(font), &font)) {
        lstrcpynW(font.lfFaceName, L"Consolas", LF_FACESIZE);
        code_font_ = CreateFontIndirectW(&font);
    }
    Send(IDC_QUERY, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(L"输入字词或编码"));
    HWND list = Control(IDC_RESULTS);
    ListView_SetExtendedListViewStyle(list, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_LABELTIP);
    RECT dimensions{0, 0, 0, 11};
    MapDialogRect(hwnd_, &dimensions);
    row_height_ = ImageList_Create(1, dimensions.bottom, ILC_COLOR32, 0, 0);
    if (row_height_) ListView_SetImageList(list, row_height_, LVSIL_SMALL);

    const wchar_t* labels[] = {L"字词", L"编码", L"顺序"};
    const int width[] = {115, 48, 51};
    for (int i = 0; i < 3; ++i) {
        RECT bounds{0, 0, width[i], 0};
        MapDialogRect(hwnd_, &bounds);
        LVCOLUMNW column{};
        column.mask = LVCF_TEXT | LVCF_WIDTH;
        column.cx = bounds.right;
        column.pszText = const_cast<wchar_t*>(labels[i]);
        Send(IDC_RESULTS, LVM_INSERTCOLUMNW, i, reinterpret_cast<LPARAM>(&column));
    }
}

void Editor::PaintBackground(HDC dc) const {
    RECT client{};
    GetClientRect(hwnd_, &client);
    FillRect(dc, &client, GetSysColorBrush(COLOR_WINDOW));
    RECT footer{0, 24, 0, 0};
    MapDialogRect(hwnd_, &footer);
    footer.top = client.bottom - footer.top;
    footer.right = client.right;
    footer.bottom = client.bottom;
    FillRect(dc, &footer, GetSysColorBrush(COLOR_3DFACE));
    RECT line{footer.left, footer.top, footer.right, footer.top + 1};
    FillRect(dc, &line, GetSysColorBrush(COLOR_3DLIGHT));
}

INT_PTR Editor::DrawResult(NMLVCUSTOMDRAW& draw) const {
    switch (draw.nmcd.dwDrawStage) {
    case CDDS_PREPAINT:
        return CDRF_NOTIFYITEMDRAW;
    case CDDS_ITEMPREPAINT:
        return CDRF_NOTIFYSUBITEMDRAW;
    case CDDS_ITEMPREPAINT | CDDS_SUBITEM:
        if (draw.iSubItem == 1 && code_font_) {
            SelectObject(draw.nmcd.hdc, code_font_);
            return CDRF_NEWFONT;
        }
        return CDRF_DODEFAULT;
    }
    return CDRF_DODEFAULT;
}

INT_PTR Editor::Notify(NMHDR& notification) {
    if (notification.idFrom != IDC_RESULTS) return FALSE;
    if (notification.code == NM_CUSTOMDRAW) {
        SetWindowLongPtrW(hwnd_, DWLP_MSGRESULT, DrawResult(reinterpret_cast<NMLVCUSTOMDRAW&>(notification)));
        return TRUE;
    }
    if (notification.code == LVN_GETEMPTYMARKUP) {
        auto& empty = reinterpret_cast<NMLVEMPTYMARKUP&>(notification);
        empty.dwFlags = EMF_CENTERED;
        const auto query = ControlText(Control(IDC_QUERY));
        const wchar_t* message = !draft_ ? L"码表未载入" : query.empty() ? L"在上方输入字词或编码" : L"没有找到匹配的词条";
        lstrcpynW(empty.szMarkup, message, ARRAYSIZE(empty.szMarkup));
        SetWindowLongPtrW(hwnd_, DWLP_MSGRESULT, TRUE);
        return TRUE;
    }
    if (notification.code == LVN_ITEMCHANGED && !updating_results_) {
        const auto& change = reinterpret_cast<const NMLISTVIEW&>(notification);
        if ((change.uOldState ^ change.uNewState) & LVIS_SELECTED) RefreshButtons();
    }
    if (notification.code == NM_DBLCLK &&
        reinterpret_cast<const NMITEMACTIVATE&>(notification).iItem >= 0) {
        Edit(IDC_RECODE);
    }
    return FALSE;
}

const TableDraft::Match* Editor::Selected() const {
    int index = ListView_GetNextItem(Control(IDC_RESULTS), -1, LVNI_SELECTED);
    return index >= 0 && static_cast<size_t>(index) < results_.size() ? &results_[index] : nullptr;
}

void Editor::RefreshQuery(std::optional<size_t> row) {
    updating_results_ = true;
    results_.clear();
    auto query = ControlText(Control(IDC_QUERY));
    auto hint = !IsCode(query) && query.size() <= 2 && !query.empty() ? search_.Describe(query) : L"";
    SetDlgItemTextW(hwnd_, IDC_SEARCH_HINT, hint.c_str());
    if (draft_ && !query.empty()) {
        if (IsCode(query)) results_ = draft_->FindCode(query);
        if (!exact_code_) {
            for (auto& match : draft_->FindWord(query)) {
                if (match.entry.code != query) results_.push_back(std::move(match));
            }
        }
    }

    HWND list = Control(IDC_RESULTS);
    Send(IDC_RESULTS, WM_SETREDRAW, FALSE);
    ListView_DeleteAllItems(list);
    int selected = -1;
    for (size_t i = 0; i < results_.size(); ++i) {
        const auto& match = results_[i];
        auto word = DisplayText(match.entry.text);
        LVITEMW item{};
        item.mask = LVIF_TEXT;
        item.iItem = static_cast<int>(i);
        item.pszText = word.data();
        int index = static_cast<int>(Send(IDC_RESULTS, LVM_INSERTITEMW, 0, reinterpret_cast<LPARAM>(&item)));
        if (index < 0) break;
        auto rank = match.rank == 1 ? L"首选" : std::to_wstring(match.rank);
        item.iSubItem = 1;
        item.pszText = const_cast<wchar_t*>(match.entry.code.c_str());
        Send(IDC_RESULTS, LVM_SETITEMTEXTW, index, reinterpret_cast<LPARAM>(&item));
        item.iSubItem = 2;
        item.pszText = rank.data();
        Send(IDC_RESULTS, LVM_SETITEMTEXTW, index, reinterpret_cast<LPARAM>(&item));
        if (row == match.row) selected = index;
    }
    if (selected < 0 && ListView_GetItemCount(list)) selected = 0;
    if (selected >= 0) {
        ListView_SetItemState(list, selected, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
        ListView_EnsureVisible(list, selected, FALSE);
    }
    Send(IDC_RESULTS, WM_SETREDRAW, TRUE);
    InvalidateRect(list, nullptr, TRUE);
    Set(IDC_MATCH_COUNT, results_.empty() ? L"" : std::to_wstring(results_.size()) + L" 条词条");
    updating_results_ = false;
    RefreshButtons();
}

void Editor::RefreshButtons() {
    const auto* row = Selected();
    auto query = ControlText(Control(IDC_QUERY));
    bool in_group = row && row->entry.code == query;
    size_t group_size = 0;
    if (row) {
        if (in_group) {
            group_size = std::count_if(results_.begin(), results_.end(), [&query](const auto& match) {
                return match.entry.code == query;
            });
        } else {
            group_size = draft_->FindCode(row->entry.code).size();
        }
    }
    ShowWindow(Control(IDC_LOCATE), row && !in_group ? SW_SHOW : SW_HIDE);
    Enable(IDC_RECODE, row != nullptr);
    Enable(IDC_REMOVE, row != nullptr);
    Enable(IDC_UP, row && row->rank > 1);
    Enable(IDC_DOWN, row && row->rank < group_size);
    Enable(IDC_ADD, draft_.has_value());
}

void Editor::RefreshStatus(const std::wstring& detail) {
    bool dirty = draft_ && draft_->Bytes() != draft_->SavedBytes();
    Enable(IDC_SAVE, dirty);
    Set(IDC_STATUS, !detail.empty() ? detail : dirty ? L"有未保存的改动" : L"");
}

void Editor::ShowGroup(const std::wstring& code, size_t row) {
    exact_code_ = true;
    updating_results_ = true;
    Set(IDC_QUERY, code);
    RefreshQuery(row);
    SetFocus(Control(IDC_RESULTS));
}

void Editor::EditEntry(const TableDraft::Match* selected) {
    EntryForm form{*draft_, std::nullopt, {}, {}};
    std::wstring previous;
    if (selected) {
        form.row = selected->row;
        form.word = selected->entry.text;
        form.code = previous = selected->entry.code;
    } else {
        auto query = ControlText(Control(IDC_QUERY));
        if (IsCode(query)) form.code = std::move(query);
        else form.word = std::move(query);
    }
    auto instance = reinterpret_cast<HINSTANCE>(GetWindowLongPtrW(hwnd_, GWLP_HINSTANCE));
    auto result = DialogBoxParamW(instance, MAKEINTRESOURCEW(IDD_ENTRY), hwnd_, EntryForm::Dialog,
                                  reinterpret_cast<LPARAM>(&form));
    if (result == -1) Error(L"无法打开词条编辑窗口。");
    if (result != IDOK) return;
    ShowGroup(form.code, form.edited_row);
    if (!previous.empty() && previous != form.code) {
        RefreshStatus(previous + L" → " + form.code + L"　两组候选已更新，待保存");
    } else {
        RefreshStatus();
    }
}

void Editor::Edit(int command) {
    if (!draft_) return;
    if (command == IDC_ADD) {
        EditEntry(nullptr);
        return;
    }
    const auto* selected = Selected();
    if (!selected) return;
    const auto row = selected->row;
    const auto code = selected->entry.code;
    switch (command) {
    case IDC_LOCATE:
        ShowGroup(code, row);
        break;
    case IDC_RECODE:
        EditEntry(selected);
        break;
    case IDC_REMOVE:
        draft_->Remove(row);
        RefreshQuery();
        RefreshStatus();
        break;
    case IDC_UP:
    case IDC_DOWN:
        ShowGroup(code, draft_->Move(row, command == IDC_UP));
        RefreshStatus();
        break;
    }
}

void Editor::FileMenu() {
    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    AppendMenuW(menu, MF_STRING, IDC_FILE_PATH, L"查看码表路径");
    AppendMenuW(menu, MF_STRING, IDC_RELOAD, L"重新读取码表");
    RECT button{};
    GetWindowRect(Control(IDC_FILE_MENU), &button);
    int command = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTALIGN, button.right, button.bottom, 0, hwnd_, nullptr);
    DestroyMenu(menu);
    if (command == IDC_FILE_PATH) MessageBoxW(hwnd_, path_.c_str(), L"当前码表", MB_OK);
    if (command == IDC_RELOAD && ConfirmDiscard()) Load();
}

INT_PTR Editor::Handle(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
    if (message == WM_INITDIALOG) {
        hwnd_ = hwnd;
        SetupAppearance();
        Send(IDC_QUERY, EM_SETLIMITTEXT, std::numeric_limits<int>::max());
        RefreshButtons();
        RefreshStatus();
        Load();
        SetFocus(Control(IDC_QUERY));
        return FALSE;
    }
    if (message == WM_ERASEBKGND) {
        PaintBackground(reinterpret_cast<HDC>(wparam));
        return TRUE;
    }
    if (message == WM_CTLCOLORSTATIC) {
        HDC dc = reinterpret_cast<HDC>(wparam);
        const bool footer = GetDlgCtrlID(reinterpret_cast<HWND>(lparam)) == IDC_STATUS;
        SetTextColor(dc, GetSysColor(footer ? COLOR_BTNTEXT : COLOR_WINDOWTEXT));
        SetBkColor(dc, GetSysColor(footer ? COLOR_3DFACE : COLOR_WINDOW));
        return reinterpret_cast<INT_PTR>(GetSysColorBrush(footer ? COLOR_3DFACE : COLOR_WINDOW));
    }
    if (message == WM_NOTIFY) return Notify(*reinterpret_cast<NMHDR*>(lparam));
    if (message == WM_NCDESTROY) {
        if (code_font_) DeleteObject(code_font_);
        if (row_height_) ImageList_Destroy(row_height_);
    }
    if (message == WM_CLOSE || (message == WM_COMMAND && LOWORD(wparam) == IDCANCEL)) {
        if (ConfirmDiscard()) EndDialog(hwnd, 0);
        return TRUE;
    }
    if (message != WM_COMMAND || !lparam) return FALSE;
    int id = LOWORD(wparam);
    int notification = HIWORD(wparam);
    if (id == IDC_QUERY && notification == EN_CHANGE && !updating_results_) {
        exact_code_ = false;
        RefreshQuery();
    } else if (notification == BN_CLICKED) {
        if (id == IDC_SAVE) Save();
        else if (id == IDC_FILE_MENU) FileMenu();
        else Edit(id);
    }
    return TRUE;
}

INT_PTR CALLBACK Dialog(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
    if (message == WM_INITDIALOG) SetWindowLongPtrW(hwnd, DWLP_USER, lparam);
    auto* editor = reinterpret_cast<Editor*>(GetWindowLongPtrW(hwnd, DWLP_USER));
    return editor ? editor->Handle(hwnd, message, wparam, lparam) : FALSE;
}
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    wchar_t exe[32768];
    DWORD length = GetModuleFileNameW(nullptr, exe, ARRAYSIZE(exe));
    if (!length || length == ARRAYSIZE(exe)) {
        MessageBoxW(nullptr, L"无法定位码表编辑器的安装目录。", title, MB_OK | MB_ICONERROR);
        return 1;
    }
    INITCOMMONCONTROLSEX controls{sizeof(controls), ICC_LISTVIEW_CLASSES};
    if (!InitCommonControlsEx(&controls)) {
        MessageBoxW(nullptr, L"无法初始化码表编辑器的列表控件。", title, MB_OK | MB_ICONERROR);
        return 1;
    }
    Editor editor(exe);
    if (DialogBoxParamW(instance, MAKEINTRESOURCEW(IDD_EDITOR), nullptr, Dialog, reinterpret_cast<LPARAM>(&editor)) == -1) {
        MessageBoxW(nullptr, L"无法打开码表编辑器窗口。", title, MB_OK | MB_ICONERROR);
        return 1;
    }
    return 0;
}
