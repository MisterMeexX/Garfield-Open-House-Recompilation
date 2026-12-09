#!/usr/bin/env python3
"""Small R5900 (PS2 EE) disassembler for analysing your own copy of the game executable.

Contains no game data. Reads extracted/SLES_528.43 and resolves references to strings,
global addresses and float constants.

    python tools/disasm.py strings <regex>      list strings and their addresses
    python tools/disasm.py xref <addr|regex>    code and data that refer to an address or string
    python tools/disasm.py dis <addr> [count]   disassemble from addr (default: one function)
    python tools/disasm.py func <addr>          disassemble the function containing addr
    python tools/disasm.py calls <addr>         call sites of a function
    python tools/disasm.py words <addr> [count] dump data words with annotations
"""

import bisect
import re
import struct
import sys
from pathlib import Path

ELF = Path(__file__).resolve().parent.parent / "extracted" / "SLES_528.43"
BASE = 0x200000
FILE_OFFSET = 0x100
TEXT_END = 0x42B520
GP = 0x51AD70

REGS = ("zero at v0 v1 a0 a1 a2 a3 t0 t1 t2 t3 t4 t5 t6 t7 "
        "s0 s1 s2 s3 s4 s5 s6 s7 t8 t9 k0 k1 gp sp fp ra").split()

LOADS = {0x1A: "ldl", 0x1B: "ldr", 0x1E: "lq", 0x20: "lb", 0x21: "lh", 0x22: "lwl", 0x23: "lw", 0x24: "lbu",
         0x25: "lhu", 0x26: "lwr", 0x27: "lwu", 0x31: "lwc1", 0x36: "lqc2", 0x37: "ld"}
STORES = {0x1F: "sq", 0x28: "sb", 0x29: "sh", 0x2A: "swl", 0x2B: "sw", 0x2C: "sdl", 0x2D: "sdr", 0x2E: "swr",
          0x39: "swc1", 0x3E: "sqc2", 0x3F: "sd"}
SPECIAL = {0x20: "add", 0x21: "addu", 0x22: "sub", 0x23: "subu", 0x24: "and", 0x25: "or", 0x26: "xor",
           0x27: "nor", 0x2A: "slt", 0x2B: "sltu", 0x2C: "dadd", 0x2D: "daddu", 0x2E: "dsub", 0x2F: "dsubu",
           0x0A: "movz", 0x0B: "movn"}
SHIFTS = {0x00: "sll", 0x02: "srl", 0x03: "sra", 0x38: "dsll", 0x3A: "dsrl", 0x3B: "dsra", 0x3C: "dsll32",
          0x3E: "dsrl32", 0x3F: "dsra32"}
VSHIFTS = {0x04: "sllv", 0x06: "srlv", 0x07: "srav", 0x14: "dsllv", 0x16: "dsrlv", 0x17: "dsrav"}


def signed(value):
    return value - 0x10000 if value & 0x8000 else value


class Image:
    def __init__(self, path=ELF):
        self.data = path.read_bytes()
        self.end = BASE + len(self.data) - FILE_OFFSET

    def has(self, address):
        return BASE <= address < self.end - 3

    def word(self, address):
        return struct.unpack_from("<I", self.data, address - BASE + FILE_OFFSET)[0]

    def string(self, address, minimum=2):
        if not BASE <= address < self.end:
            return None
        offset = address - BASE + FILE_OFFSET
        end = self.data.find(b"\0", offset, offset + 200)
        raw = self.data[offset:end] if end >= 0 else b""
        if len(raw) < minimum or any(c < 32 and c not in (9, 10, 13) or c > 126 for c in raw):
            return None
        return raw.decode("ascii")

    def strings(self, pattern):
        regex = re.compile(pattern, re.I)
        for match in re.finditer(rb"[\x20-\x7e\t\r\n]{2,}\0", self.data):
            text = match.group()[:-1].decode("ascii")
            if regex.search(text):
                yield match.start() - FILE_OFFSET + BASE, text


class Program:
    """Linear sweep over .text: references to addresses, call sites and function starts."""

    def __init__(self, image):
        self.image = image
        self.refs = {}    # target -> [code address]
        self.calls = {}   # target -> [code address]
        self.annotations = {}
        upper = {}
        for pc in range(BASE, min(TEXT_END, image.end - 3), 4):
            word = image.word(pc)
            op, rs, rt, imm = word >> 26, (word >> 21) & 31, (word >> 16) & 31, word & 0xFFFF
            target = None
            if op == 0x0F:  # lui
                upper[rt] = imm << 16
                continue
            if op == 3:
                self.calls.setdefault(((pc + 4) & 0xF0000000) | ((word & 0x3FFFFFF) << 2), []).append(pc)
                continue
            if op in (0x09, 0x0D) or op in LOADS or op in STORES:
                base = None
                if rs == 28:
                    base = GP
                elif rs in upper:
                    base = upper[rs]
                if base is not None:
                    target = base + (imm if op == 0x0D else signed(imm))
                    if op == 0x0D and rs == rt and rs in upper:  # lui/ori builds a 32 bit constant
                        upper[rt] = target
                    elif op in (0x09, 0x0D) and rs != rt:
                        upper.pop(rt, None)
            if op == 0x11 and rs == 4 and rt in upper:  # mtc1 of a lui constant
                self.annotations[pc] = "float %g" % struct.unpack("<f", struct.pack("<I", upper[rt]))[0]
            if target is not None:
                self.refs.setdefault(target, []).append(pc)
                self.annotations[pc] = target
            elif op in (0x09, 0x0D, 0x23, 0x24, 0x25, 0x21, 0x20):
                upper.pop(rt, None)
        starts = set(self.calls)
        for address in range(0x465080, image.end - 3, 4):  # vtables and function pointers
            value = image.word(address)
            if BASE <= value < TEXT_END and value % 4 == 0 and image.word(value) >> 16 == 0x27BD:
                starts.add(value)
        self.starts = sorted(starts)

    def function(self, address):
        index = bisect.bisect_right(self.starts, address) - 1
        start = self.starts[index]
        end = self.starts[index + 1] if index + 1 < len(self.starts) else TEXT_END
        return start, end

    def data_refs(self, target):
        pattern = struct.pack("<I", target)
        position = self.image.data.find(pattern)
        while position >= 0:
            if position % 4 == 0:
                yield position - FILE_OFFSET + BASE
            position = self.image.data.find(pattern, position + 1)

    def describe(self, address):
        text = self.image.string(address)
        if text is not None:
            return '"%s"' % text.replace("\n", "\\n")[:80]
        if self.image.has(address) and address % 4 == 0:
            value = self.image.word(address)
            nested = self.image.string(value, 3)
            if nested is not None:
                return '[0x%06X] -> "%s"' % (address, nested[:60])
            number = struct.unpack("<f", struct.pack("<I", value))[0]
            if 1e-4 < abs(number) < 1e7:
                return "[0x%06X] = %g" % (address, number)
            return "[0x%06X] = 0x%X" % (address, value)
        return "0x%06X" % address


def decode(word, pc):
    op, rs, rt, rd = word >> 26, (word >> 21) & 31, (word >> 16) & 31, (word >> 11) & 31
    sa, fn, imm = (word >> 6) & 31, word & 63, word & 0xFFFF
    s, t, d = REGS[rs], REGS[rt], REGS[rd]
    branch = "0x%06X" % (pc + 4 + signed(imm) * 4)
    if word == 0:
        return "nop"
    if op == 0:
        if fn in SHIFTS:
            return "%s %s, %s, %d" % (SHIFTS[fn], d, t, sa)
        if fn in VSHIFTS:
            return "%s %s, %s, %s" % (VSHIFTS[fn], d, t, s)
        if fn in SPECIAL:
            if fn in (0x21, 0x25, 0x2D) and rt == 0:
                return "move %s, %s" % (d, s)
            return "%s %s, %s, %s" % (SPECIAL[fn], d, s, t)
        if fn == 8:
            return "jr %s" % s
        if fn == 9:
            return "jalr %s" % s
        if fn in (0x10, 0x12):
            return "%s %s" % ("mfhi" if fn == 0x10 else "mflo", d)
        if fn in (0x18, 0x19):
            return "%s %s, %s, %s" % ("mult" if fn == 0x18 else "multu", d, s, t)
        if fn in (0x1A, 0x1B):
            return "%s %s, %s" % ("div" if fn == 0x1A else "divu", s, t)
        return "special 0x%02X" % fn
    if op == 1:
        names = {0: "bltz", 1: "bgez", 2: "bltzl", 3: "bgezl", 17: "bgezal"}
        return "%s %s, %s" % (names.get(rt, "regimm%d" % rt), s, branch)
    if op in (2, 3):
        return "%s 0x%06X" % ("j" if op == 2 else "jal", ((pc + 4) & 0xF0000000) | ((word & 0x3FFFFFF) << 2))
    if op in (4, 5, 0x14, 0x15):
        name = {4: "beq", 5: "bne", 0x14: "beql", 0x15: "bnel"}[op]
        return "%s %s, %s, %s" % (name, s, t, branch)
    if op in (6, 7, 0x16, 0x17):
        return "%s %s, %s" % ({6: "blez", 7: "bgtz", 0x16: "blezl", 0x17: "bgtzl"}[op], s, branch)
    if op in (8, 9, 10, 11, 0x18, 0x19):
        if op == 9 and rs == 0:
            return "li %s, %d" % (t, signed(imm))
        name = {8: "addi", 9: "addiu", 10: "slti", 11: "sltiu", 0x18: "daddi", 0x19: "daddiu"}[op]
        return "%s %s, %s, %d" % (name, t, s, signed(imm))
    if op in (12, 13, 14):
        return "%s %s, %s, 0x%X" % ({12: "andi", 13: "ori", 14: "xori"}[op], t, s, imm)
    if op == 15:
        return "lui %s, 0x%X" % (t, imm)
    if op in LOADS or op in STORES:
        name = LOADS.get(op) or STORES[op]
        register = "f%d" % rt if op in (0x31, 0x39) else t
        return "%s %s, %d(%s)" % (name, register, signed(imm), s)
    if op == 0x11:
        ft, fs, fd = rt, rd, sa
        if rs == 0:
            return "mfc1 %s, f%d" % (t, fs)
        if rs == 4:
            return "mtc1 %s, f%d" % (t, fs)
        if rs == 8:
            return "%s %s" % (["bc1f", "bc1t", "bc1fl", "bc1tl"][rt & 3], branch)
        if rs == 16:
            names = {0: "add.s", 1: "sub.s", 2: "mul.s", 3: "div.s", 4: "sqrt.s", 5: "abs.s", 6: "mov.s",
                     7: "neg.s", 22: "rsqrt.s", 24: "adda.s", 25: "suba.s", 26: "mula.s", 28: "madd.s",
                     29: "msub.s", 30: "madda.s", 31: "msuba.s", 36: "cvt.w.s", 40: "max.s", 41: "min.s",
                     48: "c.f.s", 50: "c.eq.s", 52: "c.lt.s", 54: "c.le.s"}
            name = names.get(fn, "fpu%d.s" % fn)
            if fn in (4,):
                return "%s f%d, f%d" % (name, fd, ft)
            if fn in (5, 6, 7, 36):
                return "%s f%d, f%d" % (name, fd, fs)
            if fn >= 48 or fn in (24, 25, 26, 30, 31):
                return "%s f%d, f%d" % (name, fs, ft)
            return "%s f%d, f%d, f%d" % (name, fd, fs, ft)
        if rs == 20 and fn == 32:
            return "cvt.s.w f%d, f%d" % (fd, fs)
        return "cop1 0x%08X" % word
    if op == 0x1C:
        return "mmi 0x%08X" % word
    if op == 0x12:
        return "cop2 0x%08X" % word
    return ".word 0x%08X" % word


def listing(program, start, end):
    for pc in range(start, end, 4):
        text = decode(program.image.word(pc), pc)
        note = program.annotations.get(pc)
        if isinstance(note, str):
            text = "%-34s ; %s" % (text, note)
        elif note is not None:
            text = "%-34s ; %s" % (text, program.describe(note))
        print("%06X  %s" % (pc, text))


def main(argv):
    if len(argv) < 2:
        print(__doc__)
        return 1
    command, argument = argv[0], argv[1]
    count = int(argv[2], 0) if len(argv) > 2 else None
    image = Image()
    if command == "strings":
        for address, text in image.strings(argument):
            print("%06X  %r" % (address, text[:150]))
        return 0
    program = Program(image)
    if command == "xref":
        if re.fullmatch(r"0x[0-9A-Fa-f]+", argument):
            targets = [(int(argument, 16), "")]
        else:
            targets = list(image.strings(argument))
        for target, text in targets:
            print("== %06X %r" % (target, text[:80]))
            for pc in program.refs.get(target, []):
                print("   code %06X  (function %06X)" % (pc, program.function(pc)[0]))
            for address in program.data_refs(target):
                print("   data %06X" % address)
        return 0
    address = int(argument, 16)
    if command == "dis":
        end = address + count * 4 if count else program.function(address)[1]
        listing(program, address, end)
    elif command == "func":
        start, end = program.function(address)
        listing(program, start, end)
    elif command == "calls":
        for pc in program.calls.get(address, []):
            print("%06X  (function %06X)" % (pc, program.function(pc)[0]))
    elif command == "words":
        for current in range(address, address + (count or 16) * 4, 4):
            print("%06X  %08X  %s" % (current, image.word(current), program.describe(image.word(current))))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
