# XboxRuntime XDVDFS read-only media bridge

Prototype WDM x64 control driver plus a small user-mode sector-read client.

## Components

- `XboxXdvdfsReader.sys`: creates the secured control device `\\\\.\\XboxXdvdfsReader`.
- `sector_read_tool.cpp`: requests bounded sector reads and saves the returned bytes to a file.
- Shared IOCTL contract is currently documented in `xdvdfs_reader.h` and duplicated in the client to avoid pulling kernel headers into a user-mode build.

## Scope and limitations

This is **not a mounted filesystem**. It does not register an NT filesystem, create a drive letter, enumerate XDVDFS directories, or make Explorer browse Xbox media. The existing XDVDFS parser is user-mode code and still needs a filesystem adapter (e.g. a WinFsp-based mount service).

The bridge is an experimental read-only sector interface targeting `\\Device\\CdRom0`. It has no write IOCTL and cannot format or burn media. It currently assumes 2048-byte sectors and has not been verified against a physical Xbox disc. Optical-device raw/cooked read semantics, sector bounds, media changes, cancellation, and device selection require testing and refinement before use.

## Build

Build the x64 WDM driver with Visual Studio and the Windows 10/11 WDK, linking `Wdmsec.lib`. No prebuilt or fake SYS binary is committed. Driver compilation has not been verified in this repository session.

Build the client from a Visual Studio Developer Command Prompt:

```bat
cl /EHsc /W4 drivers\\xdvdfs_reader\\sector_read_tool.cpp
```

## Client usage

Only after a properly signed, administrator-installed driver is present and running:

```bat
sector_read_tool.exe 0 1 sector0.bin
```

Reads one sector starting at logical sector 0 and writes 2048 bytes. The client caps requests to 512 sectors (1 MiB). It is a diagnostic tool, not an XDVDFS image builder or burner.

## Safety

A kernel driver must be properly signed for normal loading. Do not disable Secure Boot or Windows security protections to load an unsigned test driver. Use a disposable test VM with test-signing configured by an administrator, or install a properly signed package.
