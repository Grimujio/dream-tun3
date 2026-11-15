"""Validate the editable map rules and publish a named progress resource."""
from character_packages import read_source
from story_schema import fields, name, number


def compile_map_progress(source_root, path, npc_scenes):
    source = read_source(source_root, path)
    fields(source, ('schema', 'flags', 'maps'))
    if source['schema'] != 2:
        raise ValueError('Unsupported map progress schema')
    flags = source['flags']
    if not isinstance(flags, list) or not flags or any(not isinstance(flag, str) for flag in flags):
        raise ValueError('Invalid progress flag declarations')
    for flag in flags:
        name(flag)
    if len(set(flags)) != len(flags):
        raise ValueError('Duplicate progress flag declaration')
    if not isinstance(source['maps'], dict) or set(source['maps']) != set(npc_scenes['maps']):
        raise ValueError('Map progress declarations must cover the scene maps')
    known = set(flags)
    for map_key, rules in source['maps'].items():
        try:
            map_id = number(int(map_key), 65535)
        except (TypeError, ValueError) as error:
            raise ValueError('Invalid progress map identity') from error
        if str(map_id) != map_key or not isinstance(rules, list) or len(rules) > 4096:
            raise ValueError('Invalid progress map rules: ' + map_key)
        for rule in rules:
            fields(rule, ('when', 'cell', 'attribute'))
            condition = rule['when']
            if type(condition) is not bool:
                fields(condition, ('flag',))
                if name(condition['flag']) not in known:
                    raise ValueError('Unknown map progress flag')
            number(rule['cell'], 4095)
            number(rule['attribute'], 255)
    return source
