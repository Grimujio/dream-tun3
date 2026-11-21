"""Validate authored crafting and mutually exclusive per-enemy drops."""
import json
import copy
from unicode_font import register


LABELS = {
    'buy': '买入', 'sell': '卖出', 'forge': '锻造', 'recipes': '锻造配方',
    'empty': '暂无配方', 'cost': '金币', 'materials': '所需材料', 'owned': '持有',
    'confirm': '确认打造？', 'success': '打造成功', 'missing': '材料不足',
    'poor': '金币不足', 'full': '背包空间不足', 'invalid': '无法完成交易',
    'choose': '上下选择 确认查看', 'craft_hint': '确认打造 取消返回',
    'page_hint': '上下选路线 取消返回', 'loot': '战斗战利品', 'received': '已获得',
    'pending': '待领取',
    'receipt': '确认继续', 'digits': '0123456789 /x:>+-()R',
    'equipped_hint': '包含已装备马匹',
    'material_one': '材料一', 'material_two': '材料二', 'result': '合成物',
    'extra': '额外材料', 'execute': '锻造', 'cancel': '取消', 'fallback': '回生药',
    'attack': '攻', 'defense': '防', 'intelligence': '智', 'speed': '速',
}

BASE_ACCESSORIES = {
    337: {'bonus': {'intelligence': 10}, 'description': '精神力上升'},
    338: {'passive': {'id': 'fire_half', 'percent': 50}, 'description': '火计损伤减半'},
    339: {'bonus': {'attack': 10}, 'description': '攻击力+１0'},
    340: {'bonus': {'speed': 20}, 'description': '速度上升'},
    341: {'bonus': {'defense': 10}, 'description': '防御力+１0'},
    342: {'bonus': {'defense': 20}, 'description': '防御力+20'},
    343: {'passive': {'id': 'ice_half', 'percent': 50}, 'description': '水计损伤减半'},
    344: {'passive': {'id': 'thunder_half', 'percent': 50}, 'description': '雷计损伤减半'},
    345: {'passive': {'id': 'earth_half', 'percent': 50}, 'description': '石计损伤减半'},
    346: {'description': '　'},
    347: {'passive': {'id': 'immune_assassination', 'percent': 100}, 'description': '防止敌人暗杀'},
    348: {'bonus': {'period_reduction': 1}, 'description': '时间加速'},
    349: {'passive': {'id': 'immune_common5', 'percent': 100}, 'description': '异常状态防止'},
    350: {'passive': {'id': 'wind_half', 'percent': 50}, 'description': '风计损伤减半'},
    351: {'passive': {'id': 'immune_confusion', 'percent': 100}, 'description': '防止混乱'},
    352: {'passive': {'id': 'immune_sleep', 'percent': 100}, 'description': '防止催眠'},
}

FIELD_GROUP_ITEMS = {45: 100, 46: 999}
FIELD_TACTIC_AMOUNTS = {1: 50, 2: 120, 3: 300, 4: 150, 5: 250}


def integer(value, low, high, location):
    if type(value) is not int or not low <= value <= high:
        raise ValueError(f'{location}: expected integer in {low}..{high}')
    return value


def compile_economy(source, files):
    path = source / 'economy' / 'economy.json'
    data = json.loads(path.read_text(encoding='utf-8'))
    if set(data) != {'schema', 'items', 'recipes', 'drops', 'first_wins'} or type(data['schema']) is not int or data['schema'] != 1:
        raise ValueError('economy/economy.json: invalid schema')
    inventory = json.loads(files['original_inventory.json'])
    combat = json.loads(files['original_combat.json'])
    interface = json.loads(files['original_interface.json'])
    font = json.loads(files['font_glyphs.json'])
    effects = {'physical','fire','earth','wind','thunder','ice','spell','elements','all','critical','reflect',
               'immune_confusion','immune_sleep','immune_assassination','immune_common5','immune_sleep_confusion',
               'thunder_half','earth_half','fire_half','ice_half','wind_half'}
    item_ids = set()
    equipment_items = {}
    categories = inventory['equipment_categories']
    actor_classes = inventory['actor_classes']
    ranges = inventory['category_ranges']
    if not isinstance(categories,list) or not isinstance(actor_classes,list) or len(actor_classes)<len(categories):
        raise ValueError('Mismatched equipment actor tables')
    if any(not isinstance(row,list) or len(row)!=6 for row in categories):
        raise ValueError('Equipment categories must have six fields')
    if any(class_bits!=0 for class_bits in actor_classes[len(categories):]):
        raise ValueError('Extension equipment profile has no base category table')
    table_count = min(len(inventory['types']), len(inventory['prices']))
    for identity in range(1, table_count):
        slots=[0]*6
        for profile,row in enumerate(categories):
            for field,category in enumerate(row):
                if not 1<=category<=len(ranges):
                    raise ValueError(f'equipment_categories/{profile}/{field}: unknown category')
                bounds=ranges[category-1]
                if bounds[0]<=identity<=bounds[1] and inventory['types'][identity]&(1<<actor_classes[profile]):
                    slots[field]|=1<<profile
        if any(slots):equipment_items[str(identity)]={'slots':slots,'sellable':True}
    descriptions={}
    text_directory=source/'text_sources'
    if text_directory.is_dir():
        for path in text_directory.glob('*.json'):
            text=json.loads(path.read_text(encoding='utf-8'))
            name=text.get('name','')
            if name.startswith('interface.item_descriptions.'):
                identity=int(name.rsplit('.',1)[1])
                if text.get('parts'):descriptions[identity]=text['parts'][0].get('text','')
    for identity,definition in BASE_ACCESSORIES.items():
        if identity in descriptions and descriptions[identity]!=definition['description']:
            raise ValueError(f'Base accessory {identity} description differs from its definition')
        row=combat['equipment'][str(identity)]
        if 'bonus' in definition:row['bonus']=copy.deepcopy(definition['bonus'])
        if 'passive' in definition:row['passive']=copy.deepcopy(definition['passive'])
    treasure_kinds={'inventory_item':'item','cash_table':'cash','tactic':'tactic','key':'key'}
    for treasure in inventory['treasures']['objects']:
        kind=treasure_kinds[treasure.pop('reward_kind')]
        reward={'kind':kind,'id':treasure.pop('reward_id')}
        if kind=='cash':reward['amount']=treasure.pop('cash_amount')
        treasure.pop('argument',None)
        treasure['reward']=reward
    if not isinstance(data['items'], list):raise ValueError('Invalid equipment item list')
    inherited_mounts = {}
    for item in data['items']:
        if set(item) != {'id','name','slot','compatibility','menu','battle','effect','reference','description'}:
            raise ValueError('Invalid equipment item fields')
        identity = integer(item['id'],369,65535,'equipment ID')
        if identity in item_ids:raise ValueError('Duplicate equipment ID')
        item_ids.add(identity)
        slot = integer(item['slot'],1,3,'equipment slot')
        integer(item['compatibility'],1,0xffffffff,'equipment compatibility')
        reference = integer(item['reference'],177,336,'equipment reference')
        if str(reference) not in combat['equipment']:raise ValueError('Unknown equipment reference')
        for field in ('name','description'):
            if not isinstance(item[field],str) or not item[field]:raise ValueError('Missing equipment text')
        if len(item['name'])>4:raise ValueError('Equipment name exceeds four cells')
        # Forge effect row spans x=48..279 with the original 8/16px glyphs.
        description = item['description']
        if any(char in description for char in '\r\n\t') or sum(8 if ord(char)<128 else 16 for char in description)>232:
            raise ValueError(f'Equipment {identity} description exceeds one line (232 pixels)')
        for view in ('menu','battle'):
            if set(item[view]) != {'attack','defense','intelligence','speed'}:raise ValueError('Invalid equipment statistics')
            for stat in ('attack','defense'):integer(item[view][stat],0,65535,stat)
            for stat in ('intelligence','speed'):integer(item[view][stat],-128,127,stat)
        effect = item['effect']
        if set(effect) not in ({'id','percent'},{'id','percent','inherited_horse'}) or effect['id'] not in effects:
            raise ValueError('Unknown equipment passive')
        integer(effect['percent'],1,100,'passive percent')
        if 'inherited_horse' in effect:integer(effect['inherited_horse'],337,352,'inherited horse')
        if 'inherited_horse' in effect:
            inherited=BASE_ACCESSORIES[effect['inherited_horse']].get('passive')
            if not inherited or inherited['id']!=effect['id']:
                raise ValueError(f'Equipment {identity} cannot inherit effect from horse {effect["inherited_horse"]}')
            inherited_mounts[identity]=effect['inherited_horse']
        explicit_slots=[0]*6;explicit_slots[slot]=item['compatibility']
        equipment_items[str(identity)] = {'slots':explicit_slots,'sellable':False}
        for table, default in [(inventory['prices'],0),(inventory['types'],0),(interface['shop']['types'],0),
                               (interface['item_names'],[]),(interface['item_descriptions'],[])]:
            while len(table)<=identity:table.append(copy.deepcopy(default))
        inventory['prices'][identity] = 0  # No sale price is supplied by the design.
        inventory['types'][identity] = inventory['types'][reference]
        interface['shop']['types'][identity] = interface['shop']['types'][reference]
        interface['item_names'][identity] = [register(char,font['glyphs'],'equipment name') for char in item['name'].ljust(4,'　')]
        interface['item_descriptions'][identity] = [register(char,font['glyphs'],'equipment description') for char in item['description']]
        row = {**item['battle'],'type':0,'hit_group':0,'critical_group':0,'passive':effect}
        for table in ('equipment','skill_equipment_rows','weapon_attack_rows'):combat[table][str(identity)] = copy.deepcopy(row)
        combat['skill_equipment_rows'][str(identity)]['intelligence'] &= 255
        words = interface['shop']['definitions']
        while len(words)<(identity+1)*12:words.append(0)
        stats = item['menu']
        words[identity*12:(identity+1)*12] = [stats['attack']>>8,stats['attack']&255,stats['defense']>>8,stats['defense']&255,
                                           stats['intelligence']&255,stats['speed']&255,0,0,0,0,0,item['compatibility']&255]
    inventory['equipment_items'] = equipment_items
    inventory.pop('resource_item_ids', None)
    item_definitions = {}
    count = min(len(inventory['types']), len(inventory['prices']))
    for identity in range(1, count):
        definition = {
            'type': inventory['types'][identity],
            'price': inventory['prices'][identity],
            'sellable': identity not in item_ids,
            'purchasable': identity <= 352 or identity in item_ids,
        }
        battle = inventory['battle_items'][identity] if identity < len(inventory['battle_items']) else None
        if battle:
            operation=battle['operation']
            if operation in ('heal_hp','heal_mp','heal_both'):
                use={'kind':'restore','all_targets':bool(battle['all_targets'])}
                if operation in ('heal_hp','heal_both'):use['hp']=battle['amount']
                if operation in ('heal_mp','heal_both'):use['mp']=battle['amount']
                definition['use']=use
        if identity in FIELD_GROUP_ITEMS:
            definition['use']={'kind':'restore','hp':FIELD_GROUP_ITEMS[identity],'mp':FIELD_GROUP_ITEMS[identity],'all_targets':True}
        elif identity==47:definition['use']={'kind':'increase_maximum','max_hp':50,'all_targets':False}
        elif identity==48:definition['use']={'kind':'increase_maximum','max_mp':20,'all_targets':False}
        item_definitions[str(identity)] = definition
    inventory['schema'] = 2
    inventory['item_definitions'] = item_definitions
    field_tactics={}
    for identity,amount in FIELD_TACTIC_AMOUNTS.items():
        field_tactics[str(identity)]={'hp':amount,'all_targets':identity>=4}
    inventory['field_tactic_effects']=field_tactics
    inventory.pop('field_equipment_rows',None)
    inventory.pop('category_ranges',None)
    inventory.pop('actor_classes',None)
    valid_items = {int(identity) for identity in item_definitions}
    enemies = {row['id'] for row in combat['enemies']}
    def amount(row, location):
        if set(row) != {'item', 'quantity'}:
            raise ValueError(location + ': expected item and quantity')
        item = integer(row['item'], 1, 65535, location)
        if item not in valid_items or not item_definitions[str(item)]['purchasable']:
            raise ValueError('economy/economy.json:' + location + ': unknown or non-tradable item')
        integer(row['quantity'], 1, 99, location)
    if not isinstance(data['recipes'], list) or len(data['recipes']) > 4096:
        raise ValueError('Invalid recipe list')
    ids = set()
    pairs = set()
    for recipe in data['recipes']:
        if set(recipe) != {'id', 'product', 'materials', 'gold'}:
            raise ValueError('Invalid recipe fields')
        identity = recipe['id']
        if not isinstance(identity, str) or not identity or len(identity) > 128 or identity in ids:
            raise ValueError('Invalid or duplicate recipe ID')
        ids.add(identity)
        amount(recipe['product'], identity + '/product')
        integer(recipe['gold'], 0, 9999999, identity + '/gold')
        if not isinstance(recipe['materials'], list) or len(recipe['materials']) != 2:
            raise ValueError(identity + ': V4 requires exactly two materials')
        for row in recipe['materials']:
            amount(row, identity + '/materials')
            if row['quantity'] != 1:raise ValueError(identity + ': V4 material quantity must be one')
        pair = tuple(sorted(row['item'] for row in recipe['materials']))
        if pair in pairs:raise ValueError(identity + ': duplicate unordered material pair')
        pairs.add(pair)
        mount=inherited_mounts.get(recipe['product']['item'])
        if mount:
            if mount not in pair:raise ValueError(identity + ': inherited horse is absent from the recipe')
            recipe['equipped_material']=mount
    data['recipes'].sort(key=lambda row:(row['product']['item'],row['id']))
    dependencies = {}
    for recipe in data['recipes']:
        dependencies.setdefault(recipe['product']['item'],set()).update(row['item'] for row in recipe['materials'])
    visited, visiting = set(), set()
    def visit(item):
        if item in visiting:raise ValueError('Cyclic crafting recipe dependency')
        if item in visited:return
        visiting.add(item)
        for material in dependencies.get(item,()):
            if material in dependencies:visit(material)
        visiting.remove(item);visited.add(item)
    for item in dependencies:visit(item)
    if not isinstance(data['drops'], list):
        raise ValueError('Invalid drop list')
    seen = set()
    for table in data['drops']:
        if set(table) != {'enemy', 'entries'}:
            raise ValueError('Invalid drop table fields')
        integer(table['enemy'], 1, 65535, 'drop enemy')
        if table['enemy'] not in enemies or table['enemy'] in seen:
            raise ValueError('Unknown or duplicate drop enemy')
        seen.add(table['enemy'])
        if not isinstance(table['entries'], list) or not table['entries']:
            raise ValueError('Empty drop entries')
        total = 0
        for entry in table['entries']:
            if set(entry) != {'item', 'quantity', 'chance'}:
                raise ValueError('Invalid drop entry')
            amount({key: entry[key] for key in ('item', 'quantity')}, 'drop')
            total += integer(entry['chance'], 1, 10000, 'drop chance')
        if total > 10000:
            raise ValueError('Mutually exclusive drop probabilities exceed 100%')
    first_wins=set()
    for row in data['first_wins']:
        if set(row)!={'enemy','item','quantity'}:raise ValueError('Invalid first-win reward')
        enemy=integer(row['enemy'],1,65535,'first-win enemy')
        if enemy not in enemies or enemy in first_wins:raise ValueError('Unknown or duplicate first-win enemy')
        first_wins.add(enemy)
        amount({'item':row['item'],'quantity':row['quantity']},'first-win reward')
    data['labels'] = {name: [register(char, font['glyphs'], 'economy/' + name) for char in text]
                      for name, text in LABELS.items()}
    encode = lambda value: (json.dumps(value, ensure_ascii=False, indent=2) + '\n').encode('utf-8')
    return {'economy.json': encode(data), 'font_glyphs.json': encode(font), 'original_inventory.json':encode(inventory),
            'original_combat.json':encode(combat), 'original_interface.json':encode(interface)}
