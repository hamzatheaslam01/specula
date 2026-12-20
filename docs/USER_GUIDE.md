# User guide

## Run a program

1. Choose a **Sample program**, or type assembly into the editor and press **Assemble**. Errors are listed under the editor with their line numbers.
2. Press **Step** for one clock cycle, or **Run** to animate. **Speed** sets 2, 10 or 60 cycles per second, or Maximum. **Pause** stops; **Reset** starts the program again.

Changing **Forwarding**, **Predictor** or **Entries** resets the simulation. Entries applies only to the 1-bit and 2-bit predictors. After you edit the source, the status line says the editor has changes that are not assembled.

## Read the screen

| Panel | What it shows |
|---|---|
| Program | Your source. Lines now in the pipeline are tinted and labeled IF, ID, EX, MEM or WB. |
| Pipeline | The instruction in each stage, or why the stage is empty |
| What happened this cycle | Forwarding, stalls, branches, flushes and halts, in sentences |
| Pipeline diagram | One row per instruction, one column per cycle, for the last 32 cycles. A stall says "stall"; a discarded instruction is struck through and says "flushed". |
| Registers | All 32, in hex or signed decimal. Changes are highlighted. |
| Memory | 16 rows of data memory. Type an address, or use **Data start** or **Stack**. |
| Metrics | Cycles, CPI, IPC, prediction accuracy and where the cycles went |

The counters change when an instruction or bubble reaches WB, so a stall or flush appears in them up to three cycles after it happens. "n/a" means there is nothing to divide by yet.

## Compare configurations

Assemble a program, open **Compare** and press **Run all 8 configurations**: forwarding on and off with each of the four predictors, at the current table size. **Download CSV** saves the table.

## Command line

```text
specula asm FILE
specula run FILE [--forwarding on|off] [--predictor not_taken|taken|one_bit|two_bit]
                 [--entries N] [--max-cycles N] [--json | --trace | --sequential --json]
```

From the project folder on Windows: `wsl -d Ubuntu -- bash scripts/engine.sh cli run reference/programs/03_load_use.s --trace`
