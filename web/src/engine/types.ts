// The engine's JSON shapes (PLAN.md section 6.3).
export type HaltReason =
  | "ecall" | "ebreak" | "end_of_program" | "fetch_access_fault" | "illegal_instruction"
  | "instr_address_misaligned" | "load_address_misaligned" | "store_address_misaligned"
  | "load_access_fault" | "store_access_fault" | "cycle_limit";

export interface ListingRow { pc: number; word: string; asm: string; line: number }
export type LoadResult =
  | { ok: true; listing: ListingRow[]; symbols: Record<string, number> }
  | { ok: false; errors: { line: number; code: string; message: string }[] };

export interface Metrics {
  cycles: number; retired: number; startup_cycles: number; data_stall_cycles: number;
  control_flush_cycles: number; branches: number; mispredictions: number; jalr_redirects: number;
  cpi: number | null; ipc: number | null; prediction_accuracy: number | null;
}

export type Cell =
  | { state: "insn"; pc: number; seq: number; mark: "" | "stalled" | "flushed" | "halted" }
  | { state: "startup" | "data" | "control" };

export type EngineEvent =
  | { type: "forward"; operand: "rs1" | "rs2"; reg: number; from: "EX/MEM" | "MEM/WB";
      seq: number; producerSeq: number; value: number }
  | { type: "branch"; seq: number; pc: number; predicted: boolean; taken: boolean;
      stateBefore: number | null; stateAfter: number | null }
  | { type: "flush"; reason: "mispredict" | "jalr"; seq: number; target: number }
  | { type: "stall"; reason: "load_use" | "raw"; reg: number; seq: number; producerSeq: number }
  | { type: "halt"; reason: HaltReason; pc: number };

export interface CycleRecord { cycle: number; cells: [Cell, Cell, Cell, Cell, Cell]; events: EngineEvent[] }

export interface Snapshot {
  cycle: number; fetchPc: number; halt: { reason: HaltReason; pc: number } | null;
  regs: number[]; metrics: Metrics; record: CycleRecord | null;
}
