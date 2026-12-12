"""Reject moves that cannot inherit their event's transient cast on any route."""

from collections import defaultdict, deque


def _destination_keys(node):
    op = node['op']
    if op == 'condition':
        when = node['when']
        if type(when) is bool:
            return (node['yes' if when else 'no'],)
        return node['yes'], node['no']
    if op == 'branch_choice':
        return node['yes'], node['no']
    if op in ('branch_facing', 'branch_flag_count'):
        return node['targets'].values()
    if op == 'grant_item':
        return node['success'], node['failure']
    if op == 'battle' and 'outcomes' in node:
        return node['outcomes'].values()
    if op in ('end', 'invalid', 'unsupported'):
        return ()
    return (node['next'],) if node.get('next') else ()


def _event(node):
    return '/'.join(node.split('/', 2)[:2])


def _native_name(node, actor):
    # Named layout actors, party seats, and custom runtime instances may exist independently.
    package = node.split('/', 1)[0]
    parts = actor.split('/')
    return len(parts) == 3 and parts[:2] == [package, 'actors'] and bool(parts[2])


def _entrances(documents, graph):
    fresh = {target for slots in graph.get('entries', {}).values() for target in slots.values()}
    for scene in documents.get('map_triggers.json', {}).get('scenes', {}).values():
        fresh.update(rule['target'] for rule in scene.values())
    for rules in documents.get('map_progress.json', {}).get('maps', {}).values():
        fresh.update(rule['trigger']['target'] for rule in rules if rule.get('trigger'))
    for building in documents.get('buildings.json', {}).get('instances', []):
        fresh.update(part['target'] for part in building.get('parts', []) if part.get('target'))

    # NPC continuation, campaign, and encounter code directly resume the story
    # runtime, so they may carry an actor that the graph itself cannot explain.
    resumed = {graph.get('system_battle')}
    resumed.update(trigger['entry'] for trigger in graph.get('campaign', {}).get('triggers', []))
    for group in documents.get('npc_dialogues.json', {}).get('groups', {}).values():
        for profile in group.get('profiles', {}).values():
            for target in (profile.get('continuation') or {}).values():
                if isinstance(target, dict):
                    resumed.update(target.get('regions', {}).values())
                else:
                    resumed.add(target)
    return fresh, resumed


def validate_actor_flow(documents):
    """Check linked event moves supplied in the compiled resource documents.

    The analysis tracks actors that may already have been cast, including
    conditional placements and jumps between events. It ignores effects which
    might remove a cast and allows a move when any incoming route can supply it.
    """
    graph = documents['events.json']
    nodes = graph['nodes']
    local_casts = defaultdict(set)
    for key, node in nodes.items():
        if node['op'] == 'cast_actors':
            for placement in node['operations']:
                actor = placement['actor']
                if _native_name(key, actor):
                    local_casts[_event(key)].add(actor)

    moves = {}
    for key, node in nodes.items():
        if node['op'] != 'move_actors':
            continue
        actors = {target['actor'] for target in node['targets'] if target.get('lifetime') != 'layout'}
        if actors := actors & local_casts[_event(key)]:
            moves[key] = actors
    if not moves:
        return

    tracked = set().union(*moves.values())
    additions = {}
    for key, node in nodes.items():
        cast = {placement['actor'] for placement in node['operations']} if node['op'] == 'cast_actors' else set()
        for participant in node.get('participants', []):
            operation = participant['operation']
            if operation['op'] == 'place_actor':
                cast.add(operation['actor'])
        additions[key] = cast & tracked

    fresh, resumed = _entrances(documents, graph)
    before = {key: set() for key in fresh if key in nodes}
    before.update((key, tracked.copy()) for key in resumed if key in nodes)
    pending = deque(before)
    while pending:
        key = pending.popleft()
        after = before[key] | additions[key]
        for destination in _destination_keys(nodes[key]):
            if destination not in nodes:
                continue
            previous = before.get(destination)
            if previous is None or not after <= previous:
                before[destination] = after | (previous or set())
                pending.append(destination)

    for key, actors in moves.items():
        if key in before and (missing := actors - before[key]):
            raise ValueError(f'{key}: move has no preceding cast for {", ".join(sorted(missing))}')
