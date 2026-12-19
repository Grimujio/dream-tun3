"""Run the project acceptance checks before staging a Windows candidate."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import sys

from resource_build import ROOT, input_fingerprints
from resource_pack import INDEX_NAME, check_file, check_file_list, fingerprint, resource_name, validated_manifest
from resource_pipeline import digest


ACCEPTANCE_ROUTES = {
    'mainline_opening_route': 'mainline-opening-route.json',
    'battle_save_route': 'release-battle-save-route.json',
}


def verify_candidate(candidate, resource_manifest, executables, revision):
    index = json.loads((candidate/'package-manifest.json').read_bytes())
    if index['schema'] != 1 or index['revision_label'] != revision:
        raise ValueError('Candidate package revision does not match the build')
    if index['resource_pack'] != {key: resource_manifest[key] for key in ('format','schema','source_id','content_id')}:
        raise ValueError('Candidate content identity does not match the build')
    entries = {}
    for row in index['files']:
        name = row['path']
        if not resource_name(name) or name in entries:
            raise ValueError(f'Invalid package path: {name}')
        entries[name] = row
    actual = {path.relative_to(candidate).as_posix() for path in candidate.rglob('*') if path.is_file()}
    if actual != entries.keys() | {'package-manifest.json'}:
        raise ValueError('Candidate files do not match package manifest')
    content = candidate/'content'
    check_file_list({name.removeprefix('content/') for name in entries if name.startswith('content/')}, resource_manifest)
    if (validated_manifest(json.loads((content/INDEX_NAME).read_bytes())) != resource_manifest
            or any(entries.get(path.name, {}).get('sha256') != checksum
                   for path, checksum in executables.items())):
        raise ValueError('Candidate executable or resource manifest does not match the build')
    for name, entry in entries.items():
        data = (candidate/name).read_bytes()
        check_file(name, data, entry)
        if name.startswith('content/') and name != f'content/{INDEX_NAME}':
            check_file(name, data, resource_manifest['files'][name.removeprefix('content/')])
    return len(actual)


def git(*args):
    return subprocess.check_output(['git', *args], cwd=ROOT)


def project_inputs():
    paths = git('ls-files', '-z', '--cached', '--others', '--exclude-standard', '--',
                '.github', 'CMakeLists.txt', 'CMakePresets.json', 'README.md', 'requirements.txt',
                'include', 'schemas', 'src', 'tests', 'third_party', 'tools')
    files = [ROOT / os.fsdecode(name) for name in set(paths.split(b'\0')) if name]
    return fingerprint({path.relative_to(ROOT).as_posix(): digest(path.read_bytes())
                        for path in files if path.is_file()})


def check(source, build, output, jobs):
    output.mkdir(parents=True, exist_ok=False)
    report = {'schema': 4, 'passed': False, 'checks': ['launch', *ACCEPTANCE_ROUTES],
              'steps': [], 'failures': [], 'blocked': []}
    environment = os.environ | {'PYTHONUTF8': '1'}

    def run(name, argv, cwd=ROOT, accepted=(0,)):
        log = output / (name + '.log')
        arguments = [str(arg) for arg in argv]
        print(name, flush=True)
        with log.open('wb') as stream:
            result = subprocess.run(arguments, cwd=cwd, env=environment, stdout=stream, stderr=subprocess.STDOUT)
        report['steps'].append({'name': name, 'exit_code': result.returncode, 'log': log.name, 'command': arguments})
        if result.returncode not in accepted:
            result.check_returncode()
        return log

    def record_failure(name, error):
        report['failures'].append({'name': name, 'error': str(error)})

    def attempt(name, action):
        try:
            action()
        except (OSError, ValueError, KeyError, subprocess.CalledProcessError) as error:
            record_failure(name, error)

    remaining = ['package', 'launch', *ACCEPTANCE_ROUTES]

    try:
        report['revision'] = git('rev-parse', 'HEAD').decode('ascii').strip()
        report['project_inputs_id'] = project_inputs()
        report['resource_source_id'] = fingerprint(input_fingerprints(source))
        report['resource_source'] = str(source)
        run('content', [sys.executable, ROOT/'tools/resource_build.py', 'check', '--source', source])
        resources = build/'resources'
        run('configure', ['cmake', '--preset', 'windows-mingw', '-B', build,
                           f'-DPython3_EXECUTABLE={sys.executable}', f'-DTUNSHI_RESOURCE_SOURCE={source}',
                           f'-DTUNSHI_TEST_CONTENT={resources}', '-DBUILD_TESTING=ON'])
        run('build', ['cmake', '--build', build, '--parallel', jobs, '--target', 'tunshi_resources',
                      'tunshi_client', 'tunshi_game_settings', 'tunshi_windows_checks', 'tunshi_route'])
        manifest_path = resources/INDEX_NAME
        manifest = validated_manifest(json.loads(manifest_path.read_bytes()))
        if manifest['source_id'] != report['resource_source_id']:
            raise ValueError('Built resources do not match the checked inputs')
        report['resource_content_id'] = manifest['content_id']
        report['resource_manifest_sha256'] = digest(manifest_path.read_bytes())

        candidate = output/'candidate'
        executable = build/'tunshi_game.exe'
        game_settings = build/'游戏设置.exe'
        remaining.remove('package')
        run('package', [sys.executable, ROOT/'tools/package_game.py', '--executable', executable,
                        '--game-settings', game_settings,
                        '--content', resources, '--output', candidate, '--revision', report['revision'],
                        '--runtime-license', ROOT/'third_party/runtime/COPYING.MinGW-w64-runtime.txt'])
        report['executable_sha256'] = digest(executable.read_bytes())
        report['game_settings_sha256'] = digest(game_settings.read_bytes())
        report['candidate_manifest_sha256'] = digest((candidate/'package-manifest.json').read_bytes())
        report['candidate_files'] = verify_candidate(
            candidate, manifest, {executable: report['executable_sha256'],
                                  game_settings: report['game_settings_sha256']}, report['revision'])
        def launch_candidate():
            launch_cwd = output/'launch-cwd'
            launch_cwd.mkdir()
            launch_output = output/'launch'
            run('launch', [build/'tunshi_windows_checks.exe', 'launch', candidate/'tunshi_game.exe', launch_output],
                cwd=launch_cwd)
            launch = json.loads((launch_output/'report.json').read_bytes())
            if not launch['passed'] or not launch['message_loop_verified'] or any(launch_cwd.iterdir()):
                raise ValueError('Candidate did not complete isolated Windows launch')
            report['launch'] = launch

        remaining.remove('launch')
        attempt('launch', launch_candidate)

        report['routes'] = {}
        def run_route(name, filename):
            route_source = ROOT/'tests/fixtures'/filename
            if not route_source.is_file():
                raise FileNotFoundError(f'Acceptance route fixture is missing: {filename}')
            destination = output/'test-output'/'routes'/name
            run(name, [build/'tunshi_route.exe', candidate/'content', route_source, destination], accepted=(0, 1))
            route_path = destination/'report.json'
            if not route_path.is_file():
                raise ValueError(f'{name}: no route report; see {name}.log')
            route = json.loads(route_path.read_bytes())
            if route['content_id'] != report['resource_content_id'] or route['passed'] != (report['steps'][-1]['exit_code'] == 0):
                raise ValueError(f'{name}: route report does not match its run')
            report['routes'][name] = {'passed': route['passed'], 'frames': route['frames'], 'error': route['error'],
                                      'checkpoint_roundtrips': route['checkpoint_roundtrips'],
                                      'report': route_path.relative_to(output).as_posix(), 'sha256': digest(route_path.read_bytes())}
            if not route['passed']:
                record_failure(name, route['error'])
                return
            if route['real_user_saves_used'] or route['active_battle']:
                raise ValueError(f'{name}: route used a real save or did not return to the field')
            if name == 'battle_save_route':
                won_battle = any(battle.get('outcome') == 'victory' for battle in route['battles'])
                if not won_battle or not route['checkpoint_roundtrips']:
                    raise ValueError(f'{name}: route did not win a battle and complete a save/load round trip')
                continue_output = destination/'continue'
                run('continue', [build/'tunshi_windows_checks.exe', 'continue', candidate/'content',
                                 continue_output, destination/'checkpoint-0.json'])
                continue_report = continue_output/'report.json'
                restored = json.loads(continue_report.read_bytes())
                if (not restored['passed'] or restored['real_user_saves_used'] or
                        any(restored['world'][key] != route['world'][key] for key in ('map', 'visual', 'gold'))):
                    raise ValueError(f'{name}: Continue did not restore the saved field and gold')
                report['continue'] = {'passed': True, 'report': continue_report.relative_to(output).as_posix()}

        for name, filename in ACCEPTANCE_ROUTES.items():
            remaining.remove(name)
            attempt(name, lambda name=name, filename=filename: run_route(name, filename))
        if project_inputs() != report['project_inputs_id'] or fingerprint(input_fingerprints(source)) != report['resource_source_id']:
            raise ValueError('Project or resource inputs changed while checks were running')
        report['passed'] = not report['failures']
    except subprocess.CalledProcessError as error:
        steps = report['steps']
        detail = steps[-1]['log'] if steps else str(error.cmd[0])
        record_failure(steps[-1]['name'] if steps else 'command', f'{detail} exited {error.returncode}')
    except (OSError, ValueError, KeyError) as error:
        record_failure('project acceptance', error)
    finally:
        report['blocked'] = remaining
        (output/'report.json').write_text(json.dumps(report, indent=2, ensure_ascii=False) + '\n', encoding='utf-8')

    for item in report['failures']:
        print(f"FAIL {item['name']} - {item['error']}")
    for name in report['blocked']:
        print(f"BLOCKED {name} - prerequisite unavailable")
    if report['passed']:
        print('All project checks passed')
    print(output/'report.json')
    return report['passed']


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', type=Path, required=True, help='New directory for logs, report and candidate')
    parser.add_argument('--source', type=Path, default=ROOT/'editable_assets', help='Editable resource directory')
    parser.add_argument('--build-dir', type=Path, help='Reuse a Windows MinGW preset build directory')
    parser.add_argument('--jobs', type=int, default=4)
    args = parser.parse_args()
    if args.jobs < 1:
        parser.error('--jobs must be positive')
    output = args.output.resolve()
    try:
        return 0 if check(args.source.resolve(), (args.build_dir or output/'build').resolve(), output, args.jobs) else 1
    except OSError as error:
        parser.exit(1, str(error) + '\n')


if __name__ == '__main__':
    raise SystemExit(main())
