"""Assemble namespace events and progress into the project event graph."""
from story_schema import name, number
from event_symbols import EventSymbols
from event_operations import EventOperations, compile_condition, compile_triggers, declared_party_capacity
from event_resources import validate_resources
from mainline_text import compile_profiles


def validate_trigger_priorities(triggers):
    groups = {}
    for trigger in triggers:
        key = trigger['on'], trigger['map'], trigger['order']
        group = groups.setdefault(key, {})
        at = tuple(trigger['at']) if 'at' in trigger else None
        if group and (at is None or None in group or at in group):
            previous = group.get(at) or group.get(None) or next(iter(group.values()))
            raise ValueError('Ambiguous campaign trigger priority: '+previous+' / '+trigger['name'])
        group[at] = trigger['name']


def compile_campaign(source, project, documents, linker, known, catalog):
    graph = documents['events.json']
    known_items = {row['id'] for row in documents['items.json']['items']}
    glyphs = documents['font_glyphs.json']['glyphs']
    progress = {'state': {}, 'triggers': []}
    progress_flags = project.flags
    for namespace in project.namespaces.values():
        package = namespace['package']
        try:
            validate_resources(namespace, documents)
            for alias, identity in namespace['characters'].items():
                name(alias)
                if type(identity) is not int or identity not in known:
                    raise ValueError(f'Unknown character {alias}')
            for alias, initial in namespace.get('state', {}).items():
                progress['state'][package+'/'+name(alias)] = number(initial, (1 << 64) - 1)
            for alias, identity in namespace.get('items', {}).items():
                name(alias)
                number(identity, 65535, 1)
                if identity not in known_items:
                    raise ValueError(f'Unknown campaign item: {alias}')
            for query in namespace.get('conditions', {}).values():
                compile_condition(namespace, package, query, progress_flags=progress_flags)
            target = lambda event, value: linker.target(package, event, value)
            if namespace is not project.entry:
                compile_namespace(source, project, namespace, graph, glyphs, target,
                                  party_capacity=declared_party_capacity(project.entry),
                                  progress_flags=progress_flags, catalog=catalog)
            compile_triggers(namespace, target, progress, progress_flags, catalog=catalog)
        except (KeyError, TypeError, ValueError) as error:
            raise ValueError(f'{project.locations[package]}: {error}') from error
    validate_trigger_priorities(progress['triggers'])
    progress['triggers'].sort(key=lambda row: (row['order'], row['name']))
    graph['campaign'] = progress


def compile_namespace(source, project, namespace, graph, glyphs, target, selection=None, party_capacity=None,
                      progress_flags=None, catalog=None):
    package = namespace['package']
    for identity in namespace.get('npcs', {}).values():
        number(identity, 255, 1)
    if not namespace['events']:
        return
    symbols = EventSymbols(package, namespace['events'], namespace.get('blocks'))
    events, profiles = compile_profiles(namespace, symbols, selection, graph, glyphs, progress_flags)
    operations = EventOperations(namespace, profiles, party_capacity, progress_flags=progress_flags,
                                 catalog=catalog, source_root=source)
    for event, rows in events.items():
        graph['nodes'][symbols.key(event, '$end')] = {'op': 'end'}
        for index, row in enumerate(rows):
            key = symbols.key(event, row['name'])
            next_value = symbols.successor(rows, index)
            try:
                graph['nodes'][key] = operations.compile(event, row, key, target(event, next_value), target, graph['nodes'])
            except (KeyError, TypeError, ValueError) as error:
                raise ValueError(f"{project.location(package, 'events', event)}: {key}: {error}") from error
    if selection is None and operations.moved - operations.placed - operations.layout_actors:
        raise ValueError('Movement actor has no cast declaration: '+str(sorted(operations.moved-operations.placed-operations.layout_actors)))
