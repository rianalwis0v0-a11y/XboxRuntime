#pragma once

#include <windows.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#include "nv2a_vertex_shader.h"

/* NV_DMA_TARGET values from the NV2A DMA object format. */
#define XBOX_NV2A_DMA_TARGET_LOCAL       0x00000000u
#define XBOX_NV2A_DMA_TARGET_LOCAL_TILED 0x00010000u
#define XBOX_NV2A_DMA_TARGET_PCI         0x00020000u
#define XBOX_NV2A_DMA_TARGET_AGP         0x00030000u

/* NV2A DMA object word-0 controls. Paged objects and page-entry-linear
 * mode remain fail-closed until the legacy NV2A PTE walk is implemented.
 * Bits 14-15 are a single access field, not coherency flags. */
#define XBOX_NV2A_DMA_FLAG_PAGE_TABLE_PRESENT 0x00001000u
#define XBOX_NV2A_DMA_FLAG_PAGE_ENTRY_LINEAR  0x00002000u
#define XBOX_NV2A_DMA_ACCESS_MASK             0x0000C000u
#define XBOX_NV2A_DMA_ACCESS_READ_WRITE        0x00000000u
#define XBOX_NV2A_DMA_ACCESS_READ_ONLY         0x00004000u
#define XBOX_NV2A_DMA_ACCESS_WRITE_ONLY        0x00008000u
#define XBOX_NV2A_DMA_ACCESS_RESERVED          0x0000C000u
#define XBOX_NV2A_DMA_UNSUPPORTED_FLAGS \
    (XBOX_NV2A_DMA_FLAG_PAGE_TABLE_PRESENT | XBOX_NV2A_DMA_FLAG_PAGE_ENTRY_LINEAR | \
     XBOX_NV2A_DMA_ACCESS_MASK)




// Standard XboxRuntime module lifecycle.
__declspec(dllexport) int __cdecl ModuleStart(void);
__declspec(dllexport) int __cdecl ModuleStartWithMemory(void* sharedMemory, uint32_t sharedMemorySize);
__declspec(dllexport) void __cdecl ModuleStop(void);

// Attach the upstream D3D8-to-D3D11 renderer to a host-owned window.
__declspec(dllexport) int __cdecl XboxNV2A_InitializeRenderer(
    HWND window, uint32_t width, uint32_t height);

// NV2A register offsets are relative to the 0xFD000000 MMIO aperture.
// Access sizes accepted by the upstream model are 1, 2, or 4 bytes.
__declspec(dllexport) uint64_t __cdecl XboxNV2A_ReadRegister(
    uint32_t register_offset,
    unsigned int access_size
);

__declspec(dllexport) int __cdecl XboxNV2A_WriteRegister(
    uint32_t register_offset,
    uint64_t value,
    unsigned int access_size
);

// Submit one Kelvin/PGRAPH method to the upstream NV2A→D3D8→D3D11 path.
__declspec(dllexport) int __cdecl XboxNV2A_SubmitMethod(
    uint32_t subchannel,
    uint32_t method,
    uint32_t parameter
);

__declspec(dllexport) void __cdecl XboxNV2A_Flush(void);

/* Borrow a host mapping of guest physical RAM. It backs PCI DMA and the Xbox
 * linear AGP aperture alias at 0xF0000000. The caller owns the memory and must
 * keep it alive until unbound or ModuleStop. Rebinding/unbinding must be
 * synchronized against in-flight DMA submissions. */
__declspec(dllexport) int __cdecl XboxNV2A_BindGuestPhysicalMemory(
    uint32_t guest_physical_base, void* memory, uint32_t length);

/* Optional host override for Xbox AGP aperture translation. By default, the
 * bridge resolves the 0xF0000000 linear alias through the bound guest-physical
 * RAM mapping. Bind this callback only when the host uses a different/nonlinear
 * AGP mapping; it must return a bounded contiguous host span for the requested
 * aperture offset. The bridge validates the returned span length. The caller
 * owns the callback context and backing memory and must keep them valid until
 * unbound or ModuleStop. The callback is invoked synchronously and must not
 * retain output pointers beyond the call. Rebinding/unbinding must be
 * synchronized against in-flight DMA submissions. Pass NULL,NULL to unbind. */
typedef int (__cdecl *XboxNV2A_AGP_TRANSLATE_FN)(
    uint32_t aperture_offset, uint32_t requested_length,
    const void** host_span_out, uint32_t* contiguous_length_out,
    void* context);
__declspec(dllexport) int __cdecl XboxNV2A_BindAGPAddressTranslator(
    XboxNV2A_AGP_TRANSLATE_FN translate, void* context);

/* Bounded access to Xbox GPU-local memory. Offsets are byte offsets. */
__declspec(dllexport) int __cdecl XboxNV2A_ReadVRAM(uint32_t offset, void* destination, uint32_t length);
__declspec(dllexport) int __cdecl XboxNV2A_WriteVRAM(uint32_t offset, const void* source, uint32_t length);
__declspec(dllexport) int __cdecl XboxNV2A_ReadRAMIN(uint32_t offset, void* destination, uint32_t length);
__declspec(dllexport) int __cdecl XboxNV2A_WriteRAMIN(uint32_t offset, const void* source, uint32_t length);

/* Parse NV4-style incrementing/non-incrementing commands from VRAM.
 * Unsupported control-flow/long commands are rejected without partial dispatch. */
__declspec(dllexport) int __cdecl XboxNV2A_SubmitPushBuffer(uint32_t vram_offset, uint32_t byte_length, uint32_t* methods_submitted);

/* Interleaved method/parameter dword pairs. */
__declspec(dllexport) int __cdecl XboxNV2A_SubmitMethods(uint32_t subchannel, const uint32_t* pairs, uint32_t pair_count);


/* Map selected NV097 fixed-function methods to D3D8 render-state IDs/values.
 * Returns 1 for a supported mapping, 0 for unsupported/invalid input. */
__declspec(dllexport) int __cdecl XboxNV2A_MapRenderState(
    uint32_t method, uint32_t parameter,
    uint32_t* d3d_state_out, uint32_t* d3d_value_out);

typedef struct XboxNV2A_SURFACE_INFO {
    uint32_t width;
    uint32_t height;
    uint32_t color_format;
    uint32_t zeta_format;
    uint32_t color_bytes_per_pixel;
    uint32_t zeta_bytes_per_pixel;
    uint32_t color_pitch;
    uint32_t zeta_pitch;
    uint32_t color_offset;
    uint32_t zeta_offset;
} XboxNV2A_SURFACE_INFO;

/* Decode supported NV097 texture formats to tightly packed RGBA8.
 * format is the NV097_SET_TEXTURE_FORMAT method value. source_pitch=0 uses
 * the minimum row pitch. Compressed DXT1 input uses 8-byte 4x4 blocks. */
__declspec(dllexport) int __cdecl XboxNV2A_DecodeTextureRGBA8(
    uint32_t format, uint32_t width, uint32_t height, uint32_t source_pitch,
    const void* source, uint32_t source_length,
    void* destination, uint32_t destination_capacity,
    uint32_t* destination_pitch);

/* Decode a power-of-two Xbox Morton-swizzled texture into RGBA8. DXT is not accepted here. */
__declspec(dllexport) int __cdecl XboxNV2A_DecodeSwizzledTextureRGBA8(
    uint32_t format, uint32_t width, uint32_t height,
    const void* source, uint32_t source_length,
    void* destination, uint32_t destination_capacity,
    uint32_t* destination_pitch);

/* Decode a bounded NV097 mip chain into consecutive RGBA8 levels.
 * level_offsets and level_sizes each contain level_count uint32_t entries. */
__declspec(dllexport) int __cdecl XboxNV2A_DecodeTextureMipChainRGBA8(
    uint32_t format, uint32_t width, uint32_t height, uint32_t level_count,
    const void* source, uint32_t source_length,
    void* destination, uint32_t destination_capacity,
    uint32_t* level_offsets, uint32_t* level_sizes);

/* Decode a mip chain directly from a bound local-VRAM texture DMA context.
 * context_method selects one of the four NV097 context-DMA slots (0x180..0x18c,
 * four-byte aligned), corresponding to DMA_A through DMA_D. */
__declspec(dllexport) int __cdecl XboxNV2A_DecodeTextureMipChainFromDMA(
    uint32_t channel, uint32_t subchannel, uint32_t context_method,
    uint32_t texture_offset, uint32_t format, uint32_t width,
    uint32_t height, uint32_t level_count, void* destination,
    uint32_t destination_capacity, uint32_t* level_offsets,
    uint32_t* level_sizes);
/* Decode one pitched texture level from any bound local-VRAM DMA context. */
__declspec(dllexport) int __cdecl XboxNV2A_DecodeTextureFromDMA(
    uint32_t channel, uint32_t subchannel, uint32_t context_method,
    uint32_t texture_offset, uint32_t format, uint32_t width,
    uint32_t height, uint32_t source_pitch, void* destination,
    uint32_t destination_capacity, uint32_t* destination_pitch);

/* Map the NV097 texture-address register's U/V/P fields to D3D8 address modes. */
__declspec(dllexport) int __cdecl XboxNV2A_MapTextureAddress(
    uint32_t parameter, uint32_t* address_u_out,
    uint32_t* address_v_out, uint32_t* address_w_out);

/* Convert the signed 13-bit NV097 LOD bias (8.8 fixed point) to D3D float bits. */
__declspec(dllexport) int __cdecl XboxNV2A_MapTextureLodBias(
    uint32_t parameter, uint32_t* lod_bias_float_bits_out);

/* Map NV097 texture-filter fields to D3D8 minification, magnification and mip filters. */
__declspec(dllexport) int __cdecl XboxNV2A_MapTextureFilter(
    uint32_t parameter, uint32_t* min_filter_out,
    uint32_t* mag_filter_out, uint32_t* mip_filter_out);

/* Map NV097 register-combiner methods to Xbox D3D8 render states.
 * Returns 1 for a render-state method, 2 for SET_SHADER_STAGE_PROGRAM,
 * and 0 for unsupported/invalid methods. */
__declspec(dllexport) int __cdecl XboxNV2A_MapCombinerMethod(
    uint32_t method, uint32_t* render_state_out, uint32_t* stage_out);

/* Decode a linear-pitch NV097 surface and validate its VRAM spans. */
__declspec(dllexport) int __cdecl XboxNV2A_DecodeSurface(
    uint32_t surface_format, uint32_t surface_pitch,
    uint32_t color_offset, uint32_t zeta_offset,
    uint32_t clip_horizontal, uint32_t clip_vertical,
    XboxNV2A_SURFACE_INFO* output);

typedef struct XboxNV2A_TEXTURE_INFO {
    uint32_t texture_offset;
    uint32_t format;
    uint32_t width;
    uint32_t height;
    uint32_t level_count;
    uint32_t source_pitch;
    uint32_t context_method;
    uint32_t enabled;
    uint32_t linear;
} XboxNV2A_TEXTURE_INFO;

/* Read a stage's live NV097 texture registers and resolve its DMA context. */
__declspec(dllexport) int __cdecl XboxNV2A_GetTextureInfo(
    uint32_t channel, uint32_t subchannel, uint32_t stage,
    XboxNV2A_TEXTURE_INFO* output);
/* Decode a live stage to RGBA8 levels using its register-derived shape/DMA. */
__declspec(dllexport) int __cdecl XboxNV2A_DecodeTextureStageRGBA8(
    uint32_t channel, uint32_t subchannel, uint32_t stage,
    void* destination, uint32_t destination_capacity,
    uint32_t* level_offsets, uint32_t* level_sizes);

typedef struct XboxNV2A_DMA_INFO {
    uint32_t handle;
    uint32_t instance_offset;
    uint32_t dma_class;
    uint32_t dma_target;
    uint32_t engine;
    uint32_t base_address;
    uint32_t limit;
    uint32_t mapped_length;
} XboxNV2A_DMA_INFO;

/* Return the currently bound render-target surface description. */
__declspec(dllexport) int __cdecl XboxNV2A_GetSurfaceInfo(
    XboxNV2A_SURFACE_INFO* output);

/* Bind a bounded guest physical RAM window for PCI/AGP DMA. Pass null/zero to unbind. */
__declspec(dllexport) int __cdecl XboxNV2A_BindGuestPhysicalMemory(
    uint32_t guest_physical_base, void* memory, uint32_t length);

/* NV2A RAMHT lookup and validated DMA object resolution.
 * channel is the PFIFO channel ID (0..31); returned instance is a RAMIN byte offset. */
__declspec(dllexport) int __cdecl XboxNV2A_LookupRAMHT(
    uint32_t channel, uint32_t handle, uint32_t* context_out);
__declspec(dllexport) int __cdecl XboxNV2A_ResolveDMAHandle(
    uint32_t channel, uint32_t handle, XboxNV2A_DMA_INFO* output);
/* Execute an NV4-style DMA pushbuffer through a validated RAMHT DMA handle.
 * GET/PUT are byte offsets within the DMA object; CALL/RETURN nesting is
 * supported to a bounded maximum depth of 16. */
__declspec(dllexport) int __cdecl XboxNV2A_SubmitDMAPushBuffer(
    uint32_t channel, uint32_t handle, uint32_t get, uint32_t put,
    uint32_t* new_get, uint32_t* methods_submitted);
typedef struct XboxNV2A_VERTEX {
    float x, y, z;
    float nx, ny, nz;
    uint32_t diffuse;
    uint32_t specular;
    float u, v;
    float u1, v1;
    float u2, v2;
    float u3, v3;
    /* Back-face color arrays map to shader inputs v7 and v8. */
    uint32_t backface_diffuse;
    uint32_t backface_specular;
    /* Optional shader inputs from NV097 arrays 1, 5, and 6. */
    float weights[4];
    float fog;
    float point_size;
    float generic[3][4]; /* Shader inputs v13-v15. */
    /* Bits 1, 5, 6, 7, 8, and 13-15 mark optional inputs fetched. */
    uint16_t input_valid_mask;
    uint16_t reserved;
} XboxNV2A_VERTEX;

/* Expand NV097 primitive streams into D3D8-compatible topology. primitive_type
 * uses D3DPT_* numeric values; destination_capacity is measured in vertices.
 * Output parameters are zeroed on failure. */
__declspec(dllexport) int __cdecl XboxNV2A_ExpandPrimitive(
    uint32_t mode, const XboxNV2A_VERTEX* source, uint32_t source_count,
    XboxNV2A_VERTEX* destination, uint32_t destination_capacity,
    uint32_t* primitive_type_out, uint32_t* primitive_count_out,
    uint32_t* vertex_count_out);

/* Build a host FVF stream from position/normal/colors/TEX0..TEX3. Also
 * captures 4-float weights (v1), scalar fog (v5), scalar point size (v6),
 * back-face colors (v7/v8), and generic float4 inputs (v13-v15) when arrays have supported
 * formats; input_valid_mask marks which optional values are safe to pack. */
__declspec(dllexport) int __cdecl XboxNV2A_BuildVertexStream(
    uint32_t channel, uint32_t subchannel, uint32_t first_vertex,
    uint32_t vertex_count, XboxNV2A_VERTEX* destination,
    uint32_t destination_capacity, uint32_t* stride_out, uint32_t* fvf_out);
__declspec(dllexport) int __cdecl XboxNV2A_BuildIndexedVertexStream(
    uint32_t channel, uint32_t subchannel, const uint32_t* indices,
    uint32_t index_count, XboxNV2A_VERTEX* destination,
    uint32_t destination_capacity, uint32_t* stride_out,
    uint32_t* fvf_out);
/* Pack supported NV2A shader inputs into the same ordered stream used by
 * the D3D11 input layout. Unsupported input registers are rejected. */
__declspec(dllexport) int __cdecl XboxNV2A_PackVertexProgramInputs(
    const XboxNV2A_VERTEX* vertices, uint32_t vertex_count,
    uint16_t input_mask, void* destination, uint32_t destination_capacity,
    uint32_t* stride_out);

/* Fetch packed vertex elements from the bound NV097 VERTEX_A/B DMA context. */
__declspec(dllexport) int __cdecl XboxNV2A_ReadVertexArray(
    uint32_t channel, uint32_t subchannel, uint32_t array_index,
    uint32_t first_vertex, uint32_t vertex_count,
    void* destination, uint32_t destination_capacity,
    uint32_t* stride_out, uint32_t* element_bytes_out);

/* Retrieve a resolved context-DMA object bound by NV097 methods 0x180..0x1fc. */
__declspec(dllexport) int __cdecl XboxNV2A_GetDMAContext(
    uint32_t channel, uint32_t subchannel, uint32_t context_method,
    XboxNV2A_DMA_INFO* output);

/* Submit using PFIFO CACHE1_DMA_INSTANCE (RAMIN byte offset, 16-byte aligned). */
__declspec(dllexport) int __cdecl XboxNV2A_SubmitDMAInstance(
    uint32_t channel, uint32_t instance_offset, uint32_t get, uint32_t put,
    uint32_t* new_get, uint32_t* methods_submitted);

typedef struct XboxNV2A_STATS {
    uint32_t frames;
    uint32_t draw_calls;
    uint32_t vertices_submitted;
    uint32_t methods_handled;
    uint32_t methods_ignored;
    uint32_t clears;
    uint32_t mmio_reads;
    uint32_t mmio_writes;
    uint32_t dma_pushes;
} XboxNV2A_STATS;

__declspec(dllexport) int __cdecl XboxNV2A_GetStats(
    XboxNV2A_STATS* output
);
/* Number of translated frames successfully copied and presented. */
__declspec(dllexport) uint32_t __cdecl XboxNV2A_GetPresentationCount(void);

#ifdef __cplusplus
}
#endif
