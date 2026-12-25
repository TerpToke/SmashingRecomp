#!/usr/bin/env python3
"""Write src/smashing_playlog_table.inc: how the play log recognises things.

  python3 tools/playlog_table.py <folder with your own SLUS_011.28 and GAME.BAF>

Run it again whenever [finds] in launcher/assets/theme_game.ini changes. The
table holds names, numbers and 64-bit checksums only, never data from the disc.
The log (src/smashing_playlog.cpp) computes the same checksums from the game's
memory while it runs, so it recognises a thing by what it is, wherever and
under whatever name the game loads it.
"""
import re
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
# MONKEY.WDL is an older kind of file, so its checksum is the one the game showed
# in Monkey Tales (first play log, 2026-12-22).
MONKEY_IN_GAME = 0x099A6A24F4C018F3
LOADING_SCREEN = 0x101C18C  # its picture in GAME.BAF, inside MAIN.WDL
EXE_BASE, EXE_HEADER = 0x80010000, 0x800
FILE_TABLE = 0x80064854   # name, first sector, size of every file in GAME.BAF
LEVEL_TABLE = 0x8006176C  # 20 bytes a level: +4 its .ROM's file number, +8 its name
HEADER = 0x30             # a model's body follows its file header

# The animation sequences the game's code asks for, by model file. Traced from
# every call of goToSeq (0x8001E5B8), in the main program and all level code.
# Their poses are known to be used, so seeing one proves nothing about a move
# that happens to share it.
REQUESTED = {
    'TASMANIAN_DEVIL': '0 1 5 6', 'NIGHT_WALKER': '0-6 8', 'TIGER': '0-4 6',
    'SAV': '0-3 6 8-11', 'BAM': '0 1 6 9 11', 'FROG': '0 3', 'BAT': '0 1',
    'CAPYBARA': '0-3', 'SEA_BIRD': '0 3 5', 'DONNIE': '0 2 6 13-28',
    'DA_BAMB': '0 2 3 4 6 7 12 15 16 17 19 22 66', 'DA_GRIA': '0 2 24 25 67',
    'DA_STA': '0 27-34 36 37 39 46-49 54-65 68',
    'EL_WAL': '0 1 2 41-47 70 84', 'EL_SAV1': '0 2', 'EL_SAV2': '0 2 16 17 82 83',
    'EL_SAV3': '0 1 2 11 14 15 81 85', 'ARCTIC_ELIZA': '0 1 2 4-9 12-16',
    'EL_RAV': '0 1 6 7 32 33 34 37 38 39', 'EL_COV': '0 18-24 26-31',
    'EL_VIN': '0 2 51-62 71-75 80', 'ARCTIC_DEBBIE': '0-12',
}

# Sequences the game starts and cuts off at once: only their first poses are
# known to be used. Donnie's 7, eating a beetle: goToSeq answers "done" as soon
# as it begins, and his code sends him back to standing. Watched in the game, it
# gets one or two poses in; four are allowed for.
CUT_OFF = {'DONNIE': {7: 4}}

# Models the game does load, listed as finds for textures it never picks. The log
# sees models and poses, not textures, so it can't tell those apart.
IN_USE = {'PASSWORD.WDL'}


def fnv(data):
    h = 0xCBF29CE484222325
    for byte in data:
        h = ((h ^ byte) * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
    return h


def numbers(text):
    out = []
    for word in text.split():
        a, _, b = word.partition('-')
        out += range(int(a), int(b or a) + 1)
    return out


class Model:
    """A 3DACTOR_MAX file; the layout is in recomp-ui's psx_model_3dactor.c."""

    def __init__(self, raw):
        if raw[0x10:0x1B] != b'3DACTOR_MAX':
            raise ValueError('not a 3DACTOR_MAX model')
        self.m = raw[HEADER:]
        self.parts = [self.u32(60 + 4 * k) for k in range(self.u32(4))]

    def u32(self, at):
        return struct.unpack_from('<I', self.m, at)[0]

    def u16(self, at):
        return struct.unpack_from('<H', self.m, at)[0]

    def matrix(self, part, pose):
        """The part's 32-byte matrix in a pose, or None if it never moves."""
        count = self.u16(part + 14)
        if not count:
            return None
        base = self.u32(part + 16) + self.u32(32)
        at = base + count * 2 + self.u16(base + 2 * min(pose, count - 1)) * 32
        return self.m[at:at + 32]

    def signature(self):
        b = self.m[4:16]
        for p in self.parts:
            b += self.m[p:p + 12] + self.m[p + 14:p + 16]
            mesh = self.u32(p + 68)
            if mesh != 0xFFFFFFFF:
                at = self.u32(56) + mesh
                b += self.m[at:at + 8 * min(4, self.u16(p + 8))]
            b += self.matrix(p, 0) or b''
        for k in range(self.u32(12)):
            at = self.u32(52) + 48 * k
            b += self.m[at:at + 32]
        return fnv(b)

    def pose(self, number):
        """What a pose looks like: every joint's turn, and vertex motion."""
        b = b''
        for p in self.parts:
            matrix = self.matrix(p, number)
            if matrix:
                b += matrix[:18]
            frames, verts = self.u16(p + 20), self.u16(p + 8)
            if number and frames:
                table = self.u32(p + 60) + self.u32(40)
                at = table + self.u32(table + 4 * min(number, frames - 1))
                if self.u16(at):
                    b += self.m[at + 4:at + 4 + 4 * verts]
        return fnv(b)

    def sequences(self):
        """Pose numbers of every sequence."""
        table = self.u32(24)
        if not table:
            return []
        count, stride = self.u32(table), self.u16(table + 6)
        out = []
        for k in range(count):
            frames, at = struct.unpack_from('<2I', self.m, table + 16 + 8 * k)
            out.append([self.u16(table + at + stride * f) for f in range(frames)])
        return out


def bank_signature(vh):
    """A sound bank by its tone table, as it stays in memory while it is used."""
    programs = struct.unpack_from('<H', vh, 18)[0]
    b = vh[18:24]
    for i in range(programs * 16):
        b += vh[0x820 + 32 * i:0x820 + 32 * i + 24]
    return fnv(b)


def bank_sounds(vh, vb):
    """The bank's sounds in the order the launcher's pads number them:
    ('tone', slot) for a playable one, ('body', sample) for a loose one."""
    programs, _, bodies = struct.unpack_from('<3H', vh, 18)
    sizes, at = set(), 0
    for body in range(bodies + 1):
        size = struct.unpack_from('<H', vh, 0x820 + programs * 16 * 32 + 2 * body)[0] * 8
        if at + size > len(vb):
            break
        if body and size >= 16:
            sizes.add(body)
        at += size
    out, played, row = [], set(), 0
    for p in range(128):
        tones = vh[32 + 16 * p]
        if not tones or row >= programs:
            continue
        for i in range(min(tones, 16)):
            tone = vh[0x820 + 32 * (row * 16 + i):][:32]
            body = struct.unpack_from('<H', tone, 22)[0]
            if body in sizes and tone[2]:
                out.append(('tone', row * 16 + i))
                played.add(body)
        row += 1
    return out + [('body', b) for b in sorted(sizes) if b not in played]


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    disc = Path(sys.argv[1])
    exe = (disc / 'SLUS_011.28').read_bytes()
    baf = (disc / 'GAME.BAF').read_bytes()

    def word(a):
        return struct.unpack_from('<I', exe, a - EXE_BASE + EXE_HEADER)[0]

    def text(a):
        at = a - EXE_BASE + EXE_HEADER
        return exe[at:exe.index(b'\0', at)].decode('latin1')

    # A row's sector and size belong to the name in the row after it.
    files, a, before = [], FILE_TABLE, (0, 0x400)
    while EXE_BASE <= word(a) < EXE_BASE + len(exe):
        files.append((text(word(a)), before[0] * 2048, before[1]))
        before = (word(a + 4), word(a + 8))
        a += 12
    content = {name: baf[at:at + size] for name, at, size in files}

    models, broken = {}, []
    for name, at, size in files:
        if name.endswith('.WDL'):
            try:
                models[name[:-4]] = Model(baf[at:at + size])
            except ValueError:
                broken.append(name)      # sprites and one old-format model
    signature = {name: m.signature() for name, m in models.items()}
    if len(set(signature.values())) != len(signature):
        sys.exit('two models share a signature')
    levels = [text(word(LEVEL_TABLE + 20 * level + 8)) for level in range(46)]
    for level in levels:                 # a level's own copy that has no file
        rom = content[level + '.ROM']
        for m in re.finditer(b'3DACTOR_MAX', rom):
            own = Model(rom[m.start() - 0x10:]).signature()
            if own not in signature.values():
                signature[f'{level}.ROM@{m.start() - 0x10:X}'] = own
    signature['MONKEY'] = MONKEY_IN_GAME

    used_poses = set()
    for name, wanted in REQUESTED.items():
        sequences = models[name].sequences()
        for number in numbers(wanted):
            used_poses |= {models[name].pose(p) for p in sequences[number]}
        for number, poses in CUT_OFF.get(name, {}).items():
            used_poses |= {models[name].pose(p) for p in sequences[number][:poses]}

    ini = (ROOT / 'launcher' / 'assets' / 'theme_game.ini').read_text(encoding='utf-8')
    ini = ini.split('\n[finds]\n', 1)[1].split('\n[', 1)[0]
    by_offset = {at: name for name, at, _ in files}
    finds, model_rows, pose_rows, tone_rows, voice_rows, tune_rows, picture_rows = ([] for _ in range(7))
    pads = {}

    def find(kind, name):
        finds.append((kind, name))
        return len(finds) - 1

    for line in ini.splitlines():
        m = re.match(r'(model|more|move|picture|tune|kit|sound) = (.+)', line)
        if not m:
            continue
        kind, f = m.group(1), [x.strip() for x in m.group(2).split(',')]
        if kind in ('model', 'more') and by_offset[int(f[2], 0)] in IN_USE:
            print(f'{f[0]}: left out, the game loads its model')
        elif kind in ('model', 'more'):
            model_rows.append((signature[by_offset[int(f[2], 0)][:-4]], find('MODEL', f[0])))
        elif kind == 'move':
            name = by_offset[int(f[2], 0)][:-4]
            first, last = map(int, f[4].split()[0].split('-'))
            poses = [models[name].pose(p) for p in range(first, last + 1)]
            own = sorted(set(poses) - used_poses)
            if not own:
                sys.exit(f'{f[0]}: every pose is one the game asks for')
            row = find('MOVE', f[0])
            pose_rows += [(h, row) for h in own]
            print(f'{f[0]}: {len(own)} of {len(set(poses))} poses are its own')
        elif kind == 'picture':
            at = int(f[2], 0)
            picture_rows.append((fnv(baf[at:at + 64]), find('PICTURE', f[0])))
        elif kind == 'tune':
            at = int(f[2].split()[0], 0)   # which parts play, and how fast, come after
            tune_rows.append((fnv(baf[at:at + 256]), find('TUNE', f[0])))
        elif kind == 'kit':
            vb, _, only = f[3].partition(' only ')
            vh, vb = int(f[2], 0), int(vb, 0)
            sounds = bank_sounds(baf[vh:], content[by_offset[vb]])
            for n in map(int, only.split()) if only else range(1, len(sounds) + 1):
                pads[f[0]] = pads.get(f[0], 0) + 1
                row = find('PAD', f'{f[0]} {pads[f[0]]}')
                how, number = sounds[n - 1]
                tone_rows.append((bank_signature(baf[vh:]), number | (0x10000 if how == 'body' else 0), row))
        else:
            voice_rows.append((Path(f[1]).stem, int(f[2]), find('VOICE', f[0])))

    # Backdrops: a chunk of kind 6 in the level's .ROM gives the view's number and
    # where in the file its picture is. One that is a find (three win and lose
    # cards are filed as views) is no view the player can reach.
    views, backdrops = [], {fnv(baf[LOADING_SCREEN:LOADING_SCREEN + 64])}
    lost = {h for h, _ in picture_rows}
    for level in levels:
        rom = content[level + '.ROM']
        at, seen = 0, set()
        while struct.unpack_from('<I', rom, at)[0]:
            size, kind = struct.unpack_from('<IH', rom, at)
            if kind == 6:
                view, picture = struct.unpack_from('<2I', rom, at + 8)
                checksum = fnv(rom[picture:picture + 64])
                if checksum not in lost:
                    backdrops.add(checksum)
                    seen.add(view)
            at += size
        views.append(len(seen))

    def rows(name, head, body):
        return [f'constexpr {name} {head}[] = {{'] + ['    {' + b + '},' for b in body] + ['};', '']

    quote = lambda s: '"' + s.replace('\\', '\\\\').replace('"', '\\"') + '"'
    out = ['// Written by tools/playlog_table.py. Names, numbers and checksums only.', '']
    out += rows('Find', 'kFinds', [f'{k}, {quote(n)}' for k, n in finds])
    out += rows('KnownModel', 'kModels', [f'0x{signature[n]:016X}ull, {quote(n)}' for n in sorted(signature)])
    out += rows('KeyFind', 'kModelFinds', [f'0x{h:016X}ull, {r}' for h, r in model_rows])
    out += rows('KeyFind', 'kPoseFinds', [f'0x{h:016X}ull, {r}' for h, r in sorted(pose_rows)])
    out += rows('ToneFind', 'kToneFinds', [f'0x{h:016X}ull, 0x{t:X}, {r}' for h, t, r in tone_rows])
    out += rows('KnownBank', 'kBanks', [f'0x{bank_signature(content[n]):016X}ull, {quote(n[:-3])}'
                                        for n in sorted(content) if n.endswith('.VH')])
    out += rows('KnownBank', 'kTunes', [f'0x{fnv(content[n][:256]):016X}ull, {quote(n[:-4])}'
                                        for n in sorted(content) if n.endswith('.SEQ')])
    out += rows('KeyFind', 'kTuneFinds', [f'0x{h:016X}ull, {r}' for h, r in tune_rows])
    out += rows('KeyFind', 'kPictureFinds', [f'0x{h:016X}ull, {r}' for h, r in picture_rows])
    out += rows('VoiceFind', 'kVoiceFinds', [f'{quote(f)}, {c}, {r}' for f, c, r in voice_rows])
    out += ['// The loading screen and the levels\' own backdrops.', 'constexpr uint64_t kBackdrops[] = {']
    out += [f'    0x{h:016X}ull,' for h in sorted(backdrops)] + ['};', '']
    out += ['// Backdrops in each level, by level number.',
            'constexpr uint8_t kLevelViews[] = {' + ', '.join(map(str, views)) + '};']
    path = ROOT / 'src' / 'smashing_playlog_table.inc'
    path.write_text('\n'.join(out) + '\n', encoding='utf-8', newline='\n')
    print(f'{path.name}: {len(finds)} finds, {len(models)} models; not 3D models: {", ".join(broken)}')


if __name__ == '__main__':
    main()
