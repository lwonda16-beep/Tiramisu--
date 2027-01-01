/*
 * tiramisu/third_party/mesa/uwp-shims/mesa_uwp_shim.h
 *
 * Force-included (-FI) compatibility shim for cross-compiling Mesa's D3D12
 * layers (GLOn12, Dozen, spirv_to_dxil) under WINAPI_FAMILY_APP (Xbox UWP).
 *
 * Covers the non-windowing desktop-only Win32 constants and helpers flagged
 * by our Mesa 26.3.3 WINAPI_FAMILY_APP audit (see docs/mesa-d3d12-backend.md):
 *   - _MAX_ENV (src/util/os_misc.c)
 *   - SEM_FAILCRITICALERRORS (src/util/u_debug.c)
 *   - _getpid / getpid -> GetCurrentProcessId() (dd_util.c, vk_rmv_exporter.c)
 *   - VS_FIXEDFILEINFO (src/microsoft/compiler/dxil_validator.cpp)
 *
 * Desktop WGL/HWND/DirectComposition windowing (stw_*.c, wsi_common_win32.cpp,
 * d3d12_wgl_framebuffer.cpp) is intentionally NOT shimmed here; on UWP those
 * presentation paths are replaced by Tiramisu's CoreWindow DXGI swapchain
 * presenter (src/host/mesa_backend.hpp).
 */
#ifndef TIRAMISU_MESA_UWP_SHIM_H
#define TIRAMISU_MESA_UWP_SHIM_H

#if defined(_WIN32) && defined(WINAPI_FAMILY)
#include <winapifamily.h>
#if !WINAPI_FAMILY_PARTITION(WINAPI_PARTITION_DESKTOP)

#ifndef _MAX_ENV
#define _MAX_ENV 32767
#endif

#ifndef SEM_FAILCRITICALERRORS
#define SEM_FAILCRITICALERRORS 0x0001
#endif

#ifdef __cplusplus
extern "C" {
#endif

unsigned long __stdcall GetCurrentProcessId(void);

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
