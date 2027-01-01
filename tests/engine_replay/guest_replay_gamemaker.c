// tiramisu/tests/engine_replay/guest_replay_gamemaker.c
// Synthetic engine replay harness: GameMaker Studio 2 YYC/VM runner startup.
//
// Sources:
// - GameMaker runner startup (working-dir data.win FORM header IO, D3D11, XAudio2, XInput, winmm timer)
// - GitHub issue #22 (GameMaker fixed-base/startup)
#include "replay_common.h"

int _fltused = 1;

__attribute__((dllimport)) u32 GSTD GetCurrentDirectoryW(u32 cap, u16* buf);
__attribute__((dllimport)) int GSTD GetFileSizeEx(void* h, i64* out_sz);
__attribute__((dllimport)) int GSTD SetFilePointerEx(void* h, i64 dist, i64* new_pos, u32 method);
__attribute__((dllimport)) int GSTD ReadFile(void* h, void* buf, u32 bytes, u32* rd, void* ov);
__attribute__((dllimport)) void* GSTD GetModuleHandleW(const u16* name);
__attribute__((dllimport)) u16 GSTD RegisterClassExW(const void* wc);
__attribute__((dllimport)) void* GSTD CreateWindowExW(
    u32 ex, const u16* cls, const u16* title, u32 style,
    i32 x, i32 y, i32 w, i32 h, void* parent, void* menu, void* inst, void* lp);
__attribute__((dllimport)) int GSTD DestroyWindow(void* hwnd);
__attribute__((dllimport)) i64 GSTD DefWindowProcW(void* hwnd, u32 msg, u64 wp, i64 lp);
__attribute__((dllimport)) int GSTD PeekMessageW(void* msg, void* hwnd, u32 min_m, u32 max_m, u32 rem);
__attribute__((dllimport)) int GSTD QueryPerformanceCounter(i64* out);

__attribute__((dllimport)) i32 GSTD D3D11CreateDeviceAndSwapChain(
    void* adapter, u32 driver_type, void* sw, u32 flags,
    const u32* levels, u32 level_cnt, u32 sdk_ver,
    void* sc_desc, void** out_sc, void** out_dev, u32* out_fl, void** out_ctx);
__attribute__((dllimport)) i32 GSTD XAudio2Create(void** out_xa2, u32 flags, u32 proc);
__attribute__((dllimport)) u32 GSTD XInputGetState(u32 idx, void* state);
__attribute__((dllimport)) u32 GSTD timeBeginPeriod(u32 period);
__attribute__((dllimport)) u32 GSTD timeEndPeriod(u32 period);

static void zfill(void* p, u32 n) {
  volatile u8* b = (volatile u8*)p;
  for (u32 i = 0; i < n; ++i) b[i] = 0;
}

static i64 GSTD gm_wndproc(void* h, u32 m, u64 w, i64 l) {
  return DefWindowProcW(h, m, w, l);
}

u32 GSTD guest_main(u64 a, u64 b, u64 c) {
  (void)a; (void)b; (void)c;
  replay_begin("gamemaker_runner");

  // 1. Working dir + data.win IFF FORM header read
  u16 cwd[260];
  u32 cwd_len = GetCurrentDirectoryW(260, cwd);
  static const u16 data_win[] = {'C',':','\\','d','a','t','a','.','w','i','n',0};
  void* f = CreateFileW(data_win, REPLAY_GENERIC_READ, 1, 0, REPLAY_OPEN_EXISTING, REPLAY_FILE_ATTR_NORM, 0);
  if (cwd_len > 0 && f && f != REPLAY_INVALID_HANDLE) {
    i64 sz = 0, pos = 0;
    int s1 = GetFileSizeEx(f, &sz);
    int s2 = SetFilePointerEx(f, 0, &pos, 0);
    u8 hdr[8];
    u32 rd = 0;
    int s3 = ReadFile(f, hdr, 8, &rd, 0);
    CloseHandle(f);
    if (s1 && s2 && s3 && rd == 8 && hdr[0]=='F' && hdr[1]=='O' && hdr[2]=='R' && hdr[3]=='M') {
      replay_pass("data_win_io", "GetCurrentDirectoryW + data.win FORM header read");
    } else {
      replay_fail("data_win_io", "data.win FORM header mismatch or read error");
    }
  } else {
    if (f && f != REPLAY_INVALID_HANDLE) CloseHandle(f);
    replay_fail_code("data_win_io", "GetCurrentDirectoryW or data.win open failed", cwd_len);
  }

  // 2. Runner window + message pump
  static const u16 cls[] = {'Y','Y','G','a','m','e','M','a','k','e','r',0};
  u8 wc[80]; zfill(wc, sizeof(wc));
  *(u32*)(wc + 0) = 80;
  *(void**)(wc + 8) = (void*)&gm_wndproc;
  *(void**)(wc + 24) = GetModuleHandleW(0);
  *(const u16**)(wc + 64) = cls;
  RegisterClassExW(wc);
  void* hwnd = CreateWindowExW(0, cls, cls, 0x10CF0000u, 0, 0, 1280, 720, 0, 0, GetModuleHandleW(0), 0);
  u8 msg[48]; zfill(msg, sizeof(msg));
  PeekMessageW(msg, hwnd, 0, 0, 1);
  if (hwnd) {
    replay_pass("runner_window_pump", "CreateWindowExW + PeekMessageW");
  } else {
    replay_fail("runner_window_pump", "CreateWindowExW returned NULL");
  }

  // 3. D3D11 device + swapchain + clear + present
  u32 levels[2] = {0xb000u, 0xa000u};
  u8 sc_desc[72]; zfill(sc_desc, sizeof(sc_desc));
  *(u32*)(sc_desc + 0) = 1280; *(u32*)(sc_desc + 4) = 720;
  *(u32*)(sc_desc + 20) = 28; *(u32*)(sc_desc + 36) = 1;
  *(u32*)(sc_desc + 44) = 0x20; *(u32*)(sc_desc + 48) = 2;
  void* sc = 0; void* dev = 0; void* ctx = 0; u32 fl = 0;
  i32 hr = D3D11CreateDeviceAndSwapChain(0, 1, 0, 0, levels, 2, 7, sc_desc, &sc, &dev, &fl, &ctx);
  if (hr == 0 && sc && dev && ctx) {
    const void* const* sc_vt = *(const void* const**)sc;
    const void* const* dev_vt = *(const void* const**)dev;
    const void* const* ctx_vt = *(const void* const**)ctx;
    typedef i32 (GSTD* getbuf_fn)(void*, u32, const void*, void**);
    typedef i32 (GSTD* crtv_fn)(void*, void*, const void*, void**);
    typedef void (GSTD* clear_fn)(void*, void*, const float*);
    typedef i32 (GSTD* pres_fn)(void*, u32, u32);
    void* bb = 0; void* rtv = 0;
    static const u8 iid0[16] = {0};
    i32 h1 = ((getbuf_fn)sc_vt[9])(sc, 0, iid0, &bb);
    i32 h2 = (h1 == 0 && bb) ? ((crtv_fn)dev_vt[9])(dev, bb, 0, &rtv) : -1;
    if (h2 == 0 && rtv) {
      float col[4] = {0.0f, 0.0f, 0.0f, 1.0f};
      ((clear_fn)ctx_vt[50])(ctx, rtv, col);
      i32 h3 = ((pres_fn)sc_vt[8])(sc, 1, 0);
      if (h3 == 0) replay_pass("d3d11_frame", "D3D11CreateDeviceAndSwapChain -> Clear -> Present");
      else replay_fail_code("d3d11_frame", "Present failed", (u32)h3);
    } else {
      replay_fail_code("d3d11_frame", "GetBuffer/CreateRTV failed", (u32)h2);
    }
  } else {
    replay_fail_code("d3d11_frame", "D3D11CreateDeviceAndSwapChain failed", (u32)hr);
  }

  // 4. XAudio2 2.9 audio engine + MasteringVoice
  void* xa2 = 0;
  i32 xhr = XAudio2Create(&xa2, 0, 1);
  if (xhr == 0 && xa2) {
    const void* const* xvt = *(const void* const**)xa2;
    typedef i32 (GSTD* cmv_fn)(void*, void**, u32, u32, u32, const u16*, const void*, u32);
    typedef u32 (GSTD* rel_fn)(void*);
    void* mv = 0;
    i32 mhr = ((cmv_fn)xvt[7])(xa2, &mv, 2, 48000, 0, 0, 0, 0);
    ((rel_fn)xvt[2])(xa2);
    if (mhr == 0 && mv) replay_pass("xaudio2_init", "XAudio2Create -> CreateMasteringVoice -> Release");
    else replay_fail_code("xaudio2_init", "CreateMasteringVoice failed", (u32)mhr);
  } else {
    replay_fail_code("xaudio2_init", "XAudio2Create failed", (u32)xhr);
  }

  // 5. XInput + winmm high-res frame timer
  u8 xs[16]; zfill(xs, sizeof(xs));
  u32 xr = XInputGetState(0, xs);
  u32 t1 = timeBeginPeriod(1);
  i64 qpc = 0;
  int qok = QueryPerformanceCounter(&qpc);
  u32 t2 = timeEndPeriod(1);
  if ((xr == 0 || xr == 1167u) && t1 == 0 && t2 == 0 && qok) {
    replay_pass("xinput_winmm_timer", "XInputGetState + timeBeginPeriod(1)/QPC/timeEndPeriod(1)");
  } else {
    replay_fail_code("xinput_winmm_timer", "XInput or winmm timer failed", (u32)(t1 | t2));
  }

  if (hwnd) DestroyWindow(hwnd);
  return replay_end();
}
