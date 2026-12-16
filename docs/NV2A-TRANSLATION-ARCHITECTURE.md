# NV2A-to-Host Graphics Translation Layer

## Goal

Translate the Xbox NV2A graphics command stream and shader programs into host-GPU work. The default implementation target is the existing Windows D3D11 path. The design must not require cycle-accurate emulation of the NV2A's physical vertex-shader cores.

This is a translation/runtime architecture, not a claim of complete Xbox GPU compatibility.

## Preserve existing work

The existing NV2A decoder, HLSL generation, paired MAC/ILU semantics, PFIFO/DMA implementation, texture work, and PCI guest-memory work remain valuable. This branch builds on that foundation. The parked hardware-emulation work is not deleted or rewritten merely to make room for the translation path.

## Pipeline

1. **Guest address translation**
   - Resolve Xbox GPU-visible addresses to bounded guest-memory or local-VRAM spans.
   - Keep PCI memory and AGP/GART address spaces distinct.
   - Validate the complete requested range before exposing a host pointer.
   - Resolve the Xbox 0xF0000000 linear AGP alias through the bounded guest-physical mapping; allow a host override for alternate/nonlinear mappings. Never treat an AGP address as a host pointer.

2. **Command decoding**
   - Consume PFIFO DMA pushbuffer packets and decode relevant PGRAPH methods.
   - Convert state changes and draw commands into a backend-neutral graphics command/state representation.
   - Preserve ordering and synchronization boundaries.

3. **Resource translation**
   - Translate Xbox vertex/index buffers, texture layouts, surface formats, swizzled data, and sampler state into host resources.
   - Keep guest resource identity separate from host API handles.
   - Track dirty ranges and upload only when required.

4. **Vertex shader translation**
   - Reuse and strengthen the existing NV2A microcode decoder and D3D8/HLSL translator.
   - Preserve Xbox register files, constants, swizzles, masks, MAC/ILU read-before-write behavior, output routing, and final-instruction semantics.
   - Generate host shader code (initially HLSL/Shader Model 5 for D3D11).
   - Cache translated shaders by microcode plus every translation-relevant mode/state input.
   - Do not implement a cycle-by-cycle software copy of the physical vertex shader cores.

5. **Pixel/combiner translation**
   - Translate Xbox texture-stage and register-combiner behavior into host pixel-shader code.
   - Keep unsupported or unverified operations explicit; do not silently approximate them.

6. **Host backend**
   - Start with D3D11 because the repository already has a D3D11 execution path.
   - Isolate backend resource creation, shader compilation, state binding, draw submission, and readback behind a small interface so a future Vulkan backend can be added without changing Xbox decoding.

## Suggested module boundaries

Names below are architectural suggestions; inspect the current source tree before choosing exact paths or public symbols.

- Nv2aAddressSpace: bounded guest/VRAM/AGP address resolution.
- Nv2aCommandDecoder: PFIFO packet and PGRAPH method decoding.
- Nv2aPipelineState: guest-visible graphics state snapshot.
- Nv2aResourceTranslator: vertex/index/texture/surface resource conversion.
- Nv2aVertexShaderTranslator: NV2A microcode to host shader source/bytecode.
- Nv2aPixelShaderTranslator: combiners and pixel pipeline translation.
- IGraphicsBackend / D3D11GraphicsBackend: backend-neutral draw interface and D3D11 implementation.

Avoid duplicating existing classes: map these responsibilities onto the repository's existing NV2A bridge and xboxrecomp integration wherever possible.

## First implementation milestones

### M1 — Establish the translation seam
- Audit the existing NV2A bridge, pinned xboxrecomp translator, D3D11 renderer, guest-memory mapping, and tests.
- Document the actual call path from guest pushbuffer to host draw.
- Identify which existing components can be reused unchanged and which are currently hardware-model-specific.
- Add no second shader decoder unless the audit proves the existing one cannot be cleanly called.

### M2 — Backend-neutral draw packet
- Define a small, testable draw packet containing primitive type, vertex/index ranges, translated shader identities, resource bindings, and relevant fixed-function state.
- Add tests for deterministic decoding of representative draw methods.

### M3 — Vertex path end-to-end
- Resolve guest vertex data through the address-space service.
- Translate a real NV2A vertex microcode program to HLSL.
- Compile and execute it through D3D11, with deterministic input/output assertions.

### M4 — Textures and pixel pipeline
- Translate texture memory/layout/sampler state and combiner programs.
- Add offscreen render tests for each supported format/operation.

### M5 — Real XBE graphics integration
- Run a small known graphics workload through the complete guest-command-to-host-draw path.
- Capture frames and compare stable pixels or numeric tolerances.
- Report unsupported methods/features explicitly.

## Correctness rules

- Xbox semantics are the specification; host API convenience is not.
- Guest addresses are never dereferenced before checked translation.
- Preserve command ordering and guest-visible synchronization.
- Shader translation must reject malformed/reserved encodings rather than invent behavior.
- Every claimed feature needs a focused test and an end-to-end test where practical.
- Keep the hardware-emulation and translation approaches independently testable; do not delete the former to implement the latter.

## Non-goals for the first milestone

- Cycle-accurate reproduction of NV2A vertex-shader hardware.
- A second software vertex-shader execution core.
- Full Vulkan support before the D3D11 path is proven.
- Claiming a percentage of total Xbox GPU compatibility from unit-test counts alone.

## Verified repository audit (2026-11-15)

The existing code already contains important pieces of this translation path; do not build parallel replacements:

- The top-level build pins the xboxrecomp submodule and builds the NV2A module.
- The NV2A module currently links xboxrecomp's xbox_nv2a and xbox_d3d8 libraries.
- The D3D8 compatibility layer is backed by D3D11 on Windows.
- The bridge mirrors the uploaded NV2A vertex program and constants, marks shader state dirty on uploads, and documents first-draw compilation plus microcode-hash caching of the resulting host vertex shader.
- The bridge already has a vertex-program validator and an idempotent CMake patch for the pinned xboxrecomp VSH parser. The patch corrects the real NV2A DWORD1-DWORD3 field layout, relative-address flag, output routing, and paired MAC/ILU read-before-write behavior.
- The bridge has both a custom FVF/DrawPrimitiveUP vertex-array route and a programmable vertex-shader route. These must be unified carefully rather than replaced blindly.
- Existing tests cover NV2A validation, HLSL generation, PFIFO/DMA parsing, vertex/index expansion, texture decoding, and several state mappings.

### Immediate gaps confirmed by the current integration notes

- The full Xbox D3D device-creation path is not yet connected to a running original XBE.
- The guest address space is not yet generally connected to NV2A MMIO/VRAM fault hooks.
- PCI-target DMA pushbuffers and resource fetches use the bounded borrowed guest-physical mapping; the common Xbox AGP aperture is also mapped as a bounded linear alias, with an optional host override.
- The shared DMA span resolver is used by pushbuffer, vertex, linear texture, mip-chain, and paletted texture/palette reads.
- An initial backend-neutral draw packet now separates translated topology/vertex/shader metadata from the existing D3D8/D3D11 submission adapter.

### First code change after this audit

The initial seam is now present: checked DMA resource views plus an internal backend-neutral draw packet. Continue by adding deterministic packet-level tests and a real guest-render integration test. Keep the existing D3D8/D3D11 submission path as the first backend; do not duplicate the shader parser/compiler.

## Implemented translation milestone — PCI resource views

The translation branch now has a shared `dma_get_span` resolver. It accepts a DMA object plus an object-relative byte offset and length, validates the full range, and returns a read-only host view from either:

- NV2A local VRAM, using the resolved VRAM base.
- The explicitly bound guest-physical PCI window, using the mapping-relative base produced by DMA-object resolution.

The resolver is used by:

- Vertex-array element fetch (`XboxNV2A_ReadVertexArray`).
- Linear texture decode (`XboxNV2A_DecodeTextureFromDMA`).
- Swizzled/compressed mip-chain decode (`XboxNV2A_DecodeTextureMipChainFromDMA`).
- Paletted texture and palette fetch.

This removes the earlier local-VRAM-only rejection for PCI resources while retaining strict bounds checks. The NV2A DMA target encodings are distinct: local VRAM is 0x00000000, tiled local memory is 0x00010000, PCI is 0x00020000, and AGP is 0x00030000. Tiled local memory is explicitly rejected until its tile swizzle mapping is implemented. The Xbox AGP path resolves the 27-bit DMA aperture offset through the guest-physical mapping corresponding to the documented 0xF0000000 linear alias; a host callback can override this for a different/nonlinear mapping. Rebinding the guest-physical window dirties texture caches; changing its base or length also invalidates cached PCI DMA contexts so stale mapping-relative offsets cannot resolve into unrelated memory.

Regression coverage now exercises PCI-backed vertex-array reads, linear textures, mip chains, palette-indexed textures, PCI-window remapping/invalidation, AGP callback and direct-alias pushbuffers/vertex/texture reads, truncated callback spans, and rejection of NVM_TILED when its swizzle path is not implemented.

## Six-part translation sprint status (2026-11-15)

1. **Unify DMA reads through one address resolver — implemented on this branch.**
   Pushbuffer parsing, vertex fetch, linear textures, mip chains, and paletted texture/palette reads now share the checked span resolver. The resolver accepts local VRAM and an explicitly bound PCI physical-memory window; it never converts guest addresses directly into host pointers.
2. **Xbox AGP linear aperture — implemented; alternate mapping hook available.**
   The bridge resolves the AGP target 0x00030000 through the guest-physical mapping using the 27-bit aperture offset; this matches the Xbox 0xF0000000 linear AGP-memory alias. A host callback remains available for an alternate/nonlinear mapping and is tested for bounded spans. NVM_TILED (0x00010000) remains distinct and is rejected until its tiled-memory semantics are implemented. No generic PC GART PTE layout is assumed.
3. **Vertex/pixel shader coverage — existing translators reused; coverage remains partial.**
   Keep the pinned NV2A microcode-to-HLSL translator and D3D8/D3D11 combiner path. Extend operations through focused shader tests; do not add a second interpreter/compiler.
4. **PGRAPH-to-host operations — partial.**
   The bridge maps selected alpha/depth/stencil/blend/fog/cull/lighting states, color-write masks, point size/scale-enable, texture stages, combiners, surfaces, and draws. Texture address parsing uses the verified U/V/P fields at bits 0, 8, and 16; the D3D8 adapter applies U/V only because its interface has no ADDRESSW state. Signed 13-bit 8.8 LOD bias is converted to a float and sent as D3DTSS_MIPMAPLODBIAS. D3D8-inexpressible blend-constant color and point-scale coefficients remain explicitly unsupported. Remaining methods must be implemented from verified NV097 semantics and tested rather than silently forwarded or approximated.
5. **Backend-neutral draw packet — initial internal boundary implemented.**
   The bridge now packages topology, primitive/vertex counts, translated vertex layout, shader metadata, and active texture-stage mask into an internal packet. The existing D3D8 compatibility path is the first backend consumer; no second backend is implemented yet.
6. **Guest XBE to host-presented frame — bounded PBKIT path implemented; broad validation remains.**
   The `kernel-guest32` workflow builds a bounded three-frame NXDK triangle XBE and runs it through the real x86 guest, MMIO service, PFIFO/DMA pushbuffer parser, PGRAPH translator, and VRAM readback checks. The host renderer now recognizes NV097 flip-increment writes and PBKIT's `PB_FINISHED` marker, copies a matching single-sample BGRA render surface to the D3D11 swap-chain backbuffer, and presents with VSync. The integration test checks the provider's presentation counter; the latest CI run must pass before this path is considered validated. This is a bounded PBKIT graphics test, not proof of retail D3D title compatibility or complete display-surface semantics.

### Additional regression coverage and current validation

- PCI-backed tests cover vertex-array reads, linear textures, a two-level swizzled mip chain, palette plus paletted-texture reads, and stale-context invalidation when the borrowed physical window moves.
- AGP-backed tests cover both the host callback path and the default 0xF0000000 linear alias path, including pushbuffer parsing, vertex fetch, and texture fetch. A deliberately undersized callback span is rejected before pushbuffer dispatch.
- NVM_TILED (0x00010000) is verified to be rejected instead of being mistaken for AGP.
- The HLSL smoke test exercises ARL followed by relative constant access through the actual DWORD3 bit-1 flag, alongside the MAC/ILU opcode matrix and paired-unit read-before-write assertion.
- Run 990 passed the Windows x64 build and all five subsystem tests, including direct AGP linear-alias DMA, AGP callback bounds, weight/fog/point-size, backface v7/v8, generic v13-v15 array fetch, missing-input rejection, exact vertex packing, HLSL input decoding, color-write mask mapping, point-scale-enable mapping, U/V/P address-field decoding, and signed LOD-bias conversion. The native x86 guest build and entry-point smoke test also passed. The comprehensive diagnostic XBE still exits with 0xC0000409 before returning its report; that is not yet a successful guest graphics/render test.


### Programmable vertex input contract

The runtime's programmable vertex-stream staging path supports shader inputs v0-v8, v9-v12, and generic float4 inputs v13-v15. PGRAPH vertex-array slots 1, 5, and 6 supply four-component weights, scalar fog, and scalar point size; slots 7 and 8 supply backface diffuse/specular colors; slots 13-15 supply generic float4 arrays. Optional arrays are marked valid only when their format and complete memory span are supported. If a shader consumes an unavailable optional input, packet validation rejects the draw. PGRAPH slots 7-10 provide TEX0-TEX3 and are packed into shader inputs v9-v12; these are separate index spaces. The pinned D3D11 input-layout generator maps v7/v8 to backface colors and v9-v12 to texture coordinates, while generic v13-v15 use the default float4 layout. A live D3D11 draw using generic inputs still needs an end-to-end shader/input-layout test. Non-2D texture coordinates remain incomplete.

The packer is exposed through a deterministic staging helper and regression-tested byte-for-byte for weights, fog, point size, backface colors, TEX0-TEX3, and generic v13-v15 inputs. HLSL smoke tests independently verify v1/v5/v6 and v9-v12 decode plus ARL/relative-constant addressing. Shader handles are reused only after both hash and exact microcode-byte comparison; draw packets snapshot shader identity/input mask and active texture-stage mask before the D3D11-backed adapter submits them.

## Draw-packet guest-state snapshot validation

The internal translated draw packet now captures all four complete 0x40-byte
NV097 texture-stage register blocks and, for programmable vertex draws, the
full 192-register vertex constant file. Before the first D3D8/D3D11 compatibility
backend consults the legacy live-state texture decoder, it compares the live
stage blocks with the packet snapshot and rejects a stale packet. Programmable
vertex submission similarly rejects a packet if the guest constant file has
changed since packet construction. This is a fail-closed consistency boundary;
it does not yet make texture decoding or shader binding independent of the
legacy NV2A global state, nor does it provide a second graphics backend.
