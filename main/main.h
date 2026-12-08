
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

__declspec(dllexport) int __cdecl MainStart();
__declspec(dllexport) void __cdecl MainStop();
__declspec(dllexport) void __cdecl MainOnDeviceChange(WPARAM event, LPARAM data);

#ifdef __cplusplus
}
#endif
