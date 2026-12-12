"""Stable character lists shared by formation and scripted battle authoring."""
from story_schema import number


def compile_members(members,characters,capacity,allow_empty=False):
    if not isinstance(members,list) or not 1<=len(members)<=capacity or members[0] is None:
        raise ValueError('Party list needs a leader and at most '+str(capacity)+' members')
    identities=[]
    for member in members:
        if member is None and allow_empty:identities.append(0);continue
        if not isinstance(member,str) or member not in characters:raise ValueError('Unknown party character')
        identity=number(characters[member],0xFFFF_FFFF,1)
        if identity in identities:raise ValueError('Duplicate party character')
        identities.append(identity)
    return identities+[0]*(capacity-len(identities))
