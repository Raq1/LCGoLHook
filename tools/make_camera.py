"""Writes src/underworld_camera.inc: the settings of Tomb Raider Underworld's own third person camera, read from the
installed game (pc-w\\generalbank.drm), in the form Guardian of Light's camera code reads them.

    python tools/make_camera.py "<Tomb Raider Underworld's folder>"

Both games run the same camera code (Underworld's LaraCameraRewrite, Guardian of Light's GameCamera). What differs:
- the numbers of the settings (KIND below: Underworld's -> what third_person.cpp does with them);
- one more field in the tune, at +0xE0 (the camera collides): everything after it lies 4 bytes later;
- the skeleton. Underworld's camera looks at bone 108, a marker under the root that its clips move with her hips (over her
  1744 clips the median distance is 0.0 units) without their sway, and that never turns. Guardian of Light's Lara has such a
  marker too, but only a third of her clips move it, and Totec and Kain have none. So these targets get bone 1, the hips, and
  third_person.cpp gives them the root's axes.
"""
import os
import struct
import sys
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, '..', 'src', 'underworld_camera.inc')

# ---- Underworld's archives ----------------------------------------------------------------------------------------------
TABLE = []
for i in range(256):
    h = i << 24
    for _ in range(8):
        h = ((h << 1) ^ 0x04C11DB7) & 0xFFFFFFFF if h & 0x80000000 else (h << 1) & 0xFFFFFFFF
    TABLE.append(h)


def path_hash(path):
    state = 0xFFFFFFFF
    for c in path.lower().encode():
        state = ((state << 8) & 0xFFFFFFFF) ^ TABLE[(state >> 24) ^ c]
    return ~state & 0xFFFFFFFF


def read_file(game, path):
    wanted, found = path_hash(path), None
    for name in ('bigfile', 'patch'):   # (the patch's own files take the place of the others)
        first = os.path.join(game, name + '.000')
        if not os.path.exists(first):
            continue
        with open(first, 'rb') as f:
            count, = struct.unpack('<I', f.read(4))
            hashes = struct.unpack('<%dI' % count, f.read(4 * count))
            entries = [struct.unpack('<IIII', f.read(16)) for _ in range(count)]
        for h, e in zip(hashes, entries):
            if h == wanted and e[2] & 1:   # (every language)
                found = (name, e)
    if not found:
        sys.exit(path + ' was not found in ' + game)
    name, (size, sector, _, _) = found
    part, at = divmod(sector * 2048, 0x7FF00000)
    data = b''
    while len(data) < size:
        with open(os.path.join(game, '%s.%03d' % (name, part)), 'rb') as f:
            f.seek(at)
            data += f.read(size - len(data))
        part, at = part + 1, 0
    return data


def unpack_drm(data):
    if data[:4] != b'CDRM':
        return data
    _, count, _ = struct.unpack_from('<III', data, 4)
    at, out = (16 + 8 * count + 15) & ~15, b''
    for i in range(count):
        kind, packed = struct.unpack_from('<II', data, 16 + 8 * i)
        block = data[at:at + packed]
        out += block if kind & 0xFF == 1 else zlib.decompress(block)
        at = (at + packed + 15) & ~15
    return out


class Section:
    """One settings block (section type 7): its bytes and where its pointers go."""

    def __init__(self, drm, number):
        _, dependencies, objects, _, _, count = struct.unpack_from('<6I', drm, 0)
        at, table = 24 + 20 * count + dependencies + objects, []
        for i in range(count):
            size, kind, _, _, relocations, id_, _ = struct.unpack_from('<IBBHIII', drm, 24 + 20 * i)
            table.append((kind, id_, size, relocations >> 8))
        self.links = {}   # offset -> offset in this block, or (number of another block,)
        for kind, id_, size, relocations in table:
            head, body = at, at + relocations
            at = body + size
            if (kind, id_) != (7, number):
                continue
            self.data = drm[body:body + size]
            if relocations:
                counts = struct.unpack_from('<5I', drm, head)
                p = head + 20
                for _ in range(counts[0]):
                    a, b = struct.unpack_from('<II', drm, p)
                    self.links[a] = b
                    p += 8
                p += 8 * counts[1] + 4 * counts[2] + 4 * counts[3]
                for _ in range(counts[4]):
                    w, = struct.unpack_from('<I', drm, p)
                    offset = (w & 0x1FFFFFF) * 4
                    self.links[offset] = (struct.unpack_from('<I', self.data, offset)[0],)
                    p += 4
            return
        sys.exit('settings block %d was not found' % number)

    def u32(self, at):
        return struct.unpack_from('<I', self.data, at)[0]

    def i32(self, at):
        return struct.unpack_from('<i', self.data, at)[0]

    def f32(self, at):
        return struct.unpack_from('<f', self.data, at)[0]

    def table(self, size):
        """a table's {count, entries*}: the offsets of its entries"""
        return [self.links[4] + size * i for i in range(self.u32(0))]


# ---- Underworld's settings -----------------------------------------------------------------------------------------------
TUNE, FOLLOW_A, FOLLOW_B, TARGETS, TURN_B = 20, 28, 29, 30, 32
KIND = {   # Underworld's setting -> its name in third_person.cpp, what its value is
    1: ('FollowPitch', FOLLOW_B), 2: ('Distance', 'f'), 3: ('TurnYawFrom', None), 4: ('TurnPitch', TURN_B), 5: ('TurnYaw', 'fff'),
    6: ('TurnPitchBy', 'fff'), 7: ('LimitYaw', 'ffffi'), 8: ('LimitPitch', 'ffffi'), 9: ('SpecialValue', 'f'),
    0xA: ('TargetPlace', TARGETS), 0xB: ('TargetLook', TARGETS), 0xC: ('Snap', ''), 0xE: ('NoLook', ''), 0xF: ('PullIn', 'i'),
    0x10: ('FollowYaw', FOLLOW_A), 0x12: ('KeepInFront', '0'), 0x13: ('KeepInFront', '1'), 0x14: ('CollisionValue', 'f'),
    0x16: ('KeepPlace', ''), 0x17: ('KeepLook', ''), 0x18: ('KeepDistance', ''), 0x19: ('KeepFollowYaw', ''),
    0x1A: ('KeepFollowPitch', ''), 0x1B: ('KeepLimitYaw', ''), 0x1C: ('KeepLimitPitch', ''),
}
BONE = {108: 1, 3: 1, 17: 7}   # the camera marker and the hips' own bone -> the hips; the head


def number(v):
    if v == int(v) and abs(v) < 1.0e7:
        return '%.1ff' % v
    for digits in range(4, 10):   # (as few as give the same float back)
        text = '%.*g' % (digits, v)
        if struct.pack('<f', float(text)) == struct.pack('<f', v):
            break
    return text + ('f' if '.' in text or 'e' in text else '.0f')


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    drm = unpack_drm(read_file(sys.argv[1], 'pc-w\\generalbank.drm'))
    block = {n: Section(drm, n) for n in (TUNE, FOLLOW_A, FOLLOW_B, TARGETS, TURN_B)}
    tune, at = block[TUNE], 0x10
    out = ['// Written by tools\\make_camera.py from Tomb Raider Underworld\'s pc-w\\generalbank.drm (settings blocks 20 and 28 to 32):',
           '// its third person camera\'s numbers. Lengths are in the engine\'s units (3.16056 a centimetre), angles in degrees.', '']

    # ---- the groups: which settings each state of hers has
    groups, used = [], {FOLLOW_A: set(), FOLLOW_B: set(), TARGETS: set(), TURN_B: set()}
    first = tune.links[at + 0x138]
    for g in range(tune.u32(at + 0x134)):
        e = first + 0x10 * g
        states = [tune.u32(tune.links[e + 4] + 4 * i) for i in range(tune.u32(e))]
        settings = []
        for i in range(tune.u32(e + 8)):
            s = tune.links[e + 0xC] + 0x18 * i
            name, value = KIND[tune.u32(s)]
            if isinstance(value, int):
                index = tune.u32(s + 4)
                if value == TARGETS:   # (these name their table too)
                    if tune.links.get(s + 4) != (TARGETS,):
                        sys.exit('a target of another table')
                    index = tune.u32(s + 8)
                used[value].add(index)
                settings.append((name, value, index))
            elif value is None:
                sys.exit('a setting that Underworld\'s Lara does not have: ' + name)
            elif value in ('0', '1'):
                settings.append((name, None, [float(value)]))
            else:
                settings.append((name, None, [tune.f32(s + 4 + 4 * k) if c == 'f' else float(tune.i32(s + 4 + 4 * k)) for k, c in enumerate(value)]))
        groups.append((states, settings))
    place, look, follow = tune.u32(at + 0x44), tune.u32(at + 0x4C), tune.i32(at + 0xD4)
    if tune.links[at + 0x40] != (TARGETS,) or tune.links[at + 0x48] != (TARGETS,):
        sys.exit('the default targets are not in block %d' % TARGETS)
    used[TARGETS] |= {place, look}
    used[FOLLOW_A].add(follow)

    # ---- auto-follow: angle, speed (degrees a second), which side, and what the speed depends on
    slot = {}
    for name, n in (('FollowYaw', FOLLOW_A), ('FollowPitch', FOLLOW_B)):
        b, entries = block[n], block[n].table(0x14)
        rows = []
        for i in sorted(used[n]):
            e = entries[i]
            count = b.u32(e + 0xC)
            conditions = 'nullptr'
            if count:
                conditions = 'k%s%02XWhen' % (name, i)
                out.append('const Condition %s[] = {' % conditions)
                for c in range(count):
                    words = struct.unpack_from('<17I', b.data, b.links[e + 0x10] + 0x44 * c)
                    if words[0] in (1, 2, 5, 6, 7):   # (a factor; the rest is unused)
                        if any(words[2:]):
                            sys.exit('a condition with more than a factor')
                        out.append('    {%d, {F(%s)}},' % (words[0], number(struct.unpack('<f', struct.pack('<I', words[1]))[0])))
                    else:                             # (a curve of 64 bytes)
                        out.append('    {%d, {%s,' % (words[0], ', '.join('0x%08X' % w for w in words[1:9])))
                        out.append('         %s}},' % ', '.join('0x%08X' % w for w in words[9:]))
                out.append('};')
            slot[n, i] = len(rows)
            rows.append('    {%s, %s, %d, %d, %s},   // Underworld\'s %d' % (number(b.f32(e)), number(b.f32(e + 4)), b.i32(e + 8), count, conditions, i))
        out += ['const Follow k%s[] = {' % name] + rows + ['};', '']

    # ---- one-shot turns: angle, speed, time
    b, entries, rows = block[TURN_B], block[TURN_B].table(0xC), []
    for i in sorted(used[TURN_B]):
        slot[TURN_B, i] = len(rows)
        rows.append('    {%s},   // Underworld\'s %d' % (', '.join(number(b.f32(entries[i] + 4 * k)) for k in range(3)), i))
    out += ['const Turn kTurnPitch[] = {'] + rows + ['};', '']

    # ---- targets: bone, offset (right, forward, up), how far the camera's point may lag behind along each, its highest speed,
    # the speed's curve over that distance
    b, entries, rows = block[TARGETS], block[TARGETS].table(0x6C), []
    curves = {}
    for i in sorted(used[TARGETS]):
        e = entries[i]
        if b.u32(e + 0x60):
            sys.exit('target %d has conditions' % i)
        curve = b.data[e + 0x20:e + 0x60]
        if curve not in curves:
            curves[curve] = 'CURVE_%d' % len(curves)
        slot[TARGETS, i] = len(rows)
        rows.append('    {%d, {%s}, {%s}, %s, %s, 0, nullptr, %d},   // Underworld\'s %d' %
                    (BONE[b.u32(e)], ', '.join(number(b.f32(e + 4 + 4 * k)) for k in range(3)),
                     ', '.join(number(b.f32(e + 0x10 + 4 * k)) for k in range(3)), number(b.f32(e + 0x1C)), curves[curve], b.u32(e + 0x68), i))
    for curve, name in curves.items():
        out.append('#define %s {%s, \\' % (name, ', '.join(str(v) for v in curve[:32])))
        out.append('                 %s}' % ', '.join(str(v) for v in curve[32:]))
    out += ['const Target kTargets[] = {'] + rows + ['};', '']

    # ---- the tune: Underworld's, its fields after +0xE0 four bytes later
    if any(o >= at and o < at + 0x144 and o - at not in (0x40, 0x48, 0xD0, 0x138, 0x140) for o in tune.links):
        sys.exit('the tune has a pointer that is not known')
    ids = [tune.u32(tune.links[at + 0xD0] + 4 * i) for i in range(tune.u32(at + 0xCC))]
    out += ['const std::uint32_t kTuneIds[] = {%s};' % ', '.join('0x%X' % v for v in ids), '']
    words = {}
    for o in range(0, 0x144, 4):
        words[o if o < 0xE0 else o + 4] = o
    out.append('// The tune in Guardian of Light\'s layout. Its pointers and tables (0 here) are filled in when the game runs.')
    out.append('const std::uint32_t kTune[] = {')
    row = []
    for o in range(0, 0x148, 4):
        if o == 0xE0:
            text = '1'          # the camera collides
        elif o in (0x40, 0x48, 0xD0, 0x138, 0x13C, 0x140, 0x144):
            text = '0'
        elif o == 0x44:
            text = str(slot[TARGETS, place])
        elif o == 0x4C:
            text = str(slot[TARGETS, look])
        else:
            u, f = tune.u32(at + words[o]), tune.f32(at + words[o])
            curve = 0xE8 <= o < 0x128   # (64 bytes)
            text = 'F(%s)' % number(f) if 1.0e-6 < abs(f) < 1.0e9 and not curve else '0x%08X' % u if curve else '0x%X' % u if u > 9 else str(u)
        row.append(text)
        if o % 0x20 == 0x1C or o == 0x144:
            out.append('    /* %03X */ %s,' % (o & ~0x1F, ', '.join(row)))
            row = []
    out += ['};', 'constexpr int kDefaultFollowYaw = %d;' % slot[FOLLOW_A, follow], '']

    # ---- the groups
    where = {FOLLOW_A: 'kFollowYaw', FOLLOW_B: 'kFollowPitch', TARGETS: 'kTargets', TURN_B: 'kTurnPitch'}
    rows = []
    for g, (states, settings) in enumerate(groups):
        out.append('const int kStates%d[] = {%s};' % (g, ', '.join('0x%X' % s if s > 9 else str(s) for s in states)))
        if settings:
            out.append('const Setting kSettings%d[] = {' % g)
            for name, n, value in settings:
                if n:
                    out.append('    {What::%s, &%s[%d], {}},' % (name, where[n], slot[n, value]))
                else:
                    out.append('    {What::%s, nullptr, {%s}},' % (name, ', '.join(number(v) for v in value)))
            out.append('};')
        rows.append('    {kStates%d, %d, %s, %d},' % (g, len(states), 'kSettings%d' % g if settings else 'nullptr', len(settings)))
    out += ['const Group kGroups[] = {'] + rows + ['};', '']
    with open(OUT, 'w', newline='\n') as f:
        f.write('\n'.join(out))
    print('%d groups, %d targets, %d + %d follows, %d turns -> %s' %
          (len(groups), len(used[TARGETS]), len(used[FOLLOW_A]), len(used[FOLLOW_B]), len(used[TURN_B]), os.path.normpath(OUT)))


main()
