"""Shared speaker semantics for authored dialogue turns, without text re-encoding."""
from story_schema import fields


def speaker_fields(turn,context=''):
    """Carry an explicit speaker name; the displayed name must match the text prefix."""
    fields(turn,('text',),('speaker',))
    if 'speaker' not in turn:return {}
    alias=turn['speaker']
    if alias is None:return {}
    if not isinstance(alias,str) or not alias:
        raise ValueError('Invalid dialogue speaker: '+context+'/'+str(alias))
    text=turn['text']
    if '：' not in text or text.split('：',1)[0]!=alias:
        raise ValueError('Dialogue speaker does not match its text prefix: '+context+'/'+alias)
    return {'speaker':alias}
