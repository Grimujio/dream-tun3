"""Compile independent named events into nodes consumed by the world dispatcher."""
import copy
import hashlib
import json
from character_packages import read_source
from story_schema import fields,number,name
from event_symbols import EventSymbols
from dialogue_tokens import compile_tokens
from dialogue_turns import speaker_fields
from event_operations import EventOperations,compile_condition,compile_triggers,event_edges,shared_operation
from event_linker import EventLinker
from event_rewards import validate_rewards
from event_resources import validate_resources,resource_documents


def compile_campaign(source,files):
    manifest_path=source/'story/campaign.json'
    if not manifest_path.exists():return {}
    manifest=read_source(source,'story/campaign.json')
    fields(manifest,('schema','packages','mainline','npc_scenes','npc_dialogues','map_progress'),('map_triggers',))
    if type(manifest['schema']) is not int or manifest['schema']!=2 or not isinstance(manifest['packages'],list):raise ValueError('Invalid campaign manifest')
    if len(manifest['packages'])>256 or any(not isinstance(path,str) for path in manifest['packages']) or len(set(manifest['packages']))!=len(manifest['packages']):raise ValueError('Duplicate/oversized campaign package list')
    registry=json.loads(files['character_packages.json'])
    inventory=json.loads(files['original_inventory.json']);known_characters={row['id'] for row in registry['characters']}
    result={'schema':2,'nodes':{},'state':{},'triggers':[],
            'font':{'schema':1,'glyphs':{}},'sources':{}}
    packages=set()
    def read(path):
        document=read_source(source,path)
        result['sources'][path]=hashlib.sha256((source/path).read_bytes()).hexdigest()
        return document
    read('story/campaign.json')
    documents=[(path,read(path)) for path in manifest['packages']]
    mainline=read(manifest['mainline']) if 'mainline' in manifest else None
    linker=EventLinker(([mainline] if mainline else [])+[document for _,document in documents])
    if mainline:
        _mainline(mainline,files,inventory,known_characters,result,linker)
        packages.add(mainline['package'])
    for path,document in documents:
        try:
            _package(document,read,files,inventory,known_characters,result,packages,linker)
        except (KeyError,TypeError,ValueError) as error:raise ValueError(str(path)+': '+str(error)) from error
    if len(result['nodes'])>65536 or len(result['state'])>4096 or len(result['triggers'])>4096:raise ValueError('Campaign table outside supported range')
    if not result['nodes'] and not result['state'] and not result['triggers']:return {}
    graph=json.loads(files['original_events.json']);targets=set(result['nodes'])|set(graph['nodes'])
    for key,node in result['nodes'].items():
        references=event_edges(node)
        if any(target not in targets for target in references):raise ValueError('Unknown event step: '+key)
    for node in graph['nodes'].values():
        if any(target not in targets for target in event_edges(node)):raise ValueError('Unlinked mainline event edge')
    for index,trigger in enumerate(result['triggers']):
        for previous in result['triggers'][:index]:
            if all(trigger[key]==previous[key] for key in ('on','map','order')) and ('at' not in trigger or 'at' not in previous or trigger['at']==previous['at']):
                raise ValueError('Ambiguous campaign trigger priority: '+previous['name']+' / '+trigger['name'])
    result['triggers'].sort(key=lambda row:(row['order'],row['name']))
    return {'story_campaign.json':(json.dumps(result,ensure_ascii=False,indent=2)+'\n').encode('utf-8')}


def _package(source,read,files,inventory,known,result,packages,linker):
    fields(source,('schema','package','state','characters','maps','items','dialogues','events','triggers'),('conditions','actors','npcs','battles','rewards','conversations','regions','npc_placements','resources'))
    if type(source['schema']) is not int or source['schema']!=1:raise ValueError('Unsupported campaign source schema')
    package=name(source['package'])
    if package in packages:raise ValueError('Duplicate campaign package: '+package)
    packages.add(package)
    for field in ('state','characters','maps','items','dialogues','events','conditions','actors','npcs','battles'):
        if not isinstance(source.get(field,{}),dict):raise ValueError('Expected campaign table: '+field)
        for key in source.get(field,{}):name(key)
    def qualified(key):return package+'/'+name(key)
    state=source['state'];characters=source['characters'];maps=source['maps'];items=source['items']
    validate_rewards(source,inventory)
    validate_resources(source,resource_documents(files))
    for key,value in state.items():result['state'][qualified(key)]=number(value,65535)
    for key,identity in characters.items():
        number(identity,255,1)
        if identity not in known:raise ValueError('Unknown campaign character: '+key)
    definitions=inventory.get('item_definitions')
    if not isinstance(definitions,dict):raise ValueError('Missing item definition directory')
    for key,identity in items.items():
        number(identity,65535,1)
        if str(identity) not in definitions:raise ValueError('Unknown campaign item: '+key)
    for identity in source.get('npcs',{}).values():number(identity,49,1)
    for key,mapping in maps.items():
        fields(mapping,('map','visual'));number(mapping['map'],65535);number(mapping['visual'],65535)
        if f"assets/scenes/{mapping['map']:04X}_{mapping['visual']:04X}/metadata.bin" not in files:raise ValueError('Missing scene: '+key)
    condition=lambda query:compile_condition(source,package,query)
    for query in source.get('conditions',{}):condition(query)
    profiles={}
    for key,turns in source['dialogues'].items():
        if not isinstance(turns,list) or not 1<=len(turns)<=64:raise ValueError('Invalid dialogue turn count: '+key)
        segments=[]
        for index,turn in enumerate(turns):
            speaker=speaker_fields(turn,characters,key)
            segments.append({**speaker,'end_event':255 if index+1<len(turns) else 0,
                             'tokens':compile_tokens(turn['text'],result['font']['glyphs'],package+'/'+key+'/'+str(index))})
        profiles[key]={'segments':segments}
    events=source['events'];symbols=EventSymbols(package,events);entries=symbols.entries;target=lambda event,value:linker.target(package,event,value)
    operations=EventOperations(source,profiles)
    for event,definition in events.items():
        rows=definition['steps'];prefix=package+'/'+event+'/'
        result['nodes'][prefix+'$end']={'op':'end'}
        for index,row in enumerate(rows):
            key=prefix+row['name'];next_value=row.get('next',rows[index+1]['name'] if index+1<len(rows) else '$end')
            try:
                result['nodes'][key]=operations.compile(event,row,key,target(event,next_value),target,result['nodes'])
            except (KeyError,TypeError,ValueError) as error:
                raise ValueError(f'{key}: {error}') from error
    placed=operations.placed;moved=operations.moved
    if moved-placed-operations.layout_actors:raise ValueError('Movement actor has no cast declaration: '+str(sorted(moved-placed-operations.layout_actors)))
    compile_triggers(source,target,result)


def _mainline(source,files,inventory,known,result,linker):
    package=source['package'];graph=json.loads(files['original_events.json']);selected=set()
    validate_rewards(source,inventory)
    validate_resources(source,resource_documents(files))
    for table in ('state','items','conditions','scene_actors','battles'):
        if not isinstance(source.get(table,{}),dict):raise ValueError('Expected mainline table: '+table)
        for key in source.get(table,{}):name(key)
    for key,value in source.get('state',{}).items():result['state'][package+'/'+key]=number(value,65535)
    definitions=inventory.get('item_definitions')
    if not isinstance(definitions,dict):raise ValueError('Missing item definition directory')
    for key,value in source.get('items',{}).items():
        number(value,65535,1)
        if str(value) not in definitions:raise ValueError('Unknown mainline item: '+key)
    for identity in source['characters'].values():
        if identity not in known:raise ValueError('Unknown mainline character')
    for query in source.get('conditions',{}):compile_condition(source,package,query)
    for event,definition in source['events'].items():
        for row in definition['steps']:
            if shared_operation(row):
                key=package+'/'+event+'/'+row['name'];selected.add(key)
                selected.update(child for child in graph['nodes'] if child.startswith(key+'/$'))
    for key in sorted(selected):
        if key not in graph['nodes']:raise ValueError('Missing compiled mainline operation: '+key)
        result['nodes'][key]=graph['nodes'][key]
    view=dict(source);view.setdefault('triggers',[])
    compile_triggers(view,lambda event,value:linker.target(package,event,value),result)
