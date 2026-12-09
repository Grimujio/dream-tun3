"""Resolve authored NPC appearance keys to compiled sprite identities."""
import json
import re
from pathlib import Path

APPEARANCE = re.compile(r'npc/([0-9A-F]{2})')


def available(source_root):
    root = Path(source_root)
    identities = set()
    actors = root / 'actors'
    if actors.is_dir():
        for path in actors.glob('*.png'):
            if re.fullmatch(r'[0-9A-Fa-f]{2}', path.stem):
                identities.add(int(path.stem, 16))
    manifest = root / 'npc_art/manifest.json'
    if manifest.is_file():
        document = json.loads(manifest.read_text(encoding='utf-8'))
        for row in document.get('npcs', []):
            identities.add(int(row['hex_id'], 16))
    return identities


def resolve(source_root, value, location='appearance'):
    if not isinstance(value, str) or not APPEARANCE.fullmatch(value):
        raise ValueError(f'{location}: expected an npc/NN resource key')
    identity = int(value[4:], 16)
    if identity == 0 or identity not in available(source_root):
        raise ValueError(f'{location}: unknown NPC appearance {value}')
    return identity
