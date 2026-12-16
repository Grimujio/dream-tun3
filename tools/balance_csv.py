"""Export the item and enemy balance tables to CSV and write edited tables back.

The JSON files under ``editable_assets`` stay the single editing source. The
export writes a flat spreadsheet view, and the import reads that view back,
validates every number against the ranges the resource compilers accept, and
updates only the numeric fields it owns.
"""
import argparse
import csv
import json
import sys
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
ITEMS_FILE = Path('items/items.json')
ENEMIES_FILE = Path('enemies/enemies.json')
INTERFACE_FILE = Path('documents/json/interface.json')

ITEM_COLUMNS = ('id', 'name', 'type', 'price', 'sellable', 'sell_price',
                 'attack', 'defense', 'magic_defense', 'intelligence', 'speed', 'hit_rate',
                 'critical_rate', 'atb_rate_percent', 'max_hp', 'use_hp', 'use_mp', 'use_max_hp', 'use_max_mp')
ENEMY_COLUMNS = ('id', 'name', 'category', 'element', 'level', 'hp', 'mp',
                 'attack', 'defense', 'magic_defense', 'intelligence', 'speed', 'hit_rate',
                 'critical_rate', 'gold_reward', 'xp_reward', 'hard_hp_percent', 'effect_band')

# The editable numbers of one item: the column, the field in the JSON entry
# and the range the resource compiler accepts.
ITEM_NUMBERS = (
    ('attack', 'attack', 0, 0xFFFF_FFFF),
    ('defense', 'defense', 0, 0xFFFF_FFFF),
    ('magic_defense', 'magic_defense', 0, 0xFFFF_FFFF),
    ('intelligence', 'intelligence', -(1 << 31), (1 << 31) - 1),
    ('speed', 'speed', -(1 << 31), (1 << 31) - 1),
    ('hit_rate', 'hit_rate', 0, 100),
    ('critical_rate', 'critical_rate', 0, 100),
    ('atb_rate_percent', 'atb_rate_percent', 0, 100),
    ('max_hp', 'max_hp', 0, 0xFFFF_FFFF_FFFF_FFFF),
)
# The consumable amounts live inside the use object of the entry.
ITEM_USE_NUMBERS = (
    ('use_hp', 'hp', 0, 0xFFFF_FFFF),
    ('use_mp', 'mp', 0, 0xFFFF_FFFF),
    ('use_max_hp', 'max_hp', 0, 0xFFFF_FFFF_FFFF_FFFF),
    ('use_max_mp', 'max_mp', 0, 0xFFFF_FFFF_FFFF_FFFF),
)
ENEMY_NUMBERS = (
    ('level', 'level', 0, 0xFFFF_FFFF),
    ('hp', 'hp', 0, 0xFFFFFFFF),
    ('mp', 'mp', 0, 0xFFFFFFFF),
    ('attack', 'attack', 0, 0xFFFFFFFF),
    ('defense', 'defense', 0, 0xFFFFFFFF),
    ('magic_defense', 'magic_defense', 0, 0xFFFFFFFF),
    ('intelligence', 'intelligence', 0, 0xFFFFFFFF),
    ('speed', 'speed_tier', 0, 0xFFFFFFFF),
    ('hit_rate', 'hit_rate', 0, 100),
    ('critical_rate', 'critical_rate', 0, 100),
    ('gold_reward', 'gold_reward', 0, 0xFFFF_FFFF_FFFF_FFFF),
    ('xp_reward', 'xp_reward', 0, 0xFFFFFFFF),
    ('hard_hp_percent', 'hard_hp_percent', 1, 10000),
    ('effect_band', 'effect_band', 0, 65535),
)
PRICE_RANGE = (0, 0xFFFF_FFFF_FFFF_FFFF)
SELL_PRICE_RANGE = (0, 0xFFFF_FFFF_FFFF_FFFF)


def read_json(path):
    return json.loads(path.read_text(encoding='utf-8'))


def write_json(path, document):
    path.write_text(json.dumps(document, ensure_ascii=False, indent=1) + '\n',
                    encoding='utf-8', newline='\n')


def integer(text, low, high, location):
    try:
        value = int(str(text).strip())
    except (TypeError, ValueError):
        raise ValueError(f'{location}: expected an integer, got {text!r}')
    if not low <= value <= high:
        raise ValueError(f'{location}: expected an integer in {low}..{high}, got {value}')
    return value


def enemy_names(source):
    """The enemy names live in the battle interface text, three cells each."""
    path = source / INTERFACE_FILE
    if not path.is_file():
        return {}
    by_id = read_json(path)['battle']['enemy_names']
    return {int(identity): text.strip() for identity, text in by_id.items()}


def item_row(entry):
    use = entry.get('use') if isinstance(entry.get('use'), dict) else {}
    row = {
        'id': entry['id'],
        'name': entry['name'],
        'type': entry['type'],
        'price': entry['price'],
        'sellable': 'yes' if entry.get('sell_price') is not None else 'no',
        'sell_price': '' if entry.get('sell_price') is None else entry['sell_price'],
    }
    for column, field, _, _ in ITEM_NUMBERS:
        row[column] = entry.get(field, '')
    for column, field, _, _ in ITEM_USE_NUMBERS:
        row[column] = use.get(field, '')
    return row


def enemy_row(entry, names):
    row = {
        'id': entry['id'],
        'name': names.get(entry['id'], ''),
        'category': entry.get('category', ''),
        'element': entry.get('element', ''),
    }
    for column, field, _, _ in ENEMY_NUMBERS:
        row[column] = entry.get(field, '')
    return row


def write_csv(path, columns, rows):
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open('w', encoding='utf-8-sig', newline='') as handle:
        writer = csv.DictWriter(handle, fieldnames=list(columns))
        writer.writeheader()
        for row in rows:
            writer.writerow({column: row.get(column, '') for column in columns})


def read_csv(path, columns):
    if not path.is_file():
        raise ValueError(f'{path}: missing CSV file')
    with path.open('r', encoding='utf-8-sig', newline='') as handle:
        reader = csv.DictReader(handle)
        if reader.fieldnames != list(columns):
            raise ValueError(f'{path}: expected the columns {list(columns)}, got {reader.fieldnames}')
        rows = list(reader)
    if not rows:
        raise ValueError(f'{path}: expected at least one row')
    return rows


def export(source, output):
    items = read_json(source / ITEMS_FILE)['items']
    enemies = read_json(source / ENEMIES_FILE)['enemies']
    names = enemy_names(source)
    write_csv(output / 'items.csv', ITEM_COLUMNS, [item_row(entry) for entry in items])
    write_csv(output / 'enemies.csv', ENEMY_COLUMNS, [enemy_row(entry, names) for entry in enemies])
    print(f'exported {len(items)} items and {len(enemies)} enemies to {output}')


def plan_item_changes(rows, items):
    """Validate every row and return the fields each item entry should carry."""
    by_id = {entry['id']: entry for entry in items}
    seen = set()
    changes = []
    for row in rows:
        identity = integer(row['id'], 1, 65535, 'items.csv/id')
        if identity in seen:
            raise ValueError(f'items.csv/id: duplicate item {identity}')
        seen.add(identity)
        entry = by_id.get(identity)
        if entry is None:
            raise ValueError(f'items.csv/id: unknown item {identity}')
        location = f'items.csv/{identity}'
        updated = {}
        price = integer(row['price'], *PRICE_RANGE, f'{location}/price')
        if price != entry['price']:
            updated['price'] = price
        sellable = str(row['sellable']).strip().lower()
        if sellable not in ('yes', 'no'):
            raise ValueError(f'{location}/sellable: expected yes or no, got {row["sellable"]!r}')
        sell_price = str(row['sell_price']).strip()
        if sellable == 'yes':
            if not sell_price:
                raise ValueError(f'{location}/sell_price: a sellable item needs a sell price')
            value = integer(sell_price, *SELL_PRICE_RANGE, f'{location}/sell_price')
            if value != entry.get('sell_price'):
                updated['sell_price'] = value
        elif sell_price:
            raise ValueError(f'{location}/sell_price: an item that is not sellable has no sell price')
        elif entry.get('sell_price') is not None:
            updated['sell_price'] = None
        for column, field, low, high in ITEM_NUMBERS:
            text = str(row[column]).strip()
            if not text:
                continue
            if field not in entry:
                raise ValueError(f'{location}/{column}: item {identity} has no {field} field')
            value = integer(text, low, high, f'{location}/{column}')
            if value != entry[field]:
                updated[field] = value
        use = entry.get('use')
        for column, field, low, high in ITEM_USE_NUMBERS:
            text = str(row[column]).strip()
            if not text:
                continue
            if not isinstance(use, dict) or field not in use:
                raise ValueError(f'{location}/{column}: item {identity} has no {field} effect')
            value = integer(text, low, high, f'{location}/{column}')
            if value != use[field]:
                updated.setdefault('use', {})[field] = value
        changes.append((entry, updated))
    return changes


def plan_enemy_changes(rows, enemies):
    by_id = {entry['id']: entry for entry in enemies}
    seen = set()
    changes = []
    for row in rows:
        identity = integer(row['id'], 1, 65535, 'enemies.csv/id')
        if identity in seen:
            raise ValueError(f'enemies.csv/id: duplicate enemy {identity}')
        seen.add(identity)
        entry = by_id.get(identity)
        if entry is None:
            raise ValueError(f'enemies.csv/id: unknown enemy {identity}')
        location = f'enemies.csv/{identity}'
        updated = {}
        for column, field, low, high in ENEMY_NUMBERS:
            text = str(row[column]).strip()
            if not text:
                continue
            if field not in entry:
                if field == 'hard_hp_percent' and entry.get('category') == 'boss':
                    updated[field] = integer(text, low, high, f'{location}/{column}')
                    continue
                raise ValueError(f'{location}/{column}: enemy {identity} has no {field} field')
            value = integer(text, low, high, f'{location}/{column}')
            if value != entry[field]:
                updated[field] = value
        changes.append((entry, updated))
    return changes


def apply_changes(changes):
    changed = 0
    for entry, updated in changes:
        for field, value in updated.items():
            if field == 'use':
                entry['use'].update(value)
                continue
            if value is None:
                entry[field] = None
                continue
            entry[field] = value
        changed += len(updated)
    return changed


def import_tables(source, tables):
    items_document = read_json(source / ITEMS_FILE)
    enemies_document = read_json(source / ENEMIES_FILE)
    item_changes = plan_item_changes(read_csv(tables / 'items.csv', ITEM_COLUMNS), items_document['items'])
    enemy_changes = plan_enemy_changes(read_csv(tables / 'enemies.csv', ENEMY_COLUMNS), enemies_document['enemies'])
    changed = apply_changes(item_changes)
    changed += apply_changes(enemy_changes)
    write_json(source / ITEMS_FILE, items_document)
    write_json(source / ENEMIES_FILE, enemies_document)
    print(f'imported {changed} changed numbers from {tables}')
    print('run: python tools/resource_build.py validate')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('command', choices=['export', 'import'])
    parser.add_argument('--source', type=Path, default=ROOT / 'editable_assets',
                        help='the editable asset tree the tables belong to')
    parser.add_argument('--output', type=Path, help='directory the CSV files are written to')
    parser.add_argument('--input', type=Path, help='directory the edited CSV files are read from')
    args = parser.parse_args()
    source = args.source.resolve()
    try:
        if args.command == 'export':
            if not args.output:
                parser.error('export needs --output')
            export(source, args.output.resolve())
        else:
            if not args.input:
                parser.error('import needs --input')
            import_tables(source, args.input.resolve())
    except (OSError, ValueError, KeyError) as error:
        print(f'balance_csv: {error}', file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
