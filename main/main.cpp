
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commdlg.h>
#include <dbt.h>

#include "main.h"

#include <string>
#include <cstdint>
#include <algorithm>
#include <cwchar>
#include <vector>

namespace XboxRuntime
{
    using ModuleStart = int (__cdecl*)();
    using ModuleStop = void (__cdecl*)();
    using LoadXbe = int (__cdecl*)(const wchar_t*);

    struct XDVDFS_VOLUME_INFO {
        uint64_t partitionOffset;
        uint32_t rootDirectorySector;
        uint32_t rootDirectorySize;
        uint64_t imageSize;
    };
    struct XDVDFS_FILE_INFO {
        uint32_t startSector;
        uint32_t size;
        uint8_t attributes;
        uint8_t nameLength;
        char name[256];
    };
    static constexpr uint8_t XDVDFS_ATTR_DIRECTORY = 0x10;

    struct Module
    {
        const wchar_t* name;
        HMODULE handle = nullptr;
        ModuleStart start = nullptr;
        ModuleStop stop = nullptr;
        bool started = false;
    };

    // Only implemented modules are started. Add each remaining Xbox
    // subsystem when its real implementation and build target are ready.
    static std::vector<Module> modules =
    {
        { L"nv2a.dll" },
        { L"fatx.dll" },
        { L"input.dll" },
        { L"xdvdfs.dll" },
        { L"xbe_loader.dll" }
    };

    static std::wstring systemDirectory;
    static std::wstring runtimeDirectory;

    static bool running = false;
    static std::wstring activeDiscDevice;

    static void Log(const wchar_t* message)
    {
        OutputDebugStringW(L"[XboxRuntime] ");
        OutputDebugStringW(message);
        OutputDebugStringW(L"\n");
    }

    static bool FindDirectories()
    {
        wchar_t systemPath[32768]{};

        UINT length = GetSystemDirectoryW(
            systemPath,
            static_cast<UINT>(_countof(systemPath))
        );

        if (!length || length >= _countof(systemPath))
            return false;

        systemDirectory.assign(systemPath, length);

        // Resolve this DLL's own directory rather than assuming that
        // binaries were copied into Windows\\System32. This allows the
        // same package to run from a WinPE USB volume.
        HMODULE self = nullptr;
        if (!GetModuleHandleExW(
                GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                reinterpret_cast<LPCWSTR>(&FindDirectories), &self))
            return false;
        wchar_t modulePath[32768]{};
        length = GetModuleFileNameW(
            self, modulePath, static_cast<DWORD>(_countof(modulePath))
        );
        if (!length || length >= _countof(modulePath))
            return false;
        std::wstring moduleFile(modulePath, length);
        size_t separator = moduleFile.find_last_of(L"\\\\/");
        if (separator == std::wstring::npos)
            return false;
        runtimeDirectory = moduleFile.substr(0, separator);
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

    static bool FindDashboard(std::wstring& dashboardPath)
    {
        // GetLogicalDrives returns a bit for every currently assigned drive
        // letter (fixed, removable, optical, RAM disk, and mapped drives).
        const DWORD drives = GetLogicalDrives();
        if (!drives)
        {
            Log(L"Could not enumerate logical drives.");
            return false;
        }

        for (unsigned int index = 0; index < 26; ++index)
        {
            if ((drives & (1u << index)) == 0)
                continue;

            wchar_t root[] = L"A:\\\\";
            root[0] = static_cast<wchar_t>(L'A' + index);

            if (GetDriveTypeW(root) != DRIVE_FIXED)
                continue;

            const std::wstring driveRoot(root);

            // Prefer a dashboard placed directly in the drive root, then
            // support the conventional XboxRuntime subdirectory.
            const std::wstring candidates[] =
            {
                driveRoot + L"dashboard.xbe",
                driveRoot + L"XboxRuntime\\\\dashboard.xbe"
            };

            for (const auto& candidate : candidates)
            {
                const DWORD attributes = GetFileAttributesW(candidate.c_str());
                if (attributes != INVALID_FILE_ATTRIBUTES &&
                    (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0)
                {
                    dashboardPath = candidate;
                    const size_t separator = candidate.find_last_of(L"\\\\/");
                    if (separator != std::wstring::npos)
                    {
                        std::wstring dashboardRoot = candidate.substr(0, separator);
                        if (dashboardRoot.size() == 2 && dashboardRoot[1] == L':')
                            dashboardRoot += L"\\";
                        SetEnvironmentVariableW(L"XBOX_RUNTIME_DASHBOARD_ROOT", dashboardRoot.c_str());
                        if (GetEnvironmentVariableW(L"XBOX_RUNTIME_DISC_CACHE_ROOT", nullptr, 0) == 0)
                        {
                            std::wstring cacheRoot = dashboardRoot;
                            if (!cacheRoot.empty() && cacheRoot.back() != L'\\')
                                cacheRoot += L"\\";
                            cacheRoot += L"_XboxRuntimeDiscCache";
                            SetEnvironmentVariableW(L"XBOX_RUNTIME_DISC_CACHE_ROOT", cacheRoot.c_str());
                        }
                    }
                    Log(L"Found dashboard.xbe on an internal fixed drive.");
                    return true;
                }
            }
        }

        Log(L"dashboard.xbe was not found in any mounted drive root.");
        return false;
    }

    static bool SelectTitle(std::wstring& titlePath)
    {
        // A live-USB boot must enter the dashboard automatically; never
        // stop at a desktop file picker during startup.
        if (!FindDashboard(titlePath))
        {
            Log(L"No dashboard XBE found on an internal fixed disk.");
            return false;
        }
        return true;
    }

    static bool LaunchXbe(const std::wstring& title)
    {
        Module& loader = modules.back();
        auto loadXbe = reinterpret_cast<LoadXbe>(
            GetProcAddress(loader.handle, "LoadXbe")
        );
        if (!loadXbe)
        {
            Log(L"LoadXbe export not found.");
            return false;
        }
        Log(L"Starting XBE in the native x86 guest process.");
        return loadXbe(title.c_str()) == 0;
    }

    static std::wstring ReadEnvironment(const wchar_t* name)
    {
        std::vector<wchar_t> buffer(32768);
        DWORD length = GetEnvironmentVariableW(name, buffer.data(), DWORD(buffer.size()));
        if (!length || length >= buffer.size()) return {};
        return std::wstring(buffer.data(), length);
    }

    static bool TryLaunchInsertedDisc()
    {
        auto module = std::find_if(modules.begin(), modules.end(),
            [](const Module& item) { return wcscmp(item.name, L"xdvdfs.dll") == 0; });
        if (module == modules.end() || !module->handle) return false;

        using OpenImage = int (__cdecl*)(const wchar_t*, XDVDFS_VOLUME_INFO*);
        using CloseImage = void (__cdecl*)();
        using GetFileInfo = int (__cdecl*)(const char*, XDVDFS_FILE_INFO*);
        using ExtractImage = int (__cdecl*)(const wchar_t*);
        auto openImage = reinterpret_cast<OpenImage>(GetProcAddress(module->handle, "XDVDFS_OpenImage"));
        auto closeImage = reinterpret_cast<CloseImage>(GetProcAddress(module->handle, "XDVDFS_CloseImage"));
        auto getFileInfo = reinterpret_cast<GetFileInfo>(GetProcAddress(module->handle, "XDVDFS_GetFileInfo"));
        auto extractImage = reinterpret_cast<ExtractImage>(GetProcAddress(module->handle, "XDVDFS_ExtractImageW"));
        if (!openImage || !closeImage || !getFileInfo || !extractImage) return false;

        std::wstring cacheBase = ReadEnvironment(L"XBOX_RUNTIME_DISC_CACHE_ROOT");
        if (cacheBase.empty())
        {
            wchar_t temp[32768]{};
            DWORD length = GetTempPathW(DWORD(_countof(temp)), temp);
            if (!length || length >= _countof(temp)) return false;
            cacheBase = std::wstring(temp) + L"XboxRuntimeDiscCache";
        }
        if (!CreateDirectoryW(cacheBase.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS)
        {
            Log(L"Could not create the XDVDFS extraction cache.");
            return false;
        }

        const DWORD drives = GetLogicalDrives();
        for (unsigned int index = 0; index < 26; ++index)
        {
            if ((drives & (1u << index)) == 0) continue;
            const wchar_t letter = static_cast<wchar_t>(L'A' + index);
            wchar_t root[] = L"A:\\";
            root[0] = letter;
            if (GetDriveTypeW(root) != DRIVE_CDROM) continue;

            std::wstring device = L"\\\\.\\";
            device.push_back(letter);
            device += L":";
            if (device == activeDiscDevice) continue;

            XDVDFS_VOLUME_INFO volume{};
            if (openImage(device.c_str(), &volume) != 0) continue;

            XDVDFS_FILE_INFO defaultXbe{};
            if (getFileInfo("default.xbe", &defaultXbe) != 0 ||
                (defaultXbe.attributes & XDVDFS_ATTR_DIRECTORY) != 0)
            {
                closeImage();
                continue;
            }

            std::wstring destination = cacheBase + L"\\disc-" + letter +
                L"-" + std::to_wstring(GetTickCount64());
            if (!CreateDirectoryW(destination.c_str(), nullptr) ||
                extractImage(destination.c_str()) != 0)
            {
                closeImage();
                Log(L"XDVDFS disc extraction failed.");
                continue;
            }
            closeImage();

            const std::wstring title = destination + L"\\default.xbe";
            if (GetFileAttributesW(title.c_str()) == INVALID_FILE_ATTRIBUTES)
                continue;
            if (LaunchXbe(title))
            {
                activeDiscDevice = device;
                Log(L"Inserted Xbox DVD detected; default.xbe launched.");
                return true;
            }
        }
        return false;
    }

    static bool StartTitle()
    {
        // If a game disc is already inserted at power-on, prefer it over
        // the dashboard. Otherwise boot the dashboard from the HDD.
        if (TryLaunchInsertedDisc()) return true;
        std::wstring dashboard;
        if (!SelectTitle(dashboard)) return false;
        return LaunchXbe(dashboard);
    }

    static void HandleDeviceChange(WPARAM event)
    {
        if (event == DBT_DEVICEREMOVECOMPLETE)
            activeDiscDevice.clear();
        else if (event == DBT_DEVICEARRIVAL && running)
            TryLaunchInsertedDisc();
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

    if (!StartTitle())
    {
        StopModules();
        return 3;
    }

    running = true;

    Log(L"XboxRuntime host initialized; XBE guest entry thread started. Compatibility remains partial.");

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

extern "C" __declspec(dllexport) void __cdecl MainOnDeviceChange(WPARAM event, LPARAM)
{
    XboxRuntime::HandleDeviceChange(event);
}

BOOL WINAPI DllMain(
    HINSTANCE,
    DWORD,
    LPVOID)
{
    return TRUE;
}
