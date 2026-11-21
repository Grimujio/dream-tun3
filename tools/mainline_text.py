"""Compile named plain text while preserving dialogue callbacks."""
import copy
from story_schema import fields, name, number
from dialogue_tokens import compile_tokens


def compile_segment(row,original,bank):
    fields(row,('text',))
    result=copy.deepcopy(original);result['tokens']=compile_tokens(row['text'],bank,'mainline dialogue')
    return result


def compile_dialogue(definition, source, source_root, bank, location):
    from dialogue_turns import speaker_fields
    from event_operations import compile_condition
    from text_sources import hydrate_text

    def turns(rows, terminal):
        if not isinstance(rows, list) or not 1 <= len(rows) <= 64:
            raise ValueError(f'{location}: invalid dialogue length')
        return [{**speaker_fields(row, source['characters'], location),
                 'tokens': compile_tokens(row['text'], bank, f'{location}/{index}'),
                 'end_event': 255 if index + 1 < len(rows) else terminal}
                for index, row in enumerate(rows)]

    if isinstance(definition, list):
        return {'segments': turns(definition, 0)}
    fields(definition, ('segments',), ('variants',))
    segments = []
    for index, row in enumerate(definition['segments']):
        fields(row, ('end_event',), ('speaker_id', 'header_byte', 'stream', 'text'))
        if ('stream' in row) == ('text' in row):
            raise ValueError(f'{location}/{index}: dialogue needs exactly one text source')
        template = {key: value for key, value in row.items() if key not in ('stream', 'text')}
        if 'stream' in row:
            template['tokens'] = {'text_source': row['stream']}
            segment = hydrate_text(template, source_root, bank)
        else:
            segment = compile_segment({'text': row['text']}, template, bank)
        segments.append(segment)
    if not 1 <= len(segments) <= 64:
        raise ValueError(f'{location}: invalid dialogue length')
    profile = {'segments': segments}
    if 'variants' not in definition:
        return profile
    variants = definition['variants']
    if not isinstance(variants, list) or not 1 <= len(variants) <= 64:
        raise ValueError(f'{location}: invalid conditional dialogue list')
    if any(row['end_event'] != (255 if index + 1 < len(segments) else 0)
           for index, row in enumerate(segments)):
        raise ValueError(f'{location}: conditional dialogue cannot change a choice or callback')
    compiled = []
    for index, row in enumerate(variants):
        fields(row, ('when', 'mode', 'before', 'turns'))
        offset = number(row['before'], len(segments))
        mode = row['mode']
        if mode not in ('insert', 'replace') or (mode == 'replace' and (offset or len(variants) != 1)):
            raise ValueError(f'{location}/variants/{index}: conflicting conditional dialogue replacement')
        compiled.append({'when': compile_condition(source, source['package'], row['when']),
                         'mode': mode, 'before': offset, 'segments': turns(row['turns'], 255)})
    profile['variants'] = compiled
    return profile
