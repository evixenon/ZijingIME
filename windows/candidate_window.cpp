#define WIN32_LEAN_AND_MEAN
#define _WIN32_WINNT 0x0a00
#include "candidate_window.h"
#include <algorithm>

namespace {
constexpr int inset = 8;
constexpr int text_inset = 16;
constexpr int header_height = 32;
constexpr int row_height = 36;

struct Palette {
    COLORREF surface, border, ink, secondary, selected, selected_text;
};

Palette Colors() {
    HIGHCONTRASTW contrast = {};
    contrast.cbSize = sizeof(contrast);
    if (SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(contrast), &contrast, 0) &&
        (contrast.dwFlags & HCF_HIGHCONTRASTON)) {
        return {GetSysColor(COLOR_WINDOW), GetSysColor(COLOR_WINDOWTEXT), GetSysColor(COLOR_WINDOWTEXT),
                GetSysColor(COLOR_WINDOWTEXT), GetSysColor(COLOR_HIGHLIGHT), GetSysColor(COLOR_HIGHLIGHTTEXT)};
    }
    return {RGB(252, 251, 247), RGB(207, 211, 202), RGB(27, 35, 31),
            RGB(76, 88, 80), RGB(224, 239, 231), RGB(18, 67, 50)};
}

void Fill(HDC dc, const RECT& rect, COLORREF color) {
    HBRUSH brush = CreateSolidBrush(color);
    if (!brush) return;
    FillRect(dc, &rect, brush);
    DeleteObject(brush);
}

void Text(HDC dc, const std::wstring& text, RECT rect, HFONT font, COLORREF color, UINT align = DT_LEFT) {
    if (text.empty()) return;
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
    code_font_ = font(16, FW_SEMIBOLD, L"Consolas");
    label_font_ = font(14, FW_NORMAL, L"Microsoft YaHei UI");
    candidate_font_ = font(20, FW_NORMAL, L"Microsoft YaHei UI");
    first_font_ = font(22, FW_SEMIBOLD, L"Microsoft YaHei UI");
    return true;
}

void CandidateWindow::Position(const RECT& anchor, bool above) {
    MONITORINFO monitor = {};
    monitor.cbSize = sizeof(monitor);
    if (!GetMonitorInfoW(MonitorFromRect(&anchor, MONITOR_DEFAULTTONEAREST), &monitor)) return;
    const RECT& work = monitor.rcWork;
    int width = Scale(216);
    const int height = Scale(2 * inset + header_height + static_cast<int>(count_) * row_height);
    HDC dc = GetDC(window_);
    if (dc) {
        HGDIOBJ previous_font = GetCurrentObject(dc, OBJ_FONT);
        auto measure = [&](const std::wstring& text, HFONT font, int padding) {
            SelectObject(dc, font ? font : GetStockObject(DEFAULT_GUI_FONT));
            SIZE size = {};
            if (GetTextExtentPoint32W(dc, text.c_str(), static_cast<int>(text.size()), &size)) {
                width = std::max(width, static_cast<int>(size.cx) + Scale(padding));
            }
        };
        for (size_t i = 0; i < count_; ++i) measure(candidates_[i], i ? candidate_font_ : first_font_, 64);
        if (previous_font) SelectObject(dc, previous_font);
        ReleaseDC(window_, dc);
    }
    width = std::min({width, Scale(512), static_cast<int>(work.right - work.left)});
    const int gap = Scale(4);
    LONG x = std::max(work.left, std::min(anchor.left, work.right - width));
    LONG below = anchor.bottom + gap;
    LONG over = anchor.top - gap - height;
    LONG y = above || (below + height > work.bottom && over >= work.top) ? over : below;
    y = std::max(work.top, std::min(y, work.bottom - height));
    SetWindowPos(window_, HWND_TOPMOST, x, y, width, height, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    InvalidateRect(window_, nullptr, FALSE);
}

void CandidateWindow::Show(HINSTANCE module, HWND host, const RECT& anchor, bool above,
                           const InputState& input) {
    if (!EnsureWindow(module, host)) return;
    code_ = input.Code();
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
    Fill(target, surface, colors.surface);
    SetBkMode(target, TRANSPARENT);
    RECT header = {Scale(text_inset), Scale(inset), client.right - Scale(text_inset), Scale(inset + header_height)};
    Text(target, code_, header, code_font_, colors.ink);
    Text(target, page_, header, label_font_, colors.secondary, DT_RIGHT);
    LONG top = header.bottom;
    for (size_t i = 0; i < count_; ++i) {
        const LONG bottom = Scale(inset + header_height + (static_cast<int>(i) + 1) * row_height);
        if (i == 0) {
            HBRUSH brush = CreateSolidBrush(colors.selected);
            if (brush) {
                HGDIOBJ old_brush = SelectObject(target, brush);
                HGDIOBJ old_pen = SelectObject(target, GetStockObject(NULL_PEN));
                RoundRect(target, Scale(inset), top, client.right - Scale(inset), bottom, Scale(8), Scale(8));
                SelectObject(target, old_pen);
                SelectObject(target, old_brush);
                DeleteObject(brush);
            }
        }
        const COLORREF text_color = i ? colors.ink : colors.selected_text;
        RECT number = {Scale(text_inset), top, Scale(36), bottom};
        Text(target, std::to_wstring(i + 1), number, code_font_, i ? colors.secondary : text_color);
        RECT candidate = {Scale(40), top, client.right - Scale(text_inset), bottom};
        Text(target, candidates_[i], candidate, i ? candidate_font_ : first_font_, text_color);
        top = bottom;
    }
    if (saved) RestoreDC(target, saved);
}

void CandidateWindow::Hide() {
    if (window_) ShowWindow(window_, SW_HIDE);
    code_.clear();
    for (auto& candidate : candidates_) candidate.clear();
    count_ = 0;
}

void CandidateWindow::ReleaseFonts() {
    for (auto* font : {&code_font_, &label_font_, &candidate_font_, &first_font_}) {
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
