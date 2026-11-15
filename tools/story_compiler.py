"""Compile named scene hooks against the event graph's semantic contract."""
import copy
from dialogue_tokens import compile_tokens
from dialogue_turns import speaker_fields
from story_schema import fields,number,name,position
from scene_actions import actor_references,actor_pose
from event_symbols import EventSymbols


def condition(value,named,characters,depth=0):
    if depth>8:raise ValueError('Story condition nesting/cycle limit')
    if isinstance(value,str):
        if value not in named:raise ValueError('Unknown story condition: '+value)
        return condition(named[value],named,characters,depth+1)
    if type(value) is bool:return value
    if not isinstance(value,dict) or len(value)!=1:raise ValueError('Invalid story condition')
    op,arg=next(iter(value.items()))
    if op in ('owned','in_formation','active'):
        if arg not in characters or not characters[arg]:raise ValueError('Unknown condition character: '+str(arg))
        return {op:number(characters[arg],255,1)}
    if op in ('all','any'):
        if not isinstance(arg,list) or not 1<=len(arg)<=16:raise ValueError('Invalid condition group')
        return {op:[condition(item,named,characters,depth+1) for item in arg]}
    if op=='not':return {op:condition(arg,named,characters,depth+1)}
    raise ValueError('Unknown story condition operation: '+op)


def compile_program(source,authored,graph,owner):
    fields(source,('schema','program','order','after','conditions','actors','scenes'))
    if type(source['schema']) is not int or source['schema']!=2:raise ValueError('Unsupported named story schema')
    if authored.get('schema')!=2 or 'package' not in authored or 'events' not in authored:raise ValueError('Story needs the declared event namespace')
    symbols=EventSymbols(authored['package'],authored['events'])
    if isinstance(owner,str):name(owner)
    else:number(owner,255,1)
    for key in ('conditions','actors'):
        if not isinstance(source[key],dict):raise ValueError('Story '+key+' must be a table')
    program=name(source['program']);order=number(source['order'],65535)
    if not isinstance(source['after'],list) or len(set(source['after']))!=len(source['after']):raise ValueError('Invalid story dependencies')
    after=[name(item) for item in source['after']]
    characters=authored['characters'];npcs=authored.get('npcs',{})
    for character,identity in characters.items():name(character);number(identity,255)
    aliases=source['conditions']
    if not isinstance(aliases,dict):raise ValueError('Invalid named conditions')
    for key,value in aliases.items():name(key);condition(value,aliases,characters)
    actor_refs=actor_references(source['actors'],characters,npcs,f'story.{program}.')
    scene_actions=[];dialogues=[];compiled_glyphs={};used_dialogues=set();scenes=set()
    if not isinstance(source['scenes'],list) or not source['scenes']:raise ValueError('Story has no named scenes')
    for scene in source['scenes']:
        fields(scene,('name','when','cast','moves','dialogues'))
        for key in ('cast','moves','dialogues'):
            if not isinstance(scene[key],list):raise ValueError('Scene '+key+' must be a list')
        scene_name=name(scene['name'])
        if scene_name in scenes:raise ValueError('Duplicate story scene: '+scene_name)
        scenes.add(scene_name);when=condition(scene['when'],aliases,characters);cast=set()
        def append_action(action,operation):
            key=scene_name+'/'+name(action['at'])
            target=symbols.target('',action['target'])
            node=graph['nodes'].get(target)
            expected='stage_roles' if operation['op']=='place_actor' else 'move_roles'
            if node is None or node['op']!=expected:raise ValueError('Story target operation mismatch: '+key)
            existing=next((row for row in scene_actions if row['name']==key),None)
            if existing:
                if existing['target']!=target:raise ValueError('Conflicting named scene target: '+key)
                existing['operations'].append(operation)
            else:scene_actions.append({'name':key,'target':target,'when':copy.deepcopy(when),'operations':[operation]})
        for placement in scene['cast']:
            fields(placement,('at','actor','position','target'))
            actor=placement['actor']
            if actor not in actor_refs or actor in cast:raise ValueError('Unknown/duplicate scene actor: '+str(actor))
            cast.add(actor);reference=actor_refs[actor]
            at=position(placement['position'],1048576,-1048576);actor_pose(reference['reference'],at[2],scene_name+'/'+placement['at'])
            append_action(placement,{'op':'place_actor',**copy.deepcopy(reference),'position':at})
        for movement in scene['moves']:
            fields(movement,('at','actor','position','target'));actor=movement['actor']
            if actor not in cast:raise ValueError('Movement actor is not declared in this scene: '+str(actor))
            at=position(movement['position'],32768,-32768);actor_pose(actor_refs[actor]['reference'],at[2],scene_name+'/'+movement['at'])
            append_action(movement,{'op':'move_actor','actor':actor_refs[actor]['actor'],'position':at})
        for dialogue in scene['dialogues']:
            fields(dialogue,('at','mode','turns','dialogue','before'));key=scene_name+'/'+name(dialogue['at'])
            if key in used_dialogues:raise ValueError('Duplicate story dialogue: '+key)
            used_dialogues.add(key)
            identity=authored['package']+'/dialogues/'+name(dialogue['dialogue'])
            if identity not in graph.get('dialogues',{}):raise ValueError('Unknown named dialogue: '+str(identity))
            original=graph['dialogues'][identity]['segments']
            if not original or any(row['end_event']!=255 for row in original[:-1]) or original[-1]['end_event']!=0:
                raise ValueError('Dialogue anchor source/callback changed: '+key)
            mode=dialogue['mode'];at=number(dialogue['before'],len(original))
            if mode not in ('insert','replace') or (mode=='replace' and at):raise ValueError('Invalid dialogue application mode: '+key)
            turns=dialogue['turns']
            if not isinstance(turns,list) or not 1<=len(turns)<=64:raise ValueError('Invalid dialogue turn count: '+key)
            segments=[]
            for index,turn in enumerate(turns):
                speaker=speaker_fields(turn,characters,key)
                segments.append({**speaker,'end_event':255,
                                 'tokens':compile_tokens(turn['text'],compiled_glyphs,key+'/'+str(index))})
            dialogues.append({'name':key,'dialogue':identity,'expected_segments':len(original),'before':at,'mode':mode,'when':copy.deepcopy(when),'segments':segments})
    result={'identity':owner,'program':program,'order':order,'after':after,'scene_actions':scene_actions,'dialogues':dialogues}
    validate_composition([result],allow_external_dependencies=True)
    return result,compiled_glyphs


def runtime_story_document(program):
    # Actor actions are published only inside their owning event instructions.
    return {'schema':4,**{key:copy.deepcopy(program[key]) for key in ('identity','program','order','after','dialogues')}}


def validate_composition(programs,allow_external_dependencies=False,character_ids=None):
    names={}
    for program in programs:
        key=program['program']
        if key in names:raise ValueError('Duplicate story program: '+key)
        names[key]=program
    visiting=set();done=set();ordered=[]
    def visit(key):
        if key in visiting:raise ValueError('Story dependency cycle: '+key)
        if key in done:return
        visiting.add(key)
        for dependency in names[key]['after']:
            if dependency not in names:
                if allow_external_dependencies:continue
                raise ValueError('Missing story dependency: '+key+' after '+dependency)
            if names[dependency]['order']>=names[key]['order']:raise ValueError('Story dependency order is not increasing: '+key)
            visit(dependency)
        visiting.remove(key);done.add(key);ordered.append(names[key])
    for key in sorted(names,key=lambda key:(names[key]['order'],key)):visit(key)
    placements={};edits={}
    for program in ordered:
        if character_ids is not None:
            def known(identity):
                if identity and identity not in character_ids:raise ValueError('Unknown story character: '+program['program']+'/'+str(identity))
            def references(query):
                if type(query) is bool:return
                op,value=next(iter(query.items()))
                if op in ('owned','active','in_formation'):known(value)
                elif op=='not':references(value)
                else:
                    for child in value:references(child)
            if not isinstance(program['identity'],str):known(program['identity'])
            for hook in program['scene_actions']:
                references(hook['when'])
                for operation in hook['operations']:
                    if operation.get('reference',{}).get('kind')=='character':known(operation['reference']['id'])
            for edit in program['dialogues']:
                references(edit['when'])
                for turn in edit['segments']:known(turn.get('speaker_id',0))
        for hook in program['scene_actions']:
            targets=set()
            for operation in hook['operations']:
                key=(hook['target'],operation['actor'])
                if operation['actor'] in targets:raise ValueError('Duplicate story actor operation: '+program['program']+'/'+hook['name'])
                targets.add(operation['actor'])
                if key in placements:raise ValueError('Conflicting story actor hook: '+placements[key]+' / '+program['program']+'/'+hook['name'])
                placements[key]=program['program']+'/'+hook['name']
        for edit in program['dialogues']:
            for previous,owner in edits.get(edit['dialogue'],[]):
                if previous['mode']=='replace' or edit['mode']=='replace':raise ValueError('Conflicting dialogue replacement: '+owner+' / '+program['program']+' / '+edit['name'])
                if previous['expected_segments']!=edit['expected_segments']:raise ValueError('Dialogue preconditions disagree: '+edit['name'])
                if owner!=program['program'] and names[owner]['order']==program['order']:raise ValueError('Ambiguous dialogue application order: '+owner+' / '+program['program'])
            edits.setdefault(edit['dialogue'],[]).append((edit,program['program']))
    return ordered
