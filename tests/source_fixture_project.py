"""Isolated authoring projects compiled through production entry points."""
import copy,json,tempfile
from pathlib import Path
from character_packages import read_source,encode
from resource_build import compile_declarations,compile_story_project,source_data


def prepare_fixture_declarations(root, cache=None):
    files,documents=source_data(root,cache)
    compile_declarations(root,files,documents)
    return files,documents


def compile_project(root,files,documents,mainline,modules=(),npc_scenes=None,npc_dialogues=None,resource_overrides=None,character_manifest=None):
    manifest=read_source(root,'story/campaign.json')
    native_scenes=copy.deepcopy(npc_scenes if npc_scenes is not None else read_source(root,manifest['npc_scenes']))
    native_dialogues=copy.deepcopy(npc_dialogues if npc_dialogues is not None else read_source(root,manifest['npc_dialogues']))
    with tempfile.TemporaryDirectory() as directory:
        source=Path(directory)
        inputs={manifest['npc_scenes']:native_scenes,
                manifest['npc_dialogues']:native_dialogues,
                manifest['flags']:read_source(root,manifest['flags']),
                manifest['map_progress']:read_source(root,manifest['map_progress']),
                'scenes/maps.json':read_source(root,'scenes/maps.json'),
                'world_layouts.json':read_source(root,'world_layouts.json'),
                'characters/packages.json':copy.deepcopy(character_manifest if character_manifest is not None else read_source(root,'characters/packages.json'))}
        if 'map_triggers' in manifest:
            inputs[manifest['map_triggers']]=read_source(root,manifest['map_triggers'])
        for bfile in ('buildings/prototypes.json', 'buildings/visuals.json', 'buildings/instances.json'):
            if (root / bfile).is_file():
                inputs[bfile] = read_source(root, bfile)
        if (root / 'story/chapters/world.json').is_file():
            inputs['story/chapters/world.json'] = read_source(root, 'story/chapters/world.json')
        manifest['chapters']=['story/chapters/fixture-mainline.json']
        inputs[manifest['chapters'][0]]={'schema':2,'chapter':'fixture-mainline',**copy.deepcopy(mainline)}
        for index, module in enumerate(modules):
            chapter=f'fixture-module-{index}'
            path=f'story/chapters/{chapter}.json'
            manifest['chapters'].append(path)
            inputs[path]={'schema':2,'chapter':chapter,**copy.deepcopy(module)}
        inputs['story/campaign.json']=manifest
        for name,value in inputs.items():
            path=source/name;path.parent.mkdir(parents=True,exist_ok=True);path.write_bytes(encode(value))
        compiled=copy.deepcopy(documents)
        resources=copy.deepcopy(resource_overrides or {})
        for name, value in resources.items():
            compiled[name]=copy.deepcopy(value)
        compiled['font_glyphs.json']=json.loads(files.get('font_glyphs.json',encode({'schema':1,'glyphs':{}})))
        compile_story_project(source, dict(files), compiled)
        exported=('events.json','npc_scenes.json','npc_dialogues.json','progress_flags.json',
                  'map_progress.json','map_triggers.json','font_glyphs.json')
        resources.update({name:compiled[name] for name in exported})
        if 'buildings.json' in compiled:
            resources['buildings.json'] = compiled['buildings.json']
    return {'schema':2,'scope':'Constructed source scenario; no natural-route claim.', 'resources':resources}
