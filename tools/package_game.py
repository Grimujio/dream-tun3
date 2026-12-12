"""Stage an existing Windows executable and compiled content; never build or test."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import stat
import tempfile
from resource_pack import INDEX_NAME, check_file_list, validated_manifest
from resource_pipeline import atomic_rename

PROJECT = Path(__file__).resolve().parents[1]


def plain(path):
    # Reject Windows junctions and other reparse points as well as symlinks.
    info = path.lstat()
    if path.is_symlink() or getattr(info, 'st_file_attributes', 0) & 0x400:
        raise ValueError('Package input must not be a link/reparse point: ' + str(path))
    return info


def inventory(directory):
    if not stat.S_ISDIR(plain(directory).st_mode):
        raise ValueError('Content input must be a directory')
    result = []
    for base, dirs, files in os.walk(directory, followlinks=False):
        for name in dirs:
            plain(Path(base) / name)
        for name in files:
            path = Path(base) / name
            if not stat.S_ISREG(plain(path).st_mode):
                raise ValueError('Package input must be a regular file: ' + str(path))
            result.append(path)
    return sorted(result)


def require_windows_executable(executable):
    with executable.open('rb') as stream:
        header = stream.read(64)
        if len(header) != 64 or header[:2] != b'MZ':
            raise ValueError('Expected a Windows executable')
        pe_offset = int.from_bytes(header[60:64], 'little')
        if pe_offset < 64 or pe_offset > executable.stat().st_size - 24:
            raise ValueError('Expected a Windows executable')
        stream.seek(pe_offset)
        if stream.read(4) != b'PE\0\0':
            raise ValueError('Expected a Windows executable')


def package(executable, content, destination, runtime_files, revision, runtime_licenses=(),
            *, game_settings, save_repair):
    executable = executable.absolute()
    game_settings = game_settings.absolute()
    save_repair = save_repair.absolute()
    content = content.absolute()
    destination = destination.absolute()
    content_files = {path.relative_to(content).as_posix(): path for path in inventory(content)}
    if INDEX_NAME not in content_files:
        raise ValueError(f'Compiled content is missing {INDEX_NAME}')
    index_bytes = content_files[INDEX_NAME].read_bytes()
    index = validated_manifest(json.loads(index_bytes))
    for name in ('font_glyphs.json', 'opening.json'):
        if name not in index['files']:
            raise ValueError(f'Compiled content index is missing {name}')
    check_file_list(content_files.keys(), index)
    inputs = [(executable, Path('tunshi_game.exe')),
              (game_settings, Path('游戏设置.exe')),
              (save_repair, Path('tunshi_save_repair.exe'))]
    inputs += [(content_files[name], Path('content') / name) for name in [INDEX_NAME, *index['files']]]
    inputs += [(path.absolute(), Path(path.name)) for path in runtime_files]
    inputs += [(path.absolute(), Path("licenses") / path.name) for path in runtime_licenses]
    inputs += [(PROJECT / 'third_party/ymfm/LICENSE', Path('licenses/ymfm.txt')),
               (PROJECT / 'third_party/SDL3.LICENSE.txt', Path('licenses/SDL3.txt')),
               (PROJECT / 'third_party/json.LICENSE.MIT', Path('licenses/nlohmann-json.txt')),
               (PROJECT / 'third_party/unifont/OFL-1.1.txt', Path('licenses/unifont/OFL-1.1.txt')),
               (PROJECT / 'third_party/unifont/COPYING', Path('licenses/unifont/COPYING')),
               (PROJECT / 'README.md', Path('README.md'))]
    # Do not replace any existing output or let an output contain an input.
    if destination.exists() or destination.is_symlink():
        raise ValueError('Package destination already exists: ' + str(destination))
    resolved = destination.resolve()
    for source, _ in inputs:
        if not stat.S_ISREG(plain(source).st_mode):
            raise ValueError('Package input must be a regular file: ' + str(source))
        if source.resolve().is_relative_to(resolved):
            raise ValueError('Package destination contains an input')
    if resolved.is_relative_to(content.resolve()):
        raise ValueError('Package destination must be outside compiled content')
    for path in runtime_files:
        if path.suffix.lower() != '.dll':
            raise ValueError('Runtime additions must be explicitly selected DLL files')
    names = [target.as_posix().casefold() for _, target in inputs]
    if len(set(names)) != len(names):
        raise ValueError('Duplicate package filename (case insensitive)')
    require_windows_executable(executable)
    require_windows_executable(game_settings)
    require_windows_executable(save_repair)
    destination.parent.mkdir(parents=True, exist_ok=True)
    # This owns only a fresh temporary directory; it never cleans a release tree.
    with tempfile.TemporaryDirectory(prefix='.tunshi-package-', dir=destination.parent) as temporary:
        staging = Path(temporary) / 'game'
        staging.mkdir()
        records = []
        for source, target in inputs:
            output = staging / target
            output.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(source, output)
            data = output.read_bytes()
            record = {'bytes': len(data), 'sha256': hashlib.sha256(data).hexdigest()}
            if target.parts[0] == 'content':
                name = target.relative_to('content').as_posix()
                if name == INDEX_NAME:
                    if data != index_bytes:
                        raise ValueError('Resource pack index changed during packaging')
                elif any(record[key] != index['files'][name][key] for key in record):
                    raise ValueError(f'Resource pack size or checksum mismatch: {name}')
            records.append({'path': target.as_posix(), **record})
        manifest = {'schema': 1, 'revision_label': revision,
                    'resource_pack': {key: index[key] for key in ('format', 'schema', 'source_id', 'content_id')},
                    'validation': 'not performed by packaging',
                    'files': sorted(records, key=lambda row: row['path'])}
        (staging / 'package-manifest.json').write_text(
            json.dumps(manifest, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
        # On Windows rename refuses an existing destination, including a race.
        atomic_rename(staging, destination)
    return destination


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--executable', required=True, type=Path)
    parser.add_argument('--game-settings', required=True, type=Path)
    parser.add_argument('--save-repair', required=True, type=Path)
    parser.add_argument('--content', required=True, type=Path)
    parser.add_argument('--output', required=True, type=Path)
    parser.add_argument('--runtime-file', action='append', default=[], type=Path)
    parser.add_argument('--runtime-license', action='append', type=Path, default=[],
                        help='License notice for an explicitly selected toolchain or runtime')
    parser.add_argument('--revision', default='', help='Informational label, not build provenance')
    args = parser.parse_args()
    try:
        result = package(args.executable, args.content, args.output, args.runtime_file,
                         args.revision, args.runtime_license, game_settings=args.game_settings,
                         save_repair=args.save_repair)
    except (OSError, ValueError) as error:
        parser.exit(1, str(error) + '\n')
    print(result)


if __name__ == '__main__':
    main()
