"""Source-compiled character identity for explicit component scenarios."""
import copy,json
from character_packages import read_source
from character_source import compile_character
from combat_compiler import validate_traits


def guest_declaration(root,files,documents):
    """A distinct test identity sharing an existing presentation, without asset edits."""
    registry=copy.deepcopy(json.loads(files['character_packages.json']))
    if any(row['id']==42 for row in registry['characters']):raise ValueError('Fixture character already declared')
    entry=copy.deepcopy(next(row for row in registry['characters'] if row['id']==8))
    manifest=read_source(root,'characters/packages.json')
    package=copy.deepcopy(next(row for row in manifest['packages'] if row['id']==8))
    package.update(key='fixture_guest',id=42,world_actor_id=42,battle_actor_id=42)
    # Rules only: the guest reuses Jiang Wei's presentation instead of declaring art of its own.
    for owned in ('assets','battle','ui'):package.pop(owned,None)
    definition,_,progression,excluded=compile_character(read_source(root,package['definition']),package,
        documents['skills.json'],documents['items.json'],validate_traits(documents))
    manifest['packages'].append(package)
    entry.update(id=42,world_actor_id=42,battle_actor_id=42,
                 definition_file='characters/fixture_guest/definition.json')
    entry.update(special_progression=progression,excluded_skills=excluded)
    registry['characters'].append(entry)
    return {'character_packages.json':registry,entry['definition_file']:definition},manifest

