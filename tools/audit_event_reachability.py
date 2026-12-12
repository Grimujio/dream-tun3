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

from resource_pipeline import decompress_resource

ROOT = Path(__file__).resolve().parents[1]


def node_links(node):
    for field in ('next', 'yes', 'no', 'success', 'failure'):
        if node.get(field):
            label = field
            if node['op'] == 'condition':
                label = {'yes': 'condition true', 'no': 'condition false'}.get(field, field)
            elif node['op'] == 'branch_choice':
                label = {'yes': 'choice yes', 'no': 'choice no'}.get(field, field)
            yield label, node[field]
    if node['op'] in ('branch_facing', 'branch_flag_count'):
        branch = 'facing' if node['op'] == 'branch_facing' else 'flag count'
        for case, target in node['targets'].items():
            yield f'{branch} {case}', target
    for outcome, target in node.get('outcomes', {}).items():
        yield f'battle {outcome}', target


def event_name(node):
    return '/'.join(node.split('/', 2)[:2])


def step_name(node):
    parts = node.split('/', 2)
    return parts[2] if len(parts) == 3 else 'entry'


def diagram(nodes, links, seeds, selected=None):
    all_events = {event_name(key) for key in nodes}
    handoffs = defaultdict(set)
    for key, branches in links.items():
        source = event_name(key)
        for label, target in branches:
            destination = event_name(target)
            if destination == source and label == 'next':
                continue
            if label != 'next' or step_name(target) != 'entry':
                label += f' ({step_name(key)} → {step_name(target)})'
            handoffs[source, destination].add(label)
    if selected is not None:
        if selected not in all_events:
            matches = {event for event in all_events if event.rsplit('/', 1)[-1] == selected}
            if len(matches) != 1:
                raise ValueError(f'Use an existing, unambiguous event name: {selected}')
            selected, = matches
        handoffs = {edge: labels for edge, labels in handoffs.items() if selected in edge}
        shown = {event for edge in handoffs for event in edge} | {selected}
    else:
        shown = {event for edge in handoffs for event in edge if event in all_events}

    def escape(label):
        return ''.join(f'#{ord(char)};' if char in '"#&<>\\|[]{}' else char for char in label)

    identifiers = {name: f'event{index}' for index, name in enumerate(sorted(shown), 1)}
    lines = ['flowchart LR']
    lines += [f'    {key}["{escape(name)}"]' for name, key in identifiers.items()]
    sources = defaultdict(set)
    for node, origins in seeds.items():
        if event_name(node) in shown:
            for origin in origins:
                kind = origin.split(':', 1)[0]
                sources[kind, event_name(node)].add((origin, node))
    source_ids = {kind: f'origin{index}' for index, kind in
                  enumerate(sorted({kind for kind, _ in sources}), 1)}
    lines += [f'    {key}(["{escape(kind)}"])' for kind, key in source_ids.items()]
    for (kind, destination), entries in sorted(sources.items()):
        if selected and kind == 'npc-continuation':
            detail = '<br/>'.join(escape(origin.partition(':')[2]) for origin, _ in sorted(entries))
            suffix = f'|"{detail}"|'
        else:
            suffix = f'|{len(entries)}|' if len(entries) != 1 else ''
        lines.append(f'    {source_ids[kind]} -.->{suffix} {identifiers[destination]}')
    for (source, destination), labels in sorted(handoffs.items()):
        if source in shown and destination in shown:
            label = '<br/>'.join(escape(label) for label in sorted(labels))
            lines.append(f'    {identifiers[source]} -->|"{label}"| {identifiers[destination]}')
    return '\n'.join(lines) + '\n'


def audit(content, mermaid=None, selected=None):
    inputs = {}

    def read(path):
        data = path.read_bytes()
        inputs[str(path.resolve())] = hashlib.sha256(data).hexdigest()
        return data

    def document(name):
        return json.loads(decompress_resource(read(content / name)))

    graph = document('events.json')
    progress = document('map_progress.json')
    map_triggers = document('map_triggers.json')
    npc_dialogues = document('npc_dialogues.json')
    buildings = document('buildings.json')
    if npc_dialogues.get('schema') != 3 or not isinstance(npc_dialogues.get('groups'), dict):
        raise ValueError('Invalid named NPC dialogue resource')
    nodes = dict(graph['nodes'])
    campaign = graph['campaign']
    invalid = {key for key, node in nodes.items() if node['op'] in ('invalid', 'unsupported')}
    edges, incoming, seeds = {}, defaultdict(set), defaultdict(set)
    unresolved = []

    def root(region, event, origin):
        target = graph['entries'].get(str(region), {}).get(str(event))
        if target is None:
            unresolved.append({'region': region, 'event': event, 'origin': origin})
        else:
            seeds[target].add(origin)

    start = graph['start']
    root(graph['map_regions'][str(start['map'])], start['event'], 'new-game')
    seeds[graph['system_battle']].add('random-battle')
    for region, entries in graph['entries'].items():
        for index, target in entries.items():
            seeds[target].add(f'region-entry:{region}/{index}')
    scenes = sorted((content / 'assets/scenes').glob('*/scene.ttsc'))
    for path in scenes:
        data = read(path)
        if len(data) != 82 or data[:8] != b'TTSC\x03\x00\x52\x00' or not re.fullmatch(b'[0-9a-f]{64}', data[18:]):
            raise ValueError(f'Invalid scene container: {path}')
        key = data[18:].decode('ascii')
        body = content / 'assets/scene_bodies' / (key + '.ttsc')
        if hashlib.sha256(decompress_resource(read(body))).hexdigest() != key:
            raise ValueError(f'Invalid scene body: {body}')
    for scene_key, rows in map_triggers['scenes'].items():
        for cell, row in rows.items():
            seeds[row['target']].add(f'map:{scene_key}:{cell}')
    writes = 0
    for map_key, rules in progress['maps'].items():
        for rule in rules:
            writes += 1
            trigger = rule.get('trigger')
            if trigger is not None:
                seeds[trigger['target']].add('progress:' + map_key + '/' + str(rule['cell']))
    npc_continuations = set()
    for group_name, group in npc_dialogues['groups'].items():
        for profile_name, profile in group['profiles'].items():
            for branch, target in profile.get('continuation', {}).items():
                targets = target['regions'].items() if isinstance(target, dict) else [('', target)]
                for region, key in targets:
                    if not isinstance(key, str):
                        raise ValueError('Invalid NPC continuation: ' + group_name)
                    npc_continuations.add(key)
                    seeds[key].add(f'npc-continuation:{group_name}/{profile_name}/{branch}/{region}')
    for index, trigger in enumerate(campaign.get('triggers', [])):
        seeds[trigger['entry']].add(f'campaign-trigger:{index}')
    for instance in buildings['instances']:
        for part in instance['parts']:
            if part['target']:
                seeds[part['target']].add(f'building:{instance["id"]}/{part["name"]}')
    unlinked_edges = []
    for key, node in nodes.items():
        edges[key] = list(node_links(node))
        for label, target in edges[key]:
            if target not in nodes:
                unlinked_edges.append({'source': key, 'branch': label, 'target': target})
            else:
                incoming[target].add(key)
    unlinked_entries = {key: sorted(origins) for key, origins in seeds.items() if key not in nodes}
    parent = {key: None for key in seeds if key in nodes}
    queue = deque(parent)
    while queue:
        key = queue.popleft()
        for _, target in edges[key]:
            if target in nodes and target not in parent:
                parent[target] = key
                queue.append(target)
    reached = sorted(invalid & parent.keys())
    runtime = ['src/story/events.cpp', 'src/story/event_actions.cpp', 'src/story/scene_actions.cpp']
    text = '\n'.join(read(ROOT / path).decode('utf-8') for path in runtime)
    operations_source = read(ROOT / 'src/content/story_catalog_operations.cpp').decode('utf-8')
    enum_names = dict(re.findall(r'case StoryOp::(\w+): return "([^"]+)";', operations_source))
    handlers = {enum_names[value] for value in re.findall(r'case StoryOp::(\w+):', text) if value in enum_names}
    read(ROOT / 'src/story/session.cpp')
    for path in ['src/world/input.cpp', 'src/world/session.cpp', 'src/story/dialogue.cpp',
                 'src/story/npc_conversations.cpp',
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
    if mermaid is not None:
        mermaid.parent.mkdir(parents=True, exist_ok=True)
        mermaid.write_text(diagram(nodes, edges, seeds, selected), encoding='utf-8')
    return {'kind': 'conservative-source-event-reachability', 'inputs_sha256': inputs,
            'nodes': len(nodes), 'scenes': len(scenes), 'progress_writes': writes,
            'events': len({event_name(key) for key in nodes}),
            'npc_continuation_nodes': sorted(npc_continuations), 'seed_nodes': len(seeds),
            'reachable_nodes': len(parent), 'reachable_operations': dict(Counter(nodes[k]['op'] for k in parent)),
            'invalid_nodes': tails, 'reachable_invalid_nodes': reached,
            'unhandled_operation_names': unhandled, 'unresolved_root_requests': unresolved,
            'unlinked_edges': unlinked_edges, 'unlinked_external_entries': unlinked_entries,
            'campaign_present': bool(campaign['state'] or campaign['triggers']),
            'passed': not (reached or unhandled or unresolved or unlinked_edges or unlinked_entries),
            'scope': 'All configured region, new-game, map, building, progress, NPC and campaign entries and '
                     'every graph branch. Operation dispatch coverage checks the names used by the runtime.',
            'runtime_changed': False, 'whole_game_acceptance_complete': False}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--content', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--mermaid', type=Path, help='Export events with graph relations as Mermaid.')
    parser.add_argument('--event', help='Limit the diagram to this event and its immediate neighbors.')
    args = parser.parse_args()
    if args.event and not args.mermaid:
        parser.error('--event requires --mermaid')
    result = audit(args.content.resolve(), args.mermaid, args.event)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(result, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
    print('Source event audit:', result['nodes'], 'nodes,', result['scenes'], 'scenes,',
          len(result['invalid_nodes']), 'invalid boundaries;', len(result['reachable_invalid_nodes']),
          'reachable,', len(result['unhandled_operation_names']), 'unhandled operation names,',
          len(result['unresolved_root_requests']), 'unresolved requests,',
          len(result['unlinked_edges']), 'unlinked graph branches,',
          len(result['unlinked_external_entries']), 'unlinked external entries')
    return 0 if result['passed'] else 1


if __name__ == '__main__':
    raise SystemExit(main())
