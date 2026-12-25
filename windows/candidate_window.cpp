#define WIN32_LEAN_AND_MEAN
#define _WIN32_WINNT 0x0a00
#include "candidate_window.h"
#include <algorithm>

namespace {
constexpr int inset = 8;
constexpr int text_inset = 22;
constexpr int header_height = 22;
constexpr int row_height = 27;
constexpr int cell_padding = 6;
constexpr int number_width = 15;
constexpr int cell_gap = 4;
constexpr int corner = 14;

struct Palette {
    COLORREF surface, border, ink, secondary, selected, selected_text, accent;
};

Palette Colors() {
    HIGHCONTRASTW contrast = {};
    contrast.cbSize = sizeof(contrast);
    if (SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(contrast), &contrast, 0) &&
        (contrast.dwFlags & HCF_HIGHCONTRASTON)) {
        return {GetSysColor(COLOR_WINDOW), GetSysColor(COLOR_WINDOWTEXT), GetSysColor(COLOR_WINDOWTEXT),
                GetSysColor(COLOR_WINDOWTEXT), GetSysColor(COLOR_HIGHLIGHT), GetSysColor(COLOR_HIGHLIGHTTEXT),
                GetSysColor(COLOR_HIGHLIGHT)};
    }
    return {RGB(248, 248, 248), RGB(218, 218, 218), RGB(30, 30, 30),
            RGB(76, 76, 76), RGB(235, 235, 235), RGB(22, 22, 22), RGB(0, 120, 185)};
}

void Fill(HDC dc, const RECT& rect, COLORREF color) {
    HBRUSH brush = CreateSolidBrush(color);
    if (!brush) return;
    FillRect(dc, &rect, brush);
    DeleteObject(brush);
}

void RoundedFill(HDC dc, const RECT& rect, int diameter, COLORREF color) {
    HBRUSH brush = CreateSolidBrush(color);
    if (!brush) return;
    HGDIOBJ old_brush = SelectObject(dc, brush);
    HGDIOBJ old_pen = SelectObject(dc, GetStockObject(NULL_PEN));
    RoundRect(dc, rect.left, rect.top, rect.right, rect.bottom, diameter, diameter);
    SelectObject(dc, old_pen);
    SelectObject(dc, old_brush);
    DeleteObject(brush);
}

void Text(HDC dc, const std::wstring& text, RECT rect, HFONT font, COLORREF color, UINT align = DT_LEFT) {
    if (text.empty() || rect.right <= rect.left) return;
    SelectObject(dc, font ? font : GetStockObject(DEFAULT_GUI_FONT));
    SetTextColor(dc, color);
    DrawTextW(dc, text.c_str(), -1, &rect,
              align | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
}
}

bool CandidateWindow::EnsureWindow(HINSTANCE module, HWND host) {
    if (!window_) {
        window_ = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_TOPMOST,
                                  L"STATIC", L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, module, nullptr);
        if (!window_) return false;
        SetWindowLongPtrW(window_, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
        default_proc_ = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(window_, GWLP_WNDPROC,
                                                                  reinterpret_cast<LONG_PTR>(Procedure)));
        if (!default_proc_) {
            Destroy();
            return false;
        }
    }
    UINT dpi = host ? GetDpiForWindow(host) : GetDpiForSystem();
    if (!dpi) dpi = 96;
    if (label_font_ && dpi_ == dpi) return true;
    ReleaseFonts();
    dpi_ = dpi;
    const auto font = [this](int size, int weight, const wchar_t* face) {
        return CreateFontW(-Scale(size), 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                           OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, face);
    };
    code_font_ = font(15, FW_NORMAL, L"Consolas");
    label_font_ = font(13, FW_NORMAL, L"Microsoft YaHei UI");
    candidate_font_ = font(17, FW_NORMAL, L"Microsoft YaHei UI");
    return true;
}

void CandidateWindow::Position(const RECT& anchor, bool above) {
    MONITORINFO monitor = {};
    monitor.cbSize = sizeof(monitor);
    if (!GetMonitorInfoW(MonitorFromRect(&anchor, MONITOR_DEFAULTTONEAREST), &monitor)) return;
    const RECT& work = monitor.rcWork;
    const int height = Scale(inset * 2 + header_height + (count_ ? row_height : 0));
    const int side_space = Scale(text_inset) + Scale(inset);
    const int gaps = count_ ? (static_cast<int>(count_) - 1) * Scale(cell_gap) : 0;
    const int cell_chrome = Scale(cell_padding) * 2 + Scale(number_width);
    const int min_cell = cell_chrome + Scale(17);
    int row_width = gaps;
    HDC dc = GetDC(window_);
    const auto measure = [&](const std::wstring& text, HFONT font, int fallback) -> int {
        if (text.empty()) return 0;
        if (!dc) return fallback;
        SelectObject(dc, font ? font : GetStockObject(DEFAULT_GUI_FONT));
        RECT measured = {};
        if (!DrawTextW(dc, text.c_str(), -1, &measured, DT_CALCRECT | DT_SINGLELINE | DT_NOPREFIX))
            return fallback;
        return measured.right;
    };
    HGDIOBJ previous_font = dc ? GetCurrentObject(dc, OBJ_FONT) : nullptr;
    page_width_ = measure(page_, label_font_, Scale(50));
    const int header_width = measure(code_, code_font_, Scale(40)) +
                             (page_width_ ? Scale(12) + page_width_ : 0);
    for (size_t i = 0; i < count_; ++i) {
        cell_widths_[i] = std::max(min_cell, cell_chrome + measure(candidates_[i], candidate_font_, Scale(35)));
        row_width += cell_widths_[i];
    }
    if (dc) {
        if (previous_font) SelectObject(dc, previous_font);
        ReleaseDC(window_, dc);
    }
    const int width = std::min({std::max(Scale(count_ ? 156 : 78), side_space + std::max(header_width, row_width)),
                                Scale(560), static_cast<int>(work.right - work.left)});
    // Keep all selection keys visible: share limited space between long candidates.
    const int budget = std::max(0, width - side_space - gaps);
    const int floor = count_ ? std::min(min_cell, budget / static_cast<int>(count_)) : 0;
    int extra = budget - floor * static_cast<int>(count_);
    int wanted = row_width - gaps - floor * static_cast<int>(count_);
    if (wanted > extra) {
        for (size_t i = 0; i < count_; ++i) {
            const int growth = cell_widths_[i] - floor;
            const int granted = wanted ? MulDiv(extra, growth, wanted) : 0;
            cell_widths_[i] = floor + granted;
            wanted -= growth;
            extra -= granted;
        }
    }
    const int gap = Scale(4);
    LONG x = std::max(work.left, std::min(anchor.left, work.right - width));
    LONG below = anchor.bottom + gap;
    LONG over = anchor.top - gap - height;
    LONG y = above || (below + height > work.bottom && over >= work.top) ? over : below;
    y = std::max(work.top, std::min(y, work.bottom - height));
    HRGN shape = CreateRoundRectRgn(0, 0, width, height, Scale(corner), Scale(corner));
    if (shape && !SetWindowRgn(window_, shape, FALSE)) DeleteObject(shape);
    SetWindowPos(window_, HWND_TOPMOST, x, y, width, height, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    InvalidateRect(window_, nullptr, FALSE);
}

void CandidateWindow::Show(HINSTANCE module, HWND host, const RECT& anchor, bool above,
                           const InputState& input) {
    if (!EnsureWindow(module, host)) return;
    code_ = input.Code();
    if (input.Searching()) code_.insert(0, code_.find(L"'") == code_.npos ? L"形  " : L"音形  ");
    page_.clear();
    const size_t pages = input.Pages();
    if (pages > 1) page_ = std::to_wstring(input.Page() + 1) + L" / " + std::to_wstring(pages);
    count_ = 0;
    for (size_t i = 0; i < candidates_.size(); ++i) {
        const auto* candidate = input.Candidate(i);
        candidates_[i] = candidate ? candidate : L"";
        if (candidate) ++count_;
    }
    Position(anchor, above);
}

void CandidateWindow::Paint(HDC target) const {
    RECT client = {};
    GetClientRect(window_, &client);
    const int saved = SaveDC(target);
    const Palette colors = Colors();
    Fill(target, client, colors.border);
    RECT surface = client;
    InflateRect(&surface, -Scale(1), -Scale(1));
    RoundedFill(target, surface, Scale(corner - 2), colors.surface);
    SetBkMode(target, TRANSPARENT);
    RECT accent = {Scale(inset), Scale(inset + 2), Scale(inset + 3), client.bottom - Scale(inset + 2)};
    RoundedFill(target, accent, Scale(3), colors.accent);

    RECT header = {Scale(text_inset), Scale(inset), client.right - Scale(inset), Scale(inset + header_height)};
    if (page_width_) {
        RECT page = header;
        page.left = std::max(header.left, header.right - page_width_);
        Text(target, page_, page, label_font_, colors.secondary, DT_RIGHT);
        header.right = page.left - Scale(12);
    }
    Text(target, code_, header, code_font_, colors.ink);

    LONG left = Scale(text_inset);
    const LONG top = header.bottom;
    const LONG bottom = Scale(inset + header_height + row_height);
    const int pad = Scale(cell_padding);
    for (size_t i = 0; i < count_; ++i) {
        const LONG right = left + cell_widths_[i];
        if (i == 0) RoundedFill(target, {left, top, right, bottom}, Scale(6), colors.selected);
        const COLORREF color = i ? colors.ink : colors.selected_text;
        const LONG text_left = left + pad;
        const LONG text_right = right - pad;
        RECT number = {text_left, top, std::min(text_right, text_left + Scale(number_width)), bottom};
        Text(target, std::to_wstring(i + 1), number, label_font_, i ? colors.secondary : color);
        RECT candidate = {text_left + Scale(number_width), top, text_right, bottom};
        Text(target, candidates_[i], candidate, candidate_font_, color);
        left = right + Scale(cell_gap);
    }
    if (saved) RestoreDC(target, saved);
}

void CandidateWindow::Hide() {
    if (window_) ShowWindow(window_, SW_HIDE);
    code_.clear();
    page_.clear();
    page_width_ = 0;
    for (auto& candidate : candidates_) candidate.clear();
    count_ = 0;
}

void CandidateWindow::ReleaseFonts() {
    for (auto* font : {&code_font_, &label_font_, &candidate_font_}) {
        if (*font) DeleteObject(*font);
        *font = nullptr;
    }
}

void CandidateWindow::Destroy() {
    Hide();
    if (window_) DestroyWindow(window_);
    window_ = nullptr;
    ReleaseFonts();
}

LRESULT CALLBACK CandidateWindow::Procedure(HWND window, UINT msg, WPARAM wparam, LPARAM lparam) {
    auto* self = reinterpret_cast<CandidateWindow*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (!self) return DefWindowProcW(window, msg, wparam, lparam);
    switch (msg) {
    case WM_NCHITTEST: return HTTRANSPARENT;
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_ERASEBKGND: return TRUE;
    case WM_SYSCOLORCHANGE:
    case WM_SETTINGCHANGE:
        InvalidateRect(window, nullptr, FALSE);
        break;
    case WM_PRINTCLIENT:
        self->Paint(reinterpret_cast<HDC>(wparam));
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT paint = {};
        HDC dc = BeginPaint(window, &paint);
        RECT rect = {};
        GetClientRect(window, &rect);
        HDC buffer = CreateCompatibleDC(dc);
        HBITMAP image = buffer ? CreateCompatibleBitmap(dc, rect.right, rect.bottom) : nullptr;
        if (image) {
            HGDIOBJ old = SelectObject(buffer, image);
            self->Paint(buffer);
            BitBlt(dc, 0, 0, rect.right, rect.bottom, buffer, 0, 0, SRCCOPY);
            SelectObject(buffer, old);
            DeleteObject(image);
        } else self->Paint(dc);
        if (buffer) DeleteDC(buffer);
        EndPaint(window, &paint);
        return 0;
    }
    }
    return CallWindowProcW(self->default_proc_, window, msg, wparam, lparam);
}
