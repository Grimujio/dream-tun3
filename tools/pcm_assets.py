"""Compile lossless unsigned 8-bit PCM WAV sources with descriptor timing."""
import copy
import wave
from pathlib import Path
from resource_pipeline import digest, safe, read_json


def validate_pcm_code(value, sample_count, location):
    if type(value) is not int or not 0 <= value <= 255 or value and not 1 <= (value & 127) <= sample_count:
        raise ValueError(f'{location}: unknown PCM sample reference {value!r}')


def pcm_descriptors(metadata, compiled=False):
    """A sample descriptor names an identity, a WAV file and a playback delay; the build adds length and hash."""
    samples = metadata.get("samples")
    if (metadata.get("schema") != 2 or set(metadata) != {"schema", "z80_clock", "samples"}
            or not isinstance(samples, list) or not 1 <= len(samples) <= 127):
        raise ValueError('original_pcm.json: expected schema 2 with z80_clock and samples only')
    fields = {"id", "file", "delay"} | ({"length", "sha256"} if compiled else set())
    for index, entry in enumerate(samples, 1):
        if (not isinstance(entry, dict) or set(entry) != fields or type(entry["id"]) is not int or entry["id"] != index
                or not isinstance(entry["file"], str) or Path(entry["file"]).parent.as_posix() != "assets/pcm"
                or type(entry["delay"]) is not int or not 1 <= entry["delay"] <= 255):
            raise ValueError(f"original_pcm.json/samples/{index - 1}: invalid id, file or delay")
    return samples


def compile_pcm(source):
    manifest = read_json(source / 'manifest.json')
    if (manifest['schema'] != 1 or set(manifest) != {'schema', 'encoding', 'files', 'timing'}
            or manifest['encoding'] != 'unsigned8-mono'):
        raise ValueError('Unsupported PCM source schema/encoding')
    metadata = copy.deepcopy(read_json(source / 'original_pcm.json'))
    samples = pcm_descriptors(metadata)
    compiled = {}
    for name, entry in manifest['files'].items():
        if Path(name).parent.as_posix() != 'assets/pcm' or Path(name).suffix != '.bin' or set(entry) != {'source', 'preview_rate'}:
            raise ValueError(f'{name}: invalid runtime PCM path or manifest fields')
        path = safe(source, entry['source'])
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
    for index, entry in enumerate(samples):
        name = entry['file']
        if name not in compiled:
            raise ValueError(f'samples/{index}/file: missing WAV source {name}')
        used.add(name)
        entry['length'] = len(compiled[name])
        entry['sha256'] = digest(compiled[name])
    if used != set(compiled):
        raise ValueError('Unreferenced WAV sources')
    return compiled, metadata
