// tiramisu/tests/engine_replay/guest_replay_fna.c
// Synthetic engine replay harness: FNA / XNA (SDL2 + FNA3D + FAudio) startup.
//
// Sources:
// - FNA / SDL2 Windows backend (SDL_windows.c, FNA3D_Driver_D3D11.c, FAudio_platform_win32.c)
#include "replay_common.h"

int _fltused = 1;

__attribute__((dllimport)) int GSTD QueryPerformanceFrequency(i64* freq);
__attribute__((dllimport)) void GSTD GetSystemTimeAsFileTime(u64* ft);
__attribute__((dllimport)) i32 GSTD CoInitializeEx(void* reserved, u32 model);
__attribute__((dllimport)) void GSTD CoUninitialize(void);
__attribute__((dllimport)) void* GSTD GetModuleHandleW(const u16* name);
__attribute__((dllimport)) u16 GSTD RegisterClassExW(const void* wc);
__attribute__((dllimport)) void* GSTD CreateWindowExW(
    u32 ex, const u16* cls, const u16* title, u32 style,
    i32 x, i32 y, i32 w, i32 h, void* parent, void* menu, void* inst, void* lp);
__attribute__((dllimport)) int GSTD DestroyWindow(void* hwnd);
__attribute__((dllimport)) i64 GSTD DefWindowProcW(void* hwnd, u32 msg, u64 wp, i64 lp);
__attribute__((dllimport)) int GSTD ReadFile(void* h, void* buf, u32 bytes, u32* rd, void* ov);

__attribute__((dllimport)) u32 GSTD XInputGetState(u32 idx, void* state);
__attribute__((dllimport)) u32 GSTD GetRawInputDeviceList(void* list, u32* num_dev, u32 cb_size);

__attribute__((dllimport)) i32 GSTD D3D11CreateDevice(
    void* adapter, u32 driver_type, void* sw, u32 flags,
    const u32* levels, u32 level_cnt, u32 sdk_ver,
    void** out_dev, u32* out_fl, void** out_ctx);
__attribute__((dllimport)) i32 GSTD CreateDXGIFactory1(const void* riid, void** out_factory);
__attribute__((dllimport)) i32 GSTD XAudio2Create(void** out_xa2, u32 flags, u32 proc);

static void zfill(void* p, u32 n) {
  volatile u8* b = (volatile u8*)p;
  for (u32 i = 0; i < n; ++i) b[i] = 0;
}

static i64 GSTD fna_wndproc(void* h, u32 m, u64 w, i64 l) {
  return DefWindowProcW(h, m, w, l);
}

u32 GSTD guest_main(u64 a, u64 b, u64 c) {
  (void)a; (void)b; (void)c;
  replay_begin("fna_xna_startup");

  // 1. SDL2-style platform init (QPF, FileTime, COM, Window)
  i64 qpf = 0;
  u64 ft = 0;
  int qok = QueryPerformanceFrequency(&qpf);
  GetSystemTimeAsFileTime(&ft);
  i32 co = CoInitializeEx(0, 2);
  static const u16 cls[] = {'S','D','L','_','a','p','p',0};
  u8 wc[80]; zfill(wc, sizeof(wc));
  *(u32*)(wc + 0) = 80;
  *(void**)(wc + 8) = (void*)&fna_wndproc;
  *(void**)(wc + 24) = GetModuleHandleW(0);
  *(const u16**)(wc + 64) = cls;
  RegisterClassExW(wc);
  void* hwnd = CreateWindowExW(0, cls, cls, 0x10CF0000u, 0, 0, 1280, 720, 0, 0, GetModuleHandleW(0), 0);
  if (qok && qpf > 0 && ft != 0 && (co == 0 || co == 1) && hwnd) {
    replay_pass("sdl2_platform_init", "QPF + FileTime + COM + SDL_app window");
  } else {
    replay_fail_code("sdl2_platform_init", "SDL2 platform bootstrap failed", (u32)co);
  }

  // 2. SDL2 gamepad discovery (XInput + RawInput HID)
  u8 xs[16]; zfill(xs, sizeof(xs));
  u32 xr = XInputGetState(0, xs);
  u32 nraw = 0;
  u32 rr = GetRawInputDeviceList(0, &nraw, 16);
  if ((xr == 0 || xr == 1167u) && rr != 0xFFFFFFFFu) {
    replay_pass("sdl2_gamepad_probe", "XInputGetState + GetRawInputDeviceList");
  } else {
    replay_fail_code("sdl2_gamepad_probe", "Gamepad discovery failed", xr);
  }

  // 3. FNA3D D3D11 backend init
  u32 levels[3] = {0xb100u, 0xb000u, 0xa100u};
  void* dev = 0; void* ctx = 0; u32 fl = 0;
  i32 hr_d = D3D11CreateDevice(0, 1, 0, 0, levels, 3, 7, &dev, &fl, &ctx);
  void* fac = 0;
  static const u8 iid0[16] = {0x78,0xae,0x0a,0x77,0x6f,0xf2,0xba,0x4d,0xa8,0x29,0x25,0x3c,0x83,0xd1,0xb3,0x87};
  i32 hr_f = CreateDXGIFactory1(iid0, &fac);
  if (hr_d == 0 && hr_f == 0 && dev && ctx && fac) {
    const void* const* fvt = *(const void* const**)fac;
    typedef i32 (GSTD* csc_fn)(void*, void*, void*, void**);
    u8 sc_desc[72]; zfill(sc_desc, sizeof(sc_desc));
    *(u32*)(sc_desc + 0) = 1280; *(u32*)(sc_desc + 4) = 720;
    *(u32*)(sc_desc + 20) = 28; *(u32*)(sc_desc + 36) = 1;
    *(u32*)(sc_desc + 44) = 0x20; *(u32*)(sc_desc + 48) = 2;
    void* sc = 0;
    i32 hr_sc = ((csc_fn)fvt[10])(fac, dev, sc_desc, &sc);
    if (hr_sc == 0 && sc) {
      const void* const* sc_vt = *(const void* const**)sc;
      const void* const* dev_vt = *(const void* const**)dev;
      const void* const* ctx_vt = *(const void* const**)ctx;
      typedef i32 (GSTD* getbuf_fn)(void*, u32, const void*, void**);
      typedef i32 (GSTD* crtv_fn)(void*, void*, const void*, void**);
      typedef void (GSTD* clear_fn)(void*, void*, const float*);
      typedef i32 (GSTD* pres_fn)(void*, u32, u32);
      void* bb = 0; void* rtv = 0;
      i32 h1 = ((getbuf_fn)sc_vt[9])(sc, 0, iid0, &bb);
      i32 h2 = (h1 == 0 && bb) ? ((crtv_fn)dev_vt[9])(dev, bb, 0, &rtv) : -1;
      if (h2 == 0 && rtv) {
        float col[4] = {0.39f, 0.58f, 0.93f, 1.0f}; // XNA CornflowerBlue
        ((clear_fn)ctx_vt[50])(ctx, rtv, col);
        i32 h3 = ((pres_fn)sc_vt[8])(sc, 1, 0);
        if (h3 == 0) replay_pass("fna3d_d3d11_present", "FNA3D D3D11CreateDevice -> SwapChain -> CornflowerBlue Clear -> Present");
        else replay_fail_code("fna3d_d3d11_present", "Present failed", (u32)h3);
      } else {
        replay_fail_code("fna3d_d3d11_present", "RTV creation failed", (u32)h2);
      }
    } else {
      replay_fail_code("fna3d_d3d11_present", "CreateSwapChain failed", (u32)hr_sc);
    }
  } else {
    replay_fail_code("fna3d_d3d11_present", "D3D11CreateDevice or CreateDXGIFactory1 failed", (u32)(hr_d | hr_f));
  }

  // 4. FAudio / XAudio2 device init
  void* xa2 = 0;
  i32 xhr = XAudio2Create(&xa2, 0, 1);
  if (xhr == 0 && xa2) {
    const void* const* xvt = *(const void* const**)xa2;
    typedef i32 (GSTD* cmv_fn)(void*, void**, u32, u32, u32, const u16*, const void*, u32);
    typedef u32 (GSTD* rel_fn)(void*);
    void* mv = 0;
    i32 mhr = ((cmv_fn)xvt[7])(xa2, &mv, 2, 48000, 0, 0, 0, 0);
    ((rel_fn)xvt[2])(xa2);
    if (mhr == 0 && mv) replay_pass("faudio_xaudio2", "XAudio2Create -> MasteringVoice");
    else replay_fail_code("faudio_xaudio2", "MasteringVoice failed", (u32)mhr);
  } else {
    replay_fail_code("faudio_xaudio2", "XAudio2Create failed", (u32)xhr);
  }

  // 5. XNA Content pipeline (.xnb) file IO
  static const u16 xnb_path[] = {
    'C',':','\\','C','o','n','t','e','n','t','\\','m','a','n','i','f','e','s','t','.','x','n','b',0
  };
  void* f = CreateFileW(xnb_path, REPLAY_GENERIC_READ, 1, 0, REPLAY_OPEN_EXISTING, REPLAY_FILE_ATTR_NORM, 0);
  if (f && f != REPLAY_INVALID_HANDLE) {
    u8 hdr[4]; u32 rd = 0;
    int rok = ReadFile(f, hdr, 4, &rd, 0);
    CloseHandle(f);
    if (rok && rd == 4 && hdr[0]=='X' && hdr[1]=='N' && hdr[2]=='B') {
      replay_pass("xna_content_xnb", "Content\\manifest.xnb header read");
    } else {
      replay_fail("xna_content_xnb", "XNB header mismatch");
    }
  } else {
    replay_fail("xna_content_xnb", "Content\\manifest.xnb open failed");
  }

  if (hwnd) DestroyWindow(hwnd);
  if (co == 0 || co == 1) CoUninitialize();
  return replay_end();
}
