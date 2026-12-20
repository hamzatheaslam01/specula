#include <doctest.h>

#include <cstdint>
#include <string>

#include "specula/alu.hpp"
#include "specula/isa.hpp"
#include "specula/types.hpp"

using namespace specula;

namespace {

using u32 = std::uint32_t;

u32 r_type(u32 f7, u32 rs2, u32 rs1, u32 f3, u32 rd, u32 opcode) {
  return (f7 << 25) | (rs2 << 20) | (rs1 << 15) | (f3 << 12) | (rd << 7) | opcode;
}
u32 i_type(std::int32_t imm, u32 rs1, u32 f3, u32 rd, u32 opcode) {
  return ((static_cast<u32>(imm) & 0xFFFu) << 20) | (rs1 << 15) | (f3 << 12) | (rd << 7) | opcode;
}
u32 s_type(std::int32_t imm, u32 rs2, u32 rs1, u32 f3) {
  const u32 v = static_cast<u32>(imm);
  return r_type((v >> 5) & 0x7F, rs2, rs1, f3, v & 0x1F, 0x23);
}
u32 b_type(std::int32_t imm, u32 rs2, u32 rs1, u32 f3) {
  const u32 v = static_cast<u32>(imm);
  return (((v >> 12) & 1) << 31) | (((v >> 5) & 0x3F) << 25) | (rs2 << 20) | (rs1 << 15) |
         (f3 << 12) | (((v >> 1) & 0xF) << 8) | (((v >> 11) & 1) << 7) | 0x63;
}
u32 j_type(std::int32_t imm, u32 rd) {
  const u32 v = static_cast<u32>(imm);
  return (((v >> 20) & 1) << 31) | (((v >> 1) & 0x3FF) << 21) | (((v >> 11) & 1) << 20) |
         (((v >> 12) & 0xFF) << 12) | (rd << 7) | 0x6F;
}

void check(u32 word, Op op, const std::string& text, u32 pc = 0) {
  CAPTURE(text);
  CHECK(decode(word).op == op);
  CHECK(disassemble(word, pc) == text);
}

}  // namespace

TEST_CASE("fixed encodings") {
  check(0xfff28293, Op::Addi, "addi t0, t0, -1");
  check(0x406284b3, Op::Sub, "sub s1, t0, t1");
  check(0x4012d893, Op::Srai, "srai a7, t0, 1");
  check(0x00052283, Op::Lw, "lw t0, 0(a0)");
  check(0x00112223, Op::Sw, "sw ra, 4(sp)");
  check(0xfe029ce3, Op::Bne, "bne t0, zero, 0x0", 8);
  check(0x008000ef, Op::Jal, "jal ra, 0x8");
  check(0x00008067, Op::Jalr, "jalr zero, 0(ra)");
}

TEST_CASE("every instruction decodes and disassembles") {
  struct R { u32 f3, f7; Op op; const char* name; };
  for (const R& r : {R{0, 0, Op::Add, "add"}, R{0, 0x20, Op::Sub, "sub"}, R{1, 0, Op::Sll, "sll"},
                     R{2, 0, Op::Slt, "slt"}, R{3, 0, Op::Sltu, "sltu"}, R{4, 0, Op::Xor, "xor"},
                     R{5, 0, Op::Srl, "srl"}, R{5, 0x20, Op::Sra, "sra"}, R{6, 0, Op::Or, "or"},
                     R{7, 0, Op::And, "and"}}) {
    check(r_type(r.f7, 7, 6, r.f3, 5, 0x33), r.op, std::string(r.name) + " t0, t1, t2");
  }
  for (const R& r : {R{0, 0, Op::Addi, "addi"}, R{2, 0, Op::Slti, "slti"}, R{3, 0, Op::Sltiu, "sltiu"},
                     R{4, 0, Op::Xori, "xori"}, R{6, 0, Op::Ori, "ori"}, R{7, 0, Op::Andi, "andi"}}) {
    check(i_type(-4, 6, r.f3, 5, 0x13), r.op, std::string(r.name) + " t0, t1, -4");
  }
  for (const R& r : {R{1, 0, Op::Slli, "slli"}, R{5, 0, Op::Srli, "srli"}, R{5, 0x20, Op::Srai, "srai"}}) {
    check(r_type(r.f7, 31, 6, r.f3, 5, 0x13), r.op, std::string(r.name) + " t0, t1, 31");
  }
  for (const R& r : {R{0, 0, Op::Lb, "lb"}, R{1, 0, Op::Lh, "lh"}, R{2, 0, Op::Lw, "lw"},
                     R{4, 0, Op::Lbu, "lbu"}, R{5, 0, Op::Lhu, "lhu"}}) {
    check(i_type(8, 2, r.f3, 5, 0x03), r.op, std::string(r.name) + " t0, 8(sp)");
  }
  for (const R& r : {R{0, 0, Op::Sb, "sb"}, R{1, 0, Op::Sh, "sh"}, R{2, 0, Op::Sw, "sw"}}) {
    check(s_type(8, 5, 2, r.f3), r.op, std::string(r.name) + " t0, 8(sp)");
  }
  for (const R& r : {R{0, 0, Op::Beq, "beq"}, R{1, 0, Op::Bne, "bne"}, R{4, 0, Op::Blt, "blt"},
                     R{5, 0, Op::Bge, "bge"}, R{6, 0, Op::Bltu, "bltu"}, R{7, 0, Op::Bgeu, "bgeu"}}) {
    check(b_type(8, 0, 5, r.f3), r.op, std::string(r.name) + " t0, zero, 0x8");
  }
  check(0x123452b7, Op::Lui, "lui t0, 0x12345");
  check(0x00000297, Op::Auipc, "auipc t0, 0x0");
  check(j_type(16, 1), Op::Jal, "jal ra, 0x10");
  check(0x00000073, Op::Ecall, "ecall");
  check(0x00100073, Op::Ebreak, "ebreak");
}

TEST_CASE("immediates at their extremes") {
  for (const std::int32_t v : {-2048, 2047}) {
    CHECK(decode(i_type(v, 1, 0, 1, 0x13)).imm == v);
    CHECK(decode(i_type(v, 1, 2, 1, 0x03)).imm == v);
    CHECK(decode(i_type(v, 1, 0, 1, 0x67)).imm == v);
    CHECK(decode(s_type(v, 1, 2, 2)).imm == v);
  }
  for (const std::int32_t v : {-4096, 4094}) CHECK(decode(b_type(v, 1, 2, 0)).imm == v);
  for (const std::int32_t v : {-1048576, 1048574}) CHECK(decode(j_type(v, 1)).imm == v);
  CHECK(decode(0x000002b7).imm == 0);
  CHECK(decode(0xfffff2b7).imm == 0xFFFFF);
  CHECK(disassemble(j_type(-8, 0), 0) == "jal zero, 0xfffffff8");
}

TEST_CASE("illegal encodings") {
  const u32 words[] = {
      0x00000000, 0xffffffff,
      r_type(0x01, 1, 1, 0, 1, 0x33),  // multiply is unsupported
      r_type(0x20, 1, 1, 1, 1, 0x33),  // bad funct7
      r_type(0x20, 1, 1, 1, 1, 0x13),  // slli with funct7 20h
      r_type(0x10, 1, 1, 5, 1, 0x13),
      i_type(0, 1, 3, 1, 0x03), i_type(0, 1, 6, 1, 0x03), i_type(0, 1, 7, 1, 0x03),
      s_type(0, 1, 1, 3), b_type(8, 1, 1, 2), b_type(8, 1, 1, 3),
      i_type(0, 1, 1, 1, 0x67),
      0x00200073, 0x000000f3, 0x0000000f};
  for (const u32 word : words) {
    CAPTURE(word);
    const Insn insn = decode(word);
    CHECK(insn.op == Op::Illegal);
    CHECK(insn.kind == Kind::Illegal);
    CHECK_FALSE(insn.reads_rs1);
    CHECK_FALSE(insn.reads_rs2);
    CHECK_FALSE(insn.writes_rd);
  }
  CHECK(disassemble(0xffffffff, 0) == ".word 0xffffffff");
  CHECK(disassemble(0, 0) == ".word 0x00000000");
}

TEST_CASE("reads and writes") {
  const auto table = [](u32 word, bool rs1, bool rs2, bool rd) {
    CAPTURE(word);
    const Insn insn = decode(word);
    CHECK(insn.reads_rs1 == rs1);
    CHECK(insn.reads_rs2 == rs2);
    CHECK(insn.writes_rd == rd);
  };
  table(r_type(0, 7, 6, 0, 5, 0x33), true, true, true);
  table(s_type(0, 5, 2, 2), true, true, false);
  table(b_type(8, 6, 5, 0), true, true, false);
  table(i_type(7, 6, 0, 5, 0x13), true, false, true);
  table(i_type(7, 6, 2, 5, 0x03), true, false, true);
  table(i_type(7, 6, 0, 5, 0x67), true, false, true);
  table(0xfffff2b7, false, false, true);  // lui: immediate bits are not registers
  table(0xfffff297, false, false, true);
  table(j_type(-2, 5), false, false, true);
  table(0x00000073, false, false, false);
  table(0x00100073, false, false, false);
  table(r_type(0, 0, 0, 0, 0, 0x33), false, false, false);  // x0 is never read or written
}

TEST_CASE("alu") {
  CHECK(alu(Op::Add, 0xFFFFFFFF, 2) == 1);
  CHECK(alu(Op::Sub, 0, 1) == 0xFFFFFFFF);
  CHECK(alu(Op::Sll, 1, 33) == 2);
  CHECK(alu(Op::Srl, 0x80000000, 4) == 0x08000000);
  CHECK(alu(Op::Sra, 0x80000000, 4) == 0xF8000000);
  CHECK(alu(Op::Slt, 0xFFFFFFFF, 1) == 1);
  CHECK(alu(Op::Sltu, 0xFFFFFFFF, 1) == 0);
  CHECK(alu(Op::Sltiu, 5, 0xFFFFFFFF) == 1);  // -1 is sign-extended, then compared unsigned
  CHECK(alu(Op::Xor, 0xF0, 0xFF) == 0x0F);
  CHECK(alu(Op::Or, 0xF0, 0x0F) == 0xFF);
  CHECK(alu(Op::And, 0xF0, 0x3C) == 0x30);
  CHECK(alu(Op::Lui, 0, 0x12345) == 0x12345000);
  CHECK(alu(Op::Auipc, 8, 1) == 0x1008);
  CHECK(alu(Op::Jalr, 0x10, 3) == 0x12);
  CHECK(alu(Op::Lw, 0x10000000, 0xFFFFFFFC) == 0x0FFFFFFC);
}

TEST_CASE("branch conditions") {
  CHECK(branch_taken(Op::Beq, 1, 1));
  CHECK_FALSE(branch_taken(Op::Bne, 1, 1));
  CHECK(branch_taken(Op::Blt, 0xFFFFFFFF, 0));
  CHECK_FALSE(branch_taken(Op::Bltu, 0xFFFFFFFF, 0));
  CHECK(branch_taken(Op::Bge, 0, 0xFFFFFFFF));
  CHECK(branch_taken(Op::Bgeu, 0xFFFFFFFF, 0));
}

TEST_CASE("halt reason names") {
  CHECK(to_string(HaltReason::EndOfProgram) == "end_of_program");
  CHECK(to_string(HaltReason::CycleLimit) == "cycle_limit");
}
