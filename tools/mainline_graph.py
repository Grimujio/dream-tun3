"""Compile the declared mainline; no imported graph or node identities are read."""
import copy
from story_schema import fields,name,number,pixel_coordinate,grid_coordinate
from event_symbols import EventSymbols
from dialogue_turns import speaker_fields
from event_operations import EventOperations,shared_operation,event_edges,compile_condition,REACTION_EFFECTS

ACTION_FIELDS={'fade_out': [], 'prepare_scene': ['map', 'visual'], 'commit_scene': [], 'request_map_music': [], 'fade_in': [], 'end': [], 'read_facing': [], 'select': [], 'message': ['value'], 'step_actor': ['actor', 'direction'], 'stage_roles': ['actors'], 'remove_actor': ['actor'], 'move_roles': ['space', 'paths', 'follow_formation'], 'reaction': ['effect', 'actors'], 'set_pose': ['actor', 'pose'], 'wait': ['value'], 'set_hidden_party': ['hidden_roles'], 'formation_from_backup': [], 'battle': ['value'], 'music': ['value'], 'restore_party': [], 'set_progress': ['flag'], 'walk_to': ['x', 'y'], 'set_conversation': ['group', 'stage'], 'set_walk_speed': ['value'], 'set_npc_visibility': ['map', 'visible'], 'fade_white': [], 'fade_from_white': [], 'full_screen_message': ['value'], 'credits': [], 'ending_card': [], 'position_actor': ['actor', 'x', 'y'], 'pixel_walk_animation': ['disabled_roles'], 'grid_walk_animation': ['frozen'], 'flash': [], 'increment_conversation': ['group'], 'invalid': ['reason'], 'shop': ['value'], 'inn_restore': ['value'], 'label': [], 'clear_progress': ['flag'], 'treasure': ['reward'], 'formation_from_party': [], 'restore_health': [], 'select_party_tactic': ['reward'], 'count_progress': ['flags', 'sound'], 'sound': ['value'], 'toggle_progress': ['flag']}

# Scalar action parameters.
SCALARS={'wait':'ticks','set_walk_speed':'speed','inn_restore':'fee'}
# Packed values and resource selectors become symbolic references in the source.
SYMBOLS={'full_screen_message':('narration','narrations'),
         'music':('track','music'),'sound':('sound','sounds')}


def validate_operands(node,location):
    try:
        op=node['op']
        required={'op',*ACTION_FIELDS[op]} if op in ACTION_FIELDS else {'op','value','inherit_leader'}
        if op=='select':required.add('targets')
        elif op not in ('end','invalid','unsupported'):required.add('next')
        fields(node,required,('next',) if op in ('end','invalid','unsupported') else ())
        for field in ('value','map','visual','x','y','speed','asynchronous','kind'):
            if field in node:
                if op=='position_actor' and field in ('x','y'):pixel_coordinate(node[field])
                else:number(node[field],65535)
        if op=='set_walk_speed' and node['value'] not in (0,1,2,4):raise ValueError('Unsupported scene movement speed')
        if op=='walk_to':
            number(node['x'],255);number(node['y'],255)
        if op=='select':
            targets=node['targets']
            if not isinstance(targets,dict) or not 1<=len(targets)<=256:raise ValueError('Invalid scene selection table')
            for case in targets:
                if not isinstance(case,str) or str(number(int(case),255))!=case:raise ValueError('Invalid scene selection case: '+str(case))
        if 'actor' in node:name(node['actor'])
        if node['op']=='set_pose':number(node['pose'],16)
        if node['op']=='stage_roles':
            if not isinstance(node['actors'],list):raise ValueError('Scene actors must be a list')
            staged=set()
            for row in node['actors']:
                if row['actor'] in staged:raise ValueError('Duplicate staged role: '+row['actor'])
                staged.add(row['actor'])
                name(row['actor']);fields(row['reference'],('kind','id'));number(row['reference']['id'],255,1)
                if not isinstance(row['position'],list) or len(row['position'])!=3:raise ValueError('Invalid actor position')
                for coordinate in row['position'][:2]:pixel_coordinate(coordinate)
                number(row['position'][2],16);number(row['facing'],255)
                if row['conversation']:name(row['conversation'])
        if node['op']=='move_roles':
            if not isinstance(node['paths'],list):raise ValueError('Movement paths must be a list')
            targeted=set()
            for row in node['paths']:
                if row['actor'] in targeted:raise ValueError('Duplicate movement role: '+row['actor'])
                targeted.add(row['actor'])
                name(row['actor']);position=row['position']
                if not isinstance(position,list) or len(position)!=3:raise ValueError('Invalid movement target')
                for coordinate in position[:2]:grid_coordinate(coordinate) if node['space']=='grid' else pixel_coordinate(coordinate)
                number(position[2],16)
        if node['op']=='reaction':
            if node.get('effect') not in REACTION_EFFECTS:raise ValueError('Unknown named reaction effect')
            if not isinstance(node['actors'],list):raise ValueError('Reaction actors must be a list')
            for actor in node['actors']:name(actor)
        if node['op']=='set_npc_visibility':
            if not isinstance(node['visible'],list) or len(set(node['visible']))!=len(node['visible']):raise ValueError('Invalid NPC visibility declaration')
            for actor in node['visible']:name(actor)
        if node['op'] in ('set_conversation','increment_conversation'):
            name(node['group'])
            if node['op']=='set_conversation':name(node['stage'])
        if node['op'] in ('set_progress','clear_progress','toggle_progress'):name(node['flag'])
        if node['op']=='set_hidden_party':
            if not isinstance(node['hidden_roles'],list) or len(set(node['hidden_roles']))!=len(node['hidden_roles']):raise ValueError('Invalid hidden role list')
            for actor in node['hidden_roles']:name(actor)
    except (KeyError,TypeError,ValueError) as error:raise ValueError(location+': '+str(error)) from error


def compile_graph(source,source_root,glyph_bank=None,linker=None,npc_scenes=None,npc_dialogues=None,map_progress=None):
    from text_sources import hydrate_text
    fields(source,('schema','package','characters','npcs','actors','maps','dialogues','events','entries','start','world','symbols'),('programs','conversations','state','items','conditions','scene_actors','triggers','battles','rewards','regions','npc_placements','resources'))
    if type(source['schema']) is not int or source['schema']!=2:raise ValueError('Unsupported mainline source schema')
    symbols=EventSymbols(source['package'],source['events']);roles=set(source['actors'])
    if len(roles)!=len(source['actors']):raise ValueError('Duplicate scene role')
    character_ids=source['characters']
    if npc_scenes is None or npc_dialogues is None or map_progress is None:raise ValueError('Scene, dialogue and progress declarations are required')
    npc_groups=npc_dialogues['groups']
    progress_flags=set(map_progress['flags'])
    operation_fields=ACTION_FIELDS
    for key,mapping in source['maps'].items():
        name(key);fields(mapping,('map','visual'));number(mapping['map'],65535);number(mapping['visual'],65535)
    def actor_reference(reference):
        if not isinstance(reference,dict) or len(reference)!=1:raise ValueError('Invalid typed mainline actor reference')
        kind,alias=next(iter(reference.items()))
        if kind=='character' and alias in character_ids:return {'kind':'character','id':number(character_ids[alias],255,1)}
        if kind=='npc' and alias in source['npcs']:return {'kind':'npc','id':number(source['npcs'][alias],49,1)}
        raise ValueError('Unknown typed mainline actor reference: '+str(reference))
    def role(alias):
        if alias not in roles:raise ValueError('Unknown mainline scene role: '+str(alias))
        return name(alias)
    def symbol(table,alias):
        if alias not in source['symbols'].get(table,{}):raise ValueError('Unknown mainline resource alias: '+str(alias))
        return source['symbols'][table][alias]
    world=source['world'];fields(world,('schema','party_roles','following_roles','role_layouts','retained_party_members','reaction_prefix_templates','falling_effect_delays','map_music','start','system_battle'))
    if type(world['schema']) is not int or world['schema']!=2:raise ValueError('Unsupported world declaration schema')
    if not isinstance(world['party_roles'],list) or len(world['party_roles'])!=8 or len(set(world['party_roles']))!=8:raise ValueError('Invalid party roles')
    for actor in world['party_roles']:name(actor)
    if not isinstance(world['following_roles'],list) or len(set(world['following_roles']))!=len(world['following_roles']) or any(actor not in world['party_roles'] for actor in world['following_roles']):raise ValueError('Invalid following roles')
    if not isinstance(world['role_layouts'],dict) or any(actor not in set(source['actors'])|set(world['party_roles']) for actor in world['role_layouts']):raise ValueError('Unknown role layout')
    if not isinstance(world['retained_party_members'],list) or any(id not in character_ids.values() for id in world['retained_party_members']):raise ValueError('Unknown retained party member')
    graph={key:copy.deepcopy(value) for key,value in world.items() if key not in ('start','system_battle')}
    graph.update(nodes={},entries={},start=copy.deepcopy(world['start']),dialogues={},roles=list(source['actors']))
    resolve=lambda event,value:linker.target(source['package'],event,value) if linker else symbols.target(event,value)
    glyph_bank=glyph_bank if glyph_bank is not None else {}
    profiles={};dialogue_names={}
    for alias,definition in source['dialogues'].items():
        name(alias);segments=[]
        if isinstance(definition,list):
            for index,turn in enumerate(definition):
                from mainline_text import compile_segment
                segment=compile_segment({'text':turn['text']},{'end_event':255 if index+1<len(definition) else 0},glyph_bank)
                segment.update(speaker_fields(turn,character_ids,alias));segments.append(segment)
        else:
            fields(definition,('segments',))
            for row in definition['segments']:
                fields(row,('end_event',),('speaker_id','header_byte','stream','text'))
                if ('stream' in row)==('text' in row):raise ValueError('Dialogue needs exactly one text source: '+alias)
                template={key:copy.deepcopy(value) for key,value in row.items() if key not in ('stream','text')}
                if 'stream' in row:
                    template['tokens']={'text_source':row['stream']};segment=hydrate_text(template,source_root,glyph_bank)
                else:
                    from mainline_text import compile_segment
                    segment=compile_segment({'text':row['text']},template,glyph_bank)
                segments.append(segment)
        if not 1<=len(segments)<=64:raise ValueError('Invalid mainline dialogue length: '+alias)
        key=source['package']+'/dialogues/'+alias
        profiles[alias]={'segments':segments};dialogue_names[alias]=key
        graph['dialogues'][key]=profiles[alias]
    operations=EventOperations(source,profiles,dialogue_names)
    for query in source.get('conditions',{}):compile_condition(source,source['package'],query)
    for event,definition in source['events'].items():
        rows=definition['steps']
        for index,row in enumerate(rows):
            if row['op'] in ('initialize_actors','grid_paths','pixel_paths','set_party','message','recruit'):
                raise ValueError('Declare named actors, paths and dialogues instead of runtime operands')
            key=symbols.key(event,row['name'])
            if shared_operation(row):
                next_value=row.get('next',rows[index+1]['name'] if index+1<len(rows) else '$end')
                node=operations.compile(event,row,key,resolve(event,next_value),resolve,graph['nodes'],True)
                graph['nodes'][key]=node
                continue
            op=row['op'];node={'op':op}
            body={k:copy.deepcopy(v) for k,v in row.items() if k not in ('name','op','next','targets')}
            if op in SCALARS:node['value']=number(body.pop(SCALARS[op]),65535)
            elif op in SYMBOLS:
                field,table=SYMBOLS[op];node['value']=symbol(table,body.pop(field))
            elif op=='step_actor':
                actor=role(body.pop('actor'));direction=body.pop('direction')
                if direction not in ('north','south','west','east'):raise ValueError('Unknown step direction')
                node.update(actor=actor,direction=direction)
            elif op=='count_progress':
                flags=body.pop('flags')
                if not isinstance(flags,list) or not flags or len(flags)>255 or any(not isinstance(flag,str) or flag not in progress_flags for flag in flags) or len(set(flags))!=len(flags):
                    raise ValueError('Unknown or duplicate counted progress flag')
                from event_resources import resource_argument
                node.update(flags=flags,sound=resource_argument(source,'sounds',body.pop('sound')))
            elif op=='set_pose':node.update(actor=role(body.pop('actor')),pose=number(body.pop('pose'),16))
            elif op=='recruit_character':
                identity=character_ids[body.pop('character')];inherit=body.pop('inherit_leader')
                if type(inherit) is not bool:raise ValueError('Invalid mainline recruitment policy')
                node.update(value=identity,inherit_leader=inherit)
            elif op=='prepare_scene':node.update(source['maps'][body.pop('map')])
            elif op=='set_npc_visibility':
                node['map']=source['maps'][body.pop('map')]['map']
                visible=body.pop('visible')
                declared={actor['name'] for actor in npc_scenes['maps'][str(node['map'])]['actors']}
                if not isinstance(visible,list) or any(actor not in declared for actor in visible):raise ValueError('Unknown NPC visibility target')
                node['visible']=visible
            elif op=='increment_conversation':
                group=body.pop('group')
                if group not in npc_groups:raise ValueError('Unknown NPC dialogue group')
                node['group']=group
            elif op=='set_conversation':
                group=body.pop('group');stage=body.pop('stage')
                if group not in npc_groups or stage not in [row['name'] for row in npc_groups[group]['stages']]:
                    raise ValueError('Unknown NPC dialogue stage')
                node.update(group=group,stage=stage)
            elif op in ('set_progress','clear_progress','toggle_progress'):
                flag=body.pop('flag')
                if flag not in progress_flags:raise ValueError('Unknown progress flag: '+str(flag))
                node['flag']=flag
            elif op=='grid_walk_animation':
                frozen=body.pop('frozen')
                if type(frozen) is not bool:raise ValueError('Invalid grid walk animation policy')
                node['frozen']=frozen
            elif op=='pixel_walk_animation':
                disabled=body.pop('disabled_roles')
                if not isinstance(disabled,list) or any(not isinstance(actor,str) for actor in disabled) or len(set(disabled))!=len(disabled):
                    raise ValueError('Invalid disabled animation role list')
                node['disabled_roles']=[role(actor) for actor in disabled]
            elif op=='set_hidden_party':
                hidden=body.pop('hidden_roles')
                if not isinstance(hidden,list) or len(set(hidden))!=len(hidden) or any(actor not in world['party_roles'] for actor in hidden):
                    raise ValueError('Unknown hidden party role')
                node['hidden_roles']=hidden
            elif op=='move':
                if body.pop('follow_formation') is not True:raise ValueError('Imported movement must declare formation-following semantics')
                space=body.pop('space')
                if space not in ('grid','pixel'):raise ValueError('Unknown imported movement space')
                node['op']='move_roles';node['space']=space;node['follow_formation']=True;node['paths']=[]
                for path in body.pop('paths'):
                    fields(path,('actor','position'));at=path['position']
                    if not isinstance(at,list) or len(at)!=3:raise ValueError('Imported movement needs x/y/pose')
                    xy=[grid_coordinate(value) if space=='grid' else pixel_coordinate(value) for value in at[:2]]
                    node['paths'].append({'actor':role(path['actor']),'position':xy+[number(at[2],16)]})
            elif op=='cast':
                if body.pop('lifetime')!='scene':raise ValueError('Imported cast must declare scene lifetime')
                node['op']='stage_roles';node['actors']=[]
                for actor in body.pop('actors'):
                    fields(actor,('actor','reference','position','facing','conversation'));at=actor['position']
                    if not isinstance(at,list) or len(at)!=3:raise ValueError('Imported cast needs x/y/pose')
                    node['actors'].append({'actor':role(actor['actor']),'reference':actor_reference(actor['reference']),
                                           'position':[pixel_coordinate(at[0]),pixel_coordinate(at[1]),number(at[2],16)],
                                           'facing':number(actor['facing'],255),'conversation':actor['conversation']})
                    if actor['conversation'] and actor['conversation'] not in npc_groups:raise ValueError('Unknown staged NPC dialogue')
            elif op=='remove_actor':node['actor']=role(body.pop('actor'))
            elif op=='position_actor':node['actor']=role(body.pop('actor'))
            elif op=='reaction':
                if body.get('effect') not in REACTION_EFFECTS:raise ValueError('Unknown named reaction effect: '+key)
                node['actors']=[role(actor) for actor in body.pop('actors')]
            allowed=set(operation_fields.get(node['op'],[]))
            if node['op']=='recruit_character':allowed|={'value','inherit_leader'}
            if set(body)-allowed:raise ValueError('Unknown mainline operation fields: '+key+' / '+str(set(body)-allowed))
            node.update(body)
            if node['op'] not in operation_fields and node['op']!='recruit_character':raise ValueError('Unsupported mainline operation: '+op)
            if op not in ('end','invalid','unsupported','select'):
                next_value=row.get('next',rows[index+1]['name'] if index+1<len(rows) else '$end')
                node['next']=resolve(event,next_value)
            elif 'next' in row:node['next']=resolve(event,row['next'])
            if 'targets' in row:node['targets']={case:resolve(event,target) for case,target in row['targets'].items()}
            validate_operands(node,key)
            graph['nodes'][key]=node
    if operations.moved-operations.placed-operations.layout_actors:raise ValueError('Movement actor has no cast declaration: '+str(sorted(operations.moved-operations.placed-operations.layout_actors)))
    # Terminal nodes have the same declared namespace as ordinary steps.
    referenced={target for node in graph['nodes'].values() for target in event_edges(node)}
    for event in source['events']:
        key=symbols.key(event,'$end')
        if key in referenced:
            graph['nodes'][key]={'op':'end'}
    for alias,target in source['entries'].items():
        fields(target,('region','trigger','target'))
        region=number(target['region'],255);event=number(target['trigger'],65535)
        entrances=graph['entries'].setdefault(str(region),{})
        if str(event) in entrances:raise ValueError('Duplicate region trigger: '+alias)
        entrances[str(event)]=resolve('',target['target'])
    fields(source['start'],('map','entry','gold'));scene=source['maps'][source['start']['map']]
    entry=source['entries'][source['start']['entry']];region,event=entry['region'],entry['trigger']
    if scene['map']//256!=region:raise ValueError('Mainline opening map/entry region mismatch')
    graph['start'].update(map=scene['map'],visual=scene['visual'],event=event,gold=number(source['start']['gold'],0xffffffff))
    graph['system_battle']=resolve('',world['system_battle'])
    for node in graph['nodes'].values():
        for target in event_edges(node):
            if target not in graph['nodes'] and (not linker or target not in linker.identities.values()):raise ValueError('Unknown compiled mainline edge: '+target)
    for row in graph['entries'].values():
        if any(key not in graph['nodes'] and (not linker or key not in linker.identities.values()) for key in row.values()):raise ValueError('Missing compiled mainline entrance')
    graph['nodes']=dict(sorted(graph['nodes'].items()))
    return graph
