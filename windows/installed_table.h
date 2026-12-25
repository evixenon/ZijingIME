#pragma once

#include <filesystem>

inline std::filesystem::path InstalledTablePath(const std::filesystem::path& binary) {
    return binary.parent_path().parent_path().parent_path() / L"data" / L"default.tsv";
}

inline std::filesystem::path InstalledSearchPath(const std::filesystem::path& binary) {
    return binary.parent_path() / L"ZijingSearch.tsv";
}
