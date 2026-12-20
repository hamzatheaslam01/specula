#include "specula/isa.hpp"

#include <array>
#include <string_view>

namespace specula {
namespace {

std::int32_t sign_extend(std::uint32_t value, unsigned bits) {
  const std::uint32_t sign = 1u << (bits - 1);
  return static_cast<std::int32_t>((value ^ sign) - sign);
}

std::uint32_t field(std::uint32_t word, unsigned low, unsigned count) {
  return (word >> low) & ((1u << count) - 1u);
}

Op op_reg(std::uint32_t funct3, std::uint32_t funct7) {
  constexpr std::array<Op, 8> base{Op::Add, Op::Sll, Op::Slt, Op::Sltu, Op::Xor, Op::Srl, Op::Or, Op::And};
  if (funct7 == 0) return base[funct3];
  if (funct7 == 0x20 && funct3 == 0) return Op::Sub;
  if (funct7 == 0x20 && funct3 == 5) return Op::Sra;
  return Op::Illegal;
}

Op op_imm(std::uint32_t funct3, std::uint32_t funct7) {
  switch (funct3) {
    case 0: return Op::Addi;
    case 1: return funct7 == 0 ? Op::Slli : Op::Illegal;
    case 2: return Op::Slti;
    case 3: return Op::Sltiu;
    case 4: return Op::Xori;
    case 5: return funct7 == 0 ? Op::Srli : funct7 == 0x20 ? Op::Srai : Op::Illegal;
    case 6: return Op::Ori;
    default: return Op::Andi;
  }
}

constexpr std::array<Op, 8> kLoads{Op::Lb, Op::Lh, Op::Lw, Op::Illegal, Op::Lbu, Op::Lhu, Op::Illegal, Op::Illegal};
constexpr std::array<Op, 8> kStores{Op::Sb, Op::Sh, Op::Sw, Op::Illegal, Op::Illegal, Op::Illegal, Op::Illegal, Op::Illegal};
constexpr std::array<Op, 8> kBranches{Op::Beq, Op::Bne, Op::Illegal, Op::Illegal, Op::Blt, Op::Bge, Op::Bltu, Op::Bgeu};

// Indexed by Op, in declaration order.
constexpr std::array<std::string_view, 40> kNames{
    "illegal", "add",  "sub",   "sll",  "slt",  "sltu", "xor",  "srl",  "sra",   "or",
    "and",     "addi", "slti",  "sltiu", "xori", "ori", "andi", "slli", "srli",  "srai",
    "lb",      "lh",   "lw",    "lbu",  "lhu",  "sb",   "sh",   "sw",   "beq",   "bne",
    "blt",     "bge",  "bltu",  "bgeu", "lui",  "auipc", "jal", "jalr", "ecall", "ebreak"};

constexpr std::array<std::string_view, 32> kRegisters{
    "zero", "ra", "sp", "gp", "tp",  "t0",  "t1", "t2", "s0", "s1", "a0",
    "a1",   "a2", "a3", "a4", "a5",  "a6",  "a7", "s2", "s3", "s4", "s5",
    "s6",   "s7", "s8", "s9", "s10", "s11", "t3", "t4", "t5", "t6"};

std::string hex(std::uint32_t value, int min_digits = 1) {
  std::string out;
  for (int digits = 0; value != 0 || digits < min_digits; ++digits, value >>= 4) {
    out.insert(out.begin(), "0123456789abcdef"[value & 0xF]);
  }
  return out;
}

}  // namespace

Insn decode(std::uint32_t word) {
  Insn insn;
  const std::uint32_t opcode = field(word, 0, 7);
  const std::uint32_t funct3 = field(word, 12, 3);
  const std::uint32_t funct7 = field(word, 25, 7);
  const auto rd = static_cast<std::uint8_t>(field(word, 7, 5));
  const auto rs1 = static_cast<std::uint8_t>(field(word, 15, 5));
  const auto rs2 = static_cast<std::uint8_t>(field(word, 20, 5));
  const std::int32_t imm_i = sign_extend(word >> 20, 12);

  // Fills the fields a format uses. A field the format lacks stays zero.
  const auto set = [&insn](Op op, Kind kind, std::uint8_t d, std::uint8_t s1, std::uint8_t s2,
                           std::int32_t imm) {
    if (op == Op::Illegal) return;
    insn = Insn{op, kind, d, s1, s2, imm, s1 != 0, s2 != 0, d != 0};
  };

  switch (opcode) {
    case 0x33: set(op_reg(funct3, funct7), Kind::AluReg, rd, rs1, rs2, 0); break;
    case 0x13: {
      const Op op = op_imm(funct3, funct7);
      const bool shift = funct3 == 1 || funct3 == 5;
      set(op, Kind::AluImm, rd, rs1, 0, shift ? static_cast<std::int32_t>(rs2) : imm_i);
      break;
    }
    case 0x03: set(kLoads[funct3], Kind::Load, rd, rs1, 0, imm_i); break;
    case 0x23:
      set(kStores[funct3], Kind::Store, 0, rs1, rs2,
          sign_extend((funct7 << 5) | field(word, 7, 5), 12));
      break;
    case 0x63:
      set(kBranches[funct3], Kind::Branch, 0, rs1, rs2,
          sign_extend((field(word, 31, 1) << 12) | (field(word, 7, 1) << 11) |
                          (field(word, 25, 6) << 5) | (field(word, 8, 4) << 1),
                      13));
      break;
    case 0x37: set(Op::Lui, Kind::Upper, rd, 0, 0, static_cast<std::int32_t>(word >> 12)); break;
    case 0x17: set(Op::Auipc, Kind::Upper, rd, 0, 0, static_cast<std::int32_t>(word >> 12)); break;
    case 0x6F:
      set(Op::Jal, Kind::Jal, rd, 0, 0,
          sign_extend((field(word, 31, 1) << 20) | (field(word, 12, 8) << 12) |
                          (field(word, 20, 1) << 11) | (field(word, 21, 10) << 1),
                      21));
      break;
    case 0x67:
      if (funct3 == 0) set(Op::Jalr, Kind::Jalr, rd, rs1, 0, imm_i);
      break;
    case 0x73:
      if (word == 0x00000073) set(Op::Ecall, Kind::Halt, 0, 0, 0, 0);
      if (word == 0x00100073) set(Op::Ebreak, Kind::Halt, 0, 0, 0, 0);
      break;
    default: break;
  }
  return insn;
}

std::string_view register_name(std::uint8_t reg) { return kRegisters[reg & 31u]; }

std::string disassemble(std::uint32_t word, std::uint32_t pc) {
  const Insn insn = decode(word);
  if (insn.op == Op::Illegal) return ".word 0x" + hex(word, 8);

  const std::string name(kNames[static_cast<std::size_t>(insn.op)]);
  const std::string rd(kRegisters[insn.rd]);
  const std::string rs1(kRegisters[insn.rs1]);
  const std::string rs2(kRegisters[insn.rs2]);
  const std::string imm = std::to_string(insn.imm);
  const auto target = [&] { return "0x" + hex(pc + static_cast<std::uint32_t>(insn.imm)); };

  switch (insn.kind) {
    case Kind::AluReg: return name + " " + rd + ", " + rs1 + ", " + rs2;
    case Kind::AluImm: return name + " " + rd + ", " + rs1 + ", " + imm;
    case Kind::Upper: return name + " " + rd + ", 0x" + hex(static_cast<std::uint32_t>(insn.imm));
    case Kind::Load:
    case Kind::Jalr: return name + " " + rd + ", " + imm + "(" + rs1 + ")";
    case Kind::Store: return name + " " + rs2 + ", " + imm + "(" + rs1 + ")";
    case Kind::Branch: return name + " " + rs1 + ", " + rs2 + ", " + target();
    case Kind::Jal: return name + " " + rd + ", " + target();
    case Kind::Halt:
    case Kind::Illegal: break;
  }
  return name;
}

}  // namespace specula
