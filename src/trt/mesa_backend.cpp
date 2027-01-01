// tiramisu/src/trt/mesa_backend.cpp
// Selectable Mesa D3D12 graphics backend registry, process-wide backend latch,
// full-surface GL/Vulkan export resolution, DXIL signing policy, and 5120 MB
// GPU budget hooks.
#include "mesa_backend.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <mutex>
#include <string>


namespace {

std::mutex g_mesa_mu;

int g_gl_settings_mode = TRT_GFX_BACKEND_D3D11;
int g_vk_settings_mode = TRT_GFX_BACKEND_D3D11;

bool g_gl_icd_registered = false;
trt_mesa_gl_icd g_gl_icd{};
bool g_vk_icd_registered = false;
trt_mesa_vk_icd g_vk_icd{};

// Process-wide latches: picked once on first GL or Vulkan dispatch so no
// entry point can split between Mesa D3D12 and the D3D11 bridge.
bool g_gl_latched = false;
bool g_gl_latched_mesa = false;
bool g_vk_latched = false;
bool g_vk_latched_mesa = false;

std::string g_gl_fallback_reason;
std::string g_vk_fallback_reason;

bool iequals(const char* a, const char* b) {
  if (!a || !b) return false;
  while (*a && *b) {
    if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return false;
    ++a;
    ++b;
  }
  return *a == '\0' && *b == '\0';
}

int read_env_mode(const char* primary, const char* fallback_env, int settings_mode) {
  const char* v = getenv(primary);
  if ((!v || !v[0]) && fallback_env) v = getenv(fallback_env);
  if (v && v[0]) return trt_gfx_backend_parse(v);
  return settings_mode;
}

bool gl_icd_ready_locked(std::string* reason_out) {
  if (!g_gl_icd_registered) {
    if (reason_out) *reason_out = "Mesa GLOn12 ICD not loaded";
    return false;
  }
  if (!g_gl_icd.create_context || !g_gl_icd.make_current ||
      !g_gl_icd.swap_buffers || !g_gl_icd.get_proc_address) {
    if (reason_out) *reason_out = "Mesa GLOn12 ICD table incomplete";
    return false;
  }
  if (g_gl_icd.dxil_sign_mode == TRT_DXIL_SIGN_NONE) {
    if (reason_out) *reason_out = "DXIL shader signing unavailable";
    return false;
  }
  if (reason_out) reason_out->clear();
  return true;
}

bool vk_icd_ready_locked(std::string* reason_out) {
  if (!g_vk_icd_registered) {
    if (reason_out) *reason_out = "Mesa Dozen Vulkan ICD not loaded";
    return false;
  }
  if (!g_vk_icd.get_instance_proc_addr) {
    if (reason_out) *reason_out = "Mesa Dozen Vulkan ICD table incomplete";
    return false;
  }
  if (g_vk_icd.dxil_sign_mode == TRT_DXIL_SIGN_NONE) {
    if (reason_out) *reason_out = "DXIL shader signing unavailable";
    return false;
  }
  if (reason_out) reason_out->clear();
  return true;
}

// Latch the GL backend once per process. Caller holds g_mesa_mu.
bool latch_gl_backend_locked() {
  if (g_gl_latched) return g_gl_latched_mesa;
  const int req = read_env_mode("TIRAMISU_GL_BACKEND", "TIRAMISU_GFX_BACKEND",
                                g_gl_settings_mode);
  g_gl_latched = true;
  if (req == TRT_GFX_BACKEND_D3D11) {
    g_gl_latched_mesa = false;
    g_gl_fallback_reason.clear();
    return false;
  }
  std::string reason;
  if (gl_icd_ready_locked(&reason)) {
    g_gl_latched_mesa = true;
    g_gl_fallback_reason.clear();
    return true;
  }
  g_gl_latched_mesa = false;
  g_gl_fallback_reason = reason;
  return false;
}

// Latch the Vulkan backend once per process. Caller holds g_mesa_mu.
bool latch_vk_backend_locked() {
  if (g_vk_latched) return g_vk_latched_mesa;
  const int req = read_env_mode("TIRAMISU_VK_BACKEND", "TIRAMISU_GFX_BACKEND",
                                g_vk_settings_mode);
  g_vk_latched = true;
  if (req == TRT_GFX_BACKEND_D3D11) {
    g_vk_latched_mesa = false;
    g_vk_fallback_reason.clear();
    return false;
  }
  std::string reason;
  if (vk_icd_ready_locked(&reason)) {
    g_vk_latched_mesa = true;
    g_vk_fallback_reason.clear();
    return true;
  }
  g_vk_latched_mesa = false;
  g_vk_fallback_reason = reason;
  return false;
}

}  // namespace

extern "C" {

int trt_gfx_backend_parse(const char* name) {
  if (!name || !name[0]) return TRT_GFX_BACKEND_D3D11;
  if (iequals(name, "mesa") || iequals(name, "mesa-d3d12") ||
      iequals(name, "d3d12") || iequals(name, "glon12") ||
      iequals(name, "dozen")) {
    return TRT_GFX_BACKEND_MESA_D3D12;
  }
  if (iequals(name, "auto")) return TRT_GFX_BACKEND_AUTO;
  return TRT_GFX_BACKEND_D3D11;
}

const char* trt_gfx_backend_name(int mode) {
  switch (mode) {
    case TRT_GFX_BACKEND_MESA_D3D12: return "mesa";
    case TRT_GFX_BACKEND_AUTO: return "auto";
    default: return "d3d11";
  }
}

const char* trt_dxil_sign_mode_name(int mode) {
  switch (mode) {
    case TRT_DXIL_SIGN_BYPASS_HASH: return "agility-1.615-bypass-hash";
    case TRT_DXIL_SIGN_EXPERIMENTAL: return "experimental-shader-models";
    case TRT_DXIL_SIGN_DXIL_DLL: return "dxil-dll";
    default: return "none";
  }
}

int trt_mesa_select_dxil_sign_mode(int has_agility_1615,
                                   int experimental_shader_models_ok,
                                   int has_dxil_dll) {
  if (has_agility_1615) return TRT_DXIL_SIGN_BYPASS_HASH;
  if (experimental_shader_models_ok) return TRT_DXIL_SIGN_EXPERIMENTAL;
  if (has_dxil_dll) return TRT_DXIL_SIGN_DXIL_DLL;
  return TRT_DXIL_SIGN_NONE;
}

void trt_mesa_set_settings_modes(int gl_mode, int vk_mode) {
  std::lock_guard<std::mutex> lk(g_mesa_mu);
  g_gl_settings_mode = gl_mode;
  g_vk_settings_mode = vk_mode;
}

int trt_mesa_gl_requested_mode(void) {
  std::lock_guard<std::mutex> lk(g_mesa_mu);
  return read_env_mode("TIRAMISU_GL_BACKEND", "TIRAMISU_GFX_BACKEND",
                       g_gl_settings_mode);
}

int trt_mesa_vk_requested_mode(void) {
  std::lock_guard<std::mutex> lk(g_mesa_mu);
  return read_env_mode("TIRAMISU_VK_BACKEND", "TIRAMISU_GFX_BACKEND",
                       g_vk_settings_mode);
}

void trt_mesa_register_gl_icd(const trt_mesa_gl_icd* icd) {
  std::lock_guard<std::mutex> lk(g_mesa_mu);
  if (icd) {
    g_gl_icd = *icd;
    g_gl_icd_registered = true;
  } else {
    memset(&g_gl_icd, 0, sizeof(g_gl_icd));
    g_gl_icd_registered = false;
  }
}

void trt_mesa_register_vk_icd(const trt_mesa_vk_icd* icd) {
  std::lock_guard<std::mutex> lk(g_mesa_mu);
  if (icd) {
    g_vk_icd = *icd;
    g_vk_icd_registered = true;
  } else {
    memset(&g_vk_icd, 0, sizeof(g_vk_icd));
    g_vk_icd_registered = false;
  }
}

int trt_mesa_gl_active(void) {
  std::lock_guard<std::mutex> lk(g_mesa_mu);
  return latch_gl_backend_locked() ? 1 : 0;
}

int trt_mesa_vk_active(void) {
  std::lock_guard<std::mutex> lk(g_mesa_mu);
  return latch_vk_backend_locked() ? 1 : 0;
}

int trt_mesa_get_gl_icd(trt_mesa_gl_icd* out) {
  std::lock_guard<std::mutex> lk(g_mesa_mu);
  if (!latch_gl_backend_locked()) return 0;
  if (!g_gl_icd_registered) return 0;
  if (out) *out = g_gl_icd;
  return 1;
}

int trt_mesa_get_vk_icd(trt_mesa_vk_icd* out) {
  std::lock_guard<std::mutex> lk(g_mesa_mu);
  if (!latch_vk_backend_locked()) return 0;
  if (!g_vk_icd_registered) return 0;
  if (out) *out = g_vk_icd;
  return 1;
}

void* trt_mesa_gl_resolve_export(const char* name) {
  if (!name || !name[0]) return nullptr;
  trt_mesa_gl_icd icd{};
  if (!trt_mesa_get_gl_icd(&icd)) return nullptr;
  if (icd.get_export) {
    if (void* p = icd.get_export(name, icd.user)) return p;
  }
  if (icd.get_proc_address) {
    return icd.get_proc_address(name, icd.user);
  }
  return nullptr;
}

void* trt_mesa_vk_resolve_export(const char* name) {
  if (!name || !name[0]) return nullptr;
  trt_mesa_vk_icd icd{};
  if (!trt_mesa_get_vk_icd(&icd)) return nullptr;
  if (icd.get_instance_proc_addr) {
    return icd.get_instance_proc_addr(nullptr, name, icd.user);
  }
  return nullptr;
}

int trt_mesa_is_wgl_wrapper_symbol(const char* name) {
  if (!name) return 0;
  return (strcmp(name, "wglCreateContext") == 0 ||
          strcmp(name, "wglCreateLayerContext") == 0 ||
          strcmp(name, "wglCreateContextAttribsARB") == 0 ||
          strcmp(name, "wglDeleteContext") == 0 ||
          strcmp(name, "wglMakeCurrent") == 0 ||
          strcmp(name, "wglSwapBuffers") == 0 ||
          strcmp(name, "wglSwapLayerBuffers") == 0 ||
          strcmp(name, "wglGetProcAddress") == 0)
             ? 1
             : 0;
}

int trt_mesa_is_vk_loader_symbol(const char* name) {
  if (!name) return 0;
  return (strcmp(name, "vkGetInstanceProcAddr") == 0 ||
          strcmp(name, "vkGetDeviceProcAddr") == 0)
             ? 1
             : 0;
}

const char* trt_mesa_gl_fallback_reason(void) {
  std::lock_guard<std::mutex> lk(g_mesa_mu);
  return g_gl_fallback_reason.c_str();
}

const char* trt_mesa_vk_fallback_reason(void) {
  std::lock_guard<std::mutex> lk(g_mesa_mu);
  return g_vk_fallback_reason.c_str();
}

int trt_mesa_budget_charge_gpu(u32 cls, u64 bytes) {
  if (bytes == 0) return 1;
  // trt_mem_budget_charge_gpu returns 0 on success, non-zero on refusal.
  // Mesa's tiramisu_mesa_budget_charge callback expects 1 on success, 0 on refusal.
  return trt_mem_budget_charge_gpu(cls, bytes) == 0 ? 1 : 0;
}

void trt_mesa_budget_discharge_gpu(u32 cls, u64 bytes) {
  if (bytes == 0) return;
  trt_mem_budget_discharge_gpu(cls, bytes);
}

void trt_mesa_reset_process_latch_for_test(void) {
  std::lock_guard<std::mutex> lk(g_mesa_mu);
  g_gl_latched = false;
  g_gl_latched_mesa = false;
  g_vk_latched = false;
  g_vk_latched_mesa = false;
  g_gl_fallback_reason.clear();
  g_vk_fallback_reason.clear();
}

}  // extern "C"
