#include "table_file.h"
#include <windows.h>
#include <algorithm>
#include <cstddef>
#include <cstring>
#include <new>
#include <system_error>
#include <vector>

namespace {
[[noreturn]] void FileError(DWORD error = GetLastError()) {
    throw std::system_error(error, std::system_category());
}

struct File {
    HANDLE handle;
    explicit File(HANDLE value) : handle(value) {}
    File(const File&) = delete;
    File& operator=(const File&) = delete;
    ~File() { if (handle != INVALID_HANDLE_VALUE) CloseHandle(handle); }
};

std::string Read(HANDLE file) {
    std::string bytes;
    char buffer[32768];
    DWORD count;
    do {
        if (!ReadFile(file, buffer, sizeof(buffer), &count, nullptr)) FileError();
        bytes.append(buffer, count);
    } while (count);
    return bytes;
}

bool Missing(DWORD error) {
    return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND;
}
void CopyDacl(HANDLE target, HANDLE temp) {
    DWORD size = 0;
    GetKernelObjectSecurity(target, DACL_SECURITY_INFORMATION, nullptr, 0, &size);
    if (!size) FileError();
    std::vector<BYTE> descriptor(size);
    if (!GetKernelObjectSecurity(target, DACL_SECURITY_INFORMATION, descriptor.data(), size, &size) ||
        !SetKernelObjectSecurity(temp, DACL_SECURITY_INFORMATION, descriptor.data())) FileError();
}

bool StillAtPath(const std::filesystem::path& path, HANDLE target) {
    File current(CreateFileW(path.c_str(), FILE_READ_ATTRIBUTES,
                             FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                             nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr));
    if (current.handle == INVALID_HANDLE_VALUE) {
        DWORD error = GetLastError();
        if (Missing(error)) return false;
        FileError(error);
    }
    BY_HANDLE_FILE_INFORMATION original, named;
    if (!GetFileInformationByHandle(target, &original) ||
        !GetFileInformationByHandle(current.handle, &named)) FileError();
    return original.dwVolumeSerialNumber == named.dwVolumeSerialNumber &&
           original.nFileIndexHigh == named.nFileIndexHigh && original.nFileIndexLow == named.nFileIndexLow;
}

void Replace(HANDLE temp, const std::filesystem::path& path) {
    const auto& name = path.native();
    size_t length = name.size() * sizeof(wchar_t);
    std::vector<BYTE> buffer(sizeof(FILE_RENAME_INFO) + length);
    auto* rename = new (buffer.data()) FILE_RENAME_INFO{};
    // Older MinGW headers expose only ReplaceIfExists in the flags union.
    constexpr DWORD flags = 0x1 | 0x2; // FILE_RENAME_REPLACE_IF_EXISTS | FILE_RENAME_POSIX_SEMANTICS
    std::memcpy(buffer.data(), &flags, sizeof(flags));
    rename->FileNameLength = static_cast<DWORD>(length);
    std::memcpy(buffer.data() + offsetof(FILE_RENAME_INFO, FileName), name.data(), length);
    if (!SetFileInformationByHandle(temp, FileRenameInfoEx, rename, static_cast<DWORD>(buffer.size()))) FileError();
}

}

std::string ReadTable(const std::filesystem::path& path) {
    File file(CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                          nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr));
    if (file.handle == INVALID_HANDLE_VALUE) FileError();
    return Read(file.handle);
}

bool SaveTable(const std::filesystem::path& path, const std::string& original, const std::string& updated) {
    if (original == updated) return true;
    // Exclude other writers from the comparison through the atomic rename.
    File target(CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_DELETE,
                            nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr));
    if (target.handle == INVALID_HANDLE_VALUE) {
        DWORD error = GetLastError();
        if (Missing(error)) return false;
        FileError(error);
    }
    if (Read(target.handle) != original) return false;

    auto temp_path = path;
    temp_path += L"." + std::to_wstring(GetCurrentProcessId()) + L"." + std::to_wstring(GetTickCount()) + L".tmp";
    File temp(CreateFileW(temp_path.c_str(), GENERIC_WRITE | DELETE | WRITE_DAC, 0, nullptr,
                          CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr));
    if (temp.handle == INVALID_HANDLE_VALUE) FileError();
    FILE_DISPOSITION_INFO remove{TRUE};
    try {
        for (size_t offset = 0; offset < updated.size();) {
            DWORD count = static_cast<DWORD>(std::min<size_t>(updated.size() - offset, 1 << 20));
            DWORD written;
            if (!WriteFile(temp.handle, updated.data() + offset, count, &written, nullptr)) FileError();
            if (!written) FileError(ERROR_WRITE_FAULT);
            offset += written;
        }
        CopyDacl(target.handle, temp.handle);
        if (!FlushFileBuffers(temp.handle)) FileError();
        if (StillAtPath(path, target.handle)) {
            Replace(temp.handle, path);
            return true;
        }
        SetFileInformationByHandle(temp.handle, FileDispositionInfo, &remove, sizeof(remove));
        return false;
    } catch (...) {
        SetFileInformationByHandle(temp.handle, FileDispositionInfo, &remove, sizeof(remove));
        throw;
    }
}
