"""Shared finite operations for mainline and independently declared events."""
import copy
from editable_assets import WORLD_MAX_SIDE_CELLS
from story_schema import fields,name,number,placement,facing_pose,fade_scope
from scene_actions import actor_references,actor_placement,target_reference,actor_pose
from event_rewards import reward_argument
from event_party import compile_members
from event_resources import RESOURCE_OPERATIONS,resource_argument
from event_contract import validate_event_node

REACTION_EFFECTS=('pulse','cycle','drift')


def declared_party_capacity(source):
    """Resolve the formal party width from the compiled world declaration."""
    roles=source.get('world',{}).get('party_roles')
    if isinstance(roles,list) and roles:
        return len(roles)
    characters=source.get('characters',{})
    return max(1,len(characters)) if isinstance(characters,dict) else 1


SIMPLE={'end','jump','wait','dialogue','fade_in','fade_out','fade_white','fade_from_white','flash','restore_health','pan_camera','await_camera','actor_reaction','actor_state','release_actors','field_wave','palette_pulse','toggle_palette_pulse','toggle_screen_overlay','fade_settings','set_formation','remember_formation','restore_formation','scene_sequence','screen_overlay','falling_effect','credits','ending_card','scene_object','walk_leader'}
def shared_operation(row):
    op=row['op']
    return op in SIMPLE or op in {'condition','set_variable','increment_variable','grant_item','reward','treasure','select_party_tactic','choice','scene','release_cast','recruit_character','battle','assemble_formation'} or (op in RESOURCE_OPERATIONS and RESOURCE_OPERATIONS[op][1] in row) or (op=='cast' and 'lifetime' not in row) or (op=='move' and not row.get('follow_formation',False))

def event_edges(node):
    result=[node[key] for key in ('next','yes','no','success','failure') if key in node]
    result+=list(node.get('outcomes',{}).values())
    if node['op'] in ('branch_facing','branch_flag_count'):result+=list(node['targets'].values())
    if node['op']=='branch_choice':result+=[node['yes'],node['no']]
    return result

def building_part(source, alias):
    parts = source.get('building_parts', {})
    if not isinstance(alias, str) or alias not in parts:
        raise ValueError(f'Unknown building part: {alias}')
    return parts[alias]


def compile_condition(source,package,query,depth=0,progress_flags=None):
    state=source.get('state',{});characters=source['characters'];items=source.get('items',{})
    qualified=lambda key:package+'/'+name(key)
    condition=lambda query,depth=0:compile_condition(source,package,query,depth,progress_flags)
    if depth>8:raise ValueError('Campaign condition nesting/cycle limit')
    if isinstance(query,str):
        if query not in source.get('conditions',{}):raise ValueError('Unknown campaign condition: '+query)
        return condition(source['conditions'][query],depth+1)
    if type(query) is bool:return query
    if not isinstance(query,dict) or len(query)!=1:raise ValueError('Invalid campaign condition')
    op,value=next(iter(query.items()))
    if op in ('in_party','active'):
        if value not in characters:raise ValueError('Unknown condition character: '+str(value))
        return {op:characters[value]}
    if op=='state':
        fields(value,('name',),('equals','at_least'))
        if ('equals' in value)==('at_least' in value):raise ValueError('State condition needs one comparison')
        if value['name'] not in state:raise ValueError('Unknown campaign state: '+str(value['name']))
        comparison='equals' if 'equals' in value else 'at_least'
        return {'state':{'name':qualified(value['name']),comparison:number(value[comparison],(1 << 64) - 1)}}
    if op=='item':
        fields(value,('name','at_least'))
        if value['name'] not in items:raise ValueError('Unknown campaign item: '+str(value['name']))
        return {'item':{'id':items[value['name']],'at_least':number(value['at_least'],65535,1)}}
    if op=='flag':
        if not isinstance(value,str) or progress_flags is None or value not in progress_flags:
            raise ValueError('Unknown progress flag: '+str(value))
        return {'flag':progress_flags[value]}
    if op=='building_state':
        fields(value,('part','state'))
        if value['state'] not in ('open','closed'):raise ValueError('Unknown building state: '+str(value['state']))
        return {'building_state':{**building_part(source, value['part']), 'state': value['state']}}
    if op=='not':return {'not':condition(value,depth+1)}
    if op in ('all','any') and isinstance(value,list) and 1<=len(value)<=16:return {op:[condition(child,depth+1) for child in value]}
    raise ValueError('Unsupported campaign condition: '+op)


class EventOperations:
    def __init__(self,source,profiles,party_capacity=None,progress_flags=None,catalog=None,source_root=None):
        self.source=source;self.profiles=profiles;self.progress_flags=progress_flags
        self.catalog=catalog
        from npc_appearances import jump_identities
        self.jumpable=jump_identities(source_root) if source_root is not None else set()
        self.party_capacity=party_capacity if party_capacity is not None else declared_party_capacity(source)
        self.placed=set();self.moved=set()
        actors=source.get('scene_actors',source.get('actors',{}))
        if isinstance(actors,list):actors={}
        self.actor_refs=actor_references(actors,source['characters'],source.get('npcs',{}),source['package']+'/actors/',
            placements=source.get('npc_placements',{}),placement_prefix=source['package']+'/')
        self.layout_actors={row['actor'] for row in self.actor_refs.values() if row.get('lifetime')=='layout'}
    def compile(self,event,row,key,next_key,target,nodes,allow_zero_wait=False):
        source=self.source;state=source.get('state',{});characters=source['characters'];items=source.get('items',{})
        profiles=self.profiles;actor_refs=self.actor_refs;placed=self.placed;moved=self.moved
        qualified=lambda key:source['package']+'/'+name(key)
        condition=lambda query:compile_condition(source,source['package'],query,progress_flags=self.progress_flags)
        op=row['op'];node={'op':op}
        node['next']=next_key
        required={'name','op'};optional={'next'}
        if op=='end':node.pop('next')
        elif op=='jump':required|={'target'};node['next']=target(event,row['target'])
        elif op=='condition':
            required|={'when','yes','no'};node.update(when=condition(row['when']),yes=target(event,row['yes']),no=target(event,row['no']))
        elif op in ('set_variable','increment_variable'):
            required|={'state','value'}
            if row['state'] not in state:raise ValueError('Unknown campaign state: '+str(row['state']))
            node.update(key=qualified(row['state']),value=number(row['value'],(1 << 64) - 1))
        elif op=='grant_item':
            required|={'item','success','failure'}
            if row['item'] not in items:raise ValueError('Unknown reward item: '+str(row['item']))
            node.update(value=items[row['item']],success=target(event,row['success']),failure=target(event,row['failure']))
        elif op in ('reward','treasure','select_party_tactic'):
            required.add('reward')
            if op=='reward':optional.add('formation')
            formation=row.get('formation','current')
            if formation not in ('current','remembered'):raise ValueError('Unknown reward formation')
            backup=op=='select_party_tactic' or formation=='remembered'
            node['reward']=reward_argument(source,row['reward'],backup)
            if op=='reward':node['from_backup']=backup
        elif op=='wait':required|={'ticks'};node['value']=number(row['ticks'],65535,0 if allow_zero_wait else 1)
        elif op in ('fade_in','fade_out','fade_white','fade_from_white','flash','restore_health','await_camera','remember_formation','restore_formation','falling_effect','credits','ending_card','toggle_palette_pulse','toggle_screen_overlay'):pass
        elif op=='set_formation':
            required.add('members');node['members']=compile_members(row['members'],characters,self.party_capacity,True)
        elif op=='assemble_formation':
            required|={'members','retain'};node['members']=compile_members(row['members'],characters,self.party_capacity,True)
            retain=row['retain']
            if not isinstance(retain,list) or len(retain)>self.party_capacity or any(not isinstance(alias,str) for alias in retain) or len(set(retain))!=len(retain):raise ValueError('Invalid retained formation members')
            if any(alias not in characters for alias in retain):raise ValueError('Unknown retained formation member')
            node['retain']=[characters[alias] for alias in retain]
        elif op=='field_wave':
            required.add('mode');fields(row,required,optional);mode=row['mode']
            if not isinstance(mode,str) or mode not in ('off','grow','shrink'):raise ValueError('Unknown field wave mode: '+key)
            node['mode']=mode
        elif op=='scene_object':
            required|={'object','visible'}
            node['object']=resource_argument(source,'scene_objects',row['object'])
            if type(row['visible']) is not bool:raise ValueError('Invalid scene object visibility: '+key)
            node['visible']=row['visible']
        elif op=='scene_sequence':
            required|={'enabled','phase'}
            if type(row['enabled']) is not bool:raise ValueError('Invalid scene sequence switch: '+key)
            node.update(enabled=row['enabled'],phase=number(row['phase'],30))
        elif op in ('palette_pulse','screen_overlay'):
            required.add('enabled')
            if type(row['enabled']) is not bool:raise ValueError('Invalid effect switch: '+key)
            node['enabled']=row['enabled']
        elif op=='fade_settings':
            required|={'scope','interval'};interval=row['interval']
            try:selected=fade_scope(row['scope'])
            except ValueError as error:raise ValueError(f'{key}: {error}') from error
            if type(interval) is not int or interval not in (1,2,4,8,16,32,64,128,256):raise ValueError('Fade interval must be a power of two through 256: '+key)
            node.update(mask=sum(1<<bank for bank in selected),rate=interval-1)
        elif op=='walk_leader':
            required.add('position');optional|={'speed','followers','await_arrival'}
            at=row['position'];speed=row.get('speed',2);followers=row.get('followers',[])
            await_arrival=row.get('await_arrival',True)
            if not isinstance(at,list) or len(at)!=2:raise ValueError('Leader walk needs two grid coordinates: '+key)
            if type(await_arrival) is not bool:raise ValueError('Invalid leader walk wait policy: '+key)
            node.update(x=number(at[0],WORLD_MAX_SIDE_CELLS-1),y=number(at[1],WORLD_MAX_SIDE_CELLS-1),await_arrival=await_arrival)
            if speed!='current':
                if type(speed) is not int or not 1 <= speed <= 32:raise ValueError('Leader walk speed must be 1..32 pixels per tick: '+key)
                node['speed']=speed
            if followers=='party':
                node['followers']={'kind':'party'}
            else:
                if not isinstance(followers,list) or len(followers)>self.party_capacity-1:
                    raise ValueError('Walk followers exceed the declared party capacity: '+key)
                identities=[]
                for alias in followers:
                    if not isinstance(alias,str) or alias not in characters:
                        raise ValueError('Unknown walk follower: '+key)
                    identity=number(characters[alias],0xFFFF_FFFF,1)
                    if identity in identities:raise ValueError('Duplicate walk follower: '+key)
                    identities.append(identity)
                node['followers']={'kind':'selected','ids':identities}
        elif op=='pan_camera':
            required.add('position');optional|={'speed','asynchronous','policy'}
            at=row['position'];speed=row.get('speed',2);asynchronous=row.get('asynchronous',False)
            policy=row.get('policy','start')
            if not isinstance(at,list) or len(at)!=2:raise ValueError('Camera position needs two grid coordinates: '+key)
            if type(speed) is not int or speed not in (0,1,2,4):raise ValueError('Unsupported camera speed: '+key)
            if type(asynchronous) is not bool:raise ValueError('Invalid camera wait policy: '+key)
            if policy not in ('start','retarget'):raise ValueError('Invalid camera pan policy: '+key)
            node.update(x=number(at[0],WORLD_MAX_SIDE_CELLS-1),y=number(at[1],WORLD_MAX_SIDE_CELLS-1),speed=speed,asynchronous=asynchronous,policy=policy)
        elif op in RESOURCE_OPERATIONS:
            table,field=RESOURCE_OPERATIONS[op];required.add(field)
            node['shop' if table=='shops' else 'value']=resource_argument(source,table,row[field])
        elif op=='release_actors':
            required.add('actors');aliases=row['actors']
            if not isinstance(aliases,list) or not 1<=len(aliases)<=65536:raise ValueError('Invalid actor release batch: '+key)
            targets=[];names=set()
            for alias in aliases:
                if not isinstance(alias,str) or alias not in actor_refs:raise ValueError('Unknown actor release target: '+key)
                reference=actor_refs[alias];actor=reference['actor']
                if reference.get('lifetime')=='layout':raise ValueError('Use an NPC condition to hide a placed actor: '+key)
                if actor in names:raise ValueError('Duplicate actor release target: '+key)
                names.add(actor);targets.append(target_reference(reference))
            moved.update(names);node['targets']=targets
        elif op=='actor_state':
            required.add('actors');updates=row['actors']
            if not isinstance(updates,list) or not 1<=len(updates)<=65536:raise ValueError('Invalid actor state batch: '+key)
            targets=[];names=set()
            for update in updates:
                fields(update,('actor',),('position','facing','frame','pose'));alias=update['actor']
                if not isinstance(alias,str) or alias not in actor_refs:raise ValueError('Unknown actor state target: '+key)
                reference=actor_refs[alias];actor=reference['actor']
                if actor in names:raise ValueError('Duplicate actor state target: '+key)
                names.add(actor);target_row=target_reference(reference)
                if 'position' in update:
                    at=update['position']
                    if not isinstance(at,list) or len(at)!=2:raise ValueError('Actor state position needs two pixel coordinates: '+key)
                    target_row['position']=[number(value,1048576,-1048576) for value in at]
                if 'facing' in update or 'pose' in update:
                    pose=actor_pose(reference['reference'],facing_pose(update),key+'/'+alias,self.jumpable)
                    target_row['pose']=pose
                if 'position' not in update and 'facing' not in update and 'pose' not in update:raise ValueError('Actor state needs a position or pose: '+key)
                targets.append(target_row)
            moved.update(names);node['targets']=targets
        elif op=='actor_reaction':
            required|={'actors','effect'};aliases=row['actors']
            if not isinstance(aliases,list) or not 1<=len(aliases)<=65536:raise ValueError('Invalid reaction actor batch: '+key)
            targets=[];names=set()
            for alias in aliases:
                if not isinstance(alias,str) or alias not in actor_refs:raise ValueError('Unknown reaction actor: '+key)
                reference=actor_refs[alias];actor=reference['actor']
                if actor in names:raise ValueError('Duplicate reaction actor: '+key)
                names.add(actor);target_row=target_reference(reference)
                targets.append(target_row)
            if row.get('effect') not in REACTION_EFFECTS:raise ValueError('Unknown named reaction effect: '+key)
            moved.update(names);node.update(effect=row['effect'],targets=targets)
        elif op=='cast':
            required|={'actors'};placements=row['actors']
            if not isinstance(placements,list) or not 1<=len(placements)<=65536:raise ValueError('Cast outside transient capacity: '+key)
            operations=[actor_placement(actor_refs,actor,self.jumpable) for actor in placements]
            names=[operation['actor'] for operation in operations]
            people=[operation['reference']['id'] for operation in operations if operation['reference']['kind']=='character']
            if len(set(names))!=len(names) or len(set(people))!=len(people):raise ValueError('Duplicate actor/character in cast: '+key)
            placed.update(names);node.update(op='cast_actors',operations=operations)
        elif op=='move':
            required|={'paths'};optional|={'space','speed','animation'}
            paths=row['paths'];space=row.get('space','grid');speed=row.get('speed',2)
            if space not in ('grid','pixel') or type(speed) is not int or not 1 <= speed <= 32:raise ValueError('Named movement must use grid or pixel space and a speed of 1..32 pixels per tick: '+key)
            if not isinstance(paths,list) or not 1<=len(paths)<=65536:raise ValueError('Invalid named movement batch: '+key)
            targets=[];names=set()
            for path in paths:
                fields(path,('actor','at'),('facing','frame','pose'))
                if path['actor'] not in actor_refs:raise ValueError('Unknown movement actor: '+key+'/'+str(path['actor']))
                actor=actor_refs[path['actor']]['actor']
                if actor in names:raise ValueError('Duplicate movement actor: '+key)
                at=placement(path,32768,-32768) if space=='grid' else placement(path,1048576,-1048576)
                reference=actor_refs[path['actor']]['reference']
                actor_pose(reference,at[2],key+'/'+path['actor'],self.jumpable)
                names.add(actor);target_row=target_reference(actor_refs[path['actor']]);target_row['position']=at
                targets.append(target_row)
            moved.update(names);node.update(op='move_actors',space=space,speed=speed,targets=targets)
            if 'animation' in row:
                animation=row['animation'];fields(animation,(),('freeze_grid','disabled','alternate'))
                freeze=animation.get('freeze_grid',False)
                if type(freeze) is not bool:raise ValueError('Invalid grid animation freeze: '+key)
                compiled={'freeze_grid':freeze}
                for field in ('disabled','alternate'):
                    aliases=animation.get(field,[])
                    if not isinstance(aliases,list) or len(aliases)>65536:raise ValueError('Invalid movement animation actors: '+key)
                    resolved=[]
                    for alias in aliases:
                        if not isinstance(alias,str) or alias not in actor_refs or actor_refs[alias]['actor'] not in names:raise ValueError('Animation actor must belong to movement batch: '+key)
                        actor=actor_refs[alias]['actor']
                        if actor in resolved:raise ValueError('Duplicate animation actor: '+key)
                        resolved.append(actor)
                    compiled[field]=resolved
                if (space=='pixel' and freeze) or (space=='grid' and (compiled['disabled'] or compiled['alternate'])):raise ValueError('Animation option does not apply to movement space: '+key)
                node['animation']=compiled
        elif op=='release_cast':pass
        elif op=='dialogue' or op=='choice':
            required|={'dialogue'}
            if row['dialogue'] not in profiles:raise ValueError('Unknown dialogue: '+str(row['dialogue']))
            if op=='choice':
                segments=profiles[row['dialogue']]['segments']
                if not isinstance(segments,list) or not segments or any(segment.get('end_action')!='next' for segment in segments[:-1]):raise ValueError('Choice dialogue must reach its final segment: '+key)
            node.update(op='message',dialogue=qualified('dialogues')+'/'+row['dialogue'])
            if op=='choice':node['choice']=True
            if op=='choice':
                required|={'yes','no'}
                branch=key+'/$choice';node['next']=branch
                nodes[branch]={'op':'branch_choice','yes':target(event,row['yes']),'no':target(event,row['no'])}
        elif op=='battle':
            required.add('battle')
            if 'battle' not in row:raise ValueError('Battle action requires a named declaration')
            value=resource_argument(source,'battles',row['battle'])
            if value is not None:node['value']=value
            optional.add('party_source')
            if 'party_source' in row:
                if row['party_source'] not in ('party','backup'):
                    raise ValueError('Battle party_source must be party or backup')
                node['party_source']=row['party_source']
            if 'victory' in row or 'defeat' in row:
                required|={'victory','defeat'}
                if 'victory' not in row or 'defeat' not in row:raise ValueError('Battle outcomes require both victory and defeat')
                node['outcomes']={'victory':target(event,row['victory']),'defeat':target(event,row['defeat'])}
        elif op=='recruit_character':
            required|={'character'};optional.add('inherit_leader')
            if row['character'] not in characters:raise ValueError('Unknown recruit character')
            inherit=row.get('inherit_leader',False)
            if type(inherit) is not bool:raise ValueError('Invalid recruitment policy')
            node.update(value=number(characters[row['character']],0xFFFF_FFFF,1),inherit_leader=inherit)
        elif op=='scene':
            required|={'map'}
            if self.catalog is None:raise ValueError('A map catalog is required')
            scene=self.catalog.playable_scene(row['map'])
            node.update(op='prepare_scene',map=self.catalog.map_id(scene.map_name),visual=scene.visual)
            commit=key+'/$commit'
            nodes[commit]={'op':'commit_scene','next':node['next']};node['next']=commit
        else:raise ValueError('Unsupported campaign operation: '+str(op))
        try:fields(row,required,optional)
        except ValueError as error:raise ValueError(key+': '+str(error)) from error
        validate_event_node(node,key)
        return node


def compile_triggers(source,target,result,progress_flags=None,catalog=None):
    package=source['package'];entries=source['events']
    qualified=lambda key:package+'/'+name(key)
    condition=lambda query:compile_condition(source,package,query,progress_flags=progress_flags)
    if not isinstance(source['triggers'],list):raise ValueError('Invalid trigger table')
    trigger_names=set()
    for trigger in source['triggers']:
        fields(trigger,('name','on','map','event'),('at','when','once','order'))
        key=qualified(trigger['name'])
        if key in trigger_names:raise ValueError('Duplicate campaign trigger: '+key)
        trigger_names.add(key)
        if trigger['on'] not in ('ready','step','interact') or trigger['event'] not in entries:raise ValueError('Unknown trigger reference: '+key)
        if catalog is None:raise ValueError('A map catalog is required')
        scene=catalog.playable_scene(trigger['map'])
        once=trigger.get('once',True)
        if type(once) is not bool:raise ValueError('Invalid trigger repeat policy')
        row={'name':key,'on':trigger['on'],'map':catalog.map_id(scene.map_name),'entry':target('',{'event':trigger['event']}),
             'when':condition(trigger.get('when',True)),'once':once,'order':number(trigger.get('order',0),65535)}
        if trigger['on']!='ready' or 'at' in trigger:
            at=trigger.get('at')
            if not isinstance(at,list) or len(at)!=2:raise ValueError('Spatial trigger needs x/y: '+key)
            row['at']=[number(value,WORLD_MAX_SIDE_CELLS-1) for value in at]
        result['triggers'].append(row)
