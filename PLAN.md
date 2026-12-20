# SPECULA execution plan

SPECULA is an interactive RISC-V pipeline simulator: a C++ engine compiled to WebAssembly, with a React + TypeScript interface. This file tells the implementing model what to build, in what order, and how to prove each step works.

| Section | Contents |
|---|---|
| 1 | Rules for the implementing model |
| 2 | Decisions that fill gaps in the proposal |
| 3 | Environment, repository layout, build |
| 4 | Specification: instruction set and assembler |
| 5 | Specification: pipeline timing |
| 6 | Specification: command line, engine API, data formats |
| 7 | Specification: user interface |
| 8 | Tasks, in order, each with a pass/fail check |
| 9 | Evaluation experiments and known answers |
| 10 | Proposal coverage, risks, cut order |
| A | Optional out-of-order extension |

**Files supplied with this plan**

| File | Purpose |
|---|---|
| `reference/oracle.py` | Executable version of sections 4 to 6. Finds the first cycle where the C++ engine is wrong. Python standard library only. |
| `reference/programs/*.s` | 16 test programs, one concept each. Also the sample programs shown in the interface. |
| `reference/golden.json` | Expected listing, registers, memory and metrics for all 16 programs in 8 configurations. |

---

## 1. Rules for the implementing model

1. Do the tasks in section 8 in order, one at a time. Read the sections a task names before writing code for it.
2. A task is finished only when its **Check** passes. Run the check and read its output. Never report a check you did not run.
3. Sections 4 to 6 are the specification. If something seems ambiguous, run `reference/oracle.py` to see the required behavior.
4. Never edit anything in `reference/`. If this file and the oracle disagree, stop and tell the user.
5. Do not translate `oracle.py` into C++. Write the engine from this specification. A translation would copy the oracle's bugs, and the comparison would prove nothing.
6. Never make a check pass by weakening, skipping or special-casing a test.
7. When `diff` reports a mismatch, it names the first wrong cycle. Reproduce that one program, explain the cause in one sentence, then fix it. After three failed attempts at the same mismatch, stop and report what you tried.
8. Build only what is listed. Section 2 lists what is out of scope.
9. Commit locally after each task, as `T2.3: short description`. Ask the user before pushing, publishing, or installing anything system-wide.
10. Simulation logic lives only in C++. The interface displays engine output and never computes hazards, predictions or metrics itself.

**Starting a session:** read sections 1 and 2, run `git log --oneline -5`, find the first unfinished task, and read the sections it names.

---

## 2. Decisions

The proposal leaves these points open. They are now settled; do not reopen them without the user.

| # | Gap in the proposal | Decision | Reason |
|---|---|---|---|
| D1 | How C++ talks to the browser | Compile the engine to WebAssembly with Emscripten. No server. | The app is static files and runs offline. One engine serves the tests and the interface. |
| D2 | The interface accepts assembly, but no assembler is planned | Write a two-pass assembler in C++ (section 4) | Without it, users cannot enter programs. This is real work and has its own tasks. |
| D3 | Which instructions | 37 RV32I computational, memory and control instructions, plus `ecall` and `ebreak` | A complete integer set avoids arbitrary holes. `fence` and CSR instructions are unsupported. |
| D4 | How a program ends | `ecall` or `ebreak` reaching WB, running off the end of the code, a fault, or a cycle limit | The proposal defines no ending. |
| D5 | Where branches resolve | In EX. A wrong guess costs exactly 2 cycles. | Standard textbook design. |
| D6 | Where "predict taken" gets its target | IF computes it (an ideal branch target buffer). A correct taken guess costs 0 cycles. | Isolates direction prediction, which is what the predictors compare. State this as a limitation in the report. |
| D7 | Jumps | `jal` is followed in IF at no cost. `jalr` always costs 2 cycles. Neither counts as a branch prediction. | The `jal` target is in the instruction; the `jalr` target needs a register. |
| D8 | Same-cycle write and read of a register | WB writes before ID reads | Standard register file behavior. |
| D9 | Forwarding switch | One on/off option controls both EX/MEM and MEM/WB paths | Makes the "with and without" experiment possible. |
| D10 | How stalls and flushes are counted | Count each bubble when it reaches WB, by cause | The counts then always add up to the cycle total (section 5.6). |
| D11 | Memory | Separate 64 KiB code and 64 KiB data regions, one-cycle access | No structural hazards. Cache simulation is out of scope. |
| D12 | Correctness reference | A sequential C++ interpreter, plus the external Python oracle | Two independent ways to catch a pipeline bug. |

**Out of scope:** caches, interrupts, CSRs, compressed instructions, multiply/divide, loading ELF files, stepping backward, breakpoints, accounts, saving to a server. Out-of-order execution is optional (appendix A).

---

## 3. Environment, layout and build

### 3.1 What is on this computer (checked while writing this plan)

| Item | State |
|---|---|
| Windows | Node 22.23.3, npm 10.9.9, Python 3.13, Git. **No working C++ compiler or CMake.** `PATH` mentions `C:\mingw64` and `C:\msys64`, but those folders do not exist. |
| WSL, distribution `Ubuntu` (26.04) | g++ 15.2, Python 3.14, Git, curl. No CMake, Ninja, Make, Node or Emscripten. `sudo` needs the user's password. |
| Git | `core.autocrlf=true`. Without `.gitattributes`, shell scripts get Windows line endings and fail in WSL. |

**Arrangement:** C++ and Emscripten run in WSL. Node, Vite and the browser run on Windows. Both use the same folder.

The project lives in `C:\dev\specula` (in WSL: `/mnt/c/dev/specula`). Keep it out of OneDrive, which can lock files in `node_modules`. C++ build output goes to the WSL home directory.

### 3.2 Layout

```text
PLAN.md  CLAUDE.md  README.md  CMakeLists.txt  CMakePresets.json  .gitattributes  .gitignore
reference/               supplied; read-only
engine/include/specula/  types.hpp isa.hpp alu.hpp memory.hpp assembler.hpp interpreter.hpp
                         predictor.hpp pipeline.hpp json.hpp session.hpp
engine/src/              one .cpp per header that needs one
engine/tests/            test_<module>.cpp
cli/main.cpp             native command-line program
wasm/bindings.cpp        Embind wrapper around Session; no logic
third_party/doctest/     doctest.h and its license, v2.4.12
scripts/                 setup-wsl.sh  engine.sh  run_experiments.py
web/src/engine/          types.ts  client.ts  generated/specula.mjs  generated/specula.d.mts
web/src/state/           useSimulator.ts
web/src/components/      one file per component in section 7
web/e2e/                 Playwright test
docs/                    ISA.md  ARCHITECTURE.md  RESULTS.md  USER_GUIDE.md
```

`web/src/engine/generated/specula.mjs` is committed, so interface work does not need Emscripten.

### 3.3 Pinned tools

| Tool | Version | Note |
|---|---|---|
| Emscripten SDK | 5.0.7 | The flags below were checked against this version's `settings.js`. |
| C++ | C++20 | Makes right shift of negative signed values well defined. |
| doctest | 2.4.12, single header | Vendored, so no CMake download step. |
| Vite / React / TypeScript | whatever `npm create vite@latest` (9.x) installs | Commit `package-lock.json`. Use `npm ci` afterward. |
| Tailwind CSS | 4.x with `@tailwindcss/vite` | Version 4 has **no** `tailwind.config.js` and **no** `@tailwind base` lines. The CSS file starts with `@import "tailwindcss";`. |
| Recharts / Vitest / Playwright | 3.x / 5.x / 1.x | Recharts 3 accepts React 19. |

### 3.4 Build files

`CMakeLists.txt` (create in T0.3; add source files as tasks create them):

```cmake
cmake_minimum_required(VERSION 3.25)
project(specula CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(specula_core STATIC engine/src/version.cpp)
target_include_directories(specula_core PUBLIC engine/include)
target_compile_options(specula_core PUBLIC -Wall -Wextra -Wpedantic -Wconversion -Werror)

if(EMSCRIPTEN)
  add_executable(specula_wasm wasm/bindings.cpp)
  target_link_libraries(specula_wasm PRIVATE specula_core)
  set_target_properties(specula_wasm PROPERTIES OUTPUT_NAME specula SUFFIX ".mjs")
  target_link_options(specula_wasm PRIVATE
    -lembind -sMODULARIZE=1 -sEXPORT_ES6=1 -sENVIRONMENT=web,node
    -sSINGLE_FILE=1 -sSINGLE_FILE_BINARY_ENCODE=0
    -sALLOW_MEMORY_GROWTH=1 -sFILESYSTEM=0)
else()
  option(SPECULA_SANITIZE "Address and undefined-behavior sanitizers" OFF)
  if(SPECULA_SANITIZE)
    target_compile_options(specula_core PUBLIC -fsanitize=address,undefined -fno-sanitize-recover=all)
    target_link_options(specula_core PUBLIC -fsanitize=address,undefined)
  endif()
  add_executable(specula cli/main.cpp)
  target_link_libraries(specula PRIVATE specula_core)
  enable_testing()
  file(GLOB TEST_SOURCES CONFIGURE_DEPENDS engine/tests/*.cpp)
  add_executable(specula_tests ${TEST_SOURCES})
  target_include_directories(specula_tests SYSTEM PRIVATE third_party/doctest)
  target_link_libraries(specula_tests PRIVATE specula_core)
  add_test(NAME unit COMMAND specula_tests)
endif()
```

`-sSINGLE_FILE_BINARY_ENCODE=0` matters. The default embeds raw binary in the JavaScript file, which a bundler can corrupt; `0` uses base64.

`CMakePresets.json`:

```json
{
  "version": 6,
  "configurePresets": [
    { "name": "native", "generator": "Ninja", "binaryDir": "$env{HOME}/.cache/specula-build/native",
      "cacheVariables": { "CMAKE_BUILD_TYPE": "RelWithDebInfo" } },
    { "name": "asan", "inherits": "native", "binaryDir": "$env{HOME}/.cache/specula-build/asan",
      "cacheVariables": { "CMAKE_BUILD_TYPE": "Debug", "SPECULA_SANITIZE": "ON" } },
    { "name": "wasm", "inherits": "native", "binaryDir": "$env{HOME}/.cache/specula-build/wasm",
      "cacheVariables": { "CMAKE_BUILD_TYPE": "Release" } }
  ]
}
```

`scripts/setup-wsl.sh`:

```bash
#!/usr/bin/env bash
# One-time setup. Needs cmake and ninja-build from apt first.
set -euo pipefail
command -v cmake && command -v ninja
[ -d "$HOME/emsdk" ] || git clone https://github.com/emscripten-core/emsdk.git "$HOME/emsdk"
cd "$HOME/emsdk"
git pull --ff-only
./emsdk install 5.0.7
./emsdk activate 5.0.7
```

`scripts/engine.sh`:

```bash
#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."
out="$HOME/.cache/specula-build"

build() { cmake --preset "$1" >/dev/null && cmake --build "$out/$1"; }

command="${1:-}"
[ $# -gt 0 ] && shift
case "$command" in
  build) build native ;;
  test)  build native && ctest --test-dir "$out/native" --output-on-failure ;;
  asan)  build asan && ctest --test-dir "$out/asan" --output-on-failure \
           && python3 reference/oracle.py diff --cli "$out/asan/specula" --count 20 "$@" ;;
  diff)  build native && python3 reference/oracle.py diff --cli "$out/native/specula" "$@" ;;
  cli)   build native >/dev/null && "$out/native/specula" "$@" ;;
  wasm)  set +u; source "$HOME/emsdk/emsdk_env.sh" >/dev/null 2>&1; set -u
         emcmake cmake --preset wasm >/dev/null && cmake --build "$out/wasm"
         mkdir -p web/src/engine/generated
         cp "$out/wasm/specula.mjs" web/src/engine/generated/ ;;
  *) echo "usage: engine.sh build | test | asan [diff options] | diff [diff options] | cli [arguments] | wasm" >&2
     exit 2 ;;
esac
```

From the project folder on Windows, run scripts with a **relative** path. Do not write inline `bash -c "..."` commands with `$` variables; they are expanded before WSL sees them.

```powershell
wsl -d Ubuntu -- bash scripts/engine.sh test
```

---

## 4. Specification: instruction set and assembler

### 4.1 Machine state

| Item | Value |
|---|---|
| Registers | 32 × 32 bits. `x0` always reads 0 and ignores writes. All start at 0 except `sp` (`x2`) = `0x10010000`. |
| Code region | `0x00000000`, up to 65,536 bytes. The first instruction is at address 0. Not readable or writable by loads and stores. |
| Data region | `0x10000000` to `0x1000FFFF`, zero-filled, then `.data` copied to its start. Little-endian. |
| Arithmetic | Wraps modulo 2³². Hold values in `uint32_t`; convert to `int32_t` only for `slt`, `slti`, `sra`, `srai`, `blt`, `bge`. |

### 4.2 Instructions

Immediates are sign-extended unless stated otherwise. `pc` is the address of the instruction itself.

| Format | Opcode | Instructions (`funct3`, and `funct7` where used) |
|---|---|---|
| R | `0x33` | `add` 0/00, `sub` 0/20h, `sll` 1/00, `slt` 2/00, `sltu` 3/00, `xor` 4/00, `srl` 5/00, `sra` 5/20h, `or` 6/00, `and` 7/00 |
| I | `0x13` | `addi` 0, `slti` 2, `sltiu` 3, `xori` 4, `ori` 6, `andi` 7, `slli` 1/00, `srli` 5/00, `srai` 5/20h |
| I (load) | `0x03` | `lb` 0, `lh` 1, `lw` 2, `lbu` 4, `lhu` 5 |
| S | `0x23` | `sb` 0, `sh` 1, `sw` 2 |
| B | `0x63` | `beq` 0, `bne` 1, `blt` 4, `bge` 5, `bltu` 6, `bgeu` 7 |
| U | `0x37`, `0x17` | `lui` (rd = imm « 12), `auipc` (rd = pc + (imm « 12)) |
| J | `0x6F` | `jal` (rd = pc + 4; go to pc + imm) |
| I (jump) | `0x67` | `jalr` 0 (rd = pc + 4; go to (rs1 + imm) with bit 0 cleared; read rs1 before writing rd) |
| System | `0x73` | exactly `0x00000073` = `ecall`, exactly `0x00100073` = `ebreak` |

- Shift amounts use the low 5 bits. `sltiu` sign-extends its immediate, then compares unsigned.
- Any other bit pattern, including an unlisted `funct3` or `funct7`, is an **illegal instruction**.
- Immediate layouts: B = `imm[12|10:5]` in bits 31:25 and `imm[4:1|11]` in bits 11:7. J = `imm[20|10:1|11|19:12]` in bits 31:12.

Each decoded instruction also records which registers it **really reads**. This drives hazard detection, and getting it wrong creates false stalls:

| Reads | Instructions |
|---|---|
| rs1 and rs2 | R-format, stores, branches |
| rs1 only | I-format arithmetic, loads, `jalr` |
| none | `lui`, `auipc`, `jal`, `ecall`, `ebreak`, illegal |

An instruction has a destination only if it writes `rd` and `rd` is not `x0`.

### 4.3 How a program ends

| `halt_reason` | Cause | Counts as a completed instruction |
|---|---|---|
| `ecall`, `ebreak` | The instruction completes | Yes |
| `end_of_program` | pc equals the first address after the code | No |
| `fetch_access_fault` | pc is anywhere else outside the code | No |
| `illegal_instruction` | Section 4.2 | No |
| `instr_address_misaligned` | A **taken** branch or a jump targets an address that is not a multiple of 4. Blamed on the branch or jump, which does not write `rd`. | No |
| `load_address_misaligned`, `store_address_misaligned` | Address not a multiple of the access size. Checked before the range. | No |
| `load_access_fault`, `store_access_fault` | Any byte outside the data region | No |
| `cycle_limit` | The limit was reached first (default 1,000,000). `halt_pc` is the next fetch address. The interpreter counts instructions instead of cycles and reports the next instruction. | No |

Faults are **precise**: everything before the faulting instruction takes effect, and neither it nor anything after it does.

### 4.4 Assembler

Two passes: the first assigns addresses to labels, the second encodes. It reports every bad line, at most one error per line, sorted by line.

**Syntax**
- One statement per line. Comments start with `#` or `//`, except inside quotes.
- Labels match `[A-Za-z_.$][A-Za-z0-9_.$]*` followed by `:`. Several may share a line, with or without an instruction. Labels are case-sensitive; mnemonics, directives and registers are not.
- Registers: `x0` to `x31`, the ABI names, and `fp` (same as `s0`).
- Integers: decimal, `0x`, `0b`, optional sign, or a character such as `'A'`. Escapes: `\n \t \r \0 \\ \' \"`.
- Memory operands: `offset(register)` or `(register)`.
- Branch and jump targets must be labels. `%hi`, `%lo`, macros and expressions are unsupported.

**Immediate ranges:** arithmetic, load, store and `jalr` −2048 to 2047; shifts 0 to 31; `lui` and `auipc` 0 to 0xFFFFF; `li` −2³¹ to 2³²−1.

**Directives**

| Directive | Meaning |
|---|---|
| `.text`, `.data` | Switch section. The program starts in `.text`. |
| `.word`, `.half`, `.byte` | Comma-separated integers, signed or unsigned range. `.word` also takes labels. Must already be aligned; there is no automatic alignment. |
| `.asciz`, `.string` | One string plus a zero byte |
| `.space`, `.zero` | N zero bytes, 0 to 65536 |
| `.align n` | Pad to a multiple of 2ⁿ, n = 0 to 12 |
| `.globl`, `.global` | Accepted and ignored |

Instructions are allowed only in `.text`. Data directives are allowed only in `.data`, except `.word`, which may also appear in `.text` to create raw instruction words.

**Pseudo-instructions**

| Written | Becomes |
|---|---|
| `nop` / `mv d,s` / `not d,s` | `addi x0,x0,0` / `addi d,s,0` / `xori d,s,-1` |
| `neg d,s` / `seqz d,s` / `snez d,s` | `sub d,x0,s` / `sltiu d,s,1` / `sltu d,x0,s` |
| `sltz d,s` / `sgtz d,s` | `slt d,s,x0` / `slt d,x0,s` |
| `beqz bnez bltz bgez s,L` | `beq bne blt bge s,x0,L` |
| `blez s,L` / `bgtz s,L` | `bge x0,s,L` / `blt x0,s,L` |
| `bgt ble bgtu bleu a,b,L` | `blt bge bltu bgeu b,a,L` (operands swapped) |
| `j L` / `jal L` / `call L` | `jal x0,L` / `jal ra,L` / `jal ra,L` |
| `jr s` / `jalr s` / `ret` | `jalr x0,0(s)` / `jalr ra,0(s)` / `jalr x0,0(ra)` |
| `li d,v` | `addi d,x0,v` if v (as signed 32-bit) fits 12 bits; `lui` alone if the low 12 bits are 0; otherwise `lui` + `addi` |
| `la d,L` | always `lui` + `addi`, with the absolute address |

For `lui` + `addi`: `low = sign_extend_12(v)`, `high = ((v - low) >> 12) & 0xFFFFF`. Subtracting `low` first is essential, because `addi` sign-extends.

**Error codes**

| Code | Meaning |
|---|---|
| `E_SYNTAX` | Malformed operand, string or label; empty operand; number where a label is required |
| `E_UNKNOWN_MNEMONIC`, `E_UNKNOWN_DIRECTIVE` | Not supported |
| `E_OPERAND_COUNT`, `E_BAD_REGISTER`, `E_BAD_IMMEDIATE` | Wrong number of operands; not a register; not an integer |
| `E_IMM_RANGE`, `E_BRANCH_RANGE` | Integer out of range; label out of range (branch ±4 KiB, jump ±1 MiB) or not a multiple of 4 away |
| `E_UNDEFINED_LABEL`, `E_DUPLICATE_LABEL` | Label problems. A duplicate is reported at the second definition. |
| `E_WRONG_SECTION`, `E_MISALIGNED_DATA`, `E_TOO_LARGE` | Statement in the wrong section; `.word` or `.half` not aligned; section over 64 KiB |

**Disassembly text**, used in listings and the interface: lower case, ABI register names, `", "` between operands, decimal immediates. Targets are absolute hexadecimal. Examples: `add t0, t1, t2` · `addi t0, t1, -4` · `lw t0, 8(sp)` · `sw t0, 8(sp)` · `bne t0, zero, 0x8` · `lui t0, 0x12345` · `jal ra, 0x10` · `jalr zero, 0(ra)` · `ebreak` · `.word 0xffffffff`. Pseudo-instructions appear in expanded form.

---

## 5. Specification: pipeline timing

This section is exact. Two correct implementations produce identical traces.

### 5.1 State

- `pc`, the next fetch address.
- Four pipeline registers, named here by the stage that reads them: `ID`, `EX`, `MEM`, `WB`. Each holds an instruction or a **bubble**. A bubble has a cause: `startup`, `data` or `control`. All four start as `startup` bubbles.
- Register file, data memory, predictor table, counters.

An instruction slot carries: pc, fetch sequence number, decoded instruction, fault (if any), predicted direction, actual direction, operand values, result, memory address, store value.

A slot with a fault has **no destination and no sources**, including a fault found earlier in the same cycle. It still travels to WB.

### 5.2 One clock cycle

Evaluate the stages in the order **WB, MEM, EX, ID, IF**, using the pipeline registers as they were at the start of the cycle, then update them all together. Increment the cycle number first; the first cycle is 1.

**IF.** Fetch at `pc`. If `pc` is outside the code, the slot carries `end_of_program` or `fetch_access_fault`. An illegal word carries `illegal_instruction`. Compute the next fetch address:
- `jal`: its target.
- Conditional branch predicted taken: its target. Record the predicted direction.
- Anything else: `pc + 4`.
- If the chosen target is not a multiple of 4, use `pc + 4`; EX will report the fault.

IF reads the predictor table **as it was at the start of the cycle**, even if EX updates it in this cycle. This matters in a two-instruction loop, where a branch is in IF and EX at once.

**WB.** A bubble adds 1 to the counter for its cause. An instruction without a fault writes its register and adds 1 to `retired`. A branch also updates `branches` and `mispredictions`; a `jalr` updates `jalr_redirects`. If the slot has a fault, or is `ecall` or `ebreak`, the simulation **halts now**: MEM, EX and ID do nothing this cycle, so younger stores never reach memory.

**MEM.** Check the address for faults, then load or store. A load's result becomes available at the end of the cycle.

**EX.**
1. Take operands from the ID/EX register, replaced by forwarded values (section 5.3).
2. Compute the result, memory address, or branch direction and target.
3. Branch: if taken with a misaligned target, record the fault, and neither update the predictor nor redirect. Otherwise update the predictor. If the predicted **direction** was wrong, redirect to the correct address. Compare directions, not addresses.
4. `jalr`: if the target is misaligned, record the fault. Otherwise always redirect, even when the target is `pc + 4`.
5. `jal`: only the misaligned-target check; the target was already followed.

**ID.** If EX redirected, do nothing. Otherwise check for a stall (section 5.3), then read registers, seeing the value WB wrote in this cycle.

**Update the pipeline registers:**

| Case | New EX | New ID | New `pc` |
|---|---|---|---|
| Redirect (takes priority over a stall) | `control` bubble | `control` bubble | redirect address |
| Stall | `data` bubble | unchanged | unchanged |
| Normal | ID slot | IF slot | next fetch address |

In every case, WB takes the old MEM and MEM takes the old EX. A stalled IF slot is fetched and predicted again in the next cycle, so the prediction that counts is the one from its last cycle in IF. Its sequence number does not change. Sequence numbers start at 0 and increase by 1 each time a slot leaves IF, including when it is flushed.

### 5.3 Data hazards

Check only registers the instruction really reads, never `x0`.

| | Forwarding on | Forwarding off |
|---|---|---|
| **Stall in ID when** | EX holds a load whose destination is a source of the ID instruction | EX **or** MEM holds an instruction whose destination is a source of the ID instruction |
| Producer immediately before | 0 stalls; 1 if the producer is a load | 2 stalls |
| Producer two before | 0 stalls | 1 stall |
| Producer three or more before | 0 stalls (register file) | 0 stalls (register file) |

Forwarding to each EX operand, first match wins:
1. **EX/MEM:** the instruction now in MEM has the matching destination and is not a load. Use its result.
2. **MEM/WB:** the instruction now in WB has the matching destination. Use its value, including loaded values.

Checking EX/MEM first is required: when both match, it holds the newer value. Store data (`rs2`) follows the same rules, so a load followed by a store of that register stalls once.

### 5.4 Branch predictors

| Name | State per entry | Start | Predict taken when | Update in EX |
|---|---|---|---|---|
| `not_taken` | none | | never | none |
| `taken` | none | | always | none |
| `one_bit` | 0 or 1 | 0 | 1 | set to the actual direction |
| `two_bit` | 0 to 3 | 1 (weakly not taken) | 2 or 3 | +1 if taken, −1 if not, limited to 0 and 3 |

The table has N entries: a power of two from 1 to 1024, default 64. The index is `(pc >> 2) & (N - 1)`. There are no tags, so two branches can share an entry. That is intended, and experiment E3 demonstrates it. Only conditional branches use the predictor. Wrong-path branches never reach EX, so they never change the table.

### 5.5 Worked example

`03_load_use.s` with forwarding on. `s` = stalled, `x` = flushed, `h` = halted, `.` = startup bubble, `bD` = data bubble, `bC` = control bubble.

```text
cycle  IF        ID        EX        MEM       WB        events
    4 000c      0008      0004      0000      . ; fwd:rs1:EX/MEM
    5 0010s     000cs     0008      0004      0000 ; fwd:rs1:EX/MEM stall:load_use:t0
    6 0010      000c      bD        0008      0004
    7 0014      0010      000c      bD        0008 ; fwd:rs1:MEM/WB
```

`lw t0` is at 0x8 and its consumer `addi` at 0xC. In cycle 5 the load is in EX, so ID stalls. In cycle 7 the loaded value is forwarded from MEM/WB.

### 5.6 Metrics

All counters are updated in WB, so a bubble appears in the totals up to three cycles after the stall or flush that caused it. The interface must say this near the counters.

| Metric | Definition |
|---|---|
| `cycles` | Cycles simulated, including the halting cycle |
| `retired` | Completed instructions |
| `startup_cycles`, `data_stall_cycles`, `control_flush_cycles` | Cycles in which WB held a bubble, by cause |
| `branches`, `mispredictions` | Completed conditional branches, and those with a wrong predicted direction |
| `jalr_redirects` | Completed `jalr` instructions |
| `cpi`, `ipc` | `cycles / retired`, `retired / cycles` |
| `prediction_accuracy` | `(branches − mispredictions) / branches` |

Ratios are rounded to 6 decimals, or `null` when the denominator is 0. Show `null` as "n/a", never as 0.

These must hold for every program that ends without `cycle_limit`. Test them:

```text
cycles = retired + F + startup_cycles + data_stall_cycles + control_flush_cycles
         F = 0 for ecall and ebreak, 1 for every other ending
startup_cycles = 4
control_flush_cycles = 2 × (mispredictions + jalr_redirects)
```

---

## 6. Specification: command line, engine API, data formats

### 6.1 Core C++ interfaces

Keep these names. Add private members as needed. The engine uses no exceptions, no global state, and no `iostream`.

```cpp
#pragma once
#include <array>
#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace specula {

// ---- types.hpp
inline constexpr std::uint32_t kTextBase = 0x00000000, kTextSize = 0x10000;
inline constexpr std::uint32_t kDataBase = 0x10000000, kDataSize = 0x10000;
inline constexpr std::uint32_t kInitialSp = kDataBase + kDataSize;

enum class PredictorKind { NotTaken, Taken, OneBit, TwoBit };
enum class HaltReason {
  None, Ecall, Ebreak, EndOfProgram, FetchAccessFault, IllegalInstruction, InstrAddressMisaligned,
  LoadAddressMisaligned, StoreAddressMisaligned, LoadAccessFault, StoreAccessFault, CycleLimit
};
std::string_view to_string(HaltReason);  // the names in section 4.3

struct Config {
  bool forwarding = true;
  PredictorKind predictor = PredictorKind::TwoBit;
  std::uint32_t predictor_entries = 64;
  std::uint64_t max_cycles = 1'000'000;
};

// ---- isa.hpp
enum class Kind { Illegal, AluReg, AluImm, Upper, Load, Store, Branch, Jal, Jalr, Halt };
enum class Op {
  Illegal, Add, Sub, Sll, Slt, Sltu, Xor, Srl, Sra, Or, And,
  Addi, Slti, Sltiu, Xori, Ori, Andi, Slli, Srli, Srai,
  Lb, Lh, Lw, Lbu, Lhu, Sb, Sh, Sw, Beq, Bne, Blt, Bge, Bltu, Bgeu,
  Lui, Auipc, Jal, Jalr, Ecall, Ebreak
};
struct Insn {
  Op op = Op::Illegal;
  Kind kind = Kind::Illegal;
  std::uint8_t rd = 0, rs1 = 0, rs2 = 0;
  std::int32_t imm = 0;
  bool reads_rs1 = false, reads_rs2 = false;  // true only for a real read of a register other than x0
  bool writes_rd = false;                     // false when rd is x0
};
Insn decode(std::uint32_t word);
std::string disassemble(std::uint32_t word, std::uint32_t pc);

// ---- alu.hpp: pure functions shared by the interpreter and the pipeline
std::uint32_t alu(Op op, std::uint32_t a, std::uint32_t b);
bool branch_taken(Op op, std::uint32_t a, std::uint32_t b);

// ---- memory.hpp
class DataMemory {
 public:
  explicit DataMemory(const std::vector<std::uint8_t>& initial);
  HaltReason check(Op op, std::uint32_t address) const;  // None when the access is legal
  std::uint32_t load(Op op, std::uint32_t address) const;
  void store(Op op, std::uint32_t address, std::uint32_t value);
  const std::vector<std::uint8_t>& bytes() const;
};

// ---- assembler.hpp
struct AsmError { int line; std::string code; std::string message; };
struct Program {
  std::vector<std::uint32_t> words;
  std::vector<int> lines;  // source line of each word
  std::vector<std::uint8_t> data;
  std::map<std::string, std::uint32_t> symbols;
};
struct AsmResult { Program program; std::vector<AsmError> errors; };
AsmResult assemble(std::string_view source);

// ---- interpreter.hpp and the commit record used for lockstep tests
struct Commit {
  std::uint32_t pc = 0;
  std::optional<std::uint8_t> rd;
  std::uint32_t value = 0;
  std::optional<std::uint32_t> store_address;
  std::uint32_t store_value = 0;
  bool operator==(const Commit&) const = default;
};
class Interpreter {
 public:
  explicit Interpreter(const Program& program, std::uint64_t max_steps = 1'000'000);
  std::optional<Commit> step();  // empty once halted without completing an instruction
  HaltReason halt_reason() const;
  std::uint32_t pc() const;
  std::uint64_t retired() const;
  const std::array<std::uint32_t, 32>& regs() const;
  const DataMemory& memory() const;
};

// ---- predictor.hpp
class BranchPredictor {
 public:
  BranchPredictor(PredictorKind kind, std::uint32_t entries);
  bool predict(std::uint32_t pc) const;
  void update(std::uint32_t pc, bool taken);
  std::optional<int> state(std::uint32_t pc) const;  // empty for the two static predictors
};

// ---- pipeline.hpp
struct Metrics {
  std::uint64_t cycles = 0, retired = 0, startup_cycles = 0, data_stall_cycles = 0,
                control_flush_cycles = 0, branches = 0, mispredictions = 0, jalr_redirects = 0;
};
enum class CellState { Instruction, Startup, Data, Control };
enum class Mark { None, Stalled, Flushed, Halted };
struct Cell { CellState state; std::uint32_t pc; std::uint64_t seq; Mark mark; };
struct Event {  // only the fields listed for its type in section 6.3 are meaningful
  enum class Type { Forward, Branch, Flush, Stall, Halt } type;
  int operand = 0;  // 1 or 2
  std::uint8_t reg = 0;
  bool from_ex_mem = false, predicted = false, taken = false, is_jalr = false, load_use = false;
  std::uint64_t seq = 0, producer_seq = 0;
  std::uint32_t pc = 0, value = 0, target = 0;
  std::optional<int> state_before, state_after;
  HaltReason halt = HaltReason::None;
};
struct CycleRecord { std::uint64_t cycle; std::array<Cell, 5> cells; std::vector<Event> events; };

class Pipeline {
 public:
  Pipeline(const Program& program, const Config& config);
  bool tick();  // false once halted
  bool halted() const;
  HaltReason halt_reason() const;
  std::uint32_t halt_pc() const;
  std::uint32_t fetch_pc() const;
  const std::array<std::uint32_t, 32>& regs() const;
  const DataMemory& memory() const;
  const Metrics& metrics() const;
  const CycleRecord* last_record() const;             // null before the first cycle
  const std::optional<Commit>& last_commit() const;   // instruction completed in the last cycle
};
std::string format_trace(const CycleRecord& record);  // section 6.2

// ---- session.hpp: the one class used by the WebAssembly binding. Strings in, strings out.
class Session {
 public:
  Session();
  ~Session();
  std::string set_option(const std::string& key, const std::string& value);  // "" or an error message
  std::string load(const std::string& source);                               // LoadResult
  void reset();
  std::string step(std::uint32_t cycles);  // Snapshot
  std::string snapshot() const;            // Snapshot
  std::string history(std::uint32_t last) const;                             // CycleRecord[]
  std::string read_memory(std::uint32_t address, std::uint32_t count) const;  // hex byte pairs
 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace specula
```

Notes:
- `json.hpp` is a small writer: objects, arrays, strings with escaping, integers, 6-decimal numbers, booleans, `null`. The engine never parses JSON.
- `Session` copies the loaded program, so no pipeline can refer to freed memory.
- `history` keeps the last 512 records in a ring buffer. Store structs and build text only when asked.
- `set_option` keys and values match the command line: `forwarding` `on|off`; `predictor` `not_taken|taken|one_bit|two_bit`; `entries`; `max_cycles`. Options take effect at the next `load` or `reset`.
- `read_memory` returns `""` when any requested byte is outside the data region.

### 6.2 Command line

```text
specula asm FILE
specula run FILE [--forwarding on|off] [--predictor NAME] [--entries N] [--max-cycles N]
                 [--json | --trace | --sequential --json]
```

Defaults: forwarding on, `two_bit`, 64 entries, 1,000,000 cycles. With no output option, `run` prints a short readable summary.

| Command | Output on stdout |
|---|---|
| `asm` | `{"listing":[{"pc":0,"word":"00100293","asm":"addi t0, zero, 1","line":2}],"symbols":{"loop":8}}` |
| `run --json` | `{"halt_reason":"ebreak","halt_pc":16,"regs":[32 unsigned integers],"nonzero_data":{"10000000":"0000002a"},"metrics":{the 11 fields in section 5.6}}` |
| `run --sequential --json` | Uses the interpreter. Same as above, but `"retired":N` replaces `"metrics"`. |
| `run --trace` | One line per cycle, below |
| Any, on assembly errors | `{"errors":[{"line":1,"code":"E_IMM_RANGE","message":"..."}]}`, exit code 1 |

`nonzero_data` holds each nonzero aligned word of data memory: 8-digit hex address to 8-digit hex value. A simulated fault is a normal result with exit code 0. Bad arguments or an unreadable file: message on stderr, exit code 2.

**Trace line:** the cycle number right-aligned in 5 columns and a space; then the cells for IF, ID, EX, MEM, WB, each padded on the right to 9 columns and separated by one space; trailing spaces removed; then, if there are events, ` ; ` and the events separated by spaces.

- Instruction cell: pc in lower-case hex, at least 4 digits, plus `s`, `x` or `h`.
- Bubble cells: `.`, `bD`, `bC`, with no suffix.
- Stall: IF and ID get `s`. Redirect: IF and ID get `x`. Halting cycle: WB gets `h`; IF, ID, EX and MEM get `x`.
- Event order within a cycle: `fwd:rs1:EX/MEM` or `fwd:rs1:MEM/WB`, the same for `rs2`, `branch:T:hit` (`T`/`N` is the actual direction, then `hit`/`miss`), `flush:mispredict` or `flush:jalr`, `stall:load_use:t0` or `stall:raw:t0`.
- The stall event names the first source that matches, `rs1` before `rs2`. The halting cycle has only `halt:<reason>`. `cycle_limit` adds no line.

### 6.3 Interface data types (`web/src/engine/types.ts`)

```ts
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
```

`web/src/engine/client.ts` is the only file that imports the generated module. It parses the JSON strings into these types. Embind objects are not garbage-collected: call `.delete()` on every `Session` that is replaced, including temporary ones used for comparisons (use `try/finally`).

---

## 7. Specification: user interface

One page for desktop browsers, usable down to 1024 px wide. Two tabs: **Simulator** and **Compare**.

```text
┌ SPECULA   [Simulator] [Compare]          [sample program ▾] [forwarding ☑] [predictor ▾] [entries ▾] ┐
├ [Assemble] [Step] [Run / Pause] [Reset] [speed ▾]      cycle 12 · running · message ─────────────────┤
│ Program editor                │ Pipeline: IF  ID  EX  MEM  WB    (five stage cards)                   │
│  line numbers, errors,        │ What happened this cycle          (sentences)                         │
│  highlighted lines            │ Pipeline diagram                  (instructions × cycles)             │
├───────────────────────────────┼───────────────────────────────────────────────────────────────────────┤
│ Registers                     │ Memory                            │ Metrics and cycle breakdown       │
└───────────────────────────────┴───────────────────────────────────┴───────────────────────────────────┘
```

| Component | Requirements |
|---|---|
| `Toolbar` | Assemble, Step (one cycle), Run/Pause, Reset. Speeds: 2, 10, 60 cycles per second, and Maximum. Step and Run are disabled when nothing is loaded or the program has halted. |
| `ConfigBar` | Sample program, forwarding, predictor, table entries (1, 4, 16, 64, 256). Changing a processor option resets the simulation and says so. Entries is disabled for the two static predictors. |
| `ProgramEditor` | A `<textarea>` with a line-number column; no editor library. Errors are listed below with line numbers and mark the line. Colors the source lines now in each stage, using the listing. Editing marks the loaded program as out of date until Assemble. |
| `PipelineView` | One card per stage: pc, disassembly, and state. Bubbles say "bubble: data hazard", "bubble: branch or jump flush", or "empty: starting up". |
| `EventPanel` | One sentence per event, using the templates below. When there are no events: "No hazards this cycle." |
| `PipelineDiagram` | Rows are instructions by `seq`; columns are the last 32 cycles. A cell shows the stage name, with stall and flush marks. Hide slots past the end of the program unless one caused the halt. |
| `RegisterPanel` | All 32 registers with both names. Hex or signed decimal. Highlights registers changed by the last update. |
| `MemoryPanel` | 16 rows of 4 words from a chosen address. Quick buttons for data start and stack. Highlights changes. |
| `MetricsPanel` | Cycles, retired, CPI, IPC, accuracy, branches, mispredictions, and a stacked bar of completed / startup / data / flush cycles. Includes the note about WB counting from section 5.6. |
| `CompareTab` | Runs the assembled program in all 8 combinations of forwarding and predictor. Shows a table, a CPI bar chart, an accuracy bar chart, and a CSV download. |

**Event sentences** (fill in from event data; instructions are shown as `asm @ pc`):

| Event | Sentence |
|---|---|
| forward | `{reg} for {consumer} came directly from {producer} through the {from} path.` |
| stall, load_use | `{consumer} waits one cycle: {producer} is still loading {reg}.` |
| stall, raw | `{consumer} waits: {producer} has not written {reg} yet, and forwarding is off.` |
| branch | `{branch} was predicted {taken / not taken} and was {taken / not taken}: {correct / wrong}.` Add `Counter {before} → {after}.` when the states are not null. |
| flush, mispredict | `Wrong prediction: the two instructions behind it are discarded. Fetch continues at {target}.` |
| flush, jalr | `The jump target was only known in EX: two instructions are discarded. Fetch continues at {target}.` |
| halt | A plain sentence for each halt reason, with the address. |

Producers and consumers are found by `seq` in the history, then by `pc` in the listing.

**State** lives in one `useReducer` hook, `useSimulator`. Status values: `empty`, `ready`, `running`, `paused`, `halted`, `error`.
- Run uses `requestAnimationFrame`. At Maximum, call `step(20000)` per frame so the page stays responsive. Cancel the pending frame on pause, reset, load, option change and unmount.
- React StrictMode mounts twice in development. Cleanup must delete the session and cancel the frame.

**Appearance and accessibility**
- Stage colors, taken from the proposal's figures. ID and MEM are darkened so white text reaches a contrast of at least 4.5:1: IF `#B5501F`, ID `#A85522`, EX `#4A6B7C`, MEM `#557347`, WB `#7B6A8E`. Background `#FAF8F5`.
- IF and ID are similar, so always show the stage name. Never use color alone for a state: stalls also get a "stall" label and flushes a strikethrough.
- All controls work by keyboard, have visible focus, and have labels. Status messages use `aria-live="polite"`, but not while running.
- Addresses and instructions use a monospace font. Every panel has a text for its empty state.

---

## 8. Tasks

"Diff" means `wsl -d Ubuntu -- bash scripts/engine.sh diff ...`. The week numbers follow the proposal's schedule.

### Phase 0: foundation (week 1)

**T0.1 Prerequisites. The user does this**, because it needs their password:

```powershell
wsl -d Ubuntu -- sudo apt-get install -y cmake ninja-build
```

If apt cannot find the packages, run `sudo apt-get update` the same way first.
*Check:* `wsl -d Ubuntu -- cmake --version` prints a version.

**T0.2 Repository.** `git init -b main`. Create:
- `.gitattributes`: `* text=auto eol=lf`, plus `*.png binary`
- `.gitignore`: `node_modules/`, `dist/`, `__pycache__/`, `diff_fail.s`, `test-results/`, `playwright-report/`
- `CLAUDE.md`: section 1 of this file, the commands from section 3.4, and "the specification is PLAN.md"
- A short `README.md`

*Check:* `python reference/oracle.py selftest --count 50` prints `selftest ok`. `git ls-files --eol reference` shows `w/lf` for every file.

**T0.3 Native build.** Create the files in section 3.4 (the two scripts were syntax-checked, but the CMake files have not been run, because CMake was not installed), doctest, a `version()` function returning `"0.1.0"`, one unit test for it, and a CLI that prints it.
*Check:* `engine.sh test` reports 100% passed.

**T0.4 WebAssembly build.** Tell the user that `setup-wsl.sh` downloads the Emscripten SDK (over 1 GB on disk) and get their agreement. Expose `version()` through `wasm/bindings.cpp`, with a hand-written `specula.d.mts`.
*Check:* `engine.sh wasm` creates `web/src/engine/generated/specula.mjs`.

**T0.5 Web skeleton.** The whole path from C++ to browser must work before any simulator code exists. **This is the riskiest integration, and the Emscripten-to-Vite step was not tested while writing this plan.**
1. `npm create vite@latest web -- --template react-ts --no-interactive`
2. Add Tailwind (section 3.3), Recharts, Vitest, jsdom and Testing Library. Add scripts `test` (`vitest run`) and `typecheck` (`tsc -b`).
3. Show the engine version on the page. Add a Vitest test that loads the real module, starting with `// @vitest-environment node`.

*Check:* `npm run typecheck`, `npm test` and `npm run build` pass in `web/`. `npm run preview` shows `0.1.0` with no console errors. A build warning that the Node module `module` was externalized is expected.
*If the module does not load:* build two variants, one with `-sENVIRONMENT=web` for the app and one with `-sENVIRONMENT=node` for tests.

**T0.6 Continuous integration.** Create `.github/workflows/ci.yml` for Ubuntu:
- Job 1: install CMake and Ninja, run `engine.sh test`, then `asan` and `diff` as described below.
- Job 2: install Emscripten 5.0.7, rebuild the WebAssembly file, then in `web/` run `npm ci`, typecheck, test, build.

The oracle comparison (`diff`, and the one inside `asan`) cannot pass yet. Leave both out of the workflow until T1.3, then pass the furthest `--stage` and `--only` already implemented, and remove those limits after T3.2.
*Check:* the same commands pass locally. Ask before pushing.

### Phase 1: instructions and sequential execution (week 2)

**T1.1 Decoder, disassembler, ALU.** Section 4.2. Unit tests: every instruction; every immediate format with its most negative and most positive value; `sra` against `srl` on a negative number; `slt` against `sltu`; `sltiu` with −1; illegal `funct3` and `funct7`; the `reads` and `writes` table.

Fixed encodings to test:

| Instruction | Word | | Instruction | Word |
|---|---|---|---|---|
| `addi t0, t0, -1` | `fff28293` | | `sw ra, 4(sp)` | `00112223` |
| `sub s1, t0, t1` | `406284b3` | | `bne t0, zero, pc−8` | `fe029ce3` |
| `srai a7, t0, 1` | `4012d893` | | `jal ra, pc+8` | `008000ef` |
| `lw t0, 0(a0)` | `00052283` | | `jalr zero, 0(ra)` | `00008067` |

*Check:* unit tests pass.

**T1.2 Data memory.** Sections 4.1 and 4.3. Tests: little-endian order, sign and zero extension, storing a byte keeps its neighbors, misalignment reported before range, the first and last valid address for each size, and address `0xFFFFFFFC` (no overflow in the range check).
*Check:* unit tests pass.

**T1.3 Assembler and `specula asm`.** Section 4.4. Tests: every pseudo-instruction; `li` with 2047, 2048, −2048, −2049, `0x12345FFF`, `0x80000000`, `0xFFFFFFFF`; `#` inside a string; CRLF input; forward and backward labels; several errors at once.
*Check:* Diff `--stage asm` prints `diff ok`.

**T1.4 Interpreter and `specula run --sequential`.** One instruction at a time, using the shared `alu`, `branch_taken` and `DataMemory`.
*Check:* Diff `--stage sequential` prints `diff ok`. This covers the 16 programs, 21 edge cases (every halt reason is included), and 200 random programs.

### Phase 2: pipeline without forwarding (week 3)

**T2.1 Pipeline skeleton.** Slots, bubbles, the order of evaluation, fetch, halting, WB counters, trace output. Section 5.1, 5.2, 6.2.
*Check:* the trace of `01_no_hazard.s` matches the oracle exactly: 9 cycles.

**T2.2 Stalls, branch resolution and flushing,** with forwarding off and the `not_taken` predictor. Sections 5.2 and 5.3.
*Check:* Diff `--only off,not_taken` prints `diff ok`.

**T2.3 Lockstep unit test.** Run the pipeline and interpreter together in one test. Compare each completed instruction (`Commit`), then final registers, memory and halt reason. Also assert the three identities in section 5.6. Use programs written inside the test file.
*Check:* unit tests and `engine.sh asan --only off,not_taken` pass.

### Phase 3: forwarding, prediction, engine API (week 4)

**T3.1 Forwarding.** Section 5.3. Unit tests: both paths; EX/MEM chosen over MEM/WB when both match; nothing forwarded for `x0`; store data forwarded; load then store of the same register stalls once; no false stall from unused register fields (`lw t0` followed by `lui` or `jal` whose immediate bits look like `t0`).
*Check:* Diff `--only on,not_taken` prints `diff ok`.

**T3.2 Predictors.** Section 5.4. Unit tests: two-bit transitions and limits; table sizes 1 and 64; two addresses sharing an entry; reading the old state when the same branch is in IF and EX.
*Check:* Diff with no filter prints `diff ok`, with `--count 1000`.

**T3.3 Session, JSON and WebAssembly binding.** Sections 6.1 and 6.3. Unit tests: options apply only after reset; `step` after halting changes nothing; failed `load` keeps the previous program; strings with quotes and backslashes are escaped; `history` is limited to 512.
*Check:* unit tests and `engine.sh asan` pass.

**T3.4 Engine test from JavaScript.** Write `client.ts` and a Vitest test that runs all 16 programs in all 8 configurations through WebAssembly and compares them with `reference/golden.json`: listing, halt reason and pc, registers, nonzero memory, all metrics.
*Check:* `npm test` passes with 128 comparisons.

**Milestone:** every "must complete" item of the proposal now works, without an interface. Show the user before continuing.

### Phase 4: interface (week 5)

**T4.1 State hook.** `useSimulator`, tested with the real engine: load, step, run to halt, pause, reset, option change, assembly error, unmount while running.
**T4.2 Editor, toolbar, configuration.** Import the sample programs from `reference/programs` with `import.meta.glob(..., { query: "?raw", import: "default", eager: true })`. Allow that folder in Vite's `server.fs.allow`.
**T4.3 Registers, memory, metrics.**
**T4.4 Stage cards and event sentences.** Test every sentence template.
**T4.5 Pipeline diagram.** Test a stall, a flush and a halt.
**T4.6 Compare tab.**

*Check for each:* typecheck and tests pass, then open the page and use the new part.
*Check for the phase:* the six points below, performed in the browser.

1. `06_loop_sum.s`, default options, Run: 41 cycles, CPI 1.242, accuracy 80%, `a0` = 55.
2. Forwarding off, Run: 63 cycles.
3. `03_load_use.s`, step to cycle 5: ID shows a stall, and the panel names `t0` and the `lw`.
4. `12_wrong_path.s`: the flushed `sw` is marked in the diagram, and memory at `0x10000000` is still 7.
5. Type `addi t0, t0, 5000` and assemble: an error on that line, and the page keeps working.
6. `loop: j loop`, Maximum speed: the page stays responsive, Pause works, and it stops at 1,000,000 cycles.

### Phase 5: evaluation and delivery (week 6)

**T5.1 Experiments.** `scripts/run_experiments.py` runs the CLI for experiments E1 to E4 (section 9) and writes `docs/results/*.csv`.
*Check:* the values match section 9.

**T5.2 End-to-end test.** One Playwright test performing browser points 1, 3 and 5 above, against the production build. Ask before installing the browser it needs.
*Check:* `npx playwright test` passes.

**T5.3 Documents.** `ISA.md` (supported instructions, differences from GNU assembler), `ARCHITECTURE.md` (stages, timing rules, decisions, limitations), `RESULTS.md` (tables, charts and explanations), `USER_GUIDE.md`, and `README.md` with setup steps. The limitations must mention D6, D7, D11 and that the figures are simulated, not real processor speed.
*Check:* another person, or a fresh session, can build and run the project from `README.md` alone.

**T5.4 Final check.** Run in a fresh clone: `engine.sh test`, `asan`, `diff --count 2000`, `wasm`, then typecheck, test, build and Playwright. Update the coverage table in section 10 with evidence.

Only after T5.4, and only if the user wants it: appendix A.

### Splitting the work between three people

After phase 0: person A does T1.1, T1.2, T1.4 and the pipeline; person B does T1.3, predictors, CLI and experiments; person C builds the interface against recorded `Snapshot` JSON until T3.4. Agree on section 6 first. One model working alone should simply follow the task order.

---

## 9. Evaluation experiments and known answers

These values come from the oracle. Values are `cycles / data stalls / mispredictions`, with 64 table entries.

**Forwarding on**

| Program | Completed | not_taken | taken | one_bit | two_bit |
|---|---|---|---|---|---|
| `01_no_hazard.s` | 5 | 9 / 0 / 0 | 9 / 0 / 0 | 9 / 0 / 0 | 9 / 0 / 0 |
| `02_raw_chain.s` | 5 | 9 / 0 / 0 | 9 / 0 / 0 | 9 / 0 / 0 | 9 / 0 / 0 |
| `03_load_use.s` | 9 | 14 / 1 / 0 | 14 / 1 / 0 | 14 / 1 / 0 | 14 / 1 / 0 |
| `04_alu_all.s` | 29 | 33 / 0 / 0 | 33 / 0 / 0 | 33 / 0 / 0 | 33 / 0 / 0 |
| `05_memory_widths.s` | 17 | 21 / 0 / 0 | 21 / 0 / 0 | 21 / 0 / 0 | 21 / 0 / 0 |
| `06_loop_sum.s` | 33 | 55 / 0 / 9 | 39 / 0 / 1 | 41 / 0 / 2 | 41 / 0 / 2 |
| `07_nested_loop.s` | 183 | 285 / 0 / 49 | 209 / 0 / 11 | 231 / 0 / 22 | 213 / 0 / 13 |
| `08_alternating.s` | 93 | 155 / 0 / 29 | 119 / 0 / 11 | 141 / 0 / 22 | 141 / 0 / 22 |
| `09_call_return.s` | 111 | 147 / 0 / 11 | 141 / 0 / 8 | 143 / 0 / 9 | 139 / 0 / 7 |
| `10_bubble_sort.s` | 228 | 342 / 28 / 41 | 304 / 28 / 22 | 322 / 28 / 31 | 310 / 28 / 25 |
| `11_strlen.s` | 67 | 89 / 16 / 1 | 117 / 16 / 15 | 89 / 16 / 1 | 89 / 16 / 1 |
| `12_wrong_path.s` | 8 | 14 / 0 / 1 | 14 / 0 / 1 | 14 / 0 / 1 | 14 / 0 / 1 |
| `13_fault_misaligned.s` | 4 | 9 / 0 / 0 | 9 / 0 / 0 | 9 / 0 / 0 | 9 / 0 / 0 |
| `14_fault_illegal.s` | 1 | 6 / 0 / 0 | 6 / 0 / 0 | 6 / 0 / 0 | 6 / 0 / 0 |
| `15_fall_off_end.s` | 2 | 7 / 0 / 0 | 7 / 0 / 0 | 7 / 0 / 0 | 7 / 0 / 0 |
| `16_branch_alias.s` | 124 | 190 / 0 / 31 | 188 / 0 / 30 | 246 / 0 / 59 | 190 / 0 / 31 |

**Forwarding off**

| Program | Completed | not_taken | taken | one_bit | two_bit |
|---|---|---|---|---|---|
| `01_no_hazard.s` | 5 | 9 / 0 / 0 | 9 / 0 / 0 | 9 / 0 / 0 | 9 / 0 / 0 |
| `02_raw_chain.s` | 5 | 15 / 6 / 0 | 15 / 6 / 0 | 15 / 6 / 0 | 15 / 6 / 0 |
| `03_load_use.s` | 9 | 22 / 9 / 0 | 22 / 9 / 0 | 22 / 9 / 0 | 22 / 9 / 0 |
| `04_alu_all.s` | 29 | 39 / 6 / 0 | 39 / 6 / 0 | 39 / 6 / 0 | 39 / 6 / 0 |
| `05_memory_widths.s` | 17 | 31 / 10 / 0 | 31 / 10 / 0 | 31 / 10 / 0 | 31 / 10 / 0 |
| `06_loop_sum.s` | 33 | 77 / 22 / 9 | 61 / 22 / 1 | 63 / 22 / 2 | 63 / 22 / 2 |
| `07_nested_loop.s` | 183 | 415 / 130 / 49 | 339 / 130 / 11 | 361 / 130 / 22 | 343 / 130 / 13 |
| `08_alternating.s` | 93 | 236 / 81 / 29 | 200 / 81 / 11 | 222 / 81 / 22 | 222 / 81 / 22 |
| `09_call_return.s` | 111 | 208 / 61 / 11 | 202 / 61 / 8 | 204 / 61 / 9 | 200 / 61 / 7 |
| `10_bubble_sort.s` | 228 | 450 / 136 / 41 | 412 / 136 / 22 | 430 / 136 / 31 | 418 / 136 / 25 |
| `11_strlen.s` | 67 | 126 / 53 / 1 | 154 / 53 / 15 | 126 / 53 / 1 | 126 / 53 / 1 |
| `12_wrong_path.s` | 8 | 18 / 4 / 1 | 18 / 4 / 1 | 18 / 4 / 1 | 18 / 4 / 1 |
| `13_fault_misaligned.s` | 4 | 13 / 4 / 0 | 13 / 4 / 0 | 13 / 4 / 0 | 13 / 4 / 0 |
| `14_fault_illegal.s` | 1 | 6 / 0 / 0 | 6 / 0 / 0 | 6 / 0 / 0 | 6 / 0 / 0 |
| `15_fall_off_end.s` | 2 | 9 / 2 / 0 | 9 / 2 / 0 | 9 / 2 / 0 | 9 / 2 / 0 |
| `16_branch_alias.s` | 124 | 254 / 64 / 31 | 252 / 64 / 30 | 310 / 64 / 59 | 254 / 64 / 31 |

| Experiment | Question | Programs | What to report |
|---|---|---|---|
| E1 | What does forwarding save? | 02, 03, 06, 10 with `two_bit`, on and off | Cycles, CPI, data stalls. The speedup is the ratio of cycles. |
| E2 | Which predictor suits which branch pattern? | 06, 07, 08, 10, 11 with forwarding on, all predictors | Accuracy, mispredictions, flush cycles |
| E3 | What happens when branches share a table entry? | 16 with `one_bit` and `two_bit`, 64 and 128 entries | Mispredictions |
| E4 | Where do the cycles go? | 10 in all 8 configurations | Stacked bar: completed, startup, data, flush |

For E3, the oracle gives `one_bit`: 59 mispredictions with 64 entries and 2 with 128; `two_bit`: 31 and 2.

**Do not overstate the results.** The data contradicts some common claims:
- `two_bit` is not always best. On `06_loop_sum.s` it equals `one_bit` and loses to `taken`, because its counters start at "weakly not taken" and the loop is short. On `08_alternating.s` it equals `one_bit`.
- `taken` wins on loops that branch backward and is the worst choice on `11_strlen.s`, where the exit test is almost never taken.
- `two_bit` clearly beats `one_bit` on `07_nested_loop.s`, the case it was designed for.

---

## 10. Coverage, risks and cut order

### 10.1 Proposal coverage

| Proposal item | Priority there | Specified in | Built in | Proved by | Status, checked 2026-12-20 |
|---|---|---|---|---|---|
| RV32I subset execution (4.1) | Must | 4.1–4.3 | T1.1, T1.2, T1.4 | Diff, sequential stage | Done: `diff` and unit tests pass |
| Assembly input (4.6) | Implied | 4.4 | T1.3 | Diff, asm stage | Done: `diff --stage asm` passes |
| Five-stage pipeline, cycle stepping (4.2) | Must | 5.1, 5.2 | T2.1, T2.2 | Trace comparison | Done: traces match on 2,000 random programs |
| Hazard detection, stalls, flushing, forwarding (4.3) | Must | 5.2, 5.3 | T2.2, T3.1 | Trace comparison, unit tests | Done: traces match; unit tests pass |
| Reason shown for each stall or flush (4.3) | Must | 6.3, 7 | T3.3, T4.4 | Sentence tests | Done: sentence tests and browser test pass |
| At least two predictors; all four (4.4) | Must; should | 5.4 | T3.2 | Diff, 8 configurations | Done: all four, `diff` in 8 configurations |
| Performance metrics (7) | Must | 5.6 | T2.1, T3.3 | Identities, golden values | Done: identities tested; 128 golden comparisons pass |
| Register, memory, pipeline views (4.6) | Should | 7 | T4.3–T4.5 | Browser checks | Done: component tests and browser checks |
| Charts and repeatable comparisons (4.6, 7) | Should | 7, 9 | T4.6, T5.1 | Section 9 values | Done: Compare tab; values match section 9 |
| Test programs and experiments (8) | Expected | 9 | T5.1 | CSV files | Done: `docs/results/` matches section 9 |
| Documentation and limitations (6) | Expected | 2 | T5.3 | Fresh-clone build | Done: `docs/`; README followed in a fresh clone |
| Out-of-order model (4.5) | Stretch | A | After T5.4 | Appendix A | Not built (optional) |
| Cache simulation (9) | Optional | Not planned | | | Not built (out of scope) |

### 10.2 Risks

| Risk | Response |
|---|---|
| WebAssembly does not load through Vite or Vitest | Proved in T0.5, before other work; fallback given there |
| Pipeline is subtly wrong but looks right | Cycle-by-cycle comparison with the oracle, random programs, accounting identities |
| The oracle itself is wrong | Its encodings were compared with LLVM's output, and its cycle counts with a second method that uses no pipeline registers. Report any disagreement with section 4 or 5; do not work around it. |
| Interface shows something the engine did not do | Rule 10: all facts come from engine events |
| Time runs out | Cut in this order: CSV download, `history` beyond 32 cycles, editor line coloring, Playwright. Never cut phases 1 to 3, the event sentences, or T5.3. |

---

## Appendix A. Optional out-of-order model

Start only after T5.4 passes. Keep it in separate files (`ooo.hpp`, `ooo.cpp`, its own tab) and do not change the pipeline.

- **Smallest useful design:** dispatch, start and complete at most one instruction per cycle; 4 arithmetic and 2 memory reservation stations; one result bus; an 8-entry reorder buffer whose entry numbers also serve as register renaming.
- **Keep it simple:** stop dispatching at a branch or `jalr` until it resolves, so no wrong-path recovery is needed. Loads wait until older stores have completed. Stores write memory, and faults take effect, only when they leave the reorder buffer.
- **Latencies must be adjustable** (arithmetic 1, load 4). With one instruction per cycle and one-cycle loads there is nothing to gain, and the comparison would look broken.
- **Fair comparison:** give the model a switch between starting the oldest instruction only and starting any ready one. Compare those two modes. Do not compare its cycles with the five-stage pipeline, whose latencies differ.
- **Checks:** instructions complete in program order and match the interpreter exactly on all sample programs and 1,000 random ones; the number of dispatched instructions equals the number completed plus at most one faulting instruction; a hand-worked 6-instruction example with a slow load shows a later independent instruction starting first.
