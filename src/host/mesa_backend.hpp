// tiramisu/src/host/mesa_backend.hpp
// Host-side loader for optional Mesa D3D12 ICDs (GLOn12 opengl32/libgallium_wgl
// and Dozen vulkan_dzn) sharing Tiramisu's D3D12 device, CoreWindow
// IDXGISwapChain1, DXIL signing probe, and 5120 MB GPU memory budget.
//
// UWP WGL DLL loading is gated on BOTH:
//   1. Build-time capability flag TIRAMISU_MESA_UWP_WGL_READY (defaults to 0
//      on UWP until the UWP build of mesa_opengl32.dll + libgallium_wgl.dll
//      is explicitly packaged and enabled), AND
//   2. Runtime capability check verifying that the loaded UWP DLL exports
//      tiramisu_mesa_set_external_d3d12 and tiramisu_mesa_set_budget_callbacks.
// If any gate fails, the host cleanly unloads and leaves D3D11 active.
#pragma once

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <d3d12.h>
#include <dxgi1_4.h>
#include <windows.h>

#include "../trt/mesa_backend.h"

#if defined(WINAPI_FAMILY) && !WINAPI_FAMILY_PARTITION(WINAPI_PARTITION_DESKTOP)
#define TIRAMISU_HOST_IS_UWP 1
#ifndef TIRAMISU_MESA_UWP_WGL_READY
#define TIRAMISU_MESA_UWP_WGL_READY 0
#endif
#else
#define TIRAMISU_HOST_IS_UWP 0
#ifndef TIRAMISU_MESA_UWP_WGL_READY
#define TIRAMISU_MESA_UWP_WGL_READY 1
#endif
#endif

namespace mesa_rt {

template <typename Fn>
inline Fn load_proc(HMODULE mod, const char* name) {
  if (!mod || !name) return nullptr;
  void* raw = reinterpret_cast<void*>(GetProcAddress(mod, name));
  Fn out = nullptr;
  memcpy(&out, &raw, sizeof(out));
  return out;
}

inline HMODULE load_packaged_or_local(const wchar_t* name) {
#if TIRAMISU_HOST_IS_UWP
  return LoadPackagedLibrary(name, 0);
#else
  return LoadLibraryW(name);
#endif
}

// Mesa UWP bridge ABI (exported by libgallium_wgl.dll and vulkan_dzn.dll).
using pfn_tiramisu_mesa_set_external_d3d12 = void (*)(void*, void*, void*);
using pfn_tiramisu_mesa_budget_charge = int (*)(uint32_t, uint64_t);
using pfn_tiramisu_mesa_budget_discharge = void (*)(uint32_t, uint64_t);
using pfn_tiramisu_mesa_set_budget_callbacks =
    void (*)(pfn_tiramisu_mesa_budget_charge, pfn_tiramisu_mesa_budget_discharge);

inline bool bind_uwp_bridge(HMODULE mod, ID3D12Device* dev,
                            ID3D12CommandQueue* queue,
                            IDXGISwapChain1* swapchain,
                            bool require_exports) {
  if (!mod) return false;
  auto set_ext = load_proc<pfn_tiramisu_mesa_set_external_d3d12>(
      mod, "tiramisu_mesa_set_external_d3d12");
  auto set_bgt = load_proc<pfn_tiramisu_mesa_set_budget_callbacks>(
      mod, "tiramisu_mesa_set_budget_callbacks");
  if (require_exports && (!set_ext || !set_bgt)) {
    return false;
  }
  if (set_ext) set_ext(dev, queue, swapchain);
  if (set_bgt) {
    set_bgt(&trt_mesa_budget_charge_gpu, &trt_mesa_budget_discharge_gpu);
  }
  return true;
}

struct host_state {
  HMODULE gl_dll = nullptr;
  HMODULE gl_wgl_dll = nullptr;
  HMODULE vk_dll = nullptr;
  IDXGISwapChain1* swap = nullptr;
  ID3D12Device* dev12 = nullptr;
  u32 width = 0;
  u32 height = 0;
  int dxil_sign_mode = TRT_DXIL_SIGN_NONE;

  void* (WINAPI* wgl_create_context)(HDC) = nullptr;
  void* (WINAPI* wgl_create_context_attribs)(HDC, HGLRC, const int*) = nullptr;
  BOOL (WINAPI* wgl_delete_context)(HGLRC) = nullptr;
  BOOL (WINAPI* wgl_make_current)(HDC, HGLRC) = nullptr;
  BOOL (WINAPI* wgl_swap_buffers)(HDC) = nullptr;
  PROC (WINAPI* wgl_get_proc_address)(LPCSTR) = nullptr;

  void* (WINAPI* vk_get_instance_proc_addr)(void*, const char*) = nullptr;
  void* (WINAPI* vk_get_device_proc_addr)(void*, const char*) = nullptr;
};

inline host_state& state() {
  static host_state s;
  return s;
}

// Probe available DXIL signing mode on the current Windows/UWP host.
inline int probe_dxil_sign_mode(ID3D12Device* dev) {
  int has_agility_1615 = 0;
  if (HMODULE core = load_packaged_or_local(L"D3D12Core.dll")) {
    has_agility_1615 = 1;
    FreeLibrary(core);
  }
  int experimental_ok = 0;
  if (!has_agility_1615 && dev) {
    static const GUID kExpShaderModels = {
        0x76f5573e, 0xf13a, 0x40f5,
        {0xb2, 0x97, 0x81, 0xce, 0x9e, 0x18, 0x93, 0x3f}};
    if (SUCCEEDED(D3D12EnableExperimentalFeatures(1, &kExpShaderModels,
                                                  nullptr, nullptr))) {
      experimental_ok = 1;
    }
  }
  int has_dxil_dll = 0;
  if (!has_agility_1615 && !experimental_ok) {
    if (HMODULE dxil = load_packaged_or_local(L"dxil.dll")) {
      has_dxil_dll = 1;
      FreeLibrary(dxil);
    }
  }
  return trt_mesa_select_dxil_sign_mode(has_agility_1615, experimental_ok,
                                        has_dxil_dll);
}

inline void* gl_create_ctx_cb(void* hdc, void*) {
  auto& s = state();
  return s.wgl_create_context ? s.wgl_create_context(reinterpret_cast<HDC>(hdc))
                              : nullptr;
}
inline void* gl_create_ctx_attribs_cb(void* hdc, void* share,
                                      const int* attribs, void*) {
  auto& s = state();
  if (s.wgl_create_context_attribs) {
    return s.wgl_create_context_attribs(reinterpret_cast<HDC>(hdc),
                                        reinterpret_cast<HGLRC>(share), attribs);
  }
  return gl_create_ctx_cb(hdc, nullptr);
}
inline int gl_delete_ctx_cb(void* ctx, void*) {
  auto& s = state();
  return (s.wgl_delete_context &&
          s.wgl_delete_context(reinterpret_cast<HGLRC>(ctx)))
             ? 1
             : 0;
}
inline int gl_make_current_cb(void* hdc, void* ctx, void*) {
  auto& s = state();
  return (s.wgl_make_current &&
          s.wgl_make_current(reinterpret_cast<HDC>(hdc),
                             reinterpret_cast<HGLRC>(ctx)))
             ? 1
             : 0;
}
inline int gl_swap_buffers_cb(void* hdc, void*) {
  auto& s = state();
  return (s.wgl_swap_buffers &&
          s.wgl_swap_buffers(reinterpret_cast<HDC>(hdc)))
             ? 1
             : 0;
}
inline void* gl_get_proc_cb(const char* name, void*) {
  auto& s = state();
  if (!name || !name[0]) return nullptr;
  if (s.wgl_get_proc_address) {
    if (void* p = reinterpret_cast<void*>(s.wgl_get_proc_address(name))) {
      return p;
    }
  }
  if (s.gl_dll) {
    return reinterpret_cast<void*>(GetProcAddress(s.gl_dll, name));
  }
  return nullptr;
}
inline void* gl_get_export_cb(const char* name, void*) {
  auto& s = state();
  if (!name || !name[0] || !s.gl_dll) return nullptr;
  return reinterpret_cast<void*>(GetProcAddress(s.gl_dll, name));
}
inline void gl_resize_cb(u32 w, u32 h, void*) {
  auto& s = state();
  s.width = w;
  s.height = h;
}

inline void* vk_gipa_cb(void* inst, const char* name, void*) {
  auto& s = state();
  return (s.vk_get_instance_proc_addr && name)
             ? s.vk_get_instance_proc_addr(inst, name)
             : nullptr;
}
inline void* vk_gdpa_cb(void* dev, const char* name, void*) {
  auto& s = state();
  return (s.vk_get_device_proc_addr && name)
             ? s.vk_get_device_proc_addr(dev, name)
             : nullptr;
}
inline void vk_resize_cb(u32 w, u32 h, void*) {
  auto& s = state();
  s.width = w;
  s.height = h;
}

inline void shutdown() {
  auto& s = state();
  trt_mesa_register_gl_icd(nullptr);
  trt_mesa_register_vk_icd(nullptr);
  if (s.gl_dll) {
    FreeLibrary(s.gl_dll);
    s.gl_dll = nullptr;
  }
  if (s.gl_wgl_dll) {
    FreeLibrary(s.gl_wgl_dll);
    s.gl_wgl_dll = nullptr;
  }
  if (s.vk_dll) {
    FreeLibrary(s.vk_dll);
    s.vk_dll = nullptr;
  }
  s.swap = nullptr;
  s.dev12 = nullptr;
  s.dxil_sign_mode = TRT_DXIL_SIGN_NONE;
}

inline void bind(IDXGISwapChain1* swap, ID3D12Device* dev12, u32 w, u32 h) {
  auto& s = state();
  s.swap = swap;
  s.dev12 = dev12;
  s.width = w;
  s.height = h;

  const int gl_req = trt_mesa_gl_requested_mode();
  const int vk_req = trt_mesa_vk_requested_mode();
  if (gl_req == TRT_GFX_BACKEND_D3D11 && vk_req == TRT_GFX_BACKEND_D3D11) {
    return;
  }

  s.dxil_sign_mode = probe_dxil_sign_mode(dev12);
  if (s.dxil_sign_mode == TRT_DXIL_SIGN_NONE) {
    return;
  }

  // ---- OpenGL via Mesa GLOn12 (mesa_opengl32.dll + libgallium_wgl.dll) ----
  // Gated on UWP by TIRAMISU_MESA_UWP_WGL_READY + runtime bridge export check.
  if (gl_req != TRT_GFX_BACKEND_D3D11 && !s.gl_dll) {
#if TIRAMISU_MESA_UWP_WGL_READY
    s.gl_wgl_dll = load_packaged_or_local(L"libgallium_wgl.dll");
    const bool wgl_bridge_ok =
        bind_uwp_bridge(s.gl_wgl_dll, dev12, nullptr, swap,
                        TIRAMISU_HOST_IS_UWP != 0);
    if (wgl_bridge_ok) {
      s.gl_dll = load_packaged_or_local(L"mesa_opengl32.dll");
      if (!s.gl_dll) s.gl_dll = load_packaged_or_local(L"opengl32.dll");
    }
    if (s.gl_dll && wgl_bridge_ok) {
      s.wgl_create_context =
          load_proc<void* (WINAPI*)(HDC)>(s.gl_dll, "wglCreateContext");
      s.wgl_create_context_attribs =
          load_proc<void* (WINAPI*)(HDC, HGLRC, const int*)>(
              s.gl_dll, "wglCreateContextAttribsARB");
      s.wgl_delete_context =
          load_proc<BOOL (WINAPI*)(HGLRC)>(s.gl_dll, "wglDeleteContext");
      s.wgl_make_current =
          load_proc<BOOL (WINAPI*)(HDC, HGLRC)>(s.gl_dll, "wglMakeCurrent");
      s.wgl_swap_buffers =
          load_proc<BOOL (WINAPI*)(HDC)>(s.gl_dll, "wglSwapBuffers");
      s.wgl_get_proc_address =
          load_proc<PROC (WINAPI*)(LPCSTR)>(s.gl_dll, "wglGetProcAddress");
      if (s.wgl_create_context && s.wgl_make_current &&
          s.wgl_swap_buffers && s.wgl_get_proc_address) {
        trt_mesa_gl_icd icd{};
        icd.dxil_sign_mode = s.dxil_sign_mode;
        icd.create_context = &gl_create_ctx_cb;
        icd.create_context_attribs = &gl_create_ctx_attribs_cb;
        icd.delete_context = &gl_delete_ctx_cb;
        icd.make_current = &gl_make_current_cb;
        icd.swap_buffers = &gl_swap_buffers_cb;
        icd.get_proc_address = &gl_get_proc_cb;
        icd.get_export = &gl_get_export_cb;
        icd.resize = &gl_resize_cb;
        trt_mesa_register_gl_icd(&icd);
      } else {
        FreeLibrary(s.gl_dll);
        s.gl_dll = nullptr;
      }
    }
    if (!s.gl_dll && s.gl_wgl_dll) {
      FreeLibrary(s.gl_wgl_dll);
      s.gl_wgl_dll = nullptr;
    }
#endif
  }

  // ---- Vulkan via Mesa Dozen (vulkan_dzn.dll) ----
  if (vk_req != TRT_GFX_BACKEND_D3D11 && !s.vk_dll) {
    s.vk_dll = load_packaged_or_local(L"vulkan_dzn.dll");
    const bool vk_bridge_ok =
        bind_uwp_bridge(s.vk_dll, dev12, nullptr, swap,
                        TIRAMISU_HOST_IS_UWP != 0);
    if (s.vk_dll && vk_bridge_ok) {
      s.vk_get_instance_proc_addr =
          load_proc<void* (WINAPI*)(void*, const char*)>(
              s.vk_dll, "vk_icdGetInstanceProcAddr");
      if (!s.vk_get_instance_proc_addr) {
        s.vk_get_instance_proc_addr =
            load_proc<void* (WINAPI*)(void*, const char*)>(
                s.vk_dll, "vkGetInstanceProcAddr");
      }
      s.vk_get_device_proc_addr =
          load_proc<void* (WINAPI*)(void*, const char*)>(
              s.vk_dll, "vkGetDeviceProcAddr");
      if (s.vk_get_instance_proc_addr) {
        trt_mesa_vk_icd icd{};
        icd.dxil_sign_mode = s.dxil_sign_mode;
        icd.get_instance_proc_addr = &vk_gipa_cb;
        icd.get_device_proc_addr = &vk_gdpa_cb;
        icd.resize = &vk_resize_cb;
        trt_mesa_register_vk_icd(&icd);
      } else {
        FreeLibrary(s.vk_dll);
        s.vk_dll = nullptr;
      }
    } else if (s.vk_dll) {
      FreeLibrary(s.vk_dll);
      s.vk_dll = nullptr;
    }
  }
}

}  // namespace mesa_rt
