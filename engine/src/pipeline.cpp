#include "specula/pipeline.hpp"

#include <cstdio>

#include "specula/alu.hpp"

namespace specula {

void Pipeline::Slot::fail(HaltReason reason) {
  fault = reason;
  insn.reads_rs1 = insn.reads_rs2 = insn.writes_rd = false;
}

Pipeline::Pipeline(const Program& program, const Config& config)
    : words_(program.words), config_(config), memory_(program.data) {
  regs_[2] = kInitialSp;
  if (config_.max_cycles == 0) {
    halt_ = HaltReason::CycleLimit;
    halt_pc_ = pc_;
  }
}

Pipeline::Slot Pipeline::fetch(std::uint32_t& next_pc) const {
  Slot slot;
  slot.state = CellState::Instruction;
  slot.pc = pc_;
  slot.seq = next_seq_;
  next_pc = pc_ + 4;

  const std::uint32_t index = (pc_ - kTextBase) / 4;
  if (index >= words_.size()) {
    slot.fail(index == words_.size() ? HaltReason::EndOfProgram : HaltReason::FetchAccessFault);
    return slot;
  }
  slot.insn = decode(words_[index]);
  if (slot.insn.op == Op::Illegal) {
    slot.fail(HaltReason::IllegalInstruction);
    return slot;
  }
  if (slot.insn.kind == Kind::Jal) {
    const std::uint32_t target = pc_ + static_cast<std::uint32_t>(slot.insn.imm);
    if (target % 4 == 0) next_pc = target;  // otherwise EX reports the fault
  }
  return slot;
}

void Pipeline::write_back() {
  switch (wb_.state) {
    case CellState::Startup: ++metrics_.startup_cycles; return;
    case CellState::Data: ++metrics_.data_stall_cycles; return;
    case CellState::Control: ++metrics_.control_flush_cycles; return;
    case CellState::Instruction: break;
  }
  if (wb_.fault != HaltReason::None) {
    halt_ = wb_.fault;
    halt_pc_ = wb_.pc;
    return;
  }

  Commit commit;
  commit.pc = wb_.pc;
  if (wb_.insn.writes_rd) {
    regs_[wb_.insn.rd] = wb_.result;
    commit.rd = wb_.insn.rd;
    commit.value = wb_.result;
  }
  if (wb_.insn.kind == Kind::Store) {
    commit.store_address = wb_.address;
    commit.store_value = wb_.store_value;
  }
  commit_ = commit;
  ++metrics_.retired;
  if (wb_.insn.kind == Kind::Branch) {
    ++metrics_.branches;
    if (wb_.predicted != wb_.taken) ++metrics_.mispredictions;
  }
  if (wb_.insn.kind == Kind::Jalr) ++metrics_.jalr_redirects;
  if (wb_.insn.kind == Kind::Halt) {
    halt_ = wb_.insn.op == Op::Ecall ? HaltReason::Ecall : HaltReason::Ebreak;
    halt_pc_ = wb_.pc;
  }
}

void Pipeline::memory_access(Slot& slot) {
  if (!slot.live() || (slot.insn.kind != Kind::Load && slot.insn.kind != Kind::Store)) return;
  const HaltReason fault = memory_.check(slot.insn.op, slot.address);
  if (fault != HaltReason::None) {
    slot.fail(fault);
  } else if (slot.insn.kind == Kind::Load) {
    slot.result = memory_.load(slot.insn.op, slot.address);
  } else {
    memory_.store(slot.insn.op, slot.address, slot.store_value);
  }
}

void Pipeline::execute(Slot& slot, std::vector<Event>&) {
  if (!slot.live()) return;
  const auto imm = static_cast<std::uint32_t>(slot.insn.imm);
  switch (slot.insn.kind) {
    case Kind::AluReg: slot.result = alu(slot.insn.op, slot.a, slot.b); break;
    case Kind::AluImm: slot.result = alu(slot.insn.op, slot.a, imm); break;
    case Kind::Upper: slot.result = alu(slot.insn.op, slot.pc, imm); break;
    case Kind::Load:
    case Kind::Store:
      slot.address = alu(slot.insn.op, slot.a, imm);
      slot.store_value = slot.b;
      break;
    case Kind::Jal:
    case Kind::Jalr: slot.result = slot.pc + 4; break;
    case Kind::Branch:
    case Kind::Halt:
    case Kind::Illegal: break;
  }
}

bool Pipeline::tick() {
  if (halted()) return false;
  commit_.reset();
  CycleRecord record;
  record.cycle = ++metrics_.cycles;

  // IF is evaluated against the state at the start of the cycle.
  std::uint32_t next_pc = 0;
  const Slot fetched = fetch(next_pc);

  const auto cell = [](const Slot& s, Mark mark) {
    return Cell{s.state, s.pc, s.seq, s.state == CellState::Instruction ? mark : Mark::None};
  };
  record.cells = {cell(fetched, Mark::None), cell(id_, Mark::None), cell(ex_, Mark::None),
                  cell(mem_, Mark::None), cell(wb_, Mark::None)};

  write_back();
  if (halted()) {
    record.cells = {cell(fetched, Mark::Flushed), cell(id_, Mark::Flushed), cell(ex_, Mark::Flushed),
                    cell(mem_, Mark::Flushed), cell(wb_, Mark::Halted)};
    Event event{Event::Type::Halt};
    event.halt = halt_;
    event.pc = halt_pc_;
    record.events.push_back(event);
    record_ = std::move(record);
    return false;
  }

  memory_access(mem_);
  execute(ex_, record.events);

  Slot issued = id_;  // ID reads registers after WB has written them
  issued.a = regs_[issued.insn.rs1];
  issued.b = regs_[issued.insn.rs2];

  wb_ = mem_;
  mem_ = ex_;
  ex_ = issued;
  id_ = fetched;
  pc_ = next_pc;
  ++next_seq_;

  record_ = std::move(record);
  if (metrics_.cycles >= config_.max_cycles) {
    halt_ = HaltReason::CycleLimit;
    halt_pc_ = pc_;
  }
  return !halted();
}

std::string format_trace(const CycleRecord& record) {
  char buffer[32];
  std::snprintf(buffer, sizeof buffer, "%5llu ", static_cast<unsigned long long>(record.cycle));
  std::string line = buffer;
  for (std::size_t i = 0; i < record.cells.size(); ++i) {
    const Cell& cell = record.cells[i];
    std::string text;
    switch (cell.state) {
      case CellState::Startup: text = "."; break;
      case CellState::Data: text = "bD"; break;
      case CellState::Control: text = "bC"; break;
      case CellState::Instruction:
        std::snprintf(buffer, sizeof buffer, "%04x", cell.pc);
        text = buffer;
        if (cell.mark == Mark::Stalled) text += 's';
        if (cell.mark == Mark::Flushed) text += 'x';
        if (cell.mark == Mark::Halted) text += 'h';
        break;
    }
    if (i != 0) line += ' ';
    text.resize(9, ' ');
    line += text;
  }
  line.erase(line.find_last_not_of(' ') + 1);

  const char* separator = " ; ";
  for (const Event& event : record.events) {
    line += separator;
    separator = " ";
    const std::string operand = "rs" + std::to_string(event.operand);
    switch (event.type) {
      case Event::Type::Forward:
        line += "fwd:" + operand + (event.from_ex_mem ? ":EX/MEM" : ":MEM/WB");
        break;
      case Event::Type::Branch:
        line += std::string("branch:") + (event.taken ? "T" : "N") +
                (event.predicted == event.taken ? ":hit" : ":miss");
        break;
      case Event::Type::Flush: line += event.is_jalr ? "flush:jalr" : "flush:mispredict"; break;
      case Event::Type::Stall:
        line += std::string("stall:") + (event.load_use ? "load_use:" : "raw:");
        line += register_name(event.reg);
        break;
      case Event::Type::Halt:
        line += "halt:";
        line += to_string(event.halt);
        break;
    }
  }
  return line;
}

}  // namespace specula
