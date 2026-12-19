
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "main.h"
#include "../modules/xbe_loader/xbe_backend_api.h"

#include <string>
#include <vector>

namespace XboxRuntime
{
    static HINSTANCE g_module = nullptr;
    using ModuleStart = int (__cdecl*)();
    using ModuleStop = void (__cdecl*)();
    using LoadXbe = int (__cdecl*)(const wchar_t*);

    struct Module
    {
        const wchar_t* name;
        HMODULE handle = nullptr;
        ModuleStart start = nullptr;
        ModuleStop stop = nullptr;
        bool started = false;
    };

    // Keep this list synchronized with the actual CMake module targets.
    // Load the NV2A provider before the kernel, which attaches to its shared
    // GPU-memory view during ModuleStart.
    static std::vector<Module> modules =
    {
        { L"nv2a.dll" },
        { L"xbox_storage.dll" },
        { L"fatx.dll" },
        { L"xdvdfs.dll" },
        { L"audio.dll" },
        { L"input.dll" },
        { L"insignia_dns.dll" },
        { L"xbox_kernel.dll" },
        { L"static_recomp.dll" },
        { L"xbe_loader.dll" }
    };

    static std::wstring systemDirectory;
    static std::wstring runtimeDirectory;

    static bool running = false;

    static void Log(const wchar_t* message)
    {
        OutputDebugStringW(L"[XboxRuntime] ");
        OutputDebugStringW(message);
        OutputDebugStringW(L"\n");
    }

    static bool FindDirectories()
    {
        // Keep the host DLLs and guest process beside main.dll. The runtime
        // is relocatable and never installs its modules into Windows\System32.
        wchar_t modulePath[32768]{};
        const DWORD length = GetModuleFileNameW(
            g_module, modulePath, static_cast<DWORD>(_countof(modulePath)));
        if (!length || length >= _countof(modulePath))
            return false;

        runtimeDirectory.assign(modulePath, length);
        const size_t separator = runtimeDirectory.find_last_of(L"\\/");
        if (separator == std::wstring::npos)
            return false;
        runtimeDirectory.resize(separator);
        systemDirectory = runtimeDirectory;
        return true;
    }

    static std::wstring ModulePath(const wchar_t* name)
    {
        return runtimeDirectory + L"\\" + name;
    }

    static bool LoadModule(Module& module)
    {
        Log(module.name);

        std::wstring path = ModulePath(module.name);

        module.handle = LoadLibraryExW(
            path.c_str(),
            nullptr,
            LOAD_WITH_ALTERED_SEARCH_PATH
        );

        if (!module.handle)
        {
            Log(L"Module load failed.");
            return false;
        }

        module.start = reinterpret_cast<ModuleStart>(
            GetProcAddress(module.handle, "ModuleStart")
        );

        module.stop = reinterpret_cast<ModuleStop>(
            GetProcAddress(module.handle, "ModuleStop")
        );

        if (!module.start || !module.stop)
        {
            Log(L"Required module exports are missing.");
            FreeLibrary(module.handle);
            module.handle = nullptr;
            return false;
        }

        return true;
    }

    static void StopModules()
    {
        for (auto it = modules.rbegin();
             it != modules.rend();
             ++it)
        {
            if (it->started && it->stop)
            {
                Log(it->name);
                it->stop();
                it->started = false;
            }
        }

        for (auto it = modules.rbegin();
             it != modules.rend();
             ++it)
        {
            if (it->handle)
            {
                FreeLibrary(it->handle);
                it->handle = nullptr;
                it->start = nullptr;
                it->stop = nullptr;
            }
        }

        running = false;
    }

    static bool StartModules()
    {
        for (auto& module : modules)
        {
            if (!LoadModule(module))
            {
                StopModules();
                return false;
            }

            if (module.start() != 0)
            {
                Log(L"Module initialization failed.");

                // A failing module must clean up its own
                // partially initialized state.
                StopModules();
                return false;
            }

            module.started = true;
        }

        return true;
    }

    static bool RegisterGuestBackend()
    {
        Module* kernel = nullptr;
        Module* loader = nullptr;
        for (auto& module : modules) {
            if (std::wstring(module.name) == L"xbox_kernel.dll") kernel = &module;
            if (std::wstring(module.name) == L"xbe_loader.dll") loader = &module;
        }
        if (!kernel || !loader || !kernel->handle || !loader->handle) return false;

        using GetBackend = int (__cdecl*)(XBE_EXECUTION_BACKEND_V2*);
        using RegisterBackend = int (__cdecl*)(const XBE_EXECUTION_BACKEND_V2*);
        auto getBackend = reinterpret_cast<GetBackend>(
            GetProcAddress(kernel->handle, "XBE_GetExecutionBackendV2"));
        auto registerBackend = reinterpret_cast<RegisterBackend>(
            GetProcAddress(loader->handle, "XBE_RegisterExecutionBackendV2"));
        if (!getBackend || !registerBackend) {
            Log(L"ABI v2 backend provider or loader registration export is missing.");
            return false;
        }

        XBE_EXECUTION_BACKEND_V2 backend{};
        backend.size = sizeof(backend);
        backend.version = XBE_EXECUTION_BACKEND_V2_VERSION;
        if (getBackend(&backend) != 0 ||
            backend.size < sizeof(XBE_EXECUTION_BACKEND_V2) ||
            backend.version != XBE_EXECUTION_BACKEND_V2_VERSION ||
            registerBackend(&backend) != 0) {
            Log(L"Could not register the ABI v2 guest execution backend.");
            return false;
        }
        Log(L"ABI v2 guest execution backend registered.");
        return true;
    }

    static bool StartDashboard()
    {
        Module& loader = modules.back();

        if (!RegisterGuestBackend())
            return false;

        auto loadXbe = reinterpret_cast<LoadXbe>(
            GetProcAddress(loader.handle, "LoadXbe")
        );

        if (!loadXbe)
        {
            Log(L"LoadXbe export not found.");
            return false;
        }

        wchar_t configuredTitle[32768]{};
        const DWORD configuredLength = GetEnvironmentVariableW(
            L"XBOX_RUNTIME_XBE", configuredTitle,
            static_cast<DWORD>(_countof(configuredTitle)));
        std::wstring dashboard;
        if (configuredLength > 0 && configuredLength < _countof(configuredTitle)) {
            dashboard.assign(configuredTitle, configuredLength);
        } else if (configuredLength == 0) {
            dashboard = runtimeDirectory + L"\\dashboard.xbe";
        } else {
            Log(L"XBOX_RUNTIME_XBE is too long; refusing to truncate the title path.");
            return false;
        }

        Module* kernel = nullptr;
        for (auto& module : modules)
            if (std::wstring(module.name) == L"xbox_kernel.dll") kernel = &module;
        using SetTitlePath = int (__cdecl*)(const wchar_t*);
        auto setTitlePath = kernel ? reinterpret_cast<SetTitlePath>(
            GetProcAddress(kernel->handle, "XboxKernelSetGuestTitlePath")) : nullptr;
        if (!setTitlePath || setTitlePath(dashboard.c_str()) != 0) {
            Log(L"Could not pass dashboard path to guest kernel.");
            return false;
        }

        Log(L"Loading dashboard.xbe");

        return loadXbe(dashboard.c_str()) == 0;
    }
}

extern "C" int __cdecl MainStart()
{
    using namespace XboxRuntime;

    if (running)
        return 0;

    Log(L"Initializing XboxRuntime.");

    if (!FindDirectories())
    {
        Log(L"Could not locate system directories.");
        return 1;
    }

    if (!StartModules())
        return 2;

    // Discover Xbox-compatible storage before the guest process is created.
    // The storage module exports the scanner; its environment configuration
    // is inherited by xbe_guest32, where the bridge registers the mounts.
    Module* storage = nullptr;
    for (auto& module : modules)
        if (std::wstring(module.name) == L"xbox_storage.dll") storage = &module;
    using DiscoverStorage = int (__cdecl*)(DWORD*);
    auto discoverStorage = storage && storage->handle
        ? reinterpret_cast<DiscoverStorage>(
            GetProcAddress(storage->handle, "XboxStorageDiscoverAndConfigure"))
        : nullptr;
    if (discoverStorage) {
        DWORD discovered = 0;
        const int discoveryStatus = discoverStorage(&discovered);
        if (discoveryStatus == ERROR_SUCCESS) {
            Log(L"Automatic storage discovery configured Xbox FATX/XDVDFS media.");
        } else if (discoveryStatus == ERROR_NOT_FOUND) {
            Log(L"No Xbox FATX partitions or XDVDFS optical media found; continuing.");
        } else {
            Log(L"Storage discovery encountered an error; continuing without auto-mounted media.");
        }
    } else {
        Log(L"Storage discovery export unavailable; continuing with explicit configuration.");
    }

    if (!StartDashboard())
    {
        StopModules();
        return 3;
    }

    running = true;

    Log(L"XboxRuntime initialized.");

    return 0;
}

extern "C" void __cdecl MainStop()
{
    using namespace XboxRuntime;

    if (!running)
        return;

    Log(L"Shutting down XboxRuntime.");

    StopModules();

    Log(L"XboxRuntime stopped.");
}

BOOL WINAPI DllMain(
    HINSTANCE instance,
    DWORD reason,
    LPVOID)
{
    if (reason == DLL_PROCESS_ATTACH)
        XboxRuntime::g_module = instance;
    return TRUE;
}
