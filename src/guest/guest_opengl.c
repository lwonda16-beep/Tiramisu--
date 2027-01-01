// tiramisu/src/guest/guest_opengl.c
// PE64 guest exercising OpenGL 1.x fixed-function, GLSL 330 core VBO/VAO/shaders,
// WGL extension lookup, and gdi32!SwapBuffers over Tiramisu's opengl32 bridge.
typedef unsigned int u32;
typedef int i32;
typedef unsigned short u16;
typedef short i16;
typedef unsigned char u8;
typedef unsigned long long u64;
typedef long long i64;

#ifdef _WIN32
#define GSTD __stdcall
#else
#define GSTD
#endif

int _fltused = 1;

__attribute__((dllimport)) void* GSTD wglCreateContext(void* hdc);
__attribute__((dllimport)) int GSTD wglDeleteContext(void* hglrc);
__attribute__((dllimport)) int GSTD wglMakeCurrent(void* hdc, void* hglrc);
__attribute__((dllimport)) void* GSTD wglGetCurrentContext(void);
__attribute__((dllimport)) void* GSTD wglGetProcAddress(const char* name);
__attribute__((dllimport)) void GSTD glClearColor(float r, float g, float b, float a);
__attribute__((dllimport)) void GSTD glClear(u32 mask);
__attribute__((dllimport)) void GSTD glViewport(int x, int y, int w, int h);
__attribute__((dllimport)) void GSTD glMatrixMode(u32 mode);
__attribute__((dllimport)) void GSTD glLoadIdentity(void);
__attribute__((dllimport)) void GSTD glOrtho(double l, double r, double b, double t, double n, double f);
__attribute__((dllimport)) void GSTD glBegin(u32 mode);
__attribute__((dllimport)) void GSTD glEnd(void);
__attribute__((dllimport)) void GSTD glVertex2f(float x, float y);
__attribute__((dllimport)) void GSTD glColor4f(float r, float g, float b, float a);
__attribute__((dllimport)) void GSTD glTexCoord2f(float s, float t);
__attribute__((dllimport)) void GSTD glGenTextures(int n, u32* textures);
__attribute__((dllimport)) void GSTD glBindTexture(u32 target, u32 tex);
__attribute__((dllimport)) void GSTD glTexImage2D(u32 target, int lvl, int intfmt, int w, int h, int b, u32 fmt, u32 type, const void* px);
__attribute__((dllimport)) void GSTD glDrawArrays(u32 mode, int first, int count);
__attribute__((dllimport)) u32 GSTD glGetError(void);
__attribute__((dllimport)) const u8* GSTD glGetString(u32 name);
__attribute__((dllimport)) int GSTD SwapBuffers(void* hdc);
__attribute__((dllimport)) void* GSTD wglGetCurrentDC(void);
__attribute__((dllimport)) const u8* GSTD wglGetExtensionsStringEXT(void);

// ---- LWJGL 2 display/input surface (user32 + gdi32) ----------------------
// Mirrors the Win32/GDI calls LWJGL 2's src/native/windows display.c and
// org_lwjgl_opengl_Display.c make to register a window class, create a
// window, pick a pixel format and pump its message loop.
__attribute__((dllimport)) u16 GSTD RegisterClassW(const void* wc);
__attribute__((dllimport)) void* GSTD CreateWindowExW(u32 ex, const u16* cls,
                                                      const u16* title, u32 style,
                                                      int x, int y, int w, int h,
                                                      void* parent, void* menu,
                                                      void* inst, void* param);
__attribute__((dllimport)) int GSTD DestroyWindow(void* hwnd);
__attribute__((dllimport)) int GSTD UnregisterClassW(const u16* cls, void* inst);
__attribute__((dllimport)) void* GSTD GetDC(void* hwnd);
__attribute__((dllimport)) int GSTD ReleaseDC(void* hwnd, void* hdc);
__attribute__((dllimport)) int GSTD ShowWindow(void* hwnd, int cmd);
__attribute__((dllimport)) int GSTD SetForegroundWindow(void* hwnd);
__attribute__((dllimport)) void* GSTD SetFocus(void* hwnd);
__attribute__((dllimport)) int GSTD PeekMessageW(void* msg, void* hwnd, u32 min,
                                                 u32 max, u32 remove);
__attribute__((dllimport)) int GSTD TranslateMessage(const void* msg);
__attribute__((dllimport)) i64 GSTD DispatchMessageW(const void* msg);
__attribute__((dllimport)) i64 GSTD DefWindowProcW(void* hwnd, u32 msg, u64 wp,
                                                   i64 lp);
__attribute__((dllimport)) i32 GSTD GetMessageTime(void);
__attribute__((dllimport)) int GSTD GetClientRect(void* hwnd, void* rect);
__attribute__((dllimport)) int GSTD GetWindowRect(void* hwnd, void* rect);
__attribute__((dllimport)) int GSTD ClientToScreen(void* hwnd, void* pt);
__attribute__((dllimport)) int GSTD AdjustWindowRectEx(void* rect, u32 style,
                                                       int menu, u32 exstyle);
__attribute__((dllimport)) int GSTD PostMessageW(void* hwnd, u32 msg, u64 wp,
                                                 i64 lp);
__attribute__((dllimport)) i16 GSTD GetAsyncKeyState(int vk);
__attribute__((dllimport)) i16 GSTD GetKeyState(int vk);
__attribute__((dllimport)) int GSTD GetKeyboardState(u8* state);
__attribute__((dllimport)) u32 GSTD MapVirtualKeyW(u32 code, u32 type);
__attribute__((dllimport)) int GSTD ToUnicode(u32 vk, u32 scan, const u8* ks,
                                              u16* buf, int cap, u32 flags);
__attribute__((dllimport)) void* GSTD GetDesktopWindow(void);
__attribute__((dllimport)) void* GSTD GetForegroundWindow(void);
__attribute__((dllimport)) int GSTD ClipCursor(const void* rect);
__attribute__((dllimport)) int GSTD GetClipCursor(void* rect);
__attribute__((dllimport)) int GSTD SetCursorPos(int x, int y);
__attribute__((dllimport)) int GSTD GetCursorPos(void* pt);
__attribute__((dllimport)) int GSTD ShowCursor(int show);
__attribute__((dllimport)) void* GSTD SetCursor(void* cursor);
__attribute__((dllimport)) int GSTD GetSystemMetrics(int idx);
__attribute__((dllimport)) void* GSTD SetCapture(void* hwnd);
__attribute__((dllimport)) int GSTD ReleaseCapture(void);
__attribute__((dllimport)) int GSTD EnumDisplaySettingsW(const u16* dev,
                                                         u32 mode, void* dm);
__attribute__((dllimport)) i32 GSTD ChangeDisplaySettingsW(void* dm, u32 flags);
__attribute__((dllimport)) int GSTD ChoosePixelFormat(void* hdc, const void* pfd);
__attribute__((dllimport)) int GSTD DescribePixelFormat(void* hdc, int fmt,
                                                        u32 n, void* pfd);
__attribute__((dllimport)) int GSTD SetPixelFormat(void* hdc, int fmt,
                                                   const void* pfd);

static int cstr_has(const u8* s, const char* sub) {
  if (!s || !sub) return 0;
  for (u32 i = 0; s[i]; ++i) {
    u32 j = 0;
    while (sub[j] && s[i + j] == (u8)sub[j]) ++j;
    if (!sub[j]) return 1;
  }
  return 0;
}

// ---- LWJGL 2 display/input guest sequence --------------------------------
typedef struct { u32 style; void* proc; i32 cls_x; i32 win_x; void* inst;
                 void* icon; void* cursor; void* brush; const u16* menu;
                 const u16* name; } WNDCLASSW64;
// winuser MSG (x64): hwnd, message, pad, wParam, lParam, time, pt = 48
typedef struct { u64 hwnd; u32 message; u32 pad; u64 wp; i64 lp; u32 time;
                 i32 pt[2]; } MSG64;
typedef struct { i32 left, top, right, bottom; } RECT32;
typedef struct { i32 x, y; } POINT32;

static u32 g_lwjgl_msgs[16];
static u32 g_lwjgl_msg_count = 0;
static void* g_lwjgl_hwnd = 0;

static int lwjgl_saw_msg(u32 msg) {
  for (u32 i = 0; i < g_lwjgl_msg_count; ++i)
    if (g_lwjgl_msgs[i] == msg) return 1;
  return 0;
}

static i64 GSTD lwjgl_wndproc(void* hwnd, u32 msg, u64 wp, i64 lp) {
  if (g_lwjgl_msg_count < 16) g_lwjgl_msgs[g_lwjgl_msg_count++] = msg;
  if (msg == 0x0081u /*WM_NCCREATE*/) return 1;
  if (hwnd == g_lwjgl_hwnd) return DefWindowProcW(hwnd, msg, wp, lp);
  return DefWindowProcW(hwnd, msg, wp, lp);
}

// Replays LWJGL 2's windows/org_lwjgl_opengl_Display.c + context.c order:
// enumerate display modes -> register class -> create window -> DC ->
// pixel format -> WGL context -> present -> pump -> input/cursor -> teardown.
static u32 guest_lwjgl2_main(void) {
  u32 bits = 0;
  static const u16 k_cls[] = {'L','W','J','G','L','2',0};
  static const u16 k_title[] = {'T','i','r','a','m','i','s','u',' ','L','W','J','G','L',0};

  // 1. EnumDisplaySettingsW(NULL, 0, ...) -> a usable desktop mode.
  u8 dm[220];
  __builtin_memset(dm, 0, sizeof(dm));
  *(u16*)(dm + 68) = 220;
  if (EnumDisplaySettingsW((const u16*)0, 0, dm)) {
    const u32 bpp = *(u32*)(dm + 168);
    const u32 w = *(u32*)(dm + 172);
    const u32 h = *(u32*)(dm + 176);
    if (bpp >= 16 && w > 0 && h > 0) bits |= 0x0100u;
  }

  // 2. RegisterClassW + CreateWindowExW (the LWJGL window class).
  WNDCLASSW64 wc;
  __builtin_memset(&wc, 0, sizeof(wc));
  wc.style = 0x0020u;  // CS_OWNDC, exactly what LWJGL requests
  wc.proc = (void*)&lwjgl_wndproc;
  wc.name = k_cls;
  const u16 atom = RegisterClassW(&wc);
  void* hwnd = atom ? CreateWindowExW(
      0x00040000u /*WS_EX_APPWINDOW*/, k_cls, k_title,
      0x00CF0000u /*WS_OVERLAPPEDWINDOW*/ | 0x02000000u /*WS_CLIPCHILDREN*/,
      0, 0, 640, 480, (void*)0, (void*)0, (void*)0, (void*)0)
                    : (void*)0;
  g_lwjgl_hwnd = hwnd;
  if (hwnd) bits |= 0x0200u;

  // 3. DC + pixel format (LWJGL's applyPixelFormat path).
  void* hdc = hwnd ? GetDC(hwnd) : (void*)0;
  if (hdc) {
    u8 pfd[40];
    __builtin_memset(pfd, 0, sizeof(pfd));
    *(u16*)(pfd + 0) = 40;   // nSize
    *(u16*)(pfd + 2) = 1;    // nVersion
    *(u32*)(pfd + 4) = 0x25u;  // PFD_DRAW_TO_WINDOW|SUPPORT_OPENGL|DOUBLEBUFFER
    pfd[8] = 0;              // PFD_TYPE_RGBA
    pfd[9] = 32;             // cColorBits
    pfd[16] = 8;             // cAlphaBits
    pfd[23] = 24;            // cDepthBits
    pfd[24] = 8;             // cStencilBits
    const int fmt = ChoosePixelFormat(hdc, pfd);
    u8 desc[40];
    __builtin_memset(desc, 0, sizeof(desc));
    if (fmt && DescribePixelFormat(hdc, fmt, 40, desc) &&
        *(u8*)(desc + 9) >= 24 && SetPixelFormat(hdc, fmt, desc))
      bits |= 0x0400u;
  }

  // 4. WGL context on the real window DC, render + present.
  void* ctx = hdc ? wglCreateContext(hdc) : (void*)0;
  if (ctx && wglMakeCurrent(hdc, ctx)) {
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(0x4100u);  // COLOR | DEPTH
    if (wglGetCurrentDC() == hdc && SwapBuffers(hdc)) bits |= 0x0800u;
    wglMakeCurrent(0, 0);
  }

  // 5. The message loop: WM_CREATE already sent synchronously; post input
  //    and dispatch, matching WindowsDisplay.nUpdate().
  if (hwnd) {
    if (lwjgl_saw_msg(0x0001u /*WM_CREATE*/)) bits |= 0x1000u;
    PostMessageW(hwnd, 0x0100u /*WM_KEYDOWN*/, 'W', 0);
    PostMessageW(hwnd, 0x0200u /*WM_MOUSEMOVE*/, 0, (i64)((1u << 16) | 2u));
    MSG64 m;
    for (int i = 0; i < 32; ++i) {
      if (!PeekMessageW(&m, (void*)0, 0, 0, 1 /*PM_REMOVE*/)) break;
      TranslateMessage(&m);
      DispatchMessageW(&m);
    }
    if (lwjgl_saw_msg(0x0100u) && lwjgl_saw_msg(0x0200u)) bits |= 0x2000u;
    if (GetMessageTime() != 0) bits |= 0x4000u;
  }

  // 6. Keyboard state surface (WindowsKeyboard.c).
  {
    u8 ks[256];
    __builtin_memset(ks, 0, sizeof(ks));
    u16 ch[4] = {0, 0, 0, 0};
    if (GetKeyboardState(ks) && MapVirtualKeyW('W', 0) == 0x11u &&
        ToUnicode('A', 0, ks, ch, 4, 0) == 1 && ch[0] == 'a')
      bits |= 0x8000u;
  }

  // 7. Cursor grab / position (WindowsDisplay + WindowsMouse).
  {
    RECT32 clip = {0, 0, 320, 240};
    POINT32 pt = {0, 0};
    RECT32 got = {0, 0, 0, 0};
    int vis = ShowCursor(1);
    if (SetCursorPos(10, 20) && GetCursorPos(&pt) && pt.x == 10 && pt.y == 20 &&
        ClipCursor(&clip) && GetClipCursor(&got) && got.right == 320 &&
        got.bottom == 240 && vis >= 0)
      bits |= 0x10000u;
    ClipCursor((const void*)0);
    ShowCursor(0);
  }

  // 8. Display switch + desktop/foreground handles.
  {
    i32 cds = ChangeDisplaySettingsW(dm, 0x4u /*CDS_FULLSCREEN*/);
    if (cds == 0 && GetDesktopWindow() && GetForegroundWindow())
      bits |= 0x20000u;
  }

  // 9. Teardown in LWJGL's closeWindow() order.
  if (hdc) ReleaseDC(hwnd, hdc);
  if (hwnd) {
    if (DestroyWindow(hwnd) && UnregisterClassW(k_cls, (void*)0))
      bits |= 0x40000u;
  }
  g_lwjgl_hwnd = 0;
  return bits;
}

u32 GSTD guest_opengl_main(u64 a, u64 b, u64 c) {
  (void)a; (void)b; (void)c;
  u32 bits = 0;

  void* hdc = (void*)0x00401000ull;
  void* ctx = wglCreateContext(hdc);
  if (ctx && wglMakeCurrent(hdc, ctx) && wglGetCurrentContext() == ctx) {
    bits |= 0x01u;
  }

  const u8* ver = glGetString(0x1F02u /*GL_VERSION*/);
  if (cstr_has(ver, "Tiramisu")) bits |= 0x02u;

  // Fixed-function matrix + immediate quad
  glViewport(0, 0, 1280, 720);
  glMatrixMode(0x1701u); // GL_PROJECTION
  glLoadIdentity();
  glOrtho(0.0, 1280.0, 720.0, 0.0, -1.0, 1.0);
  glClearColor(0.1f, 0.2f, 0.3f, 1.0f);
  glClear(0x4100u); // COLOR | DEPTH

  u32 tex = 0;
  glGenTextures(1, &tex);
  glBindTexture(0x0DE1u, tex);
  u32 px[4] = {0xFFFFFFFFu, 0xFF0000FFu, 0xFF00FF00u, 0xFFFF0000u};
  glTexImage2D(0x0DE1u, 0, 0x8058u, 2, 2, 0, 0x1908u, 0x1401u, px);

  // A GL_BGRA texture with pure-blue bytes (Sonic 3D Blast): the upload
  // must keep blue as blue, not swap it to red. Same u32 bytes as the
  // RGBA texture's red pixel above — only the format differs.
  u32 tex2 = 0;
  glGenTextures(1, &tex2);
  glBindTexture(0x0DE1u, tex2);
  u32 px_bgra[4] = {0xFF0000FFu, 0xFF0000FFu, 0xFF0000FFu, 0xFF0000FFu};
  glTexImage2D(0x0DE1u, 0, 0x8058u, 2, 2, 0, 0x80E1u, 0x1401u, px_bgra);

  glBegin(0x0007u); // GL_QUADS
  glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
  glTexCoord2f(0.0f, 0.0f); glVertex2f(10.0f, 10.0f);
  glTexCoord2f(1.0f, 0.0f); glVertex2f(200.0f, 10.0f);
  glTexCoord2f(1.0f, 1.0f); glVertex2f(200.0f, 200.0f);
  glTexCoord2f(0.0f, 1.0f); glVertex2f(10.0f, 200.0f);
  glEnd();
  if (tex) bits |= 0x04u;

  // Core GLSL 330 path via wglGetProcAddress
  typedef u32 (GSTD *pfnCreateShader)(u32);
  typedef void (GSTD *pfnShaderSource)(u32, int, const char* const*, const int*);
  typedef void (GSTD *pfnCompileShader)(u32);
  typedef void (GSTD *pfnGetShaderiv)(u32, u32, int*);
  typedef u32 (GSTD *pfnCreateProgram)(void);
  typedef void (GSTD *pfnAttachShader)(u32, u32);
  typedef void (GSTD *pfnLinkProgram)(u32);
  typedef void (GSTD *pfnGetProgramiv)(u32, u32, int*);
  typedef void (GSTD *pfnUseProgram)(u32);
  typedef int (GSTD *pfnGetUniformLocation)(u32, const char*);
  typedef void (GSTD *pfnUniform4f)(int, float, float, float, float);
  typedef void (GSTD *pfnGenBuf)(int, u32*);
  typedef void (GSTD *pfnBindBuf)(u32, u32);
  typedef void (GSTD *pfnBindVAO)(u32);
  typedef void (GSTD *pfnBufData)(u32, i64, const void*, u32);
  typedef void (GSTD *pfnEnableAttr)(u32);
  typedef void (GSTD *pfnAttrPtr)(u32, int, u32, u8, int, const void*);

  pfnCreateShader fnCreateShader = (pfnCreateShader)wglGetProcAddress("glCreateShader");
  pfnShaderSource fnShaderSource = (pfnShaderSource)wglGetProcAddress("glShaderSource");
  pfnCompileShader fnCompileShader = (pfnCompileShader)wglGetProcAddress("glCompileShader");
  pfnGetShaderiv fnGetShaderiv = (pfnGetShaderiv)wglGetProcAddress("glGetShaderiv");
  pfnCreateProgram fnCreateProgram = (pfnCreateProgram)wglGetProcAddress("glCreateProgram");
  pfnAttachShader fnAttachShader = (pfnAttachShader)wglGetProcAddress("glAttachShader");
  pfnLinkProgram fnLinkProgram = (pfnLinkProgram)wglGetProcAddress("glLinkProgram");
  pfnGetProgramiv fnGetProgramiv = (pfnGetProgramiv)wglGetProcAddress("glGetProgramiv");
  pfnUseProgram fnUseProgram = (pfnUseProgram)wglGetProcAddress("glUseProgram");
  pfnGetUniformLocation fnGetUniform = (pfnGetUniformLocation)wglGetProcAddress("glGetUniformLocation");
  pfnUniform4f fnUniform4f = (pfnUniform4f)wglGetProcAddress("glUniform4f");
  pfnGenBuf fnGenBuffers = (pfnGenBuf)wglGetProcAddress("glGenBuffers");
  pfnBindBuf fnBindBuffer = (pfnBindBuf)wglGetProcAddress("glBindBuffer");
  pfnBufData fnBufferData = (pfnBufData)wglGetProcAddress("glBufferData");
  pfnGenBuf fnGenVAOs = (pfnGenBuf)wglGetProcAddress("glGenVertexArrays");
  pfnBindVAO fnBindVAO = (pfnBindVAO)wglGetProcAddress("glBindVertexArray");
  pfnEnableAttr fnEnableAttr = (pfnEnableAttr)wglGetProcAddress("glEnableVertexAttribArray");
  pfnAttrPtr fnAttrPtr = (pfnAttrPtr)wglGetProcAddress("glVertexAttribPointer");

  if (fnCreateShader && fnShaderSource && fnCompileShader && fnCreateProgram &&
      fnAttachShader && fnLinkProgram && fnUseProgram && fnGenBuffers && fnGenVAOs) {
    const char* vs_src =
        "#version 330 core\n"
        "layout(location=0) in vec3 aPos;\n"
        "out vec2 vUV;\n"
        "void main() { vUV = aPos.xy * 0.5 + 0.5; gl_Position = vec4(aPos, 1.0); }\n";
    const char* ps_src =
        "#version 330 core\n"
        "in vec2 vUV;\n"
        "uniform vec4 uTint;\n"
        "out vec4 FragColor;\n"
        "void main() { FragColor = uTint * vec4(vUV, 1.0, 1.0); }\n";
    u32 vs = fnCreateShader(0x8B31u);
    fnShaderSource(vs, 1, &vs_src, 0);
    fnCompileShader(vs);
    int ok_vs = 0;
    fnGetShaderiv(vs, 0x8B81u, &ok_vs);

    u32 ps = fnCreateShader(0x8B30u);
    fnShaderSource(ps, 1, &ps_src, 0);
    fnCompileShader(ps);
    int ok_ps = 0;
    fnGetShaderiv(ps, 0x8B81u, &ok_ps);

    u32 prog = fnCreateProgram();
    fnAttachShader(prog, vs);
    fnAttachShader(prog, ps);
    fnLinkProgram(prog);
    int linked = 0;
    fnGetProgramiv(prog, 0x8B82u, &linked);
    if (ok_vs && ok_ps && linked) bits |= 0x08u;

    fnUseProgram(prog);
    int u_tint = fnGetUniform(prog, "uTint");
    if (u_tint >= 0) {
      fnUniform4f(u_tint, 1.0f, 0.5f, 0.25f, 1.0f);
      bits |= 0x10u;
    }

    u32 vao = 0, vbo = 0;
    fnGenVAOs(1, &vao);
    fnBindVAO(vao);
    fnGenBuffers(1, &vbo);
    fnBindBuffer(0x8892u, vbo);
    float verts[9] = {0.0f, 0.5f, 0.0f, -0.5f, -0.5f, 0.0f, 0.5f, -0.5f, 0.0f};
    fnBufferData(0x8892u, sizeof(verts), verts, 0x88E4u);
    fnEnableAttr(0);
    fnAttrPtr(0, 3, 0x1406u, 0, 12, 0);
    glDrawArrays(0x0004u, 0, 3);
    bits |= 0x20u;
  }

  if (SwapBuffers(hdc)) bits |= 0x40u;
  if (glGetError() == 0) bits |= 0x80u;
  wglMakeCurrent(0, 0);
  wglDeleteContext(ctx);

  // LWJGL 2's own Win32 window/display/input path (bits 8..18).
  bits |= guest_lwjgl2_main();
  return bits;
}
