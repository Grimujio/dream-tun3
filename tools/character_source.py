"""Character authoring without source addresses, storage rows or derived-person code."""
import copy
from story_schema import fields,number
from combat_compiler import skill_reference

STATS=('intelligence','speed','hp','max_hp','mp','max_mp','strength','defense')
GAINS=('max_hp','max_mp','strength','defense','intelligence','speed')


def compile_character(source,package,combat):
    fields(source,('schema','name','initial','growth','special_progression','notifications','excluded_skills'))
    if type(source['schema']) is not int or source['schema']!=1 or not isinstance(source['name'],str) or not source['name']:raise ValueError('Invalid native character source')
    if 'storage_row' in package:raise ValueError('Native character source does not accept storage_row')
    identity=number(package['id'],255,1)
    initial=source['initial'];fields(initial,('level','experience','experience_remaining','equipment','tactics',*STATS))
    number(initial['level'],99,1);number(initial['experience'],0xffffffff);number(initial['experience_remaining'],65535)
    number(package['recruitment']['minimum_level'],99,initial['level'])
    for field in STATS:number(initial[field],65535)
    if not initial['max_hp'] or initial['hp']>initial['max_hp'] or initial['mp']>initial['max_mp']:raise ValueError('Invalid native character health/magic')
    if not isinstance(initial['equipment'],list) or len(initial['equipment'])!=6:raise ValueError('Character equipment needs six slots')
    for item in initial['equipment']:number(item,65535)
    if any(item and str(item) not in combat['equipment'] for item in initial['equipment']):raise ValueError('Unknown character equipment reference')
    if not isinstance(initial['tactics'],list) or len(initial['tactics'])>30:raise ValueError('Character tactics outside capacity')
    maximum=len(combat['skills'])-1
    for index,skill in enumerate(initial['tactics']):
        skill_reference(combat['skills'],skill,f"{package['definition']['source']}/initial/tactics/{index}")
    if not isinstance(source['growth'],list) or len(source['growth'])!=99:raise ValueError('Character growth must cover 99 levels')
    growth=[]
    for level,row in enumerate(source['growth'],1):
        fields(row,('level','gains','experience_required'));fields(row['gains'],GAINS)
        if number(row['level'],99,1)!=level:raise ValueError('Character growth levels out of order')
        for amount in row['gains'].values():number(amount,65535)
        growth.append({'level':level,'attribute_gains':copy.deepcopy(row['gains']),'xp_requirement_table_word':number(row['experience_required'],65535)})
    progression=copy.deepcopy(source['special_progression']);boundary=0
    if not isinstance(progression,list) or not progression:raise ValueError('Missing special progression')
    for row in progression:
        fields(row,('level_upper_bound','skill'));next_level=number(row['level_upper_bound'],99,1)
        if next_level<=boundary:raise ValueError('Special progression levels out of order')
        boundary=next_level;skill_reference(combat['skills'],row['skill'],f"{package['definition']['source']}/special_progression/{row['level_upper_bound']}/skill")
    if boundary!=99:raise ValueError('Special progression must cover level 99')
    if not isinstance(source['notifications'],list):raise ValueError('Invalid special notifications')
    notifications=[]
    for row in source['notifications']:
        fields(row,('level','name_resource'))
        notifications.append({'level':number(row['level'],99,1),'special_name_index':number(row['name_resource'],65535)})
    excluded=source['excluded_skills']
    if not isinstance(excluded,list) or len(set(excluded))!=len(excluded):raise ValueError('Invalid excluded skill list')
    for skill in excluded:number(skill,maximum)
    if set(excluded)&(set(initial['tactics'])|{row['skill'] for row in progression}):raise ValueError('Excluded skill is granted by character source')
    record={field:initial[field] for field in STATS}
    record.update(identity_byte=identity,level=initial['level'],xp=initial['experience'],remaining_xp_word=initial['experience_remaining'],
        equipment_ids=copy.deepcopy(initial['equipment']),tactic_slots=initial['tactics']+[0]*(30-len(initial['tactics'])))
    raw={'schema':2,'actor_id':identity,'name':source['name'],'initial':record,
         'growth_by_level':growth,'special_progression':progression,
         'special_notifications':notifications,'excluded_skills':copy.deepcopy(excluded)}
    return raw,progression,copy.deepcopy(excluded)
