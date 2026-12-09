"""Named actor references and placement rows shared by both source import paths."""
from story_schema import fields,name,number,placement as story_placement


def actor_references(actors,characters,npcs,prefix,placements=None,placement_prefix=None):
    if not isinstance(actors,dict):raise ValueError('Story actors must be a table')
    references={};runtime_names=set()
    for key,reference in actors.items():
        name(key)
        if not isinstance(reference,dict):raise ValueError('Invalid story actor reference')
        selector={key:value for key,value in reference.items() if key!='instance'}
        if len(selector)!=1:raise ValueError('Invalid story actor reference')
        kind,alias=next(iter(selector.items()))
        if kind=='placement':
            if not placements or alias not in placements or placement_prefix is None:raise ValueError('Unknown scene NPC placement: '+key)
            declaration=placements[alias]
            if not isinstance(declaration,dict) or declaration.get('npc') not in npcs:raise ValueError('Invalid scene NPC placement reference: '+key)
            runtime_name=placement_prefix+alias;identity=number(npcs[declaration['npc']],255,1)
            if 'instance' in reference and reference['instance']!=runtime_name:raise ValueError('Placed NPC identity cannot be overridden')
            if len(runtime_name.encode('utf-8'))>128 or any(ord(c)<32 for c in runtime_name):raise ValueError('Story actor name outside runtime limit')
            if runtime_name in runtime_names:raise ValueError('Duplicate runtime actor name: '+runtime_name)
            runtime_names.add(runtime_name)
            references[key]={'actor':runtime_name,'reference':{'kind':'npc','id':identity},'lifetime':'layout'}
            continue
        table=characters if kind=='character' else npcs if kind=='npc' else {}
        if alias not in table:raise ValueError('Unknown actor reference: '+key)
        identity=number(table[alias],255,1)
        runtime_name=reference.get('instance',prefix+key)
        if not isinstance(runtime_name,str) or not runtime_name or len(runtime_name.encode('utf-8'))>128 or any(ord(c)<32 for c in runtime_name):raise ValueError('Story actor name outside runtime limit')
        if runtime_name in runtime_names:raise ValueError('Duplicate runtime actor name: '+runtime_name)
        runtime_names.add(runtime_name)
        references[key]={'actor':runtime_name,'reference':{'kind':kind,'id':identity}}
    return references


def target_reference(reference):
    target={'actor':reference['actor']}
    if reference.get('lifetime')=='layout':target.update(reference=reference['reference'],lifetime='layout')
    return target


def actor_pose(reference,pose,context='',jumpable=None):
    pose=number(pose,16)
    if reference['kind']=='npc' and pose==16 and (jumpable is None or reference['id'] not in jumpable):
        raise ValueError('NPC jump pose outside resource layout'+(': '+context if context else ''))
    return pose


def actor_placement(references,row,jumpable=None):
    fields(row,('actor','at'),('facing','frame','pose'))
    if row['actor'] not in references:raise ValueError('Unknown scene actor: '+str(row['actor']))
    reference=references[row['actor']];at=story_placement(row,1048576,-1048576)
    if reference.get('lifetime')=='layout':raise ValueError('Existing NPC placement cannot be cast; move it directly')
    actor_pose(reference['reference'],at[2],row['actor'],jumpable)
    return {'op':'place_actor',**reference,'position':at}
