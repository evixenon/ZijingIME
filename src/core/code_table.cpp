#include "code_table.h"
#include "code_entry.h"
#include <cstdint>
#include <fstream>
#include <string_view>

namespace {
bool DecodeUtf8(std::string_view bytes, std::wstring& text) {
    for (size_t i = 0; i < bytes.size();) {
        uint32_t point = static_cast<unsigned char>(bytes[i++]);
        if (point >= 0x80) {
            unsigned tails;
            uint32_t minimum;
            if (point >= 0xC2 && point <= 0xDF) {
                tails = 1;
                minimum = 0x80;
                point &= 0x1F;
            } else if (point >= 0xE0 && point <= 0xEF) {
                tails = 2;
                minimum = 0x800;
                point &= 0x0F;
            } else if (point >= 0xF0 && point <= 0xF4) {
                tails = 3;
                minimum = 0x10000;
                point &= 0x07;
            } else return false;
            while (tails--) {
                if (i == bytes.size()) return false;
                unsigned tail = static_cast<unsigned char>(bytes[i++]);
                if ((tail & 0xC0) != 0x80) return false;
                point = (point << 6) | (tail & 0x3F);
            }
            if (point < minimum || point > 0x10FFFF || (point >= 0xD800 && point <= 0xDFFF)) return false;
        }
        if constexpr (sizeof(wchar_t) == 2) {
            if (point > 0xFFFF) {
                point -= 0x10000;
                text.push_back(static_cast<wchar_t>(0xD800 + (point >> 10)));
                point = 0xDC00 + (point & 0x3FF);
            }
        }
        text.push_back(static_cast<wchar_t>(point));
    }
    return true;
}
}

std::optional<CodeEntry> ParseCodeEntry(std::string_view line) {
    if (line.empty() || line.front() == '#') return std::nullopt;
    size_t tab = line.find('\t');
    if (tab == 0 || tab == std::string_view::npos) return std::nullopt;
    auto code = line.substr(tab + 1);
    if (code.empty() || code.size() > 4 || code.find_first_not_of("abcdefghijklmnopqrstuvwxyz") != code.npos) {
        return std::nullopt;
    }
    auto bytes = line.substr(0, tab);
    CodeEntry entry;
    if (bytes.find_first_of(std::string_view("\0\n", 2)) != bytes.npos || !DecodeUtf8(bytes, entry.text)) {
        return std::nullopt;
    }
    entry.code.assign(code.begin(), code.end());
    return entry;
}

bool CodeTable::Load(const std::filesystem::path& path, const wchar_t* build_version) {
    std::ifstream input(path, std::ios::binary);
    if (!input) return false;

    decltype(entries_) entries;
    std::string line;
    bool first_line = true;
    while (std::getline(input, line)) {
        if (first_line && line.compare(0, utf8_bom.size(), utf8_bom) == 0) line.erase(0, utf8_bom.size());
        first_line = false;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (auto entry = ParseCodeEntry(line)) entries[entry->code].push_back(std::move(entry->text));
    }
    if (!input.eof() || input.bad()) return false;
    if (build_version) entries.insert_or_assign(L"oovv", std::vector<std::wstring>{build_version});
    entries_.swap(entries);
    loaded_ = true;
    return true;
}

const std::vector<std::wstring>* CodeTable::Find(const wchar_t* code) const {
    auto match = entries_.find(code);
    return match == entries_.end() ? nullptr : &match->second;
}
