"""Read the canonical event contract and generate compiled executor metadata."""
import argparse
import json
from pathlib import Path
import re


ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / 'schemas/event_operations.json'
IMPLEMENTATIONS = {
    'control': 'src/story/events.cpp',
    'event': 'src/story/event_actions.cpp',
    'scene': 'src/story/scene_actions.cpp',
}
FIELD_KINDS = {'integer', 'boolean', 'string', 'array', 'object', 'condition'}
COMPILED_STORY_SCHEMA = 6


def read_contract(path=SOURCE):
    value = json.loads(path.read_bytes())
    if value['schema'] != 1:
        raise ValueError(f'{path}: unsupported event contract schema')
    operations = value['operations']
    for op, entry in operations.items():
        required, optional = entry['required'], entry['optional']
        if (not re.fullmatch('[a-z_]+', op) or entry['executor'] not in IMPLEMENTATIONS
                or required.keys() & optional.keys() or 'op' in required or 'op' in optional):
            raise ValueError(f'{path}/operations/{op}: invalid operation registration')
        unknown = (set(required.values()) | set(optional.values())) - FIELD_KINDS
        if unknown:
            raise ValueError(f'{path}/operations/{op}: unknown types {sorted(unknown)}')
    return operations


OPERATIONS = read_contract()


def operand_fields(operation):
    entry = OPERATIONS[operation]
    return (entry['required'].keys() | entry['optional'].keys()) - {'next', 'targets', 'scene_actions'}


def validate_event_node(node, location):
    if not isinstance(node, dict) or type(node.get('op')) is not str:
        raise ValueError(f'{location}/op: expected a named operation')
    op = node['op']
    if op not in OPERATIONS:
        raise ValueError(f'{location}/op: unknown event operation {op!r}')
    required, optional = (OPERATIONS[op][name] for name in ('required', 'optional'))
    for key in node.keys() - required.keys() - optional.keys() - {'op'}:
        raise ValueError(f'{location}/{key}: unknown {op} field')
    for key in required.keys() - node.keys():
        raise ValueError(f'{location}/{key}: missing {op} field')
    kinds = {'integer': (int,), 'boolean': (bool,), 'string': (str,), 'array': (list,),
             'object': (dict,), 'condition': (bool, dict)}
    if op == 'battle' and node.get('party_source', 'party') not in ('party', 'backup'):
        raise ValueError(f'{location}/party_source: expected party or backup')
    for key, kind in sorted((required | optional).items()):
        if key in node and type(node[key]) not in kinds[kind]:
            raise ValueError(f'{location}/{key}: {op} expects {kind}')


def generate(output):
    for executor, path in IMPLEMENTATIONS.items():
        expected = {op for op, spec in OPERATIONS.items() if spec['executor'] == executor}
        implementation = (ROOT / path).read_text(encoding='utf-8')
        actual = {
            op for op in OPERATIONS
            if re.search(r'case\s+StoryOp::' + ''.join(part.capitalize() for part in op.split('_')) + r'\s*:',
                         implementation)
        }
        if expected != actual:
            raise ValueError(f'{path}: missing handlers {sorted(expected - actual)}, undeclared handlers {sorted(actual - expected)}')
    rows = ['// Generated from schemas/event_operations.json.']
    for op, entry in sorted(OPERATIONS.items()):
        executor = entry['executor'].title()
        rows.append(f'{{"{op}", EventExecutor::{executor}}},')
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text('\n'.join(rows)+'\n', encoding='utf-8')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output', type=Path)
    generate(parser.parse_args().output)
