#include "specula/types.hpp"

namespace specula {

std::string_view to_string(HaltReason reason) {
  switch (reason) {
    case HaltReason::None: return "none";
    case HaltReason::Ecall: return "ecall";
    case HaltReason::Ebreak: return "ebreak";
    case HaltReason::EndOfProgram: return "end_of_program";
    case HaltReason::FetchAccessFault: return "fetch_access_fault";
    case HaltReason::IllegalInstruction: return "illegal_instruction";
    case HaltReason::InstrAddressMisaligned: return "instr_address_misaligned";
    case HaltReason::LoadAddressMisaligned: return "load_address_misaligned";
    case HaltReason::StoreAddressMisaligned: return "store_address_misaligned";
    case HaltReason::LoadAccessFault: return "load_access_fault";
    case HaltReason::StoreAccessFault: return "store_access_fault";
    case HaltReason::CycleLimit: return "cycle_limit";
  }
  return "none";
}

}  // namespace specula
