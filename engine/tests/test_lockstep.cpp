// The pipeline and the interpreter must complete the same instructions with the same effects.
#include <doctest.h>

#include <cstdint>
#include <vector>

#include "specula/interpreter.hpp"
#include "specula/pipeline.hpp"

using namespace specula;

namespace {

const char* const kPrograms[] = {
    "",
    "li t0, 1\nadd t1, t0, t0\nadd t2, t1, t0\nsub t3, t2, t1\necall",
    // a loop with loads, stores and a backward branch
    ".data\nv: .word 3, 1, 4, 1, 5\n.text\nla a0, v\nli t0, 5\nli a1, 0\n"
    "loop: lw t1, 0(a0)\nadd a1, a1, t1\nsw a1, 0(a0)\naddi a0, a0, 4\naddi t0, t0, -1\nbnez t0, loop\nebreak",
    // calls, returns, a jalr to the next instruction, and a stored return address
    "li a0, 2\ncall f\ncall f\nauipc t0, 0\njalr t1, 8(t0)\nebreak\n"
    "f: addi sp, sp, -4\nsw ra, 0(sp)\nadd a0, a0, a0\nlw ra, 0(sp)\naddi sp, sp, 4\nret",
    // load then use, load then store, and a branch on a loaded value
    "li t0, 9\nsw t0, -4(sp)\nlw t1, -4(sp)\naddi t2, t1, 1\nlw t3, -4(sp)\nsw t3, -8(sp)\n"
    "lw t4, -8(sp)\nbeq t4, t0, done\nsw zero, -4(sp)\ndone: nop",
    // wrong-path instructions must have no effect
    "li t0, 7\nsw t0, -4(sp)\nbeq zero, zero, over\nsw zero, -4(sp)\nli t0, 1\nover: j end\nli t0, 2\nend: ebreak",
    // every other ending; the store after each fault must not happen
    "li t0, 3\nlw t1, 2(zero)\nsw t0, -4(sp)",
    "li t0, 3\nsh t0, 1(zero)\nsw t0, -4(sp)",
    "li t0, 3\nlw t1, 0(zero)\nsw t0, -4(sp)",
    "li t0, 3\nsw t0, 0(sp)\nsw t0, -4(sp)",
    "li t0, 2\njalr t1, 0(t0)\nsw t0, -4(sp)",
    "li t0, 3\n.word 0x00000163\nsw t0, -4(sp)",  // taken branch to pc + 2
    "li t0, 3\n.word 0\nsw t0, -4(sp)",
    "li t0, 400\njr t0\nsw t0, -4(sp)",
    "nop\nnop",
};

void compare(const char* source, const Config& config) {
  CAPTURE(source);
  CAPTURE(config.forwarding);
  CAPTURE(static_cast<int>(config.predictor));
  const AsmResult result = assemble(source);
  REQUIRE(result.errors.empty());

  Interpreter reference(result.program);
  Pipeline pipeline(result.program, config);
  while (!pipeline.halted()) {
    pipeline.tick();
    if (pipeline.last_commit()) {
      const auto expected = reference.step();
      REQUIRE(expected.has_value());
      CHECK(*pipeline.last_commit() == *expected);
    }
    REQUIRE(pipeline.metrics().cycles < 10'000);
  }
  CHECK_FALSE(reference.step().has_value());

  CHECK(pipeline.halt_reason() == reference.halt_reason());
  CHECK(pipeline.halt_pc() == reference.pc());
  CHECK(pipeline.regs() == reference.regs());
  CHECK(pipeline.memory().bytes() == reference.memory().bytes());

  const Metrics& m = pipeline.metrics();
  const bool clean = pipeline.halt_reason() == HaltReason::Ecall || pipeline.halt_reason() == HaltReason::Ebreak;
  CHECK(m.retired == reference.retired());
  CHECK(m.cycles == m.retired + (clean ? 0u : 1u) + m.startup_cycles + m.data_stall_cycles + m.control_flush_cycles);
  CHECK(m.startup_cycles == 4);
  CHECK(m.control_flush_cycles == 2 * (m.mispredictions + m.jalr_redirects));
}

}  // namespace

TEST_CASE("pipeline and interpreter in lockstep") {
  for (const bool forwarding : {false, true}) {
    for (const PredictorKind predictor :
         {PredictorKind::NotTaken, PredictorKind::Taken, PredictorKind::OneBit, PredictorKind::TwoBit}) {
      for (const char* source : kPrograms) compare(source, Config{forwarding, predictor});
    }
  }
}
