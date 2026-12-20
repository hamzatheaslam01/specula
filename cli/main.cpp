#include <charconv>
#include <cstdio>
#include <optional>
#include <string>
#include <string_view>

#include "specula/assembler.hpp"
#include "specula/interpreter.hpp"
#include "specula/isa.hpp"
#include "specula/json.hpp"
#include "specula/pipeline.hpp"
#include "specula/types.hpp"

namespace {

using specula::JsonWriter;

int usage() {
  std::fputs(
      "usage: specula asm FILE\n"
      "       specula run FILE [--forwarding on|off] [--predictor not_taken|taken|one_bit|two_bit]\n"
      "                        [--entries N] [--max-cycles N] [--json | --trace | --sequential --json]\n",
      stderr);
  return 2;
}

std::optional<std::string> read_file(const char* path) {
  std::FILE* file = std::fopen(path, "rb");
  if (file == nullptr) return std::nullopt;
  std::string content;
  char buffer[4096];
  std::size_t count = 0;
  while ((count = std::fread(buffer, 1, sizeof buffer, file)) > 0) content.append(buffer, count);
  const bool failed = std::ferror(file) != 0;
  std::fclose(file);
  if (failed) return std::nullopt;
  return content;
}

void print(const JsonWriter& json) { std::printf("%s\n", json.str().c_str()); }

void print_errors(const std::vector<specula::AsmError>& errors) {
  JsonWriter json;
  json.begin_object();
  json.key("errors");
  json.begin_array();
  for (const auto& error : errors) {
    json.begin_object();
    json.key("line");
    json.integer(error.line);
    json.key("code");
    json.string(error.code);
    json.key("message");
    json.string(error.message);
    json.end_object();
  }
  json.end_array();
  json.end_object();
  print(json);
}

void print_listing(const specula::Program& program) {
  JsonWriter json;
  json.begin_object();
  json.key("listing");
  json.begin_array();
  for (std::size_t i = 0; i < program.words.size(); ++i) {
    const auto pc = static_cast<std::uint32_t>(4 * i);
    char word[9];
    std::snprintf(word, sizeof word, "%08x", program.words[i]);
    json.begin_object();
    json.key("pc");
    json.integer(pc);
    json.key("word");
    json.string(word);
    json.key("asm");
    json.string(specula::disassemble(program.words[i], pc));
    json.key("line");
    json.integer(program.lines[i]);
    json.end_object();
  }
  json.end_array();
  json.key("symbols");
  json.begin_object();
  for (const auto& [name, address] : program.symbols) {
    json.key(name);
    json.integer(address);
  }
  json.end_object();
  json.end_object();
  print(json);
}

struct Options {
  specula::Config config;
  bool json = false, trace = false, sequential = false;
};

std::optional<std::uint64_t> parse_count(std::string_view text) {
  std::uint64_t value = 0;
  const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
  if (text.empty() || error != std::errc{} || end != text.data() + text.size()) return std::nullopt;
  return value;
}

// Arguments after "run FILE". Empty when any of them is wrong.
std::optional<Options> parse_options(int argc, char** argv) {
  using specula::PredictorKind;
  Options options;
  for (int i = 3; i < argc; ++i) {
    const std::string_view name = argv[i];
    if (name == "--json") {
      options.json = true;
    } else if (name == "--trace") {
      options.trace = true;
    } else if (name == "--sequential") {
      options.sequential = true;
    } else {
      if (++i == argc) return std::nullopt;
      const std::string_view value = argv[i];
      if (name == "--forwarding" && (value == "on" || value == "off")) {
        options.config.forwarding = value == "on";
      } else if (name == "--predictor" && value == "not_taken") {
        options.config.predictor = PredictorKind::NotTaken;
      } else if (name == "--predictor" && value == "taken") {
        options.config.predictor = PredictorKind::Taken;
      } else if (name == "--predictor" && value == "one_bit") {
        options.config.predictor = PredictorKind::OneBit;
      } else if (name == "--predictor" && value == "two_bit") {
        options.config.predictor = PredictorKind::TwoBit;
      } else if (name == "--entries") {
        const auto count = parse_count(value);
        if (!count || *count < 1 || *count > 1024 || (*count & (*count - 1)) != 0) return std::nullopt;
        options.config.predictor_entries = static_cast<std::uint32_t>(*count);
      } else if (name == "--max-cycles") {
        const auto count = parse_count(value);
        if (!count) return std::nullopt;
        options.config.max_cycles = *count;
      } else {
        return std::nullopt;
      }
    }
  }
  if (options.trace && (options.json || options.sequential)) return std::nullopt;
  return options;
}

void write_state(JsonWriter& json, specula::HaltReason reason, std::uint32_t halt_pc,
                 const std::array<std::uint32_t, 32>& regs, const specula::DataMemory& memory) {
  json.key("halt_reason");
  json.string(specula::to_string(reason));
  json.key("halt_pc");
  json.integer(halt_pc);
  json.key("regs");
  json.begin_array();
  for (const std::uint32_t value : regs) json.integer(value);
  json.end_array();
  json.key("nonzero_data");
  json.begin_object();
  for (std::uint32_t address = specula::kDataBase; address < specula::kInitialSp; address += 4) {
    const std::uint32_t word = memory.load(specula::Op::Lw, address);
    if (word == 0) continue;
    char key[9], value[9];
    std::snprintf(key, sizeof key, "%08x", address);
    std::snprintf(value, sizeof value, "%08x", word);
    json.key(key);
    json.string(value);
  }
  json.end_object();
}

int run_sequential(const specula::Program& program, const Options& options) {
  specula::Interpreter machine(program, options.config.max_cycles);
  while (machine.step()) {
  }
  if (!options.json) {
    const auto reason = specula::to_string(machine.halt_reason());
    std::printf("halted: %.*s at 0x%x after %llu instructions\n", static_cast<int>(reason.size()),
                reason.data(), machine.pc(), static_cast<unsigned long long>(machine.retired()));
    return 0;
  }
  JsonWriter json;
  json.begin_object();
  write_state(json, machine.halt_reason(), machine.pc(), machine.regs(), machine.memory());
  json.key("retired");
  json.integer(static_cast<std::int64_t>(machine.retired()));
  json.end_object();
  print(json);
  return 0;
}

int run_pipeline(const specula::Program& program, const Options& options) {
  specula::Pipeline pipeline(program, options.config);
  while (!pipeline.halted()) {
    pipeline.tick();
    if (options.trace) std::printf("%s\n", specula::format_trace(*pipeline.last_record()).c_str());
  }
  if (options.trace) return 0;
  const specula::Metrics& metrics = pipeline.metrics();
  if (!options.json) {
    const auto reason = specula::to_string(pipeline.halt_reason());
    std::printf("halted: %.*s at 0x%x after %llu cycles, %llu instructions\n",
                static_cast<int>(reason.size()), reason.data(), pipeline.halt_pc(),
                static_cast<unsigned long long>(metrics.cycles),
                static_cast<unsigned long long>(metrics.retired));
    return 0;
  }
  JsonWriter json;
  json.begin_object();
  write_state(json, pipeline.halt_reason(), pipeline.halt_pc(), pipeline.regs(), pipeline.memory());
  json.key("metrics");
  specula::write_metrics(json, metrics);
  json.end_object();
  print(json);
  return 0;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) return usage();
  const std::string_view command = argv[1];
  if (command != "run" && (command != "asm" || argc != 3)) return usage();
  const auto options = parse_options(argc, argv);
  if (!options) return usage();

  const auto source = read_file(argv[2]);
  if (!source) {
    std::fprintf(stderr, "specula: cannot read %s\n", argv[2]);
    return 2;
  }
  const auto result = specula::assemble(*source);
  if (!result.errors.empty()) {
    print_errors(result.errors);
    return 1;
  }
  if (command == "asm") {
    print_listing(result.program);
    return 0;
  }
  if (options->sequential) return run_sequential(result.program, *options);
  return run_pipeline(result.program, *options);
}
