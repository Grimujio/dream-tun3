"""Isolated authoring projects compiled through production entry points."""
import copy,json,shutil,tempfile
from pathlib import Path
from character_packages import read_source,encode
from mainline_compiler import compile_mainline
from mainline_programs import compile_mainline_programs
from campaign_compiler import compile_campaign
from map_triggers import compile_map_triggers


def compile_project(root,files,documents,mainline,modules=(),npc_scenes=None,npc_dialogues=None,resource_overrides=None,character_manifest=None):
    manifest=read_source(root,'story/campaign.json')
    native_scenes=copy.deepcopy(npc_scenes if npc_scenes is not None else read_source(root,manifest['npc_scenes']))
    native_dialogues=copy.deepcopy(npc_dialogues if npc_dialogues is not None else read_source(root,manifest['npc_dialogues']))
    with tempfile.TemporaryDirectory() as directory:
        source=Path(directory)
        shutil.copytree(root/'text_sources',source/'text_sources')
        inputs={manifest['mainline']:copy.deepcopy(mainline),manifest['npc_scenes']:native_scenes,
                manifest['npc_dialogues']:native_dialogues,manifest['map_progress']:read_source(root,manifest['map_progress']),
                'world_layouts.json':read_source(root,'world_layouts.json'),
                'characters/packages.json':copy.deepcopy(character_manifest if character_manifest is not None else read_source(root,'characters/packages.json'))}
        manifest['packages']=['story/fixture-module-'+str(index)+'.json' for index in range(len(modules))]
        inputs.update(zip(manifest['packages'],modules));inputs['story/campaign.json']=manifest
        for name,value in inputs.items():
            path=source/name;path.parent.mkdir(parents=True,exist_ok=True);path.write_bytes(encode(value))
        compiled=copy.deepcopy(documents);font=compile_mainline(source,compiled)
        resources=copy.deepcopy(resource_overrides or {})
        resources.update({name:compiled[name] for name in ('original_events.json','npc_scenes.json','npc_dialogues.json','map_progress.json')})
        pack=copy.deepcopy(json.loads(files.get('font_glyphs.json',encode({'schema':1,'glyphs':{}}))))
        if font:pack['glyphs'].update(font['glyphs'])
        resources['font_glyphs.json']=pack
        profile=dict(files);profile.update({name:encode(value) for name,value in resources.items()})
        # Rebuild outputs owned by this source project; retain all other files.
        profile.pop('story_programs.json',None)
        for declaration in mainline.get('programs',[]):
            profile.pop(declaration['story_output'],None)
            profile.pop(declaration['font_output'],None)
        additions,replacements=compile_mainline_programs(source,profile)
        profile.update(additions);profile.update(replacements)
        resources.update({name:json.loads(raw) for name,raw in {**additions,**replacements}.items()})
        inventory=json.loads(profile['original_inventory.json'])
        if 'cash_rewards' not in inventory:
            inventory['cash_rewards']=documents['original_inventory.json']['cash_rewards']
            profile['original_inventory.json']=encode(inventory)
        campaign=compile_campaign(source,profile)
        resources.update({name:json.loads(raw) for name,raw in campaign.items()})
        declaration=manifest.get('map_triggers')
        resources['map_triggers.json']=compile_map_triggers(
            profile,resources['original_events.json'],resources['map_progress.json'],
            resources.get('story_campaign.json'),
            read_source(root,declaration) if declaration else None,
            declaration or 'story/map_triggers.json')
    return {'schema':2,'scope':'Constructed source scenario; no natural-route claim.', 'resources':resources}
