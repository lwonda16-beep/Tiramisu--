// tiramisu/tests/engine_replay/guest_replay_middleware.c
// Synthetic engine replay harness: cross-engine middleware gaps
// (Media Foundation work queues, OpenAL Soft EFX, XAudio2 2.7 COM CLSID,
// and CreateProcessW sandbox boundary).
//
// Sources:
// - Media Foundation (Unity VideoPlayer / UE4 WmfMedia)
// - OpenAL Soft EFX (indie 2D/3D engines)
// - XAudio2 2.7 CoCreateInstance(CLSID_XAudio2)
// - Win32 CreateProcessW in-process/denied boundary
#include "replay_common.h"

__attribute__((dllimport)) i32 GSTD MFStartup(u32 ver, u32 flags);
__attribute__((dllimport)) i32 GSTD MFShutdown(void);
__attribute__((dllimport)) i32 GSTD MFAllocateWorkQueue(u32* out_q);
__attribute__((dllimport)) i32 GSTD MFUnlockWorkQueue(u32 q);

__attribute__((dllimport)) void* GSTD alcOpenDevice(const char* name);
__attribute__((dllimport)) void* GSTD alcCreateContext(void* dev, const i32* attrs);
__attribute__((dllimport)) i32 GSTD alcMakeContextCurrent(void* ctx);
__attribute__((dllimport)) void GSTD alcDestroyContext(void* ctx);
__attribute__((dllimport)) i32 GSTD alcCloseDevice(void* dev);
__attribute__((dllimport)) void* GSTD alGetProcAddress(const char* name);
__attribute__((dllimport)) i32 GSTD alGetError(void);

__attribute__((dllimport)) i32 GSTD CoInitializeEx(void* reserved, u32 model);
__attribute__((dllimport)) void GSTD CoUninitialize(void);
__attribute__((dllimport)) i32 GSTD CoCreateInstance(
    const void* rclsid, void* outer, u32 clsctx, const void* riid, void** ppv);

__attribute__((dllimport)) int GSTD CreateProcessW(
    const u16* app, u16* cmd, void* pa, void* ta, int inh, u32 flags,
    void* env, const u16* cwd, void* si, void* pi);
__attribute__((dllimport)) u32 GSTD GetLastError(void);

static void zfill(void* p, u32 n) {
  volatile u8* b = (volatile u8*)p;
  for (u32 i = 0; i < n; ++i) b[i] = 0;
}

u32 GSTD guest_main(u64 a, u64 b, u64 c) {
  (void)a; (void)b; (void)c;
  replay_begin("middleware_gaps");

  // 1. Media Foundation work queues (MFStartup -> MFAllocateWorkQueue -> MFUnlockWorkQueue -> MFShutdown)
  i32 m1 = MFStartup(0x00020070u /*MF_VERSION*/, 0);
  u32 wq = 0;
  i32 m2 = (m1 == 0) ? MFAllocateWorkQueue(&wq) : -1;
  i32 m3 = (m2 == 0) ? MFUnlockWorkQueue(wq) : -1;
  i32 m4 = (m1 == 0) ? MFShutdown() : -1;
  if (m1 == 0 && m2 == 0 && m3 == 0 && m4 == 0) {
    replay_pass("mfplat_work_queues", "MFStartup -> MFAllocateWorkQueue -> MFUnlockWorkQueue -> MFShutdown");
  } else {
    replay_fail_code("mfplat_work_queues", "Media Foundation work queue sequence failed", (u32)(m1 | m2 | m3 | m4));
  }

  // 2. OpenAL Soft device/context + EFX alGetProcAddress
  void* aldev = alcOpenDevice(0);
  void* alctx = aldev ? alcCreateContext(aldev, 0) : 0;
  i32 almc = alctx ? alcMakeContextCurrent(alctx) : 0;
  if (aldev && alctx && almc) {
    replay_pass("openal_context", "alcOpenDevice -> alcCreateContext -> alcMakeContextCurrent");
    void* p_efx = alGetProcAddress("alGenEffects");
    if (p_efx) {
      replay_pass("openal_efx_proc", "alGetProcAddress(alGenEffects) resolved");
    } else {
      replay_xfail("openal_efx_proc", "openal-efx-gap",
                   "alGetProcAddress(alGenEffects) returned NULL (EFX not yet bridged)");
    }
    alcMakeContextCurrent(0);
    alcDestroyContext(alctx);
    alcCloseDevice(aldev);
  } else {
    if (alctx) alcDestroyContext(alctx);
    if (aldev) alcCloseDevice(aldev);
    replay_fail("openal_context", "OpenAL device/context creation failed");
  }

  // 3. XAudio2 2.7 COM CLSID activation ({5a508685-a254-4fba-9b82-9a24b00306af})
  i32 co = CoInitializeEx(0, 2);
  static const u8 clsid_xa27[16] = {
    0x85,0x86,0x50,0x5a, 0x54,0xa2, 0xba,0x4f, 0x9b,0x82, 0x9a,0x24,0xb0,0x03,0x06,0xaf
  };
  static const u8 iid_xa27[16] = {
    0x03,0x21,0x31,0x8b, 0xbf,0x54, 0x79,0x4d, 0x91,0x55, 0x2b,0x46,0x73,0x64,0x8d,0x1a
  };
  void* xa27 = 0;
  i32 hr_xa = CoCreateInstance(clsid_xa27, 0, 1 /*CLSCTX_INPROC_SERVER*/, iid_xa27, &xa27);
  if (hr_xa == 0 && xa27) {
    const void* const* vt = *(const void* const**)xa27;
    typedef u32 (GSTD* rel_fn)(void*);
    ((rel_fn)vt[2])(xa27);
    replay_pass("xaudio27_com_clsid", "CoCreateInstance(CLSID_XAudio2_7) succeeded");
  } else {
    replay_xfail("xaudio27_com_clsid", "xaudio27-com-gap",
                 "CoCreateInstance(CLSID_XAudio2_7) returned non-S_OK (COM personality gap)");
  }
  if (co == 0 || co == 1) CoUninitialize();

  // 4. CreateProcessW boundary (child process denied cleanly without crashing guest)
  static const u16 dummy_exe[] = {'C',':','\\','n','o','s','u','c','h','_','c','h','i','l','d','.','e','x','e',0};
  u8 si[104]; u8 pi[24];
  zfill(si, sizeof(si)); zfill(pi, sizeof(pi));
  *(u32*)si = 104;
  int cp = CreateProcessW(dummy_exe, 0, 0, 0, 0, 0, 0, 0, si, pi);
  u32 le = GetLastError();
  if (cp == 0 && le != 0) {
    replay_pass("createprocess_boundary", "CreateProcessW denied cleanly with named LastError");
  } else {
    replay_fail_code("createprocess_boundary", "CreateProcessW unexpected result", ((u64)cp << 32) | le);
  }

  return replay_end();
}
