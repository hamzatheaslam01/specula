#pragma once
#include <cstdint>

#include "specula/isa.hpp"

namespace specula {

// Pure functions shared by the interpreter and the pipeline.
// a is rs1 (pc for auipc); b is rs2 or the immediate. Loads and stores return the address,
// jalr returns its target, lui and auipc take the unshifted immediate.
std::uint32_t alu(Op op, std::uint32_t a, std::uint32_t b);
bool branch_taken(Op op, std::uint32_t a, std::uint32_t b);

}  // namespace specula
