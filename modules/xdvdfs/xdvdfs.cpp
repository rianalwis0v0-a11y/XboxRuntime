#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winioctl.h>
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <fstream>
#include <limits>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "xdvdfs.h"

namespace {
constexpr uint64_t kSector = 2048;
constexpr uint64_t kDescriptorOffset = 32 * kSector;
constexpr char kMagic[] = "MICROSOFT*XBOX*MEDIA";

struct Entry {
    uint32_t sector = 0;
    uint32_t size = 0;
    uint8_t attributes = 0;
    std::string name;
    bool directory = false;
};
struct Volume {
    HANDLE file = INVALID_HANDLE_VALUE;
    uint64_t imageSize = 0;
    uint64_t partition = 0;
    uint32_t rootSector = 0;
    uint32_t rootSize = 0;
    uint64_t directoryBytesParsed = 0;
    std::unordered_map<std::string, Entry> entries;
    bool open = false;
};
Volume g_volume;
std::mutex g_mutex;
bool g_started = false;

uint16_t U16(const uint8_t* p) { return uint16_t(p[0] | (uint16_t(p[1]) << 8)); }
uint32_t U32(const uint8_t* p) { return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24); }
bool RangeOK(uint64_t offset, uint64_t length, uint64_t total) {
    return offset <= total && length <= total - offset;
}
std::string Normalize(const char* path) {
    if (!path) return {};
    std::string out;
    while (*path == '/' || *path == '\\') ++path;
    for (; *path; ++path) {
        char c = *path == '\\' ? '/' : *path;
        if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
        out.push_back(c);
    }
    while (!out.empty() && out.back() == '/') out.pop_back();
    return out;
}
bool ReadAt(Volume& v, uint64_t offset, void* buffer, size_t bytes) {
    if (v.file == INVALID_HANDLE_VALUE || !RangeOK(offset, bytes, v.imageSize) || offset > uint64_t(INT64_MAX)) return false;
    if (!bytes) return true;
    const uint64_t alignedOffset = offset & ~(kSector - 1);
    const uint64_t skip = offset - alignedOffset;
    const uint64_t requested = skip + bytes;
    const uint64_t alignedLength = (requested + kSector - 1) & ~(kSector - 1);
    if (!RangeOK(alignedOffset, alignedLength, v.imageSize) || alignedLength > SIZE_MAX) return false;
    std::vector<uint8_t> aligned(static_cast<size_t>(alignedLength));
    LARGE_INTEGER position{};
    position.QuadPart = static_cast<LONGLONG>(alignedOffset);
    if (!SetFilePointerEx(v.file, position, nullptr, FILE_BEGIN)) return false;
    size_t done = 0;
    while (done < aligned.size()) {
        DWORD amount = static_cast<DWORD>((std::min)(aligned.size() - done, size_t(1u << 20)));
        amount -= amount % DWORD(kSector);
        if (!amount) return false;
        DWORD received = 0;
        if (!ReadFile(v.file, aligned.data() + done, amount, &received, nullptr) || received != amount) return false;
        done += received;
    }
    std::memcpy(buffer, aligned.data() + static_cast<size_t>(skip), bytes);
    return true;
}
bool ParseDescriptor(Volume& v, uint64_t partition) {
    uint8_t descriptor[kSector]{};
    if (!RangeOK(partition + kDescriptorOffset, kSector, v.imageSize) ||
        !ReadAt(v, partition + kDescriptorOffset, descriptor, sizeof(descriptor))) return false;
    if (std::memcmp(descriptor, kMagic, 20) != 0 ||
        std::memcmp(descriptor + 0x7EC, kMagic, 20) != 0) return false;
    const uint32_t rootSector = U32(descriptor + 0x14);
    const uint32_t rootSize = U32(descriptor + 0x18);
    if ((rootSector == 0) != (rootSize == 0)) return false;
    if (rootSize && !RangeOK(partition + uint64_t(rootSector) * kSector, rootSize, v.imageSize)) return false;
    v.partition = partition;
    v.rootSector = rootSector;
    v.rootSize = rootSize;
    return true;
}
bool ParseDirectory(Volume& v, const std::string& parent, uint32_t sector, uint32_t size, unsigned depth = 0) {
    if (!size) return true;
    if (depth >= 128) return false;
    if (size > 16u * 1024u * 1024u || v.directoryBytesParsed > 128u * 1024u * 1024u - size) return false;
    v.directoryBytesParsed += size;
    const uint64_t tableOffset = v.partition + uint64_t(sector) * kSector;
    if (!RangeOK(tableOffset, size, v.imageSize)) return false;
    std::vector<uint8_t> table(size);
    if (!ReadAt(v, tableOffset, table.data(), table.size())) return false;

    std::vector<uint32_t> stack{0};
    std::unordered_set<uint32_t> visited;
    while (!stack.empty()) {
        const uint32_t offset = stack.back();
        stack.pop_back();
        if (!visited.insert(offset).second) continue;
        if (visited.size() > 100000) return false;
        if (offset > size || size - offset < 14) return false;
        const uint8_t* p = table.data() + offset;
        const uint16_t left = U16(p);
        const uint16_t right = U16(p + 2);
        const uint32_t fileSector = U32(p + 4);
        const uint32_t fileSize = U32(p + 8);
        const uint8_t attributes = p[12];
        const uint8_t nameLength = p[13];
        if (!nameLength || nameLength > 255 || uint32_t(14 + nameLength) > size - offset) return false;
        const uint32_t entryBytes = (14u + nameLength + 3u) & ~3u;
        if (entryBytes > size - offset) return false;
        std::string name(reinterpret_cast<const char*>(p + 14), nameLength);
        if (name.find('/') != std::string::npos || name.find('\\') != std::string::npos ||
            name == "." || name == "..") return false;
        const std::string key = parent.empty() ? Normalize(name.c_str()) : parent + "/" + Normalize(name.c_str());
        Entry entry{fileSector, fileSize, attributes, name, (attributes & 0x10) != 0};
        if (v.entries.size() >= 500000 || !v.entries.emplace(key, entry).second) return false;
        if (entry.directory) {
            if (fileSize && !ParseDirectory(v, key, fileSector, fileSize, depth + 1)) return false;
        } else if (fileSize) {
            const uint64_t dataOffset = v.partition + uint64_t(fileSector) * kSector;
            if (!RangeOK(dataOffset, fileSize, v.imageSize)) return false;
        }
        // Both encodings have appeared in published descriptions: zero and
        // 0xffff mean no child. Treat either as absent, with cycle/bounds checks.
        if (right != 0 && right != 0xFFFF) stack.push_back(uint32_t(right) * 4u);
        if (left != 0 && left != 0xFFFF) stack.push_back(uint32_t(left) * 4u);
    }
    return true;
}
void CloseUnlocked() {
    if (g_volume.file != INVALID_HANDLE_VALUE) CloseHandle(g_volume.file);
    g_volume.file = INVALID_HANDLE_VALUE;
    g_volume.entries.clear();
    g_volume.open = false;
    g_volume.imageSize = g_volume.partition = 0;
    g_volume.rootSector = g_volume.rootSize = 0;
    g_volume.directoryBytesParsed = 0;
}
}

extern "C" int __cdecl ModuleStart(void) {
    std::lock_guard<std::mutex> lock(g_mutex);
    g_started = true;
    OutputDebugStringW(L"[XboxRuntime:XDVDFS] Read-only disc filesystem ready.\n");
    return 0;
}
extern "C" void __cdecl ModuleStop(void) {
    std::lock_guard<std::mutex> lock(g_mutex);
    CloseUnlocked();
    g_started = false;
}
extern "C" void __cdecl XDVDFS_CloseImage(void) {
    std::lock_guard<std::mutex> lock(g_mutex);
    CloseUnlocked();
}
extern "C" int __cdecl XDVDFS_OpenImage(const wchar_t* imagePath, XDVDFS_VOLUME_INFO* info) {
    if (!imagePath || !*imagePath || !info) return 1;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_started) return 2;
    CloseUnlocked();
    // Regular images and physical optical devices share one read-only
    // random-access handle. For a DVD drive, imagePath is e.g. \\\\.\\D:.
    g_volume.file = CreateFileW(imagePath, GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL | FILE_FLAG_RANDOM_ACCESS, nullptr);
    if (g_volume.file == INVALID_HANDLE_VALUE) return 3;
    LARGE_INTEGER end{};
    if (!GetFileSizeEx(g_volume.file, &end) || end.QuadPart <= 0) {
        GET_LENGTH_INFORMATION lengthInfo{};
        DWORD returned = 0;
        if (!DeviceIoControl(g_volume.file, IOCTL_DISK_GET_LENGTH_INFO,
                nullptr, 0, &lengthInfo, sizeof(lengthInfo), &returned, nullptr) ||
            lengthInfo.Length.QuadPart <= 0) {
            CloseUnlocked();
            return 4;
        }
        end = lengthInfo.Length;
    }
    g_volume.imageSize = static_cast<uint64_t>(end.QuadPart);

    // Raw XISO and common redump/original-Xbox game-partition layouts.
    const uint64_t candidates[] = { 0, 0x02080000ull, 0x0FD90000ull, 0x18300000ull };
    bool found = false;
    for (uint64_t base : candidates) {
        if (ParseDescriptor(g_volume, base)) { found = true; break; }
    }
    if (!found) { CloseUnlocked(); return 5; }
    if (g_volume.rootSize && !ParseDirectory(g_volume, "", g_volume.rootSector, g_volume.rootSize)) {
        CloseUnlocked(); return 6;
    }
    g_volume.open = true;
    info->partitionOffset = g_volume.partition;
    info->rootDirectorySector = g_volume.rootSector;
    info->rootDirectorySize = g_volume.rootSize;
    info->imageSize = g_volume.imageSize;
    return 0;
}
extern "C" int __cdecl XDVDFS_GetFileInfo(const char* path, XDVDFS_FILE_INFO* info) {
    if (!path || !info) return 1;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_started || !g_volume.open) return 2;
    const auto it = g_volume.entries.find(Normalize(path));
    if (it == g_volume.entries.end()) return 3;
    const Entry& e = it->second;
    std::memset(info, 0, sizeof(*info));
    info->startSector = e.sector;
    info->size = e.size;
    info->attributes = e.attributes;
    info->nameLength = static_cast<uint8_t>((std::min)(e.name.size(), size_t(255)));
    std::memcpy(info->name, e.name.data(), info->nameLength);
    return 0;
}
extern "C" int __cdecl XDVDFS_ReadFile(const char* path, uint64_t offset, void* buffer, uint32_t bytesToRead, uint32_t* bytesRead) {
    if (bytesRead) *bytesRead = 0;
    if (!path || (!buffer && bytesToRead) || !bytesRead) return 1;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_started || !g_volume.open) return 2;
    const auto it = g_volume.entries.find(Normalize(path));
    if (it == g_volume.entries.end()) return 3;
    const Entry& e = it->second;
    if (e.directory) return 4;
    if (offset > e.size) return 5;
    const uint32_t count = static_cast<uint32_t>((std::min)(uint64_t(bytesToRead), uint64_t(e.size) - offset));
    if (!count) return 0;
    const uint64_t dataOffset = g_volume.partition + uint64_t(e.sector) * kSector + offset;
    if (!ReadAt(g_volume, dataOffset, buffer, count)) return 6;
    *bytesRead = count;
    return 0;
}
extern "C" int __cdecl XDVDFS_ExtractImageW(const wchar_t* destinationRoot) {
    if (!destinationRoot || !*destinationRoot) return 1;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_started || !g_volume.open) return 2;
    std::wstring root(destinationRoot);
    while (root.size() > 3 && (root.back() == L'\\' || root.back() == L'/')) root.pop_back();
    if (!CreateDirectoryW(root.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS) return 3;
    for (const auto& pair : g_volume.entries) {
        const Entry& entry = pair.second;
        std::wstring relative;
        relative.reserve(pair.first.size());
        for (char c : pair.first) relative.push_back(c == '/' ? L'\\' : static_cast<wchar_t>(static_cast<unsigned char>(c)));
        std::wstring output = root + L'\\' + relative;
        size_t slash = output.find_last_of(L'\\');
        if (slash != std::wstring::npos) {
            std::wstring parent = output.substr(0, slash);
            size_t cursor = root.size();
            while (cursor < parent.size()) {
                size_t next = parent.find(L'\\', cursor + 1);
                if (next == std::wstring::npos) next = parent.size();
                std::wstring component = parent.substr(0, next);
                if (!component.empty() && !CreateDirectoryW(component.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS) return 4;
                cursor = next;
            }
        }
        if (entry.directory) {
            if (!CreateDirectoryW(output.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS) return 5;
            continue;
        }
        HANDLE destination = CreateFileW(output.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (destination == INVALID_HANDLE_VALUE) return 6;
        uint64_t offset = 0;
        bool ok = true;
        std::vector<uint8_t> buffer(1024 * 1024);
        while (offset < entry.size) {
            uint32_t amount = static_cast<uint32_t>((std::min)(uint64_t(buffer.size()), uint64_t(entry.size) - offset));
            const uint64_t source = g_volume.partition + uint64_t(entry.sector) * kSector + offset;
            if (!ReadAt(g_volume, source, buffer.data(), amount)) { ok = false; break; }
            DWORD written = 0;
            if (!WriteFile(destination, buffer.data(), amount, &written, nullptr) || written != amount) { ok = false; break; }
            offset += amount;
        }
        if (ok) ok = FlushFileBuffers(destination) != FALSE;
        CloseHandle(destination);
        if (!ok) return 7;
    }
    return 0;
}
BOOL WINAPI DllMain(HINSTANCE, DWORD, LPVOID) { return TRUE; }
