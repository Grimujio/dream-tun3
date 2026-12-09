"""Assemble namespace events and progress into the project event graph."""
from story_schema import name, number
from event_symbols import EventSymbols
from event_operations import EventOperations, compile_condition, compile_triggers, declared_party_capacity
from event_resources import validate_resources
from mainline_text import compile_dialogue


def compile_campaign(source, project, documents, files, linker, known, catalog):
    graph = documents['events.json']
    known_items = {row['id'] for row in documents['items.json']['items']}
    glyphs = documents['font_glyphs.json']['glyphs']
    progress = {'state': {}, 'triggers': []}
    progress_flags = set(documents['progress_flags.json']['flags'])
    for namespace in project.namespaces.values():
        package = namespace['package']
        try:
            validate_resources(namespace, documents, catalog)
            for alias, identity in namespace['characters'].items():
                name(alias)
                if type(identity) is not int or identity not in known:
                    raise ValueError(f'Unknown character {alias}')
            for alias, initial in namespace.get('state', {}).items():
                progress['state'][package+'/'+name(alias)] = number(initial, 65535)
            for alias, identity in namespace.get('items', {}).items():
                name(alias)
                number(identity, 65535, 1)
                if identity not in known_items:
                    raise ValueError(f'Unknown campaign item: {alias}')
            for query in namespace.get('conditions', {}).values():
                compile_condition(namespace, package, query, progress_flags=progress_flags)
            target = lambda event, value: linker.target(package, event, value)
            if namespace is not project.entry:
                compile_namespace(source, project, namespace, graph, files, glyphs, target,
                                  party_capacity=declared_party_capacity(project.entry),
                                  progress_flags=progress_flags, catalog=catalog)
            compile_triggers(namespace, target, progress, progress_flags, catalog=catalog)
        except (KeyError, TypeError, ValueError) as error:
            raise ValueError(f'{project.locations[package]}: {error}') from error
    if len(graph['nodes']) > 65536 or len(progress['state']) > 4096 or len(progress['triggers']) > 4096:
        raise ValueError('Story tables outside supported range')
    for index, trigger in enumerate(progress['triggers']):
        for previous in progress['triggers'][:index]:
            if all(trigger[key] == previous[key] for key in ('on', 'map', 'order')) and ('at' not in trigger or 'at' not in previous or trigger['at'] == previous['at']):
                raise ValueError('Ambiguous campaign trigger priority: '+previous['name']+' / '+trigger['name'])
    progress['triggers'].sort(key=lambda row: (row['order'], row['name']))
    graph['campaign'] = progress


def compile_namespace(source, project, namespace, graph, files, glyphs, target, selection=None, party_capacity=None,
                      progress_flags=None, catalog=None):
    from story_schema import fields

    package = namespace['package']
    for alias, mapping in namespace['maps'].items():
        if catalog is None:
            raise ValueError('A map catalog is required')
        fields(mapping, ('region',))
        scene = catalog.scene(alias)
        map_id, visual = catalog.scene_id(alias)
        if f"assets/scenes/{map_id:04X}_{visual:04X}/metadata.bin" not in files:
            raise ValueError(f'Missing scene: {alias}')
    for identity in namespace.get('npcs', {}).values():
        number(identity, 255, 1)
    events = namespace['events']
    if selection is not None:
        names, aliases = selection
        events = {event: events[event] for event in events if event in names}
        aliases = aliases | {row.get('dialogue') for definition in events.values() for row in definition['steps']}
    profiles = {}
    for alias, declaration in namespace['dialogues'].items():
        if selection is not None and alias not in aliases:
            continue
        identity = package+'/dialogues/'+name(alias)
        try:
            profiles[alias] = compile_dialogue(declaration, namespace, glyphs, identity, progress_flags=progress_flags)
        except (KeyError, TypeError, ValueError) as error:
            raise ValueError(f"{project.location(package, 'dialogues', alias)}/{alias}: {error}") from error
        graph['dialogues'][identity] = profiles[alias]
    operations = EventOperations(namespace, profiles, party_capacity, progress_flags=progress_flags,
                                 catalog=catalog, source_root=source)
    if not events:
        return
    symbols = EventSymbols(package, events)
    for event, definition in events.items():
        rows = definition['steps']
        graph['nodes'][symbols.key(event, '$end')] = {'op': 'end'}
        for index, row in enumerate(rows):
            key = symbols.key(event, row['name'])
            next_value = row.get('next', rows[index+1]['name'] if index+1 < len(rows) else '$end')
            try:
                graph['nodes'][key] = operations.compile(event, row, key, target(event, next_value), target, graph['nodes'])
            except (KeyError, TypeError, ValueError) as error:
                raise ValueError(f"{project.location(package, 'events', event)}: {key}: {error}") from error
    if selection is None and operations.moved - operations.placed - operations.layout_actors:
        raise ValueError('Movement actor has no cast declaration: '+str(sorted(operations.moved-operations.placed-operations.layout_actors)))
