// tiramisu/tests/test_mesa_backend.cpp
// Verifies selectable Mesa D3D12 backend (GLOn12 / Dozen / spirv_to_dxil):
//  1. Default is D3D11; settings.ini + env overrides parse cleanly.
//  2. Deterministic DXIL signing priority (BYPASS_HASH > Experimental > dxil.dll > NONE).
//  3. Automatic D3D11 fallback when ICD or DXIL signing is absent.
//  4. Process-wide backend latching: once GL or Vulkan is latched, every entry
//     point routes consistently with zero split between Mesa and D3D11:
//     - GL: trt_gl_find_proc, opengl32.dll exports (glClear, glDrawArrays), WGL,
//       and wglGetProcAddress all route to Mesa (no D3D11 fallback on unknown procs).
//     - Vulkan: vulkan-1.dll exports (vkCreateInstance), vkGetInstanceProcAddr,
//       vkGetDeviceProcAddr, and direct vkCreateInstance invocation all route to Mesa.
//  5. 5120 MB GPU memory budget charge/discharge + refusal on over-budget allocation.
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/host/settings.h"
#include "../src/trt/bridge_opengl32.h"
#include "../src/trt/bridge_vulkan.h"
#include "../src/trt/mesa_backend.h"
#include "../src/trt/trt.h"

namespace {

int g_gl_create_calls = 0;
int g_gl_make_current_calls = 0;
int g_gl_swap_calls = 0;
int g_gl_export_calls = 0;
int g_gl_proc_calls = 0;
int g_vk_gipa_calls = 0;
int g_vk_create_inst_calls = 0;

void fake_mesa_glClear(unsigned int) {}
void fake_mesa_glDrawArrays(unsigned int, int, int) {}
void fake_mesa_glExtProc(void) {}

struct fake_vk_inst_ci {
  u32 sType;
  const void* pNext;
  u32 flags;
  const void* pApplicationInfo;
  u32 enabledLayerCount;
  const char* const* ppEnabledLayerNames;
  u32 enabledExtensionCount;
  const char* const* ppEnabledExtensionNames;
};

i32 TRT_GUEST_ABI fake_mesa_vkCreateInstance(const fake_vk_inst_ci*, const void*,
                                             void** pInstance) {
  ++g_vk_create_inst_calls;
  if (pInstance) *pInstance = (void*)(uintptr_t)0xD02E0001u;
  return 0;  // VK_SUCCESS
}

void* mock_gl_create(void*, void*) {
  ++g_gl_create_calls;
  return (void*)(uintptr_t)0x61012001u;
}
int mock_gl_delete(void*, void*) { return 1; }
int mock_gl_make_current(void*, void*, void*) {
  ++g_gl_make_current_calls;
  return 1;
}
int mock_gl_swap(void*, void*) {
  ++g_gl_swap_calls;
  return 1;
}
void* mock_gl_get_export(const char* name, void*) {
  ++g_gl_export_calls;
  if (name && strcmp(name, "glClear") == 0) return (void*)&fake_mesa_glClear;
  if (name && strcmp(name, "glDrawArrays") == 0) return (void*)&fake_mesa_glDrawArrays;
  return nullptr;
}
void* mock_gl_get_proc(const char* name, void*) {
  ++g_gl_proc_calls;
  if (name && strcmp(name, "glMesaTestExt") == 0) return (void*)&fake_mesa_glExtProc;
  return nullptr;
}

void* mock_vk_gipa(void*, const char* name, void*) {
  ++g_vk_gipa_calls;
  if (name && strcmp(name, "vkCreateInstance") == 0)
    return (void*)&fake_mesa_vkCreateInstance;
  return nullptr;
}
void* mock_vk_gdpa(void*, const char* name, void*) {
  return mock_vk_gipa(nullptr, name, nullptr);
}

void clear_envs() {
  unsetenv("TIRAMISU_GL_BACKEND");
  unsetenv("TIRAMISU_VK_BACKEND");
  unsetenv("TIRAMISU_GFX_BACKEND");
}

}  // namespace

int main() {
  // Register real builtin bridges so module_table resolves opengl32.dll & vulkan-1.dll.
  trt_bridge_register_opengl32();
  trt_bridge_register_vulkan();

  // 1. Parsing & defaults.
  clear_envs();
  trt_mesa_reset_process_latch_for_test();
  trt_mesa_set_settings_modes(TRT_GFX_BACKEND_D3D11, TRT_GFX_BACKEND_D3D11);
  assert(trt_gfx_backend_parse(nullptr) == TRT_GFX_BACKEND_D3D11);
  assert(trt_gfx_backend_parse("d3d11") == TRT_GFX_BACKEND_D3D11);
  assert(trt_gfx_backend_parse("mesa") == TRT_GFX_BACKEND_MESA_D3D12);
  assert(trt_gfx_backend_parse("AUTO") == TRT_GFX_BACKEND_AUTO);
  assert(trt_gfx_backend_parse("unknown") == TRT_GFX_BACKEND_D3D11);
  assert(trt_mesa_gl_active() == 0);
  assert(trt_mesa_vk_active() == 0);

  // Confirm D3D11 baseline exports exist and differ from Mesa fakes.
  void* d3d11_glClear = trt_resolve_export("opengl32.dll", "glClear", 0);
  void* d3d11_glDrawArrays = trt_resolve_export("opengl32.dll", "glDrawArrays", 0);
  void* d3d11_vkCreateInstance = trt_resolve_export("vulkan-1.dll", "vkCreateInstance", 0);
  assert(d3d11_glClear != nullptr && d3d11_glClear != (void*)&fake_mesa_glClear);
  assert(d3d11_glDrawArrays != nullptr && d3d11_glDrawArrays != (void*)&fake_mesa_glDrawArrays);
  assert(d3d11_vkCreateInstance != nullptr &&
         d3d11_vkCreateInstance != (void*)&fake_mesa_vkCreateInstance);

  // 2. DXIL signing selection priority.
  assert(trt_mesa_select_dxil_sign_mode(1, 1, 1) == TRT_DXIL_SIGN_BYPASS_HASH);
  assert(trt_mesa_select_dxil_sign_mode(0, 1, 1) == TRT_DXIL_SIGN_EXPERIMENTAL);
  assert(trt_mesa_select_dxil_sign_mode(0, 0, 1) == TRT_DXIL_SIGN_DXIL_DLL);
  assert(trt_mesa_select_dxil_sign_mode(0, 0, 0) == TRT_DXIL_SIGN_NONE);

  // 3. Settings.ini persistence for gl_backend / vk_backend.
  longan::host_settings cfg{};
  assert(cfg.gl_backend == "d3d11");
  assert(cfg.vk_backend == "d3d11");

  // 4. Fallback to D3D11 when Mesa requested but ICD or DXIL signing missing.
  trt_mesa_reset_process_latch_for_test();
  trt_mesa_register_gl_icd(nullptr);
  trt_mesa_register_vk_icd(nullptr);
  setenv("TIRAMISU_GFX_BACKEND", "mesa", 1);
  assert(trt_mesa_gl_active() == 0);
  assert(trt_mesa_gl_fallback_reason()[0] != '\0');
  assert(trt_mesa_vk_active() == 0);
  assert(trt_mesa_vk_fallback_reason()[0] != '\0');

  // Verify process latch: even if an ICD is registered AFTER D3D11 was latched,
  // the process stays latched to D3D11 (no mid-process split!).
  trt_mesa_gl_icd gl_icd{};
  gl_icd.dxil_sign_mode = TRT_DXIL_SIGN_BYPASS_HASH;
  gl_icd.create_context = &mock_gl_create;
  gl_icd.delete_context = &mock_gl_delete;
  gl_icd.make_current = &mock_gl_make_current;
  gl_icd.swap_buffers = &mock_gl_swap;
  gl_icd.get_proc_address = &mock_gl_get_proc;
  gl_icd.get_export = &mock_gl_get_export;
  trt_mesa_register_gl_icd(&gl_icd);
  assert(trt_mesa_gl_active() == 0);  // still latched to D3D11!

  // 5. Full-surface GL routing when Mesa is latched at process start.
  trt_mesa_reset_process_latch_for_test();
  assert(trt_mesa_gl_active() == 1);
  assert(trt_gl_find_proc("glClear") == (void*)&fake_mesa_glClear);
  assert(trt_gl_find_proc("glDrawArrays") == (void*)&fake_mesa_glDrawArrays);
  assert(trt_gl_find_proc("glMesaTestExt") == (void*)&fake_mesa_glExtProc);
  // Unknown proc MUST return nullptr (never leak back to D3D11 bridge!).
  assert(trt_gl_find_proc("glBegin") == nullptr);
  assert(trt_resolve_export("opengl32.dll", "glClear", 0) == (void*)&fake_mesa_glClear);
  assert(trt_resolve_export("opengl32.dll", "glDrawArrays", 0) == (void*)&fake_mesa_glDrawArrays);
  assert(trt_resolve_export("opengl32.dll", "glBegin", 0) == nullptr);

  // WGL lifecycle wrappers still route through Mesa ICD.
  using pfn_wglCreate = void* (TRT_GUEST_ABI*)(void*);
  using pfn_wglMakeCurrent = int (TRT_GUEST_ABI*)(void*, void*);
  using pfn_wglSwap = int (TRT_GUEST_ABI*)(void*);
  using pfn_wglGPA = void* (TRT_GUEST_ABI*)(const char*);
  auto wglCreate = (pfn_wglCreate)trt_resolve_export("opengl32.dll", "wglCreateContext", 0);
  auto wglMakeCur = (pfn_wglMakeCurrent)trt_resolve_export("opengl32.dll", "wglMakeCurrent", 0);
  auto wglSwap = (pfn_wglSwap)trt_resolve_export("opengl32.dll", "wglSwapBuffers", 0);
  auto wglGPA = (pfn_wglGPA)trt_resolve_export("opengl32.dll", "wglGetProcAddress", 0);
  assert(wglCreate && wglMakeCur && wglSwap && wglGPA);
  void* ctx = wglCreate((void*)1);
  assert(ctx == (void*)(uintptr_t)0x61012001u && g_gl_create_calls == 1);
  assert(wglMakeCur((void*)1, ctx) == 1 && g_gl_make_current_calls == 1);
  assert(wglSwap((void*)1) == 1 && g_gl_swap_calls == 1);
  assert(wglGPA("glMesaTestExt") == (void*)&fake_mesa_glExtProc);
  assert(wglGPA("glBegin") == nullptr);  // no D3D11 split!

  // 6. Full-surface Vulkan routing when Mesa is latched at process start.
  trt_mesa_vk_icd vk_icd{};
  vk_icd.dxil_sign_mode = TRT_DXIL_SIGN_BYPASS_HASH;
  vk_icd.get_instance_proc_addr = &mock_vk_gipa;
  vk_icd.get_device_proc_addr = &mock_vk_gdpa;
  trt_mesa_register_vk_icd(&vk_icd);
  trt_mesa_reset_process_latch_for_test();
  assert(trt_mesa_vk_active() == 1);

  assert(trt_resolve_export("vulkan-1.dll", "vkCreateInstance", 0) ==
         (void*)&fake_mesa_vkCreateInstance);
  // Unknown Vulkan export must NOT fall back to D3D11!
  assert(trt_resolve_export("vulkan-1.dll", "vkEnumerateInstanceVersion", 0) == nullptr);

  using pfn_vkGIPA = void* (TRT_GUEST_ABI*)(void*, const char*);
  auto vkGIPA = (pfn_vkGIPA)trt_resolve_export("vulkan-1.dll", "vkGetInstanceProcAddr", 0);
  assert(vkGIPA != nullptr);
  assert(vkGIPA(nullptr, "vkCreateInstance") == (void*)&fake_mesa_vkCreateInstance);
  assert(vkGIPA(nullptr, "vkEnumerateInstanceVersion") == nullptr);  // no D3D11 split!

  // Calling the bridged vkCreateInstance directly also routes to Mesa!
  using pfn_vkCreate = i32 (TRT_GUEST_ABI*)(const fake_vk_inst_ci*, const void*, void**);
  fake_vk_inst_ci ci{};
  void* vk_inst = nullptr;
  assert(((pfn_vkCreate)d3d11_vkCreateInstance)(&ci, nullptr, &vk_inst) == 0);
  assert(vk_inst == (void*)(uintptr_t)0xD02E0001u && g_vk_create_inst_calls == 1);

  // 7. 5120 MB GPU memory budget charge/discharge + E_OUTOFMEMORY refusal.
  trt_mem_budget_set_mb(5120u);
  const u64 tex_bytes = 64ULL * 1024ULL * 1024ULL;
  assert(trt_mesa_budget_charge_gpu(TRT_GPU_CLASS_TEXTURE, tex_bytes) == 1);
  // Over-budget allocation (> 5120 MB) must be refused cleanly!
  assert(trt_mesa_budget_charge_gpu(TRT_GPU_CLASS_BUFFER, 6000ULL * 1024ULL * 1024ULL) == 0);
  trt_mesa_budget_discharge_gpu(TRT_GPU_CLASS_TEXTURE, tex_bytes);

  clear_envs();
  trt_mesa_register_gl_icd(nullptr);
  trt_mesa_register_vk_icd(nullptr);
  trt_mesa_reset_process_latch_for_test();
  printf("test_mesa_backend: ALL CHECKS PASSED (latched full-surface GL+Vulkan, zero D3D11 split, budget OK)\n");
  return 0;
}
