"""Source-authored rewards across a mainline event and an independent package."""
import copy,json
from chapter_test_source import authored_story
from character_packages import read_source
from unified_event_fixture import compile_fixture as compile_linked


def sources(root,files):
    main=authored_story(root)
    inventory=json.loads(files['original_inventory.json'])
    initial=read_source(root,'characters/liubei.json')['initial']['tactics']
    tactic=next(i for i in range(1,len(inventory['tactic_names'])) if inventory['tactic_compatibility'][i]&1 and i not in initial)
    rewards={'补给':{'kind':'item','id':45},'军资':{'kind':'cash','id':0},'凭证':{'kind':'key','id':1},'新计策':{'kind':'tactic','id':tactic}}
    main['rewards'].update(copy.deepcopy(rewards));main['state']={**main.get('state',{}),'领取':0}
    main['events']['奖励入口']={'steps':[
        {'name':'补给','op':'reward','reward':'补给'},
        {'name':'军资','op':'reward','reward':'军资'},
        {'name':'接续','op':'jump','target':{'package':'奖励任务','event':'领取'}}]}
    main['events']['奖励收尾']={'steps':[{'name':'完成','op':'set_variable','state':'领取','value':1},{'name':'结束','op':'end'}]}
    main['entries'][main['start']['entry']]['target']={'event':'奖励入口'}
    module={'schema':1,'package':'奖励任务','state':{},'characters':{'刘备':1},'maps':{},'items':{},
        'dialogues':{},'triggers':[],'rewards':rewards,
        'events':{'领取':{'steps':[
            {'name':'凭证','op':'reward','reward':'凭证'},
            {'name':'计策','op':'reward','reward':'新计策'},
            {'name':'返回','op':'jump','target':{'package':main['package'],'event':'奖励收尾'}}]}}}
    return {'mainline':main,'modules':[module]}


def compile_fixture(root,files,source=None,documents=None):
    declaration=source or sources(root,files)
    result=compile_linked(root,files,documents,declaration)
    result['rewards']=copy.deepcopy(declaration['modules'][0]['rewards'])
    return result
