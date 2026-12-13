#!/usr/bin/env python3
"""Independent reference encoder for all_instrs.asm.

Encodes each line directly from the bit-pattern strings in the ARM64 subset
reference (docs/ARM64.md), without sharing any code with the C++ assembler. Used once to
produce all_instrs.hex; kept so the derivation is reproducible.
"""
import re, struct

PATTERNS = {  # exactly as printed in the reference sheet (big-endian bit strings)
    'add':   '10001011001mmmmm011000nnnnnddddd',
    'sub':   '11001011001mmmmm011000nnnnnddddd',
    'mul':   '10011011000mmmmm011111nnnnnddddd',
    'smulh': '10011011010mmmmm011111nnnnnddddd',
    'umulh': '10011011110mmmmm011111nnnnnddddd',
    'sdiv':  '10011010110mmmmm000011nnnnnddddd',
    'udiv':  '10011010110mmmmm000010nnnnnddddd',
    'cmp':   '11101011001mmmmm011000nnnnn11111',
    'br':    '1101011000011111000000nnnnn00000',
    'blr':   '1101011000111111000000nnnnn00000',
    'ldur':  '11111000010iiiiiiiii00nnnnnddddd',
    'stur':  '11111000000iiiiiiiii00nnnnnddddd',
    'ldr':   '01011000iiiiiiiiiiiiiiiiiiiddddd',
    'b':     '000101iiiiiiiiiiiiiiiiiiiiiiiiii',
    'b.cond':'01010100iiiiiiiiiiiiiiiiiii0cccc',
}
COND = {'eq':0,'ne':1,'hs':2,'lo':3,'hi':8,'ls':9,'ge':10,'lt':11,'gt':12,'le':13}

def fill(pattern, **fields):
    bits = pattern
    for name, v in fields.items():
        n = bits.count(name)
        s = format(v & ((1 << n) - 1), f'0{n}b')
        bits = bits.replace(name * n, s)
    return int(bits, 2)

def reg(s):
    s = s.strip()
    return 31 if s in ('sp', 'xzr') else int(s[1:])

lines = [l.split('//')[0].strip() for l in open('all_instrs.asm')]
lines = [l for l in lines if l]
# pass 1: labels
addr, labels, items = 0, {}, []
for l in lines:
    while re.match(r'^\w+:', l):
        lab, l = l.split(':', 1); labels[lab] = addr; l = l.strip()
    if not l: continue
    items.append((addr, l)); addr += 8 if l.startswith('.8byte') else 4
out = b''
for addr, l in items:
    op, _, rest = l.partition(' ')
    args = [a.strip() for a in rest.replace('[', '').replace(']', '').split(',')] if rest else []
    def imm(a): return labels[a] - addr if a in labels else int(a, 0)
    if op == '.8byte':
        v = labels[rest] if rest in labels else int(rest, 0)
        out += struct.pack('<Q', v & (2**64 - 1)); continue
    if op.startswith('b.'):
        w = fill(PATTERNS['b.cond'], i=imm(args[0]) // 4, c=COND[op[2:]])
    elif op in ('add','sub','mul','smulh','umulh','sdiv','udiv'):
        w = fill(PATTERNS[op], d=reg(args[0]), n=reg(args[1]), m=reg(args[2]))
    elif op == 'cmp': w = fill(PATTERNS[op], n=reg(args[0]), m=reg(args[1]))
    elif op in ('br','blr'): w = fill(PATTERNS[op], n=reg(args[0]))
    elif op in ('ldur','stur'): w = fill(PATTERNS[op], d=reg(args[0]), n=reg(args[1]), i=int(args[2], 0))
    elif op == 'ldr': w = fill(PATTERNS[op], d=reg(args[0]), i=imm(args[1]) // 4)
    elif op == 'b': w = fill(PATTERNS[op], i=imm(args[0]) // 4)
    out += struct.pack('<I', w)
open('all_instrs.hex', 'w').write(out.hex() + '\n')
print(len(out), 'bytes')
