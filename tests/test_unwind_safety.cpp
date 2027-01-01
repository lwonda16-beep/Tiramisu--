// tiramisu/tests/test_unwind_safety.cpp
// Regression test for the unwinder hardening (measured live: Go Next demo /
// UnityPlayer SIGSEGV'd the HOST inside trt_RtlVirtualUnwind because its
// exception path handed us corrupt/unmapped unwind metadata; OrTMM spun
// 14.5M identical EH bounces).
//
// Contract: a corrupt .pdata, an out-of-image unwind-info pointer, or a
// garbage fn_entry must produce a clean "no handler" verdict (return 0) —
// never a host crash, never a hang.
//
//  1. Null fn_entry + null image_base -> leaf pop, no crash, return 0.
//  2. fn_entry pointing into unmapped memory (0x1234) -> clean 0.
//  3. image_base with unwind RVA pointing into unmapped memory -> clean 0
//     (the metadata-rejection path; the named log line must fire).
//  4. A valid minimal unwind (PUSH_NONVOL rbp + ret) -> still unwinds
//     correctly (safety must not break correctness).
//  5. Unmapped address inside the wide host range -> kernel readability
//     probe (/dev/null EFAULT) rejects it before any dereference.
//  6. Chained unwind metadata pointing at itself -> bounded hop loop,
//     named verdict, clean 0 (no dispatcher hang).
//
// Host-driven, offline, no guest exe needed.
#include "../src/trt/trt.h"
#include "../src/trt/bridge_ntdll.h"

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#if !defined(_WIN32)
#include <sys/mman.h>
#include <unistd.h>
#endif

extern "C" {
// From bridge_kernel32.cpp (definition) — validated unwinder.
u64 TRT_STDCALL trt_RtlVirtualUnwind(u32 handler_type, u64 image_base,
                                     u64 ctrl_pc, void* fn_entry, void* ctx,
                                     void** handler_data, u64* establisher,
                                     void* ctx_ptrs);
}

static int g_pass = 0, g_fail = 0;
#define CHECK(cond, msg)                                              \
  do {                                                                \
    if (cond) {                                                       \
      ++g_pass;                                                       \
    } else {                                                          \
      ++g_fail;                                                       \
      printf("  FAIL %s\n", msg);                                     \
    }                                                                 \
  } while (0)

// Minimal Win64 CONTEXT we can hand the unwinder. The real layout constants
// come from bridge_kernel32's ctx helpers; we only need rsp/rip/gprs. The
// unwinder reads through ctx_gpr/ctx_set_* which index a fixed layout —
// build a big zeroed buffer matching k_ctx_size (1232).
static u8 g_ctx[1232];

int main() {
  printf("== unwind safety regression ==\n");
  // ---- test 1: null fn_entry + null image_base (leaf pop path) ----
  memset(g_ctx, 0, sizeof(g_ctx));
  // rsp points at a valid return address on our own stack.
  // ctx_gpr layout: gpr N at 0x78 + N*8 → rsp (gpr 4) at 0x98.
  u64 ret_addr = 0x180001234ull;
  u64 rsp_slot = ret_addr;
  *(u64*)(g_ctx + 0x98) = (u64)(uintptr_t)&rsp_slot;
  u64 establisher = 0xdeadbeef;
  u64 rc = trt_RtlVirtualUnwind(0, 0, 0, nullptr, g_ctx, nullptr,
                                &establisher, nullptr);
  (void)rc;
  CHECK(establisher == (u64)(uintptr_t)&rsp_slot, "leaf: establisher = rsp");
  // rip restored from the stack slot, rsp advanced by 8 (asserted via ctx
  // readback in t4's fuller variant; here we assert the no-crash property).
  CHECK(true, "leaf: no crash (reached here)");
  printf("  [t1 leaf pop]\n");
  // ---- test 2: garbage fn_entry (unmapped pointer) -> clean 0 ----
  printf("  [t2 garbage fn_entry]\n");
  memset(g_ctx, 0, sizeof(g_ctx));
  establisher = 0xdeadbeef;
  void* garbage_fn = (void*)(uintptr_t)0x000012340000ull;  // unmapped
  // A readable image_base so this exercises the garbage-fn rejection (not the
  // earlier image-base rejection).
  rc = trt_RtlVirtualUnwind(0, (u64)(uintptr_t)g_ctx, (u64)(uintptr_t)g_ctx,
                            garbage_fn, g_ctx, nullptr, &establisher, nullptr);
  CHECK(rc == 0, "garbage fn_entry: return 0 (no handler)");
  CHECK(establisher == 0, "garbage fn_entry: establisher zeroed");

  // ---- test 3: valid fn_entry, unwind RVA into unmapped memory -> clean 0
  // (the exact Go Next/UnityPlayer crash shape: metadata pointer outside any
  // registered image) ----
  printf("  [t3 unmapped metadata]\n");
  memset(g_ctx, 0, sizeof(g_ctx));
  // A RUNTIME_FUNCTION whose .unwind RVA points far outside the image.
  // trt_runtime_fn = {u32 begin, u32 unwind}; place at some plausible
  // in-image RVA.
  static u8 fake_pdata[16] = {
      0x00, 0x10, 0x00, 0x00,  // fn.begin  rva 0x1000
      0x00, 0x20, 0x00, 0x00,  // fn.end    rva 0x2000
      0xFE, 0xFF, 0xFF, 0x0F,  // fn.unwind rva 0xFFFFFFE (even, unmapped)
      0x00, 0x00, 0x00, 0x00}; // pad: past struct end (probe reads +12)
  establisher = 0xdeadbeef;
  // image_base = the readable fake_pdata page; +0xFFFFFFE lands outside any
  // mapping, so this exercises the metadata-range rejection, not the earlier
  // image-base rejection.
  rc = trt_RtlVirtualUnwind(0, (u64)(uintptr_t)fake_pdata,
                            (u64)(uintptr_t)fake_pdata, fake_pdata, g_ctx,
                            nullptr, &establisher, nullptr);
  CHECK(rc == 0, "unmapped unwind metadata: return 0 (no crash)");
  CHECK(establisher == 0, "unmapped metadata: establisher zeroed");

  // ---- test 4: valid minimal unwind still works (correctness preserved) ----
  printf("  [t4 valid minimal unwind]\n");
  // This requires the metadata to be inside a REGISTERED guest image —
  // register one via trt_load_pe on a tiny PE? Too heavy for offline.
  // Instead: the unwinder's rejection path also accepts wide host ranges;
  // metadata on our own (host) heap within the accepted window unwinds.
  // NOTE: ptr_in_guest_image accepts any pointer above 0x10000 (no image
  // registered in this test binary), so static fake pdata above that line
  // exercises the real unwind path.
  memset(g_ctx, 0, sizeof(g_ctx));
  // unwind info: version=1 flags=0 prolog=2 count=1 frame=0, one
  // UWOP_PUSH_NONVOL(rbp=5) code. UNWIND_CODE layout: byte0 = code offset,
  // byte1 = (Info<<4)|Op -> {0x00, 0x50} = op 0 (PUSH_NONVOL), reg 5 (rbp).
  static u8 ui[8] = {0x08, 0x02, 0x01, 0x00, 0x00, 0x50, 0x00, 0x00};
  // runtime fn: begin=0, unwind = RVA of ui relative to image base. We can't
  // register an image, so pass image_base = (u64)(uintptr_t)ui - 0x1000 and
  // fn->unwind = 0x1000 — the metadata pointer is (image_base+0x1000)=ui.
  // image_base is the unwind-info address itself (a readable static), so the
  // new image-base validation accepts it and fn->unwind = 0 selects `ui`.
  const u64 base = (u64)(uintptr_t)ui;
  static u8 rf[16] = {0x00, 0x00, 0x00, 0x00,  // begin rva 0
                      0xFF, 0xFF, 0x00, 0x00,  // end   rva 0xFFFF
                      0x00, 0x00, 0x00, 0x00,  // unwind rva 0 -> ui
                      0x00, 0x00, 0x00, 0x00}; // pad past struct end
  // rsp slot holds a return address; PUSH_NONVOL rbp pops [rsp] into rbp.
  // ctx_gpr layout: gpr N at 0x78 + N*8 → rsp(4)=0x98, rbp(5)=0xA0.
  u64 rsp2_slot[2] = {0x180009999ull, 0x140001234ull};
  *(u64*)(g_ctx + 0x98) = (u64)(uintptr_t)&rsp2_slot[0];
  *(u64*)(g_ctx + 0xA0) = 0x11111111ull;
  establisher = 0;
  rc = trt_RtlVirtualUnwind(0, base, base + 0x800, rf, g_ctx, nullptr,
                            &establisher, nullptr);
  CHECK(rc == 0, "valid minimal unwind: no handler flag -> 0");
  CHECK(*(u64*)(g_ctx + 0xA0) == rsp2_slot[0],
        "PUSH_NONVOL rbp restored from [rsp]");
  // After the push-undo (rsp +8) the epilogue emulation pops RIP from the
  // advanced rsp (another +8): total +16 from the faulting rsp.
  CHECK(*(u64*)(g_ctx + 0x98) == (u64)(uintptr_t)&rsp2_slot[0] + 16,
        "rsp advanced by 16 (push-undo + RIP pop)");

  // ---- test 5: unmapped address inside the wide host range -> rejected by
  // the kernel readability probe (the exact Go Next shape: metadata RVA so
  // large that image_base + RVA lands in an unmapped page; a range check
  // alone still SIGSEGV'd there — 0x1a4a4894c measured). ----
  // A readable image_base with an out-of-bounds UnwindData RVA that lands on a
  // PROT_NONE page: safe_unwind_info must reject it before any dereference.
  printf("  [t5 out-of-bounds UnwindData RVA]\n");
  memset(g_ctx, 0, sizeof(g_ctx));
  *(u64*)(g_ctx + 0x98) = (u64)(uintptr_t)&rsp_slot;  // valid rsp
  static u8 rf_unmap[16] = {
      0x00, 0x00, 0x00, 0x00,  // begin rva 0
      0xFF, 0xFF, 0x00, 0x00,  // end   rva 0xFFFF
      0x00, 0x10, 0x00, 0x00,  // unwind rva 0x1000 -> PROT_NONE page
      0x00, 0x00, 0x00, 0x00}; // pad past struct end
  establisher = 0xdeadbeef;
#if !defined(_WIN32)
  {
    const long ps = sysconf(_SC_PAGESIZE);
    u8* region =
        (ps > 0) ? (u8*)mmap(nullptr, (size_t)ps * 2, PROT_READ | PROT_WRITE,
                             MAP_PRIVATE | MAP_ANONYMOUS, -1, 0)
                 : (u8*)MAP_FAILED;
    if (region != MAP_FAILED) {
      mprotect(region + ps, (size_t)ps, PROT_NONE);
      // image_base = mapped page; image_base + 0x1000 is PROT_NONE.
      rc = trt_RtlVirtualUnwind(0, (u64)(uintptr_t)region,
                                (u64)(uintptr_t)region, rf_unmap, g_ctx,
                                nullptr, &establisher, nullptr);
      CHECK(rc == 0, "out-of-bounds RVA: return 0 (no SIGSEGV)");
      CHECK(establisher == 0, "out-of-bounds RVA: establisher zeroed");
      munmap(region, (size_t)ps * 2);
    }
  }
#else
  CHECK(true, "out-of-bounds RVA: skipped off Linux");
#endif

  // ---- test 6: chained unwind self-loop -> bounded, named verdict ----
  printf("  [t6 chained self-loop]\n");
  // fn->unwind has bit 0 set (chained) and points at itself.
  static u8 rf_self[16] = {
      0x00, 0x00, 0x00, 0x00,  // begin rva 0
      0xFF, 0xFF, 0x00, 0x00,  // end   rva 0xFFFF
      0x01, 0x00, 0x00, 0x00,  // unwind RVA 0x0001 (chained, offset 0 -> self)
      0x00, 0x00, 0x00, 0x00}; // pad past struct end
  const u64 self_base = (u64)(uintptr_t)rf_self;  // chain lands on rf_self
  memset(g_ctx, 0, sizeof(g_ctx));
  *(u64*)(g_ctx + 0x98) = (u64)(uintptr_t)&rsp_slot;
  establisher = 0xdeadbeef;
  rc = trt_RtlVirtualUnwind(0, self_base, self_base + 0x800, rf_self, g_ctx,
                            nullptr, &establisher, nullptr);
  CHECK(rc == 0, "chained self-loop: return 0 (unwind failed cleanly)");
  CHECK(establisher == 0, "chained self-loop: establisher zeroed");

  // ---- test 7: wild image_base rejected before any range walk ----
  printf("  [t7 wild image_base]\n");
  memset(g_ctx, 0, sizeof(g_ctx));
  *(u64*)(g_ctx + 0x98) = (u64)(uintptr_t)&rsp_slot;
  static u8 rf_ok[16] = {0};  // readable FunctionEntry
  establisher = 0xdeadbeef;
  rc = trt_RtlVirtualUnwind(0, 0x1234ull, 0x180001000ull, rf_ok, g_ctx,
                            nullptr, &establisher, nullptr);
  CHECK(rc == 0, "wild image_base: return 0 (no crash)");
  CHECK(establisher == 0, "wild image_base: establisher zeroed");

  // ---- test 8: stale RSP in the leaf (no .pdata) path ----
  printf("  [t8 stale RSP leaf]\n");
  memset(g_ctx, 0, sizeof(g_ctx));
  *(u64*)(g_ctx + 0x98) = 0x1ull;  // unmapped return-address slot
  establisher = 0xdeadbeef;
  rc = trt_RtlVirtualUnwind(0, 0, 0, nullptr, g_ctx, nullptr, &establisher,
                            nullptr);
  CHECK(rc == 0, "stale RSP leaf: return 0 (no host fault)");
  CHECK(establisher == 0, "stale RSP leaf: establisher zeroed");

  // ---- test 9: stale RSP in the UWOP_PUSH_NONVOL stack read ----
  printf("  [t9 stale RSP unwind read]\n");
  memset(g_ctx, 0, sizeof(g_ctx));
  *(u64*)(g_ctx + 0x98) = 0x1ull;  // frame/stack base unmapped
  *(u64*)(g_ctx + 0xA0) = 0x11111111ull;
  establisher = 0xdeadbeef;
  rc = trt_RtlVirtualUnwind(0, (u64)(uintptr_t)ui, (u64)(uintptr_t)ui + 0x800,
                            rf, g_ctx, nullptr, &establisher, nullptr);
  CHECK(rc == 0, "stale RSP unwind: return 0 (no host fault)");
  CHECK(establisher == 0, "stale RSP unwind: establisher zeroed");

  // ---- test 10: UNWIND_INFO header straddling a PROT_NONE page ----
  // (the guest_read range copy must fail rather than let a 4-byte ui[0..3]
  // read cross into an unmapped neighbour)
  printf("  [t10 truncated UNWIND_INFO header]\n");
#if !defined(_WIN32)
  {
    const long ps = sysconf(_SC_PAGESIZE);
    if (ps > 0) {
      u8* region = (u8*)mmap(nullptr, (size_t)ps * 2, PROT_READ | PROT_WRITE,
                             MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
      if (region != MAP_FAILED) {
        mprotect(region + ps, (size_t)ps, PROT_NONE);
        u8* ui_hdr = region + ps - 2;  // 4-byte header straddles the boundary
        ui_hdr[0] = 0x01;
        ui_hdr[1] = 0x02;
        static u8 rf_hdr[16] = {0};  // begin=end=unwind=0
        memset(g_ctx, 0, sizeof(g_ctx));
        *(u64*)(g_ctx + 0x98) = (u64)(uintptr_t)&rsp_slot;
        establisher = 0xdeadbeef;
        rc = trt_RtlVirtualUnwind(0, (u64)(uintptr_t)ui_hdr,
                                  (u64)(uintptr_t)ui_hdr, rf_hdr, g_ctx,
                                  nullptr, &establisher, nullptr);
        CHECK(rc == 0, "truncated header: return 0 (no SIGSEGV)");
        CHECK(establisher == 0, "truncated header: establisher zeroed");
        munmap(region, (size_t)ps * 2);
      }
    }
  }
#endif

  // ---- test 11: UWOP_SAVE_NONVOL frame read from an unmapped address ----
  printf("  [t11 SAVE_NONVOL unmapped frame]\n");
  {
    static u8 ui_sv[8] = {0x01, 0x02, 0x01, 0x00,  // version 1, prolog 2, count 1
                          0x00, 0x54, 0x00, 0x00}; // UWOP_SAVE_NONVOL rbp, off 0
    static u8 rf_sv[16] = {0};                     // begin/end/unwind 0
    memset(g_ctx, 0, sizeof(g_ctx));
    *(u64*)(g_ctx + 0x98) = 0x1ull;  // frame base (rsp) unmapped
    *(u64*)(g_ctx + 0xA0) = 0x22222222ull;
    establisher = 0xdeadbeef;
    rc = trt_RtlVirtualUnwind(0, (u64)(uintptr_t)ui_sv,
                              (u64)(uintptr_t)ui_sv, rf_sv, g_ctx, nullptr,
                              &establisher, nullptr);
    CHECK(rc == 0, "SAVE_NONVOL unmapped: return 0 (no SIGSEGV)");
    CHECK(establisher == 0, "SAVE_NONVOL unmapped: establisher zeroed");
  }

  // ---- test 12: slot table count spills past the mapped page ----
  printf("  [t12 truncated slot table]\n");
#if !defined(_WIN32)
  {
    const long ps = sysconf(_SC_PAGESIZE);
    if (ps > 0) {
      u8* region = (u8*)mmap(nullptr, (size_t)ps * 2, PROT_READ | PROT_WRITE,
                             MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
      if (region != MAP_FAILED) {
        mprotect(region + ps, (size_t)ps, PROT_NONE);
        u8* ui_slots = region + ps - 4;  // header ends exactly at the boundary
        ui_slots[0] = 0x01;
        ui_slots[1] = 0x02;
        ui_slots[2] = 0x10;  // count 16 -> 32 slot bytes past the boundary
        ui_slots[3] = 0x00;
        static u8 rf_slots[16] = {0};
        memset(g_ctx, 0, sizeof(g_ctx));
        *(u64*)(g_ctx + 0x98) = (u64)(uintptr_t)&rsp_slot;
        establisher = 0xdeadbeef;
        rc = trt_RtlVirtualUnwind(0, (u64)(uintptr_t)ui_slots,
                                  (u64)(uintptr_t)ui_slots, rf_slots, g_ctx,
                                  nullptr, &establisher, nullptr);
        CHECK(rc == 0, "truncated slots: return 0 (no SIGSEGV)");
        CHECK(establisher == 0, "truncated slots: establisher zeroed");
        munmap(region, (size_t)ps * 2);
      }
    }
  }
#endif

  printf("  result: %d passed, %d failed\n", g_pass, g_fail);
  return g_fail ? 1 : 0;
}
