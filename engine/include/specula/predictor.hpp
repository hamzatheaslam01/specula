#pragma once
#include <cstdint>
#include <optional>
#include <vector>

#include "specula/types.hpp"

namespace specula {

// The branch predictors of PLAN.md section 5.4. entries must be a power of two.
class BranchPredictor {
 public:
  BranchPredictor(PredictorKind kind, std::uint32_t entries);
  bool predict(std::uint32_t pc) const;
  void update(std::uint32_t pc, bool taken);
  std::optional<int> state(std::uint32_t pc) const;  // empty for the two static predictors

 private:
  std::size_t index(std::uint32_t pc) const { return (pc >> 2) & (table_.size() - 1); }

  PredictorKind kind_;
  std::vector<std::uint8_t> table_;  // no tags: branches may share an entry
};

}  // namespace specula
