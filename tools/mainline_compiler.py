"""Compile directly declared events, NPCs and map progress."""
from character_packages import read_source
from mainline_graph import compile_graph


def compile_mainline(source, project, documents, glyph_bank, linker, selection=None):
    manifest = project.manifest
    authored = project.entry
    npc_scenes = read_source(source, manifest['npc_scenes'])
    npc_dialogues = read_source(source, manifest['npc_dialogues'])
    from map_progress import compile_map_progress
    map_progress = compile_map_progress(source, manifest['map_progress'], npc_scenes)
    documents['map_progress.json'] = map_progress
    try:
        graph = compile_graph(authored, source, glyph_bank, linker, npc_scenes, npc_dialogues, map_progress, selection)
    except (KeyError, TypeError, ValueError) as error:
        prefix, _, location = str(error).partition('/')
        event = location.partition('/')[0]
        path = project.location(authored['package'], 'events', event) if prefix == authored['package'] else project.locations[authored['package']]
        raise ValueError(f'{path}: {error}') from error
    documents['original_events.json'] = graph
    if selection is not None:
        return
    from npc_conversations import compile_project_conversations
    compile_project_conversations(manifest, authored, project.namespaces.values(), documents, source, glyph_bank, linker)
