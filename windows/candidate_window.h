#pragma once

#include <windows.h>
#include <array>
#include <string>
#include "input_state.h"

class CandidateWindow {
    HWND window_ = nullptr;
    WNDPROC default_proc_ = nullptr;
    UINT dpi_ = 96;
    HFONT code_font_ = nullptr;
    HFONT label_font_ = nullptr;
    HFONT candidate_font_ = nullptr;
    HFONT first_font_ = nullptr;
    std::wstring code_;
    std::wstring page_;
    std::array<std::wstring, InputState::page_size> candidates_;
    size_t count_ = 0;

    static LRESULT CALLBACK Procedure(HWND window, UINT message, WPARAM wparam, LPARAM lparam);
    int Scale(int pixels) const { return MulDiv(pixels, dpi_, 96); }
    bool EnsureWindow(HINSTANCE module, HWND host);
    void Position(const RECT& anchor, bool above);
    void Paint(HDC target) const;
    void ReleaseFonts();
public:
    CandidateWindow() = default;
    CandidateWindow(const CandidateWindow&) = delete;
    CandidateWindow& operator=(const CandidateWindow&) = delete;
    ~CandidateWindow() { Destroy(); }

    void Show(HINSTANCE module, HWND host, const RECT& anchor, bool above,
              const InputState& input);
    void Hide();
    void Destroy();
};
