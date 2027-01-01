# Mesa D3D12 Backend (GLOn12 + Dozen + spirv_to_dxil)

Pinned upstream release: **Mesa 26.3.3** (`tag: mesa-26.3.3`, commit `fdf425f`, MIT License).

## What this builds

`build-mesa-d3d12.sh` cross-compiles Mesa's Microsoft-contributed D3D12 mapping layers on Linux for x86_64 Windows using LLVM 19 (`clang-cl`, `lld-link`, `llvm-lib`, `llvm-rc`) and the `xwin`-splatted Windows SDK/CRT (`~/.cache/uwp-crossbuild/xwin`):

- **GLOn12 (`d3d12` Gallium driver)**: `opengl32.dll` + `libgallium_wgl.dll` (Desktop OpenGL 4.x / GLES 2+ on D3D12).
- **Dozen (`dzn` Vulkan driver)**: `vulkan_dzn.dll` + `dzn_icd.x86_64.json` (Vulkan 1.2 on D3D12).
- **SPIR-V -> DXIL compiler**: `spirv_to_dxil.dll`, `libspirv_to_dxil.a`, `spirv2dxil.exe`.
- **Subprojects**: `DirectX-Headers` 1.619.1 (MIT), `zlib` 1.3.1 (Zlib).

## Build targets

```bash
# Desktop Windows x86_64 cross-build (verified green on Linux)
third_party/mesa/build-mesa-d3d12.sh --target=win64

# UWP (WINAPI_FAMILY_APP) diagnostic/experimental build
third_party/mesa/build-mesa-d3d12.sh --target=uwp
```

Cached artifacts are placed in `third_party/mesa/out/<target>/`.

## DXIL signing strategy (Xbox Dev Mode / UWP)

Mesa's `nir_to_dxil` / `spirv_to_dxil` emits DXIL containers that D3D12 ordinarily expects to carry a validator hash. Tiramisu supports three signing paths (resolved at runtime in `src/trt/mesa_backend.cpp`):

1. **`BYPASS_HASH` (preferred, Agility SDK >= 1.615-retail)**: Microsoft officially added a sentinel `BYPASS_HASH` value in Agility SDK 1.615-retail (Jan 2025) after open-sourcing the validator hash algorithm (Jul 2024). No proprietary `dxil.dll` redistribution required.
2. **`D3D12ExperimentalShaderModels` (Dev Mode fallback)**: `D3D12EnableExperimentalFeatures(1, &D3D12ExperimentalShaderModels, ...)` allows unsigned DXIL on Developer Mode systems (already hooked in `src/host/swapchain.cpp`).
3. **`dxil.dll` (legacy fallback)**: If a user/package supplies `dxil.dll` alongside the app, Mesa's `dxil_validator.cpp` uses `IDxcValidator`. `dxil.dll` is proprietary Microsoft software and is **not** vendored in Tiramisu.

If none of these signing paths succeeds on the host, Tiramisu automatically falls back to its built-in D3D11 backends (`gl_backend.hpp` / `vk_backend.hpp`).

## UWP (`WINAPI_FAMILY_APP`) status

Under `-DWINAPI_FAMILY=WINAPI_FAMILY_APP`, 1,083 of 1,106 Mesa 26.3.3 targets compile cleanly; only 23 files fail:
- 11 files in WGL/GDI windowing (`src/gallium/frontends/wgl/`, `src/gallium/winsys/d3d12/wgl/`, `src/gallium/targets/libgl-gdi/`) — replaced on UWP by Tiramisu's `CoreWindow` DXGI swapchain presenter (modeled on Mesa's `d3d12_wgl_framebuffer_xbox.cpp`).
- 1 file in Vulkan WSI (`src/vulkan/wsi/wsi_common_win32.cpp`) — replaced by `CoreWindow` swapchain presentation.
- 11 small utility/path files (`d3d12_screen.cpp`, `dzn_device.c`, `dxil_validator.cpp`, `src/util/{os_misc,u_debug,u_debug_symbol}.c`, `dd_util.c`, `vk_rmv_exporter.c`, `getopt_long.c`) — addressed by `uwp-shims/mesa_uwp_shim.h`.

See `docs/mesa-d3d12-backend.md` for the full blocker matrix and integration plan.
