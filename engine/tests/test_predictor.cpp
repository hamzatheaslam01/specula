#include <doctest.h>

#include <string>

#include "specula/pipeline.hpp"
#include "specula/predictor.hpp"

using namespace specula;

TEST_CASE("static predictors keep no state") {
  BranchPredictor never(PredictorKind::NotTaken, 64), always(PredictorKind::Taken, 64);
  never.update(0, true);
  always.update(0, false);
  CHECK_FALSE(never.predict(0));
  CHECK(always.predict(0));
  CHECK_FALSE(never.state(0).has_value());
  CHECK_FALSE(always.state(0).has_value());
}

TEST_CASE("one bit follows the last outcome") {
  BranchPredictor predictor(PredictorKind::OneBit, 64);
  CHECK_FALSE(predictor.predict(0));
  predictor.update(0, true);
  CHECK(predictor.predict(0));
  predictor.update(0, false);
  CHECK_FALSE(predictor.predict(0));
}

TEST_CASE("two bit transitions and limits") {
  BranchPredictor predictor(PredictorKind::TwoBit, 64);
  CHECK(predictor.state(0) == 1);
  CHECK_FALSE(predictor.predict(0));
  for (const int expected : {2, 3, 3}) {
    predictor.update(0, true);
    CHECK(predictor.state(0) == expected);
    CHECK(predictor.predict(0));
  }
  for (const int expected : {2, 1, 0, 0}) {
    predictor.update(0, false);
    CHECK(predictor.state(0) == expected);
    CHECK(predictor.predict(0) == (expected >= 2));
  }
}

TEST_CASE("table sizes and shared entries") {
  BranchPredictor one(PredictorKind::OneBit, 1);
  one.update(0x40, true);
  CHECK(one.predict(0x1234));

  BranchPredictor many(PredictorKind::OneBit, 64);
  many.update(0x10, true);
  CHECK(many.predict(0x10 + 64 * 4));  // same entry
  CHECK_FALSE(many.predict(0x14));
}

TEST_CASE("IF reads the old state while EX updates the same branch") {
  // A two-instruction loop: the branch is in IF and EX at once.
  const AsmResult result = assemble("li t0, 3\nloop: addi t0, t0, -1\nbnez t0, loop\nebreak");
  REQUIRE(result.errors.empty());
  Pipeline pipeline(result.program, Config{true, PredictorKind::OneBit});
  bool seen = false;
  while (pipeline.tick()) {
    const CycleRecord& record = *pipeline.last_record();
    const Cell& fetch = record.cells[0];
    const Cell& execute = record.cells[2];
    if (seen || fetch.pc != 8 || execute.pc != 8 || execute.state != CellState::Instruction) continue;
    seen = true;
    // The first update sets the entry to 1, but this fetch was predicted from the old 0:
    // it goes on to pc + 4 and not back to the loop.
    pipeline.tick();
    CHECK(pipeline.last_record()->cells[1].pc == 8);
  }
}
