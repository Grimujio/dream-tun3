"""Compile indexed graphics from editable source manifests."""
import hashlib
import json
import time
import zlib
from pathlib import Path

from editable_assets import ROOT, pack_atlas, open_indices, write_json, read_json


def digest(data):
    return hashlib.sha256(data).hexdigest()


def compress_resource(data, level=9):
    """Wrap an uncompressed resource in the deterministic TTZ1 zlib container."""
    data = bytes(data)
    return b'TTZ1' + len(data).to_bytes(4, 'little') + zlib.compress(data, level)


def decompress_resource(data):
    """Read a TTZ1 container, or return unframed bytes unchanged."""
    if not bytes(data).startswith(b'TTZ1'):
        return bytes(data)
    size = int.from_bytes(data[4:8], 'little')
    result = zlib.decompress(data[8:])
    if len(result) != size:
        raise ValueError('Compressed resource size mismatch')
    return result


def safe(root, relative):
    path = (root / relative).resolve()
    if not path.is_relative_to(root.resolve()):
        raise ValueError(f'Path escapes resource root: {relative}')
    return path


def protect_project_inputs(path, *inputs):
    path = path.resolve()
    project = ('content', 'editable_assets', 'src', 'include', 'tools', 'tests',
               'docs', 'schemas', 'patches', 'third_party', '.git', '.github')
    protected = [ROOT / name for name in project] + [entry.resolve() for entry in inputs]
    for entry in protected:
        if path.is_relative_to(entry) or entry.is_relative_to(path):
            raise ValueError(f'Output overlaps protected source: {path}')
    return path


def output_directory(path, source, *, allow_existing=False):
    path = protect_project_inputs(path, source)
    if not allow_existing and path.exists() and any(path.iterdir()):
        raise ValueError(f'Output must be empty: {path}')
    return path


def atomic_rename(source, target, *, replace=False, attempts=240, delay=0.025):
    """Move a staged path into place, tolerating transient Windows sharing violations.

    A file scanner or indexer can hold a freshly written path open for seconds
    under load, which makes the atomic move fail with access denied even though
    nothing else touches the path. The move itself stays atomic; only the
    attempt is repeated, and a lasting denial is still reported.
    """
    for attempt in range(attempts):
        try:
            if replace:
                source.replace(target)
            else:
                source.rename(target)
            return
        except PermissionError:
            if attempt + 1 == attempts:
                raise
            time.sleep(delay)


def references(value, pointer=''):
    if isinstance(value, dict):
        for key, child in value.items():
            yield from references(child, pointer + '/' + str(key).replace('~', '~0').replace('/', '~1'))
    elif isinstance(value, list):
        for index, child in enumerate(value):
            yield from references(child, pointer + '/' + str(index))
    elif isinstance(value, str) and value.startswith('assets/'):
        yield pointer, value


def compiled_graphics(source):
    manifest = read_json(source / 'manifest.json')
    if manifest['schema'] != 1 or set(manifest) - {'schema', 'entries', 'descriptor_note'}:
        raise ValueError('Unsupported graphics manifest schema')
    seen = set()
    for entry in manifest['entries']:
        if set(entry) - {'name', 'codec', 'source', 'tiles', 'columns', 'bank', 'descriptor'}:
            raise ValueError(f"{entry['source']}: manifest entries name their inputs; the build computes sizes and hashes")
        name = entry['name']
        safe(source, name)
        if name in seen:
            raise ValueError(f'Duplicate output: {name}')
        seen.add(name)
        path = safe(source, entry['source'])
        try:
            if entry['codec'] == 'indexed8':
                count, columns = entry['tiles'], entry['columns']
                if type(count) is not int or count < 1 or type(columns) is not int or columns < 1:
                    raise ValueError('Positive tile count and columns required')
                image = open_indices(path, (columns * 8, ((count + columns - 1) // columns) * 8))
                data = pack_atlas(image, count, columns)
            else:
                raise ValueError(f"Unknown codec: {entry['codec']}")
        except (ValueError, KeyError, TypeError) as error:
            raise ValueError(f'{path}: {error}') from error
        yield name, data, digest(data)
    for path in sorted((source / 'descriptors').glob('*.json')):
        yield path.name, (json.dumps(read_json(path), ensure_ascii=False, separators=(',', ':')) + '\n').encode('utf-8'), None
