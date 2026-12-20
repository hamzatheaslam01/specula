#pragma once
#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "specula/assembler.hpp"
#include "specula/memory.hpp"
#include "specula/types.hpp"

namespace specula {

// A completed instruction, as compared in lockstep tests.
struct Commit {
  std::uint32_t pc = 0;
  std::optional<std::uint8_t> rd;
  std::uint32_t value = 0;
  std::optional<std::uint32_t> store_address;
  std::uint32_t store_value = 0;
  bool operator==(const Commit&) const = default;
};

// Runs one instruction at a time, with no pipeline. The reference for the pipeline.
class Interpreter {
 public:
  explicit Interpreter(const Program& program, std::uint64_t max_steps = 1'000'000);
  std::optional<Commit> step();  // empty once halted without completing an instruction
  HaltReason halt_reason() const { return halt_; }
  std::uint32_t pc() const { return pc_; }  // after halting: the address blamed for the halt
  std::uint64_t retired() const { return retired_; }
  const std::array<std::uint32_t, 32>& regs() const { return regs_; }
  const DataMemory& memory() const { return memory_; }

 private:
  std::optional<Commit> stop(HaltReason reason);

  std::vector<std::uint32_t> words_;
  DataMemory memory_;
  std::array<std::uint32_t, 32> regs_{};
  std::uint64_t max_steps_;
  std::uint64_t retired_ = 0;
  std::uint32_t pc_ = kTextBase;
  HaltReason halt_ = HaltReason::None;
};

}  // namespace specula
