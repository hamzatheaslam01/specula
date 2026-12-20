#include <cstdio>
#include <optional>
#include <string>
#include <string_view>

#include "specula/assembler.hpp"
#include "specula/isa.hpp"
#include "specula/json.hpp"

namespace {

using specula::JsonWriter;

int usage() {
  std::fputs("usage: specula asm FILE\n", stderr);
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

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3 || std::string_view(argv[1]) != "asm") return usage();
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
  print_listing(result.program);
  return 0;
}
