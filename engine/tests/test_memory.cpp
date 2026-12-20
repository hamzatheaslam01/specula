#include <doctest.h>

#include <cstdint>

#include "specula/memory.hpp"

using namespace specula;

TEST_CASE("initial data and little-endian order") {
  DataMemory memory({0x11, 0x22, 0x33, 0x44});
  CHECK(memory.bytes().size() == kDataSize);
  CHECK(memory.load(Op::Lw, kDataBase) == 0x44332211);
  CHECK(memory.load(Op::Lhu, kDataBase + 2) == 0x4433);
  CHECK(memory.load(Op::Lbu, kDataBase + 1) == 0x22);
  CHECK(memory.load(Op::Lw, kDataBase + 4) == 0);
  memory.store(Op::Sw, kDataBase + 8, 0xA1B2C3D4);
  CHECK(memory.bytes()[8] == 0xD4);
  CHECK(memory.bytes()[11] == 0xA1);
}

TEST_CASE("sign and zero extension") {
  const DataMemory memory({0x80, 0xFF, 0x7F, 0x00});
  CHECK(memory.load(Op::Lb, kDataBase) == 0xFFFFFF80);
  CHECK(memory.load(Op::Lbu, kDataBase) == 0x80);
  CHECK(memory.load(Op::Lh, kDataBase) == 0xFFFFFF80);
  CHECK(memory.load(Op::Lhu, kDataBase) == 0xFF80);
  CHECK(memory.load(Op::Lb, kDataBase + 2) == 0x7F);
  CHECK(memory.load(Op::Lh, kDataBase + 2) == 0x7F);
}

TEST_CASE("narrow stores keep their neighbors") {
  DataMemory memory({0x11, 0x22, 0x33, 0x44});
  memory.store(Op::Sb, kDataBase + 1, 0xFFFFFFAA);
  CHECK(memory.load(Op::Lw, kDataBase) == 0x4433AA11);
  memory.store(Op::Sh, kDataBase + 2, 0x1234BEEF);
  CHECK(memory.load(Op::Lw, kDataBase) == 0xBEEFAA11);
}

TEST_CASE("misalignment is reported before the range") {
  const DataMemory memory({});
  CHECK(memory.check(Op::Lw, 2) == HaltReason::LoadAddressMisaligned);
  CHECK(memory.check(Op::Sh, 1) == HaltReason::StoreAddressMisaligned);
  CHECK(memory.check(Op::Lw, 0) == HaltReason::LoadAccessFault);
  CHECK(memory.check(Op::Sb, 0) == HaltReason::StoreAccessFault);
}

TEST_CASE("first and last valid address for each size") {
  const DataMemory memory({});
  const std::uint32_t end = kDataBase + kDataSize;
  struct Case { Op op; std::uint32_t size; HaltReason fault; };
  for (const Case& c : {Case{Op::Lb, 1, HaltReason::LoadAccessFault}, Case{Op::Lh, 2, HaltReason::LoadAccessFault},
                        Case{Op::Lw, 4, HaltReason::LoadAccessFault}, Case{Op::Sb, 1, HaltReason::StoreAccessFault},
                        Case{Op::Sh, 2, HaltReason::StoreAccessFault}, Case{Op::Sw, 4, HaltReason::StoreAccessFault}}) {
    CAPTURE(c.size);
    CHECK(memory.check(c.op, kDataBase) == HaltReason::None);
    CHECK(memory.check(c.op, end - c.size) == HaltReason::None);
    CHECK(memory.check(c.op, kDataBase - c.size) == c.fault);
    CHECK(memory.check(c.op, end) == c.fault);
  }
  CHECK(memory.check(Op::Lw, 0xFFFFFFFC) == HaltReason::LoadAccessFault);
  CHECK(memory.check(Op::Sb, 0xFFFFFFFF) == HaltReason::StoreAccessFault);
}
