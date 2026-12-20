# Instruction set and assembler

SPECULA runs a subset of RV32I: 37 computational, memory and control instructions, plus `ecall` and `ebreak`.

## Instructions

| Group | Instructions |
|---|---|
| Register arithmetic | `add sub sll slt sltu xor srl sra or and` |
| Immediate arithmetic | `addi slti sltiu xori ori andi slli srli srai` |
| Loads and stores | `lb lh lw lbu lhu sb sh sw` |
| Branches | `beq bne blt bge bltu bgeu` |
| Upper immediate | `lui auipc` |
| Jumps | `jal jalr` |
| End the program | `ecall ebreak` |

Not supported: `fence`, CSR instructions, multiply and divide, compressed instructions. Any other bit pattern is an illegal instruction.

## Pseudo-instructions

`nop mv not neg seqz snez sltz sgtz beqz bnez bltz bgez blez bgtz bgt ble bgtu bleu j jal call jr jalr ret li la`

## Directives

| Directive | Meaning |
|---|---|
| `.text`, `.data` | Switch section. A program starts in `.text`. |
| `.word`, `.half`, `.byte` | Integers. `.word` also takes labels. |
| `.asciz`, `.string` | One string and a zero byte |
| `.space`, `.zero` | N zero bytes |
| `.align n` | Pad to a multiple of 2ⁿ, n from 0 to 12 |
| `.globl`, `.global` | Accepted and ignored |

## Syntax

- One statement per line. Comments start with `#` or `//`.
- Labels are case-sensitive. Mnemonics, directives and registers are not.
- Registers: `x0` to `x31`, the ABI names, and `fp`.
- Integers: decimal, `0x`, `0b`, an optional sign, or a character such as `'A'`.
- Memory operands: `offset(register)` or `(register)`.

## Memory and how a program ends

Code starts at `0x00000000` and data at `0x10000000`, each up to 64 KiB. Loads and stores reach only data. `sp` starts at `0x10010000`; every other register starts at 0.

A program ends at `ecall` or `ebreak`, by running past its last instruction, at a fault (illegal instruction, misaligned or out-of-range access, bad jump target) or at the cycle limit (1,000,000). Faults are precise: nothing after the faulting instruction takes effect.

## Differences from the GNU assembler

- Only the instructions and directives above.
- No `%hi`, `%lo`, macros or expressions.
- Branch and jump targets must be labels, not numbers.
- Data is never aligned automatically: a misaligned `.word` or `.half` is an error. Use `.align`.
- A leading zero does not mean octal: `010` is ten.
- `la` is always `lui` + `addi` with an absolute address. `call` is always one `jal`. There is no linker or relaxation.
- `lui` and `auipc` take 0 to `0xFFFFF`.
- `.word` in `.text` places a raw instruction word.
- At most one error is reported per line.
