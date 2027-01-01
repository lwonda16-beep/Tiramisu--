// tiramisu/tests/engine_replay/guest_replay_godot4.c
// Synthetic engine replay harness: Godot 4 Vulkan & D3D12 startup paths.
//
// Sources:
// - Godot 4.x drivers/vulkan/rendering_device_driver_vulkan.cpp
// - Godot 4.x drivers/d3d12/rendering_device_driver_d3d12.cpp
// - tests/fixtures/logs/real-console-ultrapool-boot.log
// - tests/fixtures/logs/real-console-spirv-failure.log
#include "replay_common.h"

int _fltused = 1;

__attribute__((dllimport)) i32 GSTD vkCreateInstance(const void* ci, const void* alloc, void** inst);
__attribute__((dllimport)) void GSTD vkDestroyInstance(void* inst, const void* alloc);
__attribute__((dllimport)) i32 GSTD vkEnumeratePhysicalDevices(void* inst, u32* cnt, void** devs);
__attribute__((dllimport)) void GSTD vkGetPhysicalDeviceProperties(void* pd, void* props);
__attribute__((dllimport)) void GSTD vkGetPhysicalDeviceQueueFamilyProperties(void* pd, u32* cnt, void* props);
__attribute__((dllimport)) i32 GSTD vkGetPhysicalDeviceImageFormatProperties(
    void* pd, u32 fmt, u32 type, u32 tiling, u32 usage, u32 flags, void* out_props);
__attribute__((dllimport)) i32 GSTD vkCreateDevice(void* pd, const void* ci, const void* alloc, void** dev);
__attribute__((dllimport)) void GSTD vkDestroyDevice(void* dev, const void* alloc);
__attribute__((dllimport)) void GSTD vkGetDeviceQueue(void* dev, u32 fam, u32 idx, void** q);
__attribute__((dllimport)) i32 GSTD vkCreateWin32SurfaceKHR(void* inst, const void* ci, const void* alloc, u64* surf);
__attribute__((dllimport)) void GSTD vkDestroySurfaceKHR(void* inst, u64 surf, const void* alloc);
__attribute__((dllimport)) i32 GSTD vkCreateSwapchainKHR(void* dev, const void* ci, const void* alloc, u64* sc);
__attribute__((dllimport)) void GSTD vkDestroySwapchainKHR(void* dev, u64 sc, const void* alloc);
__attribute__((dllimport)) i32 GSTD vkAcquireNextImageKHR(void* dev, u64 sc, u64 timeout, u64 sem, u64 fence, u32* idx);
__attribute__((dllimport)) i32 GSTD vkQueuePresentKHR(void* q, const void* info);

__attribute__((dllimport)) i32 GSTD D3D12CreateDevice(void* adapter, u32 min_fl, const void* riid, void** out_dev);
__attribute__((dllimport)) i32 GSTD CoInitializeEx(void* reserved, u32 model);
__attribute__((dllimport)) void GSTD CoUninitialize(void);

static void zfill(void* p, u32 n) {
  volatile u8* b = (volatile u8*)p;
  for (u32 i = 0; i < n; ++i) b[i] = 0;
}

typedef struct {
  u32 sType; const void* pNext; u32 flags;
  const void* pApp; u32 layers; const void* pLayers; u32 exts; const void* pExts;
} vk_inst_ci;

typedef struct {
  u32 sType; const void* pNext; u32 flags;
  u32 fam; u32 count; const float* prio;
} vk_dq_ci;

typedef struct {
  u32 sType; const void* pNext; u32 flags;
  u32 qcnt; const vk_dq_ci* qs; u32 layers; const void* pLayers;
  u32 exts; const void* pExts; const void* feats;
} vk_dev_ci;

typedef struct {
  u32 sType; const void* pNext; u32 flags; void* hinst; void* hwnd;
} vk_w32_surf_ci;

typedef struct {
  u32 sType; const void* pNext; u32 flags; u64 surface;
  u32 minImg; u32 fmt; u32 cs; u32 w; u32 h; u32 layers; u32 usage;
  u32 share; u32 qcnt; const u32* qfams; u32 preXform; u32 alpha;
  u32 presentMode; u32 clipped; u64 oldSc;
} vk_sc_ci;

typedef struct {
  u32 sType; const void* pNext; u32 waitCnt; const u64* waits;
  u32 scCnt; const u64* scs; const u32* idxs; i32* results;
} vk_pres_info;

typedef struct { u32 type; i32 priority; u32 flags; u32 node_mask; } d12_qdesc;

u32 GSTD guest_main(u64 a, u64 b, u64 c) {
  (void)a; (void)b; (void)c;
  replay_begin("godot4_vulkan_d3d12");

  // 1. Vulkan instance + physical device + properties + queues
  vk_inst_ci ici;
  zfill(&ici, sizeof(ici));
  ici.sType = 1; // VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO
  void* inst = 0;
  i32 vr = vkCreateInstance(&ici, 0, &inst);
  u32 pd_cnt = 4;
  void* pds[4] = {0, 0, 0, 0};
  i32 er = (vr == 0 && inst) ? vkEnumeratePhysicalDevices(inst, &pd_cnt, pds) : -1;
  if (vr == 0 && er == 0 && pd_cnt >= 1 && pds[0]) {
    u8 props[1024];
    zfill(props, sizeof(props));
    vkGetPhysicalDeviceProperties(pds[0], props);
    u32 qcnt = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(pds[0], &qcnt, 0);
    if (qcnt >= 1) replay_pass("vk_instance_physdev", "vkCreateInstance -> EnumeratePhysicalDevices -> QueueFamilies");
    else replay_fail("vk_instance_physdev", "QueueFamilyCount == 0");
  } else {
    replay_fail_code("vk_instance_physdev", "vkCreateInstance/EnumeratePhysicalDevices failed", (u32)(vr ? vr : er));
  }

  // 2. Vulkan image format properties with TRANSFER_SRC + INPUT_ATTACHMENT
  if (pds[0]) {
    u8 img_props[48];
    zfill(img_props, sizeof(img_props));
    // VK_FORMAT_B8G8R8A8_UNORM=44, VK_IMAGE_TYPE_2D=1, VK_IMAGE_TILING_OPTIMAL=0
    // usage: TRANSFER_SRC(0x1)|COLOR_ATTACHMENT(0x10)|INPUT_ATTACHMENT(0x80) = 0x91
    i32 ifr = vkGetPhysicalDeviceImageFormatProperties(pds[0], 44, 1, 0, 0x91u, 0, img_props);
    if (ifr == 0) {
      replay_pass("vk_image_format_props", "vkGetPhysicalDeviceImageFormatProperties(TRANSFER_SRC|COLOR|INPUT)");
    } else {
      replay_xfail("vk_image_format_props", "vk-img-usage-gap",
                   "vkGetPhysicalDeviceImageFormatProperties rejected TRANSFER_SRC|INPUT_ATTACHMENT");
    }
  }

  // 3. Vulkan device + Win32 surface + swapchain + acquire + present
  if (inst && pds[0]) {
    float prio = 1.0f;
    vk_dq_ci qci;
    zfill(&qci, sizeof(qci));
    qci.sType = 2; qci.fam = 0; qci.count = 1; qci.prio = &prio;
    vk_dev_ci dci;
    zfill(&dci, sizeof(dci));
    dci.sType = 3; dci.qcnt = 1; dci.qs = &qci;
    void* vdev = 0;
    i32 dr = vkCreateDevice(pds[0], &dci, 0, &vdev);
    void* vq = 0;
    if (dr == 0 && vdev) vkGetDeviceQueue(vdev, 0, 0, &vq);

    vk_w32_surf_ci sci;
    zfill(&sci, sizeof(sci));
    sci.sType = 1000009000u; sci.hinst = (void*)0x1000; sci.hwnd = (void*)0x2000;
    u64 surf = 0;
    i32 sr = vkCreateWin32SurfaceKHR(inst, &sci, 0, &surf);

    vk_sc_ci scci;
    zfill(&scci, sizeof(scci));
    scci.sType = 1000001000u;
    scci.surface = surf;
    scci.minImg = 3; scci.fmt = 44; scci.w = 1920; scci.h = 1080;
    scci.layers = 1; scci.usage = 0x10; scci.preXform = 1; scci.alpha = 1; scci.presentMode = 2;
    u64 sc = 0;
    i32 scr = (dr == 0 && sr == 0 && vdev) ? vkCreateSwapchainKHR(vdev, &scci, 0, &sc) : -1;
    u32 img_idx = 0;
    i32 aqr = (scr == 0) ? vkAcquireNextImageKHR(vdev, sc, 0xFFFFFFFFFFFFFFFFULL, 0, 0, &img_idx) : -1;
    vk_pres_info pi;
    zfill(&pi, sizeof(pi));
    pi.sType = 1000001001u; pi.scCnt = 1; pi.scs = &sc; pi.idxs = &img_idx;
    i32 pr = (aqr == 0 && vq) ? vkQueuePresentKHR(vq, &pi) : -1;

    if (sc && vdev) vkDestroySwapchainKHR(vdev, sc, 0);
    if (surf) vkDestroySurfaceKHR(inst, surf, 0);
    if (vdev) vkDestroyDevice(vdev, 0);
    if (dr == 0 && sr == 0 && scr == 0 && aqr == 0 && pr == 0) {
      replay_pass("vk_swapchain_present", "vkCreateDevice -> Surface -> Swapchain -> Acquire -> Present");
    } else {
      replay_fail_code("vk_swapchain_present", "Vulkan WSI present sequence failed", (u32)(dr | sr | scr | aqr | pr));
    }
  }
  if (inst) vkDestroyInstance(inst, 0);

  // 4. Godot 4 D3D12 fallback path: device -> queue -> alloc -> cmdlist -> close -> execute
  void* d12 = 0;
  i32 hr12 = D3D12CreateDevice(0, 0xC000u, 0, &d12);
  if (hr12 == 0 && d12) {
    const void* const* dvt = *(const void* const**)d12;
    typedef i32 (GSTD* cq_fn)(void*, const d12_qdesc*, const void*, void**);
    typedef i32 (GSTD* ca_fn)(void*, u32, const void*, void**);
    typedef i32 (GSTD* cl_fn)(void*, u32, u32, void*, void*, const void*, void**);
    typedef i32 (GSTD* cf_fn)(void*, u64, u32, const void*, void**);
    typedef i32 (GSTD* close_fn)(void*);
    typedef void (GSTD* ecl_fn)(void*, u32, void* const*);

    d12_qdesc qd; zfill(&qd, sizeof(qd));
    void* q = 0; void* alloc = 0; void* list = 0; void* fence = 0;
    i32 hq = ((cq_fn)dvt[8])(d12, &qd, 0, &q);
    i32 ha = (hq == 0) ? ((ca_fn)dvt[9])(d12, 0, 0, &alloc) : -1;
    i32 hl = (ha == 0) ? ((cl_fn)dvt[12])(d12, 0, 0, alloc, 0, 0, &list) : -1;
    i32 hf = (hl == 0) ? ((cf_fn)dvt[36])(d12, 0, 0, 0, &fence) : -1;
    i32 hc = (hf == 0 && list) ? ((close_fn)(*(const void* const**)list)[9])(list) : -1;
    if (hc == 0 && q) {
      const void* const* qvt = *(const void* const**)q;
      ((ecl_fn)qvt[10])(q, 1, &list);
      replay_pass("d3d12_cmdlist_execute", "D3D12CreateDevice -> Queue -> Alloc -> List -> Close -> Execute");
    } else {
      replay_fail_code("d3d12_cmdlist_execute", "D3D12 command list setup failed", (u32)(hq | ha | hl | hf | hc));
    }
  } else {
    replay_fail_code("d3d12_cmdlist_execute", "D3D12CreateDevice failed", (u32)hr12);
  }

  // 5. COM STA init (WASAPI audio bootstrap seen in real-console-ultrapool-boot.log)
  i32 co = CoInitializeEx(0, 2 /*COINIT_APARTMENTTHREADED*/);
  if (co == 0 || co == 1) {
    CoUninitialize();
    replay_pass("com_sta_init", "CoInitializeEx(STA) + CoUninitialize");
  } else {
    replay_fail_code("com_sta_init", "CoInitializeEx failed", (u32)co);
  }

  return replay_end();
}
