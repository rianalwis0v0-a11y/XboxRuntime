#pragma once
#ifndef XBOX_RUNTIME_STATIC_RECOMP_API_H
#define XBOX_RUNTIME_STATIC_RECOMP_API_H

#include <cstdint>
#include "xbe_backend_api.h"

#define XBR_STATIC_RECOMP_ABI_V1 1u

// Host services exposed to a title-specific recompiled module. All guest
// addresses remain 32-bit Xbox virtual addresses; callbacks validate ranges.
struct XBR_STATIC_RECOMP_HOST_V1 {
    std::uint32_t size;
    std::uint32_t version;
    void* context;
    void* (__cdecl* translateGuestAddress)(std::uint32_t address,
                                           std::uint32_t length,
                                           std::uint32_t access,
                                           void* context);
    void (__cdecl* log)(std::uint32_t level, const char* message,
                        void* context);
};

// Exported by each title-specific native module as
// XboxRecompGetTitleApiV1. The module is loaded into the XboxRuntime host
// process; its code remains resident until unload after title shutdown.
struct XBR_STATIC_RECOMP_TITLE_API_V1 {
    std::uint32_t size;
    std::uint32_t version;
    std::uint8_t xbeSha256[32];
    std::uint32_t requiredHostApiVersion;
    int (__cdecl* initialize)(const XBR_STATIC_RECOMP_HOST_V1* host,
                              const XBE_IMAGE_INFO* image,
                              std::uint8_t* xboxMemory,
                              std::uint32_t xboxMemorySize);
    int (__cdecl* execute)(std::uint32_t xboxEntryPoint);
    void (__cdecl* shutdown)();
};

using XBR_STATIC_RECOMP_GET_API_V1 =
    int (__cdecl*)(XBR_STATIC_RECOMP_TITLE_API_V1* api);

#ifdef __cplusplus
extern "C" {
#endif
__declspec(dllexport) int __cdecl ModuleStart();
__declspec(dllexport) void __cdecl ModuleStop();
__declspec(dllexport) int __cdecl StaticRecompLoadTitle(
    const wchar_t* modulePath, const XBE_IMAGE_INFO* image,
    std::uint8_t* xboxMemory, std::uint32_t xboxMemorySize,
    const std::uint8_t expectedXbeSha256[32]);
__declspec(dllexport) int __cdecl StaticRecompExecute();
__declspec(dllexport) void __cdecl StaticRecompUnloadTitle();
#ifdef __cplusplus
}
#endif

#endif
