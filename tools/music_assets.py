"""Validate and compile the editable music pack: one standard PCM WAV per track."""
import io
import wave
from pathlib import Path

from resource_pipeline import read_json, safe
from sfx_assets import validate_wav

MUSIC_DIRECTORY = 'assets/audio'
TRACK_FIELDS = {'command', 'loop_frame', 'file'}
MAX_LOOP_FRAME = 1000000


def validate_music(doc):
    """Check the declarations: unique music IDs, frame-valued loop points and unique WAV paths."""
    if (not isinstance(doc, dict) or set(doc) != {'schema', 'tracks'}
            or type(doc['schema']) is not int or doc['schema'] != 1):
        raise ValueError('music.json: expected schema 1 with tracks only')
    tracks = doc['tracks']
    if not isinstance(tracks, list) or not tracks:
        raise ValueError('music.json: expected a nonempty tracks list')
    commands, files = set(), set()
    for index, track in enumerate(tracks):
        location = f'music.json/tracks/{index}'
        if not isinstance(track, dict) or set(track) != TRACK_FIELDS:
            raise ValueError(f'{location}: expected command, loop_frame and file only')
        if type(track['command']) is not int or not 0 <= track['command'] <= 32767 or track['command'] in commands:
            raise ValueError(f'{location}/command: invalid or duplicate music ID')
        commands.add(track['command'])
        if type(track['loop_frame']) is not int or not 0 <= track['loop_frame'] <= MAX_LOOP_FRAME:
            raise ValueError(f'{location}/loop_frame: expected a frame index')
        name = track['file']
        if (not isinstance(name, str) or Path(name).parent.as_posix() != '.'
                or Path(name).suffix != '.wav' or name in files):
            raise ValueError(f'{location}/file: expected a unique .wav file name')
        files.add(name)
    return tracks


def validate_music_wav(data, loop_frame, location):
    """A track is a standard PCM WAV whose loop frame lies inside it at its own sample rate."""
    validate_wav(data, location)
    with wave.open(io.BytesIO(data), 'rb') as stream:
        rate, frames = stream.getframerate(), stream.getnframes()
    if loop_frame * rate >= frames * 60:
        raise ValueError(f'{location}: loop frame {loop_frame} is outside its {frames} frames at {rate} Hz')


def compile_music(source):
    """Read editable_assets/music: the declarations plus every declared WAV, byte for byte."""
    document = read_json(source / 'music.json')
    tracks = validate_music(document)
    compiled = {}
    for track in tracks:
        # The declared name is relative to the runtime audio directory; the source file sits beside music.json.
        data = safe(source, track['file']).read_bytes()
        location = f'{MUSIC_DIRECTORY}/{track["file"]}'
        validate_music_wav(data, track['loop_frame'], location)
        compiled[location] = data
    extra = sorted(path.name for path in source.glob('*.wav')
                   if path.name not in {track['file'] for track in tracks})
    if extra:
        raise ValueError(f'music: unreferenced WAV files {extra}')
    return compiled, document
