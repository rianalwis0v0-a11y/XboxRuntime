# Static Recompilation Execution Mode

## Status

Design and integration audit. This document does not claim that static recompilation is implemented or that any recompiled title runs in XboxRuntime.

## User-visible contract

- Guest XBE execution remains available and remains the default.
- Static recompilation is an explicitly selected, optional execution mode.
- The original XBE remains the authoritative game image.
- Translation and native compilation happen ahead of title execution. Generated C, object files, and a native module may be cached or stored in a temporary build directory.
- At runtime, the native module is loaded into the XboxRuntime process. Its executable code is mapped into process memory (RAM); the runtime does not launch a separately installed game executable.
- The title's Xbox data sections, heap, stack, TLS, and address-sensitive structures must retain Xbox virtual-address semantics.
- Both execution modes must use the same XboxRuntime services for storage, input, audio, graphics, kernel APIs, and networking.
- Existing guest execution remains available as a fallback. A failed or unsupported recompilation must not silently switch modes or claim success.

## Audited architecture

The current host is x64 and the existing guest is a separate Win32/x86 process (guest32/CMakeLists.txt). The XBE loader maps a validated image and calls the registered ABI v2 backend (modules/xbe_loader/xbe_backend_api.h, modules/xbe_loader/xbe_loader.cpp). The host backend owns a shared guest-memory mapping and starts xbe_guest32.exe (modules/xbox_kernel/xbox_kernel.cpp).

This is a real process/ABI boundary. A recompiled x64 function cannot be called as if it were an x86 guest entry point, and 32-bit guest pointers cannot be cast to host pointers. Static recompilation therefore needs a distinct host-side execution backend or execution-mode provider; it must not be bolted into the existing x86 startGuest callback.

The pinned third_party/xboxrecomp submodule is currently used by the NV2A provider. Upstream XboxRecomp also contains a Python XBE-to-C translation pipeline. Its current CLI emits generated C and headers; the upstream runtime header expects game-specific function lookup callbacks and Xbox memory/kernel initialization. The pipeline is a build-time tool, not an in-memory XBE loader.

## Proposed runtime shape

1. **Mode selection**: introduce a validated execution-mode setting (guest or static-recomp). Default to guest. Reject unknown values. Keep mode selection independent of renderer configuration.
2. **AOT pipeline**: parse and validate the original XBE; run the upstream disassembly, function-identification, ABI-analysis, and C-recompilation pipeline against that exact binary. Record the XBE hash, tool revision, translation summary, and unresolved instruction/function counts in the build manifest.
3. **Native module build**: compile generated C and the XboxRuntime integration shim into a title-specific native DLL/module. Use an isolated build directory and deterministic names derived from the XBE hash. Never overwrite the original XBE. Do not load a module whose manifest does not match the requested XBE and toolchain ABI.
4. **RAM execution**: load the resulting native module into the host process with the platform loader. The module's code pages are mapped into process memory. Keep the module loaded while the title runs and unload it only after all title threads and callbacks have stopped.
5. **Xbox memory model**: initialize the Xbox 64 MiB memory layout and all required mirrors/aliases before calling generated code. Preserve guest virtual addresses and 32-bit arithmetic. Translate guest pointers through checked helpers; do not reinterpret a 32-bit guest address as an arbitrary x64 pointer.
6. **Kernel/import bridge**: resolve Xbox kernel ordinals and data exports to XboxRuntime-owned implementations. Preserve calling conventions, stack/register state, TLS, exception handling, and thread semantics. Unsupported imports must fail visibly or use explicitly documented stubs.
7. **Subsystem bridge**: connect D3D8 calls and COM vtables to the existing D3D8-to-D3D11 provider; connect audio/input/storage to the existing services. Avoid initializing a second independent copy of NV2A state.
8. **Networking/Insignia**: expose XNet/XSocket APIs to the recompiled module through an x64-safe ABI bridge. The current guest32 networking implementation is compiled for x86 and uses 32-bit handles; it cannot be linked directly into an x64 module. Share the underlying transport service or implement a host-side bridge with fixed-width structures and validated guest buffers. Test Insignia DNS resolution, UDP/TCP, socket lifecycle, and System Link behavior. Do not describe Xbox Live sign-in, secure matchmaking, or QoS as supported until each protocol path is implemented and tested.
9. **Fallback**: when static compilation is unavailable, translation is incomplete, or the module fails validation, report the reason and offer the existing guest mode. Do not silently run a different mode.
10. **Diagnostics**: report mode, XBE hash, translator revision, native module path/cache status, translated/failed functions, unresolved calls, unimplemented instructions, import coverage, and networking test status.

## Why a custom executable-page loader is not the first step

The upstream tool emits C source, not a ready-made position-independent machine-code blob with relocation and import metadata. The safest first implementation is to compile that generated C into a title-specific native module and load that module into the host process. The operating system maps its executable sections into RAM and resolves native relocations/imports. A custom VirtualAlloc/manual PE loader would add relocation, unwind, exception, CFG, and import-resolution risks without being necessary to meet the RAM-residency requirement.

A native module is still a runtime-loaded artifact, not a standalone game executable. It can be built in a cache/temp directory and loaded into XboxRuntime; the original XBE remains the game source and title data image.

## Required acceptance tests

- Existing guest mode starts and stops exactly as before.
- Mode parser defaults to guest and rejects invalid values.
- Recompiler refuses stale disassembly/ABI data for a different XBE.
- A small known XBE fixture produces a manifest and native module reproducibly.
- The module is loaded into the host process; its entry point executes from the loaded module and the module remains resident until title shutdown.
- Xbox memory-layout tests cover base address, mirrors, bounds, and 32-bit wraparound.
- Kernel import tests cover function ordinals, data exports, calling conventions, TLS, and failure on unresolved required imports.
- D3D8 smoke test produces a real host present through the existing renderer.
- Network tests cover XNet startup/cleanup, DNS success/failure, UDP and TCP, async completion, and socket cleanup.
- Insignia tests verify zone lookup through the runtime DNS path rather than merely confirming that port 53 is bound.
- Guest-mode regression tests continue to pass.
- Retail-title compatibility is not claimed based only on synthetic smoke tests.


## Existing Insignia integration gap found during audit

The current DNS module binds UDP and TCP port 53 and fetches the Insignia zone list. The x86 guest networking layer already has an optional Insignia DNS query path: it reads XBOX_RUNTIME_INSIGNIA_DNS_IPV4 and sends A-record queries to that configured resolver, then falls back to the operating-system resolver. XNetDnsLookup reaches that path through XboxNetResolveIPv4.

However, the host orchestrator does not currently configure XBOX_RUNTIME_INSIGNIA_DNS_IPV4, and the DNS module exposes only ModuleStart/ModuleStop. A successful port-53 bind therefore does not prove that guest XNet lookups are using the runtime's Insignia zones. The static-recomp host bridge must not copy this implicit dependency; the runtime needs an explicit resolver endpoint/configuration contract and an integration test that resolves a known Insignia zone through the active DNS server.


## Implemented host-side milestone (not a complete execution mode)

The branch now contains a new `static_recomp.dll` host module and a versioned title-module ABI in `modules/static_recomp/`. The host module can load a title-specific native DLL into the same process, validate the exported ABI version and exact 32-byte XBE SHA-256 supplied by the caller, pass the mapped Xbox image and host callbacks to the title module, invoke its entry point, and keep the DLL loaded until explicit shutdown. Its CMake target is included in the root build and the main orchestrator loads the provider without changing the guest XBE loader registration.

This is only the host-side module contract and loader primitive. It does **not** yet generate a title DLL from an XBE, compute the XBE hash, create/map the complete Xbox address space, resolve Xbox kernel imports, call this loader from the dashboard launch path, or provide a static-recomp mode selector. The existing guest mode remains the only wired launch path. The host module has not yet been compiled or tested in this environment; a Windows/MSVC build and loader tests are still required before this milestone can be considered validated.

The title-module ABI deliberately requires the generated module to implement `XboxRecompGetTitleApiV1`. The AOT integration work must generate a shim implementing that export; upstream XboxRecomp output does not provide it automatically.


## Upstream XboxRecomp contract verified at the pinned revision

The pinned submodule revision `343b6d8901723b37ce568b2418c5df4e1fe1d223` contains a complete *standalone game-runtime template*, not a title-DLL plugin interface. Its `templates/new-game/CMakeLists.txt` builds an executable from generated C plus `src/main.c`, and links the umbrella `xboxrecomp` runtime. The template's startup sequence loads the XBE, initializes Xbox memory, initializes kernel thunks/bridges, then calls the generated entry point. The upstream umbrella header requires title-provided `recomp_lookup` and `recomp_lookup_manual` dispatch callbacks.

The recompiler CLI is `py -3 -m tools.recomp <xbe_path>`. It consumes prior disassembly, function-identification, and ABI-analysis outputs (or explicit `--disasm-dir`, `--func-id-dir`, `--abi-dir` / per-file overrides), and can emit split C with `--split N --gen-dir DIR`. It also supports `--header`, `--manual-functions`, `--exclude-manual`, and translation diagnostics in its summary. The full pipeline must therefore run the preceding XBE parse/disassembly/function-ID/ABI stages before this command; invoking only `tools.recomp` on an XBE is not a complete AOT build.

**Important cache-integrity issue:** the pinned recompiler's `check_data_matches_binary()` currently compares only the XBE *basename* recorded in the disassembly summary with the requested path's basename. Two different XBE files named `default.xbe` can pass this check. XboxRuntime's build driver must independently compute SHA-256 from the exact XBE bytes and bind every intermediate artifact and final module manifest to that hash. The loader's existing expected-hash comparison is only meaningful when that expected hash is computed by the trusted XBE launch path—not copied from an untrusted manifest or caller input.

The upstream runtime's generated register model is also not a conventional native function ABI: translated game functions use `void(void)`, with arguments/return values carried through a simulated Xbox stack and thread-local 32-bit register state (`g_eax`, `g_esp`, etc.). Its memory helpers assume Xbox data sections remain accessible at their original virtual addresses (or through a consistent offset). The title adapter must preserve this model and provide a per-title dispatch table; it cannot simply cast the XBE entry-point VA to a C function pointer.

### Revised implementation sequence

1. Build a separate AOT driver that invokes and validates every upstream analysis stage in an isolated hash-keyed workspace. Refuse missing inputs, stale outputs, failed functions, and unimplemented instruction counts above an explicit policy threshold.
2. Generate a title adapter that exports `XboxRecompGetTitleApiV1`, owns the upstream TLS/register state and function dispatch, and calls the upstream startup sequence. Do not invent an entry symbol: derive it from the generated dispatch/header and verified XBE metadata.
3. Replace the standalone template's `main()` ownership with the XboxRuntime plugin lifecycle. Reuse or deliberately adapt the upstream kernel/memory/D3D/audio/input libraries; avoid linking a second runtime copy that duplicates global state or device ownership.
4. Before enabling execution, resolve the memory-layout mismatch: XboxRuntime's current guest backend uses a shared contiguous image range, while upstream recompiled code may require low-memory/TIB mappings, mirror aliases, kernel-data pages, and exact-address mapping. A bounded pointer callback alone is insufficient for generated code that directly dereferences absolute Xbox VAs.
5. Add title-specific kernel import/data export resolution and x64-safe XNet/XSocket bridges. Only after those pieces are wired should the orchestrator select static recompilation for a title.


## Hash-keyed AOT source-generation driver

XboxRuntime now includes `tools/static_recomp/build.py`, which runs the pinned XboxRecomp analysis pipeline in isolated output directories keyed by the SHA-256 of the exact XBE file. It runs disassembly, function classification, ABI analysis, and split C translation; it then writes `static-recomp-manifest.json` containing the XBE hash, required upstream revision, and generated-file inventory.

Example from the XboxRuntime repository root on Windows:

```powershell
py -3 tools/static_recomp/build.py "D:\Games\Title\default.xbe" `
  --xboxrecomp third_party/xboxrecomp `
  --output build/static-recomp `
  --game-name "Title"
```

The driver requires the XboxRecomp submodule to be checked out at `343b6d8901723b37ce568b2418c5df4e1fe1d223` and its Python dependencies (including Capstone). Each XBE hash receives a separate workspace, preventing a same-named replacement XBE from reusing another image's analysis products. The driver deliberately records `generated-c-only-not-loadable`: successful translation is not evidence that every function lifted correctly or that the title can execute. Inspect the recompiler's summary for failed translations, unresolved stubs, and unimplemented instructions.

This driver does **not** compile a DLL, create the runtime adapter, or launch the game. Those remain blocked on upstream runtime ownership and Xbox virtual memory/kernel bridge integration described above.
