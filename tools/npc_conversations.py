"""Compile native named NPC dialogue and map declarations."""
import copy

from character_packages import read_source
from mainline_text import compile_segment
from npc_appearances import resolve as resolve_appearance
from story_schema import fields, name, number, facing_pose, facing_index


def compile_npc_scenes(source_root, scenes):
    """Validate the authored NPC map tables and emit their compiled form."""
    fields(scenes, ('schema', 'maps'))
    if scenes['schema'] != 2:
        raise ValueError('Unsupported NPC declaration schema')
    if not isinstance(scenes['maps'], dict):
        raise ValueError('NPC declarations need named maps')
    known_layouts = read_source(source_root, 'world_layouts.json')['profiles']
    seen = set()
    compiled = {'schema': 2, 'maps': {}}
    for map_key, scene in scenes['maps'].items():
        try:
            map_id = number(int(map_key), 65535)
        except (TypeError, ValueError) as error:
            raise ValueError('Invalid NPC map identity') from error
        if str(map_id) != map_key:
            raise ValueError('Noncanonical NPC map identity')
        fields(scene, ('actors',))
        if not isinstance(scene['actors'], list):
            raise ValueError('Invalid NPC map actor list')
        rows = []
        for actor in scene['actors']:
            fields(actor, ('name', 'appearance', 'at', 'facing', 'conversation', 'visible', 'layout'),
                   ('roaming', 'role', 'frame', 'pose'))
            actor_name = name(actor['name'])
            if actor_name in seen:
                raise ValueError('Duplicate NPC actor identity: ' + actor_name)
            seen.add(actor_name)
            graphic = resolve_appearance(source_root, actor['appearance'],
                                         f'npc_scenes/{map_key}/{actor_name}')
            at = actor['at']
            if not isinstance(at, list) or len(at) != 2:
                raise ValueError('Invalid NPC position')
            for coordinate in at:
                number(coordinate, 65535)
            pose = facing_pose(actor)
            if graphic > 7 and pose == 16:
                raise ValueError('NPC jump pose lacks an image')
            if 'roaming' in actor:
                fields(actor['roaming'], ('area',))
                area = actor['roaming']['area']
                if not isinstance(area, list) or len(area) != 4:
                    raise ValueError('Invalid NPC roaming area: ' + actor_name)
                left, top, right, bottom = (number(value, 65535) for value in area)
                if left > right or top > bottom:
                    raise ValueError('Reversed NPC roaming area: ' + actor_name)
            if type(actor['visible']) is not bool:
                raise ValueError('Invalid NPC visibility')
            if actor['layout'] not in known_layouts:
                raise ValueError('Unknown NPC layout: ' + actor['layout'])
            row = {'name': actor_name, 'graphic': graphic, 'position': [at[0], at[1], pose],
                   'facing': facing_index(actor['facing']) if 'roaming' in actor else 255,
                   'conversation': actor['conversation'], 'visible': actor['visible'],
                   'layout': actor['layout']}
            if 'role' in actor:
                row['role'] = actor['role']
            if 'roaming' in actor:
                row['roaming'] = {'area': list(actor['roaming']['area'])}
            rows.append(row)
        compiled['maps'][map_key] = {'actors': rows}
    return compiled


def compile_project_conversations(manifest, authored, namespaces, documents, source_root, bank, linker, npc_scenes=None):
    source = read_source(source_root, manifest['npc_dialogues'])
    scenes = npc_scenes if npc_scenes is not None else read_source(source_root, manifest['npc_scenes'])
    fields(source, ('schema', 'groups'))
    fields(scenes, ('schema', 'maps'))
    if source['schema'] != 2 or scenes['schema'] != 2:
        raise ValueError('Unsupported NPC declaration schema')
    if not isinstance(source['groups'], dict) or not isinstance(scenes['maps'], dict):
        raise ValueError('NPC declarations need named groups and maps')
    if any(package.get('conversations') or package.get('npc_placements')
           for package in namespaces if package is not authored):
        raise ValueError('NPC declarations belong in the native NPC source')

    def target(value):
        if authored is None:
            raise ValueError('NPC continuation requires a mainline graph')
        if isinstance(value, dict) and 'by_region' in value:
            fields(value, ('by_region',))
            if not isinstance(value['by_region'], dict) or not value['by_region']:
                raise ValueError('Empty NPC region dispatch')
            result = {}
            for region, destination in value['by_region'].items():
                if region not in authored.get('regions', {}):
                    raise ValueError('Unknown NPC region: ' + str(region))
                identity = str(number(authored['regions'][region], 255))
                if identity in result:
                    raise ValueError('Duplicate NPC region identity')
                result[identity] = linker.target(authored['package'], '', destination)
            return {'regions': result}
        return linker.target(authored['package'], '', value)

    def continuation(value):
        if value == 'end':
            return None
        if not isinstance(value, dict):
            raise ValueError('Invalid NPC finish action')
        if 'next' in value:
            fields(value, ('next',))
            return {'next': target(value['next'])}
        fields(value, ('yes', 'no'))
        return {key: target(value[key]) for key in ('yes', 'no')}

    groups = {}
    for group_name, declaration in source['groups'].items():
        name(group_name)
        fields(declaration, ('stages',))
        stages = declaration['stages']
        if not isinstance(stages, list) or not stages:
            raise ValueError('Empty NPC dialogue group: ' + group_name)
        order = []
        profiles = {}
        for stage in stages:
            fields(stage, ('name', 'segments', 'finish'))
            stage_name = name(stage['name'])
            if stage_name in profiles:
                raise ValueError('Duplicate NPC dialogue stage: ' + group_name)
            turns = stage['segments']
            if not isinstance(turns, list) or not 1 <= len(turns) <= 64:
                raise ValueError('Invalid NPC segment count: ' + group_name)
            next_action = continuation(stage['finish'])
            callback = 78 if next_action is not None and 'yes' in next_action else 0
            segments = []
            for index, row in enumerate(turns):
                fields(row, ('text',), ('speaker', 'speaker_id', 'header_byte'))
                template = {key: copy.deepcopy(value) for key, value in row.items()
                            if key in ('speaker_id', 'header_byte')}
                segment = compile_segment({'text': row['text']}, template, bank)
                if 'speaker' in row:
                    if authored is None or row['speaker'] not in authored['characters']:
                        raise ValueError('Unknown NPC dialogue speaker')
                    segment['speaker_id'] = authored['characters'][row['speaker']]
                segment['end_event'] = 255 if index + 1 < len(turns) else callback
                segments.append(segment)
            profile = {'segments': segments}
            if next_action is not None:
                profile['continuation'] = next_action
            profiles[stage_name] = profile
            order.append(stage_name)
        groups[group_name] = {'order': order, 'profiles': profiles}

    seen = set()
    for map_key, scene in scenes['maps'].items():
        fields(scene, ('actors',))
        roles = set()
        for actor in scene['actors']:
            if 'role' in actor:
                role = name(actor['role'])
                if role not in authored['actors'] or role in roles:
                    raise ValueError('Unknown or duplicate NPC scene role: ' + role)
                roles.add(role)
            actor_name = name(actor['name'])
            if actor_name in seen:
                raise ValueError('Duplicate NPC actor identity: ' + actor_name)
            seen.add(actor_name)
            if actor['conversation'] and actor['conversation'] not in groups:
                raise ValueError('Unknown NPC conversation: ' + actor['conversation'])
    documents['npc_dialogues.json'] = {'schema': 2, 'groups': groups}
    documents['npc_scenes.json'] = scenes
