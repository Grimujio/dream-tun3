"""Compile named plain text while preserving dialogue callbacks."""
import copy
from story_schema import fields, name, number
from dialogue_tokens import compile_tokens


def end_action(row, location):
    action = row['end_action']
    if action not in ('close', 'next', 'choice', 'event'):
        raise ValueError(f'{location}: unknown dialogue end action {action!r}')
    if action == 'event':
        if 'event' not in row:
            raise ValueError(f'{location}: event dialogue needs an event number')
        number(row['event'], 65535, 1)
    elif 'event' in row:
        raise ValueError(f'{location}: only an event dialogue carries an event number')
    return action


def compile_segment(row,original,bank):
    fields(row,('text',))
    result=copy.deepcopy(original);result['tokens']=compile_tokens(row['text'],bank,'mainline dialogue')
    return result


def compile_dialogue(definition, source, bank, location, progress_flags=None):
    from dialogue_turns import speaker_fields
    from event_operations import compile_condition

    def turns(rows, terminal):
        if not isinstance(rows, list) or not 1 <= len(rows) <= 64:
            raise ValueError(f'{location}: invalid dialogue length')
        return [{**speaker_fields(row, location),
                 'tokens': compile_tokens(row['text'], bank, f'{location}/{index}'),
                 'end_action': 'next' if index + 1 < len(rows) else terminal}
                for index, row in enumerate(rows)]

    if isinstance(definition, list):
        return {'segments': turns(definition, 'close')}
    fields(definition, ('segments',), ('variants',))
    segments = []
    for index, row in enumerate(definition['segments']):
        fields(row, ('end_action', 'text'), ('speaker', 'event'))
        end_action(row, f'{location}/segments/{index}')
        template = {key: value for key, value in row.items() if key != 'text'}
        segments.append(compile_segment({'text': row['text']}, template, bank))
    if not 1 <= len(segments) <= 64:
        raise ValueError(f'{location}: invalid dialogue length')
    profile = {'segments': segments}
    if 'variants' not in definition:
        return profile
    variants = definition['variants']
    if not isinstance(variants, list) or not 1 <= len(variants) <= 64:
        raise ValueError(f'{location}: invalid conditional dialogue list')
    if any(row['end_action'] != ('next' if index + 1 < len(segments) else 'close')
           for index, row in enumerate(segments)):
        raise ValueError(f'{location}: conditional dialogue cannot change a choice or callback')
    compiled = []
    for index, row in enumerate(variants):
        fields(row, ('when', 'mode', 'before', 'turns'))
        offset = number(row['before'], len(segments))
        mode = row['mode']
        if mode not in ('insert', 'replace') or (mode == 'replace' and (offset or len(variants) != 1)):
            raise ValueError(f'{location}/variants/{index}: conflicting conditional dialogue replacement')
        if mode == 'insert' and offset == len(segments):
            raise ValueError(f'{location}/variants/{index}: insert before an existing turn')
        terminal = 'close' if mode == 'replace' else 'next'
        compiled.append({'when': compile_condition(source, source['package'], row['when'], progress_flags=progress_flags),
                         'mode': mode, 'before': offset, 'segments': turns(row['turns'], terminal)})
    profile['variants'] = compiled
    return profile


def compile_profiles(source, symbols, selection, graph, bank, progress_flags):
    """Publish inline text at its owning action and shared text once per namespace."""
    from story_script import symbol

    selected = symbols.programs
    if selection is not None:
        names, aliases = selection
        selected = {key: rows for key, rows in selected.items() if key in names}
        aliases = aliases | {row['dialogue'] for rows in selected.values() for row in rows
                             if isinstance(row.get('dialogue'), str)}
    profiles = {}
    for alias in source['dialogues']:
        symbol(alias)
    for alias, declaration in (source['dialogues'] | symbols.inline).items():
        if selection is not None and alias not in aliases:
            continue
        identity = f"{source['package']}/dialogues/{alias}"
        try:
            profile = compile_dialogue(declaration, source, bank, identity, progress_flags=progress_flags)
        except (KeyError, TypeError, ValueError) as error:
            raise ValueError(f"{identity}: {error}") from error
        profiles[alias] = profile
        graph['dialogues'][identity] = profile
    return selected, profiles
