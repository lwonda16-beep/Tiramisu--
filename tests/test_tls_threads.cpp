// tiramisu/tests/test_tls_threads.cpp
// Issue #26 regression: per-thread PE static TLS template initialization and
// TEB ThreadLocalStoragePointer / high-water-mark tracking for guest worker
// threads created through CreateThread and _beginthreadex.
#include "../src/trt/trt.h"
#include "../src/trt/images.h"

#include <atomic>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>

extern "C" {
void trt_bridge_boot(const trt_backend* be);
u64 TRT_STDCALL trt_CreateThread(void* attrs, void* stack_size, void* routine,
                                 void* param, u32 flags, u32* tid);
u32 TRT_STDCALL trt_WaitForSingleObject(u64 handle, u32 ms);
u32 TRT_STDCALL trt_WaitForMultipleObjects(u32 count, const u64* handles,
                                           bool wait_all, u32 ms);
u64 TRT_STDCALL trt_CreateEventW(void* attrs, bool manual, bool initial,
                                 const u16* name);
int TRT_STDCALL trt_SetEvent(u64 handle);
int TRT_STDCALL trt_CloseHandle(void* h);
}

namespace {

int g_failures = 0;
#define CHECK(cond, msg)                         \
  do {                                           \
    if (cond) {                                  \
      printf("  PASS %s\n", msg);                \
    } else {                                     \
      printf("  FAIL %s\n", msg);                \
      ++g_failures;                              \
    }                                            \
  } while (0)

void quiet_log(const char* s) { (void)s; }

alignas(4096) static u8 g_early_mem[0x4000];
alignas(4096) static u8 g_late_mem[0x4000];

void* fixed_alloc_early(size_t bytes, u64) {
  return bytes <= sizeof(g_early_mem) ? (void*)g_early_mem : nullptr;
}
void* fixed_alloc_late(size_t bytes, u64) {
  return bytes <= sizeof(g_late_mem) ? (void*)g_late_mem : nullptr;
}
int fixed_protect(void*, size_t, unsigned) { return 0; }
void fixed_release(void*, size_t) {}

std::vector<u8> build_tls_pe(u64 base_va, u32 raw_rva, const u8* raw,
                             u32 raw_len, u32 zero_fill, u32 dir_rva) {
  std::vector<u8> pe(0x3000, 0);
  pe[0] = 'M';
  pe[1] = 'Z';
  const u32 lfanew = 0x80u;
  memcpy(pe.data() + 0x3C, &lfanew, 4);
  memcpy(pe.data() + 0x80, "PE\0\0", 4);
  const u16 machine = 0x8664u, nsec = 1u, opt_sz = 240u, fchars = 0x0022u;
  memcpy(pe.data() + 0x84, &machine, 2);
  memcpy(pe.data() + 0x86, &nsec, 2);
  memcpy(pe.data() + 0x94, &opt_sz, 2);
  memcpy(pe.data() + 0x96, &fchars, 2);
  const u16 magic = 0x020bu, dll_ch = 0x0040u;
  const u32 sec_align = 0x1000u, file_align = 0x200u, sz_img = 0x4000u,
            sz_hdr = 0x400u, n_rva = 16u;
  memcpy(pe.data() + 0x98, &magic, 2);
  memcpy(pe.data() + 0x98 + 24, &base_va, 8);
  memcpy(pe.data() + 0x98 + 32, &sec_align, 4);
  memcpy(pe.data() + 0x98 + 36, &file_align, 4);
  memcpy(pe.data() + 0x98 + 56, &sz_img, 4);
  memcpy(pe.data() + 0x98 + 60, &sz_hdr, 4);
  memcpy(pe.data() + 0x98 + 70, &dll_ch, 2);
  memcpy(pe.data() + 0x98 + 108, &n_rva, 4);
  const size_t sh_off = 0x98 + 240;
  memcpy(pe.data() + sh_off, ".data\0\0", 8);
  const u32 vsize = 0x2000u, vaddr = 0x1000u, rsize = 0x2000u, roff = 0x400u,
            sch = 0xC0000040u;
  memcpy(pe.data() + sh_off + 8, &vsize, 4);
  memcpy(pe.data() + sh_off + 12, &vaddr, 4);
  memcpy(pe.data() + sh_off + 16, &rsize, 4);
  memcpy(pe.data() + sh_off + 20, &roff, 4);
  memcpy(pe.data() + sh_off + 36, &sch, 4);
  const u32 dir_sz = 40u;
  memcpy(pe.data() + 0x98 + 112 + 9 * 8, &dir_rva, 4);
  memcpy(pe.data() + 0x98 + 112 + 9 * 8 + 4, &dir_sz, 4);
  const u64 start_va = base_va + raw_rva;
  const u64 end_va = start_va + raw_len;
  const u64 index_va = base_va + 0x1880u;
  const u64 callbacks_va = 0;
  const size_t dir_off = 0x400u + (dir_rva - 0x1000u);
  memcpy(pe.data() + dir_off + 0, &start_va, 8);
  memcpy(pe.data() + dir_off + 8, &end_va, 8);
  memcpy(pe.data() + dir_off + 16, &index_va, 8);
  memcpy(pe.data() + dir_off + 24, &callbacks_va, 8);
  memcpy(pe.data() + dir_off + 32, &zero_fill, 4);
  const size_t raw_off = 0x400u + (raw_rva - 0x1000u);
  memcpy(pe.data() + raw_off, raw, raw_len);
  return pe;
}

struct WorkerCtx {
  u32 index;
  u32 raw_len;
  u32 total_size;
  u8 expected[16];
  u32 early_index;
  u32 early_raw_len;
  u32 early_total_size;
  u8 early_expected[16];
  u32 early_ok;
  u64 ready_ev;
  u64 go_ev;
  u64 wrote_ev;
  u64 finish_ev;
  u32 teb_ok;
  u32 initial_ok;
  u8 initial[16];
  u32 zero_ok;
  u32 after_ok;
  u8 marker;
};

u64 TRT_GUEST_ABI tls_worker(u64 param) {
  WorkerCtx* c = reinterpret_cast<WorkerCtx*>(param);
  trt_SetEvent(c->ready_ev);
  trt_WaitForSingleObject(c->go_ev, 5000);

  void** arr = nullptr;
#if defined(__x86_64__)
  asm volatile("movq %%gs:0x58, %0" : "=r"(arr));
#endif
  void** api_arr = trt_guest_tls_array();
  c->teb_ok = (arr && arr == api_arr) ? 1u : 0u;
  if (arr && c->early_raw_len) {
    const u8* eb = reinterpret_cast<const u8*>(arr[c->early_index]);
    c->early_ok =
        eb && memcmp(eb, c->early_expected, c->early_raw_len) == 0 &&
                eb[c->early_raw_len] == 0
            ? 1u
            : 0u;
  }
  u8* block = arr ? reinterpret_cast<u8*>(arr[c->index]) : nullptr;
  if (block) {
    const u32 n = c->raw_len <= sizeof(c->initial) ? c->raw_len
                                                  : (u32)sizeof(c->initial);
    memcpy(c->initial, block, n);
    c->initial_ok = 1;
    c->zero_ok = 1;
    for (u32 i = c->raw_len; i < c->total_size; ++i) {
      if (block[i] != 0) {
        c->zero_ok = 0;
        break;
      }
    }
    // Touch the last byte of the block: a truncated allocation or missing
    // zero-fill sizing would corrupt the heap here.
    block[0] = c->marker;
    block[c->total_size - 1] = c->marker;
    c->after_ok = (block[0] == c->marker &&
                   block[c->total_size - 1] == c->marker)
                      ? 1u
                      : 0u;
  }
  trt_SetEvent(c->wrote_ev);
  trt_WaitForSingleObject(c->finish_ev, 5000);
  // Read back after the peer thread has also written its own block.
  c->after_ok = c->after_ok && block && block[0] == c->marker &&
                block[c->total_size - 1] == c->marker;
  return 0;
}

}  // namespace

int main() {
  setvbuf(stdout, nullptr, _IONBF, 0);
  printf("tiramisu TLS/thread template regression suite\n");

  trt_backend early_be = {&fixed_alloc_early, &fixed_protect, &fixed_release,
                          &quiet_log, nullptr};
  trt_backend late_be = {&fixed_alloc_late, &fixed_protect, &fixed_release,
                         &quiet_log, nullptr};
  trt_resolver rs = {nullptr, [](void*, const char*, const char*, u16) -> void* {
                        return (void*)(uintptr_t)0x1000;
                      }};
  trt_bridge_boot(&early_be);

  // ---- early PE with a static TLS template (raw bytes + zero fill) ----
  const u8 early_raw[12] = {0x11, 0x22, 0x33, 0x44, 0x55, 0x66,
                            0x77, 0x88, 0x99, 0xaa, 0xbb, 0xcc};
  auto early_pe = build_tls_pe((u64)(uintptr_t)g_early_mem, 0x1900u, early_raw,
                               sizeof(early_raw), 4u, 0x1800u);
  trt_image* early_img = nullptr;
  const int early_rc = trt_map_pe(&early_be, &rs, early_pe.data(),
                                  early_pe.size(), &early_img);
  CHECK(early_rc == TRT_OK && early_img && early_img->tls_template_slot == 1,
        "PE64 with TLS template maps and registers static TLS index 0");
  if (!early_img) return 1;
  const u32 early_index = early_img->tls_template_slot - 1;

  // ---- pre-existing workers created via CreateThread and _beginthreadex ----
  using beginthreadex_t = u64(TRT_GUEST_ABI*)(void*, u32, void*, void*, u32,
                                              u32*);
  auto beginthreadex = reinterpret_cast<beginthreadex_t>(
      trt_resolve_module(nullptr, "msvcrt.dll", "_beginthreadex", 0));
  CHECK(beginthreadex != nullptr,
        "msvcrt!_beginthreadex resolves to the engine thread bridge");

  WorkerCtx w1{}, w2{};
  w1.marker = 0xA1;
  w2.marker = 0xB2;
  w1.ready_ev = trt_CreateEventW(nullptr, true, false, nullptr);
  w1.go_ev = trt_CreateEventW(nullptr, true, false, nullptr);
  w1.wrote_ev = trt_CreateEventW(nullptr, true, false, nullptr);
  w1.finish_ev = trt_CreateEventW(nullptr, true, false, nullptr);
  w2.ready_ev = trt_CreateEventW(nullptr, true, false, nullptr);
  w2.go_ev = trt_CreateEventW(nullptr, true, false, nullptr);
  w2.wrote_ev = trt_CreateEventW(nullptr, true, false, nullptr);
  w2.finish_ev = trt_CreateEventW(nullptr, true, false, nullptr);
  const u64 th1 = trt_CreateThread(nullptr, nullptr, (void*)&tls_worker, &w1,
                                   0, nullptr);
  const u64 th2 = beginthreadex
                      ? beginthreadex(nullptr, 0, (void*)&tls_worker, &w2, 0,
                                      nullptr)
                      : 0;
  CHECK(th1 && th2,
        "CreateThread and _beginthreadex spawn guest worker threads");
  CHECK(trt_WaitForSingleObject(w1.ready_ev, 5000) == 0 &&
            trt_WaitForSingleObject(w2.ready_ev, 5000) == 0,
        "workers enter guest code before the late TLS template loads");

  // Advance the global static-TLS high-water mark past the initial 512-slot
  // capacity while both workers are live and parked inside guest calls.
  for (int i = 0; i < 520; ++i) {
    u32 filler = 0;
    trt_guest_tls_register(nullptr, 0, 1, &filler);
  }

  // ---- late loaded PE bumps the high-water mark past the old array cap ----
  const u8 late_raw[12] = {0xDE, 0xAD, 0xBE, 0xEF, 0x01, 0x02,
                           0x03, 0x04, 0x05, 0x06, 0x07, 0x08};
  auto late_pe = build_tls_pe((u64)(uintptr_t)g_late_mem, 0x1900u, late_raw,
                              sizeof(late_raw), 4u, 0x1800u);
  trt_image* late_img = nullptr;
  const int late_rc = trt_map_pe(&late_be, &rs, late_pe.data(), late_pe.size(),
                                 &late_img);
  CHECK(late_rc == TRT_OK && late_img && late_img->tls_template_slot != 0,
        "late PE64 TLS template loads after workers exist");
  if (!late_img) return 1;
  const u32 late_index = late_img->tls_template_slot - 1;
  const bool high_slot = late_index >= 512u;
  CHECK(high_slot,
        "late TLS index exceeds the initial 512-slot high-water capacity");

  w1.index = w2.index = late_index;
  w1.raw_len = w2.raw_len = sizeof(late_raw);
  w1.total_size = w2.total_size = sizeof(late_raw) + 4u;
  memcpy(w1.expected, late_raw, sizeof(late_raw));
  memcpy(w2.expected, late_raw, sizeof(late_raw));
  w1.early_index = w2.early_index = early_index;
  w1.early_raw_len = w2.early_raw_len = sizeof(early_raw);
  w1.early_total_size = w2.early_total_size = sizeof(early_raw) + 4u;
  memcpy(w1.early_expected, early_raw, sizeof(early_raw));
  memcpy(w2.early_expected, early_raw, sizeof(early_raw));
  trt_SetEvent(w1.go_ev);
  trt_SetEvent(w2.go_ev);
  CHECK(trt_WaitForSingleObject(w1.wrote_ev, 5000) == 0 &&
            trt_WaitForSingleObject(w2.wrote_ev, 5000) == 0,
        "parked workers observe late TLS template without leaving guest code");
  trt_SetEvent(w1.finish_ev);
  trt_SetEvent(w2.finish_ev);
  const u64 both[2] = {th1, th2};
  CHECK(trt_WaitForMultipleObjects(2, both, true, 5000) == 0,
        "worker threads exit cleanly after TLS template broadcast");
  CHECK(w1.teb_ok && w2.teb_ok,
        "gs:[0x58] ThreadLocalStoragePointer matches the grown per-thread array");
  CHECK(w1.initial_ok && w2.initial_ok &&
            memcmp(w1.initial, late_raw, sizeof(late_raw)) == 0 &&
            memcmp(w2.initial, late_raw, sizeof(late_raw)) == 0,
        "late TLS block is copied from the PE template bytes on every thread");
  CHECK(w1.early_ok && w2.early_ok,
        "pre-existing early template survives late slots-array growth");
  CHECK(w1.zero_ok && w2.zero_ok,
        "late TLS block zero-fill region is initialized to zero");
  CHECK(w1.after_ok && w2.after_ok,
        "per-thread TLS blocks stay isolated and survive full-block writes");

  // ---- a thread created after the late template sees it from entry ----
  WorkerCtx w3{};
  w3.marker = 0xC3;
  w3.index = late_index;
  w3.raw_len = sizeof(late_raw);
  w3.total_size = sizeof(late_raw) + 4u;
  memcpy(w3.expected, late_raw, sizeof(late_raw));
  w3.early_index = early_index;
  w3.early_raw_len = sizeof(early_raw);
  w3.early_total_size = sizeof(early_raw) + 4u;
  memcpy(w3.early_expected, early_raw, sizeof(early_raw));
  w3.ready_ev = trt_CreateEventW(nullptr, true, false, nullptr);
  w3.go_ev = trt_CreateEventW(nullptr, true, true, nullptr);
  w3.wrote_ev = trt_CreateEventW(nullptr, true, false, nullptr);
  w3.finish_ev = trt_CreateEventW(nullptr, true, true, nullptr);
  const u64 th3 = beginthreadex
                      ? beginthreadex(nullptr, 0, (void*)&tls_worker, &w3, 0,
                                      nullptr)
                      : 0;
  CHECK(th3 && trt_WaitForSingleObject(th3, 5000) == 0 &&
            w3.teb_ok && w3.initial_ok && w3.zero_ok && w3.after_ok &&
            w3.early_ok &&
            memcmp(w3.initial, late_raw, sizeof(late_raw)) == 0,
        "new _beginthreadex worker gets the high-index TLS template at entry");

  // ---- raw_size > total_size must clamp, never overrun the block ----
  {
    const u8 oversize_raw[16] = {1, 2, 3, 4, 5, 6, 7, 8,
                                 9, 10, 11, 12, 13, 14, 15, 16};
    u32 idx = 0;
    CHECK(trt_guest_tls_register(oversize_raw, sizeof(oversize_raw), 8u,
                                 &idx) == 0,
          "oversized raw template registers without heap overrun");
    void** arr = trt_guest_tls_array();
    const u8* blk = arr ? reinterpret_cast<const u8*>(arr[idx]) : nullptr;
    CHECK(blk && memcmp(blk, oversize_raw, 8) == 0,
          "raw template copy is clamped to the declared total block size");
  }

  CHECK(early_index < late_index,
        "static TLS indices advance monotonically across PE loads");

  if (beginthreadex && th1 && th2 && th3) {
    trt_CloseHandle((void*)(uintptr_t)th1);
    trt_CloseHandle((void*)(uintptr_t)th2);
    trt_CloseHandle((void*)(uintptr_t)th3);
  }
  trt_CloseHandle((void*)(uintptr_t)w1.ready_ev);
  trt_CloseHandle((void*)(uintptr_t)w1.go_ev);
  trt_CloseHandle((void*)(uintptr_t)w1.wrote_ev);
  trt_CloseHandle((void*)(uintptr_t)w1.finish_ev);
  trt_CloseHandle((void*)(uintptr_t)w2.ready_ev);
  trt_CloseHandle((void*)(uintptr_t)w2.go_ev);
  trt_CloseHandle((void*)(uintptr_t)w2.wrote_ev);
  trt_CloseHandle((void*)(uintptr_t)w2.finish_ev);
  trt_CloseHandle((void*)(uintptr_t)w3.ready_ev);
  trt_CloseHandle((void*)(uintptr_t)w3.go_ev);
  trt_CloseHandle((void*)(uintptr_t)w3.wrote_ev);
  trt_CloseHandle((void*)(uintptr_t)w3.finish_ev);
  trt_unmap(&early_be, early_img);
  trt_unmap(&late_be, late_img);

  printf("%s: %d failure(s)\n", g_failures ? "FAIL" : "ALL PASS", g_failures);
  return g_failures ? 1 : 0;
}
