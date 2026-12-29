"""Writes src/expected.inc: the first 16 bytes of every function in src/addresses.inc, from Steam's lcgol.exe.
Usage: python tools/make_expected.py "<...>/Lara Croft and the Guardian of Light/lcgol.exe"
Stops when a function that gets hooked (HOOKED) lies in a part of the exe the game checks itself (tools/checked_ranges.txt).
"""
import re, struct, sys
from pathlib import Path

root = Path(__file__).resolve().parent.parent
exe = Path(sys.argv[1]).read_bytes()
pe = struct.unpack_from('<I', exe, 0x3C)[0]
stamp = struct.unpack_from('<I', exe, pe + 8)[0]
if stamp != 0x4CFD752C:
    sys.exit('not the lcgol.exe these addresses are from (time stamp %08X)' % stamp)
count, optional = struct.unpack_from('<H', exe, pe + 6)[0], struct.unpack_from('<H', exe, pe + 20)[0]
sections = [struct.unpack_from('<8sIIII', exe, pe + 24 + optional + 40 * i) for i in range(count)]
checked = [tuple(int(v, 16) for v in line.split()) for line in (root / 'tools/checked_ranges.txt').read_text().splitlines()
           if line and line[0] != '#']


def data(address, size):
    rva = address - 0x400000
    for _, vsize, vaddr, rawsize, raw in sections:
        if vaddr <= rva < vaddr + max(vsize, rawsize):
            return exe[raw + rva - vaddr:raw + rva - vaddr + size]
    sys.exit('%08X is in no section' % address)


lines = ['// Written by tools\\make_expected.py from Steam\'s lcgol.exe: do not edit.']
bad = 0
for kind, name, address in re.findall(r'^(ADDRESS|HOOKED)\((\w+),\s*(0x[0-9A-Fa-f]+)\)', (root / 'src/addresses.inc').read_text(), re.M):
    at = int(address, 16)
    b = data(at, 16)
    if kind == 'HOOKED' and any(at < end and begin < at + 5 for begin, end in checked):
        print('%s (%s) lies in a part of the exe the game checks: it cannot be hooked' % (name, address))
        bad += 1
    lines.append('EXPECTED(%s, %s, %s)' % (name, 'true' if kind == 'HOOKED' else 'false', ', '.join('0x%02X' % c for c in b)))
if bad:
    sys.exit(1)
(root / 'src/expected.inc').write_text('\n'.join(lines) + '\n', newline='\n')
print('%d functions, %d of them hooked, none in a checked part' % (len(lines) - 1, sum(', true,' in line for line in lines)))
