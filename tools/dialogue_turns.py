"""Shared speaker semantics for authored dialogue turns, without text re-encoding."""
from story_schema import fields,number


def speaker_fields(turn,characters,context=''):
    fields(turn,('text',),('speaker',))
    if 'speaker' not in turn:return {}
    alias=turn['speaker']
    if alias is None:return {'speaker_id':0}
    if not isinstance(alias,str) or alias not in characters:
        raise ValueError('Unknown dialogue speaker: '+context+'/'+str(alias))
    return {'speaker_id':number(characters[alias],255,1)}
