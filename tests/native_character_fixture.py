"""Compile character rules in isolation, reusing the candidate's presentation."""
import copy
from character_packages import read_source
from character_source import compile_character
from combat_compiler import validate_traits
from source_character_fixture import guest_declaration


def compile_fixture(source,files,documents):
    resources,manifest=guest_declaration(source,files,documents)
    package=copy.deepcopy(manifest['packages'][-1])
    original=read_source(source,'characters/liubei.json');original['growth']['stats']['strength']['level_1']+=1
    original_package=next(row for row in manifest['packages'] if row['id']==1)
    edited,_,_,_=compile_character(original,original_package,documents['skills.json'],documents['items.json'],
                                   validate_traits(documents))
    registry=resources['character_packages.json']
    resources[next(row['definition_file'] for row in registry['characters'] if row['id']==1)]=edited
    return {'schema':2,'scope':'Constructed source character/rule fixture; unchanged shared artwork.',
            'resources':resources,'package':package,'identity':42}

