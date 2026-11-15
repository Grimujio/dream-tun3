"""Compile lossless unsigned 8-bit PCM WAV sources with descriptor timing."""
import copy
import wave
from pathlib import Path
from resource_pipeline import digest, safe, read_json


def compile_pcm(source):
    manifest = read_json(source / 'manifest.json')
    if manifest['schema'] != 1 or manifest['encoding'] != 'unsigned8-mono':
        raise ValueError('Unsupported PCM source schema/encoding')
    metadata = copy.deepcopy(read_json(source / 'original_pcm.json'))
    if metadata['schema'] != 2 or 'source_rom_sha256' in metadata or metadata['z80_clock'] != 3579545 or len(metadata['samples']) != 127:
        raise ValueError('Current runtime requires 127 PCM descriptors and the original driver clock')
    compiled = {}
    for name, entry in manifest['files'].items():
        path = safe(source, entry['source'])
        if Path(name).parent.as_posix() != 'assets/pcm' or Path(name).suffix != '.bin':
            raise ValueError(f'{name}: invalid runtime PCM path')
        with wave.open(str(path), 'rb') as stream:
            if (stream.getnchannels(), stream.getsampwidth(), stream.getcomptype()) != (1, 1, 'NONE'):
                raise ValueError(f'{path}: expected uncompressed mono unsigned 8-bit WAV')
            if stream.getframerate() != entry['preview_rate']:
                raise ValueError(f'{path}: preview sample rate changed; edit descriptor delay for runtime timing')
            data = stream.readframes(stream.getnframes())
            if not 1 <= len(data) <= 65535 or len(data) != stream.getnframes():
                raise ValueError(f'{path}: sample length must be 1..65535 complete frames')
        compiled[name] = data
    used = set()
    for index, entry in enumerate(metadata['samples']):
        if entry['id'] != index + 1 or type(entry['delay']) is not int or not 1 <= entry['delay'] <= 255 or entry['next_code'] != 0:
            raise ValueError(f'samples/{index}: invalid id/delay/next_code')
        name = entry['file']
        if name not in compiled:
            raise ValueError(f'samples/{index}/file: missing WAV source {name}')
        used.add(name)
        entry['length'] = len(compiled[name])
        entry['sha256'] = digest(compiled[name])
    if used != set(compiled):
        raise ValueError('Unreferenced WAV sources')
    return compiled, metadata
