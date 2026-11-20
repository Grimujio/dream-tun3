"""Typed resource declarations shared by mainline and independent event packages."""
from story_schema import fields,name,number

RESOURCE_OPERATIONS={'music':('music','track'),'sound':('sounds','sound'),
                     'shop':('shops','shop'),'full_screen_message':('narrations','narration')}


def battle_argument(definition):
    if isinstance(definition,dict) and 'encounter' in definition:
        fields(definition,('encounter',))
        if definition['encounter'] is not True:raise ValueError('Map encounter declaration must be true')
        return 65535
    fields(definition,('kind',))
    return number(definition['kind'],75)


def resource_argument(source,table,alias):
    if table=='battles':
        declarations=source.get('battles',{})
        if alias not in declarations:raise ValueError('Unknown battle: '+str(alias))
        return battle_argument(declarations[alias])
    declarations=source.get('resources',{}).get(table,{})
    if alias not in declarations:raise ValueError('Unknown event resource alias: '+table+'/'+str(alias))
    if table in ('scene_objects','shops'):
        return name(declarations[alias])
    value=number(declarations[alias],32767 if table in ('music','sounds') else 65535)
    return value|0x8000 if table=='sounds' else value


def validate_scene_objects(definitions):
    fields(definitions,('schema','objects','frames','banks','screen_commands'))
    if type(definitions['schema']) is not int or definitions['schema']!=2:raise ValueError('Unsupported scene object schema')
    objects=definitions['objects']
    if not isinstance(objects,list):raise ValueError('Scene objects must be named declarations')
    names=set()
    for row in objects:
        fields(row,('name','map','x','y','frame'));identity=name(row['name'])
        if identity in names:raise ValueError('Duplicate scene object: '+identity)
        names.add(identity)
        for field in ('map','x','y','frame'):number(row[field],65535)
        if str(row['frame']) not in definitions['frames']:raise ValueError('Missing scene object frame: '+identity)
    return names


def validate_shop_shelves(inventory):
    shelves=inventory['shops']
    if not isinstance(shelves,dict):raise ValueError('original_inventory.json/shops: expected named shelves')
    for identity,rows in shelves.items():
        name(identity)
        location=f'original_inventory.json/shops/{identity}'
        if not isinstance(rows,list) or any(type(item) is not int for item in rows) or len(rows)!=len(set(rows)):
            raise ValueError(f'{location}: duplicate or malformed shop item')
        for item in rows:
            if item<=0 or str(item) not in inventory['item_definitions']:
                raise ValueError(f'{location}: missing item definition {item}')
    return shelves


def validate_resources(source,documents):
    objects=validate_scene_objects(documents['original_decorations.json']) if 'original_decorations.json' in documents else set()
    if 'world' in source:
        visible=source['world']['start']['visible_objects']
        if not isinstance(visible,list) or any(not isinstance(value,str) or value not in objects for value in visible) or len(set(visible))!=len(visible):
            raise ValueError('Invalid initial visible scene objects')
    resources=source.get('resources',{})
    if not isinstance(resources,dict) or set(resources)-{'music','sounds','shops','narrations','scene_objects'}:raise ValueError('Invalid event resource tables')
    for table,declarations in resources.items():
        if not isinstance(declarations,dict):raise ValueError('Expected event resource aliases: '+table)
        shelves=validate_shop_shelves(documents['original_inventory.json']) if table=='shops' else None
        for alias in declarations:
            name(alias);value=resource_argument(source,table,alias)
            if table=='music':
                manifest=documents['assets/audio/manifest.json']
                if not any(track['command']==value for track in manifest['tracks']):raise ValueError('Missing music resource: '+alias)
            elif table=='sounds':number(value&32767,len(documents['original_psg.json']['commands'])-1)
            elif table=='shops':
                if value not in shelves:
                    raise ValueError('Unknown shop shelf: '+alias+' -> '+value)
            elif table=='scene_objects':
                definitions=documents['original_decorations.json'];objects=definitions['objects']
                matches=[row for row in objects if row['name']==value]
                if len(matches)!=1:raise ValueError('Missing scene object: '+alias)
                row=matches[0]
                if not isinstance(row,dict) or str(row.get('frame')) not in definitions['frames']:raise ValueError('Missing scene object frame: '+alias)
                number(row['map'],65535)
            elif str(value) not in documents['original_narration.json']['messages']:raise ValueError('Missing narration resource: '+alias)
    battles=source.get('battles',{})
    if not isinstance(battles,dict):raise ValueError('Expected battle declarations')
    for alias,definition in battles.items():
        name(alias);value=battle_argument(definition)
        if value==65535:continue
        combat=documents['original_combat.json'];kind=value&255
        number(kind,len(combat['formation_choice_counts'])-1)
        if not any(row['kind']==kind for row in combat['formations']['formations']):raise ValueError('Missing battle formation: '+alias)


def resource_documents(files):
    """Decode only the catalogs needed by resource validation, never runtime paths."""
    import json
    names=('assets/audio/manifest.json','original_psg.json','original_inventory.json','original_narration.json','original_combat.json','original_decorations.json')
    return {key:json.loads(files[key]) for key in names if key in files}
