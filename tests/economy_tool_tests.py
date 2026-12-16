"""Economy and unified items/shops resource contracts; recipes here are explicitly isolated fixtures."""
import copy
import csv
import hashlib
import json
import re
import shutil
import sys
import tempfile
import unittest
import zipfile
import xml.etree.ElementTree as ET
from decimal import Decimal
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BASE = Path(sys.argv.pop(1)) if len(sys.argv) > 1 else ROOT / 'build/local/resources'
MATERIALS = ROOT / 'tests/fixtures/economy'
sys.path.insert(0, str(ROOT / 'tools'))
from economy_compiler import compile_economy
from resource_build import encode_json
from resource_codecs import document_declarations


class EconomyCompilerTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        from combat_compiler import compile_combat_tables
        source = ROOT / 'editable_assets'
        documents = dict(document_declarations(source / 'documents'))
        compile_combat_tables(source, documents)
        cls.documents = documents
        cls.files = {name: encode_json(documents[name]) for name in
                     ('inventory.json', 'enemies.json', 'interface.json', 'font_glyphs.json', 'skills.json')}
        cls.valid = {
            'schema': 2,
            'recipes': [
                {'id': 'isolated-test-shield', 'product': {'item': 178, 'quantity': 1},
                 'materials': [{'item': 177, 'quantity': 1}, {'item': 179, 'quantity': 1}], 'gold': 40}],
            'forge_failure': {'item': 12, 'quantity': 2},
        }

    def compile(self, data, items_override=None, shops_override=None, treasures_override=None):
        work = ROOT / 'build/tmp'
        work.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(prefix='economy-compiler-', dir=work) as folder:
            source = Path(folder)
            (source / 'economy').mkdir()
            (source / 'items').mkdir()
            (source / 'characters').mkdir()
            shutil.copy2(ROOT / 'editable_assets/characters/packages.json', source / 'characters/packages.json')
            if items_override is None:
                shutil.copy2(ROOT / 'editable_assets/items/items.json', source / 'items/items.json')
            else:
                (source / 'items/items.json').write_text(json.dumps(items_override, ensure_ascii=False), encoding='utf-8')
            if shops_override is None:
                shutil.copy2(ROOT / 'editable_assets/items/shops.json', source / 'items/shops.json')
            else:
                (source / 'items/shops.json').write_text(json.dumps(shops_override, ensure_ascii=False), encoding='utf-8')
            (source / 'economy/economy.json').write_text(json.dumps(data), encoding='utf-8')
            files = self.files.copy()
            if treasures_override is not None:
                inventory = json.loads(files['inventory.json'])
                inventory['treasures']['objects'] = treasures_override
                files['inventory.json'] = encode_json(inventory)
            return compile_economy(source, files)

    def test_treasure_identity_independent_of_position_and_order(self):
        original = self.documents['inventory.json']['treasures']['objects']
        changed = copy.deepcopy(original[::-1])
        changed.pop(25)
        changed[0]['map'], changed[0]['cell'] = 0, 65535
        for i in range(50):
            changed.append(dict(changed[0], id=f'added-{i}', cell=65000+i))
        encoded = self.compile(self.valid, treasures_override=changed)
        self.assertEqual(json.loads(encoded['inventory.json'])['treasures']['objects'], changed)
        with self.assertRaisesRegex(ValueError, 'duplicate treasure identity'):
            self.compile(self.valid, treasures_override=changed+[dict(changed[0], cell=64800)])
        with self.assertRaisesRegex(ValueError, 'duplicate treasure position'):
            self.compile(self.valid, treasures_override=changed+[dict(changed[0], id='duplicate-position')])

    def test_recipe_and_complete_font(self):
        result = self.compile(self.valid)
        data = json.loads(result['economy.json'])
        inventory = json.loads(result['inventory.json'])
        items_doc = json.loads(result['items.json'])
        shops_doc = json.loads(result['shops.json'])
        by_id = {row['id']: row for row in items_doc['items']}
        self.assertEqual(inventory['schema'], 6)
        self.assertEqual(items_doc['schema'], 1)
        self.assertEqual(shops_doc['schema'], 1)
        self.assertNotIn('resource_item_ids', inventory)
        self.assertIn(178, by_id)
        self.assertEqual(by_id[1]['use'], {'kind': 'restore', 'hp': 50, 'all_targets': False, 'battle': True})
        self.assertEqual(by_id[9]['use'], {'kind': 'restore', 'hp': 100, 'mp': 100, 'all_targets': False, 'battle': True})
        self.assertEqual(by_id[12]['use'], {'kind': 'skill', 'skill': 12})
        self.assertEqual(data['recipes'], self.valid['recipes'])
        font = json.loads(result['font_glyphs.json'])['glyphs']
        for glyphs in data['labels'].values():
            self.assertTrue(all(str(glyph) in font for glyph in glyphs))
        for row in items_doc['items']:
            self.assertEqual(len(row['name_glyphs']), 4)
            self.assertTrue(all(str(glyph) in font for glyph in row['name_glyphs']))
            self.assertTrue(all(str(glyph) in font for glyph in row['description_glyphs']))

    def test_recipe_material_pair_contract(self):
        for items in ((177, 177), (177, 179), (179, 177)):
            with self.subTest(items=items):
                declaration = copy.deepcopy(self.valid)
                row = declaration['recipes'][0]
                row['materials'] = [{'item': item, 'quantity': 1} for item in items]
                encoded = json.loads(self.compile(declaration)['economy.json'])
                self.assertEqual(encoded['recipes'], declaration['recipes'])
        for materials, message in (
            ([{'item': item, 'quantity': 1} for item in (177, 179, 181)], 'materials: expected exactly two'),
            ([{'item': 177, 'quantity': 2}, {'item': 179, 'quantity': 1}], 'materials/0/quantity'),
        ):
            with self.subTest(materials=materials), self.assertRaisesRegex(ValueError, message):
                declaration = copy.deepcopy(self.valid)
                declaration['recipes'][0]['materials'] = materials
                self.compile(declaration)
        declaration = copy.deepcopy(self.valid)
        row = declaration['recipes'][0]
        declaration['recipes'].append({
            **row, 'id': 'same-pair-other-output', 'materials': row['materials'][::-1],
            'product': {'item': 180, 'quantity': 1},
        })
        with self.assertRaisesRegex(ValueError, 'same-pair-other-output/materials: duplicate unordered.*isolated-test-shield'):
            self.compile(declaration)

    def test_key_reward_ids_match_the_label_table(self):
        treasures = copy.deepcopy(self.documents['inventory.json']['treasures']['objects'])
        treasures[0]['reward'] = {'kind': 'key', 'id': 9}
        encoded = json.loads(self.compile(self.valid, treasures_override=treasures)['inventory.json'])
        self.assertEqual(encoded['treasures']['objects'][0]['reward'], {'kind': 'key', 'id': 9})
        for identity in (0, 10, 255):
            treasures[0]['reward']['id'] = identity
            with self.subTest(identity=identity), self.assertRaises(ValueError):
                self.compile(self.valid, treasures_override=treasures)

    def test_weapon_and_nonweapon_rate_constraints(self):
        base_items = json.loads((ROOT / 'editable_assets/items/items.json').read_text(encoding='utf-8'))
        # Weapon with hit_rate == 0 must be rejected.
        bad_weapon = copy.deepcopy(base_items)
        next(row for row in bad_weapon['items'] if row['id'] == 49)['hit_rate'] = 0
        with self.assertRaisesRegex(ValueError, 'weapon hit_rate must be positive'):
            self.compile(self.valid, items_override=bad_weapon)
        # Non-weapon with non-zero hit_rate or critical_rate must be rejected.
        bad_armor = copy.deepcopy(base_items)
        next(row for row in bad_armor['items'] if row['id'] == 177)['hit_rate'] = 90
        with self.assertRaisesRegex(ValueError, 'non-weapon must have hit_rate=0 and critical_rate=0'):
            self.compile(self.valid, items_override=bad_armor)

    def test_full_restore_replaces_the_999_sentinel(self):
        base_items = json.loads((ROOT / 'editable_assets/items/items.json').read_text(encoding='utf-8'))
        by_id = {row['id']: row for row in base_items['items']}
        self.assertEqual(by_id[4]['use'], {'kind': 'restore', 'full_hp': True, 'all_targets': False, 'battle': True})
        self.assertEqual(by_id[8]['use'], {'kind': 'restore', 'full_mp': True, 'all_targets': False, 'battle': True})
        self.assertEqual(by_id[11]['use'], {'kind': 'restore', 'full_hp': True, 'full_mp': True,
                                           'all_targets': False, 'battle': True})
        for amount in (999, 65535, 65536, 0xFFFF_FFFF):
            edited = copy.deepcopy(base_items)
            medicine = next(row for row in edited['items'] if row['id'] == 4)
            medicine['use']['mp'] = amount
            compiled = json.loads(self.compile(self.valid, items_override=edited)['items.json'])
            row = next(row for row in compiled['items'] if row['id'] == 4)
            self.assertEqual(row['use']['mp'], amount)
            self.assertTrue(row['use']['full_hp'])
        broken = copy.deepcopy(base_items)
        next(row for row in broken['items'] if row['id'] == 4)['use']['hp'] = 100
        with self.assertRaisesRegex(ValueError, 'mutually exclusive'):
            self.compile(self.valid, items_override=broken)
        broken = copy.deepcopy(base_items)
        next(row for row in broken['items'] if row['id'] == 4)['use']['full_hp'] = 1
        with self.assertRaisesRegex(ValueError, 'full_hp and full_mp must be booleans'):
            self.compile(self.valid, items_override=broken)
        compiled = {row['id']: row for row in json.loads(self.compile(self.valid)['items.json'])['items']}
        self.assertEqual(compiled[4]['use']['full_hp'], True)
        self.assertEqual(compiled[11]['use']['full_mp'], True)

    def test_treasure_coordinates_do_not_reserve_65280(self):
        treasure = copy.deepcopy(self.documents['inventory.json']['treasures']['objects'])
        taken = {row['cell'] for row in treasure if row['map'] == treasure[0]['map']}
        free_cell = next(cell for cell in range(65536) if cell not in taken)
        added = dict(treasure[0], id='isolated-treasure-high-position', cell=free_cell, x=65280, y=65535)
        treasure.append(added)
        result = self.compile(self.valid, treasures_override=treasure)
        self.assertEqual(json.loads(result['inventory.json'])['treasures']['objects'][-1], added)
        for invalid in (-1, 65536):
            added['x'] = invalid
            with self.subTest(x=invalid), self.assertRaisesRegex(ValueError, r'objects/\d+/x'):
                self.compile(self.valid, treasures_override=treasure)

    def test_independent_health_and_mana_restoration(self):
        from combat_compiler import validate_restore_use

        source = json.loads((ROOT / 'editable_assets/items/items.json').read_text(encoding='utf-8'))
        definition = next(row for row in source['items'] if row['id'] == 11)
        for values in ({'hp': 100, 'mp': 40}, {'hp': 40, 'mp': 100}, {'full_hp': True, 'mp': 40},
                       {'hp': 100, 'full_mp': True}, {'full_hp': True, 'full_mp': True}):
            with self.subTest(values=values):
                use = {'kind': 'restore', 'all_targets': False, 'battle': True, **values}
                definition['use'] = use
                result = self.compile(self.valid, items_override=source)
                compiled = next(row['use'] for row in json.loads(result['items.json'])['items'] if row['id'] == 11)
                self.assertEqual(compiled, use)
                validate_restore_use(compiled, 'fixture/restore')

        for resource in ('hp', 'mp'):
            use = {'kind': 'restore', 'all_targets': False, 'battle': True,
                   resource: 20, f'full_{resource}': True}
            definition['use'] = use
            with self.subTest(resource=resource):
                with self.assertRaisesRegex(ValueError, 'mutually exclusive'):
                    self.compile(self.valid, items_override=source)
                with self.assertRaisesRegex(ValueError, 'mutually exclusive'):
                    validate_restore_use(use, 'fixture/restore')

    def test_cash_uses_full_balance_range(self):
        from event_rewards import encode_reward
        items = json.loads((ROOT / 'editable_assets/items/items.json').read_bytes())
        data = copy.deepcopy(self.valid)
        for amount in (9999999, 10000000, (1 << 64) - 1):
            data['recipes'][0]['gold'] = amount
            items['items'][0].update(price=amount, sell_price=amount)
            result = self.compile(data, items_override=items)
            self.assertEqual(json.loads(result['economy.json'])['recipes'][0]['gold'], amount)
            item = json.loads(result['items.json'])['items'][0]
            self.assertEqual((item['price'], item['sell_price']), (amount, amount))
            self.assertEqual(encode_reward(dict(kind='cash', amount=amount))['amount'], amount)
        with self.assertRaises(ValueError):
            encode_reward(dict(kind='cash', amount=1 << 64))

    def test_rejects_unknown_items_counts_duplicates_and_money(self):
        for field, value in [('gold', -1), ('gold', 1 << 64), ('gold', True)]:
            data = copy.deepcopy(self.valid); data['recipes'][0][field] = value
            with self.assertRaises(ValueError): self.compile(data)
        for item, count in [(0, 1), (65535, 1), (353, 1), (178, 0), (178, 100), (178, True)]:
            data = copy.deepcopy(self.valid); data['recipes'][0]['product'] = {'item': item, 'quantity': count}
            with self.assertRaises(ValueError): self.compile(data)
        data = copy.deepcopy(self.valid); data['recipes'][0]['id'] = 'bad-reference'; data['recipes'][0]['product']['item'] = 4096
        with self.assertRaisesRegex(ValueError, r'economy/economy\.json:bad-reference/product: unknown'): self.compile(data)
        data = copy.deepcopy(self.valid); data['recipes'] *= 2
        with self.assertRaises(ValueError): self.compile(data)

    def test_drop_probabilities_belong_to_enemy_rows(self):
        from combat_compiler import validate_traits, validate_enemies
        documents = {'battle_traits.json': json.loads((ROOT / 'editable_assets/documents/json/battle_traits.json').read_text(encoding='utf-8')),
                     'skills.json': self.documents['skills.json'],
                     'enemies.json': json.loads(json.dumps(self.documents['enemies.json']))}
        items = {row['id'] for row in json.loads((ROOT / 'editable_assets/items/items.json').read_text(encoding='utf-8'))['items']}
        validate_enemies(documents, validate_traits(documents), items)
        for field, value in (('drops', [{'item': 177, 'quantity': 1, 'chance': 0}]),
                             ('drops', [{'item': 177, 'quantity': 1, 'chance': 10001}]),
                             ('drops', [{'item': 177, 'quantity': 1, 'chance': 0.5}]),
                             ('drops', [{'item': 65535, 'quantity': 1, 'chance': 100}])):
            broken = copy.deepcopy(documents)
            broken['enemies.json']['enemies'][0][field] = value
            with self.subTest(value=value), self.assertRaises(ValueError):
                validate_enemies(broken, validate_traits(broken), items)
        broken = copy.deepcopy(documents)
        broken['enemies.json']['enemies'][0]['drops'] = [{'item': 177, 'quantity': 1, 'chance': 6000}] * 2
        with self.assertRaisesRegex(ValueError, 'exceed 100%'):
            validate_enemies(broken, validate_traits(broken), items)
        # Drop tables no longer live in the economy table.
        legacy = copy.deepcopy(self.valid)
        legacy['drops'] = [{'enemy': 1, 'entries': [{'item': 177, 'quantity': 1, 'chance': 10000}]}]
        with self.assertRaisesRegex(ValueError, 'invalid schema'):
            self.compile(legacy)

    def test_reference_source_fingerprints(self):
        manifest = json.loads((MATERIALS / 'sources.json').read_text(encoding='utf-8'))
        self.assertEqual(set(manifest), {'armor-v3.xlsx', 'recipes-v4.csv', 'drops-v2.csv', 'first-wins-v2.csv'})
        for name, source in manifest.items():
            with self.subTest(source=source['source']):
                self.assertEqual(hashlib.sha256((MATERIALS / name).read_bytes()).hexdigest(), source['sha256'])

    def test_production_drops_match_user_csv(self):
        enemies = json.loads((ROOT / 'editable_assets/enemies/enemies.json').read_text(encoding='utf-8'))['enemies']
        actual = {(row['id'], entry['item']): entry['chance'] for row in enemies for entry in row.get('drops', [])}
        with (MATERIALS / 'drops-v2.csv').open(encoding='utf-8-sig') as stream:
            rows = list(csv.DictReader(stream))
        expected = {(int(row['怪物ID']), int(row['原版物品ID'])):
                    int(Decimal(row['概率百分比'].rstrip('%')) * 100) for row in rows}
        self.assertEqual(actual, expected)
        self.assertEqual(len(actual), 212)
        # Only normal enemies drop; first-win rewards belong to bosses.
        self.assertTrue(all(row['category'] == 'normal' for row in enemies if 'drops' in row))
        economy = json.loads((ROOT / 'editable_assets/economy/economy.json').read_text(encoding='utf-8'))
        self.compile(economy)

    def test_first_wins_match_user_csv(self):
        enemies = json.loads((ROOT / 'editable_assets/enemies/enemies.json').read_text(encoding='utf-8'))['enemies']
        actual = [{'enemy': row['id'], 'item': row['first_win']['item'], 'quantity': row['first_win']['quantity']}
                  for row in enemies if 'first_win' in row]
        with (MATERIALS / 'first-wins-v2.csv').open(encoding='gbk') as stream:
            rows = list(csv.reader(stream))[1:]
        expected = [{'enemy': int(row[0]), 'item': int(row[4]), 'quantity': int(row[8])}
                    for row in rows if row[4].strip() and row[8].strip()]
        self.assertEqual(actual, expected)
        self.assertEqual(len(expected), 45)
        self.assertTrue(all(row['category'] == 'boss' for row in enemies if 'first_win' in row))

    def test_all_production_equipment_and_recipes_are_compiled(self):
        source = json.loads((ROOT / 'editable_assets/economy/economy.json').read_text(encoding='utf-8'))
        result = self.compile(source)
        self.assertEqual(len(source['recipes']), 42)
        items_doc = json.loads(result['items.json'])
        custom_items = [row for row in items_doc['items'] if row['id'] >= 369]
        self.assertEqual(len(custom_items), 42)
        for item in custom_items:
            self.assertIsNone(item['sell_price'])
            self.assertEqual(item['price'], 0)
            self.assertEqual(len(item['name_glyphs']), 4)

    def test_taodong_shelves_keep_the_authored_progression(self):
        shops = json.loads((ROOT / 'editable_assets/items/shops.json').read_text(encoding='utf-8'))['shops']
        self.assertEqual(shops['shop_taodong_general'], [1, 12, 15, 16, 17])
        self.assertEqual(shops['shop_taodong_weapons'], [50, 114, 146])
        self.assertEqual(shops['shop_taodong_armory'], [203, 242, 243, 290, 291])
        self.assertEqual(shops['shop_taodong_quartermaster'], [2, 5, 18])

    def test_authored_json_matches_v3_workbook_cells(self):
        namespace = {'x': 'http://schemas.openxmlformats.org/spreadsheetml/2006/main'}
        with zipfile.ZipFile(MATERIALS / 'armor-v3.xlsx') as archive:
            relations = ET.fromstring(archive.read('xl/_rels/workbook.xml.rels'))
            targets = {row.attrib['Id']: row.attrib['Target'] for row in relations}
            shared = []
            if 'xl/sharedStrings.xml' in archive.namelist():
                shared = [''.join(row.itertext()) for row in ET.fromstring(archive.read('xl/sharedStrings.xml'))]
            sheets = {}
            for sheet in ET.fromstring(archive.read('xl/workbook.xml')).find('x:sheets', namespace):
                identity = sheet.attrib['{http://schemas.openxmlformats.org/officeDocument/2006/relationships}id']
                target = targets[identity].lstrip('/')
                if not target.startswith('xl/'): target = 'xl/' + target
                rows = []
                for row in ET.fromstring(archive.read(target)).find('x:sheetData', namespace):
                    values = {}
                    for cell in row:
                        letters = re.match(r'[A-Z]+', cell.attrib['r']).group(); col = 0
                        for letter in letters: col = col * 26 + ord(letter) - 64
                        if cell.attrib.get('t') == 'inlineStr': value = ''.join(cell.find('x:is', namespace).itertext())
                        else:
                            node = cell.find('x:v', namespace); value = node.text if node is not None else None
                            if cell.attrib.get('t') == 's': value = shared[int(value)]
                        values[col - 1] = value
                    rows.append([values.get(i) for i in range(max(values, default=-1) + 1)])
                sheets[sheet.attrib['name']] = rows
        items_source = json.loads((ROOT / 'editable_assets/items/items.json').read_text(encoding='utf-8'))
        economy_source = json.loads((ROOT / 'editable_assets/economy/economy.json').read_text(encoding='utf-8'))
        equipment = {item['id']: item for item in items_source['items']}
        for row in sheets['装备总表'][1:]:
            item = equipment[int(row[0])]
            self.assertEqual(item['name'], row[1])
            attack, defense, intelligence, speed = map(int, row[9:13])
            if item['type'] == 'helmet':
                self.assertEqual([item['attack'], item['defense'], item['intelligence'], item['speed']],
                                 [attack, 0, intelligence, speed])
                self.assertNotIn('max_hp', item)
                self.assertEqual(item['magic_defense'], (defense * 6 + 2) // 5)
            elif item['type'] == 'armor':
                self.assertEqual([item['attack'], item['defense'], item['intelligence'], item['speed']],
                                 [attack, 0, intelligence, speed])
                self.assertNotIn('magic_defense', item)
                self.assertEqual(item['max_hp'], round(((defense * 6 + 2) // 5) * 1.6))
            else:
                self.assertEqual([item['attack'], item['defense'], item['intelligence'], item['speed']],
                                 [attack, defense, intelligence, speed])
            self.assertEqual(item['passive']['id'], row[14])
            self.assertEqual(item['passive']['percent'], 100 if row[16] == '完全免疫' else int(row[16].rstrip('%')))
        with (MATERIALS / 'recipes-v4.csv').open(encoding='utf-8-sig') as stream:
            rows = list(csv.DictReader(stream))
        self.assertEqual(len(rows), 42)
        recipes = {recipe['id']: recipe for recipe in economy_source['recipes']}
        for row in rows:
            recipe = recipes[row['配方ID']]
            self.assertEqual(recipe['product'], {'item': int(row['成品ID']), 'quantity': 1})
            self.assertEqual(recipe['materials'], [{'item': int(row[key + '_ID']), 'quantity': int(row[key + '_数量'])} for key in ('材料A', '材料B')])
            self.assertEqual(recipe['gold'], int(row['本次锻造费']))


if __name__ == '__main__':
    unittest.main()
