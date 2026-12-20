#include "specula/predictor.hpp"

namespace specula {

BranchPredictor::BranchPredictor(PredictorKind kind, std::uint32_t entries)
    : kind_(kind), table_(entries, kind == PredictorKind::TwoBit ? 1 : 0) {}

bool BranchPredictor::predict(std::uint32_t pc) const {
  switch (kind_) {
    case PredictorKind::NotTaken: return false;
    case PredictorKind::Taken: return true;
    case PredictorKind::OneBit: return table_[index(pc)] == 1;
    case PredictorKind::TwoBit: return table_[index(pc)] >= 2;
  }
  return false;
}

void BranchPredictor::update(std::uint32_t pc, bool taken) {
  std::uint8_t& entry = table_[index(pc)];
  if (kind_ == PredictorKind::OneBit) {
    entry = taken ? 1 : 0;
  } else if (kind_ == PredictorKind::TwoBit) {
    if (taken && entry < 3) ++entry;
    if (!taken && entry > 0) --entry;
  }
}

std::optional<int> BranchPredictor::state(std::uint32_t pc) const {
  if (kind_ == PredictorKind::NotTaken || kind_ == PredictorKind::Taken) return std::nullopt;
  return table_[index(pc)];
}

}  // namespace specula
