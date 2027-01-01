// tiramisu/src/trt/x86_jit.cpp
// Basic-block recompiler for the 32-bit guest CPU.
//
// x86_run() used to re-read and re-decode every instruction from guest memory
// on every step. This unit decodes a straight-line run of guest instructions
// ONCE into a compact internal form and executes that form until the block
// ends (jump / call / ret / unsupported opcode). EIP is only written when the
// block leaves, so the common case costs one array walk with no guest fetch.
//
// Correctness rules:
//   * An opcode this unit does not model ends the block BEFORE it. The next
//     x86_step() call interprets it, so the recompiler can never change the
//     semantics of an instruction it does not understand.
//   * Every store into a page that hosts recompiled code bumps code_epoch,
//     which invalidates all blocks (self-modifying code).
//   * 32-bit flags come from the same helpers the interpreter uses.
#include "x86_cpu.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

extern "C" int trt_pe32_is_trap(uint32_t guest_va);

// ---- Opcode kinds -------------------------------------------------------
enum {
    J_NOP = 0,
    J_MOV_RR, J_MOV_RM, J_MOV_MR, J_MOV_RI,
    J_ALU_RR, J_ALU_RM, J_ALU_MR, J_ALU_RI,
    J_TEST_RR, J_TEST_RM,
    J_LEA,
    J_INC, J_DEC,
    J_PUSH_R, J_POP_R, J_PUSH_I, J_PUSH_RM,
    J_MOVZX8, J_MOVZX16, J_MOVSX8, J_MOVSX16,
    J_MOV8_RR, J_MOV8_RM, J_MOV8_MR, J_MOV8_RI,
    J_ALU8_RR, J_ALU8_RM, J_ALU8_MR,
    J_SETCC, J_CMOVCC,
    J_CLD, J_STD,
    J_MOVSB, J_MOVSD, J_STOSB, J_STOSD,
    J_REP_MOVSB, J_REP_MOVSD, J_REP_STOSB, J_REP_STOSD,
    J_CDQ, J_BSWAP, J_XCHG, J_IMUL_RM, J_IMUL_RMI,
    J_SHIFT32, J_SHIFT8, J_GRP3_32,
    J_SSE_MOV, J_SSE_ARITH, J_SSE_BITWISE, J_SSE_COMIS, J_SSE_CVT,
    J_FPU,
    J_JMP, J_JCC, J_JMP_R, J_CALL_R, J_CALL_REL, J_RET, J_RET_I,
    J_HLT
};

// SSE/SSE2 scalar and packed operations.
enum {
    JIT_SSE_F32_PACKED = 0, JIT_SSE_F32_SCALAR = 1,
    JIT_SSE_F64_PACKED = 2, JIT_SSE_F64_SCALAR = 3
};
enum {
    JIT_SSE_ADD = 0, JIT_SSE_MUL, JIT_SSE_SUB, JIT_SSE_DIV,
    JIT_SSE_SQRT, JIT_SSE_MIN, JIT_SSE_MAX
};
enum {
    JIT_SSE_MOV16_LOAD = 0, JIT_SSE_MOV16_STORE,
    JIT_SSE_MOVSS_LOAD, JIT_SSE_MOVSS_STORE,
    JIT_SSE_MOVSD_LOAD, JIT_SSE_MOVSD_STORE
};
enum {
    JIT_CVT_SI2SS = 0, JIT_CVT_SI2SD,
    JIT_CVT_TSS2SI, JIT_CVT_TSD2SI,
    JIT_CVT_SS2SD, JIT_CVT_SD2SS
};

enum { JIT_MAX_OPS = 64 };
enum { JIT_MAX_CHAIN = 64 };
enum { JIT_BUCKETS = 1024 };
enum { JIT_NO_REG = 0xFF };

// One decoded guest instruction.
struct jit_op {
    uint8_t kind;
    uint8_t sub;      // ALU sub-op, or condition code for JCC/SETCC/CMOVCC
    uint8_t dst;      // destination register (JIT_NO_REG when the EA is the target)
    uint8_t src;      // source register
    uint8_t rm;       // ModRM r/m register (register form)
    uint8_t is_mem;   // r/m operand is memory
    uint8_t ea_base;  // JIT_NO_REG when absent
    uint8_t ea_idx;   // JIT_NO_REG when absent
    uint8_t ea_scale; // 1/2/4/8
    uint8_t ea_fs;    // FS segment override
    uint8_t opc;      // SSE width/mode or x87 opcode family
    int32_t ea_disp;
    uint32_t imm;
    uint32_t target;
};

struct jit_block {
    uint32_t start;   // guest VA of the first instruction (JIT_EMPTY when unused)
    uint32_t end;     // guest VA just past the last instruction
    uint32_t epoch;   // code_epoch this block was built against
    uint32_t nops;
    jit_op ops[JIT_MAX_OPS];
};

struct jit_cache {
    jit_block* buckets[JIT_BUCKETS];
    unsigned long long blocks, insns, decoded, evictions;
};

#define JIT_EMPTY 0xFFFFFFFFu

// ---- Decoder ------------------------------------------------------------
static inline int jit_rd8(x86_context* c, uint32_t a) {
    return (int)x86_mem_read8(c, a);
}
static inline uint32_t jit_rd32(x86_context* c, uint32_t a) {
    return x86_mem_read32(c, a);
}

// Parse ModRM/SIB/disp starting at `p` (the ModRM byte). Fills EA fields and
// op->rm, and returns the bytes consumed (>=1), or 0 when the encoding runs
// off committed memory.
static int jit_parse_modrm(x86_context* c, uint32_t p, jit_op* op) {
    uint8_t m = (uint8_t)jit_rd8(c, p);
    int mod = (m >> 6) & 3;
    int rm = m & 7;
    op->ea_base = JIT_NO_REG;
    op->ea_idx = JIT_NO_REG;
    op->ea_scale = 1;
    op->ea_disp = 0;
    op->rm = (uint8_t)rm;

    if (mod == 3) {
        op->is_mem = 0;
        return 1;
    }
    op->is_mem = 1;

    int n = 1;
    if (rm == 4) {
        uint8_t sib = (uint8_t)jit_rd8(c, p + 1);
        n = 2;
        int sc = (sib >> 6) & 3, ix = (sib >> 3) & 7, bs = sib & 7;
        if (ix != 4) { op->ea_idx = (uint8_t)ix; op->ea_scale = (uint8_t)(1 << sc); }
        if (bs == 5 && mod == 0) {
            op->ea_disp = (int32_t)jit_rd32(c, p + 2);
            n += 4;
        } else {
            op->ea_base = (uint8_t)bs;
        }
    } else if (mod == 0 && rm == 5) {
        op->ea_disp = (int32_t)jit_rd32(c, p + 1);
        n += 4;
    } else {
        op->ea_base = (uint8_t)rm;
    }

    if (mod == 1) {
        op->ea_disp += (int8_t)(uint8_t)jit_rd8(c, p + n);
        n += 1;
    } else if (mod == 2) {
        op->ea_disp += (int32_t)jit_rd32(c, p + n);
        n += 4;
    }
    return n;
}

// Decode the instruction at guest VA `va`. Returns its length, or 0 when the
// encoding is outside this recompiler's model (caller falls back to x86_step).
static int jit_decode(x86_context* c, uint32_t va, jit_op* op) {
    memset(op, 0, sizeof(*op));
    op->ea_base = JIT_NO_REG;
    op->ea_idx = JIT_NO_REG;
    op->ea_scale = 1;
    op->dst = JIT_NO_REG;
    op->src = JIT_NO_REG;
    op->rm = JIT_NO_REG;

    // x86 instructions are at most 15 bytes. Requiring the whole 16-byte span
    // to be committed keeps every decode read inside real guest memory.
    if (!x86_span_mapped(c, va, 16)) return 0;

    uint32_t p = va;
    int fs = 0, p66 = 0, rep = 0;
    uint8_t b;
    for (;;) {
        b = (uint8_t)jit_rd8(c, p);
        if (b == 0x64) { fs = 1; p++; continue; }
        if (b == 0x65) { fs = 0; p++; continue; }
        if (b == 0x66) { p66 = 1; p++; continue; }
        if (b == 0xF3) { rep = 1; p++; continue; }
        if (b == 0xF2) { rep = 2; p++; continue; }
        break;
    }
    op->ea_fs = (uint8_t)fs;

    uint8_t opcode = b;
    p++;

    // ---- one-byte opcodes ----
    if (opcode != 0x0F) {
        // 0x66/F2/F3 are modelled only as mandatory SSE prefixes (and the F3
        // pause/string forms); other prefixed one-byte forms defer to x86_step.
        if (p66 || rep == 2) return 0;
        if (rep == 1) {
            if (opcode == 0x90) { op->kind = J_NOP; return (int)(p - va); }
            if (opcode == 0xA4) { op->kind = J_REP_MOVSB; return (int)(p - va); }
            if (opcode == 0xA5) { op->kind = J_REP_MOVSD; return (int)(p - va); }
            if (opcode == 0xAA) { op->kind = J_REP_STOSB; return (int)(p - va); }
            if (opcode == 0xAB) { op->kind = J_REP_STOSD; return (int)(p - va); }
            return 0;
        }
    }
    if (opcode == 0x90) { op->kind = J_NOP; return (int)(p - va); }
    if (opcode == 0xFC) { op->kind = J_CLD; return (int)(p - va); }
    if (opcode == 0xFD) { op->kind = J_STD; return (int)(p - va); }
    if (opcode == 0xA4) { op->kind = J_MOVSB; return (int)(p - va); }
    if (opcode == 0xA5) { op->kind = J_MOVSD; return (int)(p - va); }
    if (opcode == 0xAA) { op->kind = J_STOSB; return (int)(p - va); }
    if (opcode == 0xAB) { op->kind = J_STOSD; return (int)(p - va); }
    if (opcode == 0xF4) { op->kind = J_HLT; return (int)(p - va); }

    if (opcode >= 0x40 && opcode <= 0x47) { op->kind = J_INC; op->dst = opcode - 0x40; return (int)(p - va); }
    if (opcode >= 0x48 && opcode <= 0x4F) { op->kind = J_DEC; op->dst = opcode - 0x48; return (int)(p - va); }
    if (opcode >= 0x50 && opcode <= 0x57) { op->kind = J_PUSH_R; op->dst = opcode - 0x50; return (int)(p - va); }
    if (opcode >= 0x58 && opcode <= 0x5F) { op->kind = J_POP_R;  op->dst = opcode - 0x58; return (int)(p - va); }
    if (opcode >= 0x91 && opcode <= 0x97) { op->kind = J_XCHG; op->dst = 0; op->src = opcode - 0x90; return (int)(p - va); }
    if (opcode == 0x99) { op->kind = J_CDQ; return (int)(p - va); }

    if (opcode == 0x68) { op->kind = J_PUSH_I; op->imm = jit_rd32(c, p); return (int)(p + 4 - va); }
    if (opcode == 0x6A) {
        op->kind = J_PUSH_I;
        op->imm = (uint32_t)(int32_t)(int8_t)(uint8_t)jit_rd8(c, p);
        return (int)(p + 1 - va);
    }

    if (opcode == 0x69 || opcode == 0x6B) {
        uint8_t m = (uint8_t)jit_rd8(c, p);
        int n = jit_parse_modrm(c, p, op);
        if (!n) return 0;
        op->kind = J_IMUL_RMI;
        op->dst = (uint8_t)((m >> 3) & 7);
        if (opcode == 0x69) { op->imm = jit_rd32(c, p + n); n += 4; }
        else { op->imm = (uint32_t)(int32_t)(int8_t)(uint8_t)jit_rd8(c, p + n); n += 1; }
        return (int)(p + n - va);
    }

    if (opcode >= 0xB0 && opcode <= 0xB7) {
        op->kind = J_MOV8_RI;
        op->dst = opcode - 0xB0;
        op->imm = (uint32_t)(uint8_t)jit_rd8(c, p);
        return (int)(p + 1 - va);
    }

    if (opcode >= 0xB8 && opcode <= 0xBF) {
        op->kind = J_MOV_RI;
        op->dst = opcode - 0xB8;
        op->imm = jit_rd32(c, p);
        return (int)(p + 4 - va);
    }

    if (opcode == 0x87) {
        uint8_t m = (uint8_t)jit_rd8(c, p);
        int n = jit_parse_modrm(c, p, op);
        if (!n) return 0;
        op->kind = J_XCHG;
        op->src = (uint8_t)((m >> 3) & 7);
        if (!op->is_mem) op->dst = op->rm;
        return (int)(p + n - va);
    }

    // MOV r/m8,r8 (88), MOV r/m32,r32 (89), MOV r8,r/m8 (8A), MOV r32,r/m32 (8B)
    if (opcode == 0x88 || opcode == 0x89 || opcode == 0x8A || opcode == 0x8B) {
        uint8_t m = (uint8_t)jit_rd8(c, p);
        int n = jit_parse_modrm(c, p, op);
        if (!n) return 0;
        int reg = (m >> 3) & 7;
        int byte = (opcode == 0x88 || opcode == 0x8A);
        int to_reg = (opcode == 0x8A || opcode == 0x8B);
        op->src = (uint8_t)reg;
        if (to_reg) {
            op->kind = byte ? (op->is_mem ? J_MOV8_RM : J_MOV8_RR)
                            : (op->is_mem ? J_MOV_RM : J_MOV_RR);
            op->dst = (uint8_t)reg;
            if (!op->is_mem && !byte) op->src = op->rm; // dst <- rm
            if (!op->is_mem && byte) op->src = op->rm;
        } else {
            op->kind = byte ? (op->is_mem ? J_MOV8_MR : J_MOV8_RR)
                            : (op->is_mem ? J_MOV_MR : J_MOV_RR);
            if (!op->is_mem) {
                op->dst = op->rm;
                op->src = (uint8_t)reg;
            }
        }
        return (int)(p + n - va);
    }

    if (opcode == 0x8D) { // LEA (memory form only)
        uint8_t m = (uint8_t)jit_rd8(c, p);
        int n = jit_parse_modrm(c, p, op);
        if (!n || !op->is_mem) return 0;
        op->kind = J_LEA;
        op->dst = (uint8_t)((m >> 3) & 7);
        return (int)(p + n - va);
    }

    // ADD/OR/AND/SUB/XOR/CMP r/m,r and r,r/m (ADC/SBB need carry-in: fallback)
    if (opcode == 0x01 || opcode == 0x03 || opcode == 0x21 || opcode == 0x23 ||
        opcode == 0x29 || opcode == 0x2B || opcode == 0x31 || opcode == 0x33 ||
        opcode == 0x39 || opcode == 0x3B) {
        uint8_t m = (uint8_t)jit_rd8(c, p);
        int n = jit_parse_modrm(c, p, op);
        if (!n) return 0;
        int sub = (opcode >> 3) & 7;
        int reg = (m >> 3) & 7;
        int to_reg = (opcode & 2) != 0;
        op->sub = (uint8_t)sub;
        if (to_reg) {
            if (op->is_mem) { op->kind = J_ALU_RM; op->dst = (uint8_t)reg; }
            else            { op->kind = J_ALU_RR; op->dst = (uint8_t)reg; op->src = op->rm; }
        } else {
            if (op->is_mem) { op->kind = J_ALU_MR; op->src = (uint8_t)reg; }
            else            { op->kind = J_ALU_RR; op->dst = op->rm; op->src = (uint8_t)reg; }
        }
        return (int)(p + n - va);
    }

    if (opcode == 0x85) { // TEST r/m32, r32
        uint8_t m = (uint8_t)jit_rd8(c, p);
        int n = jit_parse_modrm(c, p, op);
        if (!n) return 0;
        int reg = (m >> 3) & 7;
        if (op->is_mem) { op->kind = J_TEST_RM; op->dst = (uint8_t)reg; }
        else { op->kind = J_TEST_RR; op->dst = op->rm; op->src = (uint8_t)reg; }
        return (int)(p + n - va);
    }

    // Group 1: ALU r/m32, imm32 (81) / imm8 sign-extended (83)
    if (opcode == 0x81 || opcode == 0x83) {
        uint8_t m = (uint8_t)jit_rd8(c, p);
        int sub = (m >> 3) & 7;
        if (sub == 2 || sub == 3) return 0; // ADC/SBB
        int n = jit_parse_modrm(c, p, op);
        if (!n) return 0;
        op->kind = J_ALU_RI;
        op->sub = (uint8_t)sub;
        if (!op->is_mem) op->dst = op->rm;
        if (opcode == 0x81) { op->imm = jit_rd32(c, p + n); n += 4; }
        else { op->imm = (uint32_t)(int32_t)(int8_t)(uint8_t)jit_rd8(c, p + n); n += 1; }
        return (int)(p + n - va);
    }

    if (opcode == 0xC7) { // MOV r/m32, imm32 (/0)
        uint8_t m = (uint8_t)jit_rd8(c, p);
        if (((m >> 3) & 7) != 0) return 0;
        int n = jit_parse_modrm(c, p, op);
        if (!n) return 0;
        op->kind = J_MOV_RI;
        op->imm = jit_rd32(c, p + n);
        n += 4;
        if (!op->is_mem) op->dst = op->rm;
        return (int)(p + n - va);
    }

    if (opcode == 0xC6) { // MOV r/m8, imm8 (/0)
        uint8_t m = (uint8_t)jit_rd8(c, p);
        if (((m >> 3) & 7) != 0) return 0;
        int n = jit_parse_modrm(c, p, op);
        if (!n) return 0;
        op->kind = J_MOV8_RI;
        op->imm = (uint32_t)(uint8_t)jit_rd8(c, p + n);
        n += 1;
        if (!op->is_mem) op->dst = op->rm;
        return (int)(p + n - va);
    }

    if (opcode == 0xC0 || opcode == 0xC1 || opcode == 0xD0 ||
        opcode == 0xD1 || opcode == 0xD2 || opcode == 0xD3) {
        uint8_t m = (uint8_t)jit_rd8(c, p);
        int n = jit_parse_modrm(c, p, op);
        if (!n) return 0;
        const bool is32 = (opcode & 1) != 0;
        op->kind = is32 ? J_SHIFT32 : J_SHIFT8;
        op->sub = (uint8_t)((m >> 3) & 7);
        if (!op->is_mem) op->dst = op->rm;
        if (opcode == 0xC0 || opcode == 0xC1) {
            op->src = 0; // count in imm
            op->imm = (uint32_t)(uint8_t)jit_rd8(c, p + n);
            n += 1;
        } else {
            op->src = (opcode == 0xD0 || opcode == 0xD1) ? 1 : 2; // 1 or CL
        }
        return (int)(p + n - va);
    }

    if (opcode == 0xF7) { // TEST/NOT/NEG/MUL/IMUL/DIV/IDIV r/m32
        uint8_t m = (uint8_t)jit_rd8(c, p);
        int n = jit_parse_modrm(c, p, op);
        if (!n) return 0;
        op->kind = J_GRP3_32;
        op->sub = (uint8_t)((m >> 3) & 7);
        if (!op->is_mem) op->dst = op->rm;
        if (op->sub <= 1) {
            op->imm = jit_rd32(c, p + n);
            n += 4;
        }
        return (int)(p + n - va);
    }

    if (opcode == 0xE9) { op->kind = J_JMP; op->target = p + 4 + jit_rd32(c, p); return (int)(p + 4 - va); }
    if (opcode == 0xEB) { op->kind = J_JMP; op->target = p + 1 + (uint32_t)(int32_t)(int8_t)(uint8_t)jit_rd8(c, p); return (int)(p + 1 - va); }
    if (opcode == 0xE8) { op->kind = J_CALL_REL; op->target = p + 4 + jit_rd32(c, p); return (int)(p + 4 - va); }

    if (opcode == 0xC3) { op->kind = J_RET; return (int)(p - va); }
    if (opcode == 0xC2) { op->kind = J_RET_I; op->imm = x86_mem_read16(c, p); return (int)(p + 2 - va); }

    if (opcode >= 0x70 && opcode <= 0x7F) {
        op->kind = J_JCC;
        op->sub = opcode - 0x70;
        op->target = p + 1 + (uint32_t)(int32_t)(int8_t)(uint8_t)jit_rd8(c, p);
        return (int)(p + 1 - va);
    }

    if (opcode == 0xFF) {
        uint8_t m = (uint8_t)jit_rd8(c, p);
        int ext = (m >> 3) & 7;
        if (ext != 2 && ext != 4 && ext != 6) return 0;
        int n = jit_parse_modrm(c, p, op);
        if (!n) return 0;
        if (ext == 6) op->kind = J_PUSH_RM;
        else if (ext == 4) op->kind = J_JMP_R;
        else op->kind = J_CALL_R;
        return (int)(p + n - va);
    }

    // ---- x87 FPU (D8-DF) ----
    if (opcode >= 0xD8 && opcode <= 0xDF) {
        uint8_t m = (uint8_t)jit_rd8(c, p);
        int n = jit_parse_modrm(c, p, op);
        if (!n) return 0;
        int regop = (m >> 3) & 7;
        bool ok = false;
        if (op->is_mem) {
            switch (opcode) {
                case 0xD8: ok = true; break;
                case 0xD9: ok = (regop == 0 || regop == 2 || regop == 3 ||
                                 regop == 5 || regop == 7); break;
                case 0xDB: ok = (regop == 0 || regop == 2 || regop == 3); break;
                case 0xDD: ok = (regop == 0 || regop == 2 || regop == 3 ||
                                 regop == 7); break;
                case 0xDE: ok = (regop == 0 || regop == 3 ||
                                 regop == 4 || regop == 6); break;
                default: break;
            }
        } else {
            switch (opcode) {
                case 0xD8: ok = true; break;
                case 0xD9:
                    ok = (regop == 0 || regop == 1 || regop == 2 ||
                          (regop == 4 && (op->rm == 0 || op->rm == 1 || op->rm == 2)));
                    break;
                case 0xDB: ok = (regop == 5 || regop == 6); break;
                case 0xDD: ok = (regop == 3); break;
                case 0xDE: ok = (regop != 2); break;
                case 0xDF: ok = (regop == 4 || regop == 5 || regop == 6); break;
                default: break;
            }
        }
        if (!ok) return 0;
        op->kind = J_FPU;
        op->opc = (uint8_t)(opcode == 0xD8 ? 0 : opcode == 0xD9 ? 1 :
                            opcode == 0xDB ? 2 : opcode == 0xDD ? 3 :
                            opcode == 0xDE ? 4 : 5);
        op->sub = (uint8_t)regop;
        return (int)(p + n - va);
    }

    // ---- two-byte (0F) opcodes ----
    if (opcode == 0x0F) {
        uint8_t op2 = (uint8_t)jit_rd8(c, p);
        p++;

        // ---- SSE / SSE2 scalar and packed float ----
        if (op2 == 0x10 || op2 == 0x11 || op2 == 0x28 || op2 == 0x29) {
            uint8_t m = (uint8_t)jit_rd8(c, p);
            int n = jit_parse_modrm(c, p, op);
            if (!n) return 0;
            op->kind = J_SSE_MOV;
            op->dst = (uint8_t)((m >> 3) & 7);
            if (op2 == 0x10) {
                op->sub = (uint8_t)((rep == 1) ? JIT_SSE_MOVSS_LOAD
                                : (rep == 2) ? JIT_SSE_MOVSD_LOAD
                                             : JIT_SSE_MOV16_LOAD);
            } else if (op2 == 0x11) {
                op->sub = (uint8_t)((rep == 1) ? JIT_SSE_MOVSS_STORE
                                : (rep == 2) ? JIT_SSE_MOVSD_STORE
                                             : JIT_SSE_MOV16_STORE);
            } else {
                op->sub = (uint8_t)((op2 == 0x28) ? JIT_SSE_MOV16_LOAD
                                                  : JIT_SSE_MOV16_STORE);
            }
            return (int)(p + n - va);
        }
        if (op2 >= 0x54 && op2 <= 0x57) { // ANDPS/ANDNPS/ORPS/XORPS (+pd)
            uint8_t m = (uint8_t)jit_rd8(c, p);
            int n = jit_parse_modrm(c, p, op);
            if (!n) return 0;
            op->kind = J_SSE_BITWISE;
            op->sub = op2;
            op->dst = (uint8_t)((m >> 3) & 7);
            return (int)(p + n - va);
        }
        if (op2 == 0x51 || op2 == 0x58 || op2 == 0x59 || op2 == 0x5C ||
            op2 == 0x5D || op2 == 0x5E || op2 == 0x5F) {
            uint8_t m = (uint8_t)jit_rd8(c, p);
            int n = jit_parse_modrm(c, p, op);
            if (!n) return 0;
            op->kind = J_SSE_ARITH;
            op->dst = (uint8_t)((m >> 3) & 7);
            op->sub = (uint8_t)((op2 == 0x58) ? JIT_SSE_ADD
                                     : (op2 == 0x59) ? JIT_SSE_MUL
                                     : (op2 == 0x5C) ? JIT_SSE_SUB
                                     : (op2 == 0x5E) ? JIT_SSE_DIV
                                     : (op2 == 0x51) ? JIT_SSE_SQRT
                                     : (op2 == 0x5D) ? JIT_SSE_MIN
                                                     : JIT_SSE_MAX);
            op->opc = (uint8_t)((rep == 2) ? JIT_SSE_F64_SCALAR
                                    : p66 ? JIT_SSE_F64_PACKED
                                    : (rep == 1) ? JIT_SSE_F32_SCALAR
                                                 : JIT_SSE_F32_PACKED);
            return (int)(p + n - va);
        }
        if (op2 == 0x5A && !p66 && (rep == 1 || rep == 2)) {
            uint8_t m = (uint8_t)jit_rd8(c, p);
            int n = jit_parse_modrm(c, p, op);
            if (!n) return 0;
            op->kind = J_SSE_CVT;
            op->sub = (uint8_t)((rep == 1) ? JIT_CVT_SS2SD : JIT_CVT_SD2SS);
            op->dst = (uint8_t)((m >> 3) & 7);
            return (int)(p + n - va);
        }
        if (op2 == 0x2A && !p66 && (rep == 1 || rep == 2)) {
            uint8_t m = (uint8_t)jit_rd8(c, p);
            int n = jit_parse_modrm(c, p, op);
            if (!n) return 0;
            op->kind = J_SSE_CVT;
            op->sub = (uint8_t)((rep == 1) ? JIT_CVT_SI2SS : JIT_CVT_SI2SD);
            op->dst = (uint8_t)((m >> 3) & 7);
            return (int)(p + n - va);
        }
        if ((op2 == 0x2C || op2 == 0x2D) && !p66 && (rep == 1 || rep == 2)) {
            uint8_t m = (uint8_t)jit_rd8(c, p);
            int n = jit_parse_modrm(c, p, op);
            if (!n) return 0;
            op->kind = J_SSE_CVT;
            op->sub = (uint8_t)((rep == 1) ? JIT_CVT_TSS2SI : JIT_CVT_TSD2SI);
            op->dst = (uint8_t)((m >> 3) & 7);
            return (int)(p + n - va);
        }
        if (op2 == 0x2E || op2 == 0x2F) {
            uint8_t m = (uint8_t)jit_rd8(c, p);
            int n = jit_parse_modrm(c, p, op);
            if (!n) return 0;
            op->kind = J_SSE_COMIS;
            op->dst = (uint8_t)((m >> 3) & 7);
            op->opc = (uint8_t)((p66 || rep == 2) ? 1 : 0);
            return (int)(p + n - va);
        }

        // Existing integer two-byte forms remain unprefixed.
        if (!p66 && !rep) {
            if (op2 >= 0x80 && op2 <= 0x8F) {
                op->kind = J_JCC;
                op->sub = op2 - 0x80;
                op->target = p + 4 + jit_rd32(c, p);
                return (int)(p + 4 - va);
            }

            if (op2 == 0xB6 || op2 == 0xB7 || op2 == 0xBE || op2 == 0xBF) {
                uint8_t m = (uint8_t)jit_rd8(c, p);
                int n = jit_parse_modrm(c, p, op);
                if (!n) return 0;
                op->dst = (uint8_t)((m >> 3) & 7);
                if (op2 == 0xB6) op->kind = J_MOVZX8;
                else if (op2 == 0xB7) op->kind = J_MOVZX16;
                else if (op2 == 0xBE) op->kind = J_MOVSX8;
                else op->kind = J_MOVSX16;
                return (int)(p + n - va);
            }

            if (op2 >= 0x40 && op2 <= 0x4F) { // CMOVcc r32, r/m32
                uint8_t m = (uint8_t)jit_rd8(c, p);
                int n = jit_parse_modrm(c, p, op);
                if (!n) return 0;
                op->kind = J_CMOVCC;
                op->sub = op2 - 0x40;
                op->dst = (uint8_t)((m >> 3) & 7);
                return (int)(p + n - va);
            }

            if (op2 >= 0x90 && op2 <= 0x9F) { // SETcc r/m8
                int n = jit_parse_modrm(c, p, op);
                if (!n) return 0;
                op->kind = J_SETCC;
                op->sub = op2 - 0x90;
                if (!op->is_mem) op->dst = op->rm;
                return (int)(p + n - va);
            }

            if (op2 == 0xAF) { // IMUL r32, r/m32
                uint8_t m = (uint8_t)jit_rd8(c, p);
                int n = jit_parse_modrm(c, p, op);
                if (!n) return 0;
                op->kind = J_IMUL_RM;
                op->dst = (uint8_t)((m >> 3) & 7);
                return (int)(p + n - va);
            }

            if (op2 >= 0xC8 && op2 <= 0xCF) { // BSWAP r32
                op->kind = J_BSWAP;
                op->dst = op2 - 0xC8;
                return (int)(p - va);
            }
        }

        // MMX / CPUID / RDTSC / fences / long NOP etc. stay with the
        // interpreter; end the block here.
        return 0;
    }

    return 0;
}

// ---- Execution helpers --------------------------------------------------
static inline uint8_t* jit_r8(x86_context* c, int i) {
    switch (i) {
        case 0: return (uint8_t*)&c->regs.eax;
        case 1: return (uint8_t*)&c->regs.ecx;
        case 2: return (uint8_t*)&c->regs.edx;
        case 3: return (uint8_t*)&c->regs.ebx;
        case 4: return ((uint8_t*)&c->regs.eax) + 1;
        case 5: return ((uint8_t*)&c->regs.ecx) + 1;
        case 6: return ((uint8_t*)&c->regs.edx) + 1;
        default: return ((uint8_t*)&c->regs.ebx) + 1;
    }
}

// 8-bit flag updates (the shared 32-bit helpers test bit 31).
static inline void jit_flags8_add(x86_context* c, uint8_t a, uint8_t b, uint8_t r) {
    uint32_t f = c->regs.eflags & ~(X86_CF | X86_ZF | X86_SF | X86_OF | X86_PF | X86_AF);
    if (r == 0) f |= X86_ZF;
    if (r & 0x80) f |= X86_SF;
    if ((int)a + (int)b > 0xFF) f |= X86_CF;
    if (((a ^ r) & (b ^ r)) & 0x80) f |= X86_OF;
    if (!__builtin_parity(r)) f |= X86_PF;
    if ((a ^ b ^ r) & 0x10) f |= X86_AF;
    c->regs.eflags = f;
}

static inline void jit_flags8_sub(x86_context* c, uint8_t a, uint8_t b, uint8_t r) {
    uint32_t f = c->regs.eflags & ~(X86_CF | X86_ZF | X86_SF | X86_OF | X86_PF | X86_AF);
    if (r == 0) f |= X86_ZF;
    if (r & 0x80) f |= X86_SF;
    if ((int)a - (int)b < 0) f |= X86_CF;
    if (((a ^ b) & (a ^ r)) & 0x80) f |= X86_OF;
    if (!__builtin_parity(r)) f |= X86_PF;
    if ((a ^ b ^ r) & 0x10) f |= X86_AF;
    c->regs.eflags = f;
}

// Inline copies of the interpreter's flag updates. They are kept identical to
// x86_update_flags_* in x86_exec.cpp on purpose: the block executor performs
// millions of ALU ops, and a non-inlined call per op was measurable.
static inline void jit_flags_add32(x86_context* c, uint32_t a, uint32_t b, uint32_t r) {
    uint32_t f = c->regs.eflags & ~(X86_CF | X86_ZF | X86_SF | X86_OF | X86_PF | X86_AF);
    if (r == 0) f |= X86_ZF;
    if (r & 0x80000000u) f |= X86_SF;
    if (r < a) f |= X86_CF;
    if (((a ^ r) & (b ^ r)) & 0x80000000u) f |= X86_OF;
    if (!__builtin_parity(r & 0xFF)) f |= X86_PF;
    c->regs.eflags = f;
}

static inline void jit_flags_sub32(x86_context* c, uint32_t a, uint32_t b, uint32_t r) {
    uint32_t f = c->regs.eflags & ~(X86_CF | X86_ZF | X86_SF | X86_OF | X86_PF | X86_AF);
    if (r == 0) f |= X86_ZF;
    if (r & 0x80000000u) f |= X86_SF;
    if (a < b) f |= X86_CF;
    if (((a ^ b) & (a ^ r)) & 0x80000000u) f |= X86_OF;
    if (!__builtin_parity(r & 0xFF)) f |= X86_PF;
    c->regs.eflags = f;
}

static inline void jit_flags_logic32(x86_context* c, uint32_t r) {
    uint32_t f = c->regs.eflags & ~(X86_CF | X86_ZF | X86_SF | X86_OF | X86_PF);
    if (r == 0) f |= X86_ZF;
    if (r & 0x80000000u) f |= X86_SF;
    if (!__builtin_parity(r & 0xFF)) f |= X86_PF;
    c->regs.eflags = f;
}

static inline void jit_alu32(x86_context* c, int sub, uint32_t* d, uint32_t s) {
    uint32_t a = *d, r;
    switch (sub) {
        case 0: r = a + s; jit_flags_add32(c, a, s, r); *d = r; break;
        case 1: r = a | s; jit_flags_logic32(c, r); *d = r; break;
        case 4: r = a & s; jit_flags_logic32(c, r); *d = r; break;
        case 5: r = a - s; jit_flags_sub32(c, a, s, r); *d = r; break;
        case 6: r = a ^ s; jit_flags_logic32(c, r); *d = r; break;
        default: r = a - s; jit_flags_sub32(c, a, s, r); break; // CMP
    }
}

static inline void jit_alu8(x86_context* c, int sub, uint8_t* d, uint8_t s) {
    uint8_t a = *d, r;
    switch (sub) {
        case 0: r = (uint8_t)(a + s); jit_flags8_add(c, a, s, r); *d = r; break;
        case 1: r = (uint8_t)(a | s); jit_flags_logic32(c, r); *d = r; break;
        case 4: r = (uint8_t)(a & s); jit_flags_logic32(c, r); *d = r; break;
        case 5: r = (uint8_t)(a - s); jit_flags8_sub(c, a, s, r); *d = r; break;
        case 6: r = (uint8_t)(a ^ s); jit_flags_logic32(c, r); *d = r; break;
        default: r = (uint8_t)(a - s); jit_flags8_sub(c, a, s, r); break;
    }
}

static inline void jit_exec_shift32(x86_context* c, uint32_t* const R[8],
                                    const jit_op& op, uint32_t ea) {
    const unsigned count = ((op.src == 0) ? op.imm
                          : (op.src == 1) ? 1u : c->regs.ecx) & 31u;
    if (count == 0) return;

    const uint32_t value = op.is_mem ? x86_mem_read32(c, ea) : *R[op.dst];
    uint32_t result = value;
    bool carry = false, overflow = false;
    if (op.sub < 4) {
        const bool through_carry = op.sub >= 2;
        const bool right = (op.sub & 1) != 0;
        const unsigned ring_width = 32u + unsigned(through_carry);
        const unsigned rotate = count % ring_width;
        if (through_carry && rotate == 0) return;
        uint64_t ring = value;
        if (through_carry && (c->regs.eflags & X86_CF)) ring |= (uint64_t{1} << 32);
        if (rotate) {
            const unsigned complement = ring_width - rotate;
            ring = right ? (ring >> rotate) | (ring << complement)
                         : (ring << rotate) | (ring >> complement);
        }
        result = (uint32_t)ring;
        carry = through_carry ? ((ring >> 32) & 1u) != 0
                              : right ? (result & 0x80000000u) != 0 : (result & 1u) != 0;
        overflow = right ? ((result ^ (result << 1)) & 0x80000000u) != 0
                         : ((result & 0x80000000u) != 0) != carry;
    } else {
        const bool negative = (value & 0x80000000u) != 0;
        if (op.sub == 4 || op.sub == 6) {
            result = value << count;
            carry = ((value >> (32u - count)) & 1u) != 0;
            overflow = ((result & 0x80000000u) != 0) != carry;
        } else {
            carry = ((value >> (count - 1u)) & 1u) != 0;
            result = (op.sub == 7) ? (uint32_t)((int32_t)value >> count) : (value >> count);
            overflow = (op.sub == 5) && negative;
        }
        uint32_t f = c->regs.eflags & ~(X86_ZF | X86_SF | X86_PF);
        if (result == 0) f |= X86_ZF;
        if (result & 0x80000000u) f |= X86_SF;
        if (!__builtin_parity(result & 0xFFu)) f |= X86_PF;
        c->regs.eflags = f;
    }
    c->regs.eflags = (c->regs.eflags & ~X86_CF) | (carry ? X86_CF : 0u);
    if (count == 1u)
        c->regs.eflags = (c->regs.eflags & ~X86_OF) | (overflow ? X86_OF : 0u);
    if (op.is_mem) x86_mem_write32(c, ea, result);
    else *R[op.dst] = result;
}

static inline void jit_exec_shift8(x86_context* c, const jit_op& op, uint32_t ea) {
    const unsigned count = ((op.src == 0) ? op.imm
                          : (op.src == 1) ? 1u : (c->regs.ecx & 0xFFu)) & 31u;
    if (count == 0) return;

    uint8_t x = op.is_mem ? x86_mem_read8(c, ea) : *jit_r8(c, op.dst);
    switch (op.sub) {
        case 0: {
            const unsigned r = count & 7u;
            if (r) x = (uint8_t)((x << r) | (x >> (8u - r)));
            break;
        }
        case 1: {
            const unsigned r = count & 7u;
            if (r) x = (uint8_t)((x >> r) | (x << (8u - r)));
            break;
        }
        case 2: case 3: break;
        case 4: case 6: {
            const uint8_t cf = (count <= 8u) ? ((x >> (8u - count)) & 1u) : 0u;
            x = (count < 8u) ? (uint8_t)(x << count) : 0u;
            c->regs.eflags = (c->regs.eflags & ~X86_CF) | (cf ? X86_CF : 0u);
            break;
        }
        case 5: {
            const uint8_t cf = (count <= 8u) ? ((x >> (count - 1u)) & 1u) : 0u;
            x = (count < 8u) ? (uint8_t)(x >> count) : 0u;
            c->regs.eflags = (c->regs.eflags & ~X86_CF) | (cf ? X86_CF : 0u);
            break;
        }
        default: {
            const uint8_t cf = (count <= 8u) ? ((x >> (count - 1u)) & 1u)
                                             : (((int8_t)x < 0) ? 1u : 0u);
            x = (count < 8u) ? (uint8_t)((int8_t)x >> count)
                             : (uint8_t)(((int8_t)x < 0) ? 0xFF : 0);
            c->regs.eflags = (c->regs.eflags & ~X86_CF) | (cf ? X86_CF : 0u);
            break;
        }
    }
    uint32_t f = c->regs.eflags & ~(X86_ZF | X86_SF | X86_PF);
    if (x == 0) f |= X86_ZF;
    if (x & 0x80u) f |= X86_SF;
    if (!__builtin_parity(x)) f |= X86_PF;
    c->regs.eflags = f;
    if (op.is_mem) x86_mem_write8(c, ea, x);
    else *jit_r8(c, op.dst) = x;
}

static inline bool jit_exec_grp3_32(x86_context* c, uint32_t* const R[8],
                                    const jit_op& op, uint32_t ea) {
    const uint32_t v = op.is_mem ? x86_mem_read32(c, ea) : *R[op.dst];
    switch (op.sub) {
        case 0: case 1:
            jit_flags_logic32(c, v & op.imm);
            return true;
        case 2: {
            const uint32_t r = ~v;
            if (op.is_mem) x86_mem_write32(c, ea, r);
            else *R[op.dst] = r;
            return true;
        }
        case 3: {
            const uint32_t r = 0u - v;
            jit_flags_sub32(c, 0u, v, r);
            if (op.is_mem) x86_mem_write32(c, ea, r);
            else *R[op.dst] = r;
            return true;
        }
        case 4: {
            const uint64_t r = (uint64_t)c->regs.eax * v;
            c->regs.eax = (uint32_t)r;
            c->regs.edx = (uint32_t)(r >> 32);
            c->regs.eflags &= ~(X86_CF | X86_OF);
            if (c->regs.edx) c->regs.eflags |= X86_CF | X86_OF;
            return true;
        }
        case 5: {
            const int64_t r = (int64_t)(int32_t)c->regs.eax * (int64_t)(int32_t)v;
            c->regs.eax = (uint32_t)r;
            c->regs.edx = (uint32_t)(r >> 32);
            const bool ov = ((int64_t)(int32_t)c->regs.eax != r);
            c->regs.eflags &= ~(X86_CF | X86_OF);
            if (ov) c->regs.eflags |= X86_CF | X86_OF;
            return true;
        }
        case 6: {
            if (v == 0) {
                if (c->log) c->log("x86: DIV by zero");
                c->running = 0;
                return false;
            }
            const uint64_t dividend = ((uint64_t)c->regs.edx << 32) | c->regs.eax;
            c->regs.eax = (uint32_t)(dividend / v);
            c->regs.edx = (uint32_t)(dividend % v);
            return true;
        }
        default: {
            if (v == 0) {
                if (c->log) c->log("x86: IDIV by zero");
                c->running = 0;
                return false;
            }
            const int64_t dividend = ((int64_t)(int32_t)c->regs.edx << 32) | (uint32_t)c->regs.eax;
            const int32_t divisor = (int32_t)v;
            c->regs.eax = (uint32_t)(dividend / divisor);
            c->regs.edx = (uint32_t)(dividend % divisor);
            return true;
        }
    }
}

// ---- SSE / x87 execution helpers ---------------------------------------
static inline void jit_sse_load_mem(x86_context* c, uint32_t ea, uint8_t* out, int n) {
    memset(out, 0, 16);
    for (int i = 0; i < n; i += 4) {
        const uint32_t v = x86_mem_read32(c, ea + (uint32_t)i);
        memcpy(out + i, &v, 4);
    }
}

static inline void jit_sse_store_mem(x86_context* c, uint32_t ea, const uint8_t* in, int n) {
    for (int i = 0; i < n; i += 4) {
        uint32_t v;
        memcpy(&v, in + i, 4);
        x86_mem_write32(c, ea + (uint32_t)i, v);
    }
}

static inline void jit_sse_arith(int op, int mode, uint8_t* d, const uint8_t* s) {
    if (mode <= JIT_SSE_F32_SCALAR) {
        float a[4], b[4];
        memcpy(a, d, 16);
        memcpy(b, s, 16);
        const int n = (mode == JIT_SSE_F32_SCALAR) ? 1 : 4;
        for (int i = 0; i < n; i++) {
            switch (op) {
                case JIT_SSE_ADD: a[i] += b[i]; break;
                case JIT_SSE_MUL: a[i] *= b[i]; break;
                case JIT_SSE_SUB: a[i] -= b[i]; break;
                case JIT_SSE_DIV: a[i] /= b[i]; break;
                case JIT_SSE_SQRT: a[i] = sqrtf(a[i]); break;
                case JIT_SSE_MIN: a[i] = a[i] < b[i] ? a[i] : b[i]; break;
                default: a[i] = a[i] > b[i] ? a[i] : b[i]; break;
            }
        }
        memcpy(d, a, (mode == JIT_SSE_F32_SCALAR) ? 4u : 16u);
    } else {
        double a[2], b[2];
        memcpy(a, d, 16);
        memcpy(b, s, 16);
        const int n = (mode == JIT_SSE_F64_SCALAR) ? 1 : 2;
        for (int i = 0; i < n; i++) {
            switch (op) {
                case JIT_SSE_ADD: a[i] += b[i]; break;
                case JIT_SSE_MUL: a[i] *= b[i]; break;
                case JIT_SSE_SUB: a[i] -= b[i]; break;
                case JIT_SSE_DIV: a[i] /= b[i]; break;
                case JIT_SSE_SQRT: a[i] = sqrt(a[i]); break;
                case JIT_SSE_MIN: a[i] = a[i] < b[i] ? a[i] : b[i]; break;
                default: a[i] = a[i] > b[i] ? a[i] : b[i]; break;
            }
        }
        memcpy(d, a, (mode == JIT_SSE_F64_SCALAR) ? 8u : 16u);
    }
}

static inline void jit_sse_compare_flags(x86_context* c, double a, double b) {
    c->regs.eflags &= ~(X86_ZF | X86_CF | X86_PF | X86_OF | X86_SF | X86_AF);
    if (a > b) { }
    else if (a < b) c->regs.eflags |= X86_CF;
    else if (a == b) c->regs.eflags |= X86_ZF;
    else c->regs.eflags |= (X86_ZF | X86_CF | X86_PF);
}

static inline double jit_fpu_st(x86_context* c, int i) {
    return c->regs.fpu[(c->regs.fpu_top + i) & 7];
}
static inline void jit_fpu_push(x86_context* c, double v) {
    c->regs.fpu_top = (c->regs.fpu_top - 1 + 8) & 7;
    c->regs.fpu[c->regs.fpu_top] = v;
    c->regs.fpu_tags[c->regs.fpu_top] = 0;
}
static inline void jit_fpu_pop(x86_context* c) {
    c->regs.fpu_tags[c->regs.fpu_top] = 3;
    c->regs.fpu_top = (c->regs.fpu_top + 1) & 7;
}
static inline double jit_fpu_round_prec(x86_context* c, double v) {
    const int prec = (c->regs.fpu_cw >> 8) & 3;
    if (prec == 0) return (double)(float)v;
    return v;
}
static inline void jit_fpu_set_st(x86_context* c, int i, double v) {
    const int idx = (c->regs.fpu_top + i) & 7;
    c->regs.fpu[idx] = jit_fpu_round_prec(c, v);
    c->regs.fpu_tags[idx] = 0;
}
static inline long long jit_fpu_to_int(x86_context* c, double v) {
    switch ((c->regs.fpu_cw >> 10) & 3) {
        case 0: return (long long)nearbyint(v);
        case 1: return (long long)floor(v);
        case 2: return (long long)ceil(v);
        default: return (long long)trunc(v);
    }
}
static inline void jit_fpu_compare_sw(x86_context* c, double a, double b) {
    c->regs.fpu_sw &= ~0x4500;
    if (a < b) c->regs.fpu_sw |= 0x0100;
    else if (a == b) c->regs.fpu_sw |= 0x4000;
}
static inline void jit_fpu_compare_flags(x86_context* c, double a, double b) {
    c->regs.eflags &= ~(X86_ZF | X86_PF | X86_CF | X86_OF | X86_SF | X86_AF);
    if (a != a || b != b) c->regs.eflags |= (X86_ZF | X86_PF | X86_CF);
    else if (a < b) c->regs.eflags |= X86_CF;
    else if (a == b) c->regs.eflags |= X86_ZF;
}

// ---- Cache --------------------------------------------------------------
static inline uint32_t jit_hash(uint32_t va) {
    return ((va * 2654435761u) >> 22) & (JIT_BUCKETS - 1);
}

static jit_cache* jit_get_cache(x86_context* c) {
    if (!c->jit_cache) c->jit_cache = calloc(1, sizeof(jit_cache));
    return (jit_cache*)c->jit_cache;
}

static jit_block* jit_build(x86_context* c, jit_cache* k, uint32_t va) {
    uint32_t idx = jit_hash(va);
    jit_block* b = k->buckets[idx];
    if (!b) {
        b = (jit_block*)calloc(1, sizeof(jit_block));
        if (!b) return nullptr;
        k->buckets[idx] = b;
    } else if (b->start != JIT_EMPTY) {
        k->evictions++;
    }

    b->start = va;
    b->epoch = c->code_epoch;
    b->nops = 0;

    uint32_t p = va;
    while (b->nops < JIT_MAX_OPS) {
        if (!x86_page_mapped(c, p >> X86_PAGE_SHIFT)) break;
        jit_op op;
        int len = jit_decode(c, p, &op);
        if (len <= 0) break;
        b->ops[b->nops++] = op;
        p += (uint32_t)len;
        uint8_t kind = op.kind;
        if (kind == J_JMP || kind == J_JCC || kind == J_JMP_R || kind == J_CALL_R ||
            kind == J_CALL_REL || kind == J_RET || kind == J_RET_I || kind == J_HLT)
            break;
    }
    b->end = p;

    if (b->nops == 0) {
        b->start = JIT_EMPTY; // never match this slot again without a rebuild
        return nullptr;
    }

    // Record the pages this block occupies so a store there invalidates it.
    for (uint32_t q = va & ~0xFFFu; q < p; q += X86_PAGE_SIZE) {
        uint32_t page = q >> X86_PAGE_SHIFT;
        c->code_pages[page >> 6] |= 1ull << (page & 63);
    }
    k->decoded++;
    return b;
}

static inline bool jit_range_has_code(const x86_context* c, uint32_t addr, uint64_t bytes) {
    if (!bytes) return false;
    const uint64_t end = (uint64_t)addr + bytes;
    const uint64_t wrapped_end = end > 0x100000000ULL ? 0x100000000ULL : end;
    const uint32_t p0 = addr >> X86_PAGE_SHIFT;
    const uint32_t p1 = (uint32_t)((wrapped_end - 1) >> X86_PAGE_SHIFT);
    for (uint32_t p = p0; p <= p1; ++p) {
        if ((c->code_pages[p >> 6] >> (p & 63)) & 1ULL) return true;
    }
    return false;
}

int x86_jit_step(x86_context* c) {
    if (!c->jit_enabled || !c->mem.base || !c->running) return 0;
    if (c->insn_count >= c->insn_limit) return 0;

    uint32_t va = c->regs.eip;

    // Import traps are API calls, not code; x86_step owns them.
    if (trt_pe32_is_trap(va)) return 0;

    jit_cache* k = jit_get_cache(c);
    if (!k) return 0;

    uint32_t* R[8] = {
        &c->regs.eax, &c->regs.ecx, &c->regs.edx, &c->regs.ebx,
        &c->regs.esp, &c->regs.ebp, &c->regs.esi, &c->regs.edi
    };

    uint32_t chain = 0;
    jit_block* cur = nullptr;
    for (;;) {
        jit_block* b;
        if (cur) {
            b = cur;
            cur = nullptr;
        } else {
            uint32_t idx = jit_hash(va);
            b = k->buckets[idx];
            if (!b || b->start != va || b->epoch != c->code_epoch) {
                if (chain != 0) return 1;
                b = jit_build(c, k, va);
                if (!b) return 0;
                k->buckets[idx] = b;
            }
        }

        // The limit can only be crossed inside x86_step (one instruction at a
        // time), so a block that would overshoot hands control back for an
        // exact count instead of checking the counter on every op.
        if (b->nops >= c->insn_limit || c->insn_count + b->nops >= c->insn_limit) {
            if (chain == 0) return 0;
            return 1;
        }
        c->insn_count += b->nops;

        uint32_t next_va = 0;
        bool leave = false;
        for (uint32_t i = 0; i < b->nops; i++) {
        const jit_op& op = b->ops[i];
        k->insns++;

        // Resolve the memory operand once per executing op.
        uint32_t ea = 0;
        if (op.is_mem) {
            ea = (uint32_t)op.ea_disp;
            if (op.ea_base != JIT_NO_REG) ea += *R[op.ea_base];
            if (op.ea_idx != JIT_NO_REG) ea += *R[op.ea_idx] * op.ea_scale;
            if (op.ea_fs) ea += c->regs.fs_base;
        }

        switch (op.kind) {
        case J_NOP:
            break;

        case J_MOV_RR:
            *R[op.dst] = *R[op.src];
            break;
        case J_MOV_RM:
            *R[op.dst] = x86_mem_read32(c, ea);
            break;
        case J_MOV_MR:
            x86_mem_write32(c, ea, *R[op.src]);
            break;
        case J_MOV_RI:
            if (op.is_mem) x86_mem_write32(c, ea, op.imm);
            else *R[op.dst] = op.imm;
            break;

        case J_ALU_RR:
            jit_alu32(c, op.sub, R[op.dst], *R[op.src]);
            break;
        case J_ALU_RM:
            jit_alu32(c, op.sub, R[op.dst], x86_mem_read32(c, ea));
            break;
        case J_ALU_MR: {
            uint32_t v = x86_mem_read32(c, ea);
            jit_alu32(c, op.sub, &v, *R[op.src]);
            if (op.sub != 7) x86_mem_write32(c, ea, v); // CMP does not store
            break;
        }
        case J_ALU_RI:
            if (op.is_mem) {
                uint32_t v = x86_mem_read32(c, ea);
                jit_alu32(c, op.sub, &v, op.imm);
                if (op.sub != 7) x86_mem_write32(c, ea, v);
            } else {
                jit_alu32(c, op.sub, R[op.dst], op.imm);
            }
            break;

        case J_TEST_RR:
            jit_flags_logic32(c, *R[op.dst] & *R[op.src]);
            break;
        case J_TEST_RM:
            jit_flags_logic32(c, x86_mem_read32(c, ea) & *R[op.dst]);
            break;

        case J_LEA:
            *R[op.dst] = ea;
            break;

        case J_INC: {
            uint32_t cf = c->regs.eflags & X86_CF;
            uint32_t a = *R[op.dst], r = a + 1;
            jit_flags_add32(c, a, 1, r);
            c->regs.eflags = (c->regs.eflags & ~X86_CF) | cf;
            *R[op.dst] = r;
            break;
        }
        case J_DEC: {
            uint32_t cf = c->regs.eflags & X86_CF;
            uint32_t a = *R[op.dst], r = a - 1;
            jit_flags_sub32(c, a, 1, r);
            c->regs.eflags = (c->regs.eflags & ~X86_CF) | cf;
            *R[op.dst] = r;
            break;
        }

        case J_PUSH_R: {
            const uint32_t value = *R[op.dst];
            c->regs.esp -= 4;
            x86_mem_write32(c, c->regs.esp, value);
            break;
        }
        case J_POP_R: {
            const uint32_t value = x86_mem_read32(c, c->regs.esp);
            c->regs.esp += 4;
            *R[op.dst] = value;
            break;
        }
        case J_PUSH_I:
            c->regs.esp -= 4;
            x86_mem_write32(c, c->regs.esp, op.imm);
            break;
        case J_PUSH_RM: {
            const uint32_t value = op.is_mem ? x86_mem_read32(c, ea) : *R[op.rm];
            c->regs.esp -= 4;
            x86_mem_write32(c, c->regs.esp, value);
            break;
        }

        case J_MOVZX8:
            *R[op.dst] = op.is_mem ? (uint32_t)x86_mem_read8(c, ea) : (uint32_t)*jit_r8(c, op.rm);
            break;
        case J_MOVZX16:
            *R[op.dst] = op.is_mem ? (uint32_t)x86_mem_read16(c, ea) : (uint32_t)(*R[op.rm] & 0xFFFF);
            break;
        case J_MOVSX8:
            *R[op.dst] = op.is_mem ? (uint32_t)(int32_t)(int8_t)x86_mem_read8(c, ea)
                                   : (uint32_t)(int32_t)(int8_t)*jit_r8(c, op.rm);
            break;
        case J_MOVSX16:
            *R[op.dst] = op.is_mem ? (uint32_t)(int32_t)(int16_t)x86_mem_read16(c, ea)
                                   : (uint32_t)(int32_t)(int16_t)(*R[op.rm] & 0xFFFF);
            break;

        case J_MOV8_RR:
            *jit_r8(c, op.dst) = *jit_r8(c, op.src);
            break;
        case J_MOV8_RM:
            *jit_r8(c, op.dst) = x86_mem_read8(c, ea);
            break;
        case J_MOV8_MR:
            x86_mem_write8(c, ea, *jit_r8(c, op.src));
            break;
        case J_MOV8_RI:
            if (op.is_mem) x86_mem_write8(c, ea, (uint8_t)op.imm);
            else *jit_r8(c, op.dst) = (uint8_t)op.imm;
            break;

        case J_ALU8_RR:
            jit_alu8(c, op.sub, jit_r8(c, op.dst), *jit_r8(c, op.src));
            break;
        case J_ALU8_RM:
            jit_alu8(c, op.sub, jit_r8(c, op.dst), x86_mem_read8(c, ea));
            break;
        case J_ALU8_MR: {
            uint8_t v = x86_mem_read8(c, ea);
            jit_alu8(c, op.sub, &v, *jit_r8(c, op.src));
            if (op.sub != 7) x86_mem_write8(c, ea, v);
            break;
        }

        case J_SETCC: {
            uint8_t v = x86_condition(c->regs.eflags, op.sub) ? 1 : 0;
            if (op.is_mem) x86_mem_write8(c, ea, v);
            else *jit_r8(c, op.dst) = v;
            break;
        }
        case J_CMOVCC:
            if (x86_condition(c->regs.eflags, op.sub))
                *R[op.dst] = op.is_mem ? x86_mem_read32(c, ea) : *R[op.rm];
            break;

        case J_CLD:
            c->regs.eflags &= ~X86_DF;
            break;
        case J_STD:
            c->regs.eflags |= X86_DF;
            break;

        case J_MOVSB: {
            const uint32_t step = (c->regs.eflags & X86_DF) ? (uint32_t)-1 : 1u;
            x86_mem_write8(c, c->regs.edi, x86_mem_read8(c, c->regs.esi));
            c->regs.esi += step;
            c->regs.edi += step;
            break;
        }
        case J_MOVSD: {
            const uint32_t step = (c->regs.eflags & X86_DF) ? (uint32_t)-4 : 4u;
            x86_mem_write32(c, c->regs.edi, x86_mem_read32(c, c->regs.esi));
            c->regs.esi += step;
            c->regs.edi += step;
            break;
        }
        case J_STOSB: {
            const uint32_t step = (c->regs.eflags & X86_DF) ? (uint32_t)-1 : 1u;
            x86_mem_write8(c, c->regs.edi, (uint8_t)c->regs.eax);
            c->regs.edi += step;
            break;
        }
        case J_STOSD: {
            const uint32_t step = (c->regs.eflags & X86_DF) ? (uint32_t)-4 : 4u;
            x86_mem_write32(c, c->regs.edi, c->regs.eax);
            c->regs.edi += step;
            break;
        }

        case J_REP_MOVSB:
        case J_REP_MOVSD: {
            const uint32_t cnt = c->regs.ecx;
            if (cnt == 0) break;
            const uint32_t elem = (op.kind == J_REP_MOVSD) ? 4u : 1u;
            const uint64_t bytes = (uint64_t)cnt * elem;
            const uint32_t src = c->regs.esi;
            const uint32_t dst = c->regs.edi;
            if (!(c->regs.eflags & X86_DF) && bytes <= 0x7FFFFFFFULL &&
                (uint64_t)src + bytes <= 0x100000000ULL &&
                (uint64_t)dst + bytes <= 0x100000000ULL &&
                ((uint64_t)src + bytes <= dst || (uint64_t)dst + bytes <= src) &&
                x86_span_mapped(c, src, (uint32_t)bytes) &&
                x86_span_mapped(c, dst, (uint32_t)bytes) &&
                !jit_range_has_code(c, dst, bytes)) {
                memcpy(c->mem.base + dst, c->mem.base + src, (size_t)bytes);
                c->regs.esi += (uint32_t)bytes;
                c->regs.edi += (uint32_t)bytes;
                c->regs.ecx = 0;
                break;
            }
            const uint32_t step = (c->regs.eflags & X86_DF) ? (uint32_t)(-(int32_t)elem) : elem;
            for (uint32_t n = 0; n < cnt; ++n) {
                if (elem == 4u)
                    x86_mem_write32(c, c->regs.edi, x86_mem_read32(c, c->regs.esi));
                else
                    x86_mem_write8(c, c->regs.edi, x86_mem_read8(c, c->regs.esi));
                c->regs.esi += step;
                c->regs.edi += step;
            }
            c->regs.ecx = 0;
            break;
        }

        case J_REP_STOSB:
        case J_REP_STOSD: {
            const uint32_t cnt = c->regs.ecx;
            if (cnt == 0) break;
            const uint32_t elem = (op.kind == J_REP_STOSD) ? 4u : 1u;
            const uint64_t bytes = (uint64_t)cnt * elem;
            const uint32_t dst = c->regs.edi;
            if (!(c->regs.eflags & X86_DF) && bytes <= 0x7FFFFFFFULL &&
                (uint64_t)dst + bytes <= 0x100000000ULL &&
                x86_span_mapped(c, dst, (uint32_t)bytes) &&
                !jit_range_has_code(c, dst, bytes)) {
                if (elem == 1u) {
                    memset(c->mem.base + dst, (uint8_t)c->regs.eax, (size_t)bytes);
                } else {
                    const uint32_t val = c->regs.eax;
                    uint8_t* p = c->mem.base + dst;
                    for (uint32_t n = 0; n < cnt; ++n) memcpy(p + (size_t)n * 4u, &val, 4);
                }
                c->regs.edi += (uint32_t)bytes;
                c->regs.ecx = 0;
                break;
            }
            const uint32_t step = (c->regs.eflags & X86_DF) ? (uint32_t)(-(int32_t)elem) : elem;
            for (uint32_t n = 0; n < cnt; ++n) {
                if (elem == 4u) x86_mem_write32(c, c->regs.edi, c->regs.eax);
                else x86_mem_write8(c, c->regs.edi, (uint8_t)c->regs.eax);
                c->regs.edi += step;
            }
            c->regs.ecx = 0;
            break;
        }

        case J_CDQ:
            c->regs.edx = (c->regs.eax & 0x80000000u) ? 0xFFFFFFFFu : 0u;
            break;
        case J_BSWAP: {
            const uint32_t v = *R[op.dst];
            *R[op.dst] = ((v & 0xFFu) << 24) | ((v & 0xFF00u) << 8) |
                         ((v >> 8) & 0xFF00u) | ((v >> 24) & 0xFFu);
            break;
        }
        case J_XCHG: {
            if (op.is_mem) {
                const uint32_t tmp = x86_mem_read32(c, ea);
                x86_mem_write32(c, ea, *R[op.src]);
                *R[op.src] = tmp;
            } else {
                const uint32_t tmp = *R[op.dst];
                *R[op.dst] = *R[op.src];
                *R[op.src] = tmp;
            }
            break;
        }
        case J_IMUL_RM: {
            const uint32_t s = op.is_mem ? x86_mem_read32(c, ea) : *R[op.rm];
            const int64_t prod = (int64_t)(int32_t)*R[op.dst] * (int64_t)(int32_t)s;
            *R[op.dst] = (uint32_t)prod;
            c->regs.eflags &= ~(X86_CF | X86_OF);
            if ((int64_t)(int32_t)*R[op.dst] != prod) c->regs.eflags |= X86_CF | X86_OF;
            break;
        }
        case J_IMUL_RMI: {
            const uint32_t s = op.is_mem ? x86_mem_read32(c, ea) : *R[op.rm];
            *R[op.dst] = (uint32_t)((int32_t)s * (int32_t)op.imm);
            break;
        }
        case J_SHIFT32:
            jit_exec_shift32(c, R, op, ea);
            break;
        case J_SHIFT8:
            jit_exec_shift8(c, op, ea);
            break;
        case J_GRP3_32:
            if (!jit_exec_grp3_32(c, R, op, ea)) return -1;
            break;

        case J_SSE_MOV: {
            const int nbytes =
                (op.sub == JIT_SSE_MOVSS_LOAD || op.sub == JIT_SSE_MOVSS_STORE) ? 4 :
                (op.sub == JIT_SSE_MOVSD_LOAD || op.sub == JIT_SSE_MOVSD_STORE) ? 8 : 16;
            const bool load = (op.sub == JIT_SSE_MOV16_LOAD ||
                               op.sub == JIT_SSE_MOVSS_LOAD ||
                               op.sub == JIT_SSE_MOVSD_LOAD);
            uint8_t buf[16];
            if (load) {
                if (!op.is_mem) {
                    memcpy(buf, c->regs.xmm[op.rm], 16);
                } else {
                    jit_sse_load_mem(c, ea, buf, nbytes);
                }
                if (nbytes == 16) {
                    memcpy(c->regs.xmm[op.dst], buf, 16);
                } else if (op.is_mem) {
                    memset(c->regs.xmm[op.dst], 0, 16);
                    memcpy(c->regs.xmm[op.dst], buf, (size_t)nbytes);
                } else {
                    memcpy(c->regs.xmm[op.dst], buf, (size_t)nbytes);
                }
            } else {
                memcpy(buf, c->regs.xmm[op.dst], (size_t)nbytes);
                if (!op.is_mem) memcpy(c->regs.xmm[op.rm], buf, (size_t)nbytes);
                else jit_sse_store_mem(c, ea, buf, nbytes);
            }
            break;
        }
        case J_SSE_BITWISE: {
            uint8_t src[16];
            if (!op.is_mem) memcpy(src, c->regs.xmm[op.rm], 16);
            else jit_sse_load_mem(c, ea, src, 16);
            uint8_t* d = c->regs.xmm[op.dst];
            for (int i = 0; i < 16; i++) {
                switch (op.sub) {
                    case 0x54: d[i] &= src[i]; break;
                    case 0x55: d[i] = (uint8_t)(~d[i] & src[i]); break;
                    case 0x56: d[i] |= src[i]; break;
                    default:   d[i] ^= src[i]; break;
                }
            }
            break;
        }
        case J_SSE_ARITH: {
            uint8_t src[16];
            int nbytes = 16;
            if (op.opc == JIT_SSE_F32_SCALAR) nbytes = 4;
            else if (op.opc == JIT_SSE_F64_SCALAR) nbytes = 8;
            if (!op.is_mem) memcpy(src, c->regs.xmm[op.rm], 16);
            else jit_sse_load_mem(c, ea, src, nbytes);
            jit_sse_arith(op.sub, op.opc, c->regs.xmm[op.dst], src);
            break;
        }
        case J_SSE_COMIS: {
            double a, b;
            if (op.opc) {
                memcpy(&a, c->regs.xmm[op.dst], 8);
                if (!op.is_mem) {
                    memcpy(&b, c->regs.xmm[op.rm], 8);
                } else {
                    const uint64_t raw = (uint64_t)x86_mem_read32(c, ea) |
                                         ((uint64_t)x86_mem_read32(c, ea + 4) << 32);
                    memcpy(&b, &raw, 8);
                }
            } else {
                float fa, fb;
                memcpy(&fa, c->regs.xmm[op.dst], 4);
                if (!op.is_mem) {
                    memcpy(&fb, c->regs.xmm[op.rm], 4);
                } else {
                    const uint32_t raw = x86_mem_read32(c, ea);
                    memcpy(&fb, &raw, 4);
                }
                a = fa;
                b = fb;
            }
            jit_sse_compare_flags(c, a, b);
            break;
        }
        case J_SSE_CVT: {
            switch (op.sub) {
                case JIT_CVT_SI2SS:
                case JIT_CVT_SI2SD: {
                    const int32_t iv = op.is_mem ? (int32_t)x86_mem_read32(c, ea)
                                                 : (int32_t)*R[op.rm];
                    if (op.sub == JIT_CVT_SI2SS) {
                        const float f = (float)iv;
                        memset(c->regs.xmm[op.dst], 0, 16);
                        memcpy(c->regs.xmm[op.dst], &f, 4);
                    } else {
                        const double d = (double)iv;
                        memset(c->regs.xmm[op.dst], 0, 16);
                        memcpy(c->regs.xmm[op.dst], &d, 8);
                    }
                    break;
                }
                case JIT_CVT_TSS2SI:
                case JIT_CVT_TSD2SI: {
                    int32_t out;
                    if (op.sub == JIT_CVT_TSS2SI) {
                        float f;
                        if (!op.is_mem) memcpy(&f, c->regs.xmm[op.rm], 4);
                        else {
                            const uint32_t raw = x86_mem_read32(c, ea);
                            memcpy(&f, &raw, 4);
                        }
                        out = (int32_t)f;
                    } else {
                        double d;
                        if (!op.is_mem) memcpy(&d, c->regs.xmm[op.rm], 8);
                        else {
                            const uint64_t raw = (uint64_t)x86_mem_read32(c, ea) |
                                                 ((uint64_t)x86_mem_read32(c, ea + 4) << 32);
                            memcpy(&d, &raw, 8);
                        }
                        out = (int32_t)d;
                    }
                    *R[op.dst] = (uint32_t)out;
                    break;
                }
                case JIT_CVT_SS2SD: {
                    float f;
                    if (!op.is_mem) memcpy(&f, c->regs.xmm[op.rm], 4);
                    else {
                        const uint32_t raw = x86_mem_read32(c, ea);
                        memcpy(&f, &raw, 4);
                    }
                    const double d = (double)f;
                    memset(c->regs.xmm[op.dst], 0, 16);
                    memcpy(c->regs.xmm[op.dst], &d, 8);
                    break;
                }
                default: { // JIT_CVT_SD2SS
                    double d;
                    if (!op.is_mem) memcpy(&d, c->regs.xmm[op.rm], 8);
                    else {
                        const uint64_t raw = (uint64_t)x86_mem_read32(c, ea) |
                                             ((uint64_t)x86_mem_read32(c, ea + 4) << 32);
                        memcpy(&d, &raw, 8);
                    }
                    const float f = (float)d;
                    memset(c->regs.xmm[op.dst], 0, 16);
                    memcpy(c->regs.xmm[op.dst], &f, 4);
                    break;
                }
            }
            break;
        }
        case J_FPU: {
            const int fop = op.opc;
            const int regop = op.sub;
            const int rm = op.rm;
            if (!op.is_mem) {
                switch (fop) {
                    case 0: { // D8: register arithmetic
                        const double st0 = jit_fpu_st(c, 0);
                        const double val = jit_fpu_st(c, rm);
                        switch (regop) {
                            case 0: jit_fpu_set_st(c, 0, st0 + val); break;
                            case 1: jit_fpu_set_st(c, 0, st0 * val); break;
                            case 2: jit_fpu_compare_sw(c, st0, val); break;
                            case 3: jit_fpu_compare_sw(c, st0, val); jit_fpu_pop(c); break;
                            case 4: jit_fpu_set_st(c, 0, st0 - val); break;
                            case 5: jit_fpu_set_st(c, 0, val - st0); break;
                            case 6: jit_fpu_set_st(c, 0, st0 / val); break;
                            default: jit_fpu_set_st(c, 0, val / st0); break;
                        }
                        break;
                    }
                    case 1: { // D9: register forms
                        switch (regop) {
                            case 0: jit_fpu_push(c, jit_fpu_st(c, rm)); break;
                            case 1: {
                                const double t = jit_fpu_st(c, 0);
                                jit_fpu_set_st(c, 0, jit_fpu_st(c, rm));
                                jit_fpu_set_st(c, rm, t);
                                break;
                            }
                            case 2: break; // FNOP
                            default: { // FCHS/FABS/FTST
                                switch (rm) {
                                    case 0: jit_fpu_set_st(c, 0, -jit_fpu_st(c, 0)); break;
                                    case 1: {
                                        const double v = jit_fpu_st(c, 0);
                                        jit_fpu_set_st(c, 0, (v < 0) ? -v : v);
                                        break;
                                    }
                                    default: jit_fpu_compare_sw(c, jit_fpu_st(c, 0), 0.0); break;
                                }
                                break;
                            }
                        }
                        break;
                    }
                    case 2: // DB: FUCOMI/FCOMI
                        if (regop == 5 || regop == 6)
                            jit_fpu_compare_flags(c, jit_fpu_st(c, 0), jit_fpu_st(c, rm));
                        break;
                    case 3: // DD: FSTP ST(i)
                        if (regop == 3) {
                            jit_fpu_set_st(c, rm, jit_fpu_st(c, 0));
                            jit_fpu_pop(c);
                        }
                        break;
                    case 4: { // DE: pop forms
                        switch (regop) {
                            case 0:
                                jit_fpu_set_st(c, rm, jit_fpu_st(c, rm) + jit_fpu_st(c, 0));
                                jit_fpu_pop(c);
                                break;
                            case 1:
                                jit_fpu_set_st(c, rm, jit_fpu_st(c, rm) * jit_fpu_st(c, 0));
                                jit_fpu_pop(c);
                                break;
                            case 3: {
                                const double a = jit_fpu_st(c, 0), b = jit_fpu_st(c, 1);
                                jit_fpu_compare_sw(c, a, b);
                                jit_fpu_pop(c);
                                jit_fpu_pop(c);
                                break;
                            }
                            case 4:
                                jit_fpu_set_st(c, rm, jit_fpu_st(c, rm) - jit_fpu_st(c, 0));
                                jit_fpu_pop(c);
                                break;
                            case 5:
                                jit_fpu_set_st(c, rm, jit_fpu_st(c, 0) - jit_fpu_st(c, rm));
                                jit_fpu_pop(c);
                                break;
                            case 6:
                                jit_fpu_set_st(c, rm, jit_fpu_st(c, rm) / jit_fpu_st(c, 0));
                                jit_fpu_pop(c);
                                break;
                            case 7:
                                jit_fpu_set_st(c, rm, jit_fpu_st(c, 0) / jit_fpu_st(c, rm));
                                jit_fpu_pop(c);
                                break;
                            default: break;
                        }
                        break;
                    }
                    default: // DF: FNSTSW AX / FUCOMIP / FCOMIP
                        switch (regop) {
                            case 4:
                                c->regs.eax = (c->regs.eax & 0xFFFF0000u) | c->regs.fpu_sw;
                                break;
                            case 5:
                            case 6:
                                jit_fpu_compare_flags(c, jit_fpu_st(c, 0), jit_fpu_st(c, rm));
                                jit_fpu_pop(c);
                                break;
                            default: break;
                        }
                        break;
                }
            } else {
                switch (fop) {
                    case 0: { // D8: m32 float arithmetic
                        const uint32_t raw = x86_mem_read32(c, ea);
                        float f;
                        memcpy(&f, &raw, 4);
                        const double val = (double)f;
                        const double st0 = jit_fpu_st(c, 0);
                        switch (regop) {
                            case 0: jit_fpu_set_st(c, 0, st0 + val); break;
                            case 1: jit_fpu_set_st(c, 0, st0 * val); break;
                            case 2: jit_fpu_compare_sw(c, st0, val); break;
                            case 3: jit_fpu_compare_sw(c, st0, val); jit_fpu_pop(c); break;
                            case 4: jit_fpu_set_st(c, 0, st0 - val); break;
                            case 5: jit_fpu_set_st(c, 0, val - st0); break;
                            case 6: jit_fpu_set_st(c, 0, st0 / val); break;
                            default: jit_fpu_set_st(c, 0, val / st0); break;
                        }
                        break;
                    }
                    case 1: { // D9 memory
                        switch (regop) {
                            case 0: {
                                const uint32_t raw = x86_mem_read32(c, ea);
                                float f;
                                memcpy(&f, &raw, 4);
                                jit_fpu_push(c, (double)f);
                                break;
                            }
                            case 2:
                            case 3: {
                                const float f = (float)jit_fpu_st(c, 0);
                                uint32_t raw;
                                memcpy(&raw, &f, 4);
                                x86_mem_write32(c, ea, raw);
                                if (regop == 3) jit_fpu_pop(c);
                                break;
                            }
                            case 5:
                                c->regs.fpu_cw = x86_mem_read16(c, ea);
                                break;
                            default:
                                x86_mem_write16(c, ea, c->regs.fpu_cw);
                                break;
                        }
                        break;
                    }
                    case 2: { // DB memory: int32 load/store
                        switch (regop) {
                            case 0: {
                                const int32_t v = (int32_t)x86_mem_read32(c, ea);
                                jit_fpu_push(c, (double)v);
                                break;
                            }
                            case 2:
                            case 3: {
                                const int32_t v = (int32_t)jit_fpu_to_int(c, jit_fpu_st(c, 0));
                                x86_mem_write32(c, ea, (uint32_t)v);
                                if (regop == 3) jit_fpu_pop(c);
                                break;
                            }
                            default: break;
                        }
                        break;
                    }
                    case 3: { // DD memory: double load/store / FNSTSW
                        switch (regop) {
                            case 0: {
                                const uint64_t raw = (uint64_t)x86_mem_read32(c, ea) |
                                                     ((uint64_t)x86_mem_read32(c, ea + 4) << 32);
                                double d;
                                memcpy(&d, &raw, 8);
                                jit_fpu_push(c, d);
                                break;
                            }
                            case 2:
                            case 3: {
                                const double d = jit_fpu_st(c, 0);
                                uint64_t raw;
                                memcpy(&raw, &d, 8);
                                x86_mem_write32(c, ea, (uint32_t)(raw & 0xFFFFFFFFu));
                                x86_mem_write32(c, ea + 4, (uint32_t)(raw >> 32));
                                if (regop == 3) jit_fpu_pop(c);
                                break;
                            }
                            default:
                                x86_mem_write16(c, ea, c->regs.fpu_sw);
                                break;
                        }
                        break;
                    }
                    default: { // DE memory: int32 arithmetic
                        switch (regop) {
                            case 0: {
                                const int32_t v = (int32_t)x86_mem_read32(c, ea);
                                jit_fpu_set_st(c, 0, jit_fpu_st(c, 0) + v);
                                break;
                            }
                            case 3: {
                                const int32_t v = (int32_t)x86_mem_read32(c, ea);
                                const double dval = (double)v;
                                const double st0 = jit_fpu_st(c, 0);
                                jit_fpu_compare_sw(c, st0, dval);
                                jit_fpu_pop(c);
                                break;
                            }
                            case 4: {
                                const int32_t v = (int32_t)x86_mem_read32(c, ea);
                                jit_fpu_set_st(c, 0, jit_fpu_st(c, 0) - v);
                                break;
                            }
                            default: {
                                const int32_t v = (int32_t)x86_mem_read32(c, ea);
                                jit_fpu_set_st(c, 0, jit_fpu_st(c, 0) / v);
                                break;
                            }
                        }
                        break;
                    }
                }
            }
            break;
        }

        case J_JMP:
            c->regs.eip = op.target;
            next_va = op.target;
            leave = true;
            break;
        case J_JCC:
            c->regs.eip = x86_condition(c->regs.eflags, op.sub) ? op.target : b->end;
            next_va = c->regs.eip;
            leave = true;
            break;
        case J_JMP_R:
            c->regs.eip = op.is_mem ? x86_mem_read32(c, ea) : *R[op.rm];
            return 1;
        case J_CALL_R: {
            uint32_t t = op.is_mem ? x86_mem_read32(c, ea) : *R[op.rm];
            c->regs.esp -= 4;
            x86_mem_write32(c, c->regs.esp, b->end);
            c->regs.eip = t;
            return 1;
        }
        case J_CALL_REL:
            c->regs.esp -= 4;
            x86_mem_write32(c, c->regs.esp, b->end);
            c->regs.eip = op.target;
            return 1;
        case J_RET:
            c->regs.eip = x86_mem_read32(c, c->regs.esp);
            c->regs.esp += 4;
            return 1;
        case J_RET_I:
            c->regs.eip = x86_mem_read32(c, c->regs.esp);
            c->regs.esp += 4 + op.imm;
            return 1;

        case J_HLT:
            c->regs.eip = b->end;
            x86_halt(c, b->end - 1);
            return 1;

        default:
            // Unknown kinds never leave the decoder; treat as a hard stop so a
            // future bug fails loudly instead of silently mis-executing.
            if (c->log) c->log("x86/jit: internal error: unknown op kind");
            c->running = 0;
            c->execution = X86_EXEC_JIT_FAILURE;
            return -1;
        }
        if (leave) break;
        }
        if (!leave) {
            c->regs.eip = b->end;
            return 1;
        }
        // Direct JMP/JCC block-to-block chaining: reuse an already cached
        // block at the target while budgets and code invalidation allow it.
        if (!c->running || c->execution != X86_EXEC_OK || x86_stop_requested(c)) return 1;
        if (++chain >= JIT_MAX_CHAIN) return 1;
        if (c->code_epoch != b->epoch) return 1;
        va = next_va;
        {
            const uint32_t nidx = jit_hash(va);
            jit_block* nb = k->buckets[nidx];
            if (!nb || nb->start != va || nb->epoch != c->code_epoch) return 1;
            cur = nb;
        }
    }
}

void x86_jit_flush(x86_context* c) {
    c->code_epoch++;
}

void x86_jit_free(x86_context* c) {
    if (!c || !c->jit_cache) return;
    jit_cache* k = (jit_cache*)c->jit_cache;
    for (int i = 0; i < JIT_BUCKETS; ++i) {
        free(k->buckets[i]);
        k->buckets[i] = nullptr;
    }
    free(k);
    c->jit_cache = nullptr;
}

void x86_jit_note_write(x86_context* c, uint32_t addr) {
    x86_note_code_write(c, addr);
}

// Stats live in the context's cache; a null cache reports zeros.
void x86_jit_get_stats(x86_context* c, x86_jit_stats* out) {
    if (!out) return;
    memset(out, 0, sizeof(*out));
    jit_cache* k = (jit_cache*)c->jit_cache;
    if (!k) return;
    out->blocks = k->decoded;
    out->insns = k->insns;
    out->decoded = k->decoded;
    out->evictions = k->evictions;
}
