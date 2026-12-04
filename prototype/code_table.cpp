#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <climits>
#include <fstream>
#include "code_table.h"

bool CodeTable::Load(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) return false;

    decltype(entries_) entries;
    std::string line;
    bool first = true;
    while (std::getline(input, line)) {
        if (first && line.compare(0, 3, "\xEF\xBB\xBF") == 0) line.erase(0, 3);
        first = false;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#') continue;

        size_t tab = line.find('\t');
        if (tab == 0 || tab == std::string::npos || tab > INT_MAX ||
            line.find('\0') != std::string::npos) return false;
        size_t code_length = line.size() - tab - 1;
        if (!code_length || code_length > 4 || line.find_first_not_of("abcdefghijklmnopqrstuvwxyz", tab + 1) != std::string::npos) {
            return false;
        }
        int length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, line.data(), static_cast<int>(tab), nullptr, 0);
        if (!length) return false;
        std::wstring text(length, L'\0');
        MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, line.data(), static_cast<int>(tab), text.data(), length);
        std::wstring code(line.begin() + tab + 1, line.end());
        entries[code].push_back(std::move(text));
    }
    if (!input.eof() || input.bad()) return false;
    entries_.swap(entries);
    return true;
}

const std::vector<std::wstring>* CodeTable::Find(const wchar_t* code) const {
    auto match = entries_.find(code);
    return match == entries_.end() ? nullptr : &match->second;
}
