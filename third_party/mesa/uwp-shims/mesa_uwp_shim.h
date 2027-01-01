/*
 * tiramisu/third_party/mesa/uwp-shims/mesa_uwp_shim.h
 *
 * Force-included (-FI) compatibility shim for cross-compiling Mesa's D3D12
 * layers (GLOn12, Dozen, spirv_to_dxil) under WINAPI_FAMILY_APP (Xbox UWP).
 */
#ifndef TIRAMISU_MESA_UWP_SHIM_H
#define TIRAMISU_MESA_UWP_SHIM_H

#if !defined(__ASSEMBLER__) && defined(_WIN32) && defined(WINAPI_FAMILY)
#include <winapifamily.h>
#if !WINAPI_FAMILY_PARTITION(WINAPI_PARTITION_DESKTOP)

#ifndef _MAX_ENV
#define _MAX_ENV 32767
#endif

#ifndef SEM_FAILCRITICALERRORS
#define SEM_FAILCRITICALERRORS 0x0001
#endif

/* Include stdlib.h first, then provide UWP-safe getenv/system so MSVC <cstdlib>
 * (using _CSTD getenv; using _CSTD system;) compiles cleanly under WINAPI_FAMILY_APP. */
#include <stdlib.h>

#ifdef __cplusplus
extern "C" {
#endif

unsigned long __stdcall GetCurrentProcessId(void);
unsigned long __stdcall GetEnvironmentVariableA(const char* name, char* buf, unsigned long size);

static inline char* tiramisu_uwp_getenv(const char* name) {
#if defined(__cplusplus)
  static thread_local char buf[4096];
#else
  static __declspec(thread) char buf[4096];
#endif
  if (!name) return (char*)0;
  unsigned long n = GetEnvironmentVariableA(name, buf, (unsigned long)sizeof(buf));
  return (n > 0 && n < (unsigned long)sizeof(buf)) ? buf : (char*)0;
}

static inline int tiramisu_uwp_system(const char* cmd) {
  (void)cmd;
  return -1;
}

/* Declare in global namespace for <cstdlib> */
static inline char* getenv(const char* name) { return tiramisu_uwp_getenv(name); }
static inline int system(const char* cmd) { return tiramisu_uwp_system(cmd); }

static inline int tiramisu_uwp_getpid(void) {
  return (int)GetCurrentProcessId();
}

#ifndef _getpid
#define _getpid tiramisu_uwp_getpid
#endif
#ifndef getpid
#define getpid tiramisu_uwp_getpid
#endif

#ifdef __cplusplus
}
#endif

#endif /* !WINAPI_PARTITION_DESKTOP */
#endif /* _WIN32 && WINAPI_FAMILY */

#endif /* TIRAMISU_MESA_UWP_SHIM_H */
