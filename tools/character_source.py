"""Character definitions: identity, growth, progression and battle traits without derived-person code."""
import copy
import math
from enemy_speed_anchor import _shape as integrated_shape
from combat_compiler import skill_reference, validate_character_traits
from story_schema import fields, number

VALUE_MAX=(1<<64)-1
SHAPES=('erf','exp','log','square','arctan','tanh','root','inverse-square')
# One curve per character attribute, in the order the growth curve stores them.
STATS=('hp','mp','strength','defense','magic_defense','intelligence','speed')
GROWTH_FIELDS=('shape','middle_level','tail_start_level','tail_width','stats')
STAT_FIELDS=('level_1','level_15','initial_slope','slope_acceleration','slope_at_15','width_after_15',
             'width_after_middle','growth_after_15','growth_after_middle','growth_after_tail')
WIDTHS=('width_after_15','width_after_middle')
TACTIC_SLOTS=30
GROWTH_VALIDATION_LEVELS=300


def raw_stat_at(growth,stat,level):
    """Unrounded value of one attribute curve, mirroring CharacterGrowthCurve::at."""
    row=growth['stats'][stat]
    if level==1:return row['level_1']
    if level==15:return row['level_15']
    if level<15:
        x=level-1
        return row['level_1']+row['initial_slope']*x+0.5*row['slope_acceleration']*x*x
    t=level-15
    after_middle=level-growth['middle_level'] if level>growth['middle_level'] else 0
    after_tail=level-growth['tail_start_level'] if level>growth['tail_start_level'] else 0
    return (row['level_15']+row['slope_at_15']*t
            +row['growth_after_15']*integrated_shape(growth['shape'],t,row['width_after_15'])
            +row['growth_after_middle']*integrated_shape(growth['shape'],after_middle,row['width_after_middle'])
            +row['growth_after_tail']*integrated_shape(growth['shape'],after_tail,growth['tail_width']))


def validate_growth(growth):
    fields(growth,GROWTH_FIELDS)
    if growth['shape'] not in SHAPES:raise ValueError('Unknown growth shape')
    middle=number(growth['middle_level'],VALUE_MAX-1,16)
    number(growth['tail_start_level'],VALUE_MAX,middle+1)
    def real(value,positive=False,allow_negative=False):
        if type(value) not in (int,float) or not math.isfinite(value) or (value<0 and not allow_negative) or (positive and not value):
            raise ValueError('Invalid growth parameter')
    real(growth['tail_width'],True)
    if not isinstance(growth['stats'],dict) or set(growth['stats'])!=set(STATS):
        raise ValueError(f'Growth needs one curve for each of {STATS}')
    for stat in STATS:
        row=growth['stats'][stat];fields(row,STAT_FIELDS)
        for name in STAT_FIELDS[2:]:real(row[name],name in WIDTHS,name=='growth_after_tail')
        number(row['level_1'],VALUE_MAX);number(row['level_15'],VALUE_MAX,row['level_1'])
        # A negative tail closes a curve that grows too eagerly (MP after the first
        # playthrough); the curve must still rise at every level.
        if not row['slope_at_15']+row['growth_after_15']+row['growth_after_middle']+row['growth_after_tail']>0:
            raise ValueError(f'Growth asymptotic slope must be positive: {stat}')
        for level in range(1,GROWTH_VALIDATION_LEVELS):
            if not raw_stat_at(growth,stat,level+1)>=raw_stat_at(growth,stat,level):
                raise ValueError(f'Growth regresses at level {level+1}: {stat}')
    if not growth['stats']['hp']['level_1']:raise ValueError('Character base HP must be positive')


def validate_experience(curve):
    fields(curve,('schema','extension_anchor_level','extension_exponent','requirements'))
    if type(curve['schema']) is not int or curve['schema']!=1:raise ValueError('Invalid character experience schema')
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

def validate_special_progression(rows, check_skill, location):
    if not isinstance(rows, list) or not rows:
        raise ValueError(f'{location}: missing special progression')
    previous = 0
    for index, row in enumerate(rows):
        at = f'{location}/{index}'
        fields(row, ('level_upper_bound', 'skill'))
        upper = number(row['level_upper_bound'], VALUE_MAX, 1)
        if upper <= previous:
            raise ValueError(f'{at}: special progression levels out of order')
        check_skill(row['skill'], f'{at}/skill')
        previous = upper


def compile_character(source,package,skills_doc,items,battle_traits):
    """Return (compiled definition, trait performances keyed by trait id, special progression, excluded skills)."""
    fields(source,('schema','name','weapon_types','initial','growth','special_progression','excluded_skills','traits'),
           optional=('special_scaling',))
    if type(source['schema']) is not int or source['schema']!=3 or not isinstance(source['name'],str) or not source['name']:
        raise ValueError('Invalid character source')
    if 'storage_row' in package:raise ValueError('Character source does not accept storage_row')
    location=package['definition']
    weapon_types=source['weapon_types']
    if not isinstance(weapon_types,list) or not weapon_types or len(weapon_types)!=len(set(weapon_types)) or any(w not in WEAPON_TYPES for w in weapon_types):
        raise ValueError(f"{location}/weapon_types: expected non-empty unique weapon types")
    identity=number(package['id'],0xFFFF_FFFF,1)
    initial=source['initial'];fields(initial,('level','equipment','tactics'))
    number(initial['level'],VALUE_MAX,1)
    if not isinstance(initial['equipment'],list) or len(initial['equipment'])!=6:raise ValueError('Character equipment needs six slots')
    for item in initial['equipment']:number(item,65535)
    items_by_id={row['id']:row for row in items['items']}
    if any(item and item not in items_by_id for item in initial['equipment']):raise ValueError('Unknown character equipment reference')
    init_weapon=initial['equipment'][0]
    if init_weapon and items_by_id[init_weapon]['type'] not in weapon_types:
        raise ValueError(f"{location}/initial/equipment[0]: weapon {init_weapon} ({items_by_id[init_weapon]['type']}) is not in weapon_types {weapon_types}")
    if not isinstance(initial['tactics'],list):raise ValueError('Character initial tactics must be a list')
    skills_by_id={row['id']:row for row in skills_doc['skills']}
    slots=[0]*TACTIC_SLOTS;occupied=set()
    for index,entry in enumerate(initial['tactics']):
        fields(entry,('slot','skill'));at=f"{location}/initial/tactics/{index}"
        slot=number(entry['slot'],TACTIC_SLOTS-1)
        if slot in occupied:raise ValueError(f'{at}: tactic slot {slot} is assigned twice')
        occupied.add(slot);slots[slot]=skill_reference(skills_by_id,entry['skill'],at+'/skill') or 0
    validate_growth(source['growth'])
    progression=copy.deepcopy(source['special_progression'])
    # The final tier also supplies the unlocked skills above its last explicit boundary.
    validate_special_progression(progression, lambda skill, at: skill_reference(skills_by_id, skill, at),
                                 f'{location}/special_progression')
    # A notice announces the special attack that just became current; levels below the join level cannot be reached.
    notices=[{'level':1,'special_name_index':progression[0]['skill']}]+[
        {'level':previous['level_upper_bound']+1,'special_name_index':row['skill']}
        for previous,row in zip(progression,progression[1:])]
    notices=[row for row in notices if row['level']>=initial['level']]
    excluded=source['excluded_skills']
    if not isinstance(excluded,list) or len(set(excluded))!=len(excluded):raise ValueError('Invalid excluded skill list')
    for skill in excluded:skill_reference(skills_by_id,skill,f"{location}/excluded_skills")
    if set(excluded)&({entry['skill'] for entry in initial['tactics']}|{row['skill'] for row in progression}):
        raise ValueError('Excluded skill is granted by character source')
    if not isinstance(source['traits'],list):raise ValueError('Character traits must be a list')
    bindings=[{key:value for key,value in binding.items() if key in ('id','min_level')}
              if isinstance(binding,dict) else binding for binding in source['traits']]
    validate_character_traits(bindings,battle_traits,f'{location}/traits')
    performances={str(binding['id']):copy.deepcopy(binding['performance'])
                  for binding in source['traits'] if 'performance' in binding}
    record={'level':initial['level'],'equipment_ids':copy.deepcopy(initial['equipment']),'tactic_slots':slots}
    raw={'schema':3,'actor_id':identity,'name':source['name'],'weapon_types':list(weapon_types),'initial':record,
         'growth':copy.deepcopy(source['growth']),'special_progression':progression,
         'special_notifications':notices,'excluded_skills':copy.deepcopy(excluded),'traits':bindings}
    if 'special_scaling' in source:
        scaling = source['special_scaling']
        fields(scaling, ('attack', 'defense', 'intelligence', 'magic_defense', 'speed', 'max_hp'))
        raw['special_scaling'] = {key: number(scaling[key], 1000) for key in
                                  ('attack', 'defense', 'intelligence', 'magic_defense', 'speed', 'max_hp')}
    return raw,performances,progression,copy.deepcopy(excluded)
