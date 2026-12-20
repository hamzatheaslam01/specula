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
