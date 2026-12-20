#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace specula {

struct AsmError { int line; std::string code; std::string message; };
struct Program {
  std::vector<std::uint32_t> words;
  std::vector<int> lines;  // source line of each word
  std::vector<std::uint8_t> data;
  std::map<std::string, std::uint32_t> symbols;
};
struct AsmResult { Program program; std::vector<AsmError> errors; };
AsmResult assemble(std::string_view source);  // program is empty when there are errors

}  // namespace specula
