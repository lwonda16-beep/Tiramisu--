# LWJGL 2 display & input on Tiramisu

Legacy Java titles that ship LWJGL 2 (Slay the Spire, Minecraft 1.12.2 and
earlier, and Project Zomboid builds that bundle a 2.x `lwjgl64.dll`) do not use
GLFW. `org.lwjgl.opengl.Display` creates its own Win32 window, picks a pixel
format through GDI, drives WGL directly and reads keyboard/mouse from the
window message queue plus `GetAsyncKeyState`/`GetKeyboardState`.

This note records the Win32/GDI/WGL calls those natives make, how each maps to
a Tiramisu bridge entry point, and which ones are synthesised rather than
backed by console hardware.

## Source of truth

Derived from upstream LWJGL 2 (BSD-3-Clause) `src/native/windows`:

- `display.c`, `org_lwjgl_opengl_Display.c`, `Window.h`, `display.h`
- `opengl/context.c`, `opengl/extgl_wgl.c`
- `org_lwjgl_opengl_WindowsKeyboard.c`, `org_lwjgl_input_Cursor.c`
- `windows_al.c`, `common/extal.c`

Only the API *shape* is used; no upstream code is vendored.

## Call map

| LWJGL 2 native | Win32/GDI/WGL call | Tiramisu entry point |
| --- | --- | --- |
| `getAvailableDisplayModes` | `EnumDisplaySettingsW` | `trt_EnumDisplaySettingsW` (user32_gap) |
| `switchDisplayMode` / `resetDisplayMode` | `ChangeDisplaySettingsW` | `trt_ChangeDisplaySettingsW` |
| `nCreateWindow` | `RegisterClass` (`RegisterClassW`), `CreateWindowExW`, `AdjustWindowRectEx` | `trt_RegisterClassW`, `trt_CreateWindowExW`, `trt_AdjustWindowRectEx` |
| `nUpdate` | `PeekMessageW`, `TranslateMessage`, `DispatchMessageW`, `GetMessageTime` | `trt_PeekMessageW`, `trt_TranslateMessage`, `trt_DispatchMessageW`, `trt_GetMessageTime` |
| window proc | `DefWindowProcW` | `trt_DefWindowProcW` |
| `getDC` / `nReleaseDC` | `GetDC`, `ReleaseDC` | `trt_GetDC`, `trt_ReleaseDC` |
| `nSetTitle` | `SetWindowTextW` | `trt_SetWindowTextW` |
| `nSetPosition` / `nSetWindowSize` | `SetWindowPos`, `AdjustWindowRectEx` | `trt_SetWindowPos`, `trt_AdjustWindowRectEx` |
| `nSetCursorPosition` | `SetCursorPos` | `trt_SetCursorPos` |
| `clipCursor` | `ClipCursor` | `trt_ClipCursor` |
| `getWindowRect` / `clientToScreen` | `GetWindowRect`, `ClientToScreen` | `trt_GetWindowRect`, `trt_ClientToScreen` |
| `getForegroundWindow` / `getDesktopWindow` | `GetForegroundWindow`, `GetDesktopWindow` | `trt_GetForegroundWindow`, `trt_GetDesktopWindow` |
| `setForegroundWindow` / `nShowWindow` | `SetForegroundWindow`, `ShowWindow`, `SetFocus` | `trt_SetForegroundWindow`, `trt_ShowWindow`, `trt_SetFocus` |
| `nSetWindowLongPtr` | `SetWindowLongPtrW`/`GetWindowLongPtrW`, `SetClassLongPtrW` | `trt_SetWindowLongPtrW`, `trt_GetWindowLongPtrW` |
| `nCreateCursor` / `doDestroyCursor` | `CreateDIBSection`, `CreateDIBitmap`, `CreateBitmap`, `CreateIconIndirect`, `DestroyCursor`, `DeleteObject` | `trt_CreateDIBSection`, `trt_CreateDIBitmap`, `trt_CreateBitmap`, `trt_CreateIconIndirect` |
| `applyPixelFormat` | `DescribePixelFormat`, `SetPixelFormat` | `trt_DescribePixelFormat`, `trt_SetPixelFormat` |
| `findPixelFormatFromBPP` | `ChoosePixelFormat`, `GetDeviceCaps` | `trt_ChoosePixelFormat`, `trt_GetDeviceCaps` |
| context | `wglCreateContext`, `wglMakeCurrent`, `wglDeleteContext`, `wglGetCurrentDC`, `wglGetCurrentContext` | `trt_wglCreateContext`, `trt_wglMakeCurrent`, `trt_wglDeleteContext`, `trt_wglGetCurrentDC`, `trt_wglGetCurrentContext` |
| pixel-format ARB | `wglChoosePixelFormatARB`, `wglGetPixelFormatAttribivARB`, `wglGetExtensionsStringEXT` | `trt_wglChoosePixelFormatARB`, `trt_wglGetPixelFormatAttribivARB`, `trt_wglGetExtensionsStringEXT` |
| present | `SwapBuffers` (gdi32) | `trt_SwapBuffers` → `trt_wgl_swap_buffers` |
| `WindowsKeyboard` | `GetKeyState`, `GetAsyncKeyState`, `MapVirtualKeyW`, `ToUnicode`, `ToAscii`, `GetKeyboardState` | `trt_GetKeyState`, `trt_GetAsyncKeyState`, `trt_MapVirtualKeyW`, `trt_ToUnicode`, `trt_ToAscii`, `trt_GetKeyboardState` |
| mouse hover | `TrackMouseEvent` | `trt_TrackMouseEvent` |
| capture | `SetCapture`, `ReleaseCapture`, `GetCapture` | `trt_SetCapture`, `trt_ReleaseCapture`, `trt_GetCapture` |
| cursor | `LoadCursorW`, `SetCursor`, `ShowCursor`, `GetSystemMetrics`, `GetDoubleClickTime`, `GetKeyNameTextW` | `trt_LoadCursorW`, `trt_SetCursor`, `trt_ShowCursor`, `trt_GetSystemMetrics`, `trt_GetDoubleClickTime`, `trt_GetKeyNameTextW` |

## Synthesised / limited paths

These return success without console hardware that can honour the request, so
the guest continues down its normal fullscreen path instead of aborting:

- `ChangeDisplaySettingsW` reports `DISP_CHANGE_SUCCESSFUL` while the mode
  stays the console's fixed output. `EnumDisplaySettingsW` advertises a single
  mode taken from `trt_display_size()`.
- `ChoosePixelFormat` always returns format 1; `DescribePixelFormat` describes
  one fixed 32-bpp / 24-depth / 8-stencil double-buffered format. The host GL
  backend renders through D3D11 and does not use real WGL formats.
- `wglChoosePixelFormatARB` returns format 1 for any attribute list.

Named failures (not fake success):

- `SetDeviceGammaRamp` returns `FALSE` — the console has no ramp to program.
  `GetDeviceGammaRamp` returns the identity ramp.

## OpenAL

LWJGL 2's `windows_al.c`/`extal.c` load `OpenAL32.dll` and bind every AL/ALC
entry point with `GetProcAddress`. Tiramisu's `bridge_openal.cpp` already
registers the core 1.0 surface under `openal32.dll`/`OpenAL32.dll`. The
`pb-openal-soft-efx-streaming` work (EFX/EFX-Reset + streaming pump) is the
follow-up for the extended SA/EFX surface; the display/input path in this note
is independent of it.

## Regression fixture

`src/guest/guest_opengl.c` (`guest_lwjgl2_main`) replays the sequence above
against a real PE64 guest. It is linked into `guest_opengl.exe` and asserted by
`tests/test_opengl.cpp`; the cursor/input surface is covered by
`tests/test_input.cpp`.
