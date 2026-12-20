#include <doctest.h>

#include <string>
#include <vector>

#include "specula/pipeline.hpp"

using namespace specula;

namespace {

std::vector<std::string> trace(const std::string& source, const Config& config = {}) {
  const AsmResult result = assemble(source);
  REQUIRE(result.errors.empty());
  Pipeline pipeline(result.program, config);
  std::vector<std::string> lines;
  while (!pipeline.halted()) {
    pipeline.tick();
    lines.push_back(format_trace(*pipeline.last_record()));
  }
  return lines;
}

}  // namespace

TEST_CASE("an instruction passes through the five stages") {
  const auto lines = trace("li t0, 1\nebreak");
  REQUIRE(lines.size() == 6);
  CHECK(lines[0] == "    1 0000      .         .         .         .");
  CHECK(lines[4] == "    5 0010      000c      0008      0004      0000");
  CHECK(lines[5] == "    6 0014x     0010x     000cx     0008x     0004h ; halt:ebreak");
}

namespace {

constexpr Config kForward{true, PredictorKind::NotTaken};

// The events of the whole run, one string per cycle that has any.
std::string events(const std::string& source) {
  std::string out;
  for (const std::string& line : trace(source, kForward)) {
    const auto at = line.find(" ; ");
    if (at != std::string::npos) out += line.substr(at + 3) + "|";
  }
  return out;
}

std::uint32_t reg_after(const std::string& source, int reg) {
  Pipeline pipeline(assemble(source).program, kForward);
  while (pipeline.tick()) {
  }
  return pipeline.regs()[static_cast<std::size_t>(reg)];
}

}  // namespace

TEST_CASE("both forwarding paths") {
  CHECK(events("li t0, 1\naddi t1, t0, 0\nebreak") == "fwd:rs1:EX/MEM|halt:ebreak|");
  CHECK(events("li t0, 1\nnop\nadd t1, zero, t0\nebreak") == "fwd:rs2:MEM/WB|halt:ebreak|");
}

TEST_CASE("EX/MEM wins over MEM/WB") {
  const std::string source = "li t0, 1\nli t0, 2\naddi t1, t0, 0\nebreak";
  CHECK(events(source) == "fwd:rs1:EX/MEM|halt:ebreak|");
  CHECK(reg_after(source, 6) == 2);
}

TEST_CASE("nothing is forwarded for x0") {
  CHECK(events("addi x0, x0, 5\nadd t1, x0, x0\nebreak") == "halt:ebreak|");
}

TEST_CASE("store data is forwarded") {
  const std::string source = "li t0, 5\nsw t0, -4(sp)\nlw t1, -4(sp)\nebreak";
  CHECK(events(source) == "fwd:rs2:EX/MEM|halt:ebreak|");
  CHECK(reg_after(source, 6) == 5);
}

TEST_CASE("a load followed by a store of that register stalls once") {
  CHECK(events("lw t0, -4(sp)\nsw t0, -8(sp)\nebreak") == "stall:load_use:t0|fwd:rs2:MEM/WB|halt:ebreak|");
}

TEST_CASE("unused register fields cause no stall") {
  // The immediate bits in the rs1 and rs2 positions both read as t0.
  CHECK(events("lw t0, -4(sp)\nlui t1, 0x528\nebreak") == "halt:ebreak|");
  CHECK(events("lw t0, -4(sp)\n.word 0x0052836f\n") .find("stall") == std::string::npos);
}
