#pragma once
#include <cstdint>
#include <vector>

#include "specula/isa.hpp"
#include "specula/types.hpp"

namespace specula {

// The data region. load and store expect an access that check() accepted.
class DataMemory {
 public:
  explicit DataMemory(const std::vector<std::uint8_t>& initial);
  HaltReason check(Op op, std::uint32_t address) const;  // None when the access is legal
  std::uint32_t load(Op op, std::uint32_t address) const;
  void store(Op op, std::uint32_t address, std::uint32_t value);
  const std::vector<std::uint8_t>& bytes() const;

 private:
  std::vector<std::uint8_t> bytes_;
};

}  // namespace specula
