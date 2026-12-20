# Architecture

## Parts

| Part | Where | Role |
|---|---|---|
| Engine | `engine/` (C++20) | Assembler, interpreter, pipeline, predictors, `Session`. No exceptions, global state or `iostream`. |
| Command line | `cli/` | Native program used by the tests and experiments |
| Binding | `wasm/` | Embind wrapper around `Session`, with no logic |
| Interface | `web/` (React, TypeScript) | Displays engine output. It never computes hazards, predictions or metrics. |
| Reference | `reference/` | Python oracle, sample programs and expected results. Read-only. |

`Session` takes strings and returns JSON. `web/src/engine/client.ts` is the only file that imports the WebAssembly module.

## Pipeline timing

Five stages: IF, ID, EX, MEM, WB. Each of ID, EX, MEM and WB holds an instruction or a bubble, and a bubble records its cause (startup, data or control). Within a cycle the stages are evaluated WB, MEM, EX, ID, IF against the state at the start of the cycle. The code evaluates the fetch first, so that it cannot see a predictor update from the same cycle.

- **Forwarding** (one switch): EX takes operands from EX/MEM, or else MEM/WB. EX/MEM is checked first because it holds the newer value. A load followed at once by its consumer stalls one cycle. With forwarding off, the consumer waits in ID until the producer reaches WB.
- **Registers:** WB writes before ID reads in the same cycle.
- **Branches** resolve in EX. A wrong direction discards two instructions.
- **Jumps:** `jal` is followed in IF at no cost. `jalr` always costs two cycles.
- **Faults** travel to WB and halt there, which keeps them precise.
- **Counters** are updated in WB, so the cycle total always equals completed instructions plus bubbles (plus one for a halting fault).

## Predictors

Always not taken, always taken, 1-bit and 2-bit. The history predictors use a table of 1 to 1024 entries (default 64), indexed by `(pc >> 2) & (N - 1)`, without tags. 2-bit counters start at 1, "weakly not taken".

## Correctness

Three independent checks: a sequential C++ interpreter run in lockstep with the pipeline; the Python oracle, compared cycle by cycle on fixed and random programs; and the accounting identities between cycles, instructions and bubbles.

## Decisions

The reasons are in section 2 of [PLAN.md](../PLAN.md): WebAssembly with no server, an assembler written for this project, the RV32I integer subset, one forwarding switch, stalls counted at WB, and separate code and data memories.

## Limitations

- "Predict taken" gets its target in IF at no cost, as if there were an ideal branch target buffer. This isolates direction prediction. A real processor would pay more for taken branches.
- `jal` costs nothing and `jalr` always costs two cycles. There is no return address stack, and jumps are not counted as predictions.
- Memory answers in one cycle and code and data are separate, so there are no structural hazards or cache effects.
- All figures are simulated cycle counts, not the speed of a real processor.
- No interrupts, CSRs, compressed or multiply/divide instructions, ELF loading, breakpoints or backward stepping.
