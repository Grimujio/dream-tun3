"""Compile directly declared events, NPCs and map progress."""
from character_packages import read_source
from mainline_graph import compile_graph


def compile_mainline(source,documents):
    path=source/'story/campaign.json'
    if not path.exists():return
    manifest=read_source(source,'story/campaign.json')
    if manifest.get('schema')!=2 or 'bindings' in manifest:raise ValueError('Unsupported campaign manifest')
    for field in ('mainline','npc_scenes','npc_dialogues','map_progress'):
        if field not in manifest:raise ValueError('Missing campaign source: '+field)
    authored=read_source(source,manifest['mainline'])
    from event_rewards import validate_rewards
    from event_resources import validate_resources
    validate_rewards(authored,documents['original_inventory.json'])
    validate_resources(authored,documents)
    # Declarations are available before rasterizing character packages.
    character_manifest=read_source(source,'characters/packages.json');packages=character_manifest['packages']
    if character_manifest['schema']!=2:raise ValueError('Character declarations must use the current schema')
    known={row['id'] for row in packages}
    if any(type(identity) is not int or identity not in known for identity in authored['characters'].values()):raise ValueError('Unknown named mainline character')
    glyph_bank={}
    from event_linker import project_linker
    linker=project_linker(manifest,authored,lambda path:read_source(source,path))
    npc_scenes=read_source(source,manifest['npc_scenes'])
    npc_dialogues=read_source(source,manifest['npc_dialogues'])
    from map_progress import compile_map_progress
    map_progress=compile_map_progress(source,manifest['map_progress'],npc_scenes)
    documents['map_progress.json']=map_progress
    try:
        graph=compile_graph(authored,source,glyph_bank,linker,npc_scenes,npc_dialogues,map_progress)
    except (KeyError,TypeError,ValueError) as error:
        raise ValueError(f'{manifest["mainline"]}: {error}') from error
    documents['original_events.json']=graph
    from npc_conversations import compile_project_conversations
    compile_project_conversations(manifest,authored,documents,source,glyph_bank,linker)
    if glyph_bank:return {'schema':1,'glyphs':glyph_bank}
