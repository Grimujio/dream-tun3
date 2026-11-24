"""Economy resource contracts; recipes here are explicitly isolated fixtures."""
import copy
import csv
import hashlib
import json
import sys
import tempfile
import unittest
import zipfile
import xml.etree.ElementTree as ET
import re
from decimal import Decimal
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BASE = Path(sys.argv.pop(1)) if len(sys.argv) > 1 else ROOT / 'build/local/resources'
MATERIALS = ROOT / 'tests/fixtures/economy'
sys.path.insert(0, str(ROOT / 'tools'))
from economy_compiler import compile_economy
from resource_build import encode_json, source_data


class EconomyCompilerTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        _, documents = source_data(ROOT / 'editable_assets')
        cls.files = {name: encode_json(documents[name]) for name in
                     ('original_inventory.json', 'original_combat.json', 'original_interface.json', 'font_glyphs.json')}
        # Compiler inputs precede economy projection; remove only its generated registry entries in this fixture.
        inventory = json.loads(cls.files['original_inventory.json'])
        generated = {int(identity) for identity in inventory.get('equipment_items', {})}
        inventory['resource_item_ids'] = [identity for identity in inventory.get('resource_item_ids', []) if identity not in generated]
        inventory['equipment_items'] = {}
        inventory.pop('item_definitions', None)
        cls.files['original_inventory.json'] = json.dumps(inventory).encode()
        cls.valid = {'schema': 1, 'items': [], 'recipes': [
            {'id': 'isolated-test-shield', 'product': {'item': 178, 'quantity': 1},
             'materials': [{'item': 177, 'quantity': 1}, {'item': 176, 'quantity': 1}], 'gold': 40}],
            'drops': [{'enemy': 1, 'entries': [{'item': 177, 'quantity': 1, 'chance': 10000}]}],
            'first_wins': []}

    def compile(self, data):
        with tempfile.TemporaryDirectory() as folder:
            source = Path(folder)
            (source / 'economy').mkdir()
            (source / 'economy/economy.json').write_text(json.dumps(data), encoding='utf-8')
            return compile_economy(source, copy.deepcopy(self.files))

    def test_recipe_and_complete_font(self):
        result = self.compile(self.valid)
        data = json.loads(result['economy.json'])
        inventory = json.loads(result['original_inventory.json'])
        self.assertEqual(inventory['schema'],2)
        self.assertNotIn('resource_item_ids',inventory)
        self.assertIn('178',inventory['item_definitions'])
        self.assertEqual(inventory['item_definitions']['1']['use'],{'kind':'restore','hp':50,'all_targets':False})
        self.assertEqual(inventory['item_definitions']['9']['use'],{'kind':'restore','hp':100,'mp':100,'all_targets':False})
        self.assertEqual(inventory['item_definitions']['45']['use'],{'kind':'restore','hp':100,'mp':100,'all_targets':True})
        self.assertNotIn('use',inventory['item_definitions']['12'])
        self.assertEqual(inventory['field_tactic_effects']['4'],{'hp':150,'all_targets':True})
        self.assertEqual(data['recipes'], self.valid['recipes'])
        font = json.loads(result['font_glyphs.json'])['glyphs']
        for glyphs in data['labels'].values():
            self.assertTrue(all(str(glyph) in font for glyph in glyphs))

    def test_base_equipment_rules_are_explicit_and_preserved(self):
        result = self.compile(self.valid)
        generated = json.loads(result['original_inventory.json'])
        legacy = json.loads(self.files['original_inventory.json'])
        self.assertNotIn('category_ranges',generated)
        self.assertNotIn('actor_classes',generated)
        slots=set();count=0
        for key,row in generated['equipment_items'].items():
            identity=int(key)
            if identity>=369:continue
            self.assertEqual(len(row['slots']),6)
            for mask in row['slots']:
                self.assertGreaterEqual(mask,0)
            slots.update(index for index,mask in enumerate(row['slots']) if mask);count+=1
        self.assertEqual(slots,set(range(6)))
        self.assertGreater(count,300)
        categories=legacy['equipment_categories'];actor_classes=legacy['actor_classes'];ranges=legacy['category_ranges']
        def legacy_eligible(profile,field,identity):
            if str(identity) in legacy.get('equipment_items',{}):
                row=legacy['equipment_items'][str(identity)]
                return field==row['slot'] and bool(row['compatibility']&(1<<(profile-1)))
            category=categories[profile-1][field]
            if not category:return False
            bounds=ranges[category-1]
            if not bounds[0]<=identity<=bounds[1]:return False
            return bool(legacy['types'][identity]&(1<<actor_classes[profile-1]))
        for identity in range(1,min(len(legacy['types']),len(legacy['prices']))):
            if identity>=369:continue
            for profile in range(1,len(categories)+1):
                for field in range(6):
                    row=generated['equipment_items'].get(str(identity))
                    actual=bool(row and row['slots'][field]&(1<<(profile-1)))
                    self.assertEqual(actual,legacy_eligible(profile,field,identity),
                                     f'equipment rule changed: item={identity} profile={profile} field={field}')

    def test_rejects_unknown_items_counts_duplicates_and_money(self):
        for field, value in [('gold', -1), ('gold', 10000000), ('gold', True)]:
            data = copy.deepcopy(self.valid);data['recipes'][0][field] = value
            with self.assertRaises(ValueError):self.compile(data)
        for item, count in [(0, 1), (65535, 1), (353, 1), (178, 0), (178, 100), (178, True)]:
            data = copy.deepcopy(self.valid);data['recipes'][0]['product'] = {'item': item, 'quantity': count}
            with self.assertRaises(ValueError):self.compile(data)
        data = copy.deepcopy(self.valid);data['recipes'][0]['id']='bad-reference';data['recipes'][0]['product']['item']=4096
        with self.assertRaisesRegex(ValueError,r'economy/economy\.json:bad-reference/product: unknown'):self.compile(data)
        data = copy.deepcopy(self.valid);data['recipes'] *= 2
        with self.assertRaises(ValueError):self.compile(data)

    def test_drop_probabilities_and_enemy_references(self):
        for enemy, chance in [(999, 10000), (1, 0), (1, 10001), (1, 0.5)]:
            data = copy.deepcopy(self.valid);data['drops'][0]['enemy'] = enemy
            data['drops'][0]['entries'][0]['chance'] = chance
            with self.assertRaises(ValueError):self.compile(data)
        data = copy.deepcopy(self.valid);data['drops'][0]['entries'] *= 2
        with self.assertRaises(ValueError):self.compile(data)

    def test_reference_source_fingerprints(self):
        manifest = json.loads((MATERIALS / 'sources.json').read_text(encoding='utf-8'))
        self.assertEqual(set(manifest), {'armor-v3.xlsx', 'recipes-v4.csv', 'drops-v2.csv', 'first-wins-v2.csv'})
        for name, source in manifest.items():
            with self.subTest(source=source['source']):
                self.assertEqual(hashlib.sha256((MATERIALS / name).read_bytes()).hexdigest(), source['sha256'])

    def test_production_drops_match_user_csv(self):
        source = json.loads((ROOT / 'editable_assets/economy/economy.json').read_text(encoding='utf-8'))
        actual = {(table['enemy'], entry['item']): entry['chance'] for table in source['drops'] for entry in table['entries']}
        with (MATERIALS / 'drops-v2.csv').open(encoding='utf-8-sig') as stream:
            rows = list(csv.DictReader(stream))
        expected = {(int(row['怪物ID']), int(row['原版物品ID'])):
                    int(Decimal(row['概率百分比'].rstrip('%')) * 100) for row in rows}
        self.assertEqual(actual, expected)
        self.assertEqual(len(actual), 212)
        self.compile(source)

    def test_first_wins_match_user_csv(self):
        source = json.loads((ROOT / 'editable_assets/economy/economy.json').read_text(encoding='utf-8'))
        with (MATERIALS / 'first-wins-v2.csv').open(encoding='gbk') as stream:
            rows = list(csv.reader(stream))[1:]
        expected = [{'enemy': int(row[0]), 'item': int(row[4]), 'quantity': int(row[8])}
                    for row in rows if row[4].strip() and row[8].strip()]
        self.assertEqual(source['first_wins'], expected)
        self.assertEqual(len(expected), 42)

    def test_all_production_equipment_and_recipes_are_projected(self):
        source = json.loads((ROOT / 'editable_assets/economy/economy.json').read_text(encoding='utf-8'))
        result = self.compile(source)
        self.assertEqual(len(source['items']),42)
        self.assertEqual(len(source['recipes']),42)
        inventory = json.loads(result['original_inventory.json'])
        combat = json.loads(result['original_combat.json'])
        interface = json.loads(result['original_interface.json'])
        original_interface = json.loads(self.files['original_interface.json'])
        self.assertEqual(interface['shop']['palette'],original_interface['shop']['palette'])
        self.assertEqual(interface['shop']['back_map'],original_interface['shop']['back_map'])
        self.assertEqual(interface['shop']['back_tiles'],original_interface['shop']['back_tiles'])
        for item in source['items']:
            identity = item['id']
            definition = inventory['item_definitions'][str(identity)]
            self.assertFalse(definition['sellable'])
            self.assertTrue(definition['purchasable'])
            self.assertEqual(definition['price'],0)
            self.assertEqual(inventory['equipment_items'][str(identity)]['slots'][item['slot']],item['compatibility'])
            self.assertEqual(combat['equipment'][str(identity)]['passive'],item['effect'])
            for stat,value in item['battle'].items():self.assertEqual(combat['equipment'][str(identity)][stat],value)
            self.assertTrue(interface['item_names'][identity])

    def test_authored_json_matches_v3_workbook_cells(self):
        # Independent read-only OpenXML extraction, not the importer used to prepare the JSON.
        namespace = {'x':'http://schemas.openxmlformats.org/spreadsheetml/2006/main'}
        with zipfile.ZipFile(MATERIALS / 'armor-v3.xlsx') as archive:
            relations = ET.fromstring(archive.read('xl/_rels/workbook.xml.rels'))
            targets = {row.attrib['Id']:row.attrib['Target'] for row in relations}
            shared = []
            if 'xl/sharedStrings.xml' in archive.namelist():
                shared = [''.join(row.itertext()) for row in ET.fromstring(archive.read('xl/sharedStrings.xml'))]
            sheets = {}
            for sheet in ET.fromstring(archive.read('xl/workbook.xml')).find('x:sheets',namespace):
                identity = sheet.attrib['{http://schemas.openxmlformats.org/officeDocument/2006/relationships}id']
                target = targets[identity].lstrip('/')
                if not target.startswith('xl/'):target = 'xl/' + target
                rows = []
                for row in ET.fromstring(archive.read(target)).find('x:sheetData',namespace):
                    values = {}
                    for cell in row:
                        letters = re.match(r'[A-Z]+',cell.attrib['r']).group();col = 0
                        for letter in letters:col = col*26+ord(letter)-64
                        if cell.attrib.get('t')=='inlineStr':value = ''.join(cell.find('x:is',namespace).itertext())
                        else:
                            node = cell.find('x:v',namespace);value = node.text if node is not None else None
                            if cell.attrib.get('t')=='s':value = shared[int(value)]
                        values[col-1] = value
                    rows.append([values.get(i) for i in range(max(values,default=-1)+1)])
                sheets[sheet.attrib['name']] = rows
        source = json.loads((ROOT / 'editable_assets/economy/economy.json').read_text(encoding='utf-8'))
        equipment = {item['id']:item for item in source['items']}
        for row in sheets['装备总表'][1:]:
            item = equipment[int(row[0])]
            self.assertEqual(item['name'],row[1])
            for view,start in [('menu',5),('battle',9)]:
                self.assertEqual(list(item[view].values()),list(map(int,row[start:start+4])))
            self.assertEqual(item['compatibility'],int(row[13]))
            self.assertEqual(item['effect']['id'],row[14])
            self.assertEqual(item['effect']['percent'],100 if row[16]=='完全免疫' else int(row[16].rstrip('%')))
        with (MATERIALS / 'recipes-v4.csv').open(encoding='utf-8-sig') as stream:
            rows = list(csv.DictReader(stream))
        self.assertEqual(len(rows),42)
        recipes = {recipe['id']:recipe for recipe in source['recipes']}
        for row in rows:
            recipe = recipes[row['配方ID']]
            self.assertEqual(recipe['product'],{'item':int(row['成品ID']),'quantity':1})
            self.assertEqual(recipe['materials'],[{'item':int(row[key+'_ID']),'quantity':int(row[key+'_数量'])} for key in ('材料A','材料B')])
            self.assertEqual(recipe['gold'],int(row['本次锻造费']))


if __name__ == '__main__':
    unittest.main()
