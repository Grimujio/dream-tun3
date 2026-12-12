"""The balance table export must round trip without touching the authored JSON."""
import csv
import json
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
TOOL = ROOT/'tools'/'balance_csv.py'
sys.path.insert(0, str(ROOT/'tools'))
import balance_csv  # noqa: E402


class BalanceCsvToolTests(unittest.TestCase):
    def setUp(self):
        self.folder = tempfile.TemporaryDirectory()
        self.addCleanup(self.folder.cleanup)
        self.root = Path(self.folder.name)
        self.source = self.root/'editable_assets'
        for name in ('items/items.json', 'enemies/enemies.json',
                     'documents/json/interface.json'):
            target = self.source/name
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(ROOT/'editable_assets'/name, target)
        self.tables = self.root/'tables'
        self.items_path = self.source/'items/items.json'
        self.enemies_path = self.source/'enemies/enemies.json'

    def run_tool(self, *arguments):
        return subprocess.run([sys.executable, str(TOOL), *arguments],
                              capture_output=True, text=True)

    def export(self):
        balance_csv.export(self.source, self.tables)

    def read_rows(self, name):
        with (self.tables/name).open('r', encoding='utf-8-sig', newline='') as handle:
            return list(csv.DictReader(handle))

    def write_rows(self, name, rows):
        columns = list(rows[0])
        with (self.tables/name).open('w', encoding='utf-8-sig', newline='') as handle:
            writer = csv.DictWriter(handle, fieldnames=columns)
            writer.writeheader()
            writer.writerows(rows)

    def test_export_writes_excel_readable_tables(self):
        self.export()
        for name in ('items.csv', 'enemies.csv'):
            self.assertTrue((self.tables/name).is_file())
            self.assertTrue((self.tables/name).read_bytes().startswith(b'\xef\xbb\xbf'))
        items = self.read_rows('items.csv')
        enemies = self.read_rows('enemies.csv')
        self.assertEqual(len(json.loads(self.items_path.read_text(encoding='utf-8'))['items']), len(items))
        self.assertEqual(len(json.loads(self.enemies_path.read_text(encoding='utf-8'))['enemies']), len(enemies))
        self.assertEqual(items[0]['id'], '1')
        self.assertEqual(items[0]['name'], '铜仙丹')
        self.assertEqual(items[0]['use_hp'], '50')
        self.assertTrue(enemies[0]['name'])

    def test_round_trip_without_changes_is_byte_identical(self):
        before_items = self.items_path.read_bytes()
        before_enemies = self.enemies_path.read_bytes()
        self.export()
        balance_csv.import_tables(self.source, self.tables)
        self.assertEqual(before_items, self.items_path.read_bytes())
        self.assertEqual(before_enemies, self.enemies_path.read_bytes())

    def test_changed_numbers_update_only_their_own_fields(self):
        before_items = json.loads(self.items_path.read_text(encoding='utf-8'))
        before_enemies = json.loads(self.enemies_path.read_text(encoding='utf-8'))
        self.export()
        items = self.read_rows('items.csv')
        enemies = self.read_rows('enemies.csv')
        items[0]['price'] = '1234'
        enemies[0]['hp'] = '4321'
        self.write_rows('items.csv', items)
        self.write_rows('enemies.csv', enemies)
        balance_csv.import_tables(self.source, self.tables)
        after_items = json.loads(self.items_path.read_text(encoding='utf-8'))
        after_enemies = json.loads(self.enemies_path.read_text(encoding='utf-8'))
        self.assertEqual(1234, after_items['items'][0]['price'])
        self.assertEqual(4321, after_enemies['enemies'][0]['hp'])
        expected_item = dict(before_items['items'][0])
        expected_item['price'] = 1234
        self.assertEqual(expected_item, after_items['items'][0])
        expected_enemy = dict(before_enemies['enemies'][0])
        expected_enemy['hp'] = 4321
        self.assertEqual(expected_enemy, after_enemies['enemies'][0])
        self.assertEqual(before_items['items'][1:], after_items['items'][1:])
        self.assertEqual(before_enemies['enemies'][1:], after_enemies['enemies'][1:])
        self.assertEqual([row['id'] for row in before_items['items']],
                         [row['id'] for row in after_items['items']])

    def test_hard_hp_percent_round_trips_for_authored_bosses(self):
        self.export()
        enemies = self.read_rows('enemies.csv')
        self.assertEqual(enemies[76]['hard_hp_percent'], '200')
        self.assertEqual(enemies[138]['hard_hp_percent'], '')
        enemies[138]['hard_hp_percent'] = '150'
        self.write_rows('enemies.csv', enemies)
        balance_csv.import_tables(self.source, self.tables)
        after = json.loads(self.enemies_path.read_text(encoding='utf-8'))['enemies']
        self.assertEqual(after[138]['hard_hp_percent'], 150)

    def test_enemy_gold_reward_preserves_unsigned_64_bit_boundary(self):
        self.export()
        enemies = self.read_rows('enemies.csv')
        gold = (1 << 64) - 1
        enemies[0]['gold_reward'] = str(gold)
        self.write_rows('enemies.csv', enemies)
        balance_csv.import_tables(self.source, self.tables)
        updated = self.enemies_path.read_bytes()
        self.assertEqual(json.loads(updated)['enemies'][0]['gold_reward'], gold)
        enemies[0]['gold_reward'] = str(gold + 1)
        self.write_rows('enemies.csv', enemies)
        with self.assertRaises(ValueError):
            balance_csv.import_tables(self.source, self.tables)
        self.assertEqual(self.enemies_path.read_bytes(), updated)

    def test_equipment_and_use_columns_preserve_wide_values(self):
        self.export()
        items = self.read_rows('items.csv')
        medicine = next(row for row in items if row['use_hp'])
        armor = next(row for row in items if row['max_hp'])
        tonic = next(row for row in items if row['use_max_hp'])
        medicine['use_hp'] = '65536'
        armor.update(attack=str((1 << 32) - 1), intelligence=str(-(1 << 31)), max_hp=str(1 << 40))
        tonic['use_max_hp'] = str((1 << 64) - 1)
        self.write_rows('items.csv', items)
        balance_csv.import_tables(self.source, self.tables)
        edited = {str(row['id']): row for row in json.loads(self.items_path.read_text(encoding='utf-8'))['items']}
        self.assertEqual(edited[medicine['id']]['use']['hp'], 65536)
        self.assertEqual(edited[armor['id']]['attack'], (1 << 32) - 1)
        self.assertEqual(edited[armor['id']]['intelligence'], -(1 << 31))
        self.assertEqual(edited[armor['id']]['max_hp'], 1 << 40)
        self.assertEqual(edited[tonic['id']]['use']['max_hp'], (1 << 64) - 1)

    def test_unknown_id_is_rejected_and_leaves_the_source_untouched(self):
        before = self.items_path.read_bytes()
        self.export()
        items = self.read_rows('items.csv')
        items[0]['id'] = '9999'
        self.write_rows('items.csv', items)
        result = self.run_tool('import', '--source', str(self.source), '--input', str(self.tables))
        self.assertEqual(1, result.returncode, result.stdout)
        self.assertIn('unknown item', result.stderr)
        self.assertEqual(before, self.items_path.read_bytes())

    def test_illegal_numbers_are_rejected(self):
        before = self.enemies_path.read_bytes()
        self.export()
        for column, value in (('hp', '4294967296'), ('level', '100'), ('attack', 'not a number')):
            enemies = self.read_rows('enemies.csv')
            enemies[0][column] = value
            self.write_rows('enemies.csv', enemies)
            result = self.run_tool('import', '--source', str(self.source), '--input', str(self.tables))
            self.assertEqual(1, result.returncode, result.stdout)
            self.assertIn('enemies.csv/1', result.stderr)
            self.assertEqual(before, self.enemies_path.read_bytes())

    def test_a_field_the_item_does_not_own_is_rejected(self):
        before = self.items_path.read_bytes()
        self.export()
        items = self.read_rows('items.csv')
        items[0]['attack'] = '5'
        self.write_rows('items.csv', items)
        result = self.run_tool('import', '--source', str(self.source), '--input', str(self.tables))
        self.assertEqual(1, result.returncode, result.stdout)
        self.assertIn('no attack field', result.stderr)
        self.assertEqual(before, self.items_path.read_bytes())

    def test_the_command_line_exports_and_imports(self):
        export = self.run_tool('export', '--source', str(self.source), '--output', str(self.tables))
        self.assertEqual(0, export.returncode, export.stderr)
        self.assertIn('exported', export.stdout)
        imported = self.run_tool('import', '--source', str(self.source), '--input', str(self.tables))
        self.assertEqual(0, imported.returncode, imported.stderr)
        self.assertIn('resource_build.py validate', imported.stdout)


if __name__ == '__main__':
    unittest.main()
