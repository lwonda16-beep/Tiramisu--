// tiramisu/src/trt/mesa_backend.h
// Selectable Mesa D3D12 graphics backend (GLOn12 d3d12 Gallium for OpenGL,
// Dozen dzn for Vulkan, spirv_to_dxil) behind a runtime setting/env toggle.
//
// Default and automatic fallback remain Tiramisu's existing D3D11 paths
// (gl_backend.hpp / vk_backend.hpp) until Mesa is console-verified.
#ifndef TIRAMISU_MESA_BACKEND_H
#define TIRAMISU_MESA_BACKEND_H

#include <stddef.h>
#include "trt.h"

#ifdef __cplusplus
extern "C" {
#endif

enum trt_gfx_backend_mode {
  TRT_GFX_BACKEND_D3D11 = 0,       // default & fallback (gl4es/GL->D3D11, SPIR-V->HLSL->D3D11)
  TRT_GFX_BACKEND_MESA_D3D12 = 1,  // Mesa GLOn12 (d3d12 Gallium) / Dozen (dzn Vulkan)
  TRT_GFX_BACKEND_AUTO = 2,        // use Mesa D3D12 when ICD + DXIL signing are ready, else D3D11
};

// DXIL shader-signing paths for Mesa's nir_to_dxil / spirv_to_dxil on UWP/Xbox.
enum trt_dxil_sign_mode {
  TRT_DXIL_SIGN_NONE = 0,          // unavailable -> fall back to D3D11
  TRT_DXIL_SIGN_BYPASS_HASH = 1,   // Agility SDK >= 1.615-retail BYPASS_HASH sentinel
  TRT_DXIL_SIGN_EXPERIMENTAL = 2,  // D3D12EnableExperimentalFeatures(D3D12ExperimentalShaderModels)
  TRT_DXIL_SIGN_DXIL_DLL = 3,      // packaged/system dxil.dll IDxcValidator (not vendored)
};

// Mesa GLOn12 (libgallium_wgl / opengl32) ICD dispatch table registered by host.
struct trt_mesa_gl_icd {
  void* user;
  int dxil_sign_mode;  // trt_dxil_sign_mode
  void* (*create_context)(void* hdc, void* user);
  void* (*create_context_attribs)(void* hdc, void* share_ctx,
                                  const int* attrib_list, void* user);
  int (*delete_context)(void* hglrc, void* user);
  int (*make_current)(void* hdc, void* hglrc, void* user);
  int (*swap_buffers)(void* hdc, void* user);
  void* (*get_proc_address)(const char* name, void* user);
  void (*resize)(u32 width, u32 height, void* user);
  void (*shutdown)(void* user);
};

// Mesa Dozen (vulkan_dzn) ICD dispatch table registered by host.
struct trt_mesa_vk_icd {
  void* user;
  int dxil_sign_mode;  // trt_dxil_sign_mode
  void* (*get_instance_proc_addr)(void* instance, const char* name, void* user);
  void* (*get_device_proc_addr)(void* device, const char* name, void* user);
  u32 (*present)(u64 swapchain_id, u32 image_index, void* user);
  void (*resize)(u32 width, u32 height, void* user);
  void (*shutdown)(void* user);
};

// Parse "d3d11" | "mesa" | "auto" (case-insensitive; unknown -> D3D11).
int trt_gfx_backend_parse(const char* name);
const char* trt_gfx_backend_name(int mode);
const char* trt_dxil_sign_mode_name(int mode);

// Deterministic DXIL signing strategy resolver:
//   Agility SDK >= 1.615 BYPASS_HASH > ExperimentalShaderModels > dxil.dll > NONE.
int trt_mesa_select_dxil_sign_mode(int has_agility_1615,
                                   int experimental_shader_models_ok,
                                   int has_dxil_dll);

// Effective requested mode (env override > settings.ini > default D3D11).
int trt_mesa_gl_requested_mode(void);
int trt_mesa_vk_requested_mode(void);

// Host registration (pass nullptr to unregister / revert to D3D11).
void trt_mesa_register_gl_icd(const trt_mesa_gl_icd* icd);
void trt_mesa_register_vk_icd(const trt_mesa_vk_icd* icd);

// True iff Mesa is selected AND an ICD with valid DXIL signing is registered.
int trt_mesa_gl_active(void);
int trt_mesa_vk_active(void);

// Copy active ICD snapshot (returns 1 if active and copied, 0 -> use D3D11).
int trt_mesa_get_gl_icd(trt_mesa_gl_icd* out);
int trt_mesa_get_vk_icd(trt_mesa_vk_icd* out);

// Last fallback reason (empty string when Mesa is active or D3D11 was chosen).
const char* trt_mesa_gl_fallback_reason(void);
const char* trt_mesa_vk_fallback_reason(void);

// 5120 MB memory-budget governor hooks for Mesa GPU allocations.
int trt_mesa_budget_charge_gpu(u32 cls, u64 bytes);
void trt_mesa_budget_discharge_gpu(u32 cls, u64 bytes);

// Resolve persistent Mesa shader cache directory (<LocalState>\cache\shaders\mesa).
// Returns bytes written (excluding NUL), or 0 if shader cache is disabled/unset.
size_t trt_mesa_shader_cache_dir(char* out, size_t cap);

#ifdef __cplusplus
}
#endif

#endif  // TIRAMISU_MESA_BACKEND_H
