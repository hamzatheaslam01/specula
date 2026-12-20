#pragma once
#include <cstdint>
#include <string>
#include <string_view>

namespace specula {

enum class Kind { Illegal, AluReg, AluImm, Upper, Load, Store, Branch, Jal, Jalr, Halt };
enum class Op {
  Illegal, Add, Sub, Sll, Slt, Sltu, Xor, Srl, Sra, Or, And,
  Addi, Slti, Sltiu, Xori, Ori, Andi, Slli, Srli, Srai,
  Lb, Lh, Lw, Lbu, Lhu, Sb, Sh, Sw, Beq, Bne, Blt, Bge, Bltu, Bgeu,
  Lui, Auipc, Jal, Jalr, Ecall, Ebreak
};
struct Insn {
  Op op = Op::Illegal;
  Kind kind = Kind::Illegal;
  std::uint8_t rd = 0, rs1 = 0, rs2 = 0;  // 0 when the format has no such field
  std::int32_t imm = 0;                   // lui and auipc: the unshifted 20-bit field
  bool reads_rs1 = false, reads_rs2 = false;  // true only for a real read of a register other than x0
  bool writes_rd = false;                     // false when rd is x0
};
Insn decode(std::uint32_t word);
std::string disassemble(std::uint32_t word, std::uint32_t pc);
std::string_view register_name(std::uint8_t reg);  // the ABI name

}  // namespace specula
