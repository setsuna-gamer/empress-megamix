"""Import the player's own ReMOD patch (PS2 IIDX ReMOD 0.5, EMPRESS pnach) into an
installed MEGAMIX directory as launcher/remod.bin. Nothing of ReMOD ships here.

remod.bin: 'RMD1', version, image base, image bytes, words, CRC32 of the rest;
then words * (address, original, replacement) and the code image at 0xD0000.
"""
import hashlib
import re
import struct
import zlib
from pathlib import Path

LOW, LOW_END, TEXT_END = 0xd0000, 0x100000, 0x7c4700
NAME = 'launcher/remod.bin'
PATCH = 'SLPM-55221_44111A43.pnach'
SECTIONS = {'EX-HARD gauge', 'LIFT', 'DJ LEVEL VIEW', 'DETAIL OPTION', 'R-RANDOM', 'ASSIST EASY'}
SUPPORTED = {'566583e89b820ad81888e02a41b57ac226f83b1334a2cbf51269b96dff01c2af': '0.5'}
_TITLE = re.compile(r'gametitle=.*\(([^()]*)\)\s*$')
_SECTION = re.compile(r'\[(.*)\]\s*$')
_PATCH = re.compile(r'patch=1,EE,([0-9A-Fa-f]{8}),word,([0-9A-Fa-f]{8})\s*$')
_ORIG = re.compile(r'//orig=([0-9A-Fa-f]{8}),([0-9A-Fa-f]{8})\s*$')


def parse(data):
    words, originals, section, target = {}, {}, None, None
    for line in data.decode('utf-8-sig').splitlines():
        line = line.strip()
        if m := _TITLE.match(line):
            target = m[1]
        elif m := _SECTION.match(line):
            section = m[1]
        elif m := _ORIG.match(line):
            originals[int(m[1], 16)] = int(m[2], 16)
        elif (m := _PATCH.match(line)) and section in SECTIONS:
            at, value = int(m[1], 16), int(m[2], 16)
            if words.get(at, value) != value:
                raise ValueError('ReMOD sections disagree at '+hex(at))
            words[at] = value
    if target != 'SLPM_552.21':
        raise ValueError('Not the EMPRESS (SLPM-55221) ReMOD patch')
    return words, originals


def pack(words, originals):
    image, text = bytearray(LOW_END-LOW), []
    for at, value in sorted(words.items()):
        if at & 3:
            raise ValueError('Unaligned ReMOD word '+hex(at))
        if LOW <= at < LOW_END:
            struct.pack_into('<I', image, at-LOW, value)
        elif LOW_END <= at < TEXT_END and at in originals:
            text.append((at, originals[at], value))
        else:
            raise ValueError('Unsupported ReMOD word '+hex(at))
    body = b''.join(struct.pack('<3I', *row) for row in text)+bytes(image)
    return struct.pack('<6I', 0x31444d52, 1, LOW, len(image), len(text), zlib.crc32(body))+body


def convert(path):
    data = Path(path).read_bytes()
    # The runtime chains to exact ReMOD instructions; another version needs review.
    if hashlib.sha256(data).hexdigest() not in SUPPORTED:
        raise ValueError('Unsupported ReMOD version. Use '+PATCH+' from PS2 IIDX ReMOD Patcher 0.5')
    return pack(*parse(data))


def locate(path):
    path = Path(path)
    if path.is_dir():
        for p in (path/PATCH, path/'patches'/PATCH):
            if p.is_file():
                return p
        raise ValueError(PATCH+' not found in '+str(path))
    return path


def install(path, root):
    from megamix import path_in, write_atomic
    if not (Path(root)/'.megamix/installed.json').is_file():
        raise ValueError('Not a MEGAMIX directory: '+str(root))
    data = convert(locate(path))
    write_atomic(path_in(root, NAME), data)
    return data


def remove(root):
    from megamix import path_in
    path_in(root, NAME).unlink(missing_ok=True)
