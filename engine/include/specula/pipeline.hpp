#pragma once
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "specula/assembler.hpp"
#include "specula/interpreter.hpp"
#include "specula/isa.hpp"
#include "specula/memory.hpp"
#include "specula/predictor.hpp"
#include "specula/types.hpp"

namespace specula {

struct Metrics {
  std::uint64_t cycles = 0, retired = 0, startup_cycles = 0, data_stall_cycles = 0,
                control_flush_cycles = 0, branches = 0, mispredictions = 0, jalr_redirects = 0;
};
enum class CellState { Instruction, Startup, Data, Control };
enum class Mark { None, Stalled, Flushed, Halted };
struct Cell { CellState state; std::uint32_t pc; std::uint64_t seq; Mark mark; };
struct Event {  // only the fields listed for its type in PLAN.md section 6.3 are meaningful
  enum class Type { Forward, Branch, Flush, Stall, Halt } type;
  int operand = 0;  // 1 or 2
  std::uint8_t reg = 0;
  bool from_ex_mem = false, predicted = false, taken = false, is_jalr = false, load_use = false;
  std::uint64_t seq = 0, producer_seq = 0;
  std::uint32_t pc = 0, value = 0, target = 0;
  std::optional<int> state_before{}, state_after{};
  HaltReason halt = HaltReason::None;
};
struct CycleRecord { std::uint64_t cycle; std::array<Cell, 5> cells; std::vector<Event> events; };

// The five-stage pipeline of PLAN.md section 5.
class Pipeline {
 public:
  Pipeline(const Program& program, const Config& config);
  bool tick();  // false once halted
  bool halted() const { return halt_ != HaltReason::None; }
  HaltReason halt_reason() const { return halt_; }
  std::uint32_t halt_pc() const { return halt_pc_; }
  std::uint32_t fetch_pc() const { return pc_; }
  const std::array<std::uint32_t, 32>& regs() const { return regs_; }
  const DataMemory& memory() const { return memory_; }
  const Metrics& metrics() const { return metrics_; }
  const CycleRecord* last_record() const { return record_ ? &*record_ : nullptr; }
  const std::optional<Commit>& last_commit() const { return commit_; }  // completed in the last cycle

 private:
  // One pipeline register: an instruction, or a bubble with a cause.
  struct Slot {
    CellState state = CellState::Startup;
    std::uint32_t pc = 0;
    std::uint64_t seq = 0;
    Insn insn{};
    HaltReason fault = HaltReason::None;
    bool predicted = false, taken = false;
    std::uint32_t a = 0, b = 0;  // operand values
    std::uint32_t result = 0, address = 0, store_value = 0;

    bool live() const { return state == CellState::Instruction && fault == HaltReason::None; }
    bool writes(std::uint8_t reg) const { return live() && insn.writes_rd && insn.rd == reg; }
    void fail(HaltReason reason);  // a faulting slot loses its destination and sources
  };

  Slot fetch(std::uint32_t& next_pc) const;
  void write_back();
  void memory_access(Slot& slot);
  void forward(Slot& slot, std::vector<Event>& events) const;
  std::optional<std::uint32_t> execute(Slot& slot, std::vector<Event>& events);  // redirect target
  bool must_stall(std::vector<Event>& events) const;  // the data hazard check in ID

  std::vector<std::uint32_t> words_;
  Config config_;
  DataMemory memory_;
  BranchPredictor predictor_;
  std::array<std::uint32_t, 32> regs_{};
  Metrics metrics_;
  Slot id_, ex_, mem_, wb_;
  std::uint32_t pc_ = kTextBase;
  std::uint64_t next_seq_ = 0;
  HaltReason halt_ = HaltReason::None;
  std::uint32_t halt_pc_ = 0;
  std::optional<CycleRecord> record_;
  std::optional<Commit> commit_;
};

std::string format_trace(const CycleRecord& record);  // PLAN.md section 6.2

}  // namespace specula
