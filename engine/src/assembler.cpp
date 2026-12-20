#include "specula/assembler.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <utility>

#include "specula/types.hpp"

// Pass 1 splits lines, defines labels and sizes every statement. Pass 2 encodes.
// One error per line: the first one found wins.

namespace specula {
namespace {

using std::int64_t;
using std::size_t;
using std::string;
using std::string_view;
using std::uint32_t;

constexpr int64_t kWordMin = -2147483648LL, kWordMax = 4294967295LL;

enum class Format {
  Reg, Imm, Shift, Load, Store, Branch, Upper, Jal, Jalr, System,
  // pseudo-instructions
  Nop, Mv, Not, Neg, Seqz, Snez, Sltz, Sgtz, BranchZero, ZeroBranch, BranchSwap, J, Call, Jr, Ret, Li, La
};

struct Spec {
  string_view name;
  Format format;
  uint32_t funct3 = 0;
  uint32_t funct7 = 0;  // Upper: the opcode. System: the whole word.
};

constexpr Spec kSpecs[] = {
    {"add", Format::Reg, 0, 0},        {"sub", Format::Reg, 0, 0x20},     {"sll", Format::Reg, 1, 0},
    {"slt", Format::Reg, 2, 0},        {"sltu", Format::Reg, 3, 0},       {"xor", Format::Reg, 4, 0},
    {"srl", Format::Reg, 5, 0},        {"sra", Format::Reg, 5, 0x20},     {"or", Format::Reg, 6, 0},
    {"and", Format::Reg, 7, 0},        {"addi", Format::Imm, 0},          {"slti", Format::Imm, 2},
    {"sltiu", Format::Imm, 3},         {"xori", Format::Imm, 4},          {"ori", Format::Imm, 6},
    {"andi", Format::Imm, 7},          {"slli", Format::Shift, 1, 0},     {"srli", Format::Shift, 5, 0},
    {"srai", Format::Shift, 5, 0x20},  {"lb", Format::Load, 0},           {"lh", Format::Load, 1},
    {"lw", Format::Load, 2},           {"lbu", Format::Load, 4},          {"lhu", Format::Load, 5},
    {"sb", Format::Store, 0},          {"sh", Format::Store, 1},          {"sw", Format::Store, 2},
    {"beq", Format::Branch, 0},        {"bne", Format::Branch, 1},        {"blt", Format::Branch, 4},
    {"bge", Format::Branch, 5},        {"bltu", Format::Branch, 6},       {"bgeu", Format::Branch, 7},
    {"lui", Format::Upper, 0, 0x37},   {"auipc", Format::Upper, 0, 0x17}, {"jal", Format::Jal},
    {"jalr", Format::Jalr},            {"ecall", Format::System, 0, 0x00000073},
    {"ebreak", Format::System, 0, 0x00100073},
    {"nop", Format::Nop},              {"mv", Format::Mv},                {"not", Format::Not},
    {"neg", Format::Neg},              {"seqz", Format::Seqz},            {"snez", Format::Snez},
    {"sltz", Format::Sltz},            {"sgtz", Format::Sgtz},
    // BranchZero compares (s, x0); ZeroBranch (x0, s); BranchSwap (b, a).
    {"beqz", Format::BranchZero, 0},   {"bnez", Format::BranchZero, 1},   {"bltz", Format::BranchZero, 4},
    {"bgez", Format::BranchZero, 5},   {"blez", Format::ZeroBranch, 5},   {"bgtz", Format::ZeroBranch, 4},
    {"bgt", Format::BranchSwap, 4},    {"ble", Format::BranchSwap, 5},    {"bgtu", Format::BranchSwap, 6},
    {"bleu", Format::BranchSwap, 7},   {"j", Format::J},                  {"call", Format::Call},
    {"jr", Format::Jr},                {"ret", Format::Ret},              {"li", Format::Li},
    {"la", Format::La}};

// ---- text helpers

bool is_space(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\f' || c == '\v'; }
bool is_letter(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
bool is_label_start(char c) { return is_letter(c) || c == '_' || c == '.' || c == '$'; }
bool is_label_char(char c) { return is_label_start(c) || (c >= '0' && c <= '9'); }

string_view trim(string_view s) {
  while (!s.empty() && is_space(s.front())) s.remove_prefix(1);
  while (!s.empty() && is_space(s.back())) s.remove_suffix(1);
  return s;
}

string lower(string_view s) {
  string out(s);
  for (char& c : out) {
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  }
  return out;
}

bool is_label(string_view s) {
  return !s.empty() && is_label_start(s.front()) && std::all_of(s.begin(), s.end(), is_label_char);
}

// Calls visit(index) for each character outside quotes until it returns false.
template <class Visit>
void scan_unquoted(string_view s, Visit visit) {
  char quote = 0;
  for (size_t i = 0; i < s.size(); ++i) {
    const char c = s[i];
    if (quote != 0) {
      if (c == '\\') {
        ++i;
      } else if (c == quote) {
        quote = 0;
      }
    } else if (c == '"' || c == '\'') {
      quote = c;
    } else if (!visit(i)) {
      return;
    }
  }
}

string_view strip_comment(string_view line) {
  size_t end = line.size();
  scan_unquoted(line, [&](size_t i) {
    if (line[i] == '#' || line.substr(i, 2) == "//") {
      end = i;
      return false;
    }
    return true;
  });
  return line.substr(0, end);
}

std::vector<string_view> split_operands(string_view s) {
  std::vector<string_view> out;
  if (s.empty()) return out;
  size_t start = 0;
  scan_unquoted(s, [&](size_t i) {
    if (s[i] == ',') {
      out.push_back(trim(s.substr(start, i - start)));
      start = i + 1;
    }
    return true;
  });
  out.push_back(trim(s.substr(start)));
  return out;
}

std::optional<char> escape(char c) {
  switch (c) {
    case 'n': return '\n';
    case 't': return '\t';
    case 'r': return '\r';
    case '0': return '\0';
    case '\\': return '\\';
    case '\'': return '\'';
    case '"': return '"';
    default: return std::nullopt;
  }
}

// The body of 'x' or '\x'. A non-ASCII character is one UTF-8 sequence; its value is the code point.
std::optional<int64_t> parse_char(string_view body) {
  if (body.size() == 2 && body[0] == '\\') {
    const auto c = escape(body[1]);
    if (!c) return std::nullopt;
    return static_cast<int64_t>(*c);
  }
  if (body.empty() || body == "'" || body == "\\") return std::nullopt;
  const auto first = static_cast<unsigned char>(body[0]);
  const size_t length = first < 0x80 ? 1 : (first >> 5) == 6 ? 2 : (first >> 4) == 14 ? 3 : 4;
  if (body.size() != length) return std::nullopt;
  uint32_t value = length == 1 ? first : first & (0x7Fu >> length);
  for (size_t i = 1; i < length; ++i) value = (value << 6) | (static_cast<unsigned char>(body[i]) & 0x3Fu);
  return static_cast<int64_t>(value);
}

// Values too large for any immediate saturate, so they are reported as out of range.
std::optional<int64_t> parse_int(string_view s) {
  bool negative = false;
  if (!s.empty() && (s.front() == '+' || s.front() == '-')) {
    negative = s.front() == '-';
    s.remove_prefix(1);
  }
  if (s.size() >= 3 && s.front() == '\'' && s.back() == '\'') {
    if (negative) return std::nullopt;
    return parse_char(s.substr(1, s.size() - 2));
  }
  int64_t base = 10;
  if (s.size() > 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) base = 16;
  if (s.size() > 2 && s[0] == '0' && (s[1] == 'b' || s[1] == 'B')) base = 2;
  if (base != 10) s.remove_prefix(2);
  if (s.empty()) return std::nullopt;
  int64_t value = 0;
  for (const char c : s) {
    int digit = 99;
    if (c >= '0' && c <= '9') digit = c - '0';
    if (c >= 'a' && c <= 'f') digit = c - 'a' + 10;
    if (c >= 'A' && c <= 'F') digit = c - 'A' + 10;
    if (digit >= base) return std::nullopt;
    value = std::min<int64_t>(value * base + digit, int64_t{1} << 40);
  }
  return negative ? -value : value;
}

std::optional<string> parse_string(string_view s) {
  if (s.size() < 2 || s.front() != '"' || s.back() != '"') return std::nullopt;
  s = s.substr(1, s.size() - 2);
  string out;
  for (size_t i = 0; i < s.size(); ++i) {
    if (s[i] == '"') return std::nullopt;
    if (s[i] != '\\') {
      out += s[i];
      continue;
    }
    if (++i == s.size()) return std::nullopt;
    const auto c = escape(s[i]);
    if (!c) return std::nullopt;
    out += *c;
  }
  return out;
}

std::optional<uint32_t> parse_register(string_view s) {
  static constexpr std::array<string_view, 32> kAbi{
      "zero", "ra", "sp", "gp", "tp",  "t0",  "t1", "t2", "s0", "s1", "a0",
      "a1",   "a2", "a3", "a4", "a5",  "a6",  "a7", "s2", "s3", "s4", "s5",
      "s6",   "s7", "s8", "s9", "s10", "s11", "t3", "t4", "t5", "t6"};
  const string name = lower(s);
  if (name == "fp") return 8u;
  for (uint32_t i = 0; i < 32; ++i) {
    if (name == kAbi[i] || name == "x" + std::to_string(i)) return i;
  }
  return std::nullopt;
}

// ---- encoders

uint32_t r_type(uint32_t funct7, uint32_t rs2, uint32_t rs1, uint32_t funct3, uint32_t rd, uint32_t opcode) {
  return (funct7 << 25) | (rs2 << 20) | (rs1 << 15) | (funct3 << 12) | (rd << 7) | opcode;
}
uint32_t i_type(int64_t imm, uint32_t rs1, uint32_t funct3, uint32_t rd, uint32_t opcode) {
  return ((static_cast<uint32_t>(imm) & 0xFFFu) << 20) | (rs1 << 15) | (funct3 << 12) | (rd << 7) | opcode;
}
uint32_t s_type(int64_t imm, uint32_t rs2, uint32_t rs1, uint32_t funct3) {
  const auto v = static_cast<uint32_t>(imm);
  return r_type((v >> 5) & 0x7Fu, rs2, rs1, funct3, v & 0x1Fu, 0x23);
}
uint32_t b_type(int64_t offset, uint32_t rs2, uint32_t rs1, uint32_t funct3) {
  const auto v = static_cast<uint32_t>(offset);
  return (((v >> 12) & 1u) << 31) | (((v >> 5) & 0x3Fu) << 25) | (rs2 << 20) | (rs1 << 15) |
         (funct3 << 12) | (((v >> 1) & 0xFu) << 8) | (((v >> 11) & 1u) << 7) | 0x63u;
}
uint32_t u_type(uint32_t field20, uint32_t rd, uint32_t opcode) { return (field20 << 12) | (rd << 7) | opcode; }
uint32_t j_type(int64_t offset, uint32_t rd) {
  const auto v = static_cast<uint32_t>(offset);
  return (((v >> 20) & 1u) << 31) | (((v >> 1) & 0x3FFu) << 21) | (((v >> 11) & 1u) << 20) |
         (((v >> 12) & 0xFFu) << 12) | (rd << 7) | 0x6Fu;
}

// lui + addi: low is taken out first because addi sign-extends it.
uint32_t low12(uint32_t value) { return ((value & 0xFFFu) ^ 0x800u) - 0x800u; }
uint32_t high20(uint32_t value) { return ((value - low12(value)) >> 12) & 0xFFFFFu; }
bool fits12(uint32_t value) { return low12(value) == value; }

uint32_t two_register(Format format, uint32_t rd, uint32_t rs) {
  switch (format) {
    case Format::Mv: return i_type(0, rs, 0, rd, 0x13);
    case Format::Not: return i_type(-1, rs, 4, rd, 0x13);
    case Format::Neg: return r_type(0x20, rs, 0, 0, rd, 0x33);
    case Format::Seqz: return i_type(1, rs, 3, rd, 0x13);
    case Format::Snez: return r_type(0, rs, 0, 3, rd, 0x33);
    case Format::Sltz: return r_type(0, 0, rs, 2, rd, 0x33);
    default: return r_type(0, rs, 0, 2, rd, 0x33);  // sgtz
  }
}

// ---- assembler

struct Statement {
  int line = 0;
  string name;  // lower case
  std::vector<string_view> operands;
  bool in_text = true;
  uint32_t offset = 0;  // within its section
  uint32_t size = 0;
  const Spec* spec = nullptr;  // null for directives
};

class Assembler {
 public:
  AsmResult run(string_view source) {
    int line = 0;
    while (!source.empty()) {
      const size_t end = source.find('\n');
      first_pass(++line, source.substr(0, end));
      source.remove_prefix(end == string_view::npos ? source.size() : end + 1);
    }
    data_.assign(std::min(data_size_, kDataSize), 0);
    for (const Statement& s : statements_) {
      if (s.spec != nullptr) {
        encode(s);
      } else {
        directive(s);
      }
    }

    AsmResult result;
    for (auto& entry : errors_) result.errors.push_back(std::move(entry.second));
    if (result.errors.empty()) {
      result.program = Program{std::move(words_), std::move(lines_), std::move(data_), std::move(symbols_)};
    }
    return result;
  }

 private:
  // Returns false so callers can write `return fail(...)`.
  bool fail(int line, const char* code, string message) {
    errors_.try_emplace(line, AsmError{line, code, std::move(message)});
    return false;
  }

  void first_pass(int line, string_view text) {
    text = trim(strip_comment(text));
    // Labels: name, optional spaces, colon. Several may share a line.
    while (!text.empty() && is_label_start(text.front())) {
      size_t end = 1;
      while (end < text.size() && is_label_char(text[end])) ++end;
      size_t colon = end;
      while (colon < text.size() && is_space(text[colon])) ++colon;
      if (colon == text.size() || text[colon] != ':') break;
      const string label(text.substr(0, end));
      const uint32_t address = in_text_ ? kTextBase + text_size_ : kDataBase + data_size_;
      if (!symbols_.try_emplace(label, address).second) {
        fail(line, "E_DUPLICATE_LABEL", "label '" + label + "' is already defined");
      }
      text = trim(text.substr(colon + 1));
    }
    if (text.empty()) return;

    size_t end = 0;
    while (end < text.size() && !is_space(text[end])) ++end;
    Statement s;
    s.line = line;
    s.name = lower(text.substr(0, end));
    s.operands = split_operands(trim(text.substr(end)));
    s.in_text = in_text_;
    s.offset = in_text_ ? text_size_ : data_size_;

    if (std::any_of(s.operands.begin(), s.operands.end(), [](string_view o) { return o.empty(); })) {
      fail(line, "E_SYNTAX", "empty operand");
    } else if (s.name.front() == '.' ? size_directive(s) : size_instruction(s)) {
      (s.in_text ? text_size_ : data_size_) += s.size;
      statements_.push_back(std::move(s));
    }
    if (text_size_ > kTextSize || data_size_ > kDataSize) {
      fail(line, "E_TOO_LARGE", "section is larger than 64 KiB");
    }
  }

  bool expect(const Statement& s, size_t count) {
    if (s.operands.size() == count) return true;
    return fail(s.line, "E_OPERAND_COUNT", "'" + s.name + "' takes " + std::to_string(count) + " operand(s)");
  }

  // Returns true when the directive has bytes or words to place.
  bool size_directive(Statement& s) {
    const string& name = s.name;
    if (name == ".text" || name == ".data") {
      if (expect(s, 0)) in_text_ = name == ".text";
      return false;
    }
    if (name == ".globl" || name == ".global") {
      if (s.operands.empty()) fail(s.line, "E_OPERAND_COUNT", "'" + name + "' needs a name");
      return false;
    }
    const uint32_t width = name == ".word" ? 4 : name == ".half" ? 2 : name == ".byte" ? 1 : 0;
    const bool is_string = name == ".asciz" || name == ".string";
    const bool is_fill = name == ".space" || name == ".zero";
    if (width == 0 && !is_string && !is_fill && name != ".align") {
      return fail(s.line, "E_UNKNOWN_DIRECTIVE", "unknown directive '" + name + "'");
    }
    if (s.in_text && name != ".word") {
      return fail(s.line, "E_WRONG_SECTION", "'" + name + "' is only allowed in .data");
    }
    if (width != 0) {
      if (s.operands.empty()) return fail(s.line, "E_OPERAND_COUNT", "'" + name + "' needs a value");
      if (s.offset % width != 0) return fail(s.line, "E_MISALIGNED_DATA", "'" + name + "' is not aligned");
      s.size = width * static_cast<uint32_t>(std::min<size_t>(s.operands.size(), kDataSize));
      return true;
    }
    if (!expect(s, 1)) return false;
    if (is_string) {
      const auto value = parse_string(s.operands[0]);
      if (!value) return fail(s.line, "E_SYNTAX", "malformed string");
      s.size = static_cast<uint32_t>(std::min<size_t>(value->size(), kDataSize)) + 1;
      return true;
    }
    const auto value = parse_int(s.operands[0]);
    if (!value) return fail(s.line, "E_BAD_IMMEDIATE", "not an integer");
    const int64_t limit = is_fill ? int64_t{kDataSize} : 12;
    if (*value < 0 || *value > limit) return fail(s.line, "E_IMM_RANGE", "value is out of range");
    if (is_fill) {
      s.size = static_cast<uint32_t>(*value);
    } else {
      const uint32_t step = 1u << *value;
      s.size = (step - s.offset % step) % step;
    }
    return true;
  }

  // A known instruction keeps its space even if pass 2 rejects its operands.
  bool size_instruction(Statement& s) {
    const auto spec = std::find_if(std::begin(kSpecs), std::end(kSpecs),
                                   [&](const Spec& candidate) { return candidate.name == s.name; });
    if (spec == std::end(kSpecs)) {
      return fail(s.line, "E_UNKNOWN_MNEMONIC", "unknown instruction '" + s.name + "'");
    }
    if (!s.in_text) return fail(s.line, "E_WRONG_SECTION", "instructions are only allowed in .text");
    s.spec = spec;
    s.size = spec->format == Format::La ? 8 : 4;
    if (spec->format == Format::Li) {
      // The size of li depends on its value, so the value is checked here.
      if (!expect(s, 2)) return false;
      const auto value = parse_int(s.operands[1]);
      if (!value) return fail(s.line, "E_BAD_IMMEDIATE", "not an integer");
      if (*value < kWordMin || *value > kWordMax) return fail(s.line, "E_IMM_RANGE", "value does not fit 32 bits");
      const auto bits = static_cast<uint32_t>(*value);
      s.size = fits12(bits) || low12(bits) == 0 ? 4 : 8;
    }
    return true;
  }

  // ---- pass 2

  std::optional<uint32_t> reg(const Statement& s, string_view operand) {
    const auto value = parse_register(operand);
    if (!value) fail(s.line, "E_BAD_REGISTER", "'" + string(operand) + "' is not a register");
    return value;
  }

  std::optional<int64_t> imm(const Statement& s, string_view operand, int64_t low, int64_t high) {
    const auto value = parse_int(operand);
    if (!value) {
      fail(s.line, "E_BAD_IMMEDIATE", "'" + string(operand) + "' is not an integer");
      return std::nullopt;
    }
    if (*value < low || *value > high) {
      fail(s.line, "E_IMM_RANGE", "value must be " + std::to_string(low) + " to " + std::to_string(high));
      return std::nullopt;
    }
    return value;
  }

  struct Address { uint32_t base; int64_t offset; };

  // offset(register) or (register)
  std::optional<Address> memory(const Statement& s, string_view operand) {
    const size_t open = operand.find('(');
    const bool shaped = open != string_view::npos && operand.find('(', open + 1) == string_view::npos &&
                        operand.find(')') == operand.size() - 1;
    if (!shaped) {
      fail(s.line, "E_SYNTAX", "expected offset(register)");
      return std::nullopt;
    }
    const string_view prefix = trim(operand.substr(0, open));
    int64_t offset = 0;
    if (!prefix.empty()) {
      const auto value = imm(s, prefix, -2048, 2047);
      if (!value) return std::nullopt;
      offset = *value;
    }
    const auto base = reg(s, trim(operand.substr(open + 1, operand.size() - open - 2)));
    if (!base) return std::nullopt;
    return Address{*base, offset};
  }

  std::optional<uint32_t> label(const Statement& s, string_view operand) {
    if (!is_label(operand)) {
      fail(s.line, "E_SYNTAX", "expected a label");
      return std::nullopt;
    }
    const auto found = symbols_.find(string(operand));
    if (found == symbols_.end()) {
      fail(s.line, "E_UNDEFINED_LABEL", "undefined label '" + string(operand) + "'");
      return std::nullopt;
    }
    return found->second;
  }

  // The distance from the instruction to a label, limited to [-limit, limit).
  std::optional<int64_t> offset_to(const Statement& s, string_view operand, int64_t limit) {
    const auto target = label(s, operand);
    if (!target) return std::nullopt;
    const int64_t offset = int64_t{*target} - int64_t{kTextBase + s.offset};
    if (offset < -limit || offset >= limit || offset % 4 != 0) {
      fail(s.line, "E_BRANCH_RANGE", "label '" + string(operand) + "' cannot be reached");
      return std::nullopt;
    }
    return offset;
  }

  void emit(int line, uint32_t word) {
    words_.push_back(word);
    lines_.push_back(line);
  }

  void put(uint32_t offset, uint32_t value, uint32_t width) {
    for (uint32_t i = 0; i < width; ++i) {
      if (offset + i < data_.size()) data_[offset + i] = static_cast<std::uint8_t>(value >> (8 * i));
    }
  }

  void directive(const Statement& s) {
    const uint32_t width = s.name == ".word" ? 4 : s.name == ".half" ? 2 : s.name == ".byte" ? 1 : 0;
    if (width == 0) {
      if (s.name == ".asciz" || s.name == ".string") {
        const string value = *parse_string(s.operands[0]);
        for (size_t i = 0; i < value.size(); ++i) {
          put(s.offset + static_cast<uint32_t>(i), static_cast<unsigned char>(value[i]), 1);
        }
      }
      return;  // .space, .zero and .align leave zeros
    }
    uint32_t offset = s.offset;
    for (const string_view operand : s.operands) {
      std::optional<uint32_t> value;
      if (width == 4 && !parse_int(operand) && is_label(operand)) {
        value = label(s, operand);
      } else {
        const int64_t low = width == 4 ? kWordMin : width == 2 ? -32768 : -128;
        const int64_t high = width == 4 ? kWordMax : width == 2 ? 65535 : 255;
        if (const auto number = imm(s, operand, low, high)) value = static_cast<uint32_t>(*number);
      }
      if (!value) return;
      if (s.in_text) {
        emit(s.line, *value);
      } else {
        put(offset, *value, width);
      }
      offset += width;
    }
  }

  void encode(const Statement& s) {
    const Spec& spec = *s.spec;
    const auto& ops = s.operands;
    const int line = s.line;
    switch (spec.format) {
      case Format::Reg: {
        if (!expect(s, 3)) return;
        const auto rd = reg(s, ops[0]);
        if (!rd) return;
        const auto rs1 = reg(s, ops[1]);
        if (!rs1) return;
        const auto rs2 = reg(s, ops[2]);
        if (rs2) emit(line, r_type(spec.funct7, *rs2, *rs1, spec.funct3, *rd, 0x33));
        return;
      }
      case Format::Imm:
      case Format::Shift: {
        if (!expect(s, 3)) return;
        const auto rd = reg(s, ops[0]);
        if (!rd) return;
        const auto rs1 = reg(s, ops[1]);
        if (!rs1) return;
        const bool shift = spec.format == Format::Shift;
        const auto value = imm(s, ops[2], shift ? 0 : -2048, shift ? 31 : 2047);
        if (!value) return;
        const int64_t field = shift ? *value | (int64_t{spec.funct7} << 5) : *value;
        emit(line, i_type(field, *rs1, spec.funct3, *rd, 0x13));
        return;
      }
      case Format::Load:
      case Format::Store: {
        if (!expect(s, 2)) return;
        const auto value = reg(s, ops[0]);  // rd for loads, rs2 for stores
        if (!value) return;
        const auto address = memory(s, ops[1]);
        if (!address) return;
        emit(line, spec.format == Format::Load
                       ? i_type(address->offset, address->base, spec.funct3, *value, 0x03)
                       : s_type(address->offset, *value, address->base, spec.funct3));
        return;
      }
      case Format::Branch:
      case Format::BranchSwap: {
        if (!expect(s, 3)) return;
        const auto first = reg(s, ops[0]);
        if (!first) return;
        const auto second = reg(s, ops[1]);
        if (!second) return;
        const auto offset = offset_to(s, ops[2], 4096);
        if (!offset) return;
        const bool swap = spec.format == Format::BranchSwap;
        emit(line, b_type(*offset, swap ? *first : *second, swap ? *second : *first, spec.funct3));
        return;
      }
      case Format::BranchZero:
      case Format::ZeroBranch: {
        if (!expect(s, 2)) return;
        const auto source = reg(s, ops[0]);
        if (!source) return;
        const auto offset = offset_to(s, ops[1], 4096);
        if (!offset) return;
        const bool zero_first = spec.format == Format::ZeroBranch;
        emit(line, b_type(*offset, zero_first ? *source : 0, zero_first ? 0 : *source, spec.funct3));
        return;
      }
      case Format::Upper: {
        if (!expect(s, 2)) return;
        const auto rd = reg(s, ops[0]);
        if (!rd) return;
        const auto value = imm(s, ops[1], 0, 0xFFFFF);
        if (value) emit(line, u_type(static_cast<uint32_t>(*value), *rd, spec.funct7));
        return;
      }
      case Format::Jal:
      case Format::J:
      case Format::Call: {
        uint32_t rd = spec.format == Format::J ? 0 : 1;
        if (spec.format == Format::Jal && ops.size() == 2) {
          const auto explicit_rd = reg(s, ops[0]);
          if (!explicit_rd) return;
          rd = *explicit_rd;
        } else if (!expect(s, 1)) {
          return;
        }
        const auto offset = offset_to(s, ops.back(), 1 << 20);
        if (offset) emit(line, j_type(*offset, rd));
        return;
      }
      case Format::Jalr: {
        if (ops.size() == 2) {
          const auto rd = reg(s, ops[0]);
          if (!rd) return;
          const auto address = memory(s, ops[1]);
          if (address) emit(line, i_type(address->offset, address->base, 0, *rd, 0x67));
          return;
        }
        if (!expect(s, 1)) return;
        const auto rs1 = reg(s, ops[0]);
        if (rs1) emit(line, i_type(0, *rs1, 0, 1, 0x67));
        return;
      }
      case Format::Jr: {
        if (!expect(s, 1)) return;
        const auto rs1 = reg(s, ops[0]);
        if (rs1) emit(line, i_type(0, *rs1, 0, 0, 0x67));
        return;
      }
      case Format::Ret:
        if (expect(s, 0)) emit(line, i_type(0, 1, 0, 0, 0x67));
        return;
      case Format::Nop:
        if (expect(s, 0)) emit(line, i_type(0, 0, 0, 0, 0x13));
        return;
      case Format::System:
        if (expect(s, 0)) emit(line, spec.funct7);
        return;
      case Format::Mv: case Format::Not: case Format::Neg: case Format::Seqz:
      case Format::Snez: case Format::Sltz: case Format::Sgtz: {
        if (!expect(s, 2)) return;
        const auto rd = reg(s, ops[0]);
        if (!rd) return;
        const auto rs = reg(s, ops[1]);
        if (rs) emit(line, two_register(spec.format, *rd, *rs));
        return;
      }
      case Format::Li: {
        const auto rd = reg(s, ops[0]);
        if (!rd) return;
        const auto value = static_cast<uint32_t>(*parse_int(ops[1]));
        if (fits12(value)) {
          emit(line, i_type(value, 0, 0, *rd, 0x13));
          return;
        }
        emit(line, u_type(high20(value), *rd, 0x37));
        if (low12(value) != 0) emit(line, i_type(low12(value), *rd, 0, *rd, 0x13));
        return;
      }
      case Format::La: {
        if (!expect(s, 2)) return;
        const auto rd = reg(s, ops[0]);
        if (!rd) return;
        const auto address = label(s, ops[1]);
        if (!address) return;
        emit(line, u_type(high20(*address), *rd, 0x37));
        emit(line, i_type(low12(*address), *rd, 0, *rd, 0x13));
        return;
      }
    }
  }

  bool in_text_ = true;
  uint32_t text_size_ = 0, data_size_ = 0;
  std::vector<Statement> statements_;
  std::map<int, AsmError> errors_;
  std::map<string, uint32_t> symbols_;
  std::vector<uint32_t> words_;
  std::vector<int> lines_;
  std::vector<std::uint8_t> data_;
};

}  // namespace

AsmResult assemble(std::string_view source) { return Assembler().run(source); }

}  // namespace specula
