#include "specula/interpreter.hpp"

#include "specula/alu.hpp"
#include "specula/isa.hpp"

namespace specula {

Interpreter::Interpreter(const Program& program, std::uint64_t max_steps)
    : words_(program.words), memory_(program.data), max_steps_(max_steps) {
  regs_[2] = kInitialSp;
}

std::optional<Commit> Interpreter::stop(HaltReason reason) {
  halt_ = reason;
  return std::nullopt;
}

std::optional<Commit> Interpreter::step() {
  if (halt_ != HaltReason::None) return std::nullopt;
  if (retired_ >= max_steps_) return stop(HaltReason::CycleLimit);

  const std::uint32_t index = (pc_ - kTextBase) / 4;
  if (index == words_.size()) return stop(HaltReason::EndOfProgram);
  if (index > words_.size()) return stop(HaltReason::FetchAccessFault);

  const Insn insn = decode(words_[index]);
  if (insn.op == Op::Illegal) return stop(HaltReason::IllegalInstruction);

  const std::uint32_t a = regs_[insn.rs1];
  const std::uint32_t b = regs_[insn.rs2];
  const auto imm = static_cast<std::uint32_t>(insn.imm);
  Commit commit;
  commit.pc = pc_;
  std::uint32_t next = pc_ + 4;
  std::uint32_t result = 0;

  switch (insn.kind) {
    case Kind::AluReg: result = alu(insn.op, a, b); break;
    case Kind::AluImm: result = alu(insn.op, a, imm); break;
    case Kind::Upper: result = alu(insn.op, pc_, imm); break;
    case Kind::Load:
    case Kind::Store: {
      const std::uint32_t address = alu(insn.op, a, imm);
      const HaltReason fault = memory_.check(insn.op, address);
      if (fault != HaltReason::None) return stop(fault);
      if (insn.kind == Kind::Load) {
        result = memory_.load(insn.op, address);
      } else {
        memory_.store(insn.op, address, b);
        commit.store_address = address;
        commit.store_value = b;
      }
      break;
    }
    case Kind::Branch:
      if (branch_taken(insn.op, a, b)) next = pc_ + imm;
      break;
    case Kind::Jal:
      result = pc_ + 4;
      next = pc_ + imm;
      break;
    case Kind::Jalr:
      result = pc_ + 4;
      next = alu(insn.op, a, imm);
      break;
    case Kind::Halt:
      halt_ = insn.op == Op::Ecall ? HaltReason::Ecall : HaltReason::Ebreak;
      ++retired_;
      return commit;
    case Kind::Illegal: break;
  }

  if (next % 4 != 0) return stop(HaltReason::InstrAddressMisaligned);
  if (insn.writes_rd) {
    regs_[insn.rd] = result;
    commit.rd = insn.rd;
    commit.value = result;
  }
  pc_ = next;
  ++retired_;
  return commit;
}

}  // namespace specula
