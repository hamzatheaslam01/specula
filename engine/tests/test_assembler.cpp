#include <doctest.h>

#include <string>
#include <vector>

#include "specula/assembler.hpp"
#include "specula/isa.hpp"
#include "specula/types.hpp"

using namespace specula;

namespace {

using Lines = std::vector<std::string>;

Lines listing(const std::string& source) {
  const AsmResult result = assemble(source);
  REQUIRE(result.errors.empty());
  Lines out;
  for (std::size_t i = 0; i < result.program.words.size(); ++i) {
    out.push_back(disassemble(result.program.words[i], static_cast<std::uint32_t>(4 * i)));
  }
  return out;
}

std::string errors(const std::string& source) {
  std::string out;
  for (const AsmError& error : assemble(source).errors) {
    out += std::to_string(error.line) + ":" + error.code + " ";
  }
  return out;
}

}  // namespace

TEST_CASE("every pseudo-instruction") {
  struct Case { const char* written; const char* becomes; };
  for (const Case& c : {
           Case{"nop", "addi zero, zero, 0"}, Case{"mv t0, t1", "addi t0, t1, 0"},
           Case{"not t0, t1", "xori t0, t1, -1"}, Case{"neg t0, t1", "sub t0, zero, t1"},
           Case{"seqz t0, t1", "sltiu t0, t1, 1"}, Case{"snez t0, t1", "sltu t0, zero, t1"},
           Case{"sltz t0, t1", "slt t0, t1, zero"}, Case{"sgtz t0, t1", "slt t0, zero, t1"},
           Case{"beqz t0, L", "beq t0, zero, 0x0"}, Case{"bnez t0, L", "bne t0, zero, 0x0"},
           Case{"bltz t0, L", "blt t0, zero, 0x0"}, Case{"bgez t0, L", "bge t0, zero, 0x0"},
           Case{"blez t0, L", "bge zero, t0, 0x0"}, Case{"bgtz t0, L", "blt zero, t0, 0x0"},
           Case{"bgt t0, t1, L", "blt t1, t0, 0x0"}, Case{"ble t0, t1, L", "bge t1, t0, 0x0"},
           Case{"bgtu t0, t1, L", "bltu t1, t0, 0x0"}, Case{"bleu t0, t1, L", "bgeu t1, t0, 0x0"},
           Case{"j L", "jal zero, 0x0"}, Case{"jal L", "jal ra, 0x0"}, Case{"call L", "jal ra, 0x0"},
           Case{"jr t0", "jalr zero, 0(t0)"}, Case{"jalr t0", "jalr ra, 0(t0)"},
           Case{"ret", "jalr zero, 0(ra)"}}) {
    CAPTURE(c.written);
    CHECK(listing(std::string("L: ") + c.written) == Lines{c.becomes});
  }
}

TEST_CASE("li") {
  CHECK(listing("li t0, 2047") == Lines{"addi t0, zero, 2047"});
  CHECK(listing("li t0, -2048") == Lines{"addi t0, zero, -2048"});
  CHECK(listing("li t0, 2048") == Lines{"lui t0, 0x1", "addi t0, t0, -2048"});
  CHECK(listing("li t0, -2049") == Lines{"lui t0, 0xfffff", "addi t0, t0, 2047"});
  CHECK(listing("li t0, 0x12345FFF") == Lines{"lui t0, 0x12346", "addi t0, t0, -1"});
  CHECK(listing("li t0, 0x80000000") == Lines{"lui t0, 0x80000"});
  CHECK(listing("li t0, 0xFFFFFFFF") == Lines{"addi t0, zero, -1"});
}

TEST_CASE("data, strings and symbols") {
  const AsmResult result = assemble(
      ".data\ns: .asciz \"a#//\\n\"  # comment\n.align 2\nw: .word -1, s\n.half 0x1234\n.byte 'A'\n"
      ".text\nla t0, w\n.word w");
  REQUIRE(result.errors.empty());
  const std::vector<std::uint8_t> data{'a', '#', '/', '/', '\n', 0, 0, 0, 0xFF, 0xFF, 0xFF, 0xFF,
                                       0,   0,   0,   0x10, 0x34, 0x12, 'A'};
  CHECK(result.program.data == data);
  CHECK(result.program.symbols.at("w") == kDataBase + 8);
  CHECK(result.program.words.back() == kDataBase + 8);
  CHECK(result.program.lines == std::vector<int>{8, 8, 9});
}

TEST_CASE("CRLF, case and labels in both directions") {
  CHECK(listing("Start:\r\n  ADDI X1, FP, -0b11\r\n  J End\r\n  j Start\r\nEnd:\r\n") ==
        Lines{"addi ra, s0, -3", "jal zero, 0xc", "jal zero, 0x0"});
}

TEST_CASE("several errors at once, sorted by line") {
  CHECK(errors("j nowhere\nfoo\n.foo\nadd t0, t1\nadd t0,,t1\nadd q0, t1, t2\naddi t0, t0, 5000\n"
               "addi t0, t0, x\nL: nop\nL: nop\n.byte 1\n.data\n.byte 1\n.half 1\nnop") ==
        "1:E_UNDEFINED_LABEL 2:E_UNKNOWN_MNEMONIC 3:E_UNKNOWN_DIRECTIVE 4:E_OPERAND_COUNT "
        "5:E_SYNTAX 6:E_BAD_REGISTER 7:E_IMM_RANGE 8:E_BAD_IMMEDIATE 10:E_DUPLICATE_LABEL "
        "11:E_WRONG_SECTION 14:E_MISALIGNED_DATA 15:E_WRONG_SECTION ");
  CHECK(errors("lw q0, (sp\nlw t0, (sp\nlw t0, 5000(q1)\nbeq t0, t1, 8") ==
        "1:E_BAD_REGISTER 2:E_SYNTAX 3:E_IMM_RANGE 4:E_SYNTAX ");
}

TEST_CASE("size limits and branch range") {
  CHECK(errors(".data\n.space 65536\n.byte 1") == "3:E_TOO_LARGE ");
  std::string source = "L:\n";
  for (int i = 0; i < 1024; ++i) source += "nop\n";
  CHECK(errors(source + "beq x0, x0, L") == "");
  CHECK(errors(source + "nop\nbeq x0, x0, L") == "1027:E_BRANCH_RANGE ");
}
