"""Compile the declared mainline; no imported graph or node identities are read."""
import copy
from story_schema import FACINGS,fields,name,number,pixel_coordinate,grid_coordinate,placement,facing_pose
from event_symbols import EventSymbols
from mainline_text import compile_dialogue
from scene_actions import actor_placement, actor_pose
from event_operations import EventOperations,shared_operation,event_edges,compile_condition,declared_party_capacity,REACTION_EFFECTS

from event_contract import COMPILED_STORY_SCHEMA,OPERATIONS,operand_fields,validate_event_node

# Scalar action parameters.
SCALARS={'wait':'ticks','set_walk_speed':'speed','inn_restore':'fee'}
# Packed values and resource selectors become symbolic references in the source.
SYMBOLS={'full_screen_message':('narration','narrations'),
         'music':('track','music'),'sound':('sound','sounds')}


def validate_operands(node,location):
    try:
        op=node['op']
        validate_event_node(node,location)
        for field in ('value','map','visual','x','y','speed','asynchronous','kind'):
            if field in node:
                if op=='position_actor' and field in ('x','y'):pixel_coordinate(node[field])
                else:number(node[field],65535)
        if op=='set_walk_speed' and node['value'] not in (0,1,2,4):raise ValueError('Unsupported scene movement speed')
        if op=='branch_facing':
            targets=node['targets']
            if not isinstance(targets,dict) or set(targets)!=set(FACINGS):raise ValueError('Invalid facing branch table')
        if op=='branch_flag_count':
            targets=node['targets']
            if not isinstance(targets,dict) or not 1<=len(targets)<=256:raise ValueError('Invalid counted branch table')
            for case in targets:
                if not isinstance(case,str) or str(number(int(case),255))!=case:raise ValueError('Invalid counted branch case: '+str(case))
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
                number(row['position'][2],16)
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
        if node['op']=='building_command':
            name(node['building']);name(node['part'])
            if node['action'] not in ('open','close','set_open','set_closed','toggle'):raise ValueError('Unknown building action: '+str(node['action']))
            if type(node['await']) is not bool:raise ValueError('Invalid building_command await flag')
    except (KeyError,TypeError,ValueError) as error:raise ValueError(location+': '+str(error)) from error


def compile_graph(source,glyph_bank=None,linker=None,npc_scenes=None,npc_dialogues=None,selection=None,
                  buildings=None,catalog=None,progress_flags=None,source_root=None):
    fields(source,('package','characters','npcs','actors','maps','dialogues','events','entries','start','world'),('conversations','state','items','conditions','scene_actors','triggers','battles','rewards','regions','npc_placements','resources','symbols'))
    symbols=EventSymbols(source['package'],source['events']);roles=set(source['actors'])
    if len(roles)!=len(source['actors']):raise ValueError('Duplicate scene role')
    character_ids=source['characters']
    if npc_scenes is None or npc_dialogues is None or progress_flags is None:
        raise ValueError('Scene, dialogue and progress flag declarations are required')
    if catalog is None:raise ValueError('A map catalog is required')
    npc_groups=npc_dialogues['groups']
    progress_flags=set(progress_flags)
    map_regions={}
    for key,mapping in source['maps'].items():
        fields(mapping,('region',))
        record=catalog.map(catalog.scene(key).map_name);region=number(mapping['region'],255)
        if record.region!=region:
            raise ValueError(f'Scene {key} declares region {region} but map {record.name} is region {record.region}')
        map_id=record.id
        if map_regions.setdefault(str(map_id),region)!=region:
            raise ValueError(f'Map {map_id} is declared in two regions')
    def actor_reference(reference):
        if not isinstance(reference,dict) or len(reference)!=1:raise ValueError('Invalid typed mainline actor reference')
        kind,alias=next(iter(reference.items()))
        if kind=='character' and alias in character_ids:return {'kind':'character','id':number(character_ids[alias],255,1)}
        if kind=='npc' and alias in source['npcs']:return {'kind':'npc','id':number(source['npcs'][alias],255,1)}
        raise ValueError('Unknown typed mainline actor reference: '+str(reference))
    def role(alias):
        if alias not in roles:raise ValueError('Unknown mainline scene role: '+str(alias))
        return name(alias)
    symbol_tables=source.get('symbols',{})
    def symbol(table,alias):
        if alias not in symbol_tables.get(table,{}):raise ValueError('Unknown mainline resource alias: '+str(alias))
        return symbol_tables[table][alias]
    world=source['world'];fields(world,('schema','party_roles','following_roles','retained_party_members','falling_effect_delays','map_music','start','system_battle'))
    if type(world['schema']) is not int or world['schema']!=3:raise ValueError('Unsupported world declaration schema')
    if not isinstance(world['party_roles'],list) or not 1<=len(world['party_roles'])<=12 or len(set(world['party_roles']))!=len(world['party_roles']):raise ValueError('Invalid party roles')
    for actor in world['party_roles']:name(actor)
    if not isinstance(world['following_roles'],list) or len(set(world['following_roles']))!=len(world['following_roles']) or any(actor not in world['party_roles'] for actor in world['following_roles']):raise ValueError('Invalid following roles')
    if not isinstance(world['retained_party_members'],list) or any(id not in character_ids.values() for id in world['retained_party_members']):raise ValueError('Unknown retained party member')
    graph={key:copy.deepcopy(value) for key,value in world.items() if key not in ('start','system_battle')}
    if 'map_music' in graph:
        graph['map_music']={str(catalog.map_id(key)):value for key,value in graph['map_music'].items()}
    start={'map':0,'visual':0,'event':0,'gold':0}
    start.update({key:copy.deepcopy(value) for key,value in world['start'].items() if key not in start})
    graph.update(schema=COMPILED_STORY_SCHEMA,nodes={},entries={},start=start,
                 dialogues={},roles=list(source['actors']),map_regions=map_regions)
    resolve=lambda event,value:linker.target(source['package'],event,value) if linker else symbols.target(event,value)
    glyph_bank=glyph_bank if glyph_bank is not None else {}
    selected = source['events']
    if selection is not None:
        names, aliases = selection
        selected = {event: source['events'][event] for event in source['events'] if event in names}
        aliases = aliases | {row.get('dialogue') for definition in selected.values() for row in definition['steps']}
    profiles={}
    for alias, definition in source['dialogues'].items():
        if selection is not None and alias not in aliases:
            continue
        name(alias)
        key = source['package']+'/dialogues/'+alias
        profiles[alias] = compile_dialogue(definition, source, glyph_bank, key, progress_flags=progress_flags)
        graph['dialogues'][key] = profiles[alias]
    operations=EventOperations(source,profiles,declared_party_capacity(source),progress_flags=progress_flags,
                               catalog=catalog,source_root=source_root)
    for query in source.get('conditions',{}):compile_condition(source,source['package'],query,progress_flags=progress_flags)
    for event,definition in selected.items():
        rows=definition['steps']
        for index,row in enumerate(rows):
            if row['op'] in ('initialize_actors','grid_paths','pixel_paths','set_party','message','recruit'):
                raise ValueError('Declare named actors, paths and dialogues instead of runtime operands')
            key=symbols.key(event,row['name'])
            try:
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
                elif op=='branch_flag_count':
                    flags=body.pop('flags')
                    if not isinstance(flags,list) or not flags or len(flags)>255 or any(not isinstance(flag,str) or flag not in progress_flags for flag in flags) or len(set(flags))!=len(flags):
                        raise ValueError('Unknown or duplicate counted progress flag')
                    from event_resources import resource_argument
                    node.update(flags=flags,sound=resource_argument(source,'sounds',body.pop('sound')))
                elif op=='set_pose':
                    pose=facing_pose(body)
                    for field in ('facing','frame','pose'):body.pop(field,None)
                    node.update(actor=role(body.pop('actor')),pose=pose)
                elif op=='recruit_character':
                    identity=character_ids[body.pop('character')];inherit=body.pop('inherit_leader')
                    if type(inherit) is not bool:raise ValueError('Invalid mainline recruitment policy')
                    node.update(value=identity,inherit_leader=inherit)
                elif op=='prepare_scene':
                    scene=catalog.scene(body.pop('map'))
                    node.update(map=catalog.map_id(scene.map_name),visual=scene.visual)
                elif op=='set_npc_visibility':
                    map_name=body.pop('map')
                    node['map']=catalog.map_id(map_name)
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
                elif op=='building_command':
                    b_id=name(body.pop('building'));p_name=name(body.pop('part'));act=body.pop('action');aw=body.pop('await')
                    if act not in ('open','close','set_open','set_closed','toggle'):raise ValueError('Unknown building action: '+str(act))
                    if type(aw) is not bool:raise ValueError('Invalid building_command await')
                    if buildings is not None:
                        inst_map={inst['id']:{p['name'] for p in inst['parts']} for inst in buildings['instances']}
                        if b_id not in inst_map or p_name not in inst_map[b_id]:
                            raise ValueError(f'Unknown building part {b_id}.{p_name}')
                    node.update(building=b_id,part=p_name,action=act,await_flag=aw)
                    node['await']=node.pop('await_flag')
                elif op=='move':
                    if body.pop('follow_formation') is not True:raise ValueError('Imported movement must declare formation-following semantics')
                    space=body.pop('space')
                    if space not in ('grid','pixel'):raise ValueError('Unknown imported movement space')
                    node['op']='move_roles';node['space']=space;node['follow_formation']=True;node['paths']=[]
                    for path in body.pop('paths'):
                        fields(path,('actor',),('at','facing','frame','pose','anchor'))
                        if ('at' in path)==('anchor' in path):raise ValueError('Movement path needs position or anchor')
                        if 'anchor' in path:
                            if space!='pixel' or buildings is None:raise ValueError('Anchor target requires pixel space and buildings catalog')
                            anc=path['anchor'];fields(anc,('building','name'))
                            key_anc=(anc['building'],anc['name'])
                            if key_anc not in buildings['anchors']:raise ValueError(f'Unknown building anchor {key_anc}')
                            at=buildings['anchors'][key_anc]
                            if not isinstance(at,list) or len(at)!=3:raise ValueError('Imported movement needs x/y/pose')
                            xy=[pixel_coordinate(value) for value in at[:2]]
                            pose=number(at[2],16)
                        else:
                            at=placement(path,32768,-32768) if space=='grid' else placement(path,1048576,-1048576)
                            xy=[at[0],at[1]]
                            pose=at[2]
                        node['paths'].append({'actor':role(path['actor']),'position':xy+[pose]})
                elif op=='cast':
                    if body.pop('lifetime')!='scene':raise ValueError('Imported cast must declare scene lifetime')
                    node['op']='stage_roles';node['actors']=[]
                    for actor in body.pop('actors'):
                        fields(actor,('actor','reference','conversation'),('at','facing','frame','pose','anchor'))
                        if ('at' in actor)==('anchor' in actor):raise ValueError('Cast actor needs position or anchor')
                        if 'anchor' in actor:
                            if buildings is None:raise ValueError('Anchor target requires buildings catalog')
                            anc=actor['anchor'];fields(anc,('building','name'))
                            key_anc=(anc['building'],anc['name'])
                            if key_anc not in buildings['anchors']:raise ValueError(f'Unknown building anchor {key_anc}')
                            at=buildings['anchors'][key_anc]
                            if not isinstance(at,list) or len(at)!=3:raise ValueError('Imported cast needs x/y/pose')
                            xy=[pixel_coordinate(at[0]),pixel_coordinate(at[1])]
                            pose=number(at[2],16)
                        else:
                            at=placement(actor,1048576,-1048576)
                            xy=[at[0],at[1]]
                            pose=at[2]
                        node['actors'].append({'actor':role(actor['actor']),'reference':actor_reference(actor['reference']),
                                               'position':xy+[pose],'conversation':actor['conversation']})
                        if actor['conversation'] and actor['conversation'] not in npc_groups:raise ValueError('Unknown staged NPC dialogue')
                elif op=='remove_actor':node['actor']=role(body.pop('actor'))
                elif op=='position_actor':node['actor']=role(body.pop('actor'))
                elif op=='reaction':
                    if body.get('effect') not in REACTION_EFFECTS:raise ValueError('Unknown named reaction effect: '+key)
                    node['actors']=[role(actor) for actor in body.pop('actors')]
                if 'participants' in body:
                    rows_participating = body.pop('participants')
                    if node['op'] not in ('stage_roles', 'move_roles') or not isinstance(rows_participating, list) or not 1 <= len(rows_participating) <= 64:
                        raise ValueError('Expected conditional cast or movement participants')
                    seen = set()
                    node['participants'] = []
                    for participant in rows_participating:
                        fields(participant, ('actor', 'at', 'when'), ('facing', 'frame', 'pose'))
                        actor = participant['actor']
                        reference = operations.actor_refs[actor]
                        runtime_actor = reference['actor']
                        if runtime_actor in seen:
                            raise ValueError('Duplicate conditional participant: '+actor)
                        seen.add(runtime_actor)
                        actor_row = {key: participant[key]
                                     for key in ('actor', 'at', 'facing', 'frame', 'pose') if key in participant}
                        if node['op'] == 'stage_roles':
                            action = actor_placement(operations.actor_refs, actor_row, operations.jumpable)
                            operations.placed.add(runtime_actor)
                        else:
                            at = placement(participant, 32768, -32768) if node['space'] == 'grid' \
                                else placement(participant, 1048576, -1048576)
                            action = {'op': 'move_actor', 'actor': runtime_actor,
                                      'position': [at[0], at[1],
                                                   actor_pose(reference['reference'], at[2], actor,
                                                              operations.jumpable)]}
                            operations.moved.add(runtime_actor)
                        node['participants'].append({'when': compile_condition(source, source['package'], participant['when'], progress_flags=progress_flags),
                                                     'operation': action})
                if node['op'] not in OPERATIONS:raise ValueError('Unsupported mainline operation: '+op)
                unexpected=body.keys()-operand_fields(node['op'])
                if 'participants' in body or 'scene_actions' in body:raise ValueError('Unexpected compiled participant operand')
                if unexpected:raise ValueError('Unknown mainline operation fields: '+key+' / '+str(unexpected))
                node.update(body)
                if op not in ('end','invalid','unsupported','branch_facing','branch_flag_count','branch_choice'):
                    next_value=row.get('next',rows[index+1]['name'] if index+1<len(rows) else '$end')
                    node['next']=resolve(event,next_value)
                elif 'next' in row:node['next']=resolve(event,row['next'])
                if 'targets' in row:node['targets']={case:resolve(event,target) for case,target in row['targets'].items()}
                if op=='branch_choice':
                    node['yes']=resolve(event,body.pop('yes'))
                    node['no']=resolve(event,body.pop('no'))
                validate_operands(node,key)
                graph['nodes'][key]=node
            except (KeyError,TypeError,ValueError) as error:
                raise ValueError(f'{key}: {error}') from error
    if selection is not None:
        return graph
    if operations.moved-operations.placed-operations.layout_actors:raise ValueError('Movement actor has no cast declaration: '+str(sorted(operations.moved-operations.placed-operations.layout_actors)))
    # Terminal nodes have the same declared namespace as ordinary steps.
    referenced={target for node in graph['nodes'].values() for target in event_edges(node)}
    for event in source['events']:
        key=symbols.key(event,'$end')
        if key in referenced:
            graph['nodes'][key]={'op':'end'}
    regions=source['regions']
    if not isinstance(regions,dict) or not regions:raise ValueError('Expected named region identities')
    region_ids={}
    for region_name,region_id in regions.items():
        name(region_name)
        if region_name in region_ids:raise ValueError('Duplicate region identity: '+region_name)
        region_ids[region_name]=number(region_id,255)
    entries=source['entries']
    if not isinstance(entries,dict) or not entries:raise ValueError('Expected named region entrances')
    for region_name,mapping in entries.items():
        if region_name not in region_ids:raise ValueError('Unknown entrance region: '+str(region_name))
        if not isinstance(mapping,dict):raise ValueError('Region entrances must map events to trigger lists')
        region=region_ids[region_name]
        entrances=graph['entries'].setdefault(str(region),{})
        for event_name,triggers in mapping.items():
            if not isinstance(triggers,list) or not 1<=len(triggers)<=176:raise ValueError('Invalid entrance trigger list: '+str(event_name))
            node=resolve('',{'event':event_name})
            for trigger in triggers:
                event=number(trigger,65535)
                if str(event) in entrances:raise ValueError('Duplicate region trigger: '+str(event))
                entrances[str(event)]=node
    fields(source['start'],('map','trigger','gold'));scene=catalog.scene(source['start']['map'])
    region=catalog.map(scene.map_name).region
    event=number(source['start']['trigger'],65535)
    if str(event) not in graph['entries'].get(str(region),{}):raise ValueError('Mainline opening trigger is not declared')
    graph['start'].update(map=catalog.map_id(scene.map_name),visual=scene.visual,event=event,gold=number(source['start']['gold'],0xffffffff))
    graph['system_battle']=resolve('',world['system_battle'])
    for node in graph['nodes'].values():
        for target in event_edges(node):
            if target not in graph['nodes'] and (not linker or target not in linker.identities.values()):raise ValueError('Unknown compiled mainline edge: '+target)
    for row in graph['entries'].values():
        if any(key not in graph['nodes'] and (not linker or key not in linker.identities.values()) for key in row.values()):raise ValueError('Missing compiled mainline entrance')
    graph['nodes']=dict(sorted(graph['nodes'].items()))
    return graph
