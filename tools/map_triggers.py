"""Link map trigger declarations to named runtime event nodes."""


def compile_map_triggers(files, events, progress, campaign=None, declarations=None,
                         declaration_path='story/map_triggers.json'):
    from story_schema import fields, number
    nodes = {**events['nodes'], **(campaign or {}).get('nodes', {})}
    scenes = {}
    dimensions = {}

    def linked(target, location):
        if not isinstance(target, str) or target not in nodes or nodes[target]['op'] in ('invalid', 'unsupported'):
            raise ValueError(f'{location}: unknown or unavailable event target {target!r}')
        return target

    def attribute_event(value, map_id, location):
        if not 1 <= value <= 175 or value == 80:
            return None
        kind = 'step' if value < 80 else 'bump' if value < 128 else 'interact'
        target = events['entries'].get(str(map_id // 256), {}).get(str(value))
        return {'on': kind, 'target': linked(target, location), 'number': value}

    for name, raw in sorted(files.items()):
        if not name.startswith('assets/scenes/') or not name.endswith('/attributes.bin'):
            continue
        key = name.split('/')[2]
        map_id = int(key.split('_')[0], 16)
        width, height = files[f'assets/scenes/{key}/metadata.bin'][:2]
        if not width or not height or len(raw) != width * height:
            raise ValueError(f'{name}: trigger dimensions disagree with the scene')
        dimensions[key] = width, height
        # Original attributes remain source data for collision and encounter terrain.
        entries = scenes[key] = {}
        for index, value in enumerate(raw):
            event = attribute_event(value, map_id, f'{name}/{index}')
            if event:
                entries[str(index)] = event

    if declarations is not None:
        fields(declarations, ('schema', 'scenes'))
        if declarations['schema'] != 1 or not isinstance(declarations['scenes'], dict):
            raise ValueError(f'{declaration_path}: invalid map trigger declarations')
        for key, rows in declarations['scenes'].items():
            location = f'{declaration_path}/scenes/{key}'
            if key not in dimensions or not isinstance(rows, list):
                raise ValueError(f'{location}: unknown scene or invalid trigger list')
            width, height = dimensions[key]
            authored = set()
            for i, row in enumerate(rows):
                item = f'{location}/{i}'
                try:
                    fields(row, ('on', 'at', 'target'))
                    if not isinstance(row['at'], list) or len(row['at']) != 2:
                        raise ValueError('expected [x,y] coordinates')
                    x = number(row['at'][0], width - 1)
                    y = number(row['at'][1], height - 1)
                    if row['on'] not in ('step', 'bump', 'interact'):
                        raise ValueError('unknown trigger operation')
                    cell = str(y * width + x)
                    if cell in authored:
                        raise ValueError(f'duplicate trigger at {x},{y}')
                    authored.add(cell)
                except ValueError as error:
                    raise ValueError(f'{item}: {error}') from error
                scenes[key][cell] = {'on': row['on'], 'target': linked(row['target'], item), 'number': 0}

    changes = {}
    for map_key, rules in progress['maps'].items():
        changes[map_key] = [attribute_event(row['attribute'], int(map_key), f'map_progress.json/maps/{map_key}/{index}')
                            for index, row in enumerate(rules)]
    return {'schema': 1, 'scenes': scenes, 'progress': changes}
