"""Constructed source-authored mainline/task round trip, with named entry contracts."""
import copy
from chapter_test_source import authored_story
from character_packages import read_source
from source_fixture_project import compile_project


def sources(root):
    main=authored_story(root)
    original=copy.deepcopy(main['entries'][main['start']['entry']]['target']);camp=main['start']['map']
    main.update(state={**main.get('state',{}),'入口':0,'复核':0,'战果':0},items={**main.get('items',{}),'补药':45},
        conditions={**main.get('conditions',{}),'允许进入':{'all':[{'in_party':'刘备'},{'state':{'name':'入口','equals':0}}]}},
        scene_actors={**main.get('scene_actors',{}),'领军':{'character':'刘备'},'来客':{'character':'关羽'}})
    main['battles']={**main.get('battles',{}),'演练':{'kind':0}}
    main['maps']['演练场']={'map':512,'visual':512}
    main['maps']['开场野外']={'map':256,'visual':262}
    main['dialogues']['统一对白']=[{'speaker':'刘备','text':'维领命。'},{'speaker':'关羽','text':'维领命。'}]
    main['events'].update({
        '主线扩展':{'steps':[
            {'name':'检查','op':'condition','when':'允许进入','yes':'关羽','no':'拒绝'},
            {'name':'关羽','op':'recruit_character','character':'关羽'},
            {'name':'张飞','op':'recruit_character','character':'张飞'},
            {'name':'出场','op':'cast','actors':[{'actor':'领军','position':[160,160,0]},{'actor':'来客','position':[192,160,0]}]},
            {'name':'并行','op':'move','paths':[{'actor':'领军','position':[1,1,0]},{'actor':'来客','position':[2,1,0]}]},
            {'name':'选择','op':'choice','dialogue':'统一对白','yes':'奖励','no':'拒绝'},
            {'name':'奖励','op':'grant_item','item':'补药','success':'登记','failure':'拒绝'},
            {'name':'登记','op':'set_variable','state':'入口','value':1},
            {'name':'释放','op':'release_cast'},
            {'name':'任务','op':'jump','target':{'package':'接续','event':'登记'}},
            {'name':'拒绝','op':'set_variable','state':'入口','value':3},
            {'name':'拒绝释放','op':'release_cast'},
            {'name':'拒绝返回','op':'jump','target':{'event':'返回原开场'}}]},
        '统一收尾':{'steps':[
            {'name':'确认','op':'condition','when':{'state':{'name':'入口','equals':1}},'yes':'完成','no':'结束'},
            {'name':'完成','op':'set_variable','state':'入口','value':2},
            {'name':'继续','op':'jump','target':{'event':'返回原开场'}},
            {'name':'结束','op':'end'}]},
        '返回原开场':{'steps':[{'name':'衔接','op':'jump','target':original}]},
        '复核任务':{'steps':[{'name':'登记','op':'set_variable','state':'复核','value':1},{'name':'结束','op':'end'}]},
        '演练任务':{'steps':[
            {'name':'换场','op':'scene','map':'演练场'},
            {'name':'显现','op':'fade_in'},
            {'name':'开战','op':'battle','battle':'演练','victory':'获胜','defeat':'落败'},
            {'name':'获胜','op':'set_variable','state':'战果','value':1,'next':'回营'},
            {'name':'落败','op':'set_variable','state':'战果','value':2},
            {'name':'回营','op':'scene','map':'开场野外'},
            {'name':'回营显现','op':'fade_in'},
            {'name':'结束','op':'end'}]}})
    main['entries'][main['start']['entry']]['target']={'event':'主线扩展'}
    main['triggers']=[
        {'name':'复核','on':'ready','map':'开场野外','event':'复核任务','order':0,'when':{'all':[{'state':{'name':'入口','equals':2}},{'state':{'name':'复核','equals':0}}]}},
        {'name':'演练','on':'ready','map':'开场野外','event':'演练任务','order':1,'when':{'state':{'name':'复核','equals':1}}}]
    modules=[]
    for package,following in [('接续',{'package':'回访','event':'登记'}),('回访',{'package':main['package'],'event':'统一收尾'})]:
        modules.append({'schema':1,'package':package,'state':{'到达':0},'characters':{'刘备':1},'maps':{},'items':{},
            'dialogues':{},'triggers':[],
            'events':{'登记':{'steps':[{'name':'等待','op':'wait','ticks':2},{'name':'登记','op':'set_variable','state':'到达','value':1},{'name':'衔接','op':'jump','target':following}]}}})
    return {'mainline':main,'modules':modules}


def compile_fixture(root,files,documents=None,declarations=None):
    declaration=copy.deepcopy(declarations if declarations is not None else sources(root))
    if documents is None:
        from resource_build import source_data
        _,documents=source_data(root)
    return compile_project(root,files,documents,declaration['mainline'],declaration['modules'])
