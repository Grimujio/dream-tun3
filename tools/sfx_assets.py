"""Validate and compile the editable sound-effect pack: one standard PCM WAV per command."""
import io
import wave
from pathlib import Path

from resource_pipeline import read_json, safe

SFX_DIRECTORY = 'assets/sfx'
ENTRY_FIELDS = {'id', 'signal', 'usage', 'file'}


def validate_wav(data, location):
    """Accept what the runtime WAV reader accepts: PCM, 8/16-bit, mono/stereo, 8..192 kHz, nonempty."""
    try:
        with wave.open(io.BytesIO(data), 'rb') as stream:
            encoding = (stream.getnchannels(), stream.getsampwidth(), stream.getframerate(), stream.getnframes())
    except (wave.Error, EOFError) as error:
        raise ValueError(f'{location}: invalid WAV file ({error})') from error
    channels, width, rate, frames = encoding
    if channels not in (1, 2) or width not in (1, 2) or not 8000 <= rate <= 192000 or frames < 1:
        raise ValueError(f'{location}: unsupported WAV encoding')


def validate_sfx(doc):
    """Check the declarations: ordered signal names, contiguous IDs, usage notes and WAV paths."""
    if (not isinstance(doc, dict) or set(doc) != {'schema', 'signals', 'sounds'}
            or type(doc['schema']) is not int or doc['schema'] != 1):
        raise ValueError('sfx.json: expected schema 1 with signals and sounds only')
    signals = doc['signals']
    if (not isinstance(signals, list) or not signals
            or any(not isinstance(name, str) or not name for name in signals) or len(set(signals)) != len(signals)):
        raise ValueError('sfx.json: expected a nonempty list of unique signal names')
    sounds = doc['sounds']
    if not isinstance(sounds, list) or not sounds:
        raise ValueError('sfx.json: expected a nonempty sounds list')
    names = set()
    for index, entry in enumerate(sounds):
        location = f'sfx.json/sounds/{index}'
        if not isinstance(entry, dict) or set(entry) != ENTRY_FIELDS:
            raise ValueError(f'{location}: expected id, signal, usage and file only')
        if type(entry['id']) is not int or entry['id'] != index:
            raise ValueError(f'{location}/id: command IDs must be 0..n-1 in order')
        signal = entry['signal']
        if signal is not None and (not isinstance(signal, str) or signal not in signals or signal in names):
            raise ValueError(f'{location}/signal: unknown or duplicate signal name')
        if signal is not None:
            names.add(signal)
        if not isinstance(entry['usage'], str) or not entry['usage']:
            raise ValueError(f'{location}/usage: expected a nonempty usage note')
        name = entry['file']
        # Several commands may name one file; the original door sound is also the chest sound.
        if (not isinstance(name, str) or Path(name).parent.as_posix() != SFX_DIRECTORY
                or Path(name).suffix != '.wav'):
            raise ValueError(f'{location}/file: expected an {SFX_DIRECTORY}/*.wav path')
    if names != set(signals):
        raise ValueError('sfx.json: every signal must name exactly one sound')
    return sounds


def compile_sfx(source):
    """Read editable_assets/sfx: the declarations plus every declared WAV, byte for byte."""
    document = read_json(source / 'sfx.json')
    sounds = validate_sfx(document)
    compiled = {}
    for entry in sounds:
        # The declared path is the runtime path; the source file sits beside sfx.json.
        data = safe(source, Path(entry['file']).name).read_bytes()
        validate_wav(data, entry['file'])
        compiled[entry['file']] = data
    extra = sorted(path.name for path in source.glob('*.wav')
                   if f'{SFX_DIRECTORY}/{path.name}' not in compiled)
    if extra:
        raise ValueError(f'sfx: unreferenced WAV files {extra}')
    return compiled, document
