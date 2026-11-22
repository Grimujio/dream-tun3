"""Compiled resource pack index and file integrity contract."""
import json
from pathlib import PurePosixPath
import re

from resource_pipeline import digest

INDEX_NAME = 'build-manifest.json'
PACK_FORMAT = 'tunshi-resource-pack'
PACK_VERSION = 3


def fingerprint(entries):
    return digest(json.dumps(entries, sort_keys=True, separators=(',', ':')).encode('utf-8'))


def is_hash(value):
    return isinstance(value, str) and re.fullmatch('[0-9a-f]{64}', value) is not None


def resource_name(name):
    path = PurePosixPath(name)
    return (bool(path.parts) and not path.is_absolute() and path.as_posix() == name
            and '..' not in path.parts and not any(c in name for c in '\\:\0'))


def validated_manifest(manifest):
    if (not isinstance(manifest, dict) or type(manifest.get('schema')) is not int
            or manifest['schema'] != PACK_VERSION or manifest.get('format') != PACK_FORMAT):
        raise ValueError('Unsupported resource pack format or version; compile into a fresh output directory')
    files, inputs = manifest.get('files'), manifest.get('inputs')
    if (not isinstance(files, dict) or not isinstance(inputs, dict)
            or manifest.get('content_id') != fingerprint(files)
            or manifest.get('source_id') != fingerprint(inputs)
            or not all(is_hash(value) for value in inputs.values())):
        raise ValueError('Invalid build manifest identity')
    names = {INDEX_NAME.casefold()}
    for name, entry in files.items():
        if (not resource_name(name) or name.casefold() in names or not isinstance(entry, dict)
                or type(entry.get('bytes')) is not int or not 0 <= entry['bytes'] < 2**64
                or not is_hash(entry.get('sha256'))):
            raise ValueError(f'Invalid resource pack index entry: {name}')
        names.add(name.casefold())
    return manifest


def check_file_list(names, manifest):
    expected = manifest['files'].keys() | {INDEX_NAME}
    missing = sorted(expected - names)
    extra = sorted(names - expected)
    if missing or extra:
        raise ValueError(f'Resource pack file list differs from its index (missing: {missing}, extra: {extra})')


def check_file(name, data, entry):
    if len(data) != entry['bytes'] or digest(data) != entry['sha256']:
        raise ValueError(f'Resource pack size or checksum mismatch: {name}')
