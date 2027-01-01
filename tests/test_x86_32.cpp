// tiramisu/tests/test_x86_32.cpp
// Gate for the clean-room x86-32 interpreter: execute REAL 32-bit machine
// code (hand-encoded from the public opcode map) and a named trap.
#include "../src/trt/x86_32.h"

#include <cstdio>
#include <cstring>

static int fails = 0;
#define CHECK(c, m) do { if (!(c)) { ++fails; printf("  FAIL: %s (line %d)\n", m, __LINE__); } } while (0)

static trt_x86_ctx make_ctx(u8* code, size_t n, u32 va) {
  static u8 mem[256];
  memset(mem, 0, sizeof(mem));
  memcpy(mem, code, n);
  trt_x86_ctx c{};
  c.mem = mem; c.mem_va = va; c.mem_size = sizeof(mem);
  c.eip = va;
  c.r[X86_ESP] = va + 252;  // 4-byte aligned stack, clear of the code
  return c;
}

static int trap_stop(trt_x86_ctx*, u32, void*) { return 42; }

int main() {
  // mov eax,5 ; mov ecx,3 ; add eax,ecx ; hlt
  u8 add_code[] = {0xb8,5,0,0,0, 0xb9,3,0,0,0, 0x01,0xc8, 0xf4};
  {
    auto c = make_ctx(add_code, sizeof(add_code), 0x1000);
    CHECK(trt_x86_run(&c, 64) == 0, "arithmetic guest halted");
    CHECK(c.r[X86_EAX] == 8, "add produced 8 in eax");
  }

  // mov eax,0 ; mov ecx,3 ; add eax,1 ; sub ecx,1 ; jne -8 ; hlt
  u8 loop_code[] = {0xb8,0,0,0,0, 0xb9,3,0,0,0, 0x83,0xc0,1,
                    0x83,0xe9,1, 0x75,0xf8, 0xf4};
  {
    auto c = make_ctx(loop_code, sizeof(loop_code), 0x2000);
    CHECK(trt_x86_run(&c, 256) == 0, "loop guest halted");
    CHECK(c.r[X86_EAX] == 3 && c.r[X86_ECX] == 0, "loop ran exactly 3 times");
  }

  // mov eax,1 ; call +5 ; add eax,2 ; hlt ; nop ; add eax,3 ; ret
  u8 call_code[] = {0xb8,1,0,0,0, 0xe8,5,0,0,0, 0x83,0xc0,2, 0xf4,
                    0x90, 0x83,0xc0,3, 0xc3};
  {
    auto c = make_ctx(call_code, sizeof(call_code), 0x3000);
    CHECK(trt_x86_run(&c, 64) == 0, "call/ret guest halted");
    CHECK(c.r[X86_EAX] == 6, "call/ret reached the callee and returned");
  }

  // Unsupported opcode must be a NAMED stop, never a silent success.
  u8 bad_code[] = {0x0f,0x0b, 0xf4};  // ud2
  {
    auto c = make_ctx(bad_code, sizeof(bad_code), 0x4000);
    CHECK(trt_x86_run(&c, 16) == 2 && c.stop_code == 0x4000,
          "unsupported opcode stops named at its address");
  }

  // EIP outside the window routes to the trap callback.
  {
    auto c = make_ctx(add_code, sizeof(add_code), 0x5000);
    c.eip = 0x9000;
    c.trap = &trap_stop;
    CHECK(trt_x86_run(&c, 16) == 1 && c.stop_code == 42,
          "out-of-window EIP takes the named trap path");
  }

  // rdtsc (0f 31) then hlt.
  {
    u8 code[] = {0x0f,0x31, 0xf4};
    auto c = make_ctx(code, sizeof(code), 0x6000);
    CHECK(trt_x86_run(&c, 16) == 0, "rdtsc guest halted");
  }
  // movzx eax, byte [0x6200] where the byte is 0x80 -> 0x00000080.
  {
    u8 code[] = {0x0f,0xb6,0x05,0x80,0x61,0x00,0x00, 0xf4};
    auto c = make_ctx(code, sizeof(code), 0x6100);
    // place the immediate at relative offset 0x100 in the ctx window
    // (make_ctx zeroes the window; write through the public helper)
    u8 val = 0x80;
    trt_x86_mem_write(&c, 0x6180, 1, &val);
    CHECK(trt_x86_run(&c, 16) == 0 && c.r[X86_EAX] == 0x80,
          "movzx zero-extended a real memory byte");
  }
  // shl eax,3: mov eax,1 ; c1 e0 03 ; hlt -> eax=8.
  {
    u8 code[] = {0xb8,1,0,0,0, 0xc1,0xe0,3, 0xf4};
    auto c = make_ctx(code, sizeof(code), 0x7000);
    CHECK(trt_x86_run(&c, 16) == 0 && c.r[X86_EAX] == 8,
          "immediate shift produced 8");
  }
  // mov al,0x42 ; hlt -> eax low byte 0x42.
  {
    u8 code[] = {0xb0,0x42, 0xf4};
    auto c = make_ctx(code, sizeof(code), 0x8000);
    CHECK(trt_x86_run(&c, 16) == 0 && (c.r[X86_EAX] & 0xff) == 0x42,
          "8-bit immediate mov wrote AL");
  }
  // loop: mov ecx,3 ; loop -2 ; hlt -> ecx=0.
  {
    u8 code[] = {0xb9,3,0,0,0, 0xe2,0xfe, 0xf4};
    auto c = make_ctx(code, sizeof(code), 0x9000);
    CHECK(trt_x86_run(&c, 32) == 0 && c.r[X86_ECX] == 0,
          "loop decremented ECX to zero and exited");
  }

  // 0x66 operand-size prefix: mov ax,imm16 preserves the upper half of eax.
  {
    u8 code[] = {0xb8,0x00,0x00,0xff,0xff, 0x66,0xb8,0x34,0x12, 0xf4};
    auto c = make_ctx(code, sizeof(code), 0xa000);
    CHECK(trt_x86_run(&c, 32) == 0 && c.r[X86_EAX] == 0xffff1234u,
          "66h prefix wrote only AX (upper EAX preserved)");
  }
  // 66 89 /r: mov word [mem], ax via a 16-bit memory write.
  {
    u8 code[] = {0x66,0x89,0x05,0x80,0xa1,0x00,0x00, 0xf4};
    auto c = make_ctx(code, sizeof(code), 0xa100);
    c.r[X86_EAX] = 0xffff5678u;
    CHECK(trt_x86_run(&c, 32) == 0, "66h word memory write halted");
    u16 w = 0; trt_x86_mem_read(&c, 0xa180, 2, &w);
    CHECK(w == 0x5678, "66h prefix wrote exactly 2 bytes to memory");
  }

  // SSE: movups load from 0xa080 -> xmm0 -> store at 0xa100.
  {
    u8 code[] = {0x0f,0x10,0x05,0x80,0xa0,0x00,0x00,
                 0x0f,0x11,0x05,0x60,0xa0,0x00,0x00, 0xf4};
    auto c = make_ctx(code, sizeof(code), 0xa000);
    const u32 src[4] = {1, 2, 3, 4};
    trt_x86_mem_write(&c, 0xa080, 16, src);
    CHECK(trt_x86_run(&c, 32) == 0, "SSE movups guest halted");
    u32 dst[4] = {};
    trt_x86_mem_read(&c, 0xa060, 16, dst);
    CHECK(dst[0] == 1 && dst[1] == 2 && dst[2] == 3 && dst[3] == 4,
          "SSE movups moved 16 bytes through xmm0");
  }

  // ---- 8-bit ALU family: the two opcodes the measured PE32 report named,
  // plus their immediate/group siblings, with flag verification. ----
  const u32 F_CF = 1u << 0, F_PF = 1u << 2, F_ZF = 1u << 6,
            F_SF = 1u << 7, F_OF = 1u << 11;

  // 0x10 ADC r/m8,r8: BL=0x00, AL=0xff, CF=1 -> BL=0x00, CF=ZF=1, OF=0.
  {
    u8 code[] = {0xb0,0xff, 0xb3,0x00, 0xf9, 0x10,0xc3, 0xf4};
    auto c = make_ctx(code, sizeof(code), 0xb000);
    CHECK(trt_x86_run(&c, 32) == 0, "adc r/m8,r8 guest halted");
    CHECK((c.r[X86_EBX] & 0xffu) == 0x00u, "0x10 ADC added 0x00 + 0xff + CF");
    CHECK((c.eflags & F_CF) && (c.eflags & F_ZF) && !(c.eflags & F_OF),
          "0x10 ADC set CF/ZF and cleared OF");
  }
  // 0x22 AND r8,r/m8: AL=0xf0 & BL=0x3c -> 0x30, PF=1, CF=OF=0.
  {
    u8 code[] = {0xb0,0xf0, 0xb3,0x3c, 0x22,0xc3, 0xf4};
    auto c = make_ctx(code, sizeof(code), 0xb100);
    CHECK(trt_x86_run(&c, 32) == 0, "and r8,r/m8 guest halted");
    CHECK((c.r[X86_EAX] & 0xffu) == 0x30u, "0x22 AND wrote the low byte of EAX");
    CHECK(!(c.eflags & F_CF) && !(c.eflags & F_OF) && (c.eflags & F_PF),
          "0x22 AND cleared CF/OF and set even parity");
  }
  // 0x04 ADD AL,imm8 wraps and sets CF/ZF.
  {
    u8 code[] = {0xb0,0xff, 0x04,0x01, 0xf4};
    auto c = make_ctx(code, sizeof(code), 0xb200);
    CHECK(trt_x86_run(&c, 32) == 0 && (c.r[X86_EAX] & 0xffu) == 0u,
          "0x04 ADD AL,imm8 wrapped to zero");
    CHECK((c.eflags & F_CF) && (c.eflags & F_ZF), "0x04 ADD set CF/ZF");
  }
  // 0x05 ADD eAX,imm32 sets OF/SF on signed overflow.
  {
    u8 code[] = {0xb8,0xff,0xff,0xff,0x7f, 0x05,0x01,0x00,0x00,0x00, 0xf4};
    auto c = make_ctx(code, sizeof(code), 0xb300);
    CHECK(trt_x86_run(&c, 32) == 0 && c.r[X86_EAX] == 0x80000000u,
          "0x05 ADD eAX,imm32 produced 0x80000000");
    CHECK((c.eflags & F_OF) && (c.eflags & F_SF) && !(c.eflags & F_CF),
          "0x05 ADD set OF/SF and cleared CF");
  }
  // 0x80 group-1 r/m8,imm8: /5 SUB BL,0x01 and /7 CMP never writes.
  {
    u8 code[] = {0xb3,0x20, 0x80,0xeb,0x01, 0x80,0xfb,0xff, 0xf4};
    auto c = make_ctx(code, sizeof(code), 0xb400);
    CHECK(trt_x86_run(&c, 32) == 0 && (c.r[X86_EBX] & 0xffu) == 0x1fu,
          "0x80 /5 SUB r/m8,imm8 wrote 0x1f");
    CHECK((c.eflags & F_CF) && !(c.eflags & F_ZF),
          "0x80 /7 CMP BL,0xff set CF without writing BL");
  }
  // 0xa8 TEST AL,imm8 sets SF.
  {
    u8 code[] = {0xb0,0x80, 0xa8,0x80, 0xf4};
    auto c = make_ctx(code, sizeof(code), 0xb500);
    CHECK(trt_x86_run(&c, 32) == 0 && (c.r[X86_EAX] & 0xffu) == 0x80u,
          "0xa8 TEST AL,imm8 left AL unchanged");
    CHECK((c.eflags & F_SF) && !(c.eflags & F_ZF), "0xa8 TEST set SF");
  }
  // 0x90 NOP / 0x91 XCHG eAX,r.
  {
    u8 code[] = {0x90, 0xb8,1,0,0,0, 0xb9,2,0,0,0, 0x91, 0xf4};
    auto c = make_ctx(code, sizeof(code), 0xb600);
    CHECK(trt_x86_run(&c, 32) == 0 && c.r[X86_EAX] == 2 && c.r[X86_ECX] == 1,
          "0x90 NOP and 0x91 XCHG eAX,ECX swapped the registers");
  }
  // 0x69 IMUL r,r/m,imm32.
  {
    u8 code[] = {0xb8,3,0,0,0, 0x69,0xc0,4,0,0,0, 0xf4};
    auto c = make_ctx(code, sizeof(code), 0xb700);
    CHECK(trt_x86_run(&c, 32) == 0 && c.r[X86_EAX] == 12,
          "0x69 IMUL EAX,EAX,4 produced 12");
  }
  // 0x9c PUSHF / 0x9d POPF round-trips EFLAGS (bit 1 is always 1).
  {
    u8 code[] = {0x9c, 0x58, 0xf4};
    auto c = make_ctx(code, sizeof(code), 0xb800);
    CHECK(trt_x86_run(&c, 32) == 0 && (c.r[X86_EAX] & 2u) == 2u,
          "0x9c PUSHF pushed a valid EFLAGS image");
  }
  // 0xf6 group-3: MUL BL -> AX=0x0100 and CF/OF set.
  {
    u8 code[] = {0xb0,0x10, 0xb3,0x10, 0xf6,0xe3, 0xf4};
    auto c = make_ctx(code, sizeof(code), 0xb900);
    CHECK(trt_x86_run(&c, 32) == 0 && (c.r[X86_EAX] & 0xffffu) == 0x0100u,
          "0xf6 /4 MUL r/m8 wrote AX");
    CHECK((c.eflags & F_CF) && (c.eflags & F_OF), "0xf6 MUL set CF/OF");
  }
  // 0xfe INC r/m8 keeps CF and sets OF/SF on 0x7f + 1.
  {
    u8 code[] = {0xb3,0x7f, 0xf9, 0xfe,0xc3, 0xf4};
    auto c = make_ctx(code, sizeof(code), 0xba00);
    CHECK(trt_x86_run(&c, 32) == 0 && (c.r[X86_EBX] & 0xffu) == 0x80u,
          "0xfe /0 INC r/m8 produced 0x80");
    CHECK((c.eflags & F_CF) && (c.eflags & F_OF) && (c.eflags & F_SF),
          "0xfe INC preserved CF and set OF/SF");
  }
  // 0x0f 0x44 CMOVZ moves only when ZF is set.
  {
    u8 code[] = {0xb8,1,0,0,0, 0x31,0xc9, 0x0f,0x44,0xc1, 0xf4};
    auto c = make_ctx(code, sizeof(code), 0xbb00);
    CHECK(trt_x86_run(&c, 32) == 0 && c.r[X86_EAX] == 0,
          "0x0f CMOVZ copied ECX (0) when ZF was set");
  }
  // 0x0f 0xb1 CMPXCHG: equal -> dest = src, ZF set.
  {
    u8 code[] = {0xb8,5,0,0,0, 0xb9,7,0,0,0, 0xbb,5,0,0,0,
                 0x0f,0xb1,0xcb, 0xf4};
    auto c = make_ctx(code, sizeof(code), 0xbc00);
    CHECK(trt_x86_run(&c, 32) == 0 && c.r[X86_EBX] == 7 && (c.eflags & F_ZF),
          "0x0f CMPXCHG stored the source on a match");
  }
  // 0x0f 0xc1 XADD: EBX += EAX, EAX = old EBX.
  {
    u8 code[] = {0xb8,1,0,0,0, 0xbb,2,0,0,0, 0x0f,0xc1,0xc3, 0xf4};
    auto c = make_ctx(code, sizeof(code), 0xbd00);
    CHECK(trt_x86_run(&c, 32) == 0 && c.r[X86_EBX] == 3 && c.r[X86_EAX] == 2,
          "0x0f XADD exchanged and added");
  }

  // ---- SSE scalar: movss / addss / cvtsi2ss / pxor (Cocos2d-x constructors). ----
  auto asfloat = [](u32 u) { float f; memcpy(&f, &u, 4); return f; };
  // MOVSS xmm0, m32 loads 3.5 through the F3 0F 10 prefix.
  {
    u8 code[] = {0xf3,0x0f,0x10,0x05,0x90,0xbb,0x00,0x00, 0xf4};
    auto c = make_ctx(code, sizeof(code), 0xbb80);
    const float v = 3.5f;
    u32 raw; memcpy(&raw, &v, 4);
    trt_x86_mem_write(&c, 0xbb90, 4, &raw);
    CHECK(trt_x86_run(&c, 32) == 0 && asfloat(c.xmm[0][0]) == 3.5f,
          "F3 0F 10 MOVSS loaded a scalar float");
  }
  // ADDSS xmm0, xmm1 -> 1.5 + 2.25 = 3.75.
  {
    u8 code[] = {0xf3,0x0f,0x10,0x05,0xa0,0xbb,0x00,0x00,
                 0xf3,0x0f,0x10,0x0d,0xa4,0xbb,0x00,0x00,
                 0xf3,0x0f,0x58,0xc1, 0xf4};
    auto c = make_ctx(code, sizeof(code), 0xbb80);
    const float a = 1.5f, b = 2.25f;
    u32 ra, rb; memcpy(&ra, &a, 4); memcpy(&rb, &b, 4);
    trt_x86_mem_write(&c, 0xbba0, 4, &ra);
    trt_x86_mem_write(&c, 0xbba4, 4, &rb);
    CHECK(trt_x86_run(&c, 32) == 0 && asfloat(c.xmm[0][0]) == 3.75f,
          "F3 0F 58 ADDSS added two scalars");
  }
  // CVTSI2SS xmm0, eax -> 7.0f.
  {
    u8 code[] = {0xb8,7,0,0,0, 0xf3,0x0f,0x2a,0xc0, 0xf4};
    auto c = make_ctx(code, sizeof(code), 0xbe00);
    CHECK(trt_x86_run(&c, 32) == 0 && asfloat(c.xmm[0][0]) == 7.0f,
          "F3 0F 2A CVTSI2SS converted an integer");
  }
  // 66 0F EF PXOR xmm0, xmm1.
  {
    u8 code[] = {0x66,0x0f,0xef,0xc1, 0xf4};
    auto c = make_ctx(code, sizeof(code), 0xbf00);
    c.xmm[0][0] = 0xffffffffu; c.xmm[1][0] = 0x0f0f0f0fu;
    CHECK(trt_x86_run(&c, 32) == 0 && c.xmm[0][0] == 0xf0f0f0f0u,
          "66 0F EF PXOR xored the low lanes");
  }

  // ---- x87 (Cocos2d-x / MSVC CRT scalar math). ----
  // D9 /0 FLD m32 then D9 /3 FSTP m32 round-trips 1.5.
  {
    u8 code[] = {0xd9,0x05,0x90,0xbb,0x00,0x00,
                 0xd9,0x1d,0x94,0xbb,0x00,0x00, 0xf4};
    auto c = make_ctx(code, sizeof(code), 0xbb80);
    const float v = 1.5f;
    u32 raw; memcpy(&raw, &v, 4);
    trt_x86_mem_write(&c, 0xbb90, 4, &raw);
    CHECK(trt_x86_run(&c, 32) == 0, "x87 FLD/FSTP m32 guest halted");
    u32 out = 0; trt_x86_mem_read(&c, 0xbb94, 4, &out);
    CHECK(asfloat(out) == 1.5f, "x87 FLD/FSTP m32 preserved the float");
  }
  // DB /0 FILD m32 then DB /3 FISTP m32 converts 42 to int and back.
  {
    u8 code[] = {0xdb,0x05,0xa0,0xbb,0x00,0x00,
                 0xdb,0x1d,0xa4,0xbb,0x00,0x00, 0xf4};
    auto c = make_ctx(code, sizeof(code), 0xbb80);
    const u32 v = 42;
    trt_x86_mem_write(&c, 0xbba0, 4, &v);
    CHECK(trt_x86_run(&c, 32) == 0, "x87 FILD/FISTP m32 guest halted");
    u32 out = 0; trt_x86_mem_read(&c, 0xbba4, 4, &out);
    CHECK(out == 42u, "x87 FILD/FISTP m32 preserved the integer");
  }
  // D9 E8 FLD1 twice + DE C1 FADDP -> 2.0 on the x87 stack.
  {
    u8 code[] = {0xd9,0xe8, 0xd9,0xe8, 0xde,0xc1,
                 0xd9,0x1d,0xa8,0xbb,0x00,0x00, 0xf4};
    auto c = make_ctx(code, sizeof(code), 0xbb80);
    CHECK(trt_x86_run(&c, 32) == 0, "x87 FLD1/FADDP guest halted");
    u32 out = 0; trt_x86_mem_read(&c, 0xbba8, 4, &out);
    CHECK(asfloat(out) == 2.0f, "x87 FADDP added the two ones");
  }
  // D9 FA FSQRT of 2.0 -> sqrt(2).
  {
    u8 code[] = {0xd9,0xe8, 0xd9,0xe8, 0xde,0xc1, 0xd9,0xfa,
                 0xd9,0x1d,0xac,0xbb,0x00,0x00, 0xf4};
    auto c = make_ctx(code, sizeof(code), 0xbb80);
    CHECK(trt_x86_run(&c, 32) == 0, "x87 FSQRT guest halted");
    u32 out = 0; trt_x86_mem_read(&c, 0xbbac, 4, &out);
    const float s = asfloat(out);
    CHECK(s > 1.41420f && s < 1.41422f, "x87 FSQRT produced sqrt(2)");
  }
  // DF E9 FUCOMIP compares ST0 to ST1 and pops; equal sets ZF.
  {
    u8 code[] = {0xd9,0xe8, 0xd9,0xe8, 0xdf,0xe9, 0xf4};
    auto c = make_ctx(code, sizeof(code), 0xbb80);
    CHECK(trt_x86_run(&c, 32) == 0 && (c.eflags & F_ZF) && !(c.eflags & F_CF),
          "x87 FUCOMIP set ZF for equal operands");
  }

  printf("  result: %s\n", fails ? "FAIL" : "ALL PASS");
  return fails ? 1 : 0;
}
