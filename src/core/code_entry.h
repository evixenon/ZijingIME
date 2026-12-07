#pragma once

#include <optional>
#include <string>
#include <string_view>

struct CodeEntry {
    std::wstring text;
    std::wstring code;
};

inline constexpr std::string_view utf8_bom = "\xef\xbb\xbf";

// The caller removes the file BOM and line ending before parsing.
std::optional<CodeEntry> ParseCodeEntry(std::string_view line);
