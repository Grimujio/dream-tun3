"""Named NPC interaction cases built from native scene/dialogue declarations."""
import copy
from chapter_test_source import authored_story
from character_packages import read_source
from source_fixture_project import compile_project


def sources(root,files,mode='choice'):
    if mode not in ('choice','next','end'):raise ValueError('Unknown NPC fixture mode')
    manifest=read_source(root,'story/campaign.json');main=authored_story(root)
    scenes=read_source(root,manifest['npc_scenes']);dialogues=read_source(root,manifest['npc_dialogues'])
    entry=main['entries'][main['start']['entry']]
    scene=main['maps'][main['start']['map']]
    data=files[f"assets/scenes/{scene['map']:04X}_{scene['visual']:04X}/metadata.bin"]
    x=int.from_bytes(data[6:8],'big');y=int.from_bytes(data[8:10],'big')+32
    main['events']['问话开场']={'steps':[{'name':'结束','op':'end'}]};entry['target']={'event':'问话开场'}
    package='问话任务';yes={'package':package,'event':'接受'};no={'package':package,'event':'拒绝'}
    finish={'yes':yes,'no':no} if mode=='choice' else {'next':yes} if mode=='next' else 'end'
    group='夹具问候';stage='初见';actor='夹具营地来访者'
    dialogues['groups'][group]={'stages':[{'name':stage,'segments':[{'text':'维领命。'},{'text':'维领命。'}],'finish':finish}]}
    scenes['maps'][str(scene['map'])]['actors'].append({'name':actor,'graphic':2,'position':[x,y,8],
        'facing':255,'conversation':group,'visible':True,'layout':'standard'})
    main['resources']['shops']['fixture-merchant']='fixture-shelf'
    main['events']['夹具商店']={'steps':[{'name':'购物','op':'shop','shop':'fixture-merchant'},{'name':'结束','op':'end'}]}
    main['events']['夹具住宿']={'steps':[{'name':'休息','op':'inn_restore','fee':10},{'name':'结束','op':'end'}]}
    main['events']['夹具拒绝住宿']={'steps':[{'name':'结束','op':'end'}]}
    for alias,count,service_finish in (
        ('夹具多段',2,'end'),('夹具商店',1,{'next':{'event':'夹具商店'}}),
        ('夹具住宿',1,{'yes':{'event':'夹具住宿'},'no':{'event':'夹具拒绝住宿'}})):
        dialogues['groups'][alias]={'stages':[{'name':'服务','segments':[{'text':'维领命。'} for _ in range(count)],'finish':service_finish}]}
    progress_group='夹具会话阶段';advance='夹具推进会话'
    dialogues['groups'][progress_group]={'stages':[
        {'name':'初次','segments':[{'text':'维领命。'}],'finish':{'next':{'event':advance}}},
        {'name':'再次','segments':[{'text':'好。'},{'text':'好。'}],'finish':'end'}]}
    main['events'][advance]={'steps':[
        {'name':'推进','op':'increment_conversation','group':progress_group},
        {'name':'结束','op':'end'}]}
    module={'schema':1,'package':package,'state':{'回答':0},'characters':{'刘备':1},'maps':{},'items':{'补药':45},
        'dialogues':{},'triggers':[],
        'events':{'接受':{'steps':[{'name':'补药','op':'grant_item','item':'补药','success':'登记','failure':'失败'},
            {'name':'登记','op':'set_variable','state':'回答','value':1,'next':'结束'},
            {'name':'失败','op':'set_variable','state':'回答','value':3},{'name':'结束','op':'end'}]},
            '拒绝':{'steps':[{'name':'登记','op':'set_variable','state':'回答','value':2},{'name':'结束','op':'end'}]}}}
    return {'mainline':main,'npc_scenes':scenes,'npc_dialogues':dialogues,'modules':[module],
            'npc':actor,'group':group,'stage':stage,'mode':mode,'shelves':{'fixture-shelf':[15,1,12]}}


def compile_fixture(root,files,documents,mode='choice',declarations=None):
    declaration=copy.deepcopy(declarations if declarations is not None else sources(root,files,mode))
    documents=copy.deepcopy(documents)
    inventory=documents['original_inventory.json']
    inventory['shops'].update(declaration['shelves'])
    runtime_inventory=copy.deepcopy(inventory)
    runtime_inventory.pop('cash_rewards')
    result=compile_project(root,files,documents,declaration['mainline'],declaration['modules'],declaration['npc_scenes'],
                           declaration['npc_dialogues'],resource_overrides={'original_inventory.json':runtime_inventory})
    result.update({key:declaration[key] for key in ('npc','group','stage','mode')})
    return result
