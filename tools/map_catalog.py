"""Resolve authored map and scene names to the compact runtime identities.

``editable_assets/scenes/maps.json`` is the single authority for the mapping.
Source assets never spell a decimal map identity or a ``地图NNN`` placeholder;
the compiler resolves the authored name here and emits the numeric form that
the runtime already consumes.
"""
from __future__ import annotations

import json
from dataclasses import dataclass
from pathlib import Path

CATALOG_PATH = 'scenes/maps.json'
SCHEMA = 2
MAX_MAP_ID = (1 << 16) - 1


def _name(value, location):
    if (not isinstance(value, str) or not value or len(value.encode('utf-8')) > 100
            or value.startswith('/') or value.endswith('/') or '//' in value
            or '..' in value.split('/') or any(ord(char) < 32 for char in value)):
        raise ValueError(f'{location}: invalid map or scene name {value!r}')
    return value


def _integer(value, location, maximum):
    if type(value) is not int or not 0 <= value <= maximum:
        raise ValueError(f'{location}: expected an integer in 0..{maximum}')
    return value


@dataclass(frozen=True)
class MapRecord:
    name: str
    id: int
    region: int


@dataclass(frozen=True)
class SceneRecord:
    name: str
    map_name: str
    visual: int
    unused: bool
    alias_of: str | None = None


class MapCatalog:
    def __init__(self, maps, scenes):
        self.maps = maps
        self.scenes = scenes
        self._maps_by_id = {record.id: record for record in maps.values()}
        self._scenes_by_pair = {(record.map_name, record.visual): record
                                for record in scenes.values() if record.alias_of is None}

    def map(self, name):
        try:
            return self.maps[name]
        except (KeyError, TypeError) as error:
            raise ValueError(f'Unknown map name: {name!r}') from error

    def map_id(self, name):
        return self.map(name).id

    def map_name(self, identity):
        try:
            return self._maps_by_id[identity].name
        except KeyError as error:
            raise ValueError(f'Unknown map identity: {identity!r}') from error

    def scene(self, name):
        try:
            return self.scenes[name]
        except (KeyError, TypeError) as error:
            raise ValueError(f'Unknown scene name: {name!r}') from error

    def scene_id(self, name):
        record = self.scene(name)
        return self.map_id(record.map_name), record.visual

    def playable_scene(self, name):
        record = self.scene(name)
        if record.unused:
            raise ValueError(f'Unused scene cannot be entered: {name!r}')
        return record

    def map_regions(self):
        return {record.id: record.region for record in self.maps.values()}

    def check_scene_keys(self, scene_keys, location):
        expected = {f'{self.map_id(row.map_name):04X}_{row.visual:04X}': row.name
                    for row in self.scenes.values() if not row.unused and row.alias_of is None}
        missing = expected.keys() - scene_keys
        if missing:
            key = min(missing)
            raise ValueError(f'{location}/scenes/{expected[key]}: missing compiled scene {key}')
        extra = scene_keys - expected.keys()
        if extra:
            raise ValueError(f'{location}/scenes: compiled scene {min(extra)} has no active declaration')

    def scene_names(self, map_name):
        self.map(map_name)
        return [record.name for record in self.scenes.values() if record.map_name == map_name]

    def scene_name(self, map_name, visual):
        record = self._scenes_by_pair.get((map_name, visual))
        if record is None:
            raise ValueError(f'Unknown scene variant: {map_name!r} visual {visual}')
        return record.name


def load(source_root):
    return load_path(Path(source_root) / CATALOG_PATH)


def find(source_root):
    """Load the catalog from a resource root or one of its immediate sub-roots."""
    for candidate in (Path(source_root), Path(source_root).parent):
        path = candidate / CATALOG_PATH
        if path.is_file():
            return load_path(path)
    raise ValueError(f'{source_root}: missing {CATALOG_PATH}')


def load_path(path):
    path = Path(path)
    document = json.loads(path.read_text(encoding='utf-8'))
    if not isinstance(document, dict) or set(document) != {'schema', 'maps', 'scenes'}:
        raise ValueError(f'{path}: expected schema, maps and scenes')
    if type(document['schema']) is not int or document['schema'] != SCHEMA:
        raise ValueError(f'{path}: unsupported map catalog schema')
    if not isinstance(document['maps'], dict) or not document['maps']:
        raise ValueError(f'{path}/maps: expected a non-empty object')
    if not isinstance(document['scenes'], dict) or not document['scenes']:
        raise ValueError(f'{path}/scenes: expected a non-empty object')

    maps = {}
    used_ids = set()
    for name, row in document['maps'].items():
        _name(name, f'{path}/maps')
        if not isinstance(row, dict) or set(row) != {'id', 'region'}:
            raise ValueError(f'{path}/maps/{name}: expected id and region')
        identity = _integer(row['id'], f'{path}/maps/{name}/id', MAX_MAP_ID)
        region = _integer(row['region'], f'{path}/maps/{name}/region', 255)
        if identity in used_ids:
            raise ValueError(f'{path}/maps/{name}: duplicate map identity {identity}')
        used_ids.add(identity)
        maps[name] = MapRecord(name, identity, region)

    scenes = {}
    aliases = {}
    pairs = {}
    for name, row in document['scenes'].items():
        _name(name, f'{path}/scenes')
        location = f'{path}/scenes/{name}'
        if name in maps:
            raise ValueError(f'{location}: name is both a map and a scene')
        if isinstance(row, dict) and 'alias_of' in row:
            if set(row) != {'alias_of', 'reason'} or not isinstance(row['reason'], str) or not row['reason'].strip():
                raise ValueError(f'{location}: expected alias_of and a reason')
            aliases[name] = _name(row['alias_of'], f'{location}/alias_of')
            continue
        if not isinstance(row, dict) or set(row) - {'map', 'visual', 'unused'} or not {'map', 'visual'} <= set(row):
            raise ValueError(f'{location}: expected map, visual and optional unused')
        map_name = row['map']
        if not isinstance(map_name, str) or map_name not in maps:
            raise ValueError(f'{location}: unknown map {map_name!r}')
        visual = _integer(row['visual'], f'{location}/visual', MAX_MAP_ID)
        unused = row.get('unused', False)
        if type(unused) is not bool:
            raise ValueError(f'{location}/unused: expected a boolean')
        pair = map_name, visual
        if pair in pairs:
            raise ValueError(f'{location}: duplicate scene identity, declare an alias of {pairs[pair]!r}')
        pairs[pair] = name
        scenes[name] = SceneRecord(name, map_name, visual, unused)

    for name, primary in aliases.items():
        if primary not in scenes or primary in aliases or scenes[primary].unused:
            raise ValueError(f'{path}/scenes/{name}/alias_of: expected an active primary scene, got {primary!r}')
        record = scenes[primary]
        scenes[name] = SceneRecord(name, record.map_name, record.visual, False, primary)
    return MapCatalog(maps, {name: scenes[name] for name in document['scenes']})
