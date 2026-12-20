#include <doctest.h>

#include <cstdint>
#include <string>

#include "specula/interpreter.hpp"

using namespace specula;

namespace {

Interpreter run(const std::string& source, std::uint64_t max_steps = 1000) {
  const AsmResult result = assemble(source);
  REQUIRE(result.errors.empty());
  Interpreter machine(result.program, max_steps);
  while (machine.step()) {
  }
  return machine;
}

void ends(const std::string& source, HaltReason reason, std::uint32_t pc, std::uint64_t retired) {
  CAPTURE(source);
  const Interpreter machine = run(source);
  CHECK(machine.halt_reason() == reason);
  CHECK(machine.pc() == pc);
  CHECK(machine.retired() == retired);
}

}  // namespace

TEST_CASE("every way a program ends") {
  ends("ecall", HaltReason::Ecall, 0, 1);
  ends("nop\nebreak\nnop", HaltReason::Ebreak, 4, 2);
  ends("nop", HaltReason::EndOfProgram, 4, 1);
  ends("", HaltReason::EndOfProgram, 0, 0);
  ends("li t0, 64\njr t0", HaltReason::FetchAccessFault, 64, 2);
  ends("nop\n.word 0", HaltReason::IllegalInstruction, 4, 1);
  ends("li t0, 2\njr t0", HaltReason::InstrAddressMisaligned, 4, 1);
  ends(".word 0x00000163", HaltReason::InstrAddressMisaligned, 0, 0);  // taken beq to pc+2
  ends("lw t0, 2(zero)", HaltReason::LoadAddressMisaligned, 0, 0);
  ends("sh t0, 1(zero)", HaltReason::StoreAddressMisaligned, 0, 0);
  ends("lw t0, 0(zero)", HaltReason::LoadAccessFault, 0, 0);
  ends("sw t0, 0(sp)", HaltReason::StoreAccessFault, 0, 0);
}

TEST_CASE("an untaken branch with a misaligned target is harmless") {
  ends(".word 0x00001163", HaltReason::EndOfProgram, 4, 1);  // bne zero, zero, pc+2
}

TEST_CASE("faults are precise") {
  const Interpreter machine = run("li t0, 2\njalr t1, 0(t0)");
  CHECK(machine.regs()[6] == 0);
}

TEST_CASE("registers, memory and jalr reading before writing") {
  const Interpreter machine = run(
      "addi x0, x0, 5\nli t0, 16\njalr t0, 0(t0)\nnop\nli t1, -2\nsb t1, -4(sp)\nlw t2, -4(sp)\n");
  CHECK(machine.regs()[0] == 0);
  CHECK(machine.regs()[2] == kInitialSp);
  CHECK(machine.regs()[5] == 12);
  CHECK(machine.regs()[7] == 0xFE);
}

TEST_CASE("commit records") {
  const AsmResult result = assemble("li t0, 7\nsw t0, -4(sp)\nbeq zero, zero, end\nend: ebreak");
  Interpreter machine(result.program);
  CHECK(machine.step() == Commit{0, std::uint8_t{5}, 7, std::nullopt, 0});
  CHECK(machine.step() == Commit{4, std::nullopt, 0, kInitialSp - 4, 7});
  CHECK(machine.step() == Commit{8, std::nullopt, 0, std::nullopt, 0});
  CHECK(machine.step() == Commit{12, std::nullopt, 0, std::nullopt, 0});
  CHECK_FALSE(machine.step().has_value());
}

TEST_CASE("the step limit is checked before the next fetch") {
  for (const std::uint64_t limit : {0u, 1u, 2u}) {
    const Interpreter machine = run("nop\nnop", limit);
    CHECK(machine.halt_reason() == HaltReason::CycleLimit);
    CHECK(machine.pc() == 4 * limit);
  }
  CHECK(run("nop\nnop", 3).halt_reason() == HaltReason::EndOfProgram);
}
