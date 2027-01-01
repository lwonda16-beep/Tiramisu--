// tiramisu/tests/engine_replay/guest_replay_godot3.c
// Synthetic engine replay harness: Godot 3 GLES3 (WGL/OpenGL 3.3 Core).
//
// Sources:
// - Godot 3.x platform/windows/context_gl_windows.cpp
// - Godot 3.x drivers/gles3/rasterizer_storage_gles3.cpp
// - GitHub issue #31 (glTexImage3D missing from opengl32 bridge -> NULL jump)
#include "replay_common.h"

int _fltused = 1;

__attribute__((dllimport)) void* GSTD GetModuleHandleW(const u16* name);
__attribute__((dllimport)) u16 GSTD RegisterClassExW(const void* wc);
__attribute__((dllimport)) void* GSTD CreateWindowExW(
    u32 ex, const u16* cls, const u16* title, u32 style,
    i32 x, i32 y, i32 w, i32 h, void* parent, void* menu, void* inst, void* lp);
__attribute__((dllimport)) int GSTD DestroyWindow(void* hwnd);
__attribute__((dllimport)) i64 GSTD DefWindowProcW(void* hwnd, u32 msg, u64 wp, i64 lp);
__attribute__((dllimport)) void* GSTD GetDC(void* hwnd);
__attribute__((dllimport)) int GSTD ReleaseDC(void* hwnd, void* hdc);
__attribute__((dllimport)) i32 GSTD ChoosePixelFormat(void* hdc, const void* pfd);
__attribute__((dllimport)) int GSTD SetPixelFormat(void* hdc, i32 fmt, const void* pfd);

__attribute__((dllimport)) void* GSTD wglCreateContext(void* hdc);
__attribute__((dllimport)) int GSTD wglMakeCurrent(void* hdc, void* hglrc);
__attribute__((dllimport)) int GSTD wglDeleteContext(void* hglrc);
__attribute__((dllimport)) void* GSTD wglGetProcAddress(const char* name);
__attribute__((dllimport)) const u8* GSTD glGetString(u32 name);
__attribute__((dllimport)) void GSTD glViewport(i32 x, i32 y, i32 w, i32 h);
__attribute__((dllimport)) void GSTD glClearColor(float r, float g, float b, float a);
__attribute__((dllimport)) void GSTD glClear(u32 mask);
__attribute__((dllimport)) void GSTD glGenTextures(i32 n, u32* tex);
__attribute__((dllimport)) void GSTD glBindTexture(u32 target, u32 tex);
__attribute__((dllimport)) void GSTD glTexImage2D(u32 target, i32 level, i32 internal, i32 w, i32 h, i32 border, u32 fmt, u32 type, const void* data);
__attribute__((dllimport)) u32 GSTD glGetError(void);

static void zfill(void* p, u32 n) {
  volatile u8* b = (volatile u8*)p;
  for (u32 i = 0; i < n; ++i) b[i] = 0;
}

static i64 GSTD godot3_wndproc(void* h, u32 m, u64 w, i64 l) {
  return DefWindowProcW(h, m, w, l);
}

u32 GSTD guest_main(u64 a, u64 b, u64 c) {
  (void)a; (void)b; (void)c;
  replay_begin("godot3_gles3");

  // 1. Window + PixelFormat
  static const u16 cls[] = {'G','o','d','o','t','3','R','e','p','l','a','y',0};
  u8 wc[80];
  zfill(wc, sizeof(wc));
  *(u32*)(wc + 0) = 80;
  *(void**)(wc + 8) = (void*)&godot3_wndproc;
  *(void**)(wc + 24) = GetModuleHandleW(0);
  *(const u16**)(wc + 64) = cls;
  RegisterClassExW(wc);
  void* hwnd = CreateWindowExW(0, cls, cls, 0x10CF0000u, 0, 0, 1280, 720, 0, 0, GetModuleHandleW(0), 0);
  void* hdc = hwnd ? GetDC(hwnd) : 0;
  u8 pfd[40];
  zfill(pfd, sizeof(pfd));
  *(u16*)(pfd + 0) = 40;
  *(u16*)(pfd + 2) = 1;
  *(u32*)(pfd + 4) = 0x25u; // PFD_DRAW_TO_WINDOW|PFD_SUPPORT_OPENGL|PFD_DOUBLEBUFFER
  i32 pf = hdc ? ChoosePixelFormat(hdc, pfd) : 0;
  int spf = (hdc && pf) ? SetPixelFormat(hdc, pf, pfd) : 0;
  if (hwnd && hdc && pf && spf) {
    replay_pass("wgl_window_pixelformat", "CreateWindowExW -> ChoosePixelFormat -> SetPixelFormat");
  } else {
    replay_fail_code("wgl_window_pixelformat", "Window/DC/PixelFormat setup failed", (u32)pf);
  }

  // 2. WGL context + wglCreateContextAttribsARB lookup
  void* hrc = hdc ? wglCreateContext(hdc) : 0;
  int mc = (hdc && hrc) ? wglMakeCurrent(hdc, hrc) : 0;
  void* cca = wglGetProcAddress("wglCreateContextAttribsARB");
  if (hrc && mc && cca) {
    replay_pass("wgl_context_attribs", "wglCreateContext + wglMakeCurrent + wglCreateContextAttribsARB");
  } else {
    replay_fail("wgl_context_attribs", "WGL context or wglCreateContextAttribsARB failed");
  }

  // 3. GL strings
  const u8* ver = glGetString(0x1F02u /*GL_VERSION*/);
  const u8* vend = glGetString(0x1F00u /*GL_VENDOR*/);
  const u8* rend = glGetString(0x1F01u /*GL_RENDERER*/);
  if (ver && vend && rend && ver[0]) {
    replay_pass("gl_strings", "GL_VERSION / GL_VENDOR / GL_RENDERER non-empty");
  } else {
    replay_fail("gl_strings", "glGetString returned NULL/empty");
  }

  // 4. Core 2D texture + clear
  glViewport(0, 0, 1280, 720);
  glClearColor(0.2f, 0.3f, 0.4f, 1.0f);
  glClear(0x4000u /*GL_COLOR_BUFFER_BIT*/);
  u32 tex = 0;
  glGenTextures(1, &tex);
  glBindTexture(0x0DE1u /*GL_TEXTURE_2D*/, tex);
  u8 px[16];
  zfill(px, sizeof(px));
  glTexImage2D(0x0DE1u, 0, 0x1908u /*GL_RGBA*/, 2, 2, 0, 0x1908u, 0x1401u /*GL_UNSIGNED_BYTE*/, px);
  u32 err = glGetError();
  if (tex != 0 && err == 0) {
    replay_pass("gl_tex2d_clear", "glGenTextures + glTexImage2D + glClear");
  } else {
    replay_fail_code("gl_tex2d_clear", "glTexImage2D or glGetError failed", err);
  }

  // 5. Godot 3 GLES3 glTexImage3D (GitHub issue #31 — Brotato NULL jump)
  typedef void (GSTD* tex3d_fn)(u32, i32, i32, i32, i32, i32, i32, u32, u32, const void*);
  tex3d_fn p_tex3d = (tex3d_fn)wglGetProcAddress("glTexImage3D");
  if (p_tex3d) {
    u8 vox[32];
    zfill(vox, sizeof(vox));
    p_tex3d(0x806Fu /*GL_TEXTURE_3D*/, 0, 0x1908u, 2, 2, 2, 0, 0x1908u, 0x1401u, vox);
    u32 e3 = glGetError();
    if (e3 == 0) replay_pass("gl_teximage3d", "glTexImage3D resolved and succeeded");
    else replay_fail_code("gl_teximage3d", "glTexImage3D set GL error", e3);
  } else {
    replay_xfail("gl_teximage3d", "issue-#31", "wglGetProcAddress(glTexImage3D) returned NULL");
  }

  // 6. OpenGL 3.3 Core MSAA & 3D storage probes
  void* p_msaa = wglGetProcAddress("glTexImage2DMultisample");
  void* p_stor3d = wglGetProcAddress("glTexStorage3D");
  if (p_msaa && p_stor3d) {
    replay_pass("gl33_core_msaa_storage3d", "glTexImage2DMultisample + glTexStorage3D resolved");
  } else {
    replay_xfail("gl33_core_msaa_storage3d", "gl33-core-gap",
                 "glTexImage2DMultisample or glTexStorage3D missing from opengl32 bridge");
  }

  if (hrc) { wglMakeCurrent(0, 0); wglDeleteContext(hrc); }
  if (hwnd && hdc) ReleaseDC(hwnd, hdc);
  if (hwnd) DestroyWindow(hwnd);
  return replay_end();
}
