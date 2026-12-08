@echo off
wpeinit

rem Find the USB volume containing the XboxRuntime package. WinPE's X:
rem RAM disk is not assumed to be the physical USB device.
for %%D in (C D E F G H I J K L M N O P Q R S T U V W Y Z) do (
    if exist "%%D:\XboxRuntime\StartXboxRuntime.cmd" (
        call "%%D:\XboxRuntime\StartXboxRuntime.cmd"
        exit /b %errorlevel%
    )
)

echo XboxRuntime USB package was not found.
wpeutil reboot
