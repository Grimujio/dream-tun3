"""Construct runtime scenarios through current authoring and resource contracts."""
import copy,json
from character_packages import read_source
from source_character_fixture import guest_declaration
from source_fixture_project import compile_project
from story_compiler_tool_tests import probe_source


def compile_runtime_fixtures(root,files,documents):
    main=read_source(root,'story/mainline.json');products={}
    guest,characters=guest_declaration(root,files,documents)
    for name in ('campaign','ensemble'):
        module=read_source(root.parent/'tests/fixtures',name+'-source.json')
        scenario=copy.deepcopy(main)
        scenario['events']['夹具就绪']={'steps':[{'name':'结束','op':'end'}]}
        scenario['entries'][scenario['start']['entry']]['target']={'event':'夹具就绪','step':'结束'}
        overrides=guest if name=='ensemble' else None
        products[name+'.json']=compile_project(root,files,documents,scenario,[module],resource_overrides=overrides,
            character_manifest=characters if name=='ensemble' else None)

    probe,scenario=probe_source(main['programs'][0]['source'],main)
    scenario['programs'].append({'source':probe,'identity':42,
        'story_output':'story/fixture_probe.json','font_output':'story/fixture_probe_font.json'})
    products['story-probe/definition.json']=compile_project(root,files,documents,scenario,resource_overrides=guest,character_manifest=characters)

    scenario=copy.deepcopy(main)
    original_entry=copy.deepcopy(scenario['entries'][scenario['start']['entry']]['target'])
    scenario['dialogues']['改编问候']=[{'speaker':'刘备','text':'维领命。'}]
    scenario['events']['改编开场']={'steps':[
        {'name':'问候','op':'dialogue','dialogue':'改编问候'},
        {'name':'停顿','op':'wait','ticks':2},
        {'name':'衔接原开场','op':'jump','target':original_entry}]}
    scenario['entries'][scenario['start']['entry']]['target']={'event':'改编开场','step':'问候'}
    existing=next(iter(scenario['dialogues']))
    segment=scenario['dialogues'][existing]['segments'][0]
    segment.pop('stream',None);segment['text']='维领命。'
    manifest=read_source(root,'story/campaign.json');npcs=read_source(root,manifest['npc_dialogues'])
    group=next(iter(npcs['groups']));stage=npcs['groups'][group]['stages'][0]
    segment=stage['segments'][0];segment.pop('stream',None);segment['text']='维领命。'
    edit=compile_project(root,files,documents,scenario,npc_dialogues=npcs)
    edit.update(opening=main['package']+'/改编开场/问候',return_to=original_entry,
                edited_dialogue=main['package']+'/dialogues/'+existing,edited_npc={'group':group,'stage':stage['name']})
    products['mainline-edit/definition.json']=edit
    return products
