"""Compile native named NPC dialogue and map declarations."""
import copy

from character_packages import read_source
from mainline_text import compile_segment
from story_schema import fields, name, number
from text_sources import hydrate_text


def compile_project_conversations(manifest, authored, documents, source_root, bank, linker):
    source = read_source(source_root, manifest['npc_dialogues'])
    scenes = read_source(source_root, manifest['npc_scenes'])
    fields(source, ('schema', 'groups'))
    fields(scenes, ('schema', 'maps'))
    if source['schema'] != 2 or scenes['schema'] != 2:
        raise ValueError('Unsupported NPC declaration schema')
    if not isinstance(source['groups'], dict) or not isinstance(scenes['maps'], dict):
        raise ValueError('NPC declarations need named groups and maps')
    if any(package.get('conversations') or package.get('npc_placements')
           for package in (read_source(source_root, path) for path in manifest.get('packages', []))):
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
                fields(row, (), ('text', 'stream', 'speaker', 'speaker_id', 'header_byte'))
                if ('text' in row) == ('stream' in row):
                    raise ValueError('NPC turn needs exactly one text source: ' + group_name)
                template = {key: copy.deepcopy(value) for key, value in row.items()
                            if key in ('speaker_id', 'header_byte')}
                if 'stream' in row:
                    segment = {**template, 'tokens': {'text_source': row['stream']}}
                else:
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
            profiles[stage_name] = hydrate_text(profile, source_root, bank)
            order.append(stage_name)
        groups[group_name] = {'order': order, 'profiles': profiles}

    known_layouts = read_source(source_root, 'world_layouts.json')['profiles']
    seen = set()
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
        roles = set()
        for actor in scene['actors']:
            fields(actor, ('name', 'graphic', 'position', 'facing', 'conversation', 'visible', 'layout'), ('roaming', 'role'))
            if 'role' in actor:
                role = name(actor['role'])
                if role not in authored['actors'] or role in roles:
                    raise ValueError('Unknown or duplicate NPC scene role: ' + role)
                roles.add(role)
            actor_name = name(actor['name'])
            if actor_name in seen:
                raise ValueError('Duplicate NPC actor identity: ' + actor_name)
            seen.add(actor_name)
            graphic = number(actor['graphic'], 49, 1)
            position = actor['position']
            if not isinstance(position, list) or len(position) != 3:
                raise ValueError('Invalid NPC position')
            for coordinate in position[:2]:
                number(coordinate, 65535)
            pose = number(position[2], 16)
            if graphic > 7 and pose == 16:
                raise ValueError('NPC jump pose lacks an image')
            facing = number(actor['facing'], 255)
            if 'roaming' in actor:
                if facing > 3:
                    raise ValueError('Roaming NPC needs a cardinal initial facing: ' + actor_name)
                fields(actor['roaming'], ('area',))
                area = actor['roaming']['area']
                if not isinstance(area, list) or len(area) != 4:
                    raise ValueError('Invalid NPC roaming area: ' + actor_name)
                left, top, right, bottom = (number(value, 65535) for value in area)
                if left > right or top > bottom:
                    raise ValueError('Reversed NPC roaming area: ' + actor_name)
            if type(actor['visible']) is not bool:
                raise ValueError('Invalid NPC visibility')
            if actor['conversation'] and actor['conversation'] not in groups:
                raise ValueError('Unknown NPC conversation: ' + actor['conversation'])
            if actor['layout'] not in known_layouts:
                raise ValueError('Unknown NPC layout: ' + actor['layout'])
    documents['npc_dialogues.json'] = {'schema': 2, 'groups': groups}
    documents['npc_scenes.json'] = scenes
