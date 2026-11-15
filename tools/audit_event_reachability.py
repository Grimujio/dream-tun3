"""Audit compiled event boundaries using a conservative closure of current inputs.

This is a read-only content audit, not a simulated route or a semantic proof of
every handler. Include all map cells, progress writes, named NPC continuations,
branch arms and authored continuations, even when a condition excludes some.
"""
import argparse
from collections import Counter, defaultdict, deque
import hashlib
import json
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[1]


def audit(content):
    inputs = {}

    def read(path):
        data = path.read_bytes()
        inputs[str(path.resolve())] = hashlib.sha256(data).hexdigest()
        return data

    graph = json.loads(read(content / 'original_events.json'))
    progress = json.loads(read(content / 'map_progress.json'))
    npc_dialogues = json.loads(read(content / 'npc_dialogues.json'))
    if npc_dialogues.get('schema') != 2 or not isinstance(npc_dialogues.get('groups'), dict):
        raise ValueError('Invalid named NPC dialogue resource')
    nodes = dict(graph['nodes'])
    campaign_path = content / 'story_campaign.json'
    campaign = json.loads(read(campaign_path)) if campaign_path.exists() else {}
    for key, node in campaign.get('nodes', {}).items():
        if key in nodes and nodes[key] != node:
            raise ValueError('Campaign replaces a different mainline node: ' + key)
        nodes[key] = node
    invalid = {key for key, node in nodes.items() if node['op'] in ('invalid', 'unsupported')}
    edges, incoming, seeds = defaultdict(set), defaultdict(list), defaultdict(set)
    unresolved = []

    def root(region, event, origin):
        target=graph['entries'].get(str(region),{}).get(str(event))
        if target is None:
            unresolved.append({'region': region, 'event': event, 'origin': origin})
        else:seeds[target].add(origin)

    start = graph['start']
    root(start['map'] // 256, start['event'], 'new-game')
    seeds[graph['system_battle']].add('random-battle')
    scenes = sorted((content / 'assets/scenes').glob('*/attributes.bin'))
    for path in scenes:
        region = int(path.parent.name.split('_')[0], 16) // 256
        for event in set(read(path)):
            if 1 <= event <= 175 and event != 80:
                root(region, event, 'map:' + path.parent.name)
    writes = 0
    for map_key, rules in progress['maps'].items():
        for rule in rules:
            writes += 1
            event = rule['attribute']
            if 1 <= event <= 175 and event != 80:
                root(int(map_key) // 256, event,
                     'progress:' + map_key + '/' + str(rule['cell']))
    npc_continuations = set()
    for group_name, group in npc_dialogues['groups'].items():
        for profile in group['profiles'].values():
            for target in profile.get('continuation', {}).values():
                targets = target['regions'].values() if isinstance(target, dict) else [target]
                for key in targets:
                    if not isinstance(key, str):
                        raise ValueError('Invalid NPC continuation: ' + group_name)
                    npc_continuations.add(key)
                    seeds[key].add('npc-continuation:' + group_name)
    for trigger in campaign.get('triggers', []):
        seeds[trigger['entry']].add('campaign-trigger')
    for key, node in nodes.items():
        for field in ('next', 'yes', 'no', 'success', 'failure'):
            if isinstance(node.get(field), str):
                edges[key].add(node[field])
        for field in ('targets', 'outcomes'):
            edges[key].update(node.get(field, {}).values())
        for target in edges[key]:
            if target not in nodes:
                raise ValueError('Unlinked edge: ' + key + ' -> ' + target)
            incoming[target].append(key)
    parent = {key: None for key in seeds}
    queue = deque(seeds)
    while queue:
        key = queue.popleft()
        if key not in nodes:
            raise ValueError('Unlinked external entry: ' + key)
        for target in edges[key]:
            if target not in parent:
                parent[target] = key
                queue.append(target)
    reached = sorted(invalid & parent.keys())
    runtime = ['src/story/events.cpp', 'src/story/event_actions.cpp', 'src/story/scene_actions.cpp']
    text = '\n'.join(read(ROOT / path).decode('utf-8') for path in runtime)
    handlers = set(re.findall(r'\bop\s*==\s*"([^"]+)"', text))
    read(ROOT / 'src/story/session.cpp')
    for path in ['src/world/input.cpp', 'src/world/session.cpp', 'src/story/dialogue.cpp',
                 'src/story/npc_conversations.cpp', 'src/story/runtime.cpp', 'src/story/sources.cpp',
                 'src/world/map_progress.cpp', 'src/rules/random.cpp', 'src/story/campaign.cpp']:
        read(ROOT / path)
    operations = {node['op'] for node in nodes.values()} - {'invalid', 'unsupported'}
    unhandled = sorted(operations - handlers)
    tails = []
    for key in sorted(invalid):
        references = [{'region': region, 'events': [int(i) for i, target in row.items() if target == key]}
                      for region, row in graph['entries'].items() if key in row.values()]
        tails.append({'node': key, 'root_references': references,
                      'graph_predecessors': sorted(incoming[key]), 'reachable': key in parent})
    read(Path(__file__))
    return {'kind': 'conservative-source-event-reachability', 'inputs_sha256': inputs,
            'nodes': len(nodes), 'scenes': len(scenes), 'progress_writes': writes,
            'npc_continuation_nodes': sorted(npc_continuations), 'seed_nodes': len(seeds),
            'reachable_nodes': len(parent), 'reachable_operations': dict(Counter(nodes[k]['op'] for k in parent)),
            'invalid_nodes': tails, 'reachable_invalid_nodes': reached,
            'unhandled_operation_names': unhandled, 'unresolved_root_requests': unresolved,
            'campaign_present': campaign_path.exists(),
            'passed': not reached and not unhandled and not unresolved,
            'scope': 'Current configured new-game/map/progress/NPC/campaign entries and every graph branch; '
                     'not arbitrary edited saves or new source packages. Handler-name coverage is not full semantic equivalence.',
            'runtime_changed': False, 'whole_game_acceptance_complete': False}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--content', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    result = audit(args.content.resolve())
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(result, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
    print('Source event audit:', result['nodes'], 'nodes,', result['scenes'], 'scenes,',
          len(result['invalid_nodes']), 'invalid boundaries;', len(result['reachable_invalid_nodes']),
          'reachable,', len(result['unhandled_operation_names']), 'unhandled operation names,',
          len(result['unresolved_root_requests']), 'unresolved requests')
    return 0 if result['passed'] else 1


if __name__ == '__main__':
    raise SystemExit(main())
