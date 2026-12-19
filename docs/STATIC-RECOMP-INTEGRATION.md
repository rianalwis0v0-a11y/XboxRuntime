# Static recompilation integration

## Host-side title module loader

The host-side loader lives in `modules/static_recomp`. It defines ABI v1 for a title-specific native module. The host module can load a title-specific native DLL into the same process, validate the exported ABI version and exact 32-byte XBE SHA-256 supplied by the caller, pass the mapped Xbox image and host callbacks to the title module, invoke its entry point, and keep the DLL loaded until explicit shutdown. Its CMake target is included in the root build and the main orchestrator loads the provider without changing the guest XBE loader registration.

This is only the host-side module contract and loader primitive. It does **not** yet generate a title DLL from an XBE, compute the XBE hash, create/map the complete Xbox address space, resolve Xbox kernel imports, call this loader from the dashboard launch path, or provide a static-recomp mode selector. The existing guest mode remains the only wired launch path. The host module has not yet been compiled or tested in this environment; a Windows/MSVC build and loader tests are still required before this milestone can be considered validated.

The title-module ABI deliberately requires the generated module to implement `XboxRecompGetTitleApiV1`. The AOT integration work must generate a shim implementing that export; upstream XboxRecomp output does not provide it automatically.

## Upstream XboxRecomp contract verified at the pinned revision

The pinned submodule revision `343b6d8901723b37ce568b2418c5df4e1fe1d223` contains a complete *standalone game-runtime template*, not a title-DLL plugin interface. Its `templates/new-game/CMakeLists.txt` builds an executable from generated C plus `src/main.c`, and links the umbrella `xboxrecomp` runtime. The template's startup sequence loads the XBE, initializes Xbox memory, initializes kernel thunks/bridges, then calls the generated entry point. The upstream umbrella header requires title-provided `recomp_lookup` and `recomp_lookup_manual` dispatch callbacks.

The recompiler CLI is `py -3 -m tools.recomp <xbe_path>`. It consumes prior disassembly, function-identification, and ABI-analysis outputs (or explicit `--disasm-dir`, `--func-id-dir`, `--abi-dir` / per-file overrides), and can emit split C with `--split N --gen-dir DIR`. It also supports `--header`, `--manual-functions`, `--exclude-manual`, and translation diagnostics in its summary. The full pipeline must therefore run the preceding XBE parse/disassembly/function-ID/ABI stages before this command; invoking only `tools.recomp` on an XBE is not a complete AOT build.

**Important cache-integrity issue:** the pinned recompiler's `check_data_matches_binary()` currently compares only the XBE *basename* recorded in the disassembly summary with the requested path's basename. Two different XBE files named `default.xbe` can pass this check. XboxRuntime's build driver independently computes SHA-256 from the exact XBE bytes and puts all intermediate artifacts and the final source manifest in a hash-keyed workspace. The driver also verifies the XboxRecomp Git revision before running; `--allow-unpinned` is an explicit development-only escape hatch. The loader's expected-hash comparison is only meaningful when that expected hash is computed by the trusted XBE launch path—not copied from an untrusted manifest or caller input.

The upstream runtime's generated register model is also not a conventional native function ABI: translated game functions use `void(void)`, with arguments/return values carried through a simulated Xbox stack and thread-local 32-bit register state (`g_eax`, `g_esp`, etc.). Its memory helpers assume Xbox data sections remain accessible at their original virtual addresses (or through a consistent offset). The title adapter must preserve this model and provide a per-title dispatch table; it cannot simply cast the XBE entry-point VA to a C function pointer.

### Revised implementation sequence

1. The AOT driver invokes and validates every upstream analysis stage in an isolated hash-keyed workspace. It validates required outputs and the translation summary. Failed functions, unresolved call stubs, or unimplemented instructions mark the result partial and make the driver return a nonzero status; they are recorded in the manifest for diagnosis.
2. Generate a title adapter that exports `XboxRecompGetTitleApiV1`, owns the upstream TLS/register state and function dispatch, and calls the upstream startup sequence. Do not invent an entry symbol: derive it from the generated dispatch/header and verified XBE metadata.
3. Replace the standalone template's `main()` ownership with the XboxRuntime plugin lifecycle. Reuse or deliberately adapt the upstream kernel/memory/D3D/audio/input libraries; avoid linking a second runtime copy that duplicates global state or device ownership.
4. Before enabling execution, resolve the memory-layout mismatch: XboxRuntime's current guest backend uses a shared contiguous image range, while upstream recompiled code may require low-memory/TIB mappings, mirror aliases, kernel-data pages, and exact-address mapping. A bounded pointer callback alone is insufficient for generated code that directly dereferences absolute Xbox VAs.
5. Add title-specific kernel import/data export resolution and x64-safe XNet/XSocket bridges. Only after those pieces are wired should the orchestrator select static recompilation for a title.

## Hash-keyed AOT source-generation driver

XboxRuntime includes `tools/static_recomp/build.py`, which runs the pinned XboxRecomp analysis pipeline in isolated output directories keyed by the SHA-256 of the exact XBE file. It runs disassembly, function classification, ABI analysis, and split C translation; it then writes `static-recomp-manifest.json` containing the XBE hash, actual and required upstream revisions, translation-quality statistics, and generated-file inventory.

Example from the XboxRuntime repository root on Windows:

```powershell
py -3 tools/static_recomp/build.py "D:\Games\Title\default.xbe" `
  --xboxrecomp third_party/xboxrecomp `
  --output build/static-recomp `
  --game-name "Title"
```

The driver requires the XboxRecomp submodule to be checked out at `343b6d8901723b37ce568b2418c5df4e1fe1d223` and its Python dependencies (including Capstone). Each XBE hash receives a separate workspace, preventing a same-named replacement XBE from reusing another image's analysis products. The manifest distinguishes clean source generation from partial translation. The driver returns status 2 when the upstream summary reports failed functions, unresolved call stubs, or unimplemented instructions. A clean result still means only that the translator completed without those reported issues; it does not establish runtime compatibility or correctness.

This driver does **not** compile a DLL, create the runtime adapter, or launch the game. Those remain blocked on upstream runtime ownership and Xbox virtual memory/kernel bridge integration described above.


## Memory-provider handoff discovered in upstream runtime

The pinned upstream `src/kernel/xbox_memory_layout.c` and `xbox_memory_layout.h` already implement the difficult memory-provider work: a 64 MiB shared mapping, mirrored views for Xbox RAM wrapping, XBE section placement at guest virtual addresses, a fake TIB/KPCR region, stack/heap setup, and the `g_xbox_mem_offset` used by generated `MEM32`/pointer helpers. The mapping may use a nonzero host offset when Windows cannot reserve the original low address, so generated code must use the upstream pointer macros rather than treating a guest VA as a host pointer.

That implementation's public initializer is `xbox_MemoryLayoutInit(const void *xbe_data, size_t xbe_size)`: it needs the original on-disk XBE byte stream, not merely XboxRuntime's already-mapped `[baseAddress, baseAddress + imageSize)` guest image view. The current static-recomp ABI v1 passes only `XBE_IMAGE_INFO` and that mapped image buffer. Consequently, v1 cannot initialize the upstream memory provider correctly, and its `translateGuestAddress` callback is not a substitute for the direct absolute-address accesses emitted by the recompiler.

The next ABI revision should pass a lifetime-stable view of the original XBE bytes and size, and define one explicit owner for the upstream memory map. The title adapter should initialize and shut down `xbox_MemoryLayoutInit` exactly once, preserve the upstream TLS/register model on the executing title thread, and expose the resulting memory view to host services only through a documented callback. Do not run both the guest32 shared-image mapping and the upstream static-recomp mapping as if they were the same address space. Static mode must own its map independently; guest mode remains unchanged.
