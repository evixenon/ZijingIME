#pragma once

#include <filesystem>
#include <string>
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
