// tiramisu/tests/engine_replay/replay_common.h
// Shared freestanding helpers for synthetic engine replay guest PE binaries.
// Each guest writes structured step lines to C:\replay_steps.txt so the host
// runner can report PASS / xFAIL / FAIL per step with named diagnostics.
#ifndef TIRAMISU_ENGINE_REPLAY_COMMON_H
#define TIRAMISU_ENGINE_REPLAY_COMMON_H

typedef unsigned char      u8;
typedef unsigned short     u16;
typedef unsigned int       u32;
typedef unsigned long long u64;
typedef signed int         i32;
typedef signed long long   i64;

#ifdef _WIN32
#define GSTD __stdcall
#else
#define GSTD
#endif

#define REPLAY_INVALID_HANDLE ((void*)(i64)-1)
#define REPLAY_GENERIC_READ   0x80000000u
#define REPLAY_GENERIC_WRITE  0x40000000u
#define REPLAY_CREATE_ALWAYS  2u
#define REPLAY_OPEN_EXISTING  3u
#define REPLAY_FILE_ATTR_NORM 0x80u

__attribute__((dllimport)) void* GSTD CreateFileW(
    const u16* name, u32 access, u32 share, void* sa,
    u32 disp, u32 flags, void* tmpl);
__attribute__((dllimport)) int GSTD WriteFile(
    void* h, const void* buf, u32 bytes, u32* written, void* ov);
__attribute__((dllimport)) int GSTD CloseHandle(void* h);

static void* g_replay_log_h = 0;
static u32 g_replay_pass_cnt = 0;
static u32 g_replay_xfail_cnt = 0;
static u32 g_replay_fail_cnt = 0;

__attribute__((unused)) static u32 replay_strlen(const char* s) {
  u32 n = 0;
  if (!s) return 0;
  while (s[n]) ++n;
  return n;
}

__attribute__((unused)) static void replay_write_raw(const char* s) {
  if (!g_replay_log_h || g_replay_log_h == REPLAY_INVALID_HANDLE || !s) return;
  u32 n = replay_strlen(s);
  u32 w = 0;
  if (n > 0) WriteFile(g_replay_log_h, s, n, &w, 0);
}

__attribute__((unused)) static void replay_write_hex(u64 v) {
  char buf[20];
  static const char hex[] = "0123456789abcdef";
  buf[0] = '0'; buf[1] = 'x';
  int pos = 2;
  int started = 0;
  for (int i = 15; i >= 0; --i) {
    u32 nib = (u32)((v >> (i * 4)) & 0xFu);
    if (nib || started || i == 0) {
      started = 1;
      buf[pos++] = hex[nib];
    }
  }
  buf[pos] = 0;
  replay_write_raw(buf);
}

__attribute__((unused)) static void replay_begin(const char* harness_name) {
  static const u16 path[] = {
    'C',':','\\','r','e','p','l','a','y','_','s','t','e','p','s','.','t','x','t', 0
  };
  g_replay_log_h = CreateFileW(path, REPLAY_GENERIC_WRITE, 0, 0,
                               REPLAY_CREATE_ALWAYS, REPLAY_FILE_ATTR_NORM, 0);
  g_replay_pass_cnt = 0;
  g_replay_xfail_cnt = 0;
  g_replay_fail_cnt = 0;
  replay_write_raw("HARNESS ");
  replay_write_raw(harness_name);
  replay_write_raw("\n");
}

__attribute__((unused)) static void replay_pass(const char* step, const char* detail) {
  ++g_replay_pass_cnt;
  replay_write_raw("PASS ");
  replay_write_raw(step);
  if (detail && detail[0]) {
    replay_write_raw(" | ");
    replay_write_raw(detail);
  }
  replay_write_raw("\n");
}

__attribute__((unused)) static void replay_xfail(const char* step, const char* ref, const char* reason) {
  ++g_replay_xfail_cnt;
  replay_write_raw("XFAIL ");
  replay_write_raw(step);
  replay_write_raw(" | [");
  replay_write_raw(ref ? ref : "known-gap");
  replay_write_raw("] ");
  replay_write_raw(reason ? reason : "known stub");
  replay_write_raw("\n");
}

__attribute__((unused)) static void replay_fail(const char* step, const char* detail) {
  ++g_replay_fail_cnt;
  replay_write_raw("FAIL ");
  replay_write_raw(step);
  if (detail && detail[0]) {
    replay_write_raw(" | ");
    replay_write_raw(detail);
  }
  replay_write_raw("\n");
}

__attribute__((unused)) static void replay_fail_code(const char* step, const char* detail, u64 code) {
  ++g_replay_fail_cnt;
  replay_write_raw("FAIL ");
  replay_write_raw(step);
  replay_write_raw(" | ");
  replay_write_raw(detail);
  replay_write_raw(" code=");
  replay_write_hex(code);
  replay_write_raw("\n");
}

__attribute__((unused)) static u32 replay_end(void) {
  replay_write_raw("END\n");
  if (g_replay_log_h && g_replay_log_h != REPLAY_INVALID_HANDLE) {
    CloseHandle(g_replay_log_h);
    g_replay_log_h = 0;
  }
  // Return code packs: low 16 bits = pass count, high 16 bits = fail count
  // (0 in high 16 bits means zero unexpected failures).
  return (g_replay_fail_cnt << 16) | (g_replay_pass_cnt & 0xFFFFu);
}

#endif // TIRAMISU_ENGINE_REPLAY_COMMON_H
