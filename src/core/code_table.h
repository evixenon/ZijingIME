#pragma once

#include <filesystem>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

class CodeTable {
    std::unordered_map<std::wstring, std::vector<std::wstring>> entries_;
    bool loaded_ = false;
public:
    bool Load(const std::filesystem::path& path, const wchar_t* build_version = nullptr);
    bool Available() const { return loaded_; }
    const std::vector<std::wstring>* Find(const wchar_t* code) const;
};

class SearchTable {
    struct Entry {
        std::wstring text, original;
        std::vector<std::wstring> sounds, shapes;
    };
    std::vector<Entry> entries_;
public:
    static constexpr size_t max_shape = 32;
    bool Load(const std::filesystem::path& path);
    bool Available() const { return !entries_.empty(); }
    std::vector<std::wstring> Find(std::wstring_view query) const;
    std::wstring Describe(const std::wstring& text) const;
};
