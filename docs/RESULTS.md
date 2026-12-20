# Results

Simulated cycle counts from this engine, not measurements of a processor. See the limitations in [ARCHITECTURE.md](ARCHITECTURE.md). Reproduce with `python3 scripts/run_experiments.py` (from WSL, after `bash scripts/engine.sh build`); the full columns are in [results/](results/).

## E1. What does forwarding save?

2-bit predictor, 64 entries.

| Program | Cycles on / off | CPI on / off | Data stalls on / off | Speedup |
|---|---|---|---|---|
| 02_raw_chain | 9 / 15 | 1.800 / 3.000 | 0 / 6 | 1.67 |
| 03_load_use | 14 / 22 | 1.556 / 2.444 | 1 / 9 | 1.57 |
| 06_loop_sum | 41 / 63 | 1.242 / 1.909 | 0 / 22 | 1.54 |
| 10_bubble_sort | 310 / 418 | 1.360 / 1.833 | 28 / 136 | 1.35 |

![E1 chart](results/e1_forwarding.svg)

Forwarding makes these programs 1.35 to 1.67 times faster. It does not remove every stall: bubble sort keeps 28, because a value being loaded is not available to the very next instruction.

## E2. Which predictor suits which branch pattern?

Forwarding on. Accuracy, with mispredictions in brackets. Each misprediction costs two flush cycles.

| Program | not_taken | taken | one_bit | two_bit |
|---|---|---|---|---|
| 06_loop_sum | 10.0% (9) | 90.0% (1) | 80.0% (2) | 80.0% (2) |
| 07_nested_loop | 18.3% (49) | 81.7% (11) | 63.3% (22) | 78.3% (13) |
| 08_alternating | 27.5% (29) | 72.5% (11) | 45.0% (22) | 45.0% (22) |
| 10_bubble_sort | 34.9% (41) | 65.1% (22) | 50.8% (31) | 60.3% (25) |
| 11_strlen | 93.8% (1) | 6.3% (15) | 93.8% (1) | 93.8% (1) |

![E2 chart](results/e2_predictors.svg)

No predictor wins everywhere.

- **`taken` wins on loops that branch backward**, and is by far the worst on `11_strlen`, where the exit test is almost never taken.
- **2-bit clearly beats 1-bit on nested loops** (13 against 22), the case it was designed for: one loop exit no longer flips the next prediction.
- **2-bit is not always better.** On `06_loop_sum` it equals 1-bit and loses to `taken`: its counter starts at "weakly not taken" and the loop is short. On `08_alternating` both history predictors get the alternating branch wrong every time.

## E3. What happens when branches share a table entry?

`16_branch_alias` has two branches 256 bytes apart, which share an entry in a 64-entry table. Mispredictions:

| Predictor | 64 entries | 128 entries |
|---|---|---|
| one_bit | 59 | 2 |
| two_bit | 31 | 2 |

![E3 chart](results/e3_aliasing.svg)

The two branches usually go opposite ways, so each undoes what the other taught the shared entry. A larger table separates them. The 2-bit counter suffers less but is still badly affected.

## E4. Where do the cycles go?

`10_bubble_sort`, 228 completed instructions, 4 startup cycles in every run.

| Forwarding | Predictor | Cycles | Data stall | Control flush |
|---|---|---|---|---|
| on | not_taken | 342 | 28 | 82 |
| on | taken | 304 | 28 | 44 |
| on | one_bit | 322 | 28 | 62 |
| on | two_bit | 310 | 28 | 50 |
| off | not_taken | 450 | 136 | 82 |
| off | taken | 412 | 136 | 44 |
| off | one_bit | 430 | 136 | 62 |
| off | two_bit | 418 | 136 | 50 |

![E4 chart](results/e4_cycles.svg)

The two costs are independent here: forwarding changes only data stalls, and the predictor changes only flushes. With forwarding off, data stalls are the larger loss for every predictor.
