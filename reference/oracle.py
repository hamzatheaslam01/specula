#!/usr/bin/env python3
"""SPECULA reference oracle (Python 3.10+, standard library only).

An independent, executable version of PLAN.md sections 4-6. It exists to test the
C++ engine: it is NOT part of the shipped product and must not be translated line
by line into C++ (two copies of one bug would agree with each other).

  python oracle.py asm FILE.s               listing and symbols, or the assembly errors
  python oracle.py run FILE.s [--predictor P] [--forwarding on|off] [--entries N]
                              [--trace | --json] [--sequential]
  python oracle.py selftest                 check the oracle against itself
  python oracle.py golden                   rewrite golden.json from programs/*.s
  python oracle.py gen --seed N             print a random terminating program
  python oracle.py diff --cli PATH [--stage asm|sequential|pipeline] [--only off,not_taken]
                        [--count N] [--seed N]   compare a C++ CLI with the oracle
"""
import argparse, json, os, random, re, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
M32 = 0xFFFFFFFF
TEXT_BASE, TEXT_SIZE = 0x00000000, 0x10000
DATA_BASE, DATA_SIZE = 0x10000000, 0x10000
SP_INIT = DATA_BASE + DATA_SIZE
MAX_CYCLES = 1_000_000
PREDICTORS = ("not_taken", "taken", "one_bit", "two_bit")

ABI = ("zero ra sp gp tp t0 t1 t2 s0 s1 a0 a1 a2 a3 a4 a5 a6 a7 "
       "s2 s3 s4 s5 s6 s7 s8 s9 s10 s11 t3 t4 t5 t6").split()
REG = {f"x{i}": i for i in range(32)} | {n: i for i, n in enumerate(ABI)} | {"fp": 8}

R_OPS = {"add": (0, 0), "sub": (0, 32), "sll": (1, 0), "slt": (2, 0), "sltu": (3, 0),
         "xor": (4, 0), "srl": (5, 0), "sra": (5, 32), "or": (6, 0), "and": (7, 0)}
I_OPS = {"addi": 0, "slti": 2, "sltiu": 3, "xori": 4, "ori": 6, "andi": 7}
SH_OPS = {"slli": (1, 0), "srli": (5, 0), "srai": (5, 32)}
LOADS = {"lb": 0, "lh": 1, "lw": 2, "lbu": 4, "lhu": 5}
STORES = {"sb": 0, "sh": 1, "sw": 2}
BRANCHES = {"beq": 0, "bne": 1, "blt": 4, "bge": 5, "bltu": 6, "bgeu": 7}
SWAPPED = {"bgt": "blt", "ble": "bge", "bgtu": "bltu", "bleu": "bgeu"}
ZERO_BR = {"beqz": ("beq", 0), "bnez": ("bne", 0), "bltz": ("blt", 0), "bgez": ("bge", 0),
           "blez": ("bge", 1), "bgtz": ("blt", 1)}          # 1 = zero goes first


def sx(v, bits):
    v &= (1 << bits) - 1
    return v - (1 << bits) if v >> (bits - 1) else v


# ------------------------------------------------------------------ assembler
class AsmError(Exception):
    def __init__(self, code, msg=""):
        super().__init__(f"{code}: {msg}")
        self.code, self.msg = code, msg


ESC = {"n": 10, "t": 9, "r": 13, "0": 0, "\\": 92, "'": 39, '"': 34}
LABEL = re.compile(r"\s*([A-Za-z_.$][\w.$]*)\s*:")
NAME = re.compile(r"[A-Za-z_.$][\w.$]*\Z")


def strip_comment(s):
    q, i = None, 0
    while i < len(s):
        c = s[i]
        if q:
            if c == "\\":
                i += 1
            elif c == q:
                q = None
        elif c in "\"'":
            q = c
        elif c == "#" or s.startswith("//", i):
            return s[:i]
        i += 1
    return s


def split_ops(s):
    out, cur, q, i = [], "", None, 0
    if not s.strip():
        return []
    while i < len(s):
        c = s[i]
        if q:
            cur += c
            if c == "\\" and i + 1 < len(s):
                i += 1
                cur += s[i]
            elif c == q:
                q = None
        elif c == ",":
            out.append(cur.strip())
            cur = ""
        else:
            if c in "\"'":
                q = c
            cur += c
        i += 1
    out.append(cur.strip())
    if any(not o for o in out):
        raise AsmError("E_SYNTAX", "empty operand")
    return out


def integer(s):
    m = re.fullmatch(r"([+-]?)(0[xX][0-9a-fA-F]+|0[bB][01]+|[0-9]+)", s)
    if m:
        t = m[2].lower()
        v = int(t, 16) if t.startswith("0x") else int(t, 2) if t.startswith("0b") else int(t, 10)
        return -v if m[1] == "-" else v
    m = re.fullmatch(r"'(\\(.)|[^\\'])'", s)
    if m:
        if m[2] is None:
            return ord(m[1])
        if m[2] in ESC:
            return ESC[m[2]]
    raise AsmError("E_BAD_IMMEDIATE", s)


def ranged(v, lo, hi):
    if not lo <= v <= hi:
        raise AsmError("E_IMM_RANGE", f"{v} not in [{lo}, {hi}]")
    return v


def reg(s):
    if s.lower() not in REG:
        raise AsmError("E_BAD_REGISTER", s)
    return REG[s.lower()]


def string_bytes(s):
    if len(s) < 2 or s[0] != '"' or s[-1] != '"':
        raise AsmError("E_SYNTAX", "expected a string")
    out, i, body = bytearray(), 0, s[1:-1]
    while i < len(body):
        c = body[i]
        if c == "\\":
            i += 1
            if i >= len(body) or body[i] not in ESC:
                raise AsmError("E_SYNTAX", "bad escape")
            out.append(ESC[body[i]])
        elif c == '"':
            raise AsmError("E_SYNTAX", "unexpected quote")
        else:
            out += c.encode("utf-8")
        i += 1
    return bytes(out)


def enc_r(op, f3, f7, rd, a, b): return f7 << 25 | b << 20 | a << 15 | f3 << 12 | rd << 7 | op
def enc_i(op, f3, rd, a, imm): return (imm & 0xFFF) << 20 | a << 15 | f3 << 12 | rd << 7 | op
def enc_s(f3, a, b, imm):
    return (imm >> 5 & 0x7F) << 25 | b << 20 | a << 15 | f3 << 12 | (imm & 31) << 7 | 0x23
def enc_b(f3, a, b, o):
    return ((o >> 12 & 1) << 31 | (o >> 5 & 63) << 25 | b << 20 | a << 15 | f3 << 12
            | (o >> 1 & 15) << 8 | (o >> 11 & 1) << 7 | 0x63)
def enc_u(op, rd, imm20): return (imm20 & 0xFFFFF) << 12 | rd << 7 | op
def enc_j(rd, o):
    return ((o >> 20 & 1) << 31 | (o >> 1 & 0x3FF) << 21 | (o >> 11 & 1) << 20
            | (o >> 12 & 255) << 12 | rd << 7 | 0x6F)


def hi_lo(v):
    """Split so that (hi << 12) + sign_extend(lo) == v (mod 2^32)."""
    lo = sx(v, 12)
    return ((v - lo) >> 12) & 0xFFFFF, lo


def need(ops, *counts):
    if len(ops) not in counts:
        raise AsmError("E_OPERAND_COUNT", f"got {len(ops)}")


def mem_operand(s):
    m = re.fullmatch(r"(.*?)\(\s*([^()]*?)\s*\)", s)
    if not m:
        raise AsmError("E_SYNTAX", "expected offset(register)")
    off = integer(m[1].strip()) if m[1].strip() else 0
    return ranged(off, -2048, 2047), reg(m[2])


def insn_size(mn, ops):
    if mn == "la":
        return 8
    if mn == "li":
        need(ops, 2)
        v = ranged(integer(ops[1]), -(1 << 31), M32)
        s = sx(v, 32)
        return 4 if -2048 <= s <= 2047 or (s & 0xFFF) == 0 else 8
    return 4


def encode(mn, ops, pc, sym):
    def label(s):
        if not NAME.match(s):
            raise AsmError("E_SYNTAX", "expected a label")
        if s not in sym:
            raise AsmError("E_UNDEFINED_LABEL", s)
        return sym[s]

    def rel(s, bits):
        o = label(s) - pc
        if o % 4 or not -(1 << (bits - 1)) <= o < (1 << (bits - 1)):
            raise AsmError("E_BRANCH_RANGE", str(o))
        return o

    if mn in R_OPS:
        need(ops, 3); f3, f7 = R_OPS[mn]
        return [enc_r(0x33, f3, f7, *(reg(o) for o in ops))]
    if mn in I_OPS:
        need(ops, 3)
        return [enc_i(0x13, I_OPS[mn], reg(ops[0]), reg(ops[1]), ranged(integer(ops[2]), -2048, 2047))]
    if mn in SH_OPS:
        need(ops, 3); f3, f7 = SH_OPS[mn]
        return [enc_r(0x13, f3, f7, reg(ops[0]), reg(ops[1]), ranged(integer(ops[2]), 0, 31))]
    if mn in LOADS:
        need(ops, 2); rd = reg(ops[0]); off, a = mem_operand(ops[1])
        return [enc_i(0x03, LOADS[mn], rd, a, off)]
    if mn in STORES:
        need(ops, 2); b = reg(ops[0]); off, a = mem_operand(ops[1])
        return [enc_s(STORES[mn], a, b, off)]
    if mn in BRANCHES:
        need(ops, 3)
        return [enc_b(BRANCHES[mn], reg(ops[0]), reg(ops[1]), rel(ops[2], 13))]
    if mn in SWAPPED:
        need(ops, 3)
        return [enc_b(BRANCHES[SWAPPED[mn]], reg(ops[1]), reg(ops[0]), rel(ops[2], 13))]
    if mn in ZERO_BR:
        need(ops, 2); base, first = ZERO_BR[mn]; r = reg(ops[0])
        return [enc_b(BRANCHES[base], 0 if first else r, r if first else 0, rel(ops[1], 13))]
    if mn in ("lui", "auipc"):
        need(ops, 2)
        return [enc_u(0x37 if mn == "lui" else 0x17, reg(ops[0]), ranged(integer(ops[1]), 0, 0xFFFFF))]
    if mn == "jal":
        need(ops, 1, 2)
        return [enc_j(1 if len(ops) == 1 else reg(ops[0]), rel(ops[-1], 21))]
    if mn in ("j", "call"):
        need(ops, 1)
        return [enc_j(0 if mn == "j" else 1, rel(ops[0], 21))]
    if mn == "jalr":
        need(ops, 1, 2)
        if len(ops) == 1:
            return [enc_i(0x67, 0, 1, reg(ops[0]), 0)]
        rd = reg(ops[0]); off, a = mem_operand(ops[1])
        return [enc_i(0x67, 0, rd, a, off)]
    if mn == "jr":
        need(ops, 1)
        return [enc_i(0x67, 0, 0, reg(ops[0]), 0)]
    if mn in ("ret", "nop", "ecall", "ebreak"):
        need(ops, 0)
        return [{"ret": 0x00008067, "nop": 0x13, "ecall": 0x73, "ebreak": 0x100073}[mn]]
    if mn in ("mv", "not", "neg", "seqz", "snez", "sltz", "sgtz"):
        need(ops, 2); d, s = reg(ops[0]), reg(ops[1])
        return [{"mv": enc_i(0x13, 0, d, s, 0), "not": enc_i(0x13, 4, d, s, -1),
                 "neg": enc_r(0x33, 0, 32, d, 0, s), "seqz": enc_i(0x13, 3, d, s, 1),
                 "snez": enc_r(0x33, 3, 0, d, 0, s), "sltz": enc_r(0x33, 2, 0, d, s, 0),
                 "sgtz": enc_r(0x33, 2, 0, d, 0, s)}[mn]]
    if mn == "li":
        d = reg(ops[0]); v = sx(integer(ops[1]), 32)
        if -2048 <= v <= 2047:
            return [enc_i(0x13, 0, d, 0, v)]
        h, l = hi_lo(v)
        return [enc_u(0x37, d, h)] + ([enc_i(0x13, 0, d, d, l)] if l else [])
    if mn == "la":
        need(ops, 2); d = reg(ops[0]); h, l = hi_lo(label(ops[1]))
        return [enc_u(0x37, d, h), enc_i(0x13, 0, d, d, l)]
    raise AsmError("E_UNKNOWN_MNEMONIC", mn)


KNOWN = (set(R_OPS) | set(I_OPS) | set(SH_OPS) | set(LOADS) | set(STORES) | set(BRANCHES)
         | set(SWAPPED) | set(ZERO_BR)
         | set("lui auipc jal jalr j jr call ret nop ecall ebreak mv not neg seqz snez sltz sgtz li la".split()))


class Program:
    def __init__(self):
        self.words, self.lines, self.data, self.symbols, self.errors = [], [], bytearray(), {}, []


def assemble(src):
    """Two passes. Returns Program; if .errors is non-empty nothing else is valid."""
    p, items, section, text_at, data_at = Program(), [], "text", 0, 0
    bad = {}

    def fail(line, e):
        bad.setdefault(line, e.code)                       # one error per line

    for n, raw in enumerate(src.replace("\r\n", "\n").split("\n"), 1):
        s = strip_comment(raw)
        try:
            while (m := LABEL.match(s)):
                if m[1] in p.symbols:
                    raise AsmError("E_DUPLICATE_LABEL", m[1])
                p.symbols[m[1]] = TEXT_BASE + text_at if section == "text" else DATA_BASE + data_at
                s = s[m.end():]
            s = s.strip()
            if not s:
                continue
            head, _, rest = s.replace("\t", " ").partition(" ") if '"' not in s else \
                (lambda a: (a[0], "", a[1] if len(a) > 1 else ""))(s.split(None, 1))
            mn = head.lower()
            ops = split_ops(rest)
            if not mn.startswith("."):
                if mn not in KNOWN:
                    raise AsmError("E_UNKNOWN_MNEMONIC", mn)
                if section != "text":
                    raise AsmError("E_WRONG_SECTION", mn)
                size = insn_size(mn, ops)
                items.append((n, "insn", text_at, mn, ops))
                text_at += size
            elif mn in (".text", ".data"):
                need(ops, 0)
                section = mn[1:]
            elif mn in (".globl", ".global"):
                need(ops, 1)
            elif mn == ".word" and section == "text":
                if not ops:
                    raise AsmError("E_OPERAND_COUNT")
                items.append((n, "tword", text_at, mn, ops))
                text_at += 4 * len(ops)
            elif mn in (".word", ".half", ".byte", ".asciz", ".string", ".space", ".zero", ".align"):
                if section != "data":
                    raise AsmError("E_WRONG_SECTION", mn)
                if mn in (".word", ".half", ".byte"):
                    if not ops:
                        raise AsmError("E_OPERAND_COUNT")
                    w = {".word": 4, ".half": 2, ".byte": 1}[mn]
                    if data_at % w:
                        raise AsmError("E_MISALIGNED_DATA", "use .align")
                    items.append((n, "data", data_at, mn, ops))
                    data_at += w * len(ops)
                elif mn in (".asciz", ".string"):
                    need(ops, 1)
                    b = string_bytes(ops[0]) + b"\0"
                    items.append((n, "bytes", data_at, mn, b))
                    data_at += len(b)
                elif mn == ".align":
                    need(ops, 1)
                    k = 1 << ranged(integer(ops[0]), 0, 12)
                    data_at += -data_at % k
                else:
                    need(ops, 1)
                    data_at += ranged(integer(ops[0]), 0, DATA_SIZE)
            else:
                raise AsmError("E_UNKNOWN_DIRECTIVE", mn)
            if text_at > TEXT_SIZE or data_at > DATA_SIZE:
                raise AsmError("E_TOO_LARGE")
        except AsmError as e:
            fail(n, e)

    p.data = bytearray(data_at)
    for n, kind, at, mn, ops in items:
        if n in bad:
            continue
        try:
            if kind == "insn":
                ws = encode(mn, ops, TEXT_BASE + at, p.symbols)
                p.words += ws
                p.lines += [n] * len(ws)
            elif kind == "bytes":
                p.data[at:at + len(ops)] = ops
            else:
                w, lo = {".word": (4, -(1 << 31)), ".half": (2, -(1 << 15)), ".byte": (1, -128)}[mn]
                for i, o in enumerate(ops):
                    if w == 4 and NAME.match(o):
                        if o not in p.symbols:
                            raise AsmError("E_UNDEFINED_LABEL", o)
                        v = p.symbols[o]
                    else:
                        v = ranged(integer(o), lo, (1 << 8 * w) - 1)
                    v &= (1 << 8 * w) - 1
                    if kind == "tword":
                        p.words.append(v)
                        p.lines.append(n)
                    else:
                        p.data[at + i * w:at + i * w + w] = v.to_bytes(w, "little")
        except AsmError as e:
            fail(n, e)
    p.errors = sorted(bad.items())
    return p


# -------------------------------------------------------------------- decoder
class Insn:
    """op is the mnemonic or None when illegal. srcs lists (name, reg) actually read."""
    __slots__ = ("op", "kind", "rd", "rs1", "rs2", "imm", "srcs", "writes")


def decode(w):
    d = Insn()
    op, f3, f7 = w & 0x7F, w >> 12 & 7, w >> 25
    d.rd, d.rs1, d.rs2 = w >> 7 & 31, w >> 15 & 31, w >> 20 & 31
    d.op, d.kind, d.imm, reads, writes = None, "illegal", 0, "", False
    inv = lambda t, k: next((m for m, v in t.items() if v == k), None)
    if op == 0x33:
        d.op, d.kind, reads, writes = inv(R_OPS, (f3, f7)), "r", "12", True
    elif op == 0x13 and f3 in (1, 5):
        d.op, d.kind, d.imm, reads, writes = inv(SH_OPS, (f3, f7)), "i", d.rs2, "1", True
    elif op == 0x13:
        d.op, d.kind, d.imm, reads, writes = inv(I_OPS, f3), "i", sx(w >> 20, 12), "1", True
    elif op == 0x03:
        d.op, d.kind, d.imm, reads, writes = inv(LOADS, f3), "load", sx(w >> 20, 12), "1", True
    elif op == 0x23:
        d.op, d.kind, d.imm, reads = inv(STORES, f3), "store", sx(f7 << 5 | d.rd, 12), "12"
    elif op == 0x63:
        d.imm = sx((w >> 31) << 12 | (w >> 7 & 1) << 11 | (w >> 25 & 63) << 5 | (w >> 8 & 15) << 1, 13)
        d.op, d.kind, reads = inv(BRANCHES, f3), "branch", "12"
    elif op in (0x37, 0x17):
        d.op, d.kind, d.imm, writes = ("lui" if op == 0x37 else "auipc"), "u", w & 0xFFFFF000, True
    elif op == 0x6F:
        d.imm = sx((w >> 31) << 20 | (w >> 12 & 255) << 12 | (w >> 20 & 1) << 11 | (w >> 21 & 0x3FF) << 1, 21)
        d.op, d.kind, writes = "jal", "jal", True
    elif op == 0x67 and f3 == 0:
        d.op, d.kind, d.imm, reads, writes = "jalr", "jalr", sx(w >> 20, 12), "1", True
    elif w in (0x73, 0x100073):
        d.op, d.kind = ("ecall" if w == 0x73 else "ebreak"), "halt"
    if d.op is None:
        d.kind, reads, writes = "illegal", "", False
    d.srcs = [(n, r) for n, r in (("rs1", d.rs1), ("rs2", d.rs2)) if n[2] in reads and r]
    d.writes = writes and d.rd != 0
    return d


def disasm(w, pc):
    d, r = decode(w), ABI
    k = d.kind
    if k == "illegal": return f".word 0x{w:08x}"
    if k == "r": return f"{d.op} {r[d.rd]}, {r[d.rs1]}, {r[d.rs2]}"
    if k == "i": return f"{d.op} {r[d.rd]}, {r[d.rs1]}, {d.imm}"
    if k in ("load", "jalr"): return f"{d.op} {r[d.rd]}, {d.imm}({r[d.rs1]})"
    if k == "store": return f"{d.op} {r[d.rs2]}, {d.imm}({r[d.rs1]})"
    if k == "branch": return f"{d.op} {r[d.rs1]}, {r[d.rs2]}, 0x{(pc + d.imm) & M32:x}"
    if k == "u": return f"{d.op} {r[d.rd]}, 0x{d.imm >> 12:x}"
    if k == "jal": return f"jal {r[d.rd]}, 0x{(pc + d.imm) & M32:x}"
    return d.op


# ------------------------------------------------- shared instruction semantics
def alu(op, a, b):
    op = {"addi": "add", "slti": "slt", "sltiu": "sltu", "xori": "xor", "ori": "or",
          "andi": "and", "slli": "sll", "srli": "srl", "srai": "sra"}.get(op, op)
    return {"add": lambda: a + b, "sub": lambda: a - b, "sll": lambda: a << (b & 31),
            "slt": lambda: int(sx(a, 32) < sx(b, 32)), "sltu": lambda: int(a < b),
            "xor": lambda: a ^ b, "srl": lambda: a >> (b & 31),
            "sra": lambda: sx(a, 32) >> (b & 31), "or": lambda: a | b, "and": lambda: a & b}[op]() & M32


def taken(op, a, b):
    sa, sb = sx(a, 32), sx(b, 32)
    return {"beq": a == b, "bne": a != b, "blt": sa < sb, "bge": sa >= sb, "bltu": a < b, "bgeu": a >= b}[op]


SIZE = {"lb": 1, "lbu": 1, "sb": 1, "lh": 2, "lhu": 2, "sh": 2, "lw": 4, "sw": 4}


def mem_fault(op, addr):
    k = "load" if op[0] == "l" else "store"
    if addr % SIZE[op]:
        return k + "_address_misaligned"
    if not DATA_BASE <= addr <= DATA_BASE + DATA_SIZE - SIZE[op]:
        return k + "_access_fault"
    return None


def load(mem, op, addr):
    o = addr - DATA_BASE
    v = int.from_bytes(mem[o:o + SIZE[op]], "little")
    return (sx(v, 8 * SIZE[op]) if op in ("lb", "lh") else v) & M32


def store(mem, op, addr, v):
    o, n = addr - DATA_BASE, SIZE[op]
    mem[o:o + n] = (v & ((1 << 8 * n) - 1)).to_bytes(n, "little")


def fetch_fault(prog, pc):
    end = TEXT_BASE + 4 * len(prog.words)
    if TEXT_BASE <= pc < end:
        return None
    return "end_of_program" if pc == end else "fetch_access_fault"


def fresh_state(prog):
    mem = bytearray(DATA_SIZE)
    mem[:len(prog.data)] = prog.data
    regs = [0] * 32
    regs[2] = SP_INIT
    return regs, mem


# ------------------------------------------------------- sequential interpreter
def interpret(prog, max_steps=MAX_CYCLES):
    """One instruction at a time. commits = [(pc, rd or None, value, store or None)]."""
    regs, mem = fresh_state(prog)
    pc, commits, outcomes = TEXT_BASE, [], []
    while True:
        if len(commits) >= max_steps:
            return regs, mem, "cycle_limit", pc, commits, outcomes
        why = fetch_fault(prog, pc)
        if why:
            return regs, mem, why, pc, commits, outcomes
        d = decode(prog.words[(pc - TEXT_BASE) // 4])
        a, b, nxt, val, st, br = regs[d.rs1], regs[d.rs2], (pc + 4) & M32, None, None, None
        if d.kind == "illegal": why = "illegal_instruction"
        elif d.kind == "r": val = alu(d.op, a, b)
        elif d.kind == "i": val = alu(d.op, a, d.imm & M32)
        elif d.kind == "u": val = (d.imm + (pc if d.op == "auipc" else 0)) & M32
        elif d.kind in ("load", "store"):
            addr = (a + d.imm) & M32
            why = mem_fault(d.op, addr)
            if not why and d.kind == "load": val = load(mem, d.op, addr)
            elif not why:
                store(mem, d.op, addr, b)
                st = (addr, SIZE[d.op], b & ((1 << 8 * SIZE[d.op]) - 1))
        elif d.kind == "branch":
            br = taken(d.op, a, b)
            if br: nxt = (pc + d.imm) & M32
        elif d.kind == "jal": val, nxt = nxt, (pc + d.imm) & M32
        elif d.kind == "jalr": val, nxt = nxt, (a + d.imm) & M32 & ~1
        if nxt % 4: why = "instr_address_misaligned"
        if why:
            return regs, mem, why, pc, commits, outcomes
        if d.writes: regs[d.rd] = val
        commits.append((pc, d.rd if d.writes else None, val if d.writes else None, st))
        outcomes.append((d, br))
        if d.kind == "halt":
            return regs, mem, d.op, pc, commits, outcomes
        pc = nxt


# ----------------------------------------------------------- predictor + pipeline
class Predictor:
    def __init__(self, kind, entries=64):
        assert kind in PREDICTORS and 1 <= entries <= 1024 and entries & (entries - 1) == 0
        self.kind, self.n = kind, entries
        self.t = [1 if kind == "two_bit" else 0] * entries

    def predict(self, pc):
        if self.kind in ("taken", "not_taken"): return self.kind == "taken"
        return self.t[pc >> 2 & self.n - 1] >= (2 if self.kind == "two_bit" else 1)

    def update(self, pc, tk):
        i = pc >> 2 & self.n - 1
        if self.kind == "one_bit": self.t[i] = int(tk)
        elif self.kind == "two_bit": self.t[i] = min(3, self.t[i] + 1) if tk else max(0, self.t[i] - 1)


class Slot:
    """An instruction (pc set), or a bubble (pc None, cause set)."""
    __slots__ = ("pc", "seq", "d", "fault", "pred", "taken", "val", "addr", "sval", "cause")

    def __init__(self, cause=None):
        self.pc = self.seq = self.d = self.fault = self.pred = self.taken = None
        self.val = self.addr = self.sval = None
        self.cause = cause

    @property
    def dest(self):
        return self.d.rd if self.pc is not None and not self.fault and self.d.writes else None


class Pipeline:
    def __init__(self, prog, forwarding=True, predictor="two_bit", entries=64):
        self.prog, self.fwd = prog, forwarding
        self.bp = Predictor(predictor, entries)
        self.regs, self.mem = fresh_state(prog)
        self.pc, self.seq, self.cycle = TEXT_BASE, 0, 0
        self.ID = Slot("startup"); self.EX = Slot("startup")
        self.MEM = Slot("startup"); self.WB = Slot("startup")
        self.halt = self.halt_pc = None
        self.n = dict(retired=0, startup_cycles=0, data_stall_cycles=0, control_flush_cycles=0,
                      branches=0, mispredictions=0, jalr_redirects=0)
        self.trace, self.commits, self.out_taken = [], [], []

    def fetch(self):
        s = Slot()
        s.pc, s.seq, s.pred = self.pc, self.seq, False
        s.fault = fetch_fault(self.prog, self.pc)
        nxt = (self.pc + 4) & M32
        if not s.fault:
            s.d = decode(self.prog.words[(self.pc - TEXT_BASE) // 4])
            if s.d.kind == "illegal": s.fault = "illegal_instruction"
            elif s.d.kind == "jal": nxt = (self.pc + s.d.imm) & M32
            elif s.d.kind == "branch" and self.bp.predict(self.pc):
                s.pred, nxt = True, (self.pc + s.d.imm) & M32
        # A misaligned predicted target is never followed: EX reports the fault.
        return s, nxt if nxt % 4 == 0 else (self.pc + 4) & M32

    def tick(self):
        self.cycle += 1
        ID, EX, MEM, WB, ev = self.ID, self.EX, self.MEM, self.WB, []
        IF, nxt = self.fetch()                              # IF reads the old predictor state

        # WB ------------------------------------------------------------------
        if WB.pc is None:
            self.n[{"startup": "startup_cycles", "data": "data_stall_cycles",
                    "control": "control_flush_cycles"}[WB.cause]] += 1
        else:
            if not WB.fault:
                if WB.dest is not None: self.regs[WB.dest] = WB.val
                self.n["retired"] += 1
                if WB.d.kind == "branch":
                    self.n["branches"] += 1
                    self.n["mispredictions"] += WB.taken != WB.pred
                self.n["jalr_redirects"] += WB.d.kind == "jalr"
                self.commits.append((WB.pc, WB.dest, WB.val if WB.dest is not None else None,
                                     (WB.addr, SIZE[WB.d.op], WB.sval) if WB.d.kind == "store" else None))
            if WB.fault or WB.d.kind == "halt":
                self.halt, self.halt_pc = WB.fault or WB.d.op, WB.pc
                ev.append("halt:" + self.halt)
                self.record([IF, ID, EX, MEM, WB], "xxxxh", ev)
                return                                      # nothing younger has any effect

        # MEM -----------------------------------------------------------------
        if MEM.pc is not None and not MEM.fault and MEM.d.kind in ("load", "store"):
            MEM.fault = mem_fault(MEM.d.op, MEM.addr)
            if not MEM.fault:
                if MEM.d.kind == "load": loaded = load(self.mem, MEM.d.op, MEM.addr)
                else: store(self.mem, MEM.d.op, MEM.addr, MEM.sval)

        # EX ------------------------------------------------------------------
        redirect = None
        if EX.pc is not None and not EX.fault:
            d, v = EX.d, {"rs1": EX.val[0], "rs2": EX.val[1]}
            if self.fwd:
                for name, r in d.srcs:
                    if MEM.dest == r and MEM.d.kind != "load":
                        v[name] = MEM.val; ev.append(f"fwd:{name}:EX/MEM")
                    elif WB.dest == r:
                        v[name] = WB.val; ev.append(f"fwd:{name}:MEM/WB")
            a, b, after = v["rs1"], v["rs2"], (EX.pc + 4) & M32
            EX.val = None
            if d.kind == "r": EX.val = alu(d.op, a, b)
            elif d.kind == "i": EX.val = alu(d.op, a, d.imm & M32)
            elif d.kind == "u": EX.val = (d.imm + (EX.pc if d.op == "auipc" else 0)) & M32
            elif d.kind in ("load", "store"): EX.addr = (a + d.imm) & M32
            elif d.kind == "jal":
                EX.val = after
                if d.imm % 4: EX.fault = "instr_address_misaligned"
            elif d.kind == "jalr":
                EX.val, tgt = after, (a + d.imm) & M32 & ~1
                if tgt % 4: EX.fault = "instr_address_misaligned"
                else: redirect = tgt; ev.append("flush:jalr")
            elif d.kind == "branch":
                EX.taken = taken(d.op, a, b)
                tgt = (EX.pc + d.imm) & M32
                if EX.taken and tgt % 4: EX.fault = "instr_address_misaligned"
                else:
                    self.bp.update(EX.pc, EX.taken)
                    ok = EX.taken == EX.pred
                    ev.append(f"branch:{'T' if EX.taken else 'N'}:{'hit' if ok else 'miss'}")
                    if not ok:
                        redirect = tgt if EX.taken else after; ev.append("flush:mispredict")
            if d.kind == "store":
                EX.sval = b & ((1 << 8 * SIZE[d.op]) - 1)
        if MEM.pc is not None and not MEM.fault and MEM.d.kind == "load":
            MEM.val = loaded

        # ID ------------------------------------------------------------------
        stall = False
        if redirect is None and ID.pc is not None and not ID.fault:
            for name, r in ID.d.srcs:
                if self.fwd: hit = EX.d is not None and EX.d.kind == "load" and EX.dest == r
                else: hit = EX.dest == r or MEM.dest == r
                if hit:
                    stall = True
                    ev.append(f"stall:{'load_use' if self.fwd else 'raw'}:{ABI[r]}")
                    break

        # advance -------------------------------------------------------------
        self.record([IF, ID, EX, MEM, WB], "xx---" if redirect is not None else "ss---" if stall else "-----", ev)
        self.WB, self.MEM = MEM, EX
        if redirect is not None:
            self.EX, self.ID, self.pc = Slot("control"), Slot("control"), redirect
            self.seq += 1
        elif stall:
            self.EX = Slot("data")
        else:
            if ID.pc is not None and not ID.fault:
                ID.val = (self.regs[ID.d.rs1], self.regs[ID.d.rs2])   # after WB wrote
            self.EX, self.ID, self.pc = ID, IF, nxt
            self.seq += 1

    def record(self, slots, marks, ev):
        cells = []
        for s, m in zip(slots, marks):
            if s.pc is None: cells.append({"startup": ".", "data": "bD", "control": "bC"}[s.cause])
            else: cells.append(f"{s.pc:04x}" + (m if m != "-" else ""))
        self.trace.append(f"{self.cycle:>5} " + " ".join(f"{c:<9}" for c in cells).rstrip()
                          + (" ; " + " ".join(ev) if ev else ""))

    def run(self, max_cycles=MAX_CYCLES):
        while not self.halt:
            if self.cycle >= max_cycles:
                self.halt, self.halt_pc = "cycle_limit", self.pc
                break
            self.tick()
        return self

    def metrics(self):
        n = self.n
        r = lambda a, b: round(a / b, 6) if b else None
        return {"cycles": self.cycle, **n, "cpi": r(self.cycle, n["retired"]), "ipc": r(n["retired"], self.cycle),
                "prediction_accuracy": r(n["branches"] - n["mispredictions"], n["branches"])}


def nonzero(mem):
    words = ((i, int.from_bytes(mem[i:i + 4], "little")) for i in range(0, DATA_SIZE, 4))
    return {f"{DATA_BASE + i:08x}": f"{w:08x}" for i, w in words if w}


def result(prog, p):
    return {"halt_reason": p.halt, "halt_pc": p.halt_pc, "regs": p.regs,
            "nonzero_data": nonzero(p.mem), "metrics": p.metrics()}


# ------------------------------------------------- second, independent timing model
def analytic_cycles(prog, forwarding, predictor, entries=64):
    """Cycle count from dependence distances on the committed path only, no latches.
    ex[i] = cycle in which committed instruction i is in EX."""
    _, _, why, _, commits, outs = interpret(prog)
    bp, pending = Predictor(predictor, entries), []
    last_write, ex_prev, redirected, misp = {}, None, False, 0
    ends_by_fault = why not in ("ecall", "ebreak")
    for i, (d, br) in enumerate(outs):
        pc = commits[i][0]
        ex = 3 if ex_prev is None else ex_prev + (3 if redirected else 1)
        # cycle in which i last sits in IF: one before ID entry
        leave_if = 1 if ex_prev is None else ex_prev + 1 if redirected else ex_prev - 1
        for _, r in d.srcs:
            if r in last_write:
                pex, is_load = last_write[r]
                ex = max(ex, pex + ((2 if is_load else 1) if forwarding else 3))
        redirected = d.kind == "jalr"
        if d.kind == "branch":
            while pending and pending[0][0] < leave_if:
                bp.update(*pending.pop(0)[1:])
            if bp.predict(pc) != br:
                redirected, misp = True, misp + 1
            pending.append((ex, pc, br))
        if d.writes: last_write[d.rd] = (ex, d.kind == "load")
        ex_prev = ex
    if ends_by_fault:                                       # the faulting slot also travels to WB
        ex = 3 if ex_prev is None else ex_prev + (3 if redirected else 1)
        fpc = interpret(prog)[3]
        if not fetch_fault(prog, fpc):
            for _, r in decode(prog.words[fpc // 4]).srcs:
                if r in last_write:
                    pex, is_load = last_write[r]
                    ex = max(ex, pex + ((2 if is_load else 1) if forwarding else 3))
        ex_prev = ex
    return ex_prev + 2, misp


# ---------------------------------------------------------------- random programs
def generate(seed):
    """Terminating program: forward branches plus counted loops; may end in a fault."""
    g = random.Random(seed)
    R = ["t0", "t1", "t2", "a0", "a1", "a2", "x0"]
    out, uid = [".data", "buf: .space 64", ".text", "la s0, buf"], [0]
    out += [f"li {r}, {g.randint(-3000, 3000)}" for r in R[:6]]

    def lab():
        uid[0] += 1
        return f"L{uid[0]}"

    def simple():
        k, r = g.random(), lambda: g.choice(R)
        if k < .40: return [f"{g.choice(list(R_OPS))} {r()}, {r()}, {r()}"]
        if k < .55: return [f"{g.choice(list(I_OPS))} {r()}, {r()}, {g.randint(-2048, 2047)}"]
        if k < .62: return [f"{g.choice(list(SH_OPS))} {r()}, {r()}, {g.randint(0, 31)}"]
        if k < .80:
            op = g.choice(list(LOADS)); return [f"{op} {r()}, {g.randrange(0, 64, SIZE[op])}(s0)"]
        if k < .95:
            op = g.choice(list(STORES)); return [f"{op} {r()}, {g.randrange(0, 64, SIZE[op])}(s0)"]
        return [f"{g.choice(['lui', 'auipc'])} {r()}, {g.randint(0, 0xFFFFF)}"]

    def block(depth):
        for _ in range(g.randint(2, 7)):
            k = g.random()
            if k < .60 or depth == 0: out.extend(simple())
            elif k < .78:
                l = lab()
                out.append(f"{g.choice(list(BRANCHES))} {g.choice(R)}, {g.choice(R)}, {l}")
                block(depth - 1); out.append(l + ":")
            elif k < .92:
                l, c = lab(), f"s{depth + 1}"
                out.append(f"li {c}, {g.randint(1, 6)}"); out.append(l + ":")
                if g.random() < .7: block(depth - 1)
                out.extend([f"addi {c}, {c}, -1", f"bnez {c}, {l}"])
            elif k < .96:
                l = lab(); out.extend([f"jal ra, {l}", *simple(), l + ":"])
            else:
                l = lab(); out.extend([f"la t3, {l}", f"jalr ra, 0(t3)", *simple(), l + ":"])

    block(3)
    k = g.random()
    if k < .75: out += [g.choice(["ebreak", "ecall"]), "sw s0, 0(s0)", "j .Lz", ".Lz:"]
    elif k < .85: out += ["lw t0, 1(s0)", "sw s0, 0(s0)", "ebreak"]
    elif k < .95: out += [".word 0xffffffff", "sw s0, 0(s0)", "ebreak"]
    return "\n".join(out) + "\n"


CONFIGS = [(f, p) for f in (True, False) for p in PREDICTORS]


def check(prog, label):
    regs, mem, why, pc, commits, _ = interpret(prog)
    for f, pr in CONFIGS:
        for entries in (64, 1):
            p = Pipeline(prog, f, pr, entries).run()
            m, where = p.metrics(), f"{label} fwd={f} {pr}/{entries}"
            assert (p.regs, p.mem, p.halt, p.halt_pc) == (regs, mem, why, pc), where + ": final state"
            assert p.commits == commits, where + ": commit stream"
            assert m["cycles"] == m["retired"] + (why not in ("ecall", "ebreak")) + m["startup_cycles"] \
                + m["data_stall_cycles"] + m["control_flush_cycles"], where + ": cycle identity"
            assert m["startup_cycles"] == 4, where
            assert m["control_flush_cycles"] == 2 * (m["mispredictions"] + m["jalr_redirects"]), where
            assert (m["cycles"], m["mispredictions"]) == analytic_cycles(prog, f, pr, entries), \
                where + f": analytic {analytic_cycles(prog, f, pr, entries)} vs {m}"


ERROR_CASES = [
    ("addi t0, t0, 2048", [(1, "E_IMM_RANGE")]), ("addi t0, t0", [(1, "E_OPERAND_COUNT")]),
    ("addi t9, t0, 1", [(1, "E_BAD_REGISTER")]), ("addi t0, t0, foo", [(1, "E_BAD_IMMEDIATE")]),
    ("slli t0, t0, 32", [(1, "E_IMM_RANGE")]), ("fence", [(1, "E_UNKNOWN_MNEMONIC")]),
    ("mul t0, t1, t2", [(1, "E_UNKNOWN_MNEMONIC")]), (".bss", [(1, "E_UNKNOWN_DIRECTIVE")]),
    ("beq t0, t1, nowhere", [(1, "E_UNDEFINED_LABEL")]), ("beq t0, t1, 8", [(1, "E_SYNTAX")]),
    ("a: nop\na: nop", [(2, "E_DUPLICATE_LABEL")]), (".data\naddi t0, t0, 1", [(2, "E_WRONG_SECTION")]),
    (".byte 1", [(1, "E_WRONG_SECTION")]), (".data\n.byte 1\n.word 2", [(3, "E_MISALIGNED_DATA")]),
    ("lw t0, t1", [(1, "E_SYNTAX")]), ("add t0,, t1", [(1, "E_SYNTAX")]),
    ("li t0, 4294967296", [(1, "E_IMM_RANGE")]), ("lui t0, 0x100000", [(1, "E_IMM_RANGE")]),
    (".data\n.byte 256", [(2, "E_IMM_RANGE")]), (".data\n.space 65537", [(2, "E_IMM_RANGE")]),
    ("x: .data\ny: .space 65536\n.byte 1", [(3, "E_TOO_LARGE")]),
    ("start: beq t0, t1, far\n" + "nop\n" * 1024 + "far: nop", [(1, "E_BRANCH_RANGE")]),
    ("foo t0\nnop\nli t0, zz", [(1, "E_UNKNOWN_MNEMONIC"), (3, "E_BAD_IMMEDIATE")]),
]


_HALT = "\nsw sp, -4(sp)\nebreak"
EDGE_CASES = [                                              # (name, source, cycle limit)
    ("empty program", "", MAX_CYCLES),
    ("two-instruction loop: branch in IF and EX at once", "li t0, 9\nl: addi t0, t0, -1\nbnez t0, l\nebreak", MAX_CYCLES),
    ("alternating branch in a tight loop", "li t0, 9\nl: addi t0, t0, -1\nandi t1, t0, 1\nbnez t1, m\nm: bnez t0, l\nebreak", MAX_CYCLES),
    ("branch to the next instruction", "beq zero, zero, n\nn: bne zero, zero, o\no: ebreak", MAX_CYCLES),
    ("jalr to the next instruction", "la t0, n\njalr ra, 0(t0)\nn: ebreak", MAX_CYCLES),
    ("jalr with rd = rs1, odd target", "la t0, n\njalr t0, 1(t0)\nebreak\nn: ebreak", MAX_CYCLES),
    ("jalr target misaligned", "li t0, 6\njalr ra, 0(t0)" + _HALT, MAX_CYCLES),
    ("jalr outside the code", "li t0, 4096\njalr ra, 0(t0)" + _HALT, MAX_CYCLES),
    ("jal target misaligned", f".word {enc_j(1, 6)}" + _HALT, MAX_CYCLES),
    ("branch target misaligned, taken", f".word {enc_b(0, 0, 0, 6)}" + _HALT, MAX_CYCLES),
    ("branch target misaligned, not taken", f".word {enc_b(1, 0, 0, 6)}" + _HALT, MAX_CYCLES),
    ("load from the code region", "lw t0, 0(zero)" + _HALT, MAX_CYCLES),
    ("store past the data region", "li t0, 1\nsw t0, 0(sp)" + _HALT, MAX_CYCLES),
    ("store misaligned, dependent follows", "sh sp, -3(sp)\nadd t0, sp, sp" + _HALT, MAX_CYCLES),
    ("misaligned load with a dependent instruction", "lw t0, -3(sp)\nadd t1, t0, t0" + _HALT, MAX_CYCLES),
    ("address wraps past 2^32", "li t0, -4\nlw t1, 0(t0)" + _HALT, MAX_CYCLES),
    ("load then store of the same register", "lw t0, -4(sp)\nsw t0, -8(sp)\nebreak", MAX_CYCLES),
    ("immediate bits that look like a register", "lw t0, -4(sp)\nlui t1, 0x2d\nlw t0, -4(sp)\naddi t1, zero, 5\nebreak", MAX_CYCLES),
    ("newest of two producers wins", "li t0, 1\naddi t0, t0, 1\nadd t1, t0, t0\nebreak", MAX_CYCLES),
    ("writes to x0 are not forwarded", "addi zero, sp, 1\nadd t0, zero, zero\nlw zero, -4(sp)\nadd t1, zero, zero\nebreak", MAX_CYCLES),
    ("cycle limit", "l: j l", 50),
]


def programs():
    d = os.path.join(HERE, "programs")
    for f in sorted(os.listdir(d)):
        if f.endswith(".s"):
            with open(os.path.join(d, f), encoding="utf-8") as h:
                yield f, h.read()


def build_golden():
    g = {"schema": 1, "programs": {}, "assembler_errors": [
        {"source": s, "errors": [{"line": l, "code": c} for l, c in e]} for s, e in ERROR_CASES]}
    for f, src in programs():
        prog = assemble(src)
        assert not prog.errors, (f, prog.errors)
        runs = {}
        for fw, pr in CONFIGS:
            runs[f"fwd={'on' if fw else 'off'},{pr}"] = Pipeline(prog, fw, pr).run().metrics()
        r = result(prog, Pipeline(prog).run())
        del r["metrics"]
        g["programs"][f] = {"listing": listing(prog), **r, "runs": runs}
    return g


def cmd_selftest(count):
    for s, want in ERROR_CASES:
        got = assemble(s).errors
        assert got == want, (s[:60], got, want)
    n = 0
    for f, src in programs():
        p = assemble(src); assert not p.errors, (f, p.errors)
        check(p, f); n += 1
    reasons = set()
    for name, src, limit in EDGE_CASES:
        p = assemble(src); assert not p.errors, (name, p.errors)
        if limit == MAX_CYCLES: check(p, name)
        reasons.add(Pipeline(p).run(limit).halt)
    for seed in range(count):
        p = assemble(generate(seed)); assert not p.errors, (seed, p.errors)
        check(p, f"seed {seed}")
        for i, w in enumerate(p.words):                     # assemble(disasm(w)) == w
            t, k = disasm(w, 4 * i), decode(w).kind
            if k in ("branch", "jal"):
                t = t.rsplit(" ", 1)[0] + " x"
                assert encode(t.split(None, 1)[0], split_ops(t.split(None, 1)[1]), 4 * i,
                              {"x": (4 * i + decode(w).imm) & M32}) == [w], t
            else:
                assert assemble(t).words == [w], t
    path = os.path.join(HERE, "golden.json")
    if os.path.exists(path):
        with open(path, encoding="utf-8") as h:
            assert json.load(h) == json.loads(json.dumps(build_golden())), "golden.json is stale"
    print(f"selftest ok: {len(ERROR_CASES)} error cases, {n} programs, {len(EDGE_CASES)} edge cases, {count} random programs, "
          f"{len(CONFIGS) * 2} configurations each")


def listing(prog):
    return [{"pc": 4 * i, "word": f"{w:08x}", "asm": disasm(w, 4 * i), "line": prog.lines[i]}
            for i, w in enumerate(prog.words)]


def sequential_result(prog, max_steps=MAX_CYCLES):
    regs, mem, why, pc, commits, _ = interpret(prog, max_steps)
    return {"halt_reason": why, "halt_pc": pc, "regs": regs, "nonzero_data": nonzero(mem), "retired": len(commits)}


def cmd_diff(cli, count, seed, stage, only):
    """Stages are cumulative: asm < sequential < pipeline."""
    configs = [c for c in CONFIGS if only in (None, f"{'on' if c[0] else 'off'},{c[1]}")]
    assert configs, "--only takes e.g. off,not_taken"
    if stage != "pipeline": configs = []

    def call(args):
        r = subprocess.run([cli, *args], capture_output=True, text=True, encoding="utf-8", timeout=120)
        return r.returncode, r.stdout, r.stderr.strip()

    def as_json(out):
        try: return json.loads(out)
        except ValueError: return {"not JSON": out[:200]}

    def report(name, what, want, got, err, src):
        with open("diff_fail.s", "w", encoding="utf-8", newline="\n") as h: h.write(src)
        print(f"MISMATCH in {name}: {what} (source saved to diff_fail.s) {err}")
        if isinstance(want, dict):
            for k in want:
                if got.get(k) != want[k]: print(f"  {k}\n    expected {want[k]}\n    actual   {got.get(k)}")
            if "not JSON" in got: print("  CLI did not print JSON:", got["not JSON"])
        else:
            for i in range(max(len(want), len(got))):
                w, g = (x[i] if i < len(x) else "<missing>" for x in (want, got))
                if w != g:
                    print(f"  first difference, item {i + 1}\n    expected {w}\n    actual   {g}")
                    break
        return 1

    cases = [(f, s, MAX_CYCLES) for f, s in programs()] + EDGE_CASES \
        + [(f"seed {i}", generate(i), MAX_CYCLES) for i in range(seed, seed + count)]
    with tempfile.TemporaryDirectory() as tmp:
        path = os.path.join(tmp, "t.s")

        def put(src):
            with open(path, "w", encoding="utf-8", newline="\n") as h: h.write(src)

        for n, (src, want) in enumerate(ERROR_CASES, 1):
            put(src)
            code, out, err = call(["asm", path])
            got = [(e.get("line"), e.get("code")) for e in as_json(out).get("errors", [])]
            if got != want or code != 1:
                return report(f"error case {n}", f"asm, exit {code} (must be 1)", want, got, err, src)
        for name, src, limit in cases:
            put(src)
            prog = assemble(src)
            _, out, err = call(["asm", path])
            want, got = {"listing": listing(prog), "symbols": prog.symbols}, as_json(out)
            if got.get("listing") != want["listing"]:
                return report(name, "asm listing", want["listing"], got.get("listing", []), err, src)
            if got != want: return report(name, "asm", want, got, err, src)
            if stage == "asm": continue
            _, out, err = call(["run", path, "--sequential", "--json", "--max-cycles", str(limit)])
            want, got = sequential_result(prog, limit), as_json(out)
            if got != want: return report(name, "run --sequential", want, got, err, src)
            for fw, pr in configs:
                opts = ["run", path, "--forwarding", "on" if fw else "off", "--predictor", pr, "--entries", "64",
                        "--max-cycles", str(limit)]
                p, what = Pipeline(prog, fw, pr).run(limit), f"forwarding={'on' if fw else 'off'} predictor={pr}"
                _, out, err = call(opts + ["--trace"])           # trace first: it shows the cycle that went wrong
                if out.splitlines() != p.trace: return report(name, what + " --trace", p.trace, out.splitlines(), err, src)
                _, out, err = call(opts + ["--json"])
                want, got = result(prog, p), as_json(out)
                if got != want: return report(name, what + " --json", want, got, err, src)
    print(f"diff ok: stage={stage}, {len(ERROR_CASES)} error cases, {len(cases)} programs, {len(configs)} configurations")
    return 0


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sp = ap.add_subparsers(dest="cmd", required=True)
    r = sp.add_parser("run"); r.add_argument("file")
    r.add_argument("--predictor", choices=PREDICTORS, default="two_bit")
    r.add_argument("--forwarding", choices=("on", "off"), default="on")
    r.add_argument("--entries", type=int, default=64)
    r.add_argument("--max-cycles", type=int, default=MAX_CYCLES)
    r.add_argument("--trace", action="store_true"); r.add_argument("--json", action="store_true")
    r.add_argument("--sequential", action="store_true")
    s = sp.add_parser("asm"); s.add_argument("file")
    t = sp.add_parser("selftest"); t.add_argument("--count", type=int, default=300)
    sp.add_parser("golden")
    g = sp.add_parser("gen"); g.add_argument("--seed", type=int, required=True)
    d = sp.add_parser("diff"); d.add_argument("--cli", required=True)
    d.add_argument("--stage", choices=("asm", "sequential", "pipeline"), default="pipeline")
    d.add_argument("--only", help="one configuration, e.g. off,not_taken")
    d.add_argument("--count", type=int, default=200); d.add_argument("--seed", type=int, default=0)
    a = ap.parse_args()
    if a.cmd in ("run", "asm"):
        with open(a.file, encoding="utf-8") as h: prog = assemble(h.read())
        if prog.errors:
            print(json.dumps({"errors": [{"line": l, "code": c} for l, c in prog.errors]})); return 1
        if a.cmd == "asm":
            print(json.dumps({"listing": listing(prog), "symbols": prog.symbols})); return 0
        if a.sequential:
            print(json.dumps(sequential_result(prog, a.max_cycles))); return 0
        p = Pipeline(prog, a.forwarding == "on", a.predictor, a.entries).run(a.max_cycles)
        print("\n".join(p.trace) if a.trace else json.dumps(result(prog, p)))
    elif a.cmd == "selftest": cmd_selftest(a.count)
    elif a.cmd == "gen": print(generate(a.seed), end="")
    elif a.cmd == "golden":
        with open(os.path.join(HERE, "golden.json"), "w", encoding="utf-8", newline="\n") as h:
            json.dump(build_golden(), h, indent=1); h.write("\n")
        print("wrote golden.json")
    else: return cmd_diff(a.cli, a.count, a.seed, a.stage, a.only)


if __name__ == "__main__":
    sys.exit(main())
