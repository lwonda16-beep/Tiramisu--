// tiramisu/tests/test_wx_jit.cpp
// Offline regression suite for W^X two-phase JIT write-back demotion:
//   1. RW -> RX (exec) -> RW (write-back on same 4KB page) -> RX (re-exec)
//   2. Multi-page slab isolation (4KB page-granular promote/demote)
//   3. Multi-threaded concurrent execute + write-back on the same 4KB page
//   4. FlushInstructionCache upfront promotion while preserving jit_rwx
//   5. Guest VirtualProtect transitions (RWX arming; explicit RX/RO disarming)
//   6. Non-RWX access violations (plain RX, RO, NOACCESS) reach guest VEH unchanged
//   7. Same-page self-write livelock guard + thrash-window detection
#include "../src/trt/trt.h"
#include "../src/trt/bridge_mem.h"

#include <atomic>
#include <pthread.h>
#include <setjmp.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <ucontext.h>
#include <unistd.h>

extern "C" {
void* TRT_STDCALL trt_VirtualAlloc(void* addr, u64 size, u32 type, u32 prot);
int   TRT_STDCALL trt_VirtualFree(void* addr, u64 size, u32 type);
int   TRT_STDCALL trt_VirtualProtect(void* addr, u64 size, u32 prot, u32* old_prot);
u64   TRT_STDCALL trt_VirtualQuery(const void* addr, void* mbi, u64 len);
int   TRT_STDCALL trt_FlushInstructionCache(void* proc, const void* addr, u64 size);
void* TRT_STDCALL trt_AddVectoredExceptionHandler(u32 first, void* handler);
u32   TRT_STDCALL trt_RemoveVectoredExceptionHandler(void* handle);
void  trt_va_forget_all(void);
}

namespace {

int g_pass = 0;
int g_fail = 0;

#define CHECK(cond, msg)                                         do {                                                             if (cond) {                                                      ++g_pass;                                                      printf("  PASS %s\n", msg);                                 } else {                                                         ++g_fail;                                                      printf("  FAIL %s\n", msg);                                 }                                                            } while (0)

struct mbi64 {
  u64 BaseAddress;
  u64 AllocationBase;
  u32 AllocationProtect;
  u16 PartitionId;
  u16 _pad;
  u64 RegionSize;
  u32 State;
  u32 Protect;
  u32 Type;
  u32 _pad2;
};

struct trt_ex_record_view {
  u32 code;
  u32 flags;
  u64 record;
  u64 address;
  u32 num_params;
  u32 pad;
  u64 info[15];
};

struct trt_ex_pointers_view {
  u64 exception_record;
  u64 context_record;
};

std::atomic<bool> g_deny_rwx{true};

void* test_alloc(size_t bytes, u64 preferred_base) {
  (void)preferred_base;
  void* p = mmap(nullptr, bytes, PROT_READ | PROT_WRITE,
                 MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
  return (p == MAP_FAILED) ? nullptr : p;
}

int test_protect(void* base, size_t bytes, unsigned prot) {
  // Simulate Xbox UWP AppContainer W^X policy: deny simultaneous W+X.
  if (g_deny_rwx.load(std::memory_order_relaxed) &&
      (prot & TRT_PROT_W) && (prot & TRT_PROT_X)) {
    return -1;
  }
  int mp = 0;
  if (prot & TRT_PROT_R) mp |= PROT_READ;
  if (prot & TRT_PROT_W) mp |= PROT_WRITE;
  if (prot & TRT_PROT_X) mp |= PROT_EXEC;
  const uintptr_t b = (uintptr_t)base & ~(uintptr_t)4095ULL;
  const size_t len = (((uintptr_t)base + bytes - b) + 4095ULL) & ~(size_t)4095ULL;
  return mprotect((void*)b, len, mp);
}

void test_release(void* base, size_t bytes) {
  if (base && bytes) munmap(base, bytes);
}

void test_log(const char* line) {
  (void)line;
}

int test_reg_unwind(void*, const void*, u32) { return 0; }

thread_local sigjmp_buf t_av_jmp;
thread_local volatile sig_atomic_t t_av_armed = 0;
thread_local u64 t_av_addr = 0;
thread_local u32 t_av_access = 0;

void wx_sigsegv_handler(int sig, siginfo_t* si, void* uctx) {
  if (trt_dispatch_hw_fault(sig, si, uctx)) return;
  if (t_av_armed) {
    t_av_armed = 0;
    t_av_addr = (u64)(uintptr_t)si->si_addr;
    const ucontext_t* uc = (const ucontext_t*)uctx;
    const u64 err = (u64)uc->uc_mcontext.gregs[REG_ERR];
    t_av_access = (err & 16u) ? 8u : ((err & 2u) ? 1u : 0u);
    siglongjmp(t_av_jmp, 1);
  }
  _exit(91);
}

// Emit x86-64: mov eax, imm32; ret
void emit_ret_imm32(u8* dst, u32 val) {
  dst[0] = 0xB8u;
  memcpy(dst + 1, &val, 4);
  dst[5] = 0xC3u;
}

// Emit x86-64 (Win64 & SysV compatible: uses rdi on SysV or rcx on Win64;
// we call via Win64 ABI or simple no-arg / 1-arg):
// mov dword ptr [rdi], 0x12345678; xor eax, eax; ret
// Encoding: C7 07 78 56 34 12 31 C0 C3
void emit_write_rdi(u8* dst) {
  static const u8 k_code[] = {
      0xC7, 0x07, 0x78, 0x56, 0x34, 0x12,  // mov dword ptr [rdi], 0x12345678
      0x31, 0xC0,                          // xor eax, eax
      0xC3                                 // ret
  };
  memcpy(dst, k_code, sizeof(k_code));
}

// Emit x86-64 same-page self-write:
// lea rax, [rip + 0x100]; mov byte ptr [rax], 0x55; xor eax, eax; ret
// Encoding: 48 8D 05 00 01 00 00  C6 00 55  31 C0  C3
void emit_same_page_self_write(u8* dst) {
  static const u8 k_code[] = {
      0x48, 0x8D, 0x05, 0x00, 0x01, 0x00, 0x00,  // lea rax, [rip + 0x100]
      0xC6, 0x00, 0x55,                          // mov byte ptr [rax], 0x55
      0x31, 0xC0,                                // xor eax, eax
      0xC3                                       // ret
  };
  memcpy(dst, k_code, sizeof(k_code));
}

// Guest VEH state for real-AV verification
std::atomic<int> g_veh_hits{0};
std::atomic<u32> g_veh_last_code{0};
std::atomic<u64> g_veh_last_access{0};
std::atomic<u64> g_veh_last_addr{0};
u32 g_veh_scratch_sink = 0;

// Win64 ABI VEH callback (rcx = EXCEPTION_POINTERS*)
// Redirects RDI (offset 0xA8 in Win64 CONTEXT) to &g_veh_scratch_sink and
// returns EXCEPTION_CONTINUE_EXECUTION (-1).
i32 TRT_GUEST_ABI test_guest_veh(void* ep_v) {
  auto* ep = (trt_ex_pointers_view*)ep_v;
  auto* ex = (trt_ex_record_view*)(uintptr_t)ep->exception_record;
  u8* ctx = (u8*)(uintptr_t)ep->context_record;
  g_veh_hits.fetch_add(1, std::memory_order_relaxed);
  g_veh_last_code.store(ex->code, std::memory_order_relaxed);
  if (ex->num_params >= 2) {
    g_veh_last_access.store(ex->info[0], std::memory_order_relaxed);
    g_veh_last_addr.store(ex->info[1], std::memory_order_relaxed);
  }
  // Win64 CONTEXT Rdi offset = 0xB0; redirect write target to writable sink
  // so the faulting instruction retires cleanly and returns to caller.
  u64 sink = (u64)(uintptr_t)&g_veh_scratch_sink;
  memcpy(ctx + 0xB0, &sink, sizeof(sink));
  return -1;  // EXCEPTION_CONTINUE_EXECUTION
}

// ---- Test 1: Single-thread JIT emit -> exec -> overwrite -> exec ----
void test_single_thread_roundtrip() {
  u8* p = (u8*)trt_VirtualAlloc(nullptr, 4096, 0x3000u, 0x40u /*RWX*/);
  CHECK(p != nullptr, "1.1 VirtualAlloc(RWX) succeeds under W^X fallback");
  if (!p) return;

  mbi64 m{};
  trt_VirtualQuery(p, &m, sizeof(m));
  CHECK(m.Protect == 0x04u, "1.2 initial protection is PAGE_READWRITE (armed pending_rx)");

  emit_ret_imm32(p, 42);
  using fn_t = u32 (*)(void);
  const u32 r1 = ((fn_t)p)();
  CHECK(r1 == 42u, "1.3 first exec promotes RW->RX and returns 42");

  trt_VirtualQuery(p, &m, sizeof(m));
  CHECK(m.Protect == 0x20u, "1.4 VirtualQuery shows PAGE_EXECUTE_READ after promote");

  // Overwrite stub #1 in place and emit stub #2 at +64 on the SAME 4KB page
  emit_ret_imm32(p, 1337);
  emit_ret_imm32(p + 64, 77);
  trt_VirtualQuery(p, &m, sizeof(m));
  CHECK(m.Protect == 0x04u, "1.5 write fault demoted RX->RW and re-armed pending_rx");

  const u32 r2 = ((fn_t)p)();
  const u32 r3 = ((fn_t)(p + 64))();
  CHECK(r2 == 1337u, "1.6 re-exec overwritten stub #1 returns 1337");
  CHECK(r3 == 77u, "1.7 exec new stub #2 on same page returns 77");

  // Third cycle
  emit_ret_imm32(p, 9001);
  const u32 r4 = ((fn_t)p)();
  CHECK(r4 == 9001u, "1.8 third write->exec cycle returns 9001");

  trt_VirtualFree(p, 0, 0x8000u);
}

// ---- Test 2: Multi-page slab isolation (4KB granularity) ----
void test_multipage_granularity() {
  u8* slab = (u8*)trt_VirtualAlloc(nullptr, 8192, 0x3000u, 0x40u /*RWX*/);
  CHECK(slab != nullptr, "2.1 VirtualAlloc(8KB RWX) succeeds");
  if (!slab) return;

  u8* pg0 = slab;
  u8* pg1 = slab + 4096;
  emit_ret_imm32(pg0, 11);
  emit_ret_imm32(pg1, 22);

  using fn_t = u32 (*)(void);
  CHECK(((fn_t)pg0)() == 11u, "2.2 exec page 0 returns 11");

  mbi64 m0{}, m1{};
  trt_VirtualQuery(pg0, &m0, sizeof(m0));
  trt_VirtualQuery(pg1, &m1, sizeof(m1));
  CHECK(m0.Protect == 0x20u && m1.Protect == 0x04u,
        "2.3 promoting page 0 leaves page 1 RW (page-granular)");

  CHECK(((fn_t)pg1)() == 22u, "2.4 exec page 1 returns 22");

  // Overwrite page 0: page 0 demotes to RW, page 1 MUST remain RX
  emit_ret_imm32(pg0, 33);
  trt_VirtualQuery(pg0, &m0, sizeof(m0));
  trt_VirtualQuery(pg1, &m1, sizeof(m1));
  CHECK(m0.Protect == 0x04u && m1.Protect == 0x20u,
        "2.5 demoting page 0 leaves page 1 RX (page-granular)");
  CHECK(((fn_t)pg0)() == 33u && ((fn_t)pg1)() == 22u,
        "2.6 both pages execute expected values after independent demote");

  trt_VirtualFree(slab, 0, 0x8000u);
}

// ---- Test 3: Multi-threaded concurrent execute + write-back on same page ----
struct mt_ctx {
  u8* page;
  std::atomic<bool> stop{false};
  std::atomic<int> exec_ok{0};
  std::atomic<int> exec_bad{0};
  std::atomic<int> write_ok{0};
};

void* mt_exec_worker(void* arg) {
  mt_ctx* c = (mt_ctx*)arg;
  using fn_t = u32 (*)(void);
  fn_t f0 = (fn_t)(c->page);
  for (int i = 0; i < 400 && !c->stop.load(std::memory_order_relaxed); ++i) {
    const u32 v = f0();
    if (v == 100u)
      c->exec_ok.fetch_add(1, std::memory_order_relaxed);
    else
      c->exec_bad.fetch_add(1, std::memory_order_relaxed);
  }
  return nullptr;
}

void* mt_writer_worker(void* arg) {
  mt_ctx* c = (mt_ctx*)arg;
  using fn_t = u32 (*)(void);
  // Repeatedly emit new stubs into slots +64..+256 on the SAME 4KB page
  // while executor threads are concurrently running offset +0.
  for (u32 i = 0; i < 120; ++i) {
    u8* slot = c->page + 64 + ((i & 3u) * 32u);
    const u32 want = 500u + i;
    emit_ret_imm32(slot, want);
    const u32 got = ((fn_t)slot)();
    if (got == want)
      c->write_ok.fetch_add(1, std::memory_order_relaxed);
  }
  return nullptr;
}

void test_multithreaded_wx() {
  u8* p = (u8*)trt_VirtualAlloc(nullptr, 4096, 0x3000u, 0x40u /*RWX*/);
  CHECK(p != nullptr, "3.1 MT VirtualAlloc(RWX) succeeds");
  if (!p) return;

  emit_ret_imm32(p, 100);
  mt_ctx ctx{};
  ctx.page = p;

  pthread_t t_exec1, t_exec2, t_write;
  pthread_create(&t_exec1, nullptr, mt_exec_worker, &ctx);
  pthread_create(&t_exec2, nullptr, mt_exec_worker, &ctx);
  pthread_create(&t_write, nullptr, mt_writer_worker, &ctx);

  pthread_join(t_write, nullptr);
  pthread_join(t_exec1, nullptr);
  pthread_join(t_exec2, nullptr);

  CHECK(ctx.exec_bad.load() == 0 && ctx.exec_ok.load() == 800,
        "3.2 MT executor threads ran 800/800 calls cleanly during concurrent writes");
  CHECK(ctx.write_ok.load() == 120,
        "3.3 MT writer thread completed 120/120 write-back + exec cycles on same page");

  trt_VirtualFree(p, 0, 0x8000u);
}

// ---- Test 4: FlushInstructionCache honors promotion & preserves jit_rwx ----
void test_flush_icache() {
  u8* p = (u8*)trt_VirtualAlloc(nullptr, 4096, 0x3000u, 0x40u /*RWX*/);
  CHECK(p != nullptr, "4.1 FlushInstructionCache test alloc succeeds");
  if (!p) return;

  emit_ret_imm32(p, 314);
  CHECK(trt_FlushInstructionCache(nullptr, p, 4096) == 1,
        "4.2 FlushInstructionCache succeeds");

  mbi64 m{};
  trt_VirtualQuery(p, &m, sizeof(m));
  CHECK(m.Protect == 0x20u,
        "4.3 FlushInstructionCache promoted page to RX upfront");

  using fn_t = u32 (*)(void);
  CHECK(((fn_t)p)() == 314u, "4.4 exec after FlushInstructionCache returns 314");

  // Write again without VirtualProtect -> must still demote (jit_rwx preserved!)
  emit_ret_imm32(p, 271);
  trt_VirtualQuery(p, &m, sizeof(m));
  CHECK(m.Protect == 0x04u,
        "4.5 write after FlushInstructionCache still demotes RX->RW");

  CHECK(trt_FlushInstructionCache(nullptr, p, 4096) == 1,
        "4.6 second FlushInstructionCache re-promotes");
  CHECK(((fn_t)p)() == 271u,
        "4.7 exec after second FlushInstructionCache returns 271");

  trt_VirtualFree(p, 0, 0x8000u);
}

// ---- Test 5: Guest VirtualProtect transitions ----
void test_virtual_protect() {
  u8* p = (u8*)trt_VirtualAlloc(nullptr, 4096, 0x3000u, 0x04u /*RW*/);
  CHECK(p != nullptr, "5.1 VirtualAlloc(RW) succeeds");
  if (!p) return;

  emit_ret_imm32(p, 501);
  u32 oldp = 0;
  CHECK(trt_VirtualProtect(p, 4096, 0x40u /*RWX*/, &oldp) == 1,
        "5.2 VirtualProtect(RW->RWX) succeeds via W^X fallback");

  using fn_t = u32 (*)(void);
  CHECK(((fn_t)p)() == 501u, "5.3 exec after VirtualProtect(RWX) returns 501");

  emit_ret_imm32(p, 502);
  CHECK(((fn_t)p)() == 502u, "5.4 write-back demote works for VirtualProtect(RWX) page");

  // Now guest explicitly locks page down to PAGE_EXECUTE_READ (0x20).
  // jit_rwx MUST be cleared so a subsequent write faults!
  CHECK(trt_VirtualProtect(p, 4096, 0x20u /*RX*/, &oldp) == 1,
        "5.5 guest VirtualProtect(->RX) succeeds");
  CHECK(trt_va_try_demote_rw((u64)(uintptr_t)p) == 0,
        "5.6 trt_va_try_demote_rw refuses page after explicit VirtualProtect(RX)");

  bool faulted = false;
  if (sigsetjmp(t_av_jmp, 1) == 0) {
    t_av_armed = 1;
    volatile u8* vp = (volatile u8*)p;
    vp[0] = 0x90u;
    t_av_armed = 0;
  } else {
    faulted = true;
  }
  CHECK(faulted && t_av_access == 1u,
        "5.7 write to explicitly VirtualProtect(RX) page faults as real write AV");

  trt_VirtualFree(p, 0, 0x8000u);
}

// ---- Test 6: Real AV on non-RWX pages reaches guest VEH unchanged ----
void test_real_av_reaches_guest_veh() {
  // Allocate a guest code page (RWX) that performs a write to [rdi].
  // Because it is in g_va, is_guest_exec_pc(rip) is true, so real AVs
  // thrown by it are dispatched to the guest VEH chain!
  u8* code = (u8*)trt_VirtualAlloc(nullptr, 4096, 0x3000u, 0x40u /*RWX*/);
  u8* plain_rx = (u8*)trt_VirtualAlloc(nullptr, 4096, 0x3000u, 0x20u /*RX*/);
  u8* plain_ro = (u8*)trt_VirtualAlloc(nullptr, 4096, 0x3000u, 0x02u /*RO*/);
  u8* plain_na = (u8*)trt_VirtualAlloc(nullptr, 4096, 0x3000u, 0x01u /*NOACCESS*/);
  CHECK(code && plain_rx && plain_ro && plain_na,
        "6.1 allocated guest writer stub + plain RX/RO/NOACCESS pages");
  if (!code || !plain_rx || !plain_ro || !plain_na) return;

  emit_write_rdi(code);
  void* veh_handle = trt_AddVectoredExceptionHandler(1, (void*)&test_guest_veh);
  CHECK(veh_handle != nullptr, "6.2 registered guest VEH");

  using writer_fn = u32 (*)(u32*);
  writer_fn do_write = (writer_fn)code;

  // 6a: Write to plain PAGE_EXECUTE_READ -> must NOT demote, must hit guest VEH
  g_veh_hits.store(0);
  g_veh_scratch_sink = 0;
  do_write((u32*)plain_rx);
  CHECK(g_veh_hits.load() == 1 &&
            g_veh_last_code.load() == 0xC0000005u &&
            g_veh_last_access.load() == 1u &&
            g_veh_last_addr.load() == (u64)(uintptr_t)plain_rx &&
            g_veh_scratch_sink == 0x12345678u,
        "6.3 write AV on plain RX page reaches guest VEH unchanged");

  // 6b: Write to PAGE_READONLY -> must hit guest VEH
  g_veh_hits.store(0);
  g_veh_scratch_sink = 0;
  do_write((u32*)plain_ro);
  CHECK(g_veh_hits.load() == 1 &&
            g_veh_last_code.load() == 0xC0000005u &&
            g_veh_last_access.load() == 1u &&
            g_veh_last_addr.load() == (u64)(uintptr_t)plain_ro &&
            g_veh_scratch_sink == 0x12345678u,
        "6.4 write AV on PAGE_READONLY reaches guest VEH unchanged");

  // 6c: Write to PAGE_NOACCESS -> must hit guest VEH
  g_veh_hits.store(0);
  g_veh_scratch_sink = 0;
  do_write((u32*)plain_na);
  CHECK(g_veh_hits.load() == 1 &&
            g_veh_last_code.load() == 0xC0000005u &&
            g_veh_last_access.load() == 1u &&
            g_veh_last_addr.load() == (u64)(uintptr_t)plain_na &&
            g_veh_scratch_sink == 0x12345678u,
        "6.5 write AV on PAGE_NOACCESS reaches guest VEH unchanged");

  trt_RemoveVectoredExceptionHandler(veh_handle);
  trt_VirtualFree(plain_na, 0, 0x8000u);
  trt_VirtualFree(plain_ro, 0, 0x8000u);
  trt_VirtualFree(plain_rx, 0, 0x8000u);
  trt_VirtualFree(code, 0, 0x8000u);
}

// ---- Test 7: Same-page self-write livelock guard & thrash detection ----
void test_livelock_and_thrash() {
  u8* p = (u8*)trt_VirtualAlloc(nullptr, 4096, 0x3000u, 0x40u /*RWX*/);
  CHECK(p != nullptr, "7.1 livelock/thrash page alloc succeeds");
  if (!p) return;

  // 7a: Same-page self-write must NOT livelock: must fail visibly to fault handler
  emit_same_page_self_write(p);
  bool self_write_faulted = false;
  if (sigsetjmp(t_av_jmp, 1) == 0) {
    t_av_armed = 1;
    ((u32 (*)(void))p)();
    t_av_armed = 0;
  } else {
    self_write_faulted = true;
  }
  CHECK(self_write_faulted && t_av_access == 1u,
        "7.2 same-page self-write under W^X refuses to livelock and faults visibly");

  // 7b: Rapid ping-pong (>= 64 flips in 100ms) triggers thrash counter & completes
  u64 p0 = 0, d0 = 0, t0 = 0;
  trt_va_wx_stats(&p0, &d0, &t0);
  using fn_t = u32 (*)(void);
  for (u32 i = 0; i < 40; ++i) {
    emit_ret_imm32(p, 700u + i);
    const u32 got = ((fn_t)p)();
    if (got != 700u + i) {
      CHECK(false, "7.3 ping-pong loop returned wrong value");
      break;
    }
  }
  u64 p1 = 0, d1 = 0, t1 = 0;
  trt_va_wx_stats(&p1, &d1, &t1);
  CHECK(p1 > p0 && d1 > d0 && t1 > t0,
        "7.3 rapid ping-pong completes cleanly and trips thrash detector");

  trt_VirtualFree(p, 0, 0x8000u);
}

}  // namespace

int main() {
  trt_backend be{};
  be.alloc = test_alloc;
  be.protect = test_protect;
  be.release = test_release;
  be.log = test_log;
  be.register_unwind = test_reg_unwind;
  trt_bridge_boot(&be);

  struct sigaction sa{}, old_sa{};
  sa.sa_sigaction = wx_sigsegv_handler;
  sigemptyset(&sa.sa_mask);
  sa.sa_flags = SA_SIGINFO | SA_NODEFER;
  sigaction(SIGSEGV, &sa, &old_sa);

  printf("=== test_wx_jit: W^X JIT write-back demotion suite ===\n");
  test_single_thread_roundtrip();
  test_multipage_granularity();
  test_multithreaded_wx();
  test_flush_icache();
  test_virtual_protect();
  test_real_av_reaches_guest_veh();
  test_livelock_and_thrash();

  sigaction(SIGSEGV, &old_sa, nullptr);
  trt_va_forget_all();

  printf("test_wx_jit: %d passed, %d failed\n", g_pass, g_fail);
  return g_fail ? 1 : 0;
}
