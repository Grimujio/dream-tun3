"""Generate integration fixtures from current plaintext sources and resource identity."""
import argparse
import hashlib
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT/'tools'), str(ROOT/'tests')]
from character_packages import encode
from native_character_fixture import compile_fixture as native_fixture
from npc_conversation_fixture import compile_fixture as npc_fixture
from unified_event_fixture import compile_fixture as unified_fixture
from event_reward_fixture import compile_fixture as reward_fixture
from resource_build import source_data,encode_json
from resource_pipeline import read_json
from runtime_source_fixtures import compile_runtime_fixtures


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--base', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    output = args.output.resolve()
    if not output.is_relative_to(ROOT) or not output.relative_to(ROOT).parts[0].startswith('build'):
        parser.error('Use an isolated build output')
    base = args.base.resolve()
    manifest_record = read_json(base/'build-manifest.json')
    if manifest_record.get('schema')!=2:raise ValueError('Candidate bundle must use schema 2')
    manifest = manifest_record['files']
    files = {}
    for name, entry in manifest.items():
        raw = (base/name).read_bytes()
        if hashlib.sha256(raw).hexdigest() != entry['sha256']:
            raise ValueError('Candidate resource changed: '+name)
        files[name] = raw
    font=json.loads(files['font_glyphs.json'])
    if set(font)!={'schema','glyphs'} or font['schema']!=1 or not isinstance(font['glyphs'],dict):
        raise ValueError('Recompile the candidate with the current font resource')
    _, documents = source_data(ROOT/'editable_assets')
    from economy_compiler import compile_economy
    economy_inputs = {**files, **{name: encode_json(doc) for name, doc in documents.items()}}
    for name, data in compile_economy(ROOT/'editable_assets', economy_inputs).items():
        if name in documents:documents[name] = json.loads(data)
    products = {'native-character/definition.json': native_fixture(
        ROOT/'editable_assets', files, documents),
        'unified-events/definition.json': unified_fixture(ROOT/'editable_assets', files, documents),
        'event-rewards/definition.json': reward_fixture(ROOT/'editable_assets', files, documents=documents)}
    for mode in ('choice', 'next', 'end'):
        products['npc-conversations/'+mode+'.json'] = npc_fixture(
            ROOT/'editable_assets', files, documents, mode)
    products.update(compile_runtime_fixtures(ROOT/'editable_assets', files, documents))
    for name, value in products.items():
        path = output/name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(encode(value))
    fingerprints = {name: hashlib.sha256(raw).hexdigest() for name, raw in files.items()}
    record = {'schema': 2, 'base_source_id': manifest_record['source_id'], 'base_content_id': manifest_record['content_id'], 'base_tree_sha256': hashlib.sha256(json.dumps(
        fingerprints, sort_keys=True).encode()).hexdigest(), 'resource_count': len(files),
        'fixtures': {name: hashlib.sha256((output/name).read_bytes()).hexdigest() for name in products},
        'scope': 'Current compiler fixtures; historical frozen fixtures are unchanged.'}
    (output/'provenance.json').write_bytes(encode(record))
    print('Generated current-source NPC, character, event, reward and runtime fixtures')


if __name__ == '__main__':
    main()
