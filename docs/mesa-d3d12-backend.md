# Mesa D3D12 Graphics Backend (GLOn12 + Dozen + spirv_to_dxil)

## Verdict

**Feasible and high-leverage.** Mesa 26.3.3's Microsoft-contributed, MIT-licensed D3D12 layers (`d3d12` Gallium / GLOn12 for OpenGL 4.x/GLES, `dzn` / Dozen for Vulkan 1.2, and `spirv_to_dxil` / `nir_to_dxil`) cross-compile cleanly on Linux for x86_64 Windows using LLVM 19 (`clang-cl`, `lld-link`, `llvm-lib`, `llvm-rc`) and `xwin`. Under `WINAPI_FAMILY_APP` (Xbox Dev Mode UWP), **1,083 of 1,106** Mesa targets compile out of the box; only **23 files** hit desktop-only Win32 APIs, and 12 of those are the desktop WGL/HWND/DirectComposition windowing layer that Tiramisu replaces with its `CoreWindow` DXGI swapchain presenter.

> **Important caveat:** Nothing in this branch has been executed on an actual Xbox Series X|S console yet. The existing GL->D3D11 (`gl_backend.hpp`) and SPIR-V->HLSL->D3D11 (`vk_backend.hpp`) paths remain the **default and automatic fallback** until Mesa is console-verified.

## Upstream Component Status (Mesa 26.3.3)

| Component | API Coverage | Conformance & Maturity | Known Gaps |
|---|---|---|---|
| **GLOn12** (`d3d12` Gallium) | OpenGL 4.x (up to 4.6 on capable D3D12 hardware; 3.3+ baseline) + GLES 2.0/3.x | Ships in Microsoft Store's *OpenCL™, OpenGL®, and Vulkan® Compatibility Pack*; passes OpenGL CTS on D3D12. | Higher CPU overhead than native GL on draw-heavy titles; needs shader cache; relies on DXIL signing/bypass. |
| **Dozen** (`dzn` Vulkan) | Vulkan 1.2 (`DZN_API_VERSION = VK_MAKE_VERSION(1, 2, VK_HEADER_VERSION)`) | Experimental (`vulkan-drivers=microsoft-experimental`); used by WSLg and the Compatibility Pack. | Vulkan 1.3 promotion still pending upstream (dynamic rendering / newer extensions); intermittent WSI/sync edge cases on some titles. |
| **`spirv_to_dxil` / `nir_to_dxil`** | SPIR-V / NIR -> DXIL (SM 6.0+) | Mature; zero GDI/User32/Shell32/Version dependencies. | Requires DXIL validation/signing or hash bypass on D3D12 runtime. |

## DXIL Signing on Xbox Dev Mode / UWP

D3D12 historically checked a non-cryptographic validator hash embedded by Microsoft's closed-source `dxil.dll`. Tiramisu resolves DXIL signing in priority order (`trt_mesa_select_dxil_sign_mode` in `src/trt/mesa_backend.cpp`):

1. **`BYPASS_HASH` (preferred, Agility SDK >= 1.615-retail)**: After open-sourcing the DXIL validator hash algorithm (Jul 2024, *DirectX Developer Blog*), Microsoft shipped the official `BYPASS_HASH` sentinel in Agility SDK 1.615-retail (Jan 2025). Shaders carrying `BYPASS_HASH` pass directly through D3D12 without `dxil.dll`.
2. **`D3D12ExperimentalShaderModels` (Dev Mode fallback)**: `D3D12EnableExperimentalFeatures(1, &D3D12ExperimentalShaderModels, ...)` permits unsigned DXIL on Developer Mode devices (already wired in `src/host/swapchain.cpp`).
3. **`dxil.dll` (legacy fallback)**: If a user/package places `dxil.dll` beside the app, Mesa's `dxil_validator.cpp` uses `IDxcValidator`. `dxil.dll` is proprietary Microsoft software and is **not** vendored in Tiramisu.
4. **Automatic D3D11 fallback**: If none of the above is available (`TRT_DXIL_SIGN_NONE`), `trt_mesa_get_gl_icd` / `trt_mesa_get_vk_icd` return `0` and Tiramisu transparently runs `gl_backend.hpp` / `vk_backend.hpp`.

## Prototype Cross-Build Results (Linux -> x86_64 Windows)

Built via `third_party/mesa/build-mesa-d3d12.sh`:
- **Desktop Windows (`--target=win64`) — 100% GREEN:**
  - `opengl32.dll` (41 KB) + `libgallium_wgl.dll` (17 MB)
  - `vulkan_dzn.dll` (11 MB) + `dzn_icd.x86_64.json`
  - `spirv_to_dxil.dll` (9.3 MB) + `libspirv_to_dxil.a` (20 MB) + `spirv2dxil.exe` (9.3 MB)
  - `z-1.dll` (96 KB)
- **UWP (`-DWINAPI_FAMILY=WINAPI_FAMILY_APP`) — 1,083 / 1,106 targets compile; 23 files blocked:**
  - **WGL/GDI windowing (11 files)**: `src/gallium/frontends/wgl/{gldrv.h,stw_context.c,stw_device.c,stw_ext_pbuffer.c,stw_framebuffer.c,stw_pixelformat.c,stw_st.c,stw_tls.c}`, `src/gallium/winsys/d3d12/wgl/d3d12_wgl_framebuffer.cpp`, `src/gallium/winsys/sw/gdi/gdi_sw_winsys.c`, `src/gallium/targets/libgl-gdi/stw_wgl.c` — desktop APIs: `WindowFromDC`, `EnumDisplaySettings`, `DefWindowProc`, `LoadCursor`, `LoadIcon`, `GetClientRect`, `ClientToScreen`, `GetWindowRect`, `CallNextHookEx`, `SetWindowsHookEx`, `CreateToolhelp32Snapshot`, `Thread32First/Next`, `DescribePixelFormat`, `GetPixelFormat`, `GetDC`, `ReleaseDC`, `IDCompositionDevice`, `FillRect`, `GetStockObject`, `wglUseFontBitmapsW`.
  - **Vulkan WSI (1 file)**: `src/vulkan/wsi/wsi_common_win32.cpp` — `IDCompositionDevice/Target/Visual`, `CreateCompatibleDC`.
  - **D3D12 / Dozen / DXIL path & version helpers (3 files)**: `d3d12_screen.cpp` (`SHGetKnownFolderPath` / `FOLDERID_ProgramFiles`, `WindowFromDC`), `dzn_device.c` (`SHGetFolderPathA(CSIDL_PROFILE)`), `dxil_validator.cpp` (`VS_FIXEDFILEINFO`).
  - **Utility / CRT (8 files)**: `src/util/os_misc.c` (`_MAX_ENV`), `src/util/u_debug.c` (`SEM_FAILCRITICALERRORS`), `src/util/u_debug_symbol.c` (`dbghelp.h` `SYMBOL_INFO`), `dd_util.c` (`_getpid`), `vk_rmv_exporter.c` (`getpid`), `getopt_long.c` (`getenv`), plus UCRT `cstdlib` (`getenv`/`system` under `WINAPI_FAMILY_APP`).

## Architecture & Runtime Toggle

- **Settings (`LocalState\settings.ini`)**: `gl_backend=d3d11|mesa|auto` and `vk_backend=d3d11|mesa|auto` (default `d3d11`).
- **Env overrides**: `TIRAMISU_GL_BACKEND`, `TIRAMISU_VK_BACKEND`, or `TIRAMISU_MESA_D3D12=1`.
- **Dispatch**: `src/trt/bridge_opengl32.cpp` (WGL entry points) and `src/trt/bridge_vulkan.cpp` (`vkGetInstanceProcAddr` / `vkGetDeviceProcAddr`) query `trt_mesa_get_gl_icd` / `trt_mesa_get_vk_icd`. When inactive, the existing D3D11 bridges run unchanged.
- **Host loader & swapchain**: `src/host/mesa_backend.hpp` loads packaged DLLs with `LoadPackagedLibrary` (verified `WINAPI_FAMILY_APP` `/W4 /WX` clean), probes DXIL signing, sets `GALLIUM_DRIVER=d3d12` and `MESA_SHADER_CACHE_DIR=<LocalState>\cache\shaders\mesa`, and binds to `src/host/swapchain.cpp`.
- **5120 MB memory budget**: `trt_mesa_budget_charge_gpu` / `trt_mesa_budget_discharge_gpu` charge Mesa GPU allocations into `bridge_membudget.cpp`'s unified GPU subclass ledger.

## Licensing

| Component | License | Notes |
|---|---|---|
| Mesa 26.3.3 (`d3d12`, `dzn`, `spirv_to_dxil`, `nir`) | MIT | Compatible with Tiramisu (MIT) |
| DirectX-Headers 1.619.1 | MIT | Auto-fetched by Meson wrap |
| zlib 1.3.1 | Zlib | Auto-fetched by Meson wrap |
| SPIRV-Tools (optional) | Apache-2.0 | Compatible with MIT |
| `dxil.dll` (optional, not vendored) | Microsoft proprietary | Avoided via Agility SDK `BYPASS_HASH` or Dev Mode `D3D12ExperimentalShaderModels` |

## Remaining Work Items (Fleet-Ready)

1. **UWP CoreWindow WGL framebuffer**: Adapt Mesa's `src/gallium/winsys/d3d12/wgl/d3d12_wgl_framebuffer_xbox.cpp` to present directly onto Tiramisu's `IDXGISwapChain1` (`CoreWindow`) without `IDCompositionDevice` or HWND hooks, and compile `libgallium_wgl.dll` cleanly under `WINAPI_FAMILY_APP`.
2. **UWP Vulkan WSI**: Add a minimal `CoreWindow`/`IDXGISwapChain1` WSI backend for `vulkan_dzn.dll` replacing `wsi_common_win32.cpp`'s GDI/DirectComposition path.
3. **Mesa UWP patchset**: Patch the 3 small path/version helpers (`d3d12_screen.cpp`, `dzn_device.c`, `dxil_validator.cpp`) and `src/util/u_debug_symbol.c` to guard desktop-only calls behind `WINAPI_FAMILY_PARTITION(WINAPI_PARTITION_DESKTOP)` and emit `BYPASS_HASH` in `dxil_container.c`.
4. **D3D12 device/queue sharing & memory hooks**: Pass Tiramisu's `g_d3d12_device` into Mesa's `d3d12_screen` / `dzn_device` and hook `CreateCommittedResource` into `trt_mesa_budget_charge_gpu`.
5. **MSIX packaging + real Xbox Series X|S console verification**: Package UWP-built Mesa DLLs (and Agility SDK >= 1.615 if available) in `tools/build-host.sh`, test Geometry Dash (OpenGL) and a Vulkan title on console, and verify `swapchain_restore_d3d11()` on guest exit.

## UWP (`WINAPI_FAMILY_APP`) Port & PE Audit

Mesa 26.3.3 builds cleanly under `-DWINAPI_FAMILY=WINAPI_FAMILY_APP` using `third_party/mesa/build-mesa-d3d12.sh --target=uwp` together with `third_party/mesa/patches/0001-tiramisu-uwp-d3d12-glon12-dozen.patch` and `third_party/mesa/uwp-shims/mesa_uwp_shim.h`.

All five x86_64 UWP PE DLLs link cleanly and pass `llvm-objdump -p` import auditing with **zero** desktop-only imports (no `GDI32.dll`, `USER32.dll`, `SHELL32.dll`, `VERSION.dll`, `ADVAPI32.dll`, or `dbghelp.dll`):

- `opengl32.dll` (WGL/GL frontend)
- `libgallium_wgl.dll` (Gallium D3D12 / GLOn12; exports `tiramisu_mesa_set_external_d3d12` and `tiramisu_mesa_set_budget_callbacks`)
- `vulkan_dzn.dll` (Vulkan 1.2 Dozen ICD; exports `tiramisu_mesa_set_external_d3d12` and `tiramisu_mesa_set_budget_callbacks`)
- `spirv_to_dxil.dll` (SPIR-V -> DXIL compiler)
- `z-1.dll` (zlib)

## Process-Wide Backend Latch & Capability Gating

- **Single backend per process (no split dispatch):** `src/trt/mesa_backend.cpp` latches the OpenGL and Vulkan backend choice once on first use. When Mesa is latched, `resolve_module_export` (`src/trt/module_table.cpp`), `trt_gl_find_proc` / `wglGetProcAddress` (`src/trt/bridge_opengl32.cpp`), and `trt_vkCreateInstance` / `trt_vkGetInstanceProcAddr` / `trt_vkGetDeviceProcAddr` (`src/trt/bridge_vulkan.cpp`) route every export (`glClear`, `glDrawArrays`, `vkCreateInstance`, etc.) exclusively to the Mesa ICD with zero fallback to the D3D11 bridges.
- **UWP WGL loading gate:** `src/host/mesa_backend.hpp` gates loading `mesa_opengl32.dll` / `libgallium_wgl.dll` on UWP behind `TIRAMISU_MESA_UWP_WGL_READY` (defaults to `0` on UWP until packaged) plus a runtime capability check confirming `tiramisu_mesa_set_external_d3d12` and `tiramisu_mesa_set_budget_callbacks` are exported.
- **Offline verification:** `tests/test_mesa_backend.cpp` links against `tests/out/libtrt.a` in `tools/build-test.sh` (test #79). Real Xbox Dev Mode on-console validation remains pending until deployed to hardware.
