// tiramisu/src/host/mesa_backend.hpp
// UWP host loader & CoreWindow swapchain bridge for Mesa D3D12 ICDs:
//   - GLOn12 (d3d12 Gallium): opengl32.dll / libgallium_wgl.dll
//   - Dozen  (dzn Vulkan):    vulkan_dzn.dll
//
// Header-only matching src/host/gl_backend.hpp and src/host/vk_backend.hpp;
// bound in src/host/swapchain.cpp. Only activates when the user selects
// gl_backend=mesa|auto or vk_backend=mesa|auto (or TIRAMISU_*_BACKEND env);
// default remains the proven D3D11 path.
#ifndef TIRAMISU_HOST_MESA_BACKEND_HPP
#define TIRAMISU_HOST_MESA_BACKEND_HPP

#include <cstdint>
#include <cstdio>
#include <cstring>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <d3d12.h>
#include <dxgi1_4.h>
#endif

#include "../trt/mesa_backend.h"

namespace mesa_rt {

#if defined(_WIN32)

// GUID for D3D12ExperimentalShaderModels (76f5573e-f13a-40f5-b297-81ce9e18933f)
// — enables unsigned DXIL shaders on Xbox/Windows Developer Mode.
static constexpr GUID k_d3d12_exp_shader_models = {
    0x76f5573eu, 0xf13au, 0x40f5u,
    {0xb2u, 0x97u, 0x81u, 0xceu, 0x9eu, 0x18u, 0x93u, 0x3fu}};

template <typename Fn>
inline Fn load_proc(HMODULE mod, const char* name) {
  FARPROC fp = ::GetProcAddress(mod, name);
  return reinterpret_cast<Fn>(reinterpret_cast<void*>(fp));
}

inline HMODULE load_packaged_dll(const wchar_t* name) {
#if defined(WINAPI_FAMILY) && !WINAPI_FAMILY_PARTITION(WINAPI_PARTITION_DESKTOP)
  return ::LoadPackagedLibrary(name, 0);
#else
  return ::LoadLibraryW(name);
#endif
}

struct mesa_host_state {
  IDXGISwapChain1* host_swap = nullptr;
  ID3D12Device* host_d3d12 = nullptr;
  uint32_t width = 0;
  uint32_t height = 0;

  HMODULE gl_mod = nullptr;
  HMODULE vk_mod = nullptr;
  HMODULE dxil_mod = nullptr;
  int dxil_sign_mode = TRT_DXIL_SIGN_NONE;

  using pfn_wglCreateContext = void* (__stdcall*)(void*);
  using pfn_wglCreateContextAttribsARB = void* (__stdcall*)(void*, void*, const int*);
  using pfn_wglDeleteContext = int (__stdcall*)(void*);
  using pfn_wglMakeCurrent = int (__stdcall*)(void*, void*);
  using pfn_wglSwapBuffers = int (__stdcall*)(void*);
  using pfn_wglGetProcAddress = void* (__stdcall*)(const char*);
  using pfn_vkGetInstanceProcAddr = void* (__stdcall*)(void*, const char*);
  using pfn_vkGetDeviceProcAddr = void* (__stdcall*)(void*, const char*);

  pfn_wglCreateContext wgl_create = nullptr;
  pfn_wglCreateContextAttribsARB wgl_create_attribs = nullptr;
  pfn_wglDeleteContext wgl_delete = nullptr;
  pfn_wglMakeCurrent wgl_make_current = nullptr;
  pfn_wglSwapBuffers wgl_swap = nullptr;
  pfn_wglGetProcAddress wgl_gpa = nullptr;

  pfn_vkGetInstanceProcAddr vk_gipa = nullptr;
  pfn_vkGetDeviceProcAddr vk_gdpa = nullptr;
};

inline mesa_host_state g_mesa{};

// ---- GLOn12 ICD thunks -----------------------------------------------------
inline void* gl_create_ctx(void* hdc, void* user) {
  auto* st = static_cast<mesa_host_state*>(user);
  return (st && st->wgl_create) ? st->wgl_create(hdc) : nullptr;
}
inline void* gl_create_ctx_attribs(void* hdc, void* share, const int* attrs, void* user) {
  auto* st = static_cast<mesa_host_state*>(user);
  if (!st) return nullptr;
  if (st->wgl_create_attribs) return st->wgl_create_attribs(hdc, share, attrs);
  return st->wgl_create ? st->wgl_create(hdc) : nullptr;
}
inline int gl_delete_ctx(void* hglrc, void* user) {
  auto* st = static_cast<mesa_host_state*>(user);
  return (st && st->wgl_delete) ? st->wgl_delete(hglrc) : 0;
}
inline int gl_make_current(void* hdc, void* hglrc, void* user) {
  auto* st = static_cast<mesa_host_state*>(user);
  return (st && st->wgl_make_current) ? st->wgl_make_current(hdc, hglrc) : 0;
}
inline int gl_swap_buffers(void* hdc, void* user) {
  auto* st = static_cast<mesa_host_state*>(user);
  if (!st) return 0;
  if (st->wgl_swap) return st->wgl_swap(hdc);
  // Fallback: present host DXGI swapchain directly if ICD swapped offscreen.
  if (st->host_swap) {
    return SUCCEEDED(st->host_swap->Present(1, 0)) ? 1 : 0;
  }
  return 0;
}
inline void* gl_get_proc_address(const char* name, void* user) {
  auto* st = static_cast<mesa_host_state*>(user);
  return (st && st->wgl_gpa) ? st->wgl_gpa(name) : nullptr;
}
inline void gl_resize(u32 w, u32 h, void* user) {
  auto* st = static_cast<mesa_host_state*>(user);
  if (st) { st->width = w; st->height = h; }
}

// ---- Dozen (dzn) Vulkan ICD thunks -----------------------------------------
inline void* vk_gipa(void* inst, const char* name, void* user) {
  auto* st = static_cast<mesa_host_state*>(user);
  return (st && st->vk_gipa) ? st->vk_gipa(inst, name) : nullptr;
}
inline void* vk_gdpa(void* dev, const char* name, void* user) {
  auto* st = static_cast<mesa_host_state*>(user);
  if (!st) return nullptr;
  if (st->vk_gdpa) return st->vk_gdpa(dev, name);
  return st->vk_gipa ? st->vk_gipa(nullptr, name) : nullptr;
}
inline u32 vk_present(u64 /*swapchain_id*/, u32 /*image_index*/, void* user) {
  auto* st = static_cast<mesa_host_state*>(user);
  if (st && st->host_swap) {
    return SUCCEEDED(st->host_swap->Present(1, 0)) ? 1u : 0u;
  }
  return 0u;
}
inline void vk_resize(u32 w, u32 h, void* user) {
  auto* st = static_cast<mesa_host_state*>(user);
  if (st) { st->width = w; st->height = h; }
}

inline int probe_dxil_signing() {
  // 1) Agility SDK >= 1.615-retail BYPASS_HASH (set when packaged with D3D12Core.dll >= 1.615).
  int has_agility_1615 = 0;
#ifdef TIRAMISU_D3D12_AGILITY_VERSION
  if (TIRAMISU_D3D12_AGILITY_VERSION >= 615) has_agility_1615 = 1;
#endif
  // 2) Xbox/Windows Dev Mode: D3D12EnableExperimentalFeatures(D3D12ExperimentalShaderModels).
  const HRESULT exp_hr = ::D3D12EnableExperimentalFeatures(
      1, &k_d3d12_exp_shader_models, nullptr, nullptr);
  const int exp_ok = SUCCEEDED(exp_hr) ? 1 : 0;
  // 3) Optional user/package-supplied dxil.dll (not vendored in Tiramisu).
  if (!g_mesa.dxil_mod) g_mesa.dxil_mod = load_packaged_dll(L"dxil.dll");
  const int has_dxil_dll = g_mesa.dxil_mod ? 1 : 0;
  return trt_mesa_select_dxil_sign_mode(has_agility_1615, exp_ok, has_dxil_dll);
}

inline void configure_mesa_env() {
  // Pin Gallium to d3d12 and direct Mesa's on-disk shader cache into
  // Tiramisu's <LocalState>\cache\shaders\mesa directory.
  ::SetEnvironmentVariableA("GALLIUM_DRIVER", "d3d12");
  char cache_dir[512];
  if (trt_mesa_shader_cache_dir(cache_dir, sizeof(cache_dir)) > 0) {
    ::SetEnvironmentVariableA("MESA_SHADER_CACHE_DIR", cache_dir);
    ::SetEnvironmentVariableA("MESA_SHADER_CACHE_DISABLE", "false");
  }
}

inline void shutdown() {
  trt_mesa_register_gl_icd(nullptr);
  trt_mesa_register_vk_icd(nullptr);
  if (g_mesa.gl_mod) { ::FreeLibrary(g_mesa.gl_mod); g_mesa.gl_mod = nullptr; }
  if (g_mesa.vk_mod) { ::FreeLibrary(g_mesa.vk_mod); g_mesa.vk_mod = nullptr; }
  if (g_mesa.dxil_mod) { ::FreeLibrary(g_mesa.dxil_mod); g_mesa.dxil_mod = nullptr; }
  g_mesa = {};
}

inline void bind(IDXGISwapChain1* swap, ID3D12Device* d3d12_dev,
                 uint32_t width, uint32_t height) {
  const int gl_mode = trt_mesa_gl_requested_mode();
  const int vk_mode = trt_mesa_vk_requested_mode();
  if (gl_mode == TRT_GFX_BACKEND_D3D11 && vk_mode == TRT_GFX_BACKEND_D3D11) {
    return;  // default D3D11 path: zero overhead, no DLL loads
  }

  g_mesa.host_swap = swap;
  g_mesa.host_d3d12 = d3d12_dev;
  g_mesa.width = width;
  g_mesa.height = height;
  configure_mesa_env();
  g_mesa.dxil_sign_mode = probe_dxil_signing();

  if (gl_mode != TRT_GFX_BACKEND_D3D11) {
    g_mesa.gl_mod = load_packaged_dll(L"mesa_opengl32.dll");
    if (!g_mesa.gl_mod) g_mesa.gl_mod = load_packaged_dll(L"libgallium_wgl.dll");
    if (g_mesa.gl_mod) {
      g_mesa.wgl_create = load_proc<mesa_host_state::pfn_wglCreateContext>(g_mesa.gl_mod, "wglCreateContext");
      g_mesa.wgl_create_attribs = load_proc<mesa_host_state::pfn_wglCreateContextAttribsARB>(g_mesa.gl_mod, "wglCreateContextAttribsARB");
      g_mesa.wgl_delete = load_proc<mesa_host_state::pfn_wglDeleteContext>(g_mesa.gl_mod, "wglDeleteContext");
      g_mesa.wgl_make_current = load_proc<mesa_host_state::pfn_wglMakeCurrent>(g_mesa.gl_mod, "wglMakeCurrent");
      g_mesa.wgl_swap = load_proc<mesa_host_state::pfn_wglSwapBuffers>(g_mesa.gl_mod, "wglSwapBuffers");
      g_mesa.wgl_gpa = load_proc<mesa_host_state::pfn_wglGetProcAddress>(g_mesa.gl_mod, "wglGetProcAddress");
      if (g_mesa.wgl_create && g_mesa.wgl_swap) {
        trt_mesa_gl_icd icd{};
        icd.user = &g_mesa;
        icd.dxil_sign_mode = g_mesa.dxil_sign_mode;
        icd.create_context = &gl_create_ctx;
        icd.create_context_attribs = &gl_create_ctx_attribs;
        icd.delete_context = &gl_delete_ctx;
        icd.make_current = &gl_make_current;
        icd.swap_buffers = &gl_swap_buffers;
        icd.get_proc_address = &gl_get_proc_address;
        icd.resize = &gl_resize;
        trt_mesa_register_gl_icd(&icd);
      }
    }
  }

  if (vk_mode != TRT_GFX_BACKEND_D3D11) {
    g_mesa.vk_mod = load_packaged_dll(L"vulkan_dzn.dll");
    if (g_mesa.vk_mod) {
      g_mesa.vk_gipa = load_proc<mesa_host_state::pfn_vkGetInstanceProcAddr>(g_mesa.vk_mod, "vk_icdGetInstanceProcAddr");
      if (!g_mesa.vk_gipa) {
        g_mesa.vk_gipa = load_proc<mesa_host_state::pfn_vkGetInstanceProcAddr>(g_mesa.vk_mod, "vkGetInstanceProcAddr");
      }
      g_mesa.vk_gdpa = load_proc<mesa_host_state::pfn_vkGetDeviceProcAddr>(g_mesa.vk_mod, "vkGetDeviceProcAddr");
      if (g_mesa.vk_gipa) {
        trt_mesa_vk_icd icd{};
        icd.user = &g_mesa;
        icd.dxil_sign_mode = g_mesa.dxil_sign_mode;
        icd.get_instance_proc_addr = &vk_gipa;
        icd.get_device_proc_addr = &vk_gdpa;
        icd.present = &vk_present;
        icd.resize = &vk_resize;
        trt_mesa_register_vk_icd(&icd);
      }
    }
  }
}

#else  // !_WIN32 (Linux offline harness)

inline void bind(void*, void*, uint32_t, uint32_t) {}
inline void shutdown() {
  trt_mesa_register_gl_icd(nullptr);
  trt_mesa_register_vk_icd(nullptr);
}

#endif  // _WIN32

}  // namespace mesa_rt

#endif  // TIRAMISU_HOST_MESA_BACKEND_HPP
