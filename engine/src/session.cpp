#include "specula/session.hpp"

#include <algorithm>
#include <charconv>
#include <deque>
#include <optional>
#include <string_view>

#include "specula/assembler.hpp"
#include "specula/json.hpp"
#include "specula/pipeline.hpp"

namespace specula {
namespace {

constexpr std::size_t kHistoryLimit = 512;

std::optional<std::uint64_t> parse_count(std::string_view text) {
  std::uint64_t value = 0;
  const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
  if (text.empty() || error != std::errc{} || end != text.data() + text.size()) return std::nullopt;
  return value;
}

void write_cell(JsonWriter& json, const Cell& cell) {
  json.begin_object();
  json.key("state");
  switch (cell.state) {
    case CellState::Startup: json.string("startup"); break;
    case CellState::Data: json.string("data"); break;
    case CellState::Control: json.string("control"); break;
    case CellState::Instruction:
      json.string("insn");
      json.key("pc");
      json.integer(cell.pc);
      json.key("seq");
      json.integer(static_cast<std::int64_t>(cell.seq));
      json.key("mark");
      json.string(cell.mark == Mark::Stalled   ? "stalled"
                  : cell.mark == Mark::Flushed ? "flushed"
                  : cell.mark == Mark::Halted  ? "halted"
                                               : "");
      break;
  }
  json.end_object();
}

void write_event(JsonWriter& json, const Event& event) {
  const auto number = [&json](std::string_view name, std::uint64_t value) {
    json.key(name);
    json.integer(static_cast<std::int64_t>(value));
  };
  const auto text = [&json](std::string_view name, std::string_view value) {
    json.key(name);
    json.string(value);
  };
  const auto optional = [&json](std::string_view name, std::optional<int> value) {
    json.key(name);
    if (value) {
      json.integer(*value);
    } else {
      json.null();
    }
  };

  json.begin_object();
  switch (event.type) {
    case Event::Type::Forward:
      text("type", "forward");
      text("operand", event.operand == 1 ? "rs1" : "rs2");
      number("reg", event.reg);
      text("from", event.from_ex_mem ? "EX/MEM" : "MEM/WB");
      number("seq", event.seq);
      number("producerSeq", event.producer_seq);
      number("value", event.value);
      break;
    case Event::Type::Branch:
      text("type", "branch");
      number("seq", event.seq);
      number("pc", event.pc);
      json.key("predicted");
      json.boolean(event.predicted);
      json.key("taken");
      json.boolean(event.taken);
      optional("stateBefore", event.state_before);
      optional("stateAfter", event.state_after);
      break;
    case Event::Type::Flush:
      text("type", "flush");
      text("reason", event.is_jalr ? "jalr" : "mispredict");
      number("seq", event.seq);
      number("target", event.target);
      break;
    case Event::Type::Stall:
      text("type", "stall");
      text("reason", event.load_use ? "load_use" : "raw");
      number("reg", event.reg);
      number("seq", event.seq);
      number("producerSeq", event.producer_seq);
      break;
    case Event::Type::Halt:
      text("type", "halt");
      text("reason", to_string(event.halt));
      number("pc", event.pc);
      break;
  }
  json.end_object();
}

void write_record(JsonWriter& json, const CycleRecord& record) {
  json.begin_object();
  json.key("cycle");
  json.integer(static_cast<std::int64_t>(record.cycle));
  json.key("cells");
  json.begin_array();
  for (const Cell& cell : record.cells) write_cell(json, cell);
  json.end_array();
  json.key("events");
  json.begin_array();
  for (const Event& event : record.events) write_event(json, event);
  json.end_array();
  json.end_object();
}

}  // namespace

struct Session::Impl {
  Config config;  // applied at the next load or reset
  Program program;
  bool loaded = false;
  std::unique_ptr<Pipeline> pipeline = std::make_unique<Pipeline>(Program{}, Config{});
  std::deque<CycleRecord> history;

  void restart() {
    pipeline = std::make_unique<Pipeline>(program, config);
    history.clear();
  }
};

Session::Session() : impl_(std::make_unique<Impl>()) {}
Session::~Session() = default;

std::string Session::set_option(const std::string& key, const std::string& value) {
  Config& config = impl_->config;
  if (key == "forwarding") {
    if (value != "on" && value != "off") return "forwarding must be on or off";
    config.forwarding = value == "on";
  } else if (key == "predictor") {
    if (value == "not_taken") {
      config.predictor = PredictorKind::NotTaken;
    } else if (value == "taken") {
      config.predictor = PredictorKind::Taken;
    } else if (value == "one_bit") {
      config.predictor = PredictorKind::OneBit;
    } else if (value == "two_bit") {
      config.predictor = PredictorKind::TwoBit;
    } else {
      return "predictor must be not_taken, taken, one_bit or two_bit";
    }
  } else if (key == "entries") {
    const auto count = parse_count(value);
    if (!count || *count < 1 || *count > 1024 || (*count & (*count - 1)) != 0) {
      return "entries must be a power of two from 1 to 1024";
    }
    config.predictor_entries = static_cast<std::uint32_t>(*count);
  } else if (key == "max_cycles") {
    const auto count = parse_count(value);
    if (!count) return "max_cycles must be a whole number";
    config.max_cycles = *count;
  } else {
    return "unknown option: " + key;
  }
  return "";
}

std::string Session::load(const std::string& source) {
  AsmResult result = assemble(source);
  JsonWriter json;
  json.begin_object();
  json.key("ok");
  json.boolean(result.errors.empty());
  if (result.errors.empty()) {
    impl_->program = std::move(result.program);
    impl_->loaded = true;
    impl_->restart();
    write_listing(json, impl_->program);
  } else {
    write_errors(json, result.errors);
  }
  json.end_object();
  return json.str();
}

void Session::reset() {
  if (impl_->loaded) impl_->restart();
}

std::string Session::step(std::uint32_t cycles) {
  for (std::uint32_t i = 0; impl_->loaded && i < cycles && !impl_->pipeline->halted(); ++i) {
    impl_->pipeline->tick();
    impl_->history.push_back(*impl_->pipeline->last_record());
    if (impl_->history.size() > kHistoryLimit) impl_->history.pop_front();
  }
  return snapshot();
}

std::string Session::snapshot() const {
  const Pipeline& pipeline = *impl_->pipeline;
  JsonWriter json;
  json.begin_object();
  json.key("cycle");
  json.integer(static_cast<std::int64_t>(pipeline.metrics().cycles));
  json.key("fetchPc");
  json.integer(pipeline.fetch_pc());
  json.key("halt");
  if (pipeline.halted()) {
    json.begin_object();
    json.key("reason");
    json.string(to_string(pipeline.halt_reason()));
    json.key("pc");
    json.integer(pipeline.halt_pc());
    json.end_object();
  } else {
    json.null();
  }
  json.key("regs");
  json.begin_array();
  for (const std::uint32_t value : pipeline.regs()) json.integer(value);
  json.end_array();
  json.key("metrics");
  write_metrics(json, pipeline.metrics());
  json.key("record");
  if (const CycleRecord* record = pipeline.last_record()) {
    write_record(json, *record);
  } else {
    json.null();
  }
  json.end_object();
  return json.str();
}

std::string Session::history(std::uint32_t last) const {
  const auto& records = impl_->history;
  const std::size_t count = std::min<std::size_t>(last, records.size());
  JsonWriter json;
  json.begin_array();
  for (std::size_t i = records.size() - count; i < records.size(); ++i) write_record(json, records[i]);
  json.end_array();
  return json.str();
}

std::string Session::read_memory(std::uint32_t address, std::uint32_t count) const {
  // Subtracting first cannot overflow: an address below the base wraps to a large offset.
  const std::uint32_t offset = address - kDataBase;
  if (offset >= kDataSize || count > kDataSize - offset) return "";
  const auto& bytes = impl_->pipeline->memory().bytes();
  std::string out;
  out.reserve(2 * std::size_t{count});
  for (std::uint32_t i = 0; i < count; ++i) {
    out += "0123456789abcdef"[bytes[offset + i] >> 4];
    out += "0123456789abcdef"[bytes[offset + i] & 0xF];
  }
  return out;
}

}  // namespace specula
