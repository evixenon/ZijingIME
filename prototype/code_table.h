#pragma once

#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>

class CodeTable {
    std::unordered_map<std::wstring, std::vector<std::wstring>> entries_;
public:
    bool Load(const std::filesystem::path& path);
    const std::vector<std::wstring>* Find(const wchar_t* code) const;
};
