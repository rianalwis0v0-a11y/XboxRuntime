# NV2A translation status

This file is the current implementation-status reference. The longer
`NV2A-INTEGRATION.md` file contains chronological development notes; where an
older note conflicts with this status, this file takes precedence.

## Intended data path

`XBE guest -> NV2A MMIO/PFIFO -> DMA address resolver -> PFIFO method decoder
-> PGRAPH state and draw preparation -> D3D8 compatibility layer -> D3D11
host GPU -> guest-visible VRAM readback / host presentation`

The current backend is Windows D3D8 compatibility backed by D3D11. This is a
translation path, not a cycle-accurate NV2A hardware emulator.

## Implementation status

| Area | Current implementation | Remaining work |
|---|---|---|
| Guest memory | Bounded borrowed guest-physical RAM window; PCI DMA uses checked ranges. Xbox linear AGP aperture can use the bounded guest-physical alias or a host translator callback. | Integrate the runtime's real guest address-space/page lifetime and synchronization. |
| DMA objects | RAMHT lookup, class checks, bounded linear and NVM_TILED local-VRAM spans, PCI and Xbox AGP-alias resolution. NVM_TILED resolves to the bounded VRAM aperture, but this does not itself implement tile-address swizzling; PGRAPH/PFB tile addressing still needs conformance tests. DMA limit is an exclusive end offset, so the exposed span is exactly limit bytes; an access beginning at the limit is invalid. Paged-DMA and page-entry-linear modes, plus the access field, fail closed pending the legacy NV2A page-table walk and effective permission enforcement. Regression tests exercise linear, PCI, AGP and NVM_TILED vertex/texture reads, plus rejection of unsupported flag modes. | Verify the NV2A page-table/page-entry/access/coherency flag semantics and implement only the hardware-supported translation path; integrate guest-memory lifetime/synchronization. |
| PFIFO | NV4-style incrementing/non-incrementing packets, JUMP, single-level CALL/RETURN, DMA instance and RAMHT paths, GET/PUT MMIO kick, error/interrupt reporting, bounded two-pass validation. | Hardware-accurate FIFO/cache scheduling, channel switching, complete interrupt recovery/timing, and additional puller special methods. G80+ IB mode is not an NV2A feature. |
| PGRAPH | Selected NV097 render-state and method mappings, object binding, surface setup, clear/draw paths, inline indexed drawing, vertex fetch and primitive expansion. | Broad NV097 method coverage, remaining fixed-function state, query/report/semaphore behavior, and title-specific edge cases. |
| Vertex data | Checked DMA-backed vertex arrays, common packed/float formats, indexed expansion, host FVF stream construction. | Full format/attribute coverage and hardware-capture conformance for less common encodings. |
| Vertex shaders | Corrected NV2A DWORD decoding, paired MAC/ILU source snapshots, HLSL generation and Shader Model 5 compilation for a tested opcode subset. | Exhaustive opcode, swizzle, masking, constant, output-routing and numerical conformance tests. |
| Textures | CPU decode for common linear, swizzled, DXT and paletted formats; DMA-backed vertex/texture/palette reads; mip-chain and sampler-state decoding. | Complete guest texture object creation, upload/cache invalidation/stage binding, padded linear mip chains, tiled texture layouts and full format coverage. |
| Pixel pipeline | NV097 combiner state and shader-token methods are routed into the D3D8/D3D11 combiner translator. | End-to-end pixel shader correctness across real titles and unsupported combiner/state operations. |
| Surfaces | Linear single-sample color/depth surface decoding, D3D8 render-target binding, VRAM upload/readback and D3D11 presentation. | Swizzled/tiled/multisampled surfaces, broader formats, robust scaling/format conversion and complete depth synchronization. |
| Performance | D3D11 host draw/present path exists. | No validated 60 FPS claim. Add representative game workloads, GPU timing, CPU/GPU frame-time metrics and regression baselines. |

## PFIFO correctness

NV2A's NV4-style pusher uses one active subroutine return slot. A second
CALL before RETURN must raise `CALL_SUBR_ACTIVE`; RETURN without an active
CALL must raise `RET_SUBR_INACTIVE`. The parser validates the entire stream
before dispatch, so a nested CALL is rejected before earlier PGRAPH methods
from that stream are applied.

The pusher supports explicit JUMP-based wrap within a mapped DMA object. This
does not imply a complete hardware PFIFO ring scheduler or channel-switching
implementation.

## Guest-thread TLS integration blocker

The real-loader GPU-only XBE integration exposed a guest-thread startup fault before any NV2A MMIO activity. The host TLS index was initialized only on the loader lifecycle thread; NXDK starts title code on a separate native thread. The guest thread backend now installs a per-thread copy of the XBE static TLS template before entering title code and clears that slot on exit. This is a guest execution prerequisite for the GPU integration test, not evidence that DMA/PFIFO/PGRAPH rendering is complete. The fix is awaiting fresh CI validation.

## Validation

The Windows NV2A translation regression suite includes provider ABI tests,
DMA/PFIFO packet and error tests, DMA memory-range tests, vertex/index
translation, texture decoding, shader metadata and HLSL compilation tests.
On 2026-12-16, the PR validation run completed the NV2A provider build and
`nv2a_vertex_shader_smoke`, `nv2a_smoke`, and `nv2a_hlsl_smoke` tests
successfully.

The separate guest XBE integration workflow also builds a GPU-only triangle
XBE and runs it through the real loader/kernel/provider stack. That end-to-end
job is still pending; no successful guest-render result or physical GPU pixel
conformance is claimed until it completes.

## Porting gate for xemu-comp

Do not port the bridge wholesale. After XboxRuntime has a passing end-to-end
guest-render test, port the portable pieces individually:

1. DMA object validation and guest-memory span contracts.
2. NV4 PFIFO command decoder and regression fixtures.
3. Backend-neutral PGRAPH state/draw packet definitions.
4. Vertex shader and texture translation logic, preserving licensing and
   provenance for all reused code.
5. Backend adapters for xemu-comp's renderer, with OpenGL as the initial
   target for Intel UHD 610; keep xemu's existing emulation fallback until
   game-level compatibility is demonstrated.

The xemu-comp port is a separate milestone and has not started.
