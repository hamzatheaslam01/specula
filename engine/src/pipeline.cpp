#include "specula/pipeline.hpp"

#include <cstdio>

#include "specula/alu.hpp"

namespace specula {

void Pipeline::Slot::fail(HaltReason reason) {
  fault = reason;
  insn.reads_rs1 = insn.reads_rs2 = insn.writes_rd = false;
}

Pipeline::Pipeline(const Program& program, const Config& config)
    : words_(program.words),
      config_(config),
      memory_(program.data),
      predictor_(config.predictor, config.predictor_entries) {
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
  if (slot.insn.kind == Kind::Branch) slot.predicted = predictor_.predict(pc_);
  if (slot.insn.kind == Kind::Jal || slot.predicted) {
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

// Replaces operands of the instruction in EX with newer values from EX/MEM or MEM/WB.
void Pipeline::forward(Slot& slot, std::vector<Event>& events) const {
  const auto operand = [&](int number, std::uint8_t reg, std::uint32_t& value) {
    // EX/MEM first: when both match, it holds the newer value. A load has no value there yet.
    const bool from_ex_mem = mem_.writes(reg) && mem_.insn.kind != Kind::Load;
    if (!from_ex_mem && !wb_.writes(reg)) return;
    const Slot& producer = from_ex_mem ? mem_ : wb_;
    value = producer.result;
    Event event{Event::Type::Forward};
    event.operand = number;
    event.reg = reg;
    event.from_ex_mem = from_ex_mem;
    event.seq = slot.seq;
    event.producer_seq = producer.seq;
    event.value = value;
    events.push_back(event);
  };
  if (slot.insn.reads_rs1) operand(1, slot.insn.rs1, slot.a);
  if (slot.insn.reads_rs2) operand(2, slot.insn.rs2, slot.b);
}

std::optional<std::uint32_t> Pipeline::execute(Slot& slot, std::vector<Event>& events) {
  if (!slot.live()) return std::nullopt;
  if (config_.forwarding) forward(slot, events);
  const auto imm = static_cast<std::uint32_t>(slot.insn.imm);
  const auto flush = [&](std::uint32_t target) {
    Event event{Event::Type::Flush};
    event.is_jalr = slot.insn.kind == Kind::Jalr;
    event.seq = slot.seq;
    event.target = target;
    events.push_back(event);
    return std::optional<std::uint32_t>(target);
  };

  switch (slot.insn.kind) {
    case Kind::AluReg: slot.result = alu(slot.insn.op, slot.a, slot.b); break;
    case Kind::AluImm: slot.result = alu(slot.insn.op, slot.a, imm); break;
    case Kind::Upper: slot.result = alu(slot.insn.op, slot.pc, imm); break;
    case Kind::Load:
    case Kind::Store:
      slot.address = alu(slot.insn.op, slot.a, imm);
      slot.store_value = slot.b;
      break;
    case Kind::Branch: {
      slot.taken = branch_taken(slot.insn.op, slot.a, slot.b);
      const std::uint32_t target = slot.pc + imm;
      if (slot.taken && target % 4 != 0) {
        slot.fail(HaltReason::InstrAddressMisaligned);
        break;
      }
      Event event{Event::Type::Branch};
      event.state_before = predictor_.state(slot.pc);
      predictor_.update(slot.pc, slot.taken);
      event.state_after = predictor_.state(slot.pc);
      event.seq = slot.seq;
      event.pc = slot.pc;
      event.predicted = slot.predicted;
      event.taken = slot.taken;
      events.push_back(event);
      if (slot.predicted != slot.taken) return flush(slot.taken ? target : slot.pc + 4);
      break;
    }
    case Kind::Jal:
      slot.result = slot.pc + 4;
      if ((slot.pc + imm) % 4 != 0) slot.fail(HaltReason::InstrAddressMisaligned);
      break;
    case Kind::Jalr: {
      slot.result = slot.pc + 4;
      const std::uint32_t target = alu(slot.insn.op, slot.a, imm);
      if (target % 4 != 0) {
        slot.fail(HaltReason::InstrAddressMisaligned);
        break;
      }
      return flush(target);
    }
    case Kind::Halt:
    case Kind::Illegal: break;
  }
  return std::nullopt;
}

bool Pipeline::must_stall(std::vector<Event>& events) const {
  if (!id_.live()) return false;
  // By now ex_ and mem_ have been evaluated, so a faulting slot has no destination.
  const auto producer = [this](std::uint8_t reg) -> const Slot* {
    // With forwarding, only a load that is still in EX cannot supply its value in time.
    if (config_.forwarding) return ex_.writes(reg) && ex_.insn.kind == Kind::Load ? &ex_ : nullptr;
    if (ex_.writes(reg)) return &ex_;
    if (mem_.writes(reg)) return &mem_;
    return nullptr;
  };
  const Slot* source = nullptr;
  std::uint8_t reg = 0;
  if (id_.insn.reads_rs1) source = producer(reg = id_.insn.rs1);
  if (source == nullptr && id_.insn.reads_rs2) source = producer(reg = id_.insn.rs2);
  if (source == nullptr) return false;

  Event event{Event::Type::Stall};
  event.reg = reg;
  event.load_use = config_.forwarding;
  event.seq = id_.seq;
  event.producer_seq = source->seq;
  events.push_back(event);
  return true;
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
  const std::optional<std::uint32_t> redirect = execute(ex_, record.events);
  const bool stall = !redirect && must_stall(record.events);

  Slot issued = id_;  // ID reads registers after WB has written them
  issued.a = regs_[issued.insn.rs1];
  issued.b = regs_[issued.insn.rs2];

  const auto mark_front = [&record](Mark mark) {
    for (std::size_t i = 0; i < 2; ++i) {
      if (record.cells[i].state == CellState::Instruction) record.cells[i].mark = mark;
    }
  };
  wb_ = mem_;
  mem_ = ex_;
  if (redirect) {
    mark_front(Mark::Flushed);
    ex_ = id_ = Slot{CellState::Control};
    pc_ = *redirect;
    ++next_seq_;
  } else if (stall) {
    mark_front(Mark::Stalled);
    ex_ = Slot{CellState::Data};
  } else {
    ex_ = issued;
    id_ = fetched;
    pc_ = next_pc;
    ++next_seq_;
  }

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
