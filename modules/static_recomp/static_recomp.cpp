#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "static_recomp_api.h"

#include <cstring>
#include <mutex>
#include <string>

namespace {
std::mutex g_lock;
bool g_started = false;
HMODULE g_titleModule = nullptr;
XBR_STATIC_RECOMP_TITLE_API_V1 g_titleApi{};
XBR_STATIC_RECOMP_HOST_V1 g_hostApi{};
XBE_IMAGE_INFO g_image{};
std::uint8_t* g_xboxMemory = nullptr;
std::uint32_t g_xboxMemorySize = 0;

void Log(const wchar_t* message) {
    OutputDebugStringW(L"[XboxRuntime:StaticRecomp] ");
    OutputDebugStringW(message);
    OutputDebugStringW(L"\n");
}

void* __cdecl TranslateGuestAddress(std::uint32_t address,
                                    std::uint32_t length,
                                    std::uint32_t,
                                    void*) {
    if (!g_xboxMemory || !length || address < g_image.baseAddress)
        return nullptr;
    const std::uint64_t offset =
        static_cast<std::uint64_t>(address) - g_image.baseAddress;
    if (offset + length > g_xboxMemorySize)
        return nullptr;
    return g_xboxMemory + static_cast<std::size_t>(offset);
}

void __cdecl HostLog(std::uint32_t, const char* message, void*) {
    if (!message) return;
    OutputDebugStringA("[XboxRuntime:StaticRecomp] ");
    OutputDebugStringA(message);
    OutputDebugStringA("\n");
}

bool IsZeroHash(const std::uint8_t hash[32]) {
    std::uint8_t combined = 0;
    for (unsigned i = 0; i < 32; ++i) combined |= hash[i];
    return combined == 0;
}
}

extern "C" int __cdecl ModuleStart() {
    std::lock_guard<std::mutex> guard(g_lock);
    if (g_started) return 0;
    g_hostApi = {};
    g_hostApi.size = sizeof(g_hostApi);
    g_hostApi.version = XBR_STATIC_RECOMP_ABI_V1;
    g_hostApi.translateGuestAddress = TranslateGuestAddress;
    g_hostApi.log = HostLog;
    g_started = true;
    Log(L"Static recompilation host module initialized; no title module loaded.");
    return 0;
}

extern "C" void __cdecl StaticRecompUnloadTitle() {
    std::lock_guard<std::mutex> guard(g_lock);
    if (g_titleModule && g_titleApi.shutdown)
        g_titleApi.shutdown();
    g_titleApi = {};
    g_image = {};
    g_xboxMemory = nullptr;
    g_xboxMemorySize = 0;
    if (g_titleModule) {
        FreeLibrary(g_titleModule);
        g_titleModule = nullptr;
    }
}

extern "C" void __cdecl ModuleStop() {
    StaticRecompUnloadTitle();
    std::lock_guard<std::mutex> guard(g_lock);
    g_started = false;
    g_hostApi = {};
    Log(L"Static recompilation host module stopped.");
}

extern "C" int __cdecl StaticRecompLoadTitle(
    const wchar_t* modulePath, const XBE_IMAGE_INFO* image,
    std::uint8_t* xboxMemory, std::uint32_t xboxMemorySize,
    const std::uint8_t expectedXbeSha256[32]) {
    if (!modulePath || !*modulePath || !image || !xboxMemory ||
        !xboxMemorySize || !expectedXbeSha256 || IsZeroHash(expectedXbeSha256) ||
        !image->imageSize)
        return ERROR_INVALID_PARAMETER;

    // The supplied buffer is a contiguous view beginning at image->baseAddress.
    // Reject malformed 32-bit ranges before doing pointer arithmetic, and only
    // accept an entry point inside the loaded image (never an arbitrary host VA).
    const std::uint64_t imageEnd =
        static_cast<std::uint64_t>(image->baseAddress) + image->imageSize;
    if (imageEnd > (static_cast<std::uint64_t>(UINT32_MAX) + 1u) ||
        image->entryPoint < image->baseAddress ||
        static_cast<std::uint64_t>(image->entryPoint) >= imageEnd)
        return ERROR_BAD_EXE_FORMAT;

    std::lock_guard<std::mutex> guard(g_lock);
    if (!g_started) return ERROR_INVALID_STATE;
    if (g_titleModule) return ERROR_ALREADY_INITIALIZED;
    if (xboxMemorySize < image->imageSize) return ERROR_INSUFFICIENT_BUFFER;

    HMODULE module = LoadLibraryExW(modulePath, nullptr,
        LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
    if (!module) return static_cast<int>(GetLastError());

    auto getApi = reinterpret_cast<XBR_STATIC_RECOMP_GET_API_V1>(
        GetProcAddress(module, "XboxRecompGetTitleApiV1"));
    if (!getApi) {
        FreeLibrary(module);
        return ERROR_PROC_NOT_FOUND;
    }

    XBR_STATIC_RECOMP_TITLE_API_V1 api{};
    api.size = sizeof(api);
    if (getApi(&api) != 0 ||
        api.size < sizeof(XBR_STATIC_RECOMP_TITLE_API_V1) ||
        api.version != XBR_STATIC_RECOMP_ABI_V1 ||
        api.requiredHostApiVersion != XBR_STATIC_RECOMP_ABI_V1 ||
        !api.initialize || !api.execute || !api.shutdown ||
        std::memcmp(api.xbeSha256, expectedXbeSha256, 32) != 0) {
        FreeLibrary(module);
        return ERROR_REVISION_MISMATCH;
    }

    g_image = *image;
    g_xboxMemory = xboxMemory;
    g_xboxMemorySize = xboxMemorySize;
    if (api.initialize(&g_hostApi, &g_image, g_xboxMemory,
                       g_xboxMemorySize) != 0) {
        g_image = {};
        g_xboxMemory = nullptr;
        g_xboxMemorySize = 0;
        FreeLibrary(module);
        return ERROR_DLL_INIT_FAILED;
    }

    g_titleApi = api;
    g_titleModule = module;
    Log(L"Validated title module loaded into the host process memory.");
    return ERROR_SUCCESS;
}

extern "C" int __cdecl StaticRecompExecute() {
    std::lock_guard<std::mutex> guard(g_lock);
    if (!g_titleModule || !g_titleApi.execute)
        return ERROR_NOT_READY;
    return g_titleApi.execute(g_image.entryPoint);
}

BOOL WINAPI DllMain(HINSTANCE, DWORD, LPVOID) { return TRUE; }
