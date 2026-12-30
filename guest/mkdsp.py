# Reads Dolphin's DSPTables.cpp (first argument) and writes core/src/db_dspdata.blood (second argument).
import re
import sys

s = open(sys.argv[1]).read()
KIND = dict(P_VAL=('v', 0), P_IMM=('i', 0), P_MEM=('m', 0), P_ADDR_I=('v', 0), P_ADDR_D=('v', 0), P_REG=('r', 0), P_REG04=('r', 4),
            P_REG08=('r', 8), P_REG18=('r', 0x18), P_REGM18=('r', 0x18), P_REG19=('r', 0x19), P_REGM19=('r', 0x19), P_REG1A=('r', 0x1a),
            P_ACCL=('r', 0x1c), P_REG1C=('r', 0x1c), P_ACCM=('r', 0x1e), P_ACCM_D=('n', 0x1e), P_ACC=('r', 0x20), P_ACCH=('r', 0x10),
            P_ACC_D=('n', 0x20), P_AX=('r', 0x22), P_PRG=('p', 0))


def rows(first, last):
    out = []
    for l in s[s.index(first):s.index(last)].splitlines():
        m = re.match(r'\s*\{"(\w+)",\s*0x(\w+),\s*0x(\w+),\s*(\d),\s*(\d),\s*\{(.*?)\},\s*(true|false)', l)
        if not m:
            continue
        p = ''
        for t, size, loc, sh, mask in re.findall(r'\{(\w+),\s*(\d),\s*(\d),\s*(-?\d+),\s*0x(\w+)\}', m[6]):
            k, base = KIND[t]
            sh = int(sh)
            if size == '2' and k in 'im':
                k = k.upper()
            p += f'{k}{base:02x}{loc}{chr(48 + sh) if sh >= 0 else chr(97 - sh)}{int(mask, 16):04x}'
        assert len(p) == 9 * int(m[5]), l
        out.append((int(m[2], 16), int(m[3], 16), int(m[4]), m[1], p))
    return out


def lines(items):
    o, line = '', '   '
    for q in items:
        q = ' ' + q + ','
        if len(line + q) > 190:
            o += line + '\n'
            line = '   '
        line += q
    return o + line + '\n]\n'


def table(name, rs):
    return f'const {name}: [(u32, u32, u32, str, str); {len(rs)}] = [\n' + lines(f'(0x{r[0]:04x}, 0x{r[1]:04x}, {r[2]}, "{r[3]}", "{r[4]}")' for r in rs)


main = rows('s_opcodes =', 'const DSPOPCTemplate cw')
ext = rows('s_opcodes_ext', 'pdlabels =')
labels = [(int(a, 16), n) for a, n in re.findall(r'\{0x(ff\w\w),\s*"(\w+)"', s) if not n.startswith('0x')]
regs = re.findall(r'\{DSP_REG_\w+,\s*"([\w.]+)"', s)
print(len(main), 'opcodes', len(ext), 'extensions', len(labels), 'labels', len(regs), 'registers')
o = '''/// The tables of db_dsp.blood, from Dolphin's DSPTables.cpp.
namespace gekko

/// Opcode, the bits that tell it, length in words, name, operands. An operand is nine characters: what it is (r register,
/// n the other of two registers, p memory at a register, v number, i constant, m memory; I and M are whole words), the
/// first register (2), which word it is in, how far to shift it right (b and up: left), and its bits there (4).
'''
o += table('DB_DSP', main)
o += '/// The loads and stores that run beside an instruction from 0x3000 on.\n' + table('DB_DSP_MORE', ext)
o += f'const DB_DSP_REGS: [str; {len(regs)}] = [\n' + lines(f'"{r}"' for r in regs)
o += f'const DB_DSP_IO: [(u32, str); {len(labels)}] = [\n' + lines(f'(0x{a:04x}, "{n}")' for a, n in labels)
open(sys.argv[2], 'w').write(o)
