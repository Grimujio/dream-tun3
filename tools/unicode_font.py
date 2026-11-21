"""Pinned, offline Unicode pixel font shared by all plaintext compilers."""
import gzip
import hashlib
import json
import re
from functools import lru_cache
from pathlib import Path

FONT_ROOT = Path(__file__).resolve().parents[1] / 'third_party/unifont'


def license_files():
    return {'licenses/unifont/'+name: (FONT_ROOT/name).read_bytes() for name in ('OFL-1.1.txt', 'COPYING')}


@lru_cache(maxsize=1)
def _glyphs():
    manifest = json.loads((FONT_ROOT / 'manifest.json').read_text(encoding='utf-8'))
    result = {}
    for filename, entry in manifest['files'].items():
        if not filename.endswith('.hex.gz'):
            continue
        raw = (FONT_ROOT / filename).read_bytes()
        if hashlib.sha256(raw).hexdigest() != entry['sha256']:
            raise ValueError(f'Unicode font fingerprint mismatch: {filename}')
        for line in gzip.decompress(raw).decode('ascii').splitlines():
            code, bits = line.split(':')
            scalar = int(code, 16)
            # Some non-CJK symbols are wider than the game's 16px cell.
            if len(bits) not in (32, 64):
                continue
            width = len(bits) // 16
            rows = tuple(f'{int(bits[y*width:(y+1)*width],16) << (4 if width == 2 else 0):04X}' for y in range(16))
            if scalar in result and result[scalar] != rows:
                raise ValueError(f'Conflicting standard font scalar U+{scalar:04X}')
            result[scalar] = rows
    exclusions = FONT_ROOT / 'unassigned-codepoints.txt.gz'
    raw = exclusions.read_bytes()
    if hashlib.sha256(raw).hexdigest() != manifest['files'][exclusions.name]['sha256']:
        raise ValueError('Unicode font exclusion fingerprint mismatch')
    for code in gzip.decompress(raw).decode('ascii').splitlines():
        result.pop(int(code, 16), None)
    if not result:
        raise ValueError('Standard Unicode font contains no glyphs')
    return result


def rows_for(char, location='text'):
    if not isinstance(char, str) or len(char) != 1:
        raise ValueError(f'{location}: expected one Unicode scalar')
    scalar = ord(char)
    if (scalar < 32 or 127 <= scalar < 160 or 0xd800 <= scalar <= 0xdfff
            or scalar & 0xffff in (0xfffe, 0xffff) or 0xfdd0 <= scalar <= 0xfdef):
        raise ValueError(f'{location}: unsupported Unicode scalar U+{scalar:04X}')
    rows = _glyphs().get(scalar)
    if rows is None:
        raise ValueError(f'{location}: standard font has no 16x16 glyph for {char!r} (U+{scalar:04X})')
    return list(rows)


def register(char, glyphs=None, location='text'):
    rows = rows_for(char, location)
    identity = 0x10000 + ord(char)
    if glyphs is not None:
        key = str(identity)
        if key in glyphs and glyphs[key] != rows:
            raise ValueError(f'{location}: conflicting Unicode glyph U+{ord(char):04X}')
        glyphs[key] = rows
    return identity


def validate_font(documents):
    path = 'font_glyphs.json'
    pack = documents.get(path)
    if not isinstance(pack, dict) or set(pack) != {'schema', 'glyphs'} or type(pack['schema']) is not int or pack['schema'] != 1:
        raise ValueError(f'{path}: missing or invalid font schema')
    glyphs = pack['glyphs']
    if not isinstance(glyphs, dict) or len(glyphs) > 65536:
        raise ValueError(f'{path}/glyphs: invalid glyph bank')
    for key, rows in glyphs.items():
        if not re.fullmatch(r'[1-9][0-9]{4,6}', key) or not 0x10000 <= int(key) <= 0x11ffff or 0x1d800 <= int(key) <= 0x1dfff:
            raise ValueError(f'{path}/glyphs/{key}: invalid glyph ID')
        if not isinstance(rows, list) or len(rows) != 16 or any(not isinstance(row, str) or not re.fullmatch(r'[0-9A-Fa-f]{4}', row) for row in rows):
            raise ValueError(f'{path}/glyphs/{key}: expected sixteen hexadecimal rows')


def validate_text_glyphs(value, glyphs, location):
    if isinstance(value, dict):
        field = 'value' if value.get('type') == 'authored_glyph' else 'glyph' if value.get('op') == 'glyph' else None
        if field is not None:
            identity = value.get(field)
            if type(identity) is not int or str(identity) not in glyphs:
                raise ValueError(f'{location}/{field}: glyph {identity!r} missing from font_glyphs.json')
        for key, child in value.items():
            if isinstance(child, (dict, list)):
                validate_text_glyphs(child, glyphs, f'{location}/{key}')
    elif isinstance(value, list):
        for index, child in enumerate(value):
            if isinstance(child, (dict, list)):
                validate_text_glyphs(child, glyphs, f'{location}/{index}')
