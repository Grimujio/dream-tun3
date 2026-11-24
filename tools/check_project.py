"""Run the project acceptance checks before staging a Windows candidate."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import sys
import xml.etree.ElementTree as ET

from resource_build import ROOT, input_fingerprints
from resource_pack import INDEX_NAME, check_file, check_file_list, fingerprint, resource_name, validated_manifest
from resource_pipeline import digest


DIAGNOSTIC_ROUTES = {
    'mainline_first_journey_route': 'mainline-first-journey-route.json',
    'mainline_northeast_cave_route': 'mainline-northeast-cave-route.json',
    'mainline_yuanshu_approach_route': 'mainline-yuanshu-approach-route.json',
}
REQUIRED_CHECKS = {
    'resource_bundle', 'resource_tools', 'current_source_fixtures', 'native_character',
    'mainline_opening_route', 'mainline_source', 'unified_event', 'npc_conversation',
    'ensemble_event', 'event_domain', 'event_reward', 'story_runtime',
    'scene_motion', 'scene_transition', 'world_view', 'win32_presentation',
    'inventory_transaction', 'armor_crafting', 'economy_integration', 'field_treasure',
    'battle_session_domain', 'battle_interaction', 'bowang_party', 'audio',
    'windows_opening', 'windows_world', 'windows_audio', 'windows_records', 'windows_startup',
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
    report = {'schema': 3, 'passed': False, 'checks': [], 'steps': [], 'failures': [], 'blocked': []}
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
        except (OSError, ValueError, KeyError, subprocess.CalledProcessError, ET.ParseError) as error:
            record_failure(name, error)

    remaining = ['tests', 'package', 'launch', *DIAGNOSTIC_ROUTES]

    try:
        report['revision'] = git('rev-parse', 'HEAD').decode('ascii').strip()
        report['project_inputs_id'] = project_inputs()
        report['resource_source_id'] = fingerprint(input_fingerprints(source))
        report['resource_source'] = str(source)
        run('content', [sys.executable, ROOT/'tools/resource_build.py', 'check', '--source', source])
        resources = build/'resources'
        run('configure', ['cmake', '--preset', 'windows-mingw', '-B', build,
                          f'-DPython3_EXECUTABLE={sys.executable}', f'-DTUNSHI_RESOURCE_SOURCE={source}',
                          f'-DTUNSHI_TEST_CONTENT={resources}', '-DTUNSHI_RESOURCE_TOOL_TESTS=ON'])
        run('build', ['cmake', '--build', build, '--parallel', jobs])
        manifest_path = resources/INDEX_NAME
        manifest = validated_manifest(json.loads(manifest_path.read_bytes()))
        if manifest['source_id'] != report['resource_source_id']:
            raise ValueError('Built resources do not match the checked inputs')
        report['resource_content_id'] = manifest['content_id']
        report['resource_manifest_sha256'] = digest(manifest_path.read_bytes())

        def run_tests():
            excluded = '^(' + '|'.join(DIAGNOSTIC_ROUTES) + ')$'
            listing = run('test-list', ['ctest', '--test-dir', build, '--show-only=json-v1', '-E', excluded])
            planned = {test['name'] for test in json.loads(listing.read_bytes())['tests']}
            for missing in sorted(REQUIRED_CHECKS - planned):
                record_failure(missing, 'Required CTest check was not discovered')
            report['checks'] = sorted(planned)
            junit = output/'ctest.xml'
            run('tests', ['ctest', '--test-dir', build, '--no-tests=error', '--output-on-failure',
                          '-j', 1, '-E', excluded, '--output-junit', junit], accepted=(0, 8))
            failed = [case for case in ET.parse(junit).iter('testcase')
                      if case.find('failure') is not None or case.find('error') is not None]
            for case in failed:
                record_failure(case.attrib['name'], 'CTest failed or could not run this check. See tests.log.')
            if report['steps'][-1]['exit_code'] and not failed:
                record_failure('CTest', 'CTest exited unsuccessfully. See tests.log.')

        remaining.remove('tests')
        attempt('CTest', run_tests)

        candidate = output/'candidate'
        executable = build/'tunshi_game.exe'
        keyboard_settings = build/'tunshi_keyboard_settings.exe'
        remaining.remove('package')
        run('package', [sys.executable, ROOT/'tools/package_game.py', '--executable', executable,
                        '--keyboard-settings', keyboard_settings, '--content', resources, '--output', candidate, '--revision', report['revision'],
                        '--runtime-license', ROOT/'third_party/runtime/COPYING.MinGW-w64-runtime.txt'])
        report['executable_sha256'] = digest(executable.read_bytes())
        report['keyboard_settings_sha256'] = digest(keyboard_settings.read_bytes())
        report['candidate_manifest_sha256'] = digest((candidate/'package-manifest.json').read_bytes())
        report['candidate_files'] = verify_candidate(
            candidate, manifest, {executable: report['executable_sha256'],
                                  keyboard_settings: report['keyboard_settings_sha256']}, report['revision'])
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
            destination = output/'test-output'/'routes'/name
            run(name, [build/'tunshi_route.exe', candidate/'content', ROOT/'tests/fixtures'/filename, destination],
                accepted=(0, 1))
            route_path = destination/'report.json'
            route = json.loads(route_path.read_bytes())
            if route['content_id'] != report['resource_content_id'] or route['passed'] != (report['steps'][-1]['exit_code'] == 0):
                raise ValueError(f'{name}: route report does not match its run')
            if route['fixture_party_level'] != 5000 or route['fixture_party_members'] != [2, 3]:
                raise ValueError(f'{name}: route did not exercise the level-5000 Guan Yu/Zhang Fei fixture')
            report['routes'][name] = {'passed': route['passed'], 'frames': route['frames'], 'error': route['error'],
                                      'fixture_party_level': route['fixture_party_level'],
                                      'report': route_path.relative_to(output).as_posix(), 'sha256': digest(route_path.read_bytes())}
            if not route['passed']:
                record_failure(name, route['error'])

        for name, filename in DIAGNOSTIC_ROUTES.items():
            remaining.remove(name)
            attempt(name, lambda: run_route(name, filename))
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
