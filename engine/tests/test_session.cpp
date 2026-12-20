#include <doctest.h>

#include <string>

#include "specula/json.hpp"
#include "specula/session.hpp"

using namespace specula;

namespace {

bool contains(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }

std::size_t count(const std::string& text, const std::string& part) {
  std::size_t found = 0;
  for (auto at = text.find(part); at != std::string::npos; at = text.find(part, at + 1)) ++found;
  return found;
}

const char* const kRaw = "li t0, 1\nadd t1, t0, t0\nebreak";

}  // namespace

TEST_CASE("options apply only after reset") {
  Session session;
  CHECK(contains(session.load(kRaw), "\"ok\":true"));
  CHECK(session.set_option("forwarding", "off") == "");
  CHECK(contains(session.step(100), "\"cycles\":7,"));
  session.reset();
  CHECK(contains(session.step(100), "\"cycles\":9,"));
}

TEST_CASE("bad options are refused") {
  Session session;
  CHECK(session.set_option("forwarding", "yes") != "");
  CHECK(session.set_option("predictor", "three_bit") != "");
  CHECK(session.set_option("entries", "3") != "");
  CHECK(session.set_option("entries", "2048") != "");
  CHECK(session.set_option("max_cycles", "-1") != "");
  CHECK(session.set_option("speed", "1") != "");
  CHECK(session.set_option("entries", "1") == "");
}

TEST_CASE("nothing runs before a program is loaded") {
  Session session;
  const std::string empty = session.step(10);
  CHECK(contains(empty, "\"cycle\":0,"));
  CHECK(contains(empty, "\"halt\":null"));
  CHECK(contains(empty, "\"record\":null"));
  CHECK(session.history(10) == "[]");
}

TEST_CASE("step after halting changes nothing") {
  Session session;
  session.load("ebreak");
  const std::string halted = session.step(100);
  CHECK(contains(halted, "\"halt\":{\"reason\":\"ebreak\",\"pc\":0}"));
  CHECK(session.step(100) == halted);
  CHECK(count(session.history(100), "\"cycle\":") == 5);
}

TEST_CASE("a failed load keeps the previous program") {
  Session session;
  session.load(kRaw);
  session.step(3);
  const std::string before = session.snapshot();
  CHECK(contains(session.load("bogus"), "\"ok\":false,\"errors\":[{\"line\":1,\"code\":\"E_UNKNOWN_MNEMONIC\""));
  CHECK(session.snapshot() == before);
}

TEST_CASE("quotes, backslashes and control characters are escaped") {
  JsonWriter json;
  json.string("a\"b\\c\n");
  CHECK(json.str() == "\"a\\\"b\\\\c\\u000a\"");
  Session session;
  CHECK(contains(session.load(R"(add "\\", t0, t0)"), R"('\"\\\\\"' is not a register)"));
}

TEST_CASE("history keeps the last 512 cycles") {
  Session session;
  session.load("loop: j loop");
  session.step(1000);
  const std::string history = session.history(100000);
  CHECK(count(history, "\"cycle\":") == 512);
  CHECK(contains(history, "[{\"cycle\":489,"));
  CHECK(count(session.history(2), "\"cycle\":") == 2);
}

TEST_CASE("reading memory") {
  Session session;
  session.load(".data\n.byte 1, 2, 0xab\n.text\nebreak");
  CHECK(session.read_memory(0x10000000, 4) == "0102ab00");
  CHECK(session.read_memory(0x1000FFFF, 1) == "00");
  CHECK(session.read_memory(0x1000FFFF, 2) == "");
  CHECK(session.read_memory(0x0FFFFFFF, 1) == "");
  CHECK(session.read_memory(0x10000000, 0xFFFFFFFF) == "");
}
