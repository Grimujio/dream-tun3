"""Run the project acceptance checks before staging a Windows candidate."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import sys

from resource_build import ROOT, input_fingerprints
from resource_pack import INDEX_NAME, fingerprint, validated_manifest
from resource_pipeline import digest


CHECKS = {
    'resource_bundle': 'resource_bundle_tests',
    'inventory_transaction': 'inventory_transaction_tests',
    'battle_session_domain': 'battle_session_domain_tests',
    'mainline_opening_route': 'tunshi_route',
}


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
    report = {'schema': 1, 'passed': False, 'checks': list(CHECKS), 'steps': []}
    environment = os.environ | {'PYTHONUTF8': '1'}

    def run(name, argv):
        log = output / (name + '.log')
        arguments = [str(arg) for arg in argv]
        print(name, flush=True)
        with log.open('wb') as stream:
            result = subprocess.run(arguments, cwd=ROOT, env=environment, stdout=stream, stderr=subprocess.STDOUT)
        report['steps'].append({'name': name, 'exit_code': result.returncode, 'log': log.name, 'command': arguments})
        result.check_returncode()
        return log

    try:
        report['revision'] = git('rev-parse', 'HEAD').decode('ascii').strip()
        report['project_inputs_id'] = project_inputs()
        report['resource_source_id'] = fingerprint(input_fingerprints(source))
        report['resource_source'] = str(source)
        run('content', [sys.executable, ROOT/'tools/resource_build.py', 'check', '--source', source])
        resources = build/'resources'
        run('configure', ['cmake', '--preset', 'windows-mingw', '-B', build,
                          f'-DPython3_EXECUTABLE={sys.executable}', f'-DTUNSHI_RESOURCE_SOURCE={source}',
                          f'-DTUNSHI_TEST_CONTENT={resources}'])
        run('build', ['cmake', '--build', build, '--parallel', jobs, '--target',
                      'tunshi_resources', 'tunshi_game', *CHECKS.values()])
        manifest_path = resources/INDEX_NAME
        manifest = validated_manifest(json.loads(manifest_path.read_bytes()))
        if manifest['source_id'] != report['resource_source_id']:
            raise ValueError('Built resources do not match the checked inputs')
        report['resource_content_id'] = manifest['content_id']
        report['resource_manifest_sha256'] = digest(manifest_path.read_bytes())

        test_pattern = '^(' + '|'.join(CHECKS) + ')$'
        listing = run('test-list', ['ctest', '--test-dir', build, '--show-only=json-v1', '-R', test_pattern])
        planned = {test['name'] for test in json.loads(listing.read_bytes())['tests']}
        if planned != CHECKS.keys():
            raise ValueError(f'Missing CTest checks: {sorted(CHECKS.keys() - planned)}')
        run('tests', ['ctest', '--test-dir', build, '--no-tests=error', '--output-on-failure', '-j', 1, '-R', test_pattern])
        if project_inputs() != report['project_inputs_id']:
            raise ValueError('Project inputs changed while checks were running')

        candidate = output/'candidate'
        executable = build/'tunshi_game.exe'
        run('package', [sys.executable, ROOT/'tools/package_game.py', '--executable', executable,
                        '--content', resources, '--output', candidate, '--revision', report['revision'],
                        '--runtime-license', ROOT/'third_party/runtime/COPYING.MinGW-w64-runtime.txt'])
        report['executable_sha256'] = digest(executable.read_bytes())
        report['candidate_manifest_sha256'] = digest((candidate/'package-manifest.json').read_bytes())
        report['passed'] = True
    except subprocess.CalledProcessError as error:
        steps = report['steps']
        detail = steps[-1]['log'] if steps else str(error.cmd[0])
        report['error'] = f'{detail} exited {error.returncode}'
        if steps:
            print((output/detail).read_text(encoding='utf-8', errors='replace')[-3500:], file=sys.stderr)
    except (OSError, ValueError, KeyError) as error:
        report['error'] = str(error)
    finally:
        (output/'report.json').write_text(json.dumps(report, indent=2, ensure_ascii=False) + '\n', encoding='utf-8')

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
