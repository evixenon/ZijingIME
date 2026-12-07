#pragma once

#include <filesystem>
#include <string>

std::string ReadTable(const std::filesystem::path& path);
// Returns false if the file has changed since it was read.
bool SaveTable(const std::filesystem::path& path, const std::string& original, const std::string& updated);
