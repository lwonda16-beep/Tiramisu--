// tiramisu/tests/test_mesa_backend.cpp
// Offline unit test for the selectable Mesa D3D12 graphics backend.
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "../src/host/settings.h"
#include "../src/trt/bridge_opengl32.h"
#include "../src/trt/bridge_vulkan.h"
#include "../src/trt/mesa_backend.h"

namespace {

using pfn_wglCreateContext = void* (TRT_GUEST_ABI*)(void*);
using pfn_wglDeleteContext = int (TRT_GUEST_ABI*)(void*);
using pfn_wglMakeCurrent = int (TRT_GUEST_ABI*)(void*, void*);
using pfn_wglSwapBuffers = int (TRT_GUEST_ABI*)(void*);
using pfn_wglGetProcAddress = void* (TRT_GUEST_ABI*)(const char*);
using pfn_vkGetInstanceProcAddr = void* (TRT_GUEST_ABI*)(void*, const char*);
using pfn_vkGetDeviceProcAddr = void* (TRT_GUEST_ABI*)(void*, const char*);

struct mock_gl_state {
  int creates = 0;
  int deletes = 0;
  int make_currents = 0;
  int swaps = 0;
  int gpas = 0;
};

void* mock_gl_create(void* /*hdc*/, void* user) {
  auto* s = static_cast<mock_gl_state*>(user);
  ++s->creates;
  return reinterpret_cast<void*>(0x12340000ULL + static_cast<unsigned long long>(s->creates));
}
int mock_gl_delete(void* /*hglrc*/, void* user) {
  auto* s = static_cast<mock_gl_state*>(user);
  ++s->deletes;
  return 1;
}
int mock_gl_make_current(void* /*hdc*/, void* /*hglrc*/, void* user) {
  auto* s = static_cast<mock_gl_state*>(user);
  ++s->make_currents;
  return 1;
}
int mock_gl_swap(void* /*hdc*/, void* user) {
  auto* s = static_cast<mock_gl_state*>(user);
  ++s->swaps;
  return 1;
}
void* mock_gl_gpa(const char* name, void* user) {
  auto* s = static_cast<mock_gl_state*>(user);
  ++s->gpas;
  if (name && strcmp(name, "glMockMesaExt") == 0) {
    return reinterpret_cast<void*>(0xDEADBEEFULL);
  }
  return nullptr;
}

struct mock_vk_state {
  int gipas = 0;
  int gdpas = 0;
};

void* mock_vk_gipa(void* /*inst*/, const char* name, void* user) {
  auto* s = static_cast<mock_vk_state*>(user);
  ++s->gipas;
  if (name && strcmp(name, "vkMockDozenExt") == 0) {
    return reinterpret_cast<void*>(0xCAFEBABEULL);
  }
  return nullptr;
}
void* mock_vk_gdpa(void* /*dev*/, const char* name, void* user) {
  auto* s = static_cast<mock_vk_state*>(user);
  ++s->gdpas;
  if (name && strcmp(name, "vkMockDozenDevExt") == 0) {
    return reinterpret_cast<void*>(0xFEEDFACEULL);
  }
  return nullptr;
}

void clear_mesa_env() {
  unsetenv("TIRAMISU_GL_BACKEND");
  unsetenv("TIRAMISU_VK_BACKEND");
  unsetenv("TIRAMISU_MESA_D3D12");
  unsetenv("TIRAMISU_MESA_SHADER_CACHE");
}

}  // namespace

int main() {
  clear_mesa_env();
  trt_mesa_register_gl_icd(nullptr);
  trt_mesa_register_vk_icd(nullptr);
  trt_bridge_register_opengl32();
  trt_bridge_register_vulkan();

  auto fn_wglCreateContext = reinterpret_cast<pfn_wglCreateContext>(trt_gl_find_proc("wglCreateContext"));
  auto fn_wglDeleteContext = reinterpret_cast<pfn_wglDeleteContext>(trt_gl_find_proc("wglDeleteContext"));
  auto fn_wglMakeCurrent = reinterpret_cast<pfn_wglMakeCurrent>(trt_gl_find_proc("wglMakeCurrent"));
  auto fn_wglSwapBuffers = reinterpret_cast<pfn_wglSwapBuffers>(trt_gl_find_proc("wglSwapBuffers"));
  auto fn_wglGetProcAddress = reinterpret_cast<pfn_wglGetProcAddress>(trt_gl_find_proc("wglGetProcAddress"));
  auto fn_vkGipa = reinterpret_cast<pfn_vkGetInstanceProcAddr>(
      trt_resolve_export("vulkan-1", "vkGetInstanceProcAddr", 0));
  auto fn_vkGdpa = reinterpret_cast<pfn_vkGetDeviceProcAddr>(
      trt_resolve_export("vulkan-1", "vkGetDeviceProcAddr", 0));
  assert(fn_wglCreateContext && fn_wglDeleteContext && fn_wglMakeCurrent &&
         fn_wglSwapBuffers && fn_wglGetProcAddress && fn_vkGipa && fn_vkGdpa);

  // 1. Default backend is D3D11 (no regression).
  assert(trt_mesa_gl_requested_mode() == TRT_GFX_BACKEND_D3D11);
  assert(trt_mesa_vk_requested_mode() == TRT_GFX_BACKEND_D3D11);
  assert(trt_mesa_gl_active() == 0);
  assert(trt_mesa_vk_active() == 0);
  assert(strcmp(trt_gfx_backend_name(TRT_GFX_BACKEND_D3D11), "d3d11") == 0);
  assert(strcmp(trt_gfx_backend_name(TRT_GFX_BACKEND_MESA_D3D12), "mesa") == 0);
  assert(trt_gfx_backend_parse("glon12") == TRT_GFX_BACKEND_MESA_D3D12);
  assert(trt_gfx_backend_parse("dzn") == TRT_GFX_BACKEND_MESA_D3D12);
  assert(trt_gfx_backend_parse("auto") == TRT_GFX_BACKEND_AUTO);
  assert(trt_gfx_backend_parse("unknown") == TRT_GFX_BACKEND_D3D11);

  // 2. DXIL signing strategy priority: BYPASS_HASH > EXPERIMENTAL > DXIL_DLL > NONE.
  assert(trt_mesa_select_dxil_sign_mode(1, 1, 1) == TRT_DXIL_SIGN_BYPASS_HASH);
  assert(trt_mesa_select_dxil_sign_mode(0, 1, 1) == TRT_DXIL_SIGN_EXPERIMENTAL);
  assert(trt_mesa_select_dxil_sign_mode(0, 0, 1) == TRT_DXIL_SIGN_DXIL_DLL);
  assert(trt_mesa_select_dxil_sign_mode(0, 0, 0) == TRT_DXIL_SIGN_NONE);
  assert(strcmp(trt_dxil_sign_mode_name(TRT_DXIL_SIGN_BYPASS_HASH), "bypass_hash") == 0);

  // 3. settings.ini round-trip for gl_backend and vk_backend.
  {
    longan::host_settings s{};
    assert(s.gl_backend == "d3d11");
    assert(s.vk_backend == "d3d11");
    s.gl_backend = "mesa";
    s.vk_backend = "auto";
    const std::string ini = s.to_ini();
    assert(ini.find("gl_backend=mesa\n") != std::string::npos);
    assert(ini.find("vk_backend=auto\n") != std::string::npos);
    longan::host_settings parsed{};
    parsed.apply_ini(ini);
    assert(parsed.gl_backend == "mesa");
    assert(parsed.vk_backend == "auto");
  }

  // 4. Fallback when Mesa is requested via env but no ICD is registered.
  setenv("TIRAMISU_GL_BACKEND", "mesa", 1);
  setenv("TIRAMISU_VK_BACKEND", "mesa", 1);
  assert(trt_mesa_gl_requested_mode() == TRT_GFX_BACKEND_MESA_D3D12);
  assert(trt_mesa_vk_requested_mode() == TRT_GFX_BACKEND_MESA_D3D12);
  assert(trt_mesa_gl_active() == 0);
  assert(trt_mesa_vk_active() == 0);
  assert(strstr(trt_mesa_gl_fallback_reason(), "not registered") != nullptr);
  assert(strstr(trt_mesa_vk_fallback_reason(), "not registered") != nullptr);

  // 5. Fallback when ICD is registered but DXIL signing is unavailable.
  mock_gl_state gls{};
  trt_mesa_gl_icd gl_icd{};
  gl_icd.user = &gls;
  gl_icd.dxil_sign_mode = TRT_DXIL_SIGN_NONE;
  gl_icd.create_context = &mock_gl_create;
  gl_icd.delete_context = &mock_gl_delete;
  gl_icd.make_current = &mock_gl_make_current;
  gl_icd.swap_buffers = &mock_gl_swap;
  gl_icd.get_proc_address = &mock_gl_gpa;
  trt_mesa_register_gl_icd(&gl_icd);
  assert(trt_mesa_gl_active() == 0);
  assert(strstr(trt_mesa_gl_fallback_reason(), "DXIL signing") != nullptr);

  // 6. Active GLOn12 ICD dispatch through bridge_opengl32 WGL entry points.
  gl_icd.dxil_sign_mode = TRT_DXIL_SIGN_BYPASS_HASH;
  trt_mesa_register_gl_icd(&gl_icd);
  assert(trt_mesa_gl_active() == 1);
  void* ctx = fn_wglCreateContext(reinterpret_cast<void*>(0x1));
  assert(ctx == reinterpret_cast<void*>(0x12340001ULL));
  assert(fn_wglMakeCurrent(reinterpret_cast<void*>(0x1), ctx) == 1);
  assert(fn_wglSwapBuffers(reinterpret_cast<void*>(0x1)) == 1);
  assert(fn_wglGetProcAddress("glMockMesaExt") == reinterpret_cast<void*>(0xDEADBEEFULL));
  assert(fn_wglDeleteContext(ctx) == 1);
  assert(gls.creates == 1 && gls.make_currents == 1 && gls.swaps == 1 &&
         gls.gpas == 1 && gls.deletes == 1);

  // 7. Active Dozen ICD dispatch through bridge_vulkan entry points.
  mock_vk_state vks{};
  trt_mesa_vk_icd vk_icd{};
  vk_icd.user = &vks;
  vk_icd.dxil_sign_mode = TRT_DXIL_SIGN_EXPERIMENTAL;
  vk_icd.get_instance_proc_addr = &mock_vk_gipa;
  vk_icd.get_device_proc_addr = &mock_vk_gdpa;
  trt_mesa_register_vk_icd(&vk_icd);
  assert(trt_mesa_vk_active() == 1);
  assert(fn_vkGipa(nullptr, "vkMockDozenExt") == reinterpret_cast<void*>(0xCAFEBABEULL));
  assert(fn_vkGdpa(nullptr, "vkMockDozenDevExt") == reinterpret_cast<void*>(0xFEEDFACEULL));
  assert(vks.gipas == 1 && vks.gdpas == 1);

  // 8. Global env toggle TIRAMISU_MESA_D3D12=0 reverts cleanly to D3D11.
  clear_mesa_env();
  setenv("TIRAMISU_MESA_D3D12", "0", 1);
  assert(trt_mesa_gl_active() == 0);
  assert(trt_mesa_vk_active() == 0);
  assert(fn_wglGetProcAddress("glMockMesaExt") == nullptr);

  // 9. Shader cache dir resolution via env override.
  setenv("TIRAMISU_MESA_SHADER_CACHE", "/tmp/tiramisu_mesa_cache", 1);
  char cache_dir[128];
  assert(trt_mesa_shader_cache_dir(cache_dir, sizeof(cache_dir)) > 0);
  assert(strcmp(cache_dir, "/tmp/tiramisu_mesa_cache") == 0);

  // 10. 5120 MB memory budget governor GPU charge/discharge integration.
  const u64 before = trt_mem_budget_gpu_class_bytes(TRT_GPU_CLASS_SHADER);
  assert(trt_mesa_budget_charge_gpu(TRT_GPU_CLASS_SHADER, 4096) == 0);
  assert(trt_mem_budget_gpu_class_bytes(TRT_GPU_CLASS_SHADER) == before + 4096);
  trt_mesa_budget_discharge_gpu(TRT_GPU_CLASS_SHADER, 4096);
  assert(trt_mem_budget_gpu_class_bytes(TRT_GPU_CLASS_SHADER) == before);

  trt_mesa_register_gl_icd(nullptr);
  trt_mesa_register_vk_icd(nullptr);
  clear_mesa_env();
  puts("test_mesa_backend: ALL CHECKS PASSED");
  return 0;
}
