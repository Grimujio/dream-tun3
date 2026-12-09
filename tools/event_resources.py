"""Typed resource declarations shared by mainline and independent event packages."""
import json
from pathlib import Path
from story_schema import fields,name,number

RESOURCE_OPERATIONS={'music':('music','track'),'sound':('sounds','sound'),
                     'shop':('shops','shop'),'full_screen_message':('narrations','narration')}


def battle_argument(definition):
    if isinstance(definition,dict) and 'encounter' in definition:
        fields(definition,('encounter',))
        if definition['encounter'] is not True:raise ValueError('Map encounter declaration must be true')
        return None
    fields(definition,('kind',))
    return number(definition['kind'],255)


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
    return value


def validate_scene_objects(definitions, map_regions=None, catalog=None):
    fields(definitions,('schema','objects','screen_commands','banks','effect_frames'))
    if type(definitions['schema']) is not int or definitions['schema']!=4:raise ValueError('Unsupported scene object schema')
    effects=definitions['effect_frames']
    if not isinstance(effects,dict) or set(effects)!={'screen_overlay','scene_sequence','falling'}:
        raise ValueError('Invalid scenery effect frame table')
    for key,row in effects.items():
        fields(row,('first','count'))
        number(row['first'],65535);number(row['count'],65535,1)
    objects=definitions['objects']
    if not isinstance(objects,list):raise ValueError('Scene objects must be named declarations')
    banks=definitions['banks']
    if not isinstance(banks,list) or not banks:raise ValueError('Scenery needs map image banks')
    maps=set();groups=set();frames={}
    for bank in banks:
        if not isinstance(bank,dict) or set(bank) not in ({'name','frames','maps'},{'name','frames','map_group'}):raise ValueError('Invalid scenery bank')
        identity=name(bank['name'])
        if identity in frames:raise ValueError('Duplicate scenery bank: '+identity)
        if not isinstance(bank['frames'],list) or not bank['frames']:raise ValueError('Empty scenery bank: '+identity)
        frames[identity]=set()
        for frame in bank['frames']:frames[identity].add(number(frame,65535))
        if 'map_group' in bank:
            group=number(bank['map_group'],255)
            if group in groups:raise ValueError('Scenery map group belongs to two banks')
            groups.add(group)
        else:
            if not isinstance(bank['maps'],list) or not bank['maps']:raise ValueError('Scenery bank without maps: '+identity)
            resolved=[]
            for map_name in bank['maps']:
                if catalog is None:raise ValueError('A map catalog is required for scenery banks')
                map_id=catalog.map_id(map_name)
                if map_id in maps:raise ValueError('Scenery map belongs to two banks')
                maps.add(map_id)
                resolved.append(map_id)
            bank['maps']=resolved
    def holds(map_id,frame):
        for bank in banks:
            if frame not in frames[bank['name']]:continue
            if 'map_group' in bank:
                if map_regions is None or map_regions.get(map_id)!=bank['map_group']:continue
            elif map_id not in bank['maps']:continue
            return True
        return False
    names=set()
    for row in objects:
        fields(row,('name','map','x','y','frame'));identity=name(row['name'])
        if identity in names:raise ValueError('Duplicate scene object: '+identity)
        names.add(identity)
        if catalog is None:raise ValueError('A map catalog is required for scene objects')
        row['map']=catalog.map_id(row['map'])
        for field in ('map','x','y','frame'):number(row[field],65535)
        if not holds(row['map'],row['frame']):raise ValueError('Scene object frame has no image on its map: '+identity)
    commands=definitions['screen_commands']
    if not isinstance(commands,list):raise ValueError('Invalid screen overlay commands')
    for row in commands:
        if not isinstance(row,list) or len(row)!=3:raise ValueError('Invalid screen overlay command')
        # Screen overlay commands use viewport pixels; sprites may start off-screen.
        for value in row[:2]:
            if type(value) is not int or not -512<=value<=512:raise ValueError('Invalid screen overlay coordinate')
        number(row[2],65535)
    return names


def map_regions_from_source(root):
    root = Path(root)
    path = next((candidate / 'story/chapters/world.json' for candidate in (root, root.parent)
                 if (candidate / 'story/chapters/world.json').is_file()), None)
    if path is None:
        return None
    from map_catalog import load as load_map_catalog
    catalog_root = next((candidate for candidate in (root, root.parent)
                         if (candidate / 'scenes/maps.json').is_file()), None)
    if catalog_root is None:
        raise ValueError(f'{root}: missing scenes/maps.json')
    catalog = load_map_catalog(catalog_root)
    document = json.loads(path.read_text(encoding='utf-8'))
    regions = {}
    for alias, row in document.get('maps', {}).items():
        if not isinstance(row, dict) or 'region' not in row:
            raise ValueError(f'{alias}: map declaration is missing its region')
        map_id = catalog.map_id(catalog.scene(alias).map_name)
        region = number(row['region'], 255)
        if regions.setdefault(map_id, region) != region:
            raise ValueError(f'Map {map_id} is declared in two regions')
    return regions


def validate_shop_shelves(shops_doc, items_doc):
    shelves=shops_doc['shops']
    if not isinstance(shelves,dict):raise ValueError('shops.json/shops: expected named shelves')
    known={row['id'] for row in items_doc['items']}
    for identity,rows in shelves.items():
        name(identity)
        location=f'shops.json/shops/{identity}'
        if not isinstance(rows,list) or any(type(item) is not int for item in rows) or len(rows)!=len(set(rows)):
            raise ValueError(f'{location}: duplicate or malformed shop item')
        for item in rows:
            if item<=0 or item not in known:
                raise ValueError(f'{location}: missing item definition {item}')
    return shelves


def validate_resources(source,documents,catalog=None):
    map_regions={}
    for alias,declaration in source.get('maps',{}).items():
        if not isinstance(declaration,dict) or 'region' not in declaration:
            raise ValueError('Map declaration is missing its region')
        if catalog is None:raise ValueError('A map catalog is required')
        map_id=catalog.map_id(catalog.scene(alias).map_name);region=number(declaration['region'],255)
        if map_regions.setdefault(map_id,region)!=region:
            raise ValueError(f'Map {map_id} is declared in two regions')
    # The decorations document was validated and converted when it was decoded.
    objects={row['name'] for row in documents['decorations.json'].get('objects', [])} \
        if 'decorations.json' in documents else set()
    if 'world' in source:
        visible=source['world']['start']['visible_objects']
        if not isinstance(visible,list) or any(not isinstance(value,str) or value not in objects for value in visible) or len(set(visible))!=len(visible):
            raise ValueError('Invalid initial visible scene objects')
    resources=source.get('resources',{})
    if not isinstance(resources,dict) or set(resources)-{'music','sounds','shops','narrations','scene_objects'}:raise ValueError('Invalid event resource tables')
    for table,declarations in resources.items():
        if not isinstance(declarations,dict):raise ValueError('Expected event resource aliases: '+table)
        shelves=validate_shop_shelves(documents['shops.json'],documents['items.json']) if table=='shops' else None
        for alias in declarations:
            name(alias);value=resource_argument(source,table,alias)
            if table=='music':
                manifest=documents['assets/audio/manifest.json']
                if not any(track['command']==value for track in manifest['tracks']):raise ValueError('Missing music resource: '+alias)
            elif table=='sounds':number(value,len(documents['psg.json']['signals'])-1)
            elif table=='shops':
                if value not in shelves:
                    raise ValueError('Unknown shop shelf: '+alias+' -> '+value)
            elif table=='scene_objects':
                objects=documents['decorations.json']['objects']
                matches=[row for row in objects if row['name']==value]
                if len(matches)!=1:raise ValueError('Missing scene object: '+alias)
            elif str(value) not in documents['narration.json']['messages']:raise ValueError('Missing narration resource: '+alias)
    battles=source.get('battles',{})
    if not isinstance(battles,dict):raise ValueError('Expected battle declarations')
    for alias,definition in battles.items():
        name(alias);value=battle_argument(definition)
        if value is None:continue
        encounters=documents['encounters.json']['encounters'];kind=value&255
        number(kind,len(encounters)-1)
        if not encounters[kind]['formations']:raise ValueError('Missing battle formation: '+alias)


def resource_documents(files):
    """Decode only the catalogs needed by resource validation, never runtime paths."""
    import json
    names=('assets/audio/manifest.json','psg.json','inventory.json','items.json','shops.json','narration.json','encounters.json','decorations.json')
    return {key:json.loads(files[key]) for key in names if key in files}
