#include "specula/alu.hpp"

namespace specula {
namespace {

std::int32_t as_signed(std::uint32_t value) { return static_cast<std::int32_t>(value); }

}  // namespace

std::uint32_t alu(Op op, std::uint32_t a, std::uint32_t b) {
  switch (op) {
    case Op::Add: case Op::Addi:
    case Op::Lb: case Op::Lh: case Op::Lw: case Op::Lbu: case Op::Lhu:
    case Op::Sb: case Op::Sh: case Op::Sw: return a + b;
    case Op::Sub: return a - b;
    case Op::Sll: case Op::Slli: return a << (b & 31u);
    case Op::Slt: case Op::Slti: return as_signed(a) < as_signed(b) ? 1u : 0u;
    case Op::Sltu: case Op::Sltiu: return a < b ? 1u : 0u;
    case Op::Xor: case Op::Xori: return a ^ b;
    case Op::Srl: case Op::Srli: return a >> (b & 31u);
    case Op::Sra: case Op::Srai: return static_cast<std::uint32_t>(as_signed(a) >> (b & 31u));
    case Op::Or: case Op::Ori: return a | b;
    case Op::And: case Op::Andi: return a & b;
    case Op::Lui: return b << 12;
    case Op::Auipc: return a + (b << 12);
    case Op::Jalr: return (a + b) & ~1u;
    case Op::Illegal: case Op::Beq: case Op::Bne: case Op::Blt: case Op::Bge: case Op::Bltu:
    case Op::Bgeu: case Op::Jal: case Op::Ecall: case Op::Ebreak: break;
  }
  return 0;
}

bool branch_taken(Op op, std::uint32_t a, std::uint32_t b) {
  switch (op) {
    case Op::Beq: return a == b;
    case Op::Bne: return a != b;
    case Op::Blt: return as_signed(a) < as_signed(b);
    case Op::Bge: return as_signed(a) >= as_signed(b);
    case Op::Bltu: return a < b;
    case Op::Bgeu: return a >= b;
    default: return false;
  }
}

}  // namespace specula
