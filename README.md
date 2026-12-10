# XboxRuntime

XboxRuntime is an experimental Original Xbox compatibility runtime for Windows. It separates the x64 host from a native x86 guest process. It is under active development; passing smoke tests does not imply retail-game compatibility.

## Repository layout

| Path | Responsibility |
| --- | --- |
| `.github/workflows/` | Windows CI for the XBE loader, x86 guest, kernel, and XNet tests |
| `boot/` | Windows boot/launcher application |
| `docs/` | Architecture, ABI, filesystem, NV2A, and networking notes |
| `guest32/` | Native x86 guest process, kernel API compatibility, XNet/XSocket, GPU IPC, and filesystem bridges |
| `main/` | x64 host runtime orchestrator and module lifecycle |
| `modules/audio/` | PCM16 host audio transport |
| `modules/fatx/` | FATX filesystem and provider |
| `modules/input/` | XInput-backed controller bridge |
| `modules/insignia_dns/` | Insignia DNS zone resolver |
| `modules/nv2a/` | NV2A provider and renderer bridge |
| `modules/xbe_loader/` | Bounded XBE parser, image mapper, and execution-backend handoff |
| `modules/xbox_kernel/` | Host-side kernel execution backend and GPU service |
| `modules/xbox_storage/` | Host storage discovery |
| `modules/xdvdfs/` | Read-only XDVDFS parser/provider |
| `tests/` | Host, guest, filesystem, loader, kernel, GPU, and networking smoke tests |
| `third_party/xboxrecomp/` | Pinned upstream submodule used by the NV2A provider |
| `tools/` | Kernel export catalogues and audit scripts |

## Architecture

- `boot.exe` starts the host runtime DLL.
- The x64 host loads subsystem modules and registers the kernel's ABI v2 execution backend with the XBE loader.
- The XBE loader validates the file and delegates guest image mapping and execution to the backend; it does not call an Xbox entry point as a Windows function.
- Xbox title code runs in a separate 32-bit guest process. Guest pointers and handles remain 32-bit values; host pointers are not passed through the guest IPC protocol.
- The kernel backend uses the NV2A provider for GPU register, memory, and command services.
- FATX, XDVDFS, audio, input, networking, and DNS are separate subsystem boundaries with their own limitations and tests.

## Build and test

There is not yet one verified root-level CMake build entrypoint. Use the subsystem project and workflow that matches the change.

The x86 guest and XNet tests can be configured on Windows with:

```powershell
cmake -S guest32 -B build-guest32 -A Win32
cmake --build build-guest32 --config Release --target xbe_guest32 network_smoke guest_api_registry_smoke
ctest --test-dir build-guest32 -C Release --output-on-failure
```

The portable XBE parser tests can be run with a C++17 compiler:

```sh
c++ -std=c++17 -Wall -Wextra -Wpedantic -Werror \
  tests/xbe_format_tests.cpp modules/xbe_loader/xbe_format.cpp \
  -o xbe_format_tests
./xbe_format_tests
```

The GitHub Actions workflows are the authoritative record of CI status. Record failures and unsupported behavior explicitly; a successful build or smoke test is not proof of a retail game boot.

## Current limitations

- The execution backend has passed synthetic x86 guest/TLS smoke coverage, but general retail XBE compatibility is not certified.
- XBE structural validation does not authenticate the RSA signature or implement Xbox secure-boot policy.
- XNet key bookkeeping and selected DNS/socket APIs are implemented; encrypted Xbox System Link, online sign-in, and full QoS wire behavior are not complete.
- NV2A translation and DMA/AGP support remain incomplete; successful guest entry does not prove a rendered frame.
- Audio is a PCM16 transport, not a complete DirectSound/MCPX implementation.
- XDVDFS is read-only; FATX and physical-media support remain subject to the documented provider limits.

## Branch policy

- `main` is the canonical integration branch.
- Integrate feature work only after checking ancestry, overlapping files, dependencies, licensing, and CI.
- Keep unfinished or diagnostic work on its feature branch until it is integrated and validated.
- Delete a feature branch only after its unique changes are present in `main` or intentionally archived.

## Licensing

Check the license and provenance of every imported source file before copying or modifying it. Preserve third-party notices and attribution. The top-level license does not override third-party license obligations.


## Windows runtime package

The x64 host build now has a root CMake entry point:

```powershell
cmake -S . -B build-host -A x64
cmake --build build-host --config Release
```

The NV2A provider and x64 kernel backend are built separately because the
pinned `xboxrecomp` dependency defines a target with the same internal name
as the host kernel module:

```powershell
cmake -S modules/nv2a -B build-nv2a -A x64
cmake --build build-nv2a --config Release --target nv2a
cmake -S modules/xbox_kernel -B build-kernel -A x64
cmake --build build-kernel --config Release --target xbox_kernel
```

The guest process is a separate Win32 build:

```powershell
cmake -S guest32 -B build-guest32 -A Win32
cmake --build build-guest32 --config Release --target xbe_guest32 network_smoke guest_api_registry_smoke
ctest --test-dir build-guest32 -C Release --output-on-failure -R "^(network_smoke|guest_api_registry_smoke)$"
```

The Windows runtime workflow assembles the x64 host DLLs, `boot.exe`, and
32-bit `xbe_guest32.exe` into one relocatable package. Put a legally obtained
`dashboard.xbe` beside the launcher, or set `XBOX_RUNTIME_XBE` to a title XBE
path before starting it. A successful package build is not proof of retail
title compatibility, complete NV2A rendering, or Xbox online interoperability.
