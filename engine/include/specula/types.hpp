#pragma once
#include <cstdint>
#include <string_view>

namespace specula {

inline constexpr std::uint32_t kTextBase = 0x00000000, kTextSize = 0x10000;
inline constexpr std::uint32_t kDataBase = 0x10000000, kDataSize = 0x10000;
inline constexpr std::uint32_t kInitialSp = kDataBase + kDataSize;

enum class PredictorKind { NotTaken, Taken, OneBit, TwoBit };
enum class HaltReason {
  None, Ecall, Ebreak, EndOfProgram, FetchAccessFault, IllegalInstruction, InstrAddressMisaligned,
  LoadAddressMisaligned, StoreAddressMisaligned, LoadAccessFault, StoreAccessFault, CycleLimit
};
std::string_view to_string(HaltReason reason);  // the names in PLAN.md section 4.3

struct Config {
  bool forwarding = true;
  PredictorKind predictor = PredictorKind::TwoBit;
  std::uint32_t predictor_entries = 64;
  std::uint64_t max_cycles = 1'000'000;
};

std::string_view version();

}  // namespace specula
