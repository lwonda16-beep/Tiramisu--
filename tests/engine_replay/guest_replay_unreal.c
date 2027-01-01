// tiramisu/tests/engine_replay/guest_replay_unreal.c
// Synthetic engine replay harness: Unreal Engine 4/5 D3D11 RHI & TaskGraph init.
//
// Sources:
// - UE4/5 FD3D11DynamicRHI::InitD3DDevice (WindowsD3D11Device.cpp)
// - UE4/5 FWindowsPlatformMisc / FTaskGraphImplementation
#include "replay_common.h"

int _fltused = 1;

__attribute__((dllimport)) void GSTD GetSystemInfo(void* si);
__attribute__((dllimport)) int GSTD GetLogicalProcessorInformation(void* buf, u32* len);
__attribute__((dllimport)) int GSTD QueryPerformanceFrequency(i64* freq);
__attribute__((dllimport)) int GSTD QueryPerformanceCounter(i64* cnt);
__attribute__((dllimport)) u32 GSTD TlsAlloc(void);
__attribute__((dllimport)) int GSTD TlsSetValue(u32 idx, void* val);
__attribute__((dllimport)) void* GSTD TlsGetValue(u32 idx);
__attribute__((dllimport)) int GSTD TlsFree(u32 idx);
__attribute__((dllimport)) void GSTD InitializeCriticalSection(void* cs);
__attribute__((dllimport)) void GSTD EnterCriticalSection(void* cs);
__attribute__((dllimport)) void GSTD LeaveCriticalSection(void* cs);
__attribute__((dllimport)) void GSTD DeleteCriticalSection(void* cs);
__attribute__((dllimport)) void* GSTD CreateEventW(void* sa, int manual, int init, const u16* name);
__attribute__((dllimport)) int GSTD SetEvent(void* h);
__attribute__((dllimport)) u32 GSTD WaitForMultipleObjects(u32 count, void* const* handles, int wait_all, u32 ms);
__attribute__((dllimport)) u32 GSTD WaitForSingleObject(void* h, u32 ms);
__attribute__((dllimport)) void* GSTD CreateThread(void* sa, u64 stack, u32 (GSTD* fn)(void*), void* param, u32 flags, u32* tid);

__attribute__((dllimport)) i32 GSTD CreateDXGIFactory1(const void* riid, void** out_factory);
__attribute__((dllimport)) i32 GSTD D3D11CreateDevice(
    void* adapter, u32 driver_type, void* sw, u32 flags,
    const u32* levels, u32 level_cnt, u32 sdk_ver,
    void** out_dev, u32* out_fl, void** out_ctx);
__attribute__((dllimport)) i32 GSTD D3DCreateBlob(u64 size, void** out_blob);

static void zfill(void* p, u32 n) {
  volatile u8* b = (volatile u8*)p;
  for (u32 i = 0; i < n; ++i) b[i] = 0;
}

static u8 g_cs[64];
static volatile u32 g_task_counter = 0;

typedef struct {
  u32 tls_slots[4];
  u32 id;
  void* done_ev;
  u32 ok;
} ue_task_arg;

static u32 GSTD ue_task_worker(void* p) {
  ue_task_arg* a = (ue_task_arg*)p;
  u32 good = 1;
  for (u32 i = 0; i < 4; ++i) {
    void* v = (void*)(u64)(0xAE0000ULL + (a->id << 8) + i);
    if (!TlsSetValue(a->tls_slots[i], v) || TlsGetValue(a->tls_slots[i]) != v) good = 0;
  }
  EnterCriticalSection(g_cs);
  g_task_counter += a->id + 1;
  LeaveCriticalSection(g_cs);
  a->ok = good;
  SetEvent(a->done_ev);
  return 0;
}

u32 GSTD guest_main(u64 a, u64 b, u64 c) {
  (void)a; (void)b; (void)c;
  replay_begin("unreal_d3d11_rhi");

  // 1. CPU topology & QPC (UE FWindowsPlatformMisc::NumberOfCores)
  u8 si[64];
  zfill(si, sizeof(si));
  GetSystemInfo(si);
  u32 num_procs = *(u32*)(si + 32);
  i64 qpf = 0, qpc = 0;
  int ok_qpf = QueryPerformanceFrequency(&qpf);
  int ok_qpc = QueryPerformanceCounter(&qpc);
  u32 lpi_len = 0;
  GetLogicalProcessorInformation(0, &lpi_len);
  if (num_procs >= 1 && ok_qpf && qpf > 0 && ok_qpc) {
    replay_pass("cpu_topology_qpc", "GetSystemInfo + QPF/QPC");
  } else {
    replay_fail_code("cpu_topology_qpc", "GetSystemInfo or QPC failed", num_procs);
  }

  // 2. DXGI factory & adapter enumeration
  static const u8 iid_factory1[16] = {0x78,0xae,0x0a,0x77,0x6f,0xf2,0xba,0x4d,0xa8,0x29,0x25,0x3c,0x83,0xd1,0xb3,0x87};
  void* fac = 0;
  i32 hr_fac = CreateDXGIFactory1(iid_factory1, &fac);
  if (hr_fac == 0 && fac) {
    const void* const* fvt = *(const void* const**)fac;
    typedef i32 (GSTD* enum1_fn)(void*, u32, void**);
    void* adapter = 0;
    i32 hr_ad = ((enum1_fn)fvt[12])(fac, 0, &adapter);
    if (hr_ad != 0 || !adapter) {
      // Fallback to EnumAdapters (slot 7)
      hr_ad = ((enum1_fn)fvt[7])(fac, 0, &adapter);
    }
    if (hr_ad == 0 && adapter) {
      replay_pass("dxgi_enum_adapters", "CreateDXGIFactory1 -> EnumAdapters");
    } else {
      replay_fail_code("dxgi_enum_adapters", "EnumAdapters failed", (u32)hr_ad);
    }
  } else {
    replay_fail_code("dxgi_enum_adapters", "CreateDXGIFactory1 failed", (u32)hr_fac);
  }

  // 3. D3D11CreateDevice with BGRA_SUPPORT (0x20) & UE feature-level ladder
  u32 levels[4] = {0xb100u, 0xb000u, 0xa100u, 0xa000u};
  void* dev = 0; void* ctx = 0; u32 got_fl = 0;
  i32 hr_dev = D3D11CreateDevice(0, 1, 0, 0x20u /*BGRA_SUPPORT*/, levels, 4, 7, &dev, &got_fl, &ctx);
  if (hr_dev == 0 && dev && ctx && got_fl >= 0xa000u) {
    replay_pass("d3d11_create_device", "D3D11CreateDevice(BGRA_SUPPORT) negotiated FL");
  } else {
    replay_fail_code("d3d11_create_device", "D3D11CreateDevice failed", (u32)hr_dev);
  }

  // 4. CreateDeferredContext (slot 27 on ID3D11Device — UE4/5 parallel RHI)
  if (dev) {
    const void* const* dvt = *(const void* const**)dev;
    typedef i32 (GSTD* defctx_fn)(void*, u32, void**);
    void* dctx = 0;
    i32 hr_dc = ((defctx_fn)dvt[27])(dev, 0, &dctx);
    if (hr_dc == 0 && dctx) {
      replay_pass("d3d11_deferred_context", "ID3D11Device::CreateDeferredContext");
    } else {
      replay_xfail("d3d11_deferred_context", "ue4-rhi", "CreateDeferredContext returned non-S_OK or NULL");
    }
  }

  // 5. DXGI CreateSwapChain + GetBuffer + RTV + Present
  if (fac && dev && ctx) {
    const void* const* fvt = *(const void* const**)fac;
    typedef i32 (GSTD* csc_fn)(void*, void*, void*, void**);
    u8 sc_desc[72];
    zfill(sc_desc, sizeof(sc_desc));
    *(u32*)(sc_desc + 0) = 1920;
    *(u32*)(sc_desc + 4) = 1080;
    *(u32*)(sc_desc + 20) = 28;
    *(u32*)(sc_desc + 36) = 1;
    *(u32*)(sc_desc + 44) = 0x20;
    *(u32*)(sc_desc + 48) = 2;
    void* sc = 0;
    i32 hr_sc = ((csc_fn)fvt[10])(fac, dev, sc_desc, &sc);
    if (hr_sc == 0 && sc) {
      const void* const* sc_vt = *(const void* const**)sc;
      const void* const* dev_vt = *(const void* const**)dev;
      typedef i32 (GSTD* getbuf_fn)(void*, u32, const void*, void**);
      typedef i32 (GSTD* crtv_fn)(void*, void*, const void*, void**);
      typedef i32 (GSTD* pres_fn)(void*, u32, u32);
      void* bb = 0; void* rtv = 0;
      static const u8 iid0[16] = {0};
      i32 h1 = ((getbuf_fn)sc_vt[9])(sc, 0, iid0, &bb);
      i32 h2 = (h1 == 0 && bb) ? ((crtv_fn)dev_vt[9])(dev, bb, 0, &rtv) : -1;
      i32 h3 = (h2 == 0) ? ((pres_fn)sc_vt[8])(sc, 1, 0) : -1;
      if (h3 == 0) replay_pass("dxgi_swapchain_present", "Factory::CreateSwapChain -> RTV -> Present");
      else replay_fail_code("dxgi_swapchain_present", "SwapChain buffer/RTV/Present failed", (u32)h3);
    } else {
      replay_fail_code("dxgi_swapchain_present", "IDXGIFactory::CreateSwapChain failed", (u32)hr_sc);
    }
  }

  // 6. Shader blob creation (d3dcompiler_47!D3DCreateBlob)
  void* blob = 0;
  i32 hr_blob = D3DCreateBlob(64, &blob);
  if (hr_blob == 0 && blob) {
    const void* const* bvt = *(const void* const**)blob;
    typedef void* (GSTD* ptr_fn)(void*);
    typedef u64 (GSTD* sz_fn)(void*);
    typedef u32 (GSTD* rel_fn)(void*);
    void* bp = ((ptr_fn)bvt[3])(blob);
    u64 bsz = ((sz_fn)bvt[4])(blob);
    ((rel_fn)bvt[2])(blob);
    if (bp && bsz == 64) replay_pass("shader_blob", "D3DCreateBlob(64) ptr + size verified");
    else replay_fail_code("shader_blob", "ID3DBlob size mismatch", bsz);
  } else {
    replay_fail_code("shader_blob", "D3DCreateBlob failed", (u32)hr_blob);
  }

  // 7. TLS-heavy TaskGraph worker threads + CriticalSection + WaitForMultipleObjects
  InitializeCriticalSection(g_cs);
  g_task_counter = 0;
  u32 slots[4];
  int slots_ok = 1;
  for (u32 i = 0; i < 4; ++i) {
    slots[i] = TlsAlloc();
    if (slots[i] == 0xFFFFFFFFu) slots_ok = 0;
  }
  if (slots_ok) {
    ue_task_arg w[2];
    void* evs[2];
    void* ths[2];
    for (u32 t = 0; t < 2; ++t) {
      for (u32 i = 0; i < 4; ++i) w[t].tls_slots[i] = slots[i];
      w[t].id = t;
      w[t].done_ev = CreateEventW(0, 1, 0, 0);
      w[t].ok = 0;
      evs[t] = w[t].done_ev;
      u32 tid = 0;
      ths[t] = CreateThread(0, 0, ue_task_worker, &w[t], 0, &tid);
    }
    u32 wr = WaitForMultipleObjects(2, evs, 1, 5000);
    for (u32 t = 0; t < 2; ++t) {
      if (ths[t]) { WaitForSingleObject(ths[t], 5000); CloseHandle(ths[t]); }
      if (evs[t]) CloseHandle(evs[t]);
    }
    for (u32 i = 0; i < 4; ++i) TlsFree(slots[i]);
    if (wr == 0 && w[0].ok && w[1].ok && g_task_counter == 3) {
      replay_pass("taskgraph_tls_sync", "2 TaskGraph workers x 4 TLS slots + CS + WaitForMultipleObjects");
    } else {
      replay_fail_code("taskgraph_tls_sync", "TaskGraph worker sync/TLS failed", g_task_counter);
    }
  } else {
    replay_fail("taskgraph_tls_sync", "TlsAlloc failed");
  }
  DeleteCriticalSection(g_cs);

  return replay_end();
}
