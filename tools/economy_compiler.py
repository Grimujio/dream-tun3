"""Validate and compile unified items, shops and crafting recipes."""
import copy
import json
from resource_pack import fingerprint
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

WEAPON_TYPES = {'sword', 'bow', 'blade', 'spear'}
EQUIPMENT_TYPES = WEAPON_TYPES | {'shield', 'helmet', 'armor', 'accessory'}
CONSUMABLE_TYPES = {'medicine', 'tool'}
ITEM_TYPES = CONSUMABLE_TYPES | EQUIPMENT_TYPES

PASSIVE_EFFECTS = {
    'physical', 'fire', 'earth', 'wind', 'thunder', 'ice', 'spell', 'elements', 'all', 'critical', 'reflect',
    'immune_confusion', 'immune_sleep', 'immune_assassination', 'immune_common5', 'immune_sleep_confusion',
    'thunder_half', 'earth_half', 'fire_half', 'ice_half', 'wind_half',
}


def integer(value, low, high, location):
    if type(value) is not int or not low <= value <= high:
        raise ValueError(f'{location}: expected integer in {low}..{high}')
    return value


def validate_use(use, skills, location):
    if not isinstance(use, dict) or 'kind' not in use:
        raise ValueError(f'{location}: expected use object with kind')
    kind = use['kind']
    if kind == 'restore':
        allowed = {'kind', 'hp', 'mp', 'full_hp', 'full_mp', 'all_targets', 'battle'}
        if not set(use).issubset(allowed) or not isinstance(use.get('all_targets'), bool) or not isinstance(use.get('battle'), bool):
            raise ValueError(f'{location}: invalid restore use fields')
        hp = integer(use.get('hp', 0), 0, 65535, f'{location}/hp')
        mp = integer(use.get('mp', 0), 0, 65535, f'{location}/mp')
        full_hp = use.get('full_hp', False)
        full_mp = use.get('full_mp', False)
        if not isinstance(full_hp, bool) or not isinstance(full_mp, bool):
            raise ValueError(f'{location}: full_hp and full_mp must be booleans')
        if hp == 999 or mp == 999:
            raise ValueError(f'{location}: 999 is not a restoration amount, use full_hp or full_mp')
        if (full_hp and hp) or (full_mp and mp):
            raise ValueError(f'{location}: amount and full restore are mutually exclusive for the same resource')
        if not hp and not mp and not full_hp and not full_mp:
            raise ValueError(f'{location}: restore item needs hp or mp')
    elif kind == 'increase_maximum':
        allowed = {'kind', 'max_hp', 'max_mp'}
        if not set(use).issubset(allowed):
            raise ValueError(f'{location}: invalid increase_maximum use fields')
        max_hp = integer(use.get('max_hp', 0), 0, 65535, f'{location}/max_hp')
        max_mp = integer(use.get('max_mp', 0), 0, 65535, f'{location}/max_mp')
        if not max_hp and not max_mp:
            raise ValueError(f'{location}: increase_maximum item needs max_hp or max_mp')
    elif kind in ('skill', 'revive_full'):
        if set(use) != {'kind', 'skill'}:
            raise ValueError(f'{location}: invalid skill use fields')
        skill = integer(use['skill'], 1, 255, f'{location}/skill')
        if skill not in skills:
            raise ValueError(f'{location}/skill: unknown skill {skill}')
    else:
        raise ValueError(f'{location}: unknown use kind {kind!r}')


def compile_items(source, skills_doc, font):
    items_path = source / 'items' / 'items.json'
    raw = json.loads(items_path.read_text(encoding='utf-8'))
    if set(raw) != {'schema', 'items'} or raw.get('schema') != 1 or not isinstance(raw['items'], list) or not raw['items']:
        raise ValueError('items/items.json: expected schema 1 with non-empty items list')

    skills = {row['id']: row for row in skills_doc['skills']}

    by_id = {}
    compiled = []
    for entry in raw['items']:
        if not isinstance(entry, dict):
            raise ValueError('items/items.json: item must be an object')
        identity = integer(entry.get('id'), 1, 65535, 'items/items.json/id')
        location = f'items/items.json/{identity}'
        if identity in by_id:
            raise ValueError(f'{location}: duplicate item ID')
        item_type = entry.get('type')
        if item_type not in ITEM_TYPES:
            raise ValueError(f'{location}/type: unknown item type {item_type!r}')
        name = entry.get('name')
        description = entry.get('description')
        if not isinstance(name, str) or len(name) > 4:
            raise ValueError(f'{location}/name: expected string of at most 4 characters')
        if not isinstance(description, str):
            raise ValueError(f'{location}/description: expected string')
        if any(ch in description for ch in '\r\n\t') or sum(8 if ord(ch) < 128 else 16 for ch in description) > 232:
            raise ValueError(f'{location}/description: exceeds one line (232 pixels)')
        integer(entry.get('price'), 0, 9999999, f'{location}/price')
        sell_price = entry.get('sell_price')
        if sell_price is not None:
            integer(sell_price, 0, 9999999, f'{location}/sell_price')

        row = copy.deepcopy(entry)
        if item_type in CONSUMABLE_TYPES:
            allowed = {'id', 'name', 'description', 'type', 'price', 'sell_price', 'use'}
            extra = set(entry) - allowed
            if extra:
                raise ValueError(f'{location}: unexpected fields on consumable {sorted(extra)}')
            if 'use' in entry:
                validate_use(entry['use'], skills, f'{location}/use')
        else:
            required = {'id', 'name', 'description', 'type', 'price', 'sell_price',
                        'attack', 'defense', 'intelligence', 'speed',
                        'hit_rate', 'critical_rate', 'atb_rate_percent'}
            allowed = required | {'passive'}
            if item_type in {'armor', 'helmet'}:
                allowed.add('max_hp')
            if not required.issubset(entry) or not set(entry).issubset(allowed):
                raise ValueError(f'{location}: invalid equipment fields')
            integer(entry['attack'], 0, 65535, f'{location}/attack')
            integer(entry['defense'], 0, 65535, f'{location}/defense')
            if 'max_hp' in entry:
                integer(entry['max_hp'], 0, 65535, f'{location}/max_hp')
            integer(entry['intelligence'], -128, 127, f'{location}/intelligence')
            integer(entry['speed'], -128, 255, f'{location}/speed')
            hit_rate = integer(entry['hit_rate'], 0, 100, f'{location}/hit_rate')
            critical_rate = integer(entry['critical_rate'], 0, 100, f'{location}/critical_rate')
            if item_type in WEAPON_TYPES:
                if hit_rate == 0:
                    raise ValueError(f'{location}/hit_rate: weapon hit_rate must be positive')
            else:
                if hit_rate != 0 or critical_rate != 0:
                    raise ValueError(f'{location}: non-weapon must have hit_rate=0 and critical_rate=0')
            integer(entry['atb_rate_percent'], 0, 100, f'{location}/atb_rate_percent')
            if 'passive' in entry:
                passive = entry['passive']
                if not isinstance(passive, dict) or set(passive) not in ({'id', 'percent'}, {'id', 'percent', 'inherited_horse'}):
                    raise ValueError(f'{location}/passive: invalid passive object')
                if passive['id'] not in PASSIVE_EFFECTS:
                    raise ValueError(f'{location}/passive/id: unknown passive {passive["id"]!r}')
                integer(passive['percent'], 1, 100, f'{location}/passive/percent')
                if 'inherited_horse' in passive:
                    integer(passive['inherited_horse'], 1, 65535, f'{location}/passive/inherited_horse')

        padded_name = name.ljust(4, '　')
        row['name_glyphs'] = [register(ch, font['glyphs'], f'{location}/name') for ch in padded_name]
        row['description_glyphs'] = [register(ch, font['glyphs'], f'{location}/description') for ch in description]
        by_id[identity] = row
        compiled.append(row)

    inherited_mounts = {}
    for identity, row in by_id.items():
        passive = row.get('passive')
        if passive and 'inherited_horse' in passive:
            horse_id = passive['inherited_horse']
            horse = by_id.get(horse_id)
            if not horse or horse['type'] != 'accessory' or horse.get('passive', {}).get('id') != passive['id']:
                raise ValueError(f'items/items.json/{identity}: cannot inherit effect from horse {horse_id}')
            inherited_mounts[identity] = horse_id

    compiled.sort(key=lambda row: row['id'])
    return {'schema': 1, 'items': compiled}, by_id, inherited_mounts


def compile_shops(source, items_by_id):
    shops_path = source / 'items' / 'shops.json'
    raw = json.loads(shops_path.read_text(encoding='utf-8'))
    if set(raw) != {'schema', 'shops'} or raw.get('schema') != 1 or not isinstance(raw['shops'], dict):
        raise ValueError('items/shops.json: expected schema 1 with shops mapping')
    for shelf_id, rows in raw['shops'].items():
        location = f'items/shops.json/{shelf_id}'
        if not isinstance(shelf_id, str) or not shelf_id:
            raise ValueError(f'{location}: invalid shop shelf ID')
        if not isinstance(rows, list) or any(type(item) is not int for item in rows) or len(rows) != len(set(rows)):
            raise ValueError(f'{location}: duplicate or malformed shop item')
        for item in rows:
            if item not in items_by_id:
                raise ValueError(f'{location}: unknown item {item}')
    return raw


def validate_treasure_slots(source, objects):
    # Save files store bits in inventory order. Pin the published prefix separately
    # so reordering both editable lists cannot silently reassign existing saves.
    path = source / 'economy/treasure_slots.json'
    table = json.loads(path.read_bytes())
    if (not isinstance(table, dict) or set(table) != {'schema', 'slots'}
            or type(table['schema']) is not int or table['schema'] != 1 or not isinstance(table['slots'], list)):
        raise ValueError('treasure_slots.json: invalid schema')
    slots = table['slots']
    published_count = 232
    published_hash = 'e3d10bf4e2e20962818c85c2b391c967d31b39fc0d86948670ef95a7b2ac2cea'
    if fingerprint(slots[:published_count]) != published_hash:
        raise ValueError('treasure_slots.json: published treasure slots changed, save migration required')
    if len(slots) != len(objects):
        raise ValueError('inventory.json: treasure count differs from treasure_slots.json, register additions at the end')
    # Inventory::restore requires the exact word count until the save migration.
    if (len(slots) + 31) // 32 != (published_count + 31) // 32:
        raise ValueError('treasure_slots.json: changing the collection word count requires save migration')
    positions = set()
    for index, (slot, obj) in enumerate(zip(slots, objects)):
        expected = {'slot': index, 'id': obj['id'], 'map': obj['map'], 'cell': obj['cell']}
        if slot != expected or any(type(slot[key]) is not int for key in ('slot', 'map', 'cell')):
            raise ValueError(f'inventory.json: treasure slot {index} does not match treasure_slots.json')
        position = obj['map'], obj['cell']
        if position in positions:
            raise ValueError(f'inventory.json: duplicate treasure position at slot {index}')
        positions.add(position)


def compile_economy(source, files):
    path = source / 'economy' / 'economy.json'
    data = json.loads(path.read_text(encoding='utf-8'))
    if set(data) != {'schema', 'recipes', 'forge_failure'} or type(data['schema']) is not int or data['schema'] != 2:
        raise ValueError('economy/economy.json: invalid schema')
    inventory = json.loads(files['inventory.json'])
    if set(inventory) != {'schema', 'treasures'} or inventory['schema'] != 3 or set(inventory['treasures']) != {'objects'}:
        raise ValueError('inventory.json: expected schema 3 with treasure objects')
    skills_doc = json.loads(files['skills.json'])
    font = json.loads(files['font_glyphs.json'])

    items_doc, items_by_id, inherited_mounts = compile_items(source, skills_doc, font)
    shops_doc = compile_shops(source, items_by_id)

    # A treasure is a map cell with one collection flag and the reward it grants.
    from event_rewards import encode_reward
    learnable = {row['id'] for row in skills_doc['skills'] if row.get('learnable')}
    flags = set()
    for index, treasure in enumerate(inventory['treasures']['objects']):
        at = f'inventory.json/treasures/objects/{index}'
        if not isinstance(treasure, dict) or not {'map', 'cell', 'id', 'reward'} <= set(treasure) <= {'map', 'cell', 'x', 'y', 'id', 'reward'}:
            raise ValueError(f'{at}: expected map, cell, optional x/y, id and reward')
        integer(treasure['map'], 0, 65535, f'{at}/map')
        integer(treasure['cell'], 0, 65535, f'{at}/cell')
        identity = treasure['id']
        if not isinstance(identity, str) or not identity or len(identity) > 100 or identity in flags:
            raise ValueError(f'{at}/id: invalid or duplicate treasure identity')
        flags.add(identity)
        if ('x' in treasure) != ('y' in treasure):
            raise ValueError(f'{at}: a treasure position needs both x and y')
        for axis in ('x', 'y'):
            if axis in treasure and integer(treasure[axis], 0, 65535, f'{at}/{axis}') == 65280:
                raise ValueError(f'{at}/{axis}: 65280 is the absent-position marker; omit x and y instead')
        reward = treasure['reward']
        encoded = encode_reward(reward)
        if encoded['kind'] == 'item' and encoded['id'] not in items_by_id:
            raise ValueError(f'{at}/reward: unknown item')
        if encoded['kind'] == 'tactic' and encoded['id'] not in learnable:
            raise ValueError(f'{at}/reward: unknown or non-learnable tactic')
    validate_treasure_slots(source, inventory['treasures']['objects'])
    inventory['schema'] = 6

    def amount(row, location):
        if set(row) != {'item', 'quantity'}:
            raise ValueError(location + ': expected item and quantity')
        item = integer(row['item'], 1, 65535, location)
        if item not in items_by_id:
            raise ValueError('economy/economy.json:' + location + ': unknown item')
        integer(row['quantity'], 1, 99, location)

    amount(data['forge_failure'], 'forge_failure')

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
            if row['quantity'] != 1:
                raise ValueError(identity + ': V4 material quantity must be one')
        pair = tuple(sorted(row['item'] for row in recipe['materials']))
        if pair in pairs:
            raise ValueError(identity + ': duplicate unordered material pair')
        pairs.add(pair)
        mount = inherited_mounts.get(recipe['product']['item'])
        if mount:
            if mount not in pair:
                raise ValueError(identity + ': inherited horse is absent from the recipe')
            recipe['equipped_material'] = mount
    data['recipes'].sort(key=lambda row: (row['product']['item'], row['id']))

    dependencies = {}
    for recipe in data['recipes']:
        dependencies.setdefault(recipe['product']['item'], set()).update(row['item'] for row in recipe['materials'])
    visited, visiting = set(), set()

    def visit(item):
        if item in visiting:
            raise ValueError('Cyclic crafting recipe dependency')
        if item in visited:
            return
        visiting.add(item)
        for material in dependencies.get(item, ()):
            if material in dependencies:
                visit(material)
        visiting.remove(item)
        visited.add(item)

    for item in dependencies:
        visit(item)

    data['labels'] = {
        name: [register(char, font['glyphs'], 'economy/' + name) for char in text]
        for name, text in LABELS.items()
    }
    encode = lambda value: (json.dumps(value, ensure_ascii=False, indent=2) + '\n').encode('utf-8')
    return {
        'items.json': encode(items_doc),
        'shops.json': encode(shops_doc),
        'economy.json': encode(data),
        'font_glyphs.json': encode(font),
        'inventory.json': encode(inventory),
    }
