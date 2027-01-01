// tiramisu/src/trt/mesa_backend.cpp
// Selectable Mesa D3D12 backend policy, ICD registry, DXIL signing resolver,
// memory-budget hooks, and automatic fallback to D3D11.
#include "mesa_backend.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <mutex>

// Weak-linked host settings getters (implemented in src/host/settings.cpp;
// null in offline tests that do not link settings.cpp).
extern "C" int trt_settings_gl_backend_mode(void) __attribute__((weak));
extern "C" int trt_settings_vk_backend_mode(void) __attribute__((weak));
extern "C" int trt_settings_shader_cache_int(void) __attribute__((weak));
extern "C" const char* trt_settings_shader_cache_dir(void) __attribute__((weak));

namespace {

std::mutex g_mesa_mu;
trt_mesa_gl_icd g_gl_icd{};
bool g_gl_icd_set = false;
trt_mesa_vk_icd g_vk_icd{};
bool g_vk_icd_set = false;

char g_gl_fallback_reason[128] = "";
char g_vk_fallback_reason[128] = "";

bool ieq(const char* a, const char* b) {
  if (!a || !b) return false;
  while (*a && *b) {
    if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return false;
    ++a;
    ++b;
  }
  return *a == 0 && *b == 0;
}

int env_backend_override(const char* specific_var) {
  const char* v = getenv(specific_var);
  if (v && *v) return trt_gfx_backend_parse(v);
  const char* global = getenv("TIRAMISU_MESA_D3D12");
  if (global && *global) {
    if (strcmp(global, "1") == 0 || ieq(global, "true") || ieq(global, "mesa"))
      return TRT_GFX_BACKEND_MESA_D3D12;
    if (ieq(global, "auto")) return TRT_GFX_BACKEND_AUTO;
    if (strcmp(global, "0") == 0 || ieq(global, "false") || ieq(global, "d3d11"))
      return TRT_GFX_BACKEND_D3D11;
  }
  return -1;
}

void set_reason(char dst[128], const char* msg) {
  snprintf(dst, 128, "%s", msg ? msg : "");
}

}  // namespace

extern "C" {

int trt_gfx_backend_parse(const char* name) {
  if (!name || !*name) return TRT_GFX_BACKEND_D3D11;
  if (ieq(name, "mesa") || ieq(name, "mesa-d3d12") || ieq(name, "d3d12") ||
      ieq(name, "glon12") || ieq(name, "dozen") || ieq(name, "dzn")) {
    return TRT_GFX_BACKEND_MESA_D3D12;
  }
  if (ieq(name, "auto")) return TRT_GFX_BACKEND_AUTO;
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
    case TRT_DXIL_SIGN_BYPASS_HASH: return "bypass_hash";
    case TRT_DXIL_SIGN_EXPERIMENTAL: return "experimental_shader_models";
    case TRT_DXIL_SIGN_DXIL_DLL: return "dxil_dll";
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

int trt_mesa_gl_requested_mode(void) {
  const int env = env_backend_override("TIRAMISU_GL_BACKEND");
  if (env >= 0) return env;
  if (trt_settings_gl_backend_mode) return trt_settings_gl_backend_mode();
  return TRT_GFX_BACKEND_D3D11;
}

int trt_mesa_vk_requested_mode(void) {
  const int env = env_backend_override("TIRAMISU_VK_BACKEND");
  if (env >= 0) return env;
  if (trt_settings_vk_backend_mode) return trt_settings_vk_backend_mode();
  return TRT_GFX_BACKEND_D3D11;
}

void trt_mesa_register_gl_icd(const trt_mesa_gl_icd* icd) {
  std::lock_guard<std::mutex> lk(g_mesa_mu);
  if (icd) {
    g_gl_icd = *icd;
    g_gl_icd_set = true;
    set_reason(g_gl_fallback_reason, "");
  } else {
    g_gl_icd = {};
    g_gl_icd_set = false;
  }
}

void trt_mesa_register_vk_icd(const trt_mesa_vk_icd* icd) {
  std::lock_guard<std::mutex> lk(g_mesa_mu);
  if (icd) {
    g_vk_icd = *icd;
    g_vk_icd_set = true;
    set_reason(g_vk_fallback_reason, "");
  } else {
    g_vk_icd = {};
    g_vk_icd_set = false;
  }
}

int trt_mesa_get_gl_icd(trt_mesa_gl_icd* out) {
  const int mode = trt_mesa_gl_requested_mode();
  std::lock_guard<std::mutex> lk(g_mesa_mu);
  if (mode == TRT_GFX_BACKEND_D3D11) {
    set_reason(g_gl_fallback_reason, "");
    return 0;
  }
  if (!g_gl_icd_set || !g_gl_icd.create_context || !g_gl_icd.swap_buffers) {
    set_reason(g_gl_fallback_reason, "mesa GLOn12 ICD not registered; falling back to D3D11");
    return 0;
  }
  if (g_gl_icd.dxil_sign_mode == TRT_DXIL_SIGN_NONE) {
    set_reason(g_gl_fallback_reason, "DXIL signing unavailable (no BYPASS_HASH/experimental/dxil.dll); falling back to D3D11");
    return 0;
  }
  set_reason(g_gl_fallback_reason, "");
  if (out) *out = g_gl_icd;
  return 1;
}

int trt_mesa_get_vk_icd(trt_mesa_vk_icd* out) {
  const int mode = trt_mesa_vk_requested_mode();
  std::lock_guard<std::mutex> lk(g_mesa_mu);
  if (mode == TRT_GFX_BACKEND_D3D11) {
    set_reason(g_vk_fallback_reason, "");
    return 0;
  }
  if (!g_vk_icd_set || !g_vk_icd.get_instance_proc_addr) {
    set_reason(g_vk_fallback_reason, "mesa Dozen ICD not registered; falling back to D3D11");
    return 0;
  }
  if (g_vk_icd.dxil_sign_mode == TRT_DXIL_SIGN_NONE) {
    set_reason(g_vk_fallback_reason, "DXIL signing unavailable (no BYPASS_HASH/experimental/dxil.dll); falling back to D3D11");
    return 0;
  }
  set_reason(g_vk_fallback_reason, "");
  if (out) *out = g_vk_icd;
  return 1;
}

int trt_mesa_gl_active(void) {
  return trt_mesa_get_gl_icd(nullptr);
}

int trt_mesa_vk_active(void) {
  return trt_mesa_get_vk_icd(nullptr);
}

const char* trt_mesa_gl_fallback_reason(void) {
  std::lock_guard<std::mutex> lk(g_mesa_mu);
  return g_gl_fallback_reason;
}

const char* trt_mesa_vk_fallback_reason(void) {
  std::lock_guard<std::mutex> lk(g_mesa_mu);
  return g_vk_fallback_reason;
}

int trt_mesa_budget_charge_gpu(u32 cls, u64 bytes) {
  return trt_mem_budget_charge_gpu(cls, bytes);
}

void trt_mesa_budget_discharge_gpu(u32 cls, u64 bytes) {
  trt_mem_budget_discharge_gpu(cls, bytes);
}

size_t trt_mesa_shader_cache_dir(char* out, size_t cap) {
  if (!out || cap == 0) return 0;
  out[0] = 0;
  const char* env_dir = getenv("TIRAMISU_MESA_SHADER_CACHE");
  if (env_dir && *env_dir) {
    int n = snprintf(out, cap, "%s", env_dir);
    return (n > 0 && (size_t)n < cap) ? (size_t)n : 0;
  }
  if (trt_settings_shader_cache_int && trt_settings_shader_cache_int() == 0)
    return 0;
  if (!trt_settings_shader_cache_dir) return 0;
  const char* base = trt_settings_shader_cache_dir();
  if (!base || !*base) return 0;
  const char sep = strchr(base, '\\') ? '\\' : '/';
  int n = snprintf(out, cap, "%s%cmesa", base, sep);
  return (n > 0 && (size_t)n < cap) ? (size_t)n : 0;
}

}  // extern "C"
