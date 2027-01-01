// tiramisu/tests/test_bridge.cpp
// PE64 vectored exception handling for HotSpot-style PAGE_NOACCESS safepoint
// polling and implicit null-check traps: accurate EXCEPTION_POINTERS fields,
// CONTEXT register round-trip, modified Rip continuation, re-armed polling
// pages, nested handler faults, ordering/removal, and honest unhandled faults.
#include "../src/trt/trt.h"

#include <errno.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <ucontext.h>
#include <unistd.h>

extern "C" {
void* TRT_STDCALL trt_VirtualAlloc(void* addr, u64 bytes, u32 type, u32 prot);
int TRT_STDCALL trt_VirtualProtect(void* addr, u64 bytes, u32 prot, u32* oldp);
int TRT_STDCALL trt_VirtualFree(void* addr, u64 bytes, u32 type);
void* TRT_STDCALL trt_AddVectoredExceptionHandler(u32 first, void* handler);
u32 TRT_STDCALL trt_RemoveVectoredExceptionHandler(void* handle);
u32 TRT_STDCALL trt_GetLastError(void);
int trt_dispatch_hw_fault(int sig, void* siginfo, void* ucontext);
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

void* mmap_alloc(size_t bytes, u64 preferred) {
  (void)preferred;
  void* p = mmap(nullptr, bytes, PROT_READ | PROT_WRITE,
                 MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
  return p == MAP_FAILED ? nullptr : p;
}
int mmap_protect(void* base, size_t bytes, unsigned prot) {
  int p = 0;
  if (prot & TRT_PROT_R) p |= PROT_READ;
  if (prot & TRT_PROT_W) p |= PROT_WRITE;
  if (prot & TRT_PROT_X) p |= PROT_EXEC;
  const uintptr_t a = (uintptr_t)base;
  const uintptr_t page = a & ~(uintptr_t)4095ULL;
  const size_t len =
      (((size_t)(a - page) + bytes) + 4095ULL) & ~(size_t)4095ULL;
  return mprotect((void*)page, len, p) == 0 ? 0 : -1;
}
void mmap_free(void* base, size_t bytes) {
  if (base) munmap(base, bytes);
}
void quiet_log(const char*) {}

constexpr u64 kPollPattern = 0x5A5A5A5A5A5A5A5Aull;
constexpr u64 kMagicRbx = 0x1122334455667788ull;
constexpr u64 kMagicR12 = 0x99AABBCCDDEEFF00ull;
constexpr u32 kGprRcx = 0xCAFEBABEu;
constexpr u32 kPollRedirectResult = 0x33445566u;
constexpr u32 kNullReadResult = 0x11112222u;
constexpr u32 kNullWriteResult = 0x55667788u;
constexpr u32 kExecResult = 0x778899AAu;
constexpr u32 kGprResult = kGprRcx;

enum Mode : u32 {
  MODE_NONE = 0,
  MODE_POLL_REDIRECT,
  MODE_NULL_READ,
  MODE_NULL_WRITE,
  MODE_GPR,
  MODE_EXEC,
  MODE_REARM,
  MODE_NESTED,
  MODE_ORDER,
  MODE_UNHANDLED,
};

struct Captured {
  u32 code, flags, nparams;
  u64 record, address, info0, info1;
  u64 rip, rax, rcx, rbx, rsp, r12, eflags, ctxflags;
};

static u64 g_jit = 0;
static u64 g_poll_page = 0;
static u64 g_exec_page = 0;
static u64 g_nested_page = 0;
static u64 g_rec_null = 0;
static u64 g_rec_poll = 0;
static u64 g_rec_write = 0;
static u64 g_rec_exec = 0;
static u64 g_rec_gpr = 0;
static u64 g_rec_nested = 0;

static volatile u32 g_mode = MODE_NONE;
static volatile u32 g_handled = 0;
static volatile u32 g_vp_failed = 0;
static volatile u32 g_gpr_ok = 0;
static volatile u32 g_gpr_seen = 0;
static volatile Captured g_cap{};
static volatile u32 g_nested_stage = 0;
static volatile u32 g_nested_outer = 0;
static volatile u32 g_nested_inner = 0;
static volatile u32 g_nested_value = 0xFFFFFFFFu;
static volatile u32 g_order_n = 0;
static volatile u32 g_order_trace[8] = {};

static u64 ctx_rip(const u8* c) { u64 v; memcpy(&v, c + 0xF8, 8); return v; }
static u64 ctx_gpr(const u8* c, unsigned reg) {
  u64 v = 0;
  if (reg < 16) memcpy(&v, c + 0x78 + reg * 8, 8);
  return v;
}
static void ctx_set_rip(u8* c, u64 v) { memcpy(c + 0xF8, &v, 8); }
static void ctx_set_gpr(u8* c, unsigned reg, u64 v) {
  if (reg < 16) memcpy(c + 0x78 + reg * 8, &v, 8);
}

static void capture(u8* rec, const u8* ctx) {
  u32 code = 0, flags = 0, nparams = 0;
  u64 record = 0, address = 0, info0 = 0, info1 = 0, ctxflags = 0, eflags = 0;
  memcpy(&code, rec + 0, 4);
  memcpy(&flags, rec + 4, 4);
  memcpy(&record, rec + 8, 8);
  memcpy(&address, rec + 16, 8);
  memcpy(&nparams, rec + 24, 4);
  memcpy(&info0, rec + 32, 8);
  memcpy(&info1, rec + 40, 8);
  memcpy(&ctxflags, ctx + 0x30, 4);
  memcpy(&eflags, ctx + 0x44, 4);
  g_cap.code = code;
  g_cap.flags = flags;
  g_cap.record = record;
  g_cap.address = address;
  g_cap.nparams = nparams;
  g_cap.info0 = info0;
  g_cap.info1 = info1;
  g_cap.ctxflags = ctxflags;
  g_cap.eflags = eflags;
  g_cap.rip = ctx_rip(ctx);
  g_cap.rax = ctx_gpr(ctx, 0);
  g_cap.rcx = ctx_gpr(ctx, 1);
  g_cap.rbx = ctx_gpr(ctx, 3);
  g_cap.rsp = ctx_gpr(ctx, 4);
  g_cap.r12 = ctx_gpr(ctx, 12);
}

static i32 TRT_GUEST_ABI guest_veh(void* epv) {
  u8* ep = (u8*)epv;
  u8* rec = *(u8**)ep;
  u8* ctx = *(u8**)(ep + 8);
  capture(rec, ctx);
  const u32 mode = g_mode;
  const u32 code = g_cap.code;
  const u64 info0 = g_cap.info0;
  const u64 info1 = g_cap.info1;

  if (mode == MODE_REARM) {
    if (code == 0xC0000005u && info1 == g_poll_page && info0 == 0) {
      u32 old = 0;
      if (!trt_VirtualProtect((void*)(uintptr_t)g_poll_page, 4096, 0x04u, &old))
        g_vp_failed = 1;
      memcpy((void*)(uintptr_t)g_poll_page, &kPollPattern, sizeof(kPollPattern));
      g_handled = g_handled + 1;
      return -1;  // unchanged Rip/Rsp: page repair is the progress
    }
    return 0;
  }
  if (mode == MODE_POLL_REDIRECT) {
    if (code == 0xC0000005u && info1 == g_poll_page && info0 == 0) {
      ctx_set_rip(ctx, g_rec_poll);
      g_handled = g_handled + 1;
      return -1;
    }
    return 0;
  }
  if (mode == MODE_NULL_READ) {
    if (code == 0xC0000005u && info1 == 0 && info0 == 0) {
      ctx_set_rip(ctx, g_rec_null);
      g_handled = g_handled + 1;
      return -1;
    }
    return 0;
  }
  if (mode == MODE_NULL_WRITE) {
    if (code == 0xC0000005u && info1 == 0 && info0 == 1) {
      ctx_set_rip(ctx, g_rec_write);
      g_handled = g_handled + 1;
      return -1;
    }
    return 0;
  }
  if (mode == MODE_GPR) {
    if (code == 0xC0000005u && info1 == g_poll_page && info0 == 0) {
      g_gpr_seen = 1;
      const u64 rdx = ctx_gpr(ctx, 2);
      const u64 r10 = ctx_gpr(ctx, 10);
      const u64 rax = ctx_gpr(ctx, 0);
      const u32 eflags = (u32)(ctx[0x44] | (ctx[0x45] << 8) | (ctx[0x46] << 16));
      g_gpr_ok = (rdx == kMagicRbx && r10 == kMagicR12 && rax == g_poll_page &&
                  (eflags & 0x200u) != 0) ? 1u : 0u;
      ctx_set_gpr(ctx, 1, kGprRcx);
      ctx_set_rip(ctx, g_rec_gpr);
      g_handled = g_handled + 1;
      return -1;
    }
    return 0;
  }
  if (mode == MODE_EXEC) {
    if (code == 0xC0000005u && info0 == 8 && info1 == g_exec_page) {
      ctx_set_rip(ctx, g_rec_exec);
      g_handled = g_handled + 1;
      return -1;
    }
    return 0;
  }
  if (mode == MODE_NESTED) {
    if (g_nested_stage == 1 && code == 0xC0000005u && info1 == g_nested_page) {
      u32 old = 0;
      if (!trt_VirtualProtect((void*)(uintptr_t)g_nested_page, 4096, 0x04u, &old))
        g_vp_failed = 1;
      g_nested_inner = g_nested_inner + 1;
      return -1;
    }
    if (g_nested_stage == 0 && code == 0xC0000005u && info1 == g_poll_page &&
        info0 == 0) {
      g_nested_outer = g_nested_outer + 1;
      g_nested_stage = 1;
      const volatile u8* p = (const volatile u8*)(uintptr_t)g_nested_page;
      g_nested_value = *p;
      g_nested_stage = 2;
      ctx_set_rip(ctx, g_rec_nested);
      g_handled = g_handled + 1;
      return -1;
    }
    return 0;
  }
  if (mode == MODE_ORDER) {
    if (code == 0xC0000005u && info1 == 0 && info0 == 0) {
      ctx_set_rip(ctx, g_rec_null);
      g_handled = g_handled + 1;
      return -1;
    }
    return 0;
  }
  return 0;
}

static i32 TRT_GUEST_ABI veh_order_first(void* epv) {
  (void)epv;
  const u32 n = g_order_n;
  if (n < 8) g_order_trace[n] = 1;
  g_order_n = n + 1;
  return 0;
}
static i32 TRT_GUEST_ABI veh_order_tail(void* epv) {
  const u32 n = g_order_n;
  if (n < 8) g_order_trace[n] = 2;
  g_order_n = n + 1;
  return guest_veh(epv);
}
static i32 TRT_GUEST_ABI veh_unhandled(void* epv) {
  (void)epv;
  return 0;
}

static void test_sig_handler(int sig, siginfo_t* si, void* uc) {
  if (trt_dispatch_hw_fault(sig, si, uc)) return;
  static const char msg[] = "test_bridge: unhandled fault escaped\n";
  ssize_t w = write(2, msg, sizeof(msg) - 1);
  (void)w;
  _exit(127);
}

static void unhandled_sig_handler(int sig, siginfo_t* si, void* uc) {
  if (trt_dispatch_hw_fault(sig, si, uc)) return;
  struct sigaction dfl{};
  dfl.sa_handler = SIG_DFL;
  sigemptyset(&dfl.sa_mask);
  sigaction(sig, &dfl, nullptr);
}

static void emit_mov_r64_imm(u8* p, size_t* n, unsigned reg, u64 imm) {
  if (reg == 0) {
    p[(*n)++] = 0x48;
    p[(*n)++] = 0xB8;
  } else if (reg == 2) {
    p[(*n)++] = 0x48;
    p[(*n)++] = 0xBA;
  } else {
    p[(*n)++] = 0x49;
    p[(*n)++] = 0xBA;  // R10
  }
  memcpy(p + *n, &imm, 8);
  *n += 8;
}
static void emit_mov_eax_imm(u8* p, size_t* n, u32 imm) {
  p[(*n)++] = 0xB8;
  memcpy(p + *n, &imm, 4);
  *n += 4;
}

}  // namespace

int main() {
  setvbuf(stdout, nullptr, _IONBF, 0);
  printf("tiramisu bridge VEH safepoint / null-check suite\n");

  trt_backend be{mmap_alloc, mmap_protect, mmap_free, quiet_log, nullptr};
  trt_bridge_boot(&be);
  trt_bridge_register_kernel32();

  // One JIT region: page0 code, page1 polling/safepoint page, page2 execute
  // fault target. Initially RW so all code bytes can be written.
  u8* jit = (u8*)trt_VirtualAlloc(nullptr, 12288, 0x3000u, 0x04u);
  CHECK(jit != nullptr, "VirtualAlloc 3-page guest JIT region");
  if (!jit) {
    printf("RESULT: FAIL (%d failed)\n", g_failures);
    return 1;
  }
  g_jit = (u64)(uintptr_t)jit;
  g_poll_page = g_jit + 4096;
  g_exec_page = g_jit + 8192;

  // page0 offsets
  // 0x00: xor eax,eax; mov eax,[rax]; ret       (implicit null read)
  jit[0] = 0x31; jit[1] = 0xC0; jit[2] = 0x8B; jit[3] = 0x00; jit[4] = 0xC3;
  // 0x10: xor eax,eax; mov [rax],ecx; ret       (null write)
  jit[0x10] = 0x31; jit[0x11] = 0xC0; jit[0x12] = 0x89; jit[0x13] = 0x08;
  jit[0x14] = 0xC3;
  // 0x20: mov rax,poll; mov eax,[rax]; ret      (safepoint poll read)
  {
    size_t n = 0x20;
    emit_mov_r64_imm(jit, &n, 0, g_poll_page);
    jit[n++] = 0x8B; jit[n++] = 0x00; jit[n++] = 0xC3;
  }
  // 0x40: mov rbx,kMagicRbx; mov r12,kMagicR12; mov rax,poll; mov eax,[rax]
  {
    size_t n = 0x40;
    emit_mov_r64_imm(jit, &n, 2, kMagicRbx);
    emit_mov_r64_imm(jit, &n, 10, kMagicR12);
    emit_mov_r64_imm(jit, &n, 0, g_poll_page);
    jit[n++] = 0x8B; jit[n++] = 0x00;  // fault at jit+0x60
  }
  // recovery stubs
  g_rec_gpr = g_jit + 0x80;
  jit[0x80] = 0x89; jit[0x81] = 0xC8; jit[0x82] = 0xC3;  // mov eax,ecx; ret
  g_rec_null = g_jit + 0x90;
  {
    size_t n = 0x90;
    emit_mov_eax_imm(jit, &n, kNullReadResult);
    jit[n++] = 0xC3;
  }
  g_rec_poll = g_jit + 0xA0;
  {
    size_t n = 0xA0;
    emit_mov_eax_imm(jit, &n, kPollRedirectResult);
    jit[n++] = 0xC3;
  }
  g_rec_write = g_jit + 0xB0;
  {
    size_t n = 0xB0;
    emit_mov_eax_imm(jit, &n, kNullWriteResult);
    jit[n++] = 0xC3;
  }
  g_rec_exec = g_jit + 0xC0;
  {
    size_t n = 0xC0;
    emit_mov_eax_imm(jit, &n, kExecResult);
    jit[n++] = 0xC3;
  }
  g_rec_nested = g_jit + 0xD0;
  {
    size_t n = 0xD0;
    emit_mov_eax_imm(jit, &n, kPollRedirectResult);
    jit[n++] = 0xC3;
  }

  u32 old_prot = 0;
  CHECK(trt_VirtualProtect(jit, 12288, 0x20u /*EXECUTE_READ*/, &old_prot) == 1,
        "VirtualProtect JIT region to PAGE_EXECUTE_READ");

  u8* nested = (u8*)trt_VirtualAlloc(nullptr, 4096, 0x3000u, 0x04u);
  CHECK(nested != nullptr, "VirtualAlloc nested-fault page");
  if (nested) {
    memset(nested, 0, 4096);
    g_nested_page = (u64)(uintptr_t)nested;
  }

  struct sigaction sa{};
  struct sigaction old_sa{};
  sa.sa_sigaction = test_sig_handler;
  sa.sa_flags = SA_SIGINFO;
  sigemptyset(&sa.sa_mask);
  CHECK(sigaction(SIGSEGV, &sa, &old_sa) == 0, "install test SIGSEGV handler");

  void* hveh = trt_AddVectoredExceptionHandler(1, (void*)&guest_veh);
  CHECK(hveh != nullptr, "AddVectoredExceptionHandler returns cookie");

  CHECK(trt_AddVectoredExceptionHandler(1, nullptr) == nullptr &&
            trt_GetLastError() == 87u,
        "AddVectoredExceptionHandler(NULL) -> NULL + ERROR_INVALID_PARAMETER");
  CHECK(trt_RemoveVectoredExceptionHandler(nullptr) == 0 &&
            trt_RemoveVectoredExceptionHandler((void*)(uintptr_t)0x7E00000000ULL) == 0,
        "RemoveVectoredExceptionHandler rejects invalid cookies");

  using fn_t = u32 (*)(void);

  // ---- 1. Implicit null-check read trap: accurate record + Rip redirect ----
  {
    g_mode = MODE_NULL_READ;
    g_handled = 0;
    u32 r = ((fn_t)jit)();
    u64 expected_rip = g_jit + 2;
    CHECK(r == kNullReadResult, "null read: modified Rip resumes at recovery");
    CHECK(g_cap.code == 0xC0000005u && g_cap.flags == 0 && g_cap.nparams == 2,
          "null read: EXCEPTION_ACCESS_VIOLATION record shape");
    CHECK(g_cap.record == 0, "null read: nested ExceptionRecord is NULL");
    CHECK(g_cap.address == expected_rip && g_cap.rip == expected_rip,
          "null read: ExceptionAddress and Context.Rip name the faulting insn");
    CHECK(g_cap.info0 == 0 && g_cap.info1 == 0,
          "null read: ExceptionInformation[0]=read, [1]=NULL");
    CHECK((g_cap.ctxflags & 0x10000Fu) == 0x10000Fu &&
              g_cap.rsp != 0 && (g_cap.eflags & 0x200u) != 0,
          "null read: CONTEXT flags/RSP/EFLAGS translated");
    CHECK(g_handled == 1, "null read: handler invoked once");
  }

  // ---- 2. Implicit null-check write trap: access kind 1 ----
  {
    g_mode = MODE_NULL_WRITE;
    g_handled = 0;
    u32 r = ((fn_t)(jit + 0x10))();
    CHECK(r == kNullWriteResult, "null write: modified Rip resumes at recovery");
    CHECK(g_cap.code == 0xC0000005u && g_cap.info0 == 1 && g_cap.info1 == 0 &&
              g_cap.address == g_jit + 0x12,
          "null write: ExceptionInformation[0]=write, [1]=NULL");
    CHECK(g_handled == 1, "null write: handler invoked once");
  }

  // ---- 3. PAGE_NOACCESS safepoint poll: read + Rip redirect ----
  {
    CHECK(trt_VirtualProtect((void*)(uintptr_t)g_poll_page, 4096, 0x01u,
                             &old_prot) == 1,
          "VirtualProtect polling page to PAGE_NOACCESS");
    g_mode = MODE_POLL_REDIRECT;
    g_handled = 0;
    u32 r = ((fn_t)(jit + 0x20))();
    CHECK(r == kPollRedirectResult,
          "safepoint PAGE_NOACCESS: modified Rip resumes at recovery");
    CHECK(g_cap.code == 0xC0000005u && g_cap.info0 == 0 &&
              g_cap.info1 == g_poll_page,
          "safepoint PAGE_NOACCESS: record reports read at polling page");
    CHECK(g_cap.address == g_jit + 0x2A && g_cap.rip == g_jit + 0x2A,
          "safepoint PAGE_NOACCESS: faulting poll RIP accurate");
    CHECK(g_handled == 1, "safepoint PAGE_NOACCESS: handler invoked once");
  }

  // ---- 4. CONTEXT GPR round-trip and register writeback ----
  {
    CHECK(trt_VirtualProtect((void*)(uintptr_t)g_poll_page, 4096, 0x01u,
                             &old_prot) == 1,
          "re-arm polling page to PAGE_NOACCESS for GPR test");
    g_mode = MODE_GPR;
    g_handled = 0;
    g_gpr_ok = 0;
    g_gpr_seen = 0;
    u32 r = ((fn_t)(jit + 0x40))();
    CHECK(g_gpr_seen == 1 && g_gpr_ok == 1,
          "CONTEXT carries RAX/RDX/R10/EFLAGS accurately to the handler");
    CHECK(r == kGprResult,
          "handler write to CONTEXT.Rcx survives EXCEPTION_CONTINUE_EXECUTION");
    CHECK(g_cap.rsp != 0 && g_cap.rip == g_jit + 0x5E,
          "CONTEXT fault RIP/RSP present during GPR test");
  }

  // ---- 5. PAGE_NOACCESS execute trap: access kind 8 ----
  if (g_exec_page && g_nested_page) {
    CHECK(trt_VirtualProtect((void*)(uintptr_t)g_exec_page, 4096, 0x01u,
                             &old_prot) == 1,
          "VirtualProtect execute-target page to PAGE_NOACCESS");
    g_mode = MODE_EXEC;
    g_handled = 0;
    u32 r = ((fn_t)(uintptr_t)g_exec_page)();
    CHECK(r == kExecResult, "execute trap: handler Rip redirect continues cleanly");
    CHECK(g_cap.code == 0xC0000005u && g_cap.info0 == 8 &&
              g_cap.info1 == g_exec_page,
          "execute trap: ExceptionInformation[0]=8, [1]=faulting page");
    CHECK(g_handled == 1, "execute trap: handler invoked once");
  }

  // ---- 6. Re-armed safepoint polling page beyond the retry cap ----
  {
    g_mode = MODE_REARM;
    g_handled = 0;
    g_vp_failed = 0;
    u32 ok = 0;
    for (int i = 0; i < 20; ++i) {
      u32 old = 0;
      if (!trt_VirtualProtect((void*)(uintptr_t)g_poll_page, 4096, 0x01u, &old))
        break;
      const u32 r = ((fn_t)(jit + 0x20))();
      if (r == (u32)kPollPattern) ++ok;
      else break;
    }
    const u32 calls = g_handled;
    CHECK(ok == 20 && calls == 20 && g_vp_failed == 0,
          "repeated safepoint PAGE_NOACCESS re-arm (20x) is progress, not livelock");
  }

  // ---- 7. Nested fault raised inside a vectored handler ----
  if (g_nested_page) {
    CHECK(trt_VirtualProtect((void*)(uintptr_t)g_poll_page, 4096, 0x01u,
                             &old_prot) == 1,
          "re-arm polling page for nested-fault test");
    CHECK(trt_VirtualProtect((void*)(uintptr_t)g_nested_page, 4096, 0x01u,
                             &old_prot) == 1,
          "protect nested-fault page to PAGE_NOACCESS");
    g_mode = MODE_NESTED;
    g_handled = 0;
    g_vp_failed = 0;
    g_nested_stage = 0;
    g_nested_outer = 0;
    g_nested_inner = 0;
    g_nested_value = 0xFFFFFFFFu;
    u32 r = ((fn_t)(jit + 0x20))();
    CHECK(r == kPollRedirectResult && g_handled == 1 && g_vp_failed == 0,
          "outer safepoint fault recovers after nested handler fault");
    CHECK(g_nested_outer == 1 && g_nested_inner == 1 && g_nested_stage == 2 &&
              g_nested_value == 0,
          "fault inside guest VEH nests through the VEH chain and resumes");
  }

  // ---- 8. Ordering (first=1 prepend, first=0 append) on a real fault ----
  {
    trt_RemoveVectoredExceptionHandler(hveh);
    void* h_first = trt_AddVectoredExceptionHandler(1, (void*)&veh_order_first);
    void* h_tail = trt_AddVectoredExceptionHandler(0, (void*)&veh_order_tail);
    CHECK(h_first && h_tail, "register ordered hardware-fault VEH handlers");
    g_mode = MODE_ORDER;
    g_handled = 0;
    g_order_n = 0;
    for (int i = 0; i < 8; ++i) g_order_trace[i] = 0;
    u32 r = ((fn_t)jit)();
    CHECK(r == kNullReadResult, "ordered fault chain handles and continues");
    CHECK(g_order_n == 2 && g_order_trace[0] == 1 && g_order_trace[1] == 2,
          "first=1 handler runs before first=0 tail handler");
    CHECK(trt_RemoveVectoredExceptionHandler(h_first) == 1 &&
              trt_RemoveVectoredExceptionHandler(h_first) == 0,
          "RemoveVectoredExceptionHandler succeeds once then reports missing");
    // The removed head must not run; tail still handles the fault.
    g_order_n = 0;
    g_handled = 0;
    r = ((fn_t)jit)();
    CHECK(r == kNullReadResult && g_order_n == 1 && g_order_trace[0] == 2,
          "removed VEH handler is no longer dispatched");
    CHECK(trt_RemoveVectoredExceptionHandler(h_tail) == 1,
          "remove tail VEH handler");
    hveh = trt_AddVectoredExceptionHandler(1, (void*)&guest_veh);
  }

  // ---- 9. All handlers CONTINUE_SEARCH -> real fatal fault surfaces ----
  {
    trt_RemoveVectoredExceptionHandler(hveh);
    void* h_un = trt_AddVectoredExceptionHandler(1, (void*)&veh_unhandled);
    CHECK(h_un != nullptr, "register CONTINUE_SEARCH-only VEH handler");
    pid_t pid = fork();
    if (pid == 0) {
      struct sigaction usa{};
      usa.sa_sigaction = unhandled_sig_handler;
      usa.sa_flags = SA_SIGINFO | SA_NODEFER;
      sigemptyset(&usa.sa_mask);
      sigaction(SIGSEGV, &usa, nullptr);
      g_mode = MODE_UNHANDLED;
      ((fn_t)jit)();  // null read: VEH returns 0 -> real SIGSEGV must kill
      _exit(0);
    }
    int status = 0;
    pid_t wr = -1;
    do {
      wr = waitpid(pid, &status, 0);
    } while (wr < 0 && errno == EINTR);
    CHECK(wr == pid && WIFSIGNALED(status) && WTERMSIG(status) == SIGSEGV,
          "all VEH handlers CONTINUE_SEARCH: unhandled fault stays fatal");
    trt_RemoveVectoredExceptionHandler(h_un);
    hveh = trt_AddVectoredExceptionHandler(1, (void*)&guest_veh);
  }

  trt_RemoveVectoredExceptionHandler(hveh);

  sigaction(SIGSEGV, &old_sa, nullptr);
  trt_VirtualFree(jit, 0, 0x8000u);
  if (nested) trt_VirtualFree(nested, 0, 0x8000u);

  printf("%s (%d failed)\n", g_failures ? "RESULT: FAIL" : "RESULT: ALL PASS",
         g_failures);
  return g_failures ? 1 : 0;
}
