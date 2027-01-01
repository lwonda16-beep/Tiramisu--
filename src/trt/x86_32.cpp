// tiramisu/src/trt/x86_32.cpp
// Clean-room x86-32 interpreter. MIT: written from the public instruction
// encoding, no vendor code. Scope: integer guest code + flat memory window;
// anything outside the window is a NAMED trap, never a silent success.
#include "x86_32.h"

#include <string.h>
#include <stdio.h>

namespace {

typedef signed char i8;

const u32 CF = 1u << 0;
const u32 ZF = 1u << 6;
const u32 SF = 1u << 7;
const u32 OF = 1u << 11;
const u32 DF = 1u << 10;
const u32 PF = 1u << 2;

bool parity_even(u32 v) { return (__builtin_popcount(v & 0xffu) & 1) == 0; }

struct decoder {
  trt_x86_ctx* c;
  bool fault = false;
  u32 seg_base = 0;  // active FS/GS prefix base for this instruction
  bool ops16 = false;  // 0x66 operand-size prefix
  int rep = 0;         // 1 = F3 (REP/REPE), 2 = F2 (REPNE)
  u16 i16() { u16 v = 0; for (int i = 0; i < 2; ++i) v |= (u16)byte() << (8 * i); return v; }

  u8 byte() {
    if (trt_x86_mem_read(c, c->eip, 1, &v8)) { fault = true; return 0; }
    ++c->eip;
    return v8;
  }
  u32 d32() {
    u32 v = 0;
    for (int i = 0; i < 4; ++i) v |= (u32)byte() << (8 * i);
    return v;
  }
  u32 i32() { return d32(); }
  u8 v8 = 0;
};

struct modrm_t {
  int mod = 0, reg = 0, rm = 0;
  u32 va = 0;
};

int decode_modrm(decoder& d, modrm_t& m) {
  u8 b = d.byte();
  m.mod = b >> 6;
  m.reg = (b >> 3) & 7;
  m.rm = b & 7;
  u32 disp = 0;
  if (m.mod == 3) return 0;  // register direct
  int base = -1, index = -1, scale = 1;
  if (m.rm == 4) {
    u8 sib = d.byte();
    scale = 1 << (sib >> 6);
    index = ((sib >> 3) & 7);
    base = sib & 7;
    if (base == 5 && m.mod == 0) {
      disp = d.d32();
      base = -1;
    }
  } else {
    base = m.rm;
    // mod=00 rm=101 is disp32 with NO base register (not [ebp]).
    if (m.mod == 0 && m.rm == 5) {
      disp = d.d32();
      base = -1;
    }
  }
  if (m.mod == 1) disp = (u32)(i8)d.byte();
  else if (m.mod == 2) disp = d.d32();
  m.va = disp + d.seg_base;
  if (base >= 0) m.va += d.c->r[base];
  if (index >= 0 && index != 4) m.va += d.c->r[index] * (u32)scale;
  return 0;
}

void set_reg_op(decoder& d, int i, u32 v) {
  if (d.ops16) d.c->r[i] = (d.c->r[i] & 0xffff0000u) | (v & 0xffffu);
  else d.c->r[i] = v;
}

u32 read_rm(decoder& d, const modrm_t& m) {
  if (d.ops16) {
    if (m.mod == 3) return d.c->r[m.rm] & 0xffffu;
    u16 v = 0;
    if (trt_x86_mem_read(d.c, m.va, 2, &v)) d.fault = true;
    return v;
  }
  if (m.mod == 3) return d.c->r[m.rm];
  u32 v = 0;
  if (trt_x86_mem_read(d.c, m.va, 4, &v)) d.fault = true;
  return v;
}

void write_rm(decoder& d, const modrm_t& m, u32 v) {
  if (m.mod == 3) {
    if (d.ops16) d.c->r[m.rm] = (d.c->r[m.rm] & 0xffff0000u) | (v & 0xffffu);
    else d.c->r[m.rm] = v;
    return;
  }
  if (d.ops16) { u16 w = (u16)v; if (trt_x86_mem_write(d.c, m.va, 2, &w)) d.fault = true; }
  else if (trt_x86_mem_write(d.c, m.va, 4, &v)) d.fault = true;
}

// Flag helpers take the operand width (8/16/32). The old 32-bit-only forms
// computed SF from bit 31, so every 8-bit compare looked non-negative, and the
// ADD carry test was inverted whenever a & b was nonzero (0xFFFFFFFF + 1
// reported CF=0).
u32 width_mask(unsigned w) { return w == 32 ? 0xffffffffu : ((1u << w) - 1u); }

void set_szp_flags(trt_x86_ctx* c, u32 v, unsigned w) {
  const u32 m = width_mask(w);
  v &= m;
  c->eflags &= ~(ZF | SF | PF);
  if (!v) c->eflags |= ZF;
  if (v & (1u << (w - 1))) c->eflags |= SF;
  if (parity_even(v)) c->eflags |= PF;
}

void set_logic_flags_w(trt_x86_ctx* c, u32 v, unsigned w) {
  set_szp_flags(c, v, w);
  c->eflags &= ~(OF | CF);
}
void set_logic_flags(trt_x86_ctx* c, u32 v) { set_logic_flags_w(c, v, 32); }

// r = a + b + cin (cin 0/1). r is the truncated result.
void set_add_flags_w(trt_x86_ctx* c, u32 a, u32 b, u32 cin, u32 r, unsigned w) {
  const u32 m = width_mask(w), sign = 1u << (w - 1);
  a &= m; b &= m; r &= m;
  set_szp_flags(c, r, w);
  c->eflags &= ~(CF | OF);
  if ((u64)a + (u64)b + cin > (u64)m) c->eflags |= CF;
  if ((~(a ^ b) & (a ^ r)) & sign) c->eflags |= OF;
}
void set_add_flags(trt_x86_ctx* c, u32 a, u32 b, u32 r) { set_add_flags_w(c, a, b, 0, r, 32); }

// r = a - b - bin (bin 0/1).
void set_sub_flags_w(trt_x86_ctx* c, u32 a, u32 b, u32 bin, u32 r, unsigned w) {
  const u32 m = width_mask(w), sign = 1u << (w - 1);
  a &= m; b &= m; r &= m;
  set_szp_flags(c, r, w);
  c->eflags &= ~(CF | OF);
  if ((u64)a < (u64)b + bin) c->eflags |= CF;
  if (((a ^ b) & (a ^ r)) & sign) c->eflags |= OF;
}
void set_sub_flags(trt_x86_ctx* c, u32 a, u32 b, u32 r) { set_sub_flags_w(c, a, b, 0, r, 32); }

// INC/DEC update OF/SF/ZF/PF but never CF.
void set_incdec_flags(trt_x86_ctx* c, u32 before, u32 r, unsigned w, bool dec) {
  const u32 cf = c->eflags & CF;
  if (dec) set_sub_flags_w(c, before, 1, 0, r, w);
  else set_add_flags_w(c, before, 1, 0, r, w);
  c->eflags = (c->eflags & ~CF) | cf;
}

// One group-1 ALU operation, truncated to 'w' bits with flags set the way the
// opcode map defines them: kind 0 add, 1 or, 2 adc, 3 sbb, 4 and, 5 sub,
// 6 xor, 7 cmp (cmp never writes its result). Shared by the 8/16/32-bit
// immediate and r/m forms so every width gets identical flag behavior.
u32 alu_op(decoder& d, unsigned kind, u32 a, u32 b, u32 cin, unsigned w) {
  const u32 m = width_mask(w);
  a &= m;
  b &= m;
  u32 r = 0;
  switch (kind) {
    case 0: r = a + b; set_add_flags_w(d.c, a, b, 0, r, w); break;
    case 1: r = a | b; set_logic_flags_w(d.c, r, w); break;
    case 2: r = a + b + cin; set_add_flags_w(d.c, a, b, cin, r, w); break;
    case 3: r = a - b - cin; set_sub_flags_w(d.c, a, b, cin, r, w); break;
    case 4: r = a & b; set_logic_flags_w(d.c, r, w); break;
    case 5: r = a - b; set_sub_flags_w(d.c, a, b, 0, r, w); break;
    case 6: r = a ^ b; set_logic_flags_w(d.c, r, w); break;
    default: r = a - b; set_sub_flags_w(d.c, a, b, 0, r, w); break;  // cmp
  }
  return r & m;
}

u32 get_reg_op(decoder& d, int i) {
  return d.ops16 ? (d.c->r[i] & 0xffffu) : d.c->r[i];
}

u8 get_reg8(trt_x86_ctx* c, int i) {
  const u8* p = (const u8*)&c->r[i & 3];
  return (i & 4) ? p[1] : p[0];
}
void set_reg8(trt_x86_ctx* c, int i, u8 v) {
  u8* p = (u8*)&c->r[i & 3];
  if (i & 4) p[1] = v; else p[0] = v;
}
u8 read_rm8(decoder& d, const modrm_t& m) {
  if (m.mod == 3) return get_reg8(d.c, m.rm);
  u8 v = 0;
  if (trt_x86_mem_read(d.c, m.va, 1, &v)) d.fault = true;
  return v;
}
void write_rm8(decoder& d, const modrm_t& m, u8 v) {
  if (m.mod == 3) set_reg8(d.c, m.rm, v);
  else if (trt_x86_mem_write(d.c, m.va, 1, &v)) d.fault = true;
}

// Rotate/shift one operand of 'width' bits. Counts are reduced modulo the
// operand width for rotates (the old 8-bit path fed a 5-bit count straight
// into a shift by (8 - n), which is out of range and undefined once CL >= 8).
u32 apply_shift_w(int kind, u32 v, unsigned n, unsigned width) {
  const u32 m = width_mask(width);
  v &= m;
  if (kind == 0 || kind == 1) n %= width;
  switch (kind) {
    case 0: return n ? (((v << n) | (v >> (width - n))) & m) : v;          // rol
    case 1: return n ? (((v >> n) | (v << (width - n))) & m) : v;          // ror
    case 4: case 6: return n >= width ? 0 : ((v << n) & m);               // shl
    case 5: return n >= width ? 0 : (v >> n);                              // shr
    case 7: {                                                              // sar
      const bool neg = (v & (1u << (width - 1))) != 0;
      if (n >= width) return neg ? m : 0;
      u32 r = v >> n;
      if (neg && n) r |= m & ~(m >> n);
      return r & m; }
    default: return v;
  }
}

// All 16 conditions. The old table only knew 8 of them and silently treated
// JO/JNO/JBE/JA/JS/JNS/JP/JNP as "not taken".
bool jcc(int cond, u32 flags) {
  const bool cf = (flags & CF) != 0, zf = (flags & ZF) != 0;
  const bool sf = (flags & SF) != 0, of = (flags & OF) != 0;
  const bool pf = (flags & PF) != 0;
  switch (cond & 0xf) {
    case 0x0: return of;
    case 0x1: return !of;
    case 0x2: return cf;
    case 0x3: return !cf;
    case 0x4: return zf;
    case 0x5: return !zf;
    case 0x6: return cf || zf;
    case 0x7: return !cf && !zf;
    case 0x8: return sf;
    case 0x9: return !sf;
    case 0xa: return pf;
    case 0xb: return !pf;
    case 0xc: return sf != of;
    case 0xd: return sf == of;
    case 0xe: return zf || sf != of;
    default:  return !zf && sf == of;
  }
}

// ---- SSE helpers (clean-room, scalar + packed) ----
// XMM state is four 32-bit lanes per register; doubles are read/written by
// memcpy so the 4-byte-aligned array is never dereferenced as double.
double f32_lane(const u32* reg, int i) {
  float f;
  memcpy(&f, (const u8*)reg + i * 4, 4);
  return (double)f;
}
double f64_lane(const u32* reg, int i) {
  double d;
  memcpy(&d, (const u8*)reg + i * 8, 8);
  return d;
}
void st_f32_lane(u32* reg, int i, double v) {
  float f = (float)v;
  memcpy((u8*)reg + i * 4, &f, 4);
}
void st_f64_lane(u32* reg, int i, double v) {
  memcpy((u8*)reg + i * 8, &v, 8);
}

// Newton iteration keeps SSE out of libm: linking libtrt.a must not drag in
// -lm for every unrelated test.
double sse_sqrt(double x) {
  if (!(x > 0.0)) return x;  // 0 stays 0, negatives yield the input (QNaN-ish)
  double r = x > 1.0 ? x : 1.0;
  for (int i = 0; i < 40; ++i) r = 0.5 * (r + x / r);
  return r;
}

// Load/store n bytes of an XMM register or m8/m32/m64/m128 operand.
void sse_load(decoder& d, const modrm_t& m, void* out, u32 n) {
  if (m.mod == 3) {
    if (n > 16) n = 16;
    memcpy(out, d.c->xmm[m.rm], n);
  } else if (trt_x86_mem_read(d.c, m.va, n, out)) {
    d.fault = true;
  }
}
void sse_store(decoder& d, const modrm_t& m, const void* in, u32 n) {
  if (m.mod == 3) {
    if (n > 16) n = 16;
    memcpy(d.c->xmm[m.rm], in, n);
  } else if (trt_x86_mem_write(d.c, m.va, n, in)) {
    d.fault = true;
  }
}

// kind 0 add, 1 mul, 2 sub, 3 div, 4 sqrt. scalar leaves the upper lanes
// untouched; packed covers 2 (double) or 4 (single) lanes.
void sse_arith(decoder& d, unsigned kind, int dst, const modrm_t& m,
               bool dbl, bool scalar) {
  trt_x86_ctx* c = d.c;
  u32 src[4] = {};
  sse_load(d, m, src, scalar ? (dbl ? 8u : 4u) : 16u);
  if (d.fault) return;
  const int lanes = scalar ? 1 : (dbl ? 2 : 4);
  for (int i = 0; i < lanes; ++i) {
    const double a = dbl ? f64_lane(c->xmm[dst], i) : f32_lane(c->xmm[dst], i);
    const double b = dbl ? f64_lane(src, i) : f32_lane(src, i);
    double r;
    switch (kind) {
      case 0: r = a + b; break;
      case 1: r = a * b; break;
      case 2: r = a - b; break;
      case 3: r = a / b; break;
      default: r = sse_sqrt(a); break;
    }
    if (dbl) st_f64_lane(c->xmm[dst], i, r);
    else st_f32_lane(c->xmm[dst], i, r);
  }
}

// A 0x66 prefix on an SSE opcode is a mandatory prefix, not a GPR operand
// size, so the r/m32 operand of MOVD/CVTSI2SS must stay 32-bit.
u32 read_gpr_rm32(decoder& d, const modrm_t& m) {
  if (m.mod == 3) return d.c->r[m.rm];
  u32 v = 0;
  if (trt_x86_mem_read(d.c, m.va, 4, &v)) d.fault = true;
  return v;
}
void write_gpr_rm32(decoder& d, const modrm_t& m, u32 v) {
  if (m.mod == 3) d.c->r[m.rm] = v;
  else if (trt_x86_mem_write(d.c, m.va, 4, &v)) d.fault = true;
}

// COMISS/UCOMISS/COMISD/UCOMISD set ZF/PF/CF; unordered sets all three.
void sse_compare_flags(trt_x86_ctx* c, double a, double b, bool quiet) {
  c->eflags &= ~(ZF | PF | CF | OF | SF);
  if (a != a || b != b) {  // unordered (NaN)
    c->eflags |= ZF | PF | CF;
    return;
  }
  if (a == b) c->eflags |= ZF;
  else if (a < b) c->eflags |= CF;
  (void)quiet;
}

i32 sse_to_i32(double v, bool trunc) {
  if (v != v) return (i32)0x80000000u;  // NaN -> integer indefinite
  if (v >= 2147483648.0 || v < -2147483648.0) return (i32)0x80000000u;
  if (trunc) return (i32)v;                             // toward zero
  return (i32)(v < 0.0 ? -(double)(i64)(-v + 0.5) : (double)(i64)(v + 0.5));
}

// ---- x87 helpers ----
// Simple stack model: every slot stays live and ST(0) is fpu[fpu_top]. The
// real x87 tag word is not emulated, which is enough for the CRT/scalar math
// these PE32 guests emit.
double x87_st(trt_x86_ctx* c, int i) { return c->fpu[(c->fpu_top + i) & 7]; }
void x87_set_st(trt_x86_ctx* c, int i, double v) { c->fpu[(c->fpu_top + i) & 7] = v; }
void x87_push(trt_x86_ctx* c, double v) { c->fpu_top = (c->fpu_top + 7) & 7; c->fpu[c->fpu_top] = v; }
void x87_pop(trt_x86_ctx* c) { c->fpu_top = (c->fpu_top + 1) & 7; }
i64 x87_round(double v) { return (i64)(v < 0.0 ? v - 0.5 : v + 0.5); }

double x87_get_f32(decoder& d, const modrm_t& m) {
  u32 raw = 0;
  if (trt_x86_mem_read(d.c, m.va, 4, &raw)) { d.fault = true; return 0.0; }
  float f; memcpy(&f, &raw, 4); return (double)f;
}
double x87_get_f64(decoder& d, const modrm_t& m) {
  u64 raw = 0;
  if (trt_x86_mem_read(d.c, m.va, 8, &raw)) { d.fault = true; return 0.0; }
  double v; memcpy(&v, &raw, 8); return v;
}
i64 x87_get_int(decoder& d, const modrm_t& m, u32 n) {
  u64 raw = 0;
  if (trt_x86_mem_read(d.c, m.va, n, &raw)) { d.fault = true; return 0; }
  if (n == 2) return (i64)(i16)(u16)raw;
  if (n == 4) return (i64)(i32)(u32)raw;
  return (i64)raw;
}
void x87_put_int(decoder& d, const modrm_t& m, u32 n, i64 v) {
  u64 raw = (u64)v;
  if (trt_x86_mem_write(d.c, m.va, n, &raw)) d.fault = true;
}
void x87_put_f32(decoder& d, const modrm_t& m, double v) {
  float f = (float)v; u32 raw; memcpy(&raw, &f, 4);
  if (trt_x86_mem_write(d.c, m.va, 4, &raw)) d.fault = true;
}
void x87_put_f64(decoder& d, const modrm_t& m, double v) {
  u64 raw; memcpy(&raw, &v, 8);
  if (trt_x86_mem_write(d.c, m.va, 8, &raw)) d.fault = true;
}

// C3/C2/C0 in the x87 status word encode the comparison result.
void x87_cmp(trt_x86_ctx* c, double a, double b, bool pop) {
  c->fpu_sw &= ~0x4500u;
  if (a != a || b != b) c->fpu_sw |= 0x4500u;
  else if (a < b) c->fpu_sw |= 0x0100u;
  else if (a == b) c->fpu_sw |= 0x4000u;
  if (pop) x87_pop(c);
}
void x87_comi(trt_x86_ctx* c, double a, double b, bool pop) {
  c->eflags &= ~(ZF | PF | CF | OF | SF);
  if (a != a || b != b) c->eflags |= ZF | PF | CF;
  else if (a < b) c->eflags |= CF;
  else if (a == b) c->eflags |= ZF;
  if (pop) x87_pop(c);
}

// kind 0 add, 1 mul, 2 com, 3 comp, 4 sub, 5 subr, 6 div, 7 divr.
void x87_mem_arith(trt_x86_ctx* c, unsigned kind, double v) {
  if (kind == 2 || kind == 3) { x87_cmp(c, x87_st(c, 0), v, kind == 3); return; }
  const double a = x87_st(c, 0);
  double r;
  switch (kind) {
    case 0: r = a + v; break;
    case 1: r = a * v; break;
    case 4: r = a - v; break;
    case 5: r = v - a; break;
    case 6: r = a / v; break;
    default: r = v / a; break;
  }
  x87_set_st(c, 0, r);
}
void x87_reg_arith(trt_x86_ctx* c, unsigned kind, int i, bool dc) {
  const double s = x87_st(c, 0), o = x87_st(c, i);
  if (kind == 2 || kind == 3) { x87_cmp(c, s, o, kind == 3); return; }
  double r;
  if (dc) {
    // DC: destination ST(i), ST(0) is the source; FSUB/FDIV order flips.
    switch (kind) {
      case 0: r = o + s; break;
      case 1: r = o * s; break;
      case 4: r = s - o; break;   // DC E0 FSUBR ST(i),ST(0)
      case 5: r = o - s; break;   // DC E8 FSUB  ST(i),ST(0)
      case 6: r = s / o; break;   // DC F0 FDIVR
      default: r = o / s; break;  // DC F8 FDIV
    }
    x87_set_st(c, i, r);
  } else {
    switch (kind) {
      case 0: r = s + o; break;
      case 1: r = s * o; break;
      case 4: r = s - o; break;   // D8 E0 FSUB
      case 5: r = o - s; break;   // D8 E8 FSUBR
      case 6: r = s / o; break;
      default: r = o / s; break;
    }
    x87_set_st(c, 0, r);
  }
}

int x87_d9(decoder& d, const modrm_t& m, bool mem) {
  trt_x86_ctx* c = d.c;
  if (mem) {
    switch (m.reg) {
      case 0: x87_push(c, x87_get_f32(d, m)); return 0;                 // fld m32
      case 2: x87_put_f32(d, m, x87_st(c, 0)); return 0;                // fst
      case 3: x87_put_f32(d, m, x87_st(c, 0)); x87_pop(c); return 0;    // fstp
      case 5: { u16 cw = 0;                                             // fldcw
        if (trt_x86_mem_read(c, m.va, 2, &cw)) d.fault = true; else c->fpu_cw = cw;
        return 0; }
      case 7: { u16 cw = c->fpu_cw;                                     // fnstcw
        if (trt_x86_mem_write(c, m.va, 2, &cw)) d.fault = true; return 0; }
      default: return 1;
    }
  }
  switch (m.reg) {
    case 0: x87_push(c, x87_st(c, m.rm)); return 0;                     // fld st(i)
    case 1: { const double t = x87_st(c, 0);                            // fxch
      x87_set_st(c, 0, x87_st(c, m.rm)); x87_set_st(c, m.rm, t); return 0; }
    case 2: return m.rm == 0 ? 0 : 1;                                   // fnop
    case 4:
      if (m.rm == 0) { x87_set_st(c, 0, -x87_st(c, 0)); return 0; }     // fchs
      if (m.rm == 1) { const double v = x87_st(c, 0);                   // fabs
        x87_set_st(c, 0, v < 0 ? -v : v); return 0; }
      return 1;
    case 5:
      switch (m.rm) {
        case 0: x87_push(c, 1.0); return 0;                             // fld1
        case 1: x87_push(c, 3.32192809488736234787); return 0;          // fldl2t
        case 2: x87_push(c, 1.44269504088896340736); return 0;          // fldl2e
        case 3: x87_push(c, 3.14159265358979323846); return 0;          // fldpi
        case 4: x87_push(c, 0.30102999566398119521); return 0;          // fldlg2
        case 5: x87_push(c, 0.69314718055994530942); return 0;          // fldln2
        case 6: x87_push(c, 0.0); return 0;                             // fldz
        default: return 1;
      }
    case 6:
      if (m.rm == 6) { c->fpu_top = (c->fpu_top + 1) & 7; return 0; }   // fdecstp
      if (m.rm == 7) { c->fpu_top = (c->fpu_top + 7) & 7; return 0; }   // fincstp
      return 1;
    case 7:
      if (m.rm == 2) { x87_set_st(c, 0, sse_sqrt(x87_st(c, 0))); return 0; }  // fsqrt
      return 1;
  }
  return 1;
}

int x87_dd(decoder& d, const modrm_t& m, bool mem) {
  if (!mem) return 1;
  switch (m.reg) {
    case 0: x87_push(d.c, x87_get_f64(d, m)); return 0;
    case 2: x87_put_f64(d, m, x87_st(d.c, 0)); return 0;
    case 3: x87_put_f64(d, m, x87_st(d.c, 0)); x87_pop(d.c); return 0;
    case 7: { u16 sw = d.c->fpu_sw;                                     // fnstsw m16
      if (trt_x86_mem_write(d.c, m.va, 2, &sw)) d.fault = true; return 0; }
    default: return 1;
  }
}

int x87_db(decoder& d, const modrm_t& m, bool mem) {
  if (mem) {
    switch (m.reg) {
      case 0: x87_push(d.c, (double)x87_get_int(d, m, 4)); return 0;     // fild m32
      case 2: x87_put_int(d, m, 4, x87_round(x87_st(d.c, 0))); return 0; // fist m32
      case 3: x87_put_int(d, m, 4, x87_round(x87_st(d.c, 0)));
              x87_pop(d.c); return 0;                                    // fistp m32
      default: return 1;  // m80 forms not modelled
    }
  }
  if (m.reg == 5 || m.reg == 6) {                                        // fucomi / fcomi
    x87_comi(d.c, x87_st(d.c, 0), x87_st(d.c, m.rm), false);
    return 0;
  }
  return 1;
}

int x87_df(decoder& d, const modrm_t& m, bool mem) {
  if (mem) {
    switch (m.reg) {
      case 0: x87_push(d.c, (double)x87_get_int(d, m, 2)); return 0;     // fild m16
      case 2: x87_put_int(d, m, 2, x87_round(x87_st(d.c, 0))); return 0;
      case 3: x87_put_int(d, m, 2, x87_round(x87_st(d.c, 0)));
              x87_pop(d.c); return 0;
      case 5: x87_push(d.c, (double)x87_get_int(d, m, 8)); return 0;     // fild m64
      case 7: x87_put_int(d, m, 8, x87_round(x87_st(d.c, 0)));
              x87_pop(d.c); return 0;                                    // fistp m64
      default: return 1;
    }
  }
  if (m.reg == 4 && m.rm == 0) {                                         // fnstsw ax
    d.c->r[X86_EAX] = (d.c->r[X86_EAX] & 0xffff0000u) | d.c->fpu_sw;
    return 0;
  }
  if (m.reg == 5 || m.reg == 6) {                                        // fucomip / fcomip
    x87_comi(d.c, x87_st(d.c, 0), x87_st(d.c, m.rm), true);
    return 0;
  }
  return 1;
}

int x87_de_reg(decoder& d, const modrm_t& m) {
  trt_x86_ctx* c = d.c;
  if (m.reg == 3 && m.rm == 1) {                                         // fcompp
    x87_cmp(c, x87_st(c, 0), x87_st(c, 1), false);
    x87_pop(c); x87_pop(c);
    return 0;
  }
  const double s = x87_st(c, 0), o = x87_st(c, m.rm);
  double r;
  switch (m.reg) {
    case 0: r = o + s; break;   // faddp
    case 1: r = o * s; break;   // fmulp
    case 4: r = s - o; break;   // fsubrp
    case 5: r = o - s; break;   // fsubp
    case 6: r = s / o; break;   // fdivrp
    case 7: r = o / s; break;   // fdivp
    default: return 1;
  }
  x87_set_st(c, m.rm, r);
  x87_pop(c);
  return 0;
}

// Returns 0 when handled, 1 when the x87 form is not modelled (named stop).
int x87_exec(decoder& d, u8 op) {
  modrm_t m; decode_modrm(d, m);
  if (d.fault) return 0;
  const bool mem = m.mod != 3;
  switch (op) {
    case 0xd8:
      if (mem) { const double v = x87_get_f32(d, m);
        if (!d.fault) x87_mem_arith(d.c, (unsigned)m.reg, v); }
      else x87_reg_arith(d.c, (unsigned)m.reg, m.rm, false);
      return 0;
    case 0xdc:
      if (mem) { const double v = x87_get_f64(d, m);
        if (!d.fault) x87_mem_arith(d.c, (unsigned)m.reg, v); }
      else x87_reg_arith(d.c, (unsigned)m.reg, m.rm, true);
      return 0;
    case 0xda:
      if (!mem) return 1;
      { const i64 v = x87_get_int(d, m, 4);
        if (!d.fault) x87_mem_arith(d.c, (unsigned)m.reg, (double)v); }
      return 0;
    case 0xde:
      if (!mem) return x87_de_reg(d, m);
      { const i64 v = x87_get_int(d, m, 2);
        if (!d.fault) x87_mem_arith(d.c, (unsigned)m.reg, (double)v); }
      return 0;
    case 0xd9: return x87_d9(d, m, mem);
    case 0xdd: return x87_dd(d, m, mem);
    case 0xdb: return x87_db(d, m, mem);
    case 0xdf: return x87_df(d, m, mem);
    default: return 1;
  }
}

}  // namespace

static void (*g_x86_trace)(u32, unsigned, u32) = nullptr;
void trt_x86_set_trace(void (*fn)(u32, unsigned, u32)) { g_x86_trace = fn; }

static unsigned g_last_opcode = 0;
static u32 g_last_fault_va = 0;
unsigned trt_x86_last_opcode(void) { return g_last_opcode; }
u32 trt_x86_last_fault_va(void) { return g_last_fault_va; }

int trt_x86_mem_read(const trt_x86_ctx* c, u32 va, u32 len, void* out) {
  if (!c || !c->mem) return -1;
  if (va < c->mem_va || (u64)va + len > (u64)c->mem_va + c->mem_size) return -1;
  memcpy(out, c->mem + (va - c->mem_va), len);
  return 0;
}

int trt_x86_mem_write(trt_x86_ctx* c, u32 va, u32 len, const void* in) {
  if (!c || !c->mem) return -1;
  if (va < c->mem_va || (u64)va + len > (u64)c->mem_va + c->mem_size) return -1;
  memcpy(c->mem + (va - c->mem_va), in, len);
  return 0;
}

int trt_x86_run(trt_x86_ctx* c, u64 max_instructions) {
  g_last_opcode = 0; g_last_fault_va = 0;
  if (!c || !c->mem) return 2;
  if (c->fpu_cw == 0) c->fpu_cw = 0x037f;  // x87 reset control word
  decoder d{c, false};
  for (u64 n = 0; n < max_instructions; ++n) {
    // A trap is an address outside the mapped window.
    if (c->eip < c->mem_va || c->eip >= c->mem_va + c->mem_size) {
      if (!c->trap) { c->stop_code = 0x80000003u; return 1; }
      int r = c->trap(c, c->eip, c->trap_user);
      if (r) { c->stop_code = (u32)r; return 1; }
      continue;
    }
    const u32 op_va = c->eip;
    u8 op = d.byte();
    // Segment/operand/REP prefixes. FS/GS are real on 32-bit Windows (TEB /
    // TLS), so their bases are applied to the effective address.
    d.seg_base = 0;
    d.ops16 = false;
    d.rep = 0;
    while (op == 0x64 || op == 0x65 || op == 0x26 || op == 0x2e ||
           op == 0x36 || op == 0x3e || op == 0xf2 || op == 0xf3 ||
           op == 0x66 || op == 0xf0) {
      if (op == 0x64) d.seg_base = c->fs_base;
      if (op == 0x65) d.seg_base = c->gs_base;
      if (op == 0x66) d.ops16 = true;
      if (op == 0xf3) d.rep = 1;
      if (op == 0xf2) d.rep = 2;
      op = d.byte();
      if (d.fault) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = op_va; return 2; }
    }
    if (d.fault) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = op_va; return 2; }
    if (g_x86_trace) g_x86_trace(op_va, op, c->r[X86_ESP]);
    switch (op) {
      case 0x40: case 0x41: case 0x42: case 0x43:          // inc r32/r16
      case 0x44: case 0x45: case 0x46: case 0x47:
      case 0x48: case 0x49: case 0x4a: case 0x4b:          // dec r32/r16
      case 0x4c: case 0x4d: case 0x4e: case 0x4f: {
        const int ri = op & 7;
        const bool dec = (op & 8) != 0;
        if (d.ops16) {
          const u32 before = c->r[ri] & 0xffffu;
          const u32 res = (dec ? before - 1 : before + 1) & 0xffffu;
          c->r[ri] = (c->r[ri] & 0xffff0000u) | res;
          set_incdec_flags(c, before, res, 16, dec);
        } else {
          const u32 before = c->r[ri];
          const u32 res = dec ? before - 1 : before + 1;
          c->r[ri] = res;
          set_incdec_flags(c, before, res, 32, dec);
        }
        break; }
      case 0x04: case 0x0c: case 0x14: case 0x1c:          // AL, imm8
      case 0x24: case 0x2c: case 0x34: case 0x3c: {
        const unsigned kind = (op >> 3) & 7;
        const u8 imm = d.byte();
        if (d.fault) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = op_va; return 2; }
        const u32 a = c->r[X86_EAX] & 0xffu;
        const u32 r = alu_op(d, kind, a, imm, (c->eflags & CF) ? 1u : 0u, 8);
        if (kind != 7) c->r[X86_EAX] = (c->r[X86_EAX] & 0xffffff00u) | r;
        break; }
      case 0x05: case 0x0d: case 0x15: case 0x1d:          // eAX, imm32/imm16
      case 0x25: case 0x2d: case 0x35: case 0x3d: {
        const unsigned kind = (op >> 3) & 7;
        const unsigned w = d.ops16 ? 16 : 32;
        const u32 imm = d.ops16 ? (u32)d.i16() : d.i32();
        if (d.fault) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = op_va; return 2; }
        const u32 a = get_reg_op(d, X86_EAX);
        const u32 r = alu_op(d, kind, a, imm, (c->eflags & CF) ? 1u : 0u, w);
        if (kind != 7) set_reg_op(d, X86_EAX, r);           // cmp writes no result
        break; }
      case 0x11: case 0x13: case 0x19: case 0x1b: {       // ADC / SBB
        modrm_t m; decode_modrm(d, m);
        if (d.fault) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = op_va; return 2; }
        const unsigned w = d.ops16 ? 16 : 32;
        const u32 a = read_rm(d, m);
        const u32 b = d.ops16 ? (c->r[m.reg] & 0xffffu) : c->r[m.reg];
        if (d.fault) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = op_va; return 2; }
        const u32 cin = (c->eflags & CF) ? 1u : 0u;
        const bool reg_dst = (op & 2) != 0, sub = (op & 8) != 0;
        const u32 lhs = reg_dst ? b : a, rhs = reg_dst ? a : b;
        const u32 res = sub ? lhs - rhs - cin : lhs + rhs + cin;
        if (reg_dst) set_reg_op(d, m.reg, res); else write_rm(d, m, res);
        if (sub) set_sub_flags_w(c, lhs, rhs, cin, res, w);
        else set_add_flags_w(c, lhs, rhs, cin, res, w);
        break; }
      case 0xf8: c->eflags &= ~CF; break;                 // clc
      case 0xf9: c->eflags |= CF; break;                  // stc
      case 0xf5: c->eflags ^= CF; break;                  // cmc
      case 0xfc: c->eflags &= ~DF; break;                 // cld
      case 0xfd: c->eflags |= DF; break;                  // std
      case 0x98:                                          // cbw / cwde
        if (d.ops16) c->r[X86_EAX] = (c->r[X86_EAX] & 0xffff0000u) | (u32)(u16)(i16)(i8)(c->r[X86_EAX] & 0xffu);
        else c->r[X86_EAX] = (u32)(i32)(i16)(c->r[X86_EAX] & 0xffffu);
        break;
      case 0x99:                                          // cwd / cdq
        if (d.ops16) c->r[X86_EDX] = (c->r[X86_EDX] & 0xffff0000u) | ((c->r[X86_EAX] & 0x8000u) ? 0xffffu : 0u);
        else c->r[X86_EDX] = (c->r[X86_EAX] & 0x80000000u) ? 0xffffffffu : 0u;
        break;
      case 0xa4: case 0xa5: case 0xa6: case 0xa7:          // MOVS / CMPS
      case 0xaa: case 0xab: case 0xac: case 0xad:          // STOS / LODS
      case 0xae: case 0xaf: {                              // SCAS
        const u32 step = (op & 1) ? (d.ops16 ? 2u : 4u) : 1u;
        const bool down = (c->eflags & DF) != 0;
        u32 n = d.rep ? c->r[X86_ECX] : 1u;
        const bool compare = op == 0xa6 || op == 0xa7 || op == 0xae || op == 0xaf;
        while (n) {
          u32 src = 0, dstv = 0;
          int bad = 0;
          if (op == 0xa4 || op == 0xa5) {
            bad |= trt_x86_mem_read(c, c->r[X86_ESI], step, &src);
            bad |= trt_x86_mem_write(c, c->r[X86_EDI], step, &src);
            c->r[X86_ESI] += down ? (u32)-(i32)step : step;
            c->r[X86_EDI] += down ? (u32)-(i32)step : step;
          } else if (op == 0xaa || op == 0xab) {
            u32 v = c->r[X86_EAX];
            bad |= trt_x86_mem_write(c, c->r[X86_EDI], step, &v);
            c->r[X86_EDI] += down ? (u32)-(i32)step : step;
          } else if (op == 0xac || op == 0xad) {
            bad |= trt_x86_mem_read(c, c->r[X86_ESI], step, &src);
            if (step == 1) c->r[X86_EAX] = (c->r[X86_EAX] & 0xffffff00u) | (src & 0xffu);
            else if (step == 2) c->r[X86_EAX] = (c->r[X86_EAX] & 0xffff0000u) | (src & 0xffffu);
            else c->r[X86_EAX] = src;
            c->r[X86_ESI] += down ? (u32)-(i32)step : step;
          } else if (op == 0xa6 || op == 0xa7) {
            bad |= trt_x86_mem_read(c, c->r[X86_ESI], step, &src);
            bad |= trt_x86_mem_read(c, c->r[X86_EDI], step, &dstv);
            set_sub_flags_w(c, src, dstv, 0, src - dstv, step * 8);
            c->r[X86_ESI] += down ? (u32)-(i32)step : step;
            c->r[X86_EDI] += down ? (u32)-(i32)step : step;
          } else {
            bad |= trt_x86_mem_read(c, c->r[X86_EDI], step, &dstv);
            const u32 acc = c->r[X86_EAX] & width_mask(step * 8);
            set_sub_flags_w(c, acc, dstv, 0, acc - dstv, step * 8);
            c->r[X86_EDI] += down ? (u32)-(i32)step : step;
          }
          if (bad) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = op_va; return 2; }
          if (!d.rep) break;
          n--;
          c->r[X86_ECX] = n;
          if (compare && n) {
            const bool zf = (c->eflags & ZF) != 0;
            if (d.rep == 1 && !zf) break;
            if (d.rep == 2 && zf) break;
          }
        }
        break; }
      case 0xf4: return 0;                                // hlt
      case 0xcc: c->stop_code = 0x80000003u; return 1;    // int3
      case 0xc2: {                                        // ret imm16
        u32 sp = c->r[X86_ESP], dest = 0;
        if (trt_x86_mem_read(c, sp, 4, &dest)) { c->stop_code = sp; return 2; }
        u16 extra = d.i16();
        c->r[X86_ESP] = sp + 4 + extra;
        c->eip = dest;
        break;
      }
      case 0xc3: {                                        // ret
        u32 sp = c->r[X86_ESP];
        u32 dest = 0;
        if (trt_x86_mem_read(c, sp, 4, &dest)) { c->stop_code = sp; return 2; }
        c->r[X86_ESP] = sp + 4;
        c->eip = dest;
        break;
      }
      case 0xc9:                                          // leave
        c->r[X86_ESP] = c->r[X86_EBP];
        { u32 dest = 0;
          if (trt_x86_mem_read(c, c->r[X86_ESP], 4, &dest)) {
            g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = c->r[X86_ESP]; return 2;
          }
          c->r[X86_ESP] += 4; c->r[X86_EBP] = dest; }
        break;
      case 0xe8: {                                        // call rel32
        u32 rel = d.i32();
        u32 sp = c->r[X86_ESP] - 4;
        if (trt_x86_mem_write(c, sp, 4, &c->eip)) { c->stop_code = sp; return 2; }
        c->r[X86_ESP] = sp;
        c->eip += rel;
        break;
      }
      case 0xe9: c->eip += d.i32(); break;                // jmp rel32
      case 0xeb: { u8 r = d.byte(); c->eip += (u32)(i8)r; break; }
      case 0xe0: case 0xe1: case 0xe2: {                   // loop/loopne/loope
        u8 rel = d.byte();
        --c->r[X86_ECX];
        bool take = c->r[X86_ECX] != 0;
        if (op == 0xe0) take = take && !(c->eflags & ZF);
        if (op == 0xe1) take = take && (c->eflags & ZF);
        if (take) c->eip += (u32)(i8)rel;
        break; }
      case 0xe3: { u8 r = d.byte();                        // jecxz
        if (!c->r[X86_ECX]) c->eip += (u32)(i8)r; break; }
      case 0x68: { u32 v = d.i32();                       // push imm32
        u32 sp = c->r[X86_ESP] - 4;
        if (trt_x86_mem_write(c, sp, 4, &v)) { c->stop_code = sp; return 2; }
        c->r[X86_ESP] = sp; break; }
      case 0x6a: { u8 v = d.byte();                       // push imm8
        u32 w = (u32)(i8)v, sp = c->r[X86_ESP] - 4;
        if (trt_x86_mem_write(c, sp, 4, &w)) { c->stop_code = sp; return 2; }
        c->r[X86_ESP] = sp; break; }
      case 0x00: case 0x02: case 0x08: case 0x0a:
      case 0x10: case 0x12: case 0x18: case 0x1a:
      case 0x20: case 0x22: case 0x28: case 0x2a: case 0x30:
      case 0x32: case 0x38: case 0x3a: case 0x84:
      case 0x88: case 0x8a: case 0xc6: {                   // 8-bit ALU/mov
        // 0x85 (TEST r/m32, r32) used to be decoded here as an 8-bit TEST,
        // so TEST EAX,EBX only compared AL with BL.
        modrm_t m; decode_modrm(d, m);
        if (d.fault) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = op_va; return 2; }
        u8 a = read_rm8(d, m), b = get_reg8(c, m.reg), r = 0;
        if (d.fault) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = op_va; return 2; }
        const u32 cin = (c->eflags & CF) ? 1u : 0u;
        enum { F_NONE, F_LOGIC, F_ADD, F_ADC, F_SUB, F_SBB } fk = F_NONE;
        u32 fa = 0, fb = 0;
        switch (op) {
          case 0x00: r = a + b; write_rm8(d, m, r); fk = F_ADD; fa = a; fb = b; break;
          case 0x02: r = b + a; set_reg8(c, m.reg, r); fk = F_ADD; fa = b; fb = a; break;
          case 0x08: r = a | b; write_rm8(d, m, r); fk = F_LOGIC; break;
          case 0x0a: r = b | a; set_reg8(c, m.reg, r); fk = F_LOGIC; break;
          case 0x10: r = (u8)(a + b + cin); write_rm8(d, m, r); fk = F_ADC; fa = a; fb = b; break;
          case 0x12: r = (u8)(b + a + cin); set_reg8(c, m.reg, r); fk = F_ADC; fa = b; fb = a; break;
          case 0x18: r = (u8)(a - b - cin); write_rm8(d, m, r); fk = F_SBB; fa = a; fb = b; break;
          case 0x1a: r = (u8)(b - a - cin); set_reg8(c, m.reg, r); fk = F_SBB; fa = b; fb = a; break;
          case 0x20: r = a & b; write_rm8(d, m, r); fk = F_LOGIC; break;
          case 0x22: r = b & a; set_reg8(c, m.reg, r); fk = F_LOGIC; break;
          case 0x28: r = a - b; write_rm8(d, m, r); fk = F_SUB; fa = a; fb = b; break;
          case 0x2a: r = b - a; set_reg8(c, m.reg, r); fk = F_SUB; fa = b; fb = a; break;
          case 0x30: r = a ^ b; write_rm8(d, m, r); fk = F_LOGIC; break;
          case 0x32: r = b ^ a; set_reg8(c, m.reg, r); fk = F_LOGIC; break;
          case 0x38: r = a - b; fk = F_SUB; fa = a; fb = b; break;
          case 0x3a: r = b - a; fk = F_SUB; fa = b; fb = a; break;
          case 0x84: r = a & b; fk = F_LOGIC; break;
          case 0x88: write_rm8(d, m, b); break;
          case 0x8a: set_reg8(c, m.reg, a); break;
          case 0xc6: r = d.byte(); write_rm8(d, m, r); break;
        }
        switch (fk) {
          case F_LOGIC: set_logic_flags_w(c, r, 8); break;
          case F_ADD: set_add_flags_w(c, fa, fb, 0, r, 8); break;
          case F_ADC: set_add_flags_w(c, fa, fb, cin, r, 8); break;
          case F_SUB: set_sub_flags_w(c, fa, fb, 0, r, 8); break;
          case F_SBB: set_sub_flags_w(c, fa, fb, cin, r, 8); break;
          default: break;
        }
        if (d.fault) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = op_va; return 2; }
        break;
      }
      case 0x80: case 0x82: {                              // group-1 r/m8, imm8
        modrm_t m; decode_modrm(d, m);
        if (d.fault) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = op_va; return 2; }
        const u8 a = read_rm8(d, m);
        const u8 imm = d.byte();
        if (d.fault) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = op_va; return 2; }
        const unsigned kind = (unsigned)m.reg;
        const u32 r = alu_op(d, kind, a, imm, (c->eflags & CF) ? 1u : 0u, 8);
        if (kind != 7) write_rm8(d, m, (u8)r);             // cmp writes no result
        if (d.fault) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = op_va; return 2; }
        break; }
      case 0xa8: {                                        // test AL, imm8
        const u8 imm = d.byte();
        if (d.fault) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = op_va; return 2; }
        set_logic_flags_w(c, (c->r[X86_EAX] & imm), 8);
        break; }
      case 0xa9: {                                        // test eAX, imm32/imm16
        const unsigned w = d.ops16 ? 16 : 32;
        const u32 imm = d.ops16 ? (u32)d.i16() : d.i32();
        if (d.fault) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = op_va; return 2; }
        set_logic_flags_w(c, get_reg_op(d, X86_EAX) & imm, w);
        break; }
      case 0x86: case 0x87: {                             // xchg r/m, r
        modrm_t m; decode_modrm(d, m);
        if (d.fault) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = op_va; return 2; }
        if (op == 0x86) {
          const u8 a = read_rm8(d, m), b = get_reg8(c, m.reg);
          if (d.fault) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = op_va; return 2; }
          write_rm8(d, m, b);
          set_reg8(c, m.reg, a);
        } else {
          const u32 a = read_rm(d, m), b = get_reg_op(d, m.reg);
          if (d.fault) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = op_va; return 2; }
          write_rm(d, m, b);
          set_reg_op(d, m.reg, a);
        }
        if (d.fault) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = op_va; return 2; }
        break; }
      case 0x69: case 0x6b: {                             // imul r, r/m, imm
        modrm_t m; decode_modrm(d, m);
        if (d.fault) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = op_va; return 2; }
        const u32 a = read_rm(d, m);
        const unsigned w = d.ops16 ? 16 : 32;
        const i64 imm = (op == 0x6b) ? (i64)(i8)d.byte()
                       : (w == 16) ? (i64)(i16)d.i16() : (i64)(i32)d.i32();
        if (d.fault) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = op_va; return 2; }
        const i64 p = (w == 16) ? (i64)(i16)(a & 0xffffu) * imm
                                : (i64)(i32)a * imm;
        const u32 r = (u32)p & width_mask(w);
        set_reg_op(d, m.reg, r);
        const i64 ext = (w == 16) ? (i64)(i16)r : (i64)(i32)r;
        c->eflags &= ~(CF | OF);
        if (p != ext) c->eflags |= CF | OF;               // signed truncation
        break; }
      case 0x9c: {                                        // pushf / pushfd
        const u32 v = c->eflags | 0x2u;
        const u32 sp = c->r[X86_ESP] - 4;
        if (trt_x86_mem_write(c, sp, 4, &v)) { c->stop_code = sp; return 2; }
        c->r[X86_ESP] = sp;
        break; }
      case 0x9d: {                                        // popf / popfd
        u32 sp = c->r[X86_ESP], v = 0;
        if (trt_x86_mem_read(c, sp, 4, &v)) { c->stop_code = sp; return 2; }
        c->r[X86_ESP] = sp + 4;
        c->eflags = v | 0x2u;
        break; }
      case 0xf6: {                                        // group-3 r/m8
        modrm_t m; decode_modrm(d, m);
        if (d.fault) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = op_va; return 2; }
        const u8 a = read_rm8(d, m);
        if (d.fault) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = op_va; return 2; }
        switch (m.reg) {
          case 0: case 1: set_logic_flags_w(c, a & d.byte(), 8); break;
          case 2: write_rm8(d, m, (u8)~a); break;
          case 3: { const u8 r = (u8)(-(i8)a); write_rm8(d, m, r); set_sub_flags_w(c, 0, a, 0, r, 8); break; }
          case 4: { const u16 r = (u16)a * (u16)(c->r[X86_EAX] & 0xffu);
            c->r[X86_EAX] = (c->r[X86_EAX] & 0xffff0000u) | (r & 0xffffu);
            c->eflags &= ~(CF | OF); if (r & 0xff00u) c->eflags |= CF | OF; break; }
          case 5: { const i16 r = (i16)((i8)a * (i8)(c->r[X86_EAX] & 0xffu));
            c->r[X86_EAX] = (c->r[X86_EAX] & 0xffff0000u) | ((u16)r & 0xffffu);
            c->eflags &= ~(CF | OF); if (r != (i16)(i8)r) c->eflags |= CF | OF; break; }
          case 6: {                                       // div AL by r/m8
            if (a == 0) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = 0xC0000094u; return 2; }
            const u32 dividend = c->r[X86_EAX] & 0xffffu;
            const u32 q = dividend / a;
            if (q > 0xffu) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = 0xC0000094u; return 2; }
            c->r[X86_EAX] = (c->r[X86_EAX] & 0xffff0000u) | ((dividend % a) << 8) | (q & 0xffu);
            break; }
          default: {                                      // idiv AL by r/m8
            if (a == 0) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = 0xC0000094u; return 2; }
            const i32 dividend = (i16)(c->r[X86_EAX] & 0xffffu);
            const i32 divisor = (i8)a;
            const i32 q = dividend / divisor;
            if (q > 127 || q < -128) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = 0xC0000094u; return 2; }
            c->r[X86_EAX] = (c->r[X86_EAX] & 0xffff0000u) |
                            ((u32)(dividend % divisor) << 8 & 0xff00u) | ((u32)q & 0xffu);
            break; }
        }
        if (d.fault) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = op_va; return 2; }
        break; }
      case 0xfe: {                                        // inc/dec r/m8
        modrm_t m; decode_modrm(d, m);
        if (d.fault) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = op_va; return 2; }
        const bool dec = m.reg == 1;
        if (m.reg > 1) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = op_va; return 2; }
        const u8 before = read_rm8(d, m);
        if (d.fault) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = op_va; return 2; }
        const u8 res = (u8)(dec ? before - 1 : before + 1);
        write_rm8(d, m, res);
        set_incdec_flags(c, before, res, 8, dec);
        if (d.fault) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = op_va; return 2; }
        break; }
      case 0xb0: case 0xb1: case 0xb2: case 0xb3:          // mov r8, imm8
      case 0xb4: case 0xb5: case 0xb6: case 0xb7:
        set_reg8(c, op & 7, d.byte());
        break;
      case 0xa0: case 0xa1: case 0xa2: case 0xa3: {        // moffs moves
        u32 addr = d.d32() + d.seg_base;
        int bad = 0;
        if (op == 0xa0) { u8 v = 0; bad = trt_x86_mem_read(c, addr, 1, &v); c->r[X86_EAX] = (c->r[X86_EAX] & 0xffffff00u) | v; }
        else if (op == 0xa1) {
          if (d.ops16) { u16 v = 0; bad = trt_x86_mem_read(c, addr, 2, &v); c->r[X86_EAX] = (c->r[X86_EAX] & 0xffff0000u) | v; }
          else { u32 v = 0; bad = trt_x86_mem_read(c, addr, 4, &v); c->r[X86_EAX] = v; }
        }
        else if (op == 0xa2) { u8 v = (u8)c->r[X86_EAX]; bad = trt_x86_mem_write(c, addr, 1, &v); }
        else if (d.ops16) { u16 v = (u16)c->r[X86_EAX]; bad = trt_x86_mem_write(c, addr, 2, &v); }
        else { u32 v = c->r[X86_EAX]; bad = trt_x86_mem_write(c, addr, 4, &v); }
        if (bad || d.fault) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = bad ? addr : op_va; return 2; }
        break;
      }
      case 0xf7: {                                        // group-3 r/m32,imm
        modrm_t m; decode_modrm(d, m);
        if (d.fault) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = op_va; return 2; }
        u32 a = read_rm(d, m);
        if (d.fault) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = op_va; return 2; }
        if (m.reg == 0) { /* test imm32 */ set_logic_flags(c, a & d.i32()); }
        else if (m.reg == 2) { write_rm(d, m, ~a); }
        else if (m.reg == 3) { u32 r = (u32)(-(i32)a); write_rm(d, m, r); set_sub_flags(c, 0, a, r); }
        else if (m.reg == 4) { u64 r = (u64)a * (u64)c->r[X86_EAX];
          c->r[X86_EAX] = (u32)r; c->r[X86_EDX] = (u32)(r >> 32); }
        else if (m.reg == 5) { // IMUL: both operands are signed (a was zero-extended)
          i64 r = (i64)(i32)a * (i64)(i32)c->r[X86_EAX];
          c->r[X86_EAX] = (u32)r; c->r[X86_EDX] = (u32)((u64)r >> 32); }
        else if (m.reg == 6) { // DIV EDX:EAX by r/m32
          if (a == 0) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = 0xC0000094u; return 2; }
          const u64 dividend = ((u64)c->r[X86_EDX] << 32) | c->r[X86_EAX];
          const u64 q = dividend / a;
          if (q > 0xffffffffu) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = 0xC0000094u; return 2; }
          c->r[X86_EAX] = (u32)q; c->r[X86_EDX] = (u32)(dividend % a);
        }
        else if (m.reg == 7) { // IDIV EDX:EAX by r/m32
          const i64 dividend = (i64)(((u64)c->r[X86_EDX] << 32) | c->r[X86_EAX]);
          const i64 divisor = (i64)(i32)a;
          if (divisor == 0) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = 0xC0000094u; return 2; }
          // INT64_MIN / -1 is undefined in C++; it is also a quotient overflow.
          if (dividend == (-9223372036854775807LL - 1) && divisor == -1) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = 0xC0000094u; return 2; }
          const i64 q = dividend / divisor;
          if (q > 2147483647LL || q < -2147483648LL) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = 0xC0000094u; return 2; }
          c->r[X86_EAX] = (u32)q; c->r[X86_EDX] = (u32)(dividend % divisor);
        }
        else { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = op_va; return 2; }
        break;
      }
      case 0xc0: case 0xd0: case 0xd2: {                  // 8-bit shift group
        modrm_t m; decode_modrm(d, m);
        if (d.fault) { c->stop_code = op_va; return 2; }
        u8 a = read_rm8(d, m);
        unsigned n = (op == 0xc0) ? d.byte() : (op == 0xd0) ? 1
                                                           : (c->r[X86_ECX] & 31);
        u8 res = (u8)apply_shift_w(m.reg, a, n, 8);
        write_rm8(d, m, res);
        if (n) set_szp_flags(c, res, 8);
        if (d.fault) { c->stop_code = op_va; return 2; }
        break;
      }
      case 0xc1: case 0xd1: case 0xd3: {                   // shift/rotate group
        modrm_t m; decode_modrm(d, m);
        if (d.fault) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = op_va; return 2; }
        u32 a = read_rm(d, m);
        unsigned n = (op == 0xc1) ? d.byte() : (op == 0xd1) ? 1
                                                          : (c->r[X86_ECX] & 31);
        const unsigned w = d.ops16 ? 16 : 32;
        u32 res = apply_shift_w(m.reg, a, n, w);
        write_rm(d, m, res);
        if (d.fault) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = op_va; return 2; }
        if (n & 31u) set_szp_flags(c, res, w);  // count 0 leaves flags unchanged
        break;
      }
      case 0xd8: case 0xd9: case 0xda: case 0xdb:          // x87
      case 0xdc: case 0xdd: case 0xde: case 0xdf:
        if (x87_exec(d, op)) {
          g_last_opcode = op; g_last_fault_va = op_va;
          c->stop_code = op_va; return 2;
        }
        if (d.fault) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = op_va; return 2; }
        break;
      case 0x0f: {                                        // two-byte opcodes
        u8 sub = d.byte();
        if (d.fault) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = op_va; return 2; }
        const bool p66 = d.ops16, f3 = d.rep == 1, f2 = d.rep == 2;
        if (sub == 0x31) {                                 // rdtsc
          static u64 ticks = 0;
          c->r[X86_EAX] = (u32)ticks;
          c->r[X86_EDX] = (u32)(ticks++ >> 32);
        } else if (sub == 0x1f) {                          // nop r/m (multi-byte nop)
          modrm_t m; decode_modrm(d, m);
          if (d.fault) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = op_va; return 2; }
        } else if ((sub & 0xf0) == 0x40) {                 // cmovcc r, r/m
          modrm_t m; decode_modrm(d, m);
          if (d.fault) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = op_va; return 2; }
          if (jcc(sub & 0xf, c->eflags)) set_reg_op(d, m.reg, read_rm(d, m));
          if (d.fault) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = op_va; return 2; }
        } else if (sub == 0xaf) {                          // imul r, r/m
          modrm_t m; decode_modrm(d, m);
          if (d.fault) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = op_va; return 2; }
          const u32 a = read_rm(d, m);
          const u32 b = get_reg_op(d, m.reg);
          const unsigned w = d.ops16 ? 16 : 32;
          if (d.fault) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = op_va; return 2; }
          const i64 p = (w == 16) ? (i64)(i16)(a & 0xffffu) * (i64)(i16)(b & 0xffffu)
                                  : (i64)(i32)a * (i64)(i32)b;
          const u32 r = (u32)p & width_mask(w);
          set_reg_op(d, m.reg, r);
          const i64 ext = (w == 16) ? (i64)(i16)r : (i64)(i32)r;
          c->eflags &= ~(CF | OF);
          if (p != ext) c->eflags |= CF | OF;
        } else if (sub == 0xb0 || sub == 0xb1) {           // cmpxchg r/m, r
          modrm_t m; decode_modrm(d, m);
          if (d.fault) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = op_va; return 2; }
          const unsigned w = (sub == 0xb0) ? 8 : (d.ops16 ? 16 : 32);
          const u32 acc = (w == 8) ? (c->r[X86_EAX] & 0xffu) : get_reg_op(d, X86_EAX);
          const u32 src = (w == 8) ? get_reg8(c, m.reg) : get_reg_op(d, m.reg);
          const u32 dst = (w == 8) ? read_rm8(d, m) : read_rm(d, m);
          if (d.fault) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = op_va; return 2; }
          set_sub_flags_w(c, acc, dst, 0, acc - dst, w);
          if (acc == dst) {
            if (w == 8) write_rm8(d, m, (u8)src); else write_rm(d, m, src);
          } else {
            if (w == 8) c->r[X86_EAX] = (c->r[X86_EAX] & 0xffffff00u) | dst;
            else set_reg_op(d, X86_EAX, dst);
          }
        } else if (sub == 0xc0 || sub == 0xc1) {           // xadd r/m, r
          modrm_t m; decode_modrm(d, m);
          if (d.fault) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = op_va; return 2; }
          const unsigned w = (sub == 0xc0) ? 8 : (d.ops16 ? 16 : 32);
          if (w == 8) {
            const u8 d0 = read_rm8(d, m), s0 = get_reg8(c, m.reg);
            const u8 r = (u8)(d0 + s0);
            write_rm8(d, m, r);
            set_reg8(c, m.reg, d0);
            set_add_flags_w(c, d0, s0, 0, r, 8);
          } else {
            const u32 d0 = read_rm(d, m), s0 = get_reg_op(d, m.reg);
            const u32 r = d0 + s0;
            write_rm(d, m, r);
            set_reg_op(d, m.reg, d0);
            set_add_flags_w(c, d0, s0, 0, r, w);
          }
        } else if (sub == 0xb6 || sub == 0xb7 || sub == 0xbe || sub == 0xbf) {
          modrm_t m; decode_modrm(d, m);
          if (d.fault) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = op_va; return 2; }
          u32 v = 0;
          const int len = (sub == 0xb6 || sub == 0xbe) ? 1 : 2;
          if (m.mod == 3) v = (len == 1) ? get_reg8(c, m.rm) : (c->r[m.rm] & 0xffffu);
          else {
            u8 tmp[4] = {};
            if (trt_x86_mem_read(c, m.va, (u32)len, tmp)) d.fault = true;
            v = (len == 1) ? tmp[0] : (u32)(u16)(tmp[0] | (tmp[1] << 8));
          }
          const bool sign = sub == 0xbe || sub == 0xbf;
          if (sign && ((len == 1 && (v & 0x80)) || (len == 2 && (v & 0x8000))))
            v |= (len == 1) ? 0xffffff00u : 0xffff0000u;
          if (d.ops16) c->r[m.reg] = (c->r[m.reg] & 0xffff0000u) | (v & 0xffffu);
          else c->r[m.reg] = v;
        } else if (sub == 0x10 || sub == 0x11) {           // movups/movupd/movss/movsd
          modrm_t m; decode_modrm(d, m);
          if (d.fault) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = op_va; return 2; }
          if (f3 || f2) {
            const u32 n = f3 ? 4u : 8u;
            u32 tmp[4] = {};
            if (sub == 0x11) { memcpy(tmp, c->xmm[m.reg], n); sse_store(d, m, tmp, n); }
            else {
              sse_load(d, m, tmp, n);
              if (m.mod == 3) memset(c->xmm[m.reg], 0, 16);  // reg,reg zeroes upper
              memcpy(c->xmm[m.reg], tmp, n);
            }
          } else if (sub == 0x11) {
            sse_store(d, m, c->xmm[m.reg], 16);
          } else {
            u32 tmp[4];
            sse_load(d, m, tmp, 16);
            memcpy(c->xmm[m.reg], tmp, 16);
          }
        } else if (sub == 0x28 || sub == 0x29) {           // movaps/movapd
          modrm_t m; decode_modrm(d, m);
          if (d.fault) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = op_va; return 2; }
          if (sub == 0x29) {
            sse_store(d, m, c->xmm[m.reg], 16);
          } else {
            u32 tmp[4];
            sse_load(d, m, tmp, 16);
            memcpy(c->xmm[m.reg], tmp, 16);
          }
        } else if (sub == 0x57) {                          // xorps / xorpd
          modrm_t m; decode_modrm(d, m);
          if (d.fault) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = op_va; return 2; }
          u32 src[4] = {};
          sse_load(d, m, src, 16);
          for (int k = 0; k < 4; ++k) c->xmm[m.reg][k] ^= src[k];
        } else if (sub == 0x58 || sub == 0x59 || sub == 0x5c ||
                   sub == 0x5e || sub == 0x51) {           // add/mul/sub/div/sqrt
          modrm_t m; decode_modrm(d, m);
          if (d.fault) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = op_va; return 2; }
          const unsigned kind = (sub == 0x58) ? 0 : (sub == 0x59) ? 1
                              : (sub == 0x5c) ? 2 : (sub == 0x5e) ? 3 : 4;
          sse_arith(d, kind, m.reg, m, p66 || f2, f3 || f2);
        } else if (sub == 0x2a) {                          // cvtsi2ss / cvtsi2sd
          modrm_t m; decode_modrm(d, m);
          if (d.fault) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = op_va; return 2; }
          const i32 v = (i32)read_gpr_rm32(d, m);
          if (d.fault) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = op_va; return 2; }
          if (f3) st_f32_lane(c->xmm[m.reg], 0, (double)v);
          else st_f64_lane(c->xmm[m.reg], 0, (double)v);
        } else if (sub == 0x2c || sub == 0x2d) {           // cvttss2si/cvtss2si...
          modrm_t m; decode_modrm(d, m);
          if (d.fault) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = op_va; return 2; }
          u32 tmp[4] = {};
          const bool dbl = f2;
          sse_load(d, m, tmp, dbl ? 8u : 4u);
          if (d.fault) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = op_va; return 2; }
          const double v = dbl ? f64_lane(tmp, 0) : f32_lane(tmp, 0);
          c->r[m.reg] = (u32)sse_to_i32(v, sub == 0x2c);
        } else if (sub == 0x2e || sub == 0x2f) {           // ucomis* / comis*
          modrm_t m; decode_modrm(d, m);
          if (d.fault) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = op_va; return 2; }
          u32 tmp[4] = {};
          const bool dbl = p66;
          sse_load(d, m, tmp, dbl ? 8u : 4u);
          if (d.fault) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = op_va; return 2; }
          const double a = dbl ? f64_lane(c->xmm[m.reg], 0) : f32_lane(c->xmm[m.reg], 0);
          const double b = dbl ? f64_lane(tmp, 0) : f32_lane(tmp, 0);
          sse_compare_flags(c, a, b, sub == 0x2e);
        } else if (sub == 0x5a) {                          // cvtss2sd/cvtsd2ss/cvtps2pd/cvtpd2ps
          modrm_t m; decode_modrm(d, m);
          if (d.fault) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = op_va; return 2; }
          u32 src[4] = {};
          if (f3) {
            sse_load(d, m, src, 4);
            st_f64_lane(c->xmm[m.reg], 0, f32_lane(src, 0));
          } else if (f2) {
            sse_load(d, m, src, 8);
            st_f32_lane(c->xmm[m.reg], 0, f64_lane(src, 0));
          } else if (p66) {
            sse_load(d, m, src, 16);
            for (int k = 0; k < 2; ++k) st_f32_lane(c->xmm[m.reg], k, f64_lane(src, k));
          } else {
            sse_load(d, m, src, 8);
            for (int k = 0; k < 2; ++k) st_f64_lane(c->xmm[m.reg], k, f32_lane(src, k));
          }
        } else if ((sub == 0x6f || sub == 0x7f) && (p66 || f3)) {  // movdqa/movdqu
          modrm_t m; decode_modrm(d, m);
          if (d.fault) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = op_va; return 2; }
          if (sub == 0x7f) {
            sse_store(d, m, c->xmm[m.reg], 16);
          } else {
            u32 tmp[4];
            sse_load(d, m, tmp, 16);
            memcpy(c->xmm[m.reg], tmp, 16);
          }
        } else if ((sub == 0x6e || sub == 0x7e) && p66) {  // movd
          modrm_t m; decode_modrm(d, m);
          if (d.fault) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = op_va; return 2; }
          if (sub == 0x6e) {
            const u32 v = read_gpr_rm32(d, m);
            memset(c->xmm[m.reg], 0, 16);
            memcpy(c->xmm[m.reg], &v, 4);
          } else {
            write_gpr_rm32(d, m, c->xmm[m.reg][0]);
          }
        } else if (sub == 0xef && p66) {                   // pxor
          modrm_t m; decode_modrm(d, m);
          if (d.fault) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = op_va; return 2; }
          u32 src[4] = {};
          sse_load(d, m, src, 16);
          for (int k = 0; k < 4; ++k) c->xmm[m.reg][k] ^= src[k];
        } else if ((sub & 0xf0) == 0x80) {                 // jcc rel32
          u32 rel = d.i32();
          if (jcc(sub & 0xf, c->eflags)) c->eip += rel;
        } else { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = op_va; return 2; }
        if (d.fault) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = op_va; return 2; }
        break; }
      default:
        if ((op & 0xf0) == 0x70) {                        // jcc rel8
          u8 r = d.byte();
          if (jcc(op & 0xf, c->eflags)) c->eip += (u32)(i8)r;
        } else if ((op & 0xf8) == 0xb8) {                 // mov r32/r16, imm
          if (d.ops16) set_reg_op(d, op & 7, d.i16());
          else c->r[op & 7] = d.i32();
        } else if ((op & 0xf8) == 0x50) {                 // push r32
          u32 sp = c->r[X86_ESP] - 4;
          if (trt_x86_mem_write(c, sp, 4, &c->r[op & 7])) { c->stop_code = sp; return 2; }
          c->r[X86_ESP] = sp;
        } else if ((op & 0xf8) == 0x58) {                 // pop r32
          u32 sp = c->r[X86_ESP], v = 0;
          if (trt_x86_mem_read(c, sp, 4, &v)) { c->stop_code = sp; return 2; }
          c->r[X86_ESP] = sp + 4; c->r[op & 7] = v;
        } else if ((op & 0xf8) == 0x90) {                 // nop / xchg eAX, r
          const int ri = op & 7;
          const u32 t = c->r[X86_EAX];
          c->r[X86_EAX] = c->r[ri];
          c->r[ri] = t;
        } else if (op == 0x9e || op == 0x9f) {            // sahf / lahf
          if (op == 0x9e) {
            const u32 f = c->r[X86_EAX] & 0xffffu;
            c->eflags = (c->eflags & ~0xd5u) | (f & 0xd5u) | 0x2u;
          } else {
            c->r[X86_EAX] = (c->r[X86_EAX] & 0xffff00ffu) |
                            ((c->eflags & 0xd5u) | 0x2u) << 8;
          }
        } else if (op == 0x89 || op == 0x8b || op == 0x01 ||
                   op == 0x03 || op == 0x29 || op == 0x2b ||
                   op == 0x31 || op == 0x33 || op == 0x39 ||
                   op == 0x3b || op == 0x09 || op == 0x0b ||
                   op == 0x85 || op == 0x81 || op == 0xc7 ||
                   op == 0x8d || op == 0x83 || op == 0xff) {
          modrm_t m; decode_modrm(d, m);
          if (d.fault) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = op_va; return 2; }
          u32 a = read_rm(d, m);
          u32 b = d.ops16 ? (c->r[m.reg] & 0xffffu) : c->r[m.reg];
          u32 res = 0;
          if (d.fault) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = op_va; return 2; }
          switch (op) {
            case 0x89: write_rm(d, m, b); break;          // mov r/m, r
            case 0x8b: set_reg_op(d, m.reg, a); break;            // mov r, r/m
            case 0x09: res = a | b; write_rm(d, m, res); set_logic_flags(c, res); break;
            case 0x0b: res = b | a; set_reg_op(d, m.reg, res); set_logic_flags(c, res); break;

            case 0x01: res = a + b; write_rm(d, m, res); set_add_flags(c, a, b, res); break;
            case 0x03: res = b + a; set_reg_op(d, m.reg, res); set_add_flags(c, b, a, res); break;
            case 0x29: res = a - b; write_rm(d, m, res); set_sub_flags(c, a, b, res); break;
            case 0x2b: res = b - a; set_reg_op(d, m.reg, res); set_sub_flags(c, b, a, res); break;
            case 0x31: res = a ^ b; write_rm(d, m, res); set_logic_flags(c, res); break;
            case 0x33: res = b ^ a; set_reg_op(d, m.reg, res); set_logic_flags(c, res); break;
            case 0x39: set_sub_flags(c, a, b, a - b); break;   // cmp r/m, r
            case 0x3b: set_sub_flags(c, b, a, b - a); break;   // cmp r, r/m
            case 0x85: set_logic_flags(c, a & b); break;       // test
            case 0x8d: set_reg_op(d, m.reg, m.va); break;              // lea
            case 0xc7: res = d.ops16 ? d.i16() : d.i32(); write_rm(d, m, res); break;
            case 0xff: {                            // group-5 call/jmp/push/inc/dec
              if (m.reg == 0 || m.reg == 1) {       // inc/dec r/m32/r/m16
                const bool dec = m.reg == 1;
                const unsigned w = d.ops16 ? 16 : 32;
                const u32 before = a & width_mask(w);
                const u32 r = (dec ? before - 1 : before + 1) & width_mask(w);
                write_rm(d, m, r);
                set_incdec_flags(c, before, r, w, dec);
              } else if (m.reg == 2) {              // call near r/m32
                u32 sp = c->r[X86_ESP] - 4;
                if (trt_x86_mem_write(c, sp, 4, &c->eip)) { c->stop_code = sp; return 2; }
                c->r[X86_ESP] = sp;
                c->eip = a;
              } else if (m.reg == 4) {              // jmp near r/m32
                c->eip = a;
              } else if (m.reg == 6) {              // push r/m32
                u32 sp = c->r[X86_ESP] - 4;
                if (trt_x86_mem_write(c, sp, 4, &a)) { c->stop_code = sp; return 2; }
                c->r[X86_ESP] = sp;
              } else { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = op_va; return 2; }
              break; }
            case 0x81: { u32 imm = d.i32();                    // group-1 imm32
              if (m.reg == 0) { res = a + imm; write_rm(d, m, res); set_add_flags(c, a, imm, res); }
              else if (m.reg == 1) { res = a | imm; write_rm(d, m, res); set_logic_flags(c, res); }
              else if (m.reg == 4) { res = a & imm; write_rm(d, m, res); set_logic_flags(c, res); }
              else if (m.reg == 5) { res = a - imm; write_rm(d, m, res); set_sub_flags(c, a, imm, res); }
              else if (m.reg == 6) { res = a ^ imm; write_rm(d, m, res); set_logic_flags(c, res); }
              else if (m.reg == 7) set_sub_flags(c, a, imm, a - imm);
              else { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = op_va; return 2; }
              break; }
            case 0x83: { u8 imm = d.byte();                    // group-1 imm8
              if (m.reg == 0) { res = a + (u32)(i8)imm; write_rm(d, m, res); set_add_flags(c, a, (u32)(i8)imm, res); }
              else if (m.reg == 5) { res = a - (u32)(i8)imm; write_rm(d, m, res); set_sub_flags(c, a, (u32)(i8)imm, res); }
              else if (m.reg == 7) set_sub_flags(c, a, (u32)(i8)imm, a - (u32)(i8)imm);
              else if (m.reg == 1) { res = a | (u32)(i8)imm; write_rm(d, m, res); set_logic_flags(c, res); }
              else if (m.reg == 4) { res = a & (u32)(i8)imm; write_rm(d, m, res); set_logic_flags(c, res); }
              else if (m.reg == 6) { res = a ^ (u32)(i8)imm; write_rm(d, m, res); set_logic_flags(c, res); }
              else { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = op_va; return 2; }
              break; }
          }
        } else {
          g_last_opcode = op; g_last_fault_va = op_va;
          c->stop_code = op_va;
          return 2;  // fail-visible: name the first unsupported opcode
        }
    }
    if (d.fault) { g_last_opcode = op; g_last_fault_va = op_va; c->stop_code = op_va; return 2; }
  }
  c->stop_code = 0x80000004u;  // instruction budget = named hang
  return 2;
}
