"""Character authoring without source addresses, storage rows or derived-person code."""
import copy
import math
import re
from story_schema import fields,number
from combat_compiler import skill_reference

VALUE_MAX=(1<<64)-1
SHAPES=('erf','exp','log','square','arctan','tanh','root','inverse-square')
PARAMETERS=('initialSlope','slopeAcceleration_1to15','slopeAt15','T2','T3','k2','k3','tail')


def validate_growth(growth):
    fields(growth,('shape','middle_level','tail_width','base_level_1','level_15','parameters_by_stat'))
    if growth['shape'] not in SHAPES:raise ValueError('Unknown V13 growth shape')
    number(growth['middle_level'],65,16)
    def real(value,positive=False):
        if type(value) not in (int,float) or not math.isfinite(value) or value<0 or (positive and not value):
            raise ValueError('Invalid V13 growth parameter')
    real(growth['tail_width'],True)
    for name in ('base_level_1','level_15','parameters_by_stat'):
        if not isinstance(growth[name],list) or len(growth[name])!=6:raise ValueError(f'V13 growth requires six values: {name}')
    for row in growth['parameters_by_stat']:
        fields(row,PARAMETERS)
        for name in PARAMETERS:real(row[name],name in ('T2','T3'))
    for base,early in zip(growth['base_level_1'],growth['level_15']):
        number(base,VALUE_MAX);number(early,VALUE_MAX,base)
    if not growth['base_level_1'][0]:raise ValueError('Character base HP must be positive')


def validate_experience(curve):
    fields(curve,('schema','source_sha256','extension_anchor_level','extension_exponent','requirements'))
    if type(curve['schema']) is not int or curve['schema']!=1 or not isinstance(curve['source_sha256'],str) or not re.fullmatch('[a-f0-9]{64}',curve['source_sha256']):
        raise ValueError('Invalid character experience schema or source fingerprint')
    requirements=curve['requirements']
    if not isinstance(requirements,list) or len(requirements)!=1000:raise ValueError('Character experience must cover levels 1 through 1000')
    anchor=number(curve['extension_anchor_level'],len(requirements)-1,1)
    exponent=curve['extension_exponent']
    if type(exponent) not in (int,float) or not math.isfinite(exponent) or not 1<=exponent<=8:
        raise ValueError('Invalid character experience exponent')
    previous=0
    for level,need in enumerate(requirements,1):
        number(need,VALUE_MAX,max(1,previous));previous=need
        if level>anchor and need!=10*math.floor(requirements[anchor-1]*(level/anchor)**exponent/10+0.5):
            raise ValueError(f'Character experience extension disagrees with level {level}')
    number(sum(requirements),VALUE_MAX,1)


WEAPON_TYPES = {'sword', 'bow', 'blade', 'spear'}


def compile_character(source,package,skills_doc,items):
    fields(source,('schema','name','weapon_types','initial','growth','special_progression','notifications','excluded_skills'))
    if type(source['schema']) is not int or source['schema']!=2 or not isinstance(source['name'],str) or not source['name']:raise ValueError('Invalid V13 character source')
    if 'storage_row' in package:raise ValueError('Native character source does not accept storage_row')
    weapon_types=source['weapon_types']
    if not isinstance(weapon_types,list) or not weapon_types or len(weapon_types)!=len(set(weapon_types)) or any(w not in WEAPON_TYPES for w in weapon_types):
        raise ValueError(f"{package['definition']['source']}/weapon_types: expected non-empty unique weapon types")
    identity=number(package['id'],255,1)
    initial=source['initial'];fields(initial,('level','equipment','tactics'))
    number(initial['level'],VALUE_MAX,1)
    if not isinstance(initial['equipment'],list) or len(initial['equipment'])!=6:raise ValueError('Character equipment needs six slots')
    for item in initial['equipment']:number(item,65535)
    items_by_id={row['id']:row for row in items['items']}
    if any(item and item not in items_by_id for item in initial['equipment']):raise ValueError('Unknown character equipment reference')
    init_weapon=initial['equipment'][0]
    if init_weapon and items_by_id[init_weapon]['type'] not in weapon_types:
        raise ValueError(f"{package['definition']['source']}/initial/equipment[0]: weapon {init_weapon} ({items_by_id[init_weapon]['type']}) is not in weapon_types {weapon_types}")
    if not isinstance(initial['tactics'],list) or len(initial['tactics'])>30:raise ValueError('Character tactics outside capacity')
    skills_by_id={row['id']:row for row in skills_doc['skills']}
    for index,skill in enumerate(initial['tactics']):
        skill_reference(skills_by_id,skill,f"{package['definition']['source']}/initial/tactics/{index}")
    validate_growth(source['growth'])
    progression=copy.deepcopy(source['special_progression']);boundary=0
    if not isinstance(progression,list) or not progression:raise ValueError('Missing special progression')
    for row in progression:
        fields(row,('level_upper_bound','skill'));next_level=number(row['level_upper_bound'],99,1)
        if next_level<=boundary:raise ValueError('Special progression levels out of order')
        boundary=next_level;skill_reference(skills_by_id,row['skill'],f"{package['definition']['source']}/special_progression/{row['level_upper_bound']}/skill")
    if boundary!=99:raise ValueError('Special progression must cover level 99')
    if not isinstance(source['notifications'],list):raise ValueError('Invalid special notifications')
    notifications=[]
    for row in source['notifications']:
        fields(row,('level','name_resource'))
        notifications.append({'level':number(row['level'],99,1),'special_name_index':number(row['name_resource'],65535)})
    excluded=source['excluded_skills']
    if not isinstance(excluded,list) or len(set(excluded))!=len(excluded):raise ValueError('Invalid excluded skill list')
    for skill in excluded:skill_reference(skills_by_id,skill,f"{package['definition']['source']}/excluded_skills")
    if set(excluded)&(set(initial['tactics'])|{row['skill'] for row in progression}):raise ValueError('Excluded skill is granted by character source')
    record={'level':initial['level'],'equipment_ids':copy.deepcopy(initial['equipment']),
        'tactic_slots':initial['tactics']+[0]*(30-len(initial['tactics']))}
    raw={'schema':3,'actor_id':identity,'name':source['name'],'weapon_types':list(weapon_types),'initial':record,
         'growth':copy.deepcopy(source['growth']),'special_progression':progression,
         'special_notifications':notifications,'excluded_skills':copy.deepcopy(excluded)}
    return raw,progression,copy.deepcopy(excluded)
