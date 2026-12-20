#include "specula/memory.hpp"

#include <algorithm>
#include <cstddef>

namespace specula {
namespace {

std::uint32_t access_size(Op op) {
  switch (op) {
    case Op::Lb: case Op::Lbu: case Op::Sb: return 1;
    case Op::Lh: case Op::Lhu: case Op::Sh: return 2;
    default: return 4;
  }
}

bool is_store(Op op) { return op == Op::Sb || op == Op::Sh || op == Op::Sw; }

}  // namespace

DataMemory::DataMemory(const std::vector<std::uint8_t>& initial) : bytes_(kDataSize, 0) {
  const std::size_t count = std::min<std::size_t>(initial.size(), bytes_.size());
  std::copy_n(initial.begin(), count, bytes_.begin());
}

HaltReason DataMemory::check(Op op, std::uint32_t address) const {
  const std::uint32_t size = access_size(op);
  if (address % size != 0) {
    return is_store(op) ? HaltReason::StoreAddressMisaligned : HaltReason::LoadAddressMisaligned;
  }
  // Subtracting first cannot overflow: an address below the base wraps to a large offset.
  const std::uint32_t offset = address - kDataBase;
  if (offset > kDataSize - size) {
    return is_store(op) ? HaltReason::StoreAccessFault : HaltReason::LoadAccessFault;
  }
  return HaltReason::None;
}

std::uint32_t DataMemory::load(Op op, std::uint32_t address) const {
  const std::uint32_t offset = address - kDataBase;
  std::uint32_t value = 0;
  for (std::uint32_t i = 0; i < access_size(op); ++i) {
    value |= static_cast<std::uint32_t>(bytes_[offset + i]) << (8 * i);
  }
  if (op == Op::Lb) value = (value ^ 0x80u) - 0x80u;
  if (op == Op::Lh) value = (value ^ 0x8000u) - 0x8000u;
  return value;
}

void DataMemory::store(Op op, std::uint32_t address, std::uint32_t value) {
  const std::uint32_t offset = address - kDataBase;
  for (std::uint32_t i = 0; i < access_size(op); ++i) {
    bytes_[offset + i] = static_cast<std::uint8_t>(value >> (8 * i));
  }
}

const std::vector<std::uint8_t>& DataMemory::bytes() const { return bytes_; }

}  // namespace specula
