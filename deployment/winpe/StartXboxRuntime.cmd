@echo off
setlocal EnableExtensions

rem Run this script from the XboxRuntime folder on the USB device.
rem X: is an Xbox guest drive mapping only; this script does not reassign
rem Windows drive letters or overwrite WinPE's RAM-disk X: volume.
set "XBOX_RUNTIME_BOOT_ROOT=%~d0\"

rem Find the internal dashboard volume. Search fixed disks only so the
rem optical drive and the USB boot medium are not selected as C:.
set "XBOX_RUNTIME_DASHBOARD_ROOT="
for %%D in (C D E F G H I J K L M N O P Q R S T U V W Y Z) do (
    if not defined XBOX_RUNTIME_DASHBOARD_ROOT (
        fsutil fsinfo drivetype %%D: 2>nul | findstr /i "Fixed Drive" >nul
        if not errorlevel 1 (
            if exist "%%D:\dashboard.xbe" set "XBOX_RUNTIME_DASHBOARD_ROOT=%%D:\"
            if exist "%%D:\xboxdash.xbe" set "XBOX_RUNTIME_DASHBOARD_ROOT=%%D:\"
            if exist "%%D:\XboxRuntime\dashboard.xbe" set "XBOX_RUNTIME_DASHBOARD_ROOT=%%D:\XboxRuntime"
            if exist "%%D:\XboxRuntime\xboxdash.xbe" set "XBOX_RUNTIME_DASHBOARD_ROOT=%%D:\XboxRuntime"
        )
    )
)

if not defined XBOX_RUNTIME_DASHBOARD_ROOT (
    echo XboxRuntime: no dashboard XBE found on an internal fixed disk.
    pause
    exit /b 2
)

set "XBOX_RUNTIME_DISC_CACHE_ROOT=%XBOX_RUNTIME_DASHBOARD_ROOT%\\_XboxRuntimeDiscCache"
if not exist "%~dp0boot.exe" (
    echo XboxRuntime: boot.exe is missing from %~dp0
    pause
    exit /b 3
)

echo Dashboard root: %XBOX_RUNTIME_DASHBOARD_ROOT%
echo Xbox guest X:   %XBOX_RUNTIME_BOOT_ROOT%
start "" /wait "%~dp0boot.exe"
exit /b %errorlevel%
