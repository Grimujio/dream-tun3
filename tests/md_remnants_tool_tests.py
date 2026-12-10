"""The MD/ROM remnant gate must lock the baseline and reject new remnants."""
import json
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch


ROOT = Path(__file__).resolve().parents[1]
TOOL = ROOT/'tools'/'check_md_remnants.py'
sys.path.insert(0, str(ROOT/'tools'))
import check_md_remnants  # noqa: E402


_REPOSITORY_FINDINGS = None


def repository_findings():
    global _REPOSITORY_FINDINGS
    if _REPOSITORY_FINDINGS is None:
        _REPOSITORY_FINDINGS = check_md_remnants.collect()
    return _REPOSITORY_FINDINGS


def story_findings():
    findings = check_md_remnants.Findings()
    original = Path.glob

    def chapters_only(path, pattern, *args, **kwargs):
        if path.name == 'scenes' and pattern == '*/scene.json':
            return iter(())
        return original(path, pattern, *args, **kwargs)

    with patch.object(Path, 'glob', chapters_only):
        check_md_remnants._collect_story(findings)
    return findings


class MdRemnantsToolTests(unittest.TestCase):
    def test_repository_stays_within_the_baseline(self):
        findings = repository_findings()
        rows, failures, unknown = check_md_remnants.evaluate(findings)
        self.assertEqual(unknown, [])
        self.assertEqual(failures, [])
        self.assertTrue(rows)
        for row in rows:
            self.assertLessEqual(row['count'], row['baseline'], row['metric'])

    def test_command_line_reports_every_metric(self):
        result = subprocess.run([sys.executable, str(TOOL)], capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        for metric in check_md_remnants.BASELINES:
            self.assertIn(metric, result.stdout)

    def test_a_new_remnant_breaks_the_ratchet(self):
        with tempfile.TemporaryDirectory() as folder:
            chapters = Path(folder)/'chapters'
            chapters.mkdir()
            for path in (ROOT/'editable_assets/story/chapters').glob('*.json'):
                shutil.copyfile(path, chapters/path.name)
            target = chapters/'regions-00.json'
            document = json.loads(target.read_text(encoding='utf-8'))
            event = next(iter(document['events'].values()))
            event['steps'].append(self._injected_cast())
            target.write_text(json.dumps(document, ensure_ascii=False, indent=2), encoding='utf-8')
            original = check_md_remnants.CHAPTERS
            check_md_remnants.CHAPTERS = chapters
            try:
                findings = story_findings()
            finally:
                check_md_remnants.CHAPTERS = original
        self.assertEqual(findings.count('cast_3tuple_int_pose'),
                         check_md_remnants.BASELINES['cast_3tuple_int_pose'] + 1)
        self.assertEqual(findings.count('cast_facing_255'),
                         check_md_remnants.BASELINES['cast_facing_255'] + 1)
        _, failures, _ = check_md_remnants.evaluate(findings)
        self.assertEqual({failure['metric'] for failure in failures},
                         {'cast_3tuple_int_pose', 'cast_facing_255'})

    def test_cln03_story_stubs_and_dead_fields_break_the_ratchet(self):
        with tempfile.TemporaryDirectory() as folder:
            chapters = Path(folder)/'chapters'
            chapters.mkdir()
            for path in (ROOT/'editable_assets/story/chapters').glob('*.json'):
                shutil.copyfile(path, chapters/path.name)
            target = chapters/'regions-00.json'
            document = json.loads(target.read_text(encoding='utf-8'))
            event = next(iter(document['events'].values()))
            event['steps'].append({'name': '残桩', 'op': 'invalid'})
            document['symbols'] = {}
            document['role_layouts'] = {}
            target.write_text(json.dumps(document, ensure_ascii=False, indent=2), encoding='utf-8')
            original = check_md_remnants.CHAPTERS
            check_md_remnants.CHAPTERS = chapters
            try:
                findings = story_findings()
            finally:
                check_md_remnants.CHAPTERS = original
        for metric in ('chapter_invalid_operation', 'chapter_legacy_symbols',
                       'chapter_legacy_role_layouts'):
            self.assertEqual(findings.count(metric),
                             check_md_remnants.BASELINES[metric] + 1, metric)

    def test_cln03_tooling_migrations_are_zero_baseline(self):
        for line in ('region = map_id // 256', 'REGION = MAP_ID // 256'):
            metrics = set(check_md_remnants._tool_line_metrics(line))
            self.assertIn('tools_rom_map_division', metrics, line)
        for line in ('if key == "map-2868": pass', 'if name.endswith("-gate-door"): pass'):
            metrics = set(check_md_remnants._tool_line_metrics(line))
            self.assertIn('tool_one_off_gate_migration', metrics, line)
        untouched = set(check_md_remnants._tool_line_metrics('region = explicit_region[map_id]'))
        self.assertFalse(untouched & {'tools_rom_map_division', 'tool_one_off_gate_migration'})

    def test_cln03_runtime_id_and_sentinel_checks_are_scoped(self):
        metrics = set(check_md_remnants._source_line_metrics(
            'src/rules/combat_effects.cpp', 'if(item == 347 || item == 349) return;'))
        self.assertIn('combat_effect_literal_item_id', metrics)
        outside = set(check_md_remnants._source_line_metrics(
            'src/inventory/economy.cpp', 'const unsigned mounted = 347;'))
        self.assertNotIn('combat_effect_literal_item_id', outside)
        metrics = set(check_md_remnants._source_line_metrics(
            'src/inventory/economy.cpp', 'forgeFailure = ItemAmount{12, 2};'))
        self.assertIn('forge_failure_literal_item', metrics)
        metrics = set(check_md_remnants._source_line_metrics(
            'src/inventory/inventory.cpp', 'std::array<uint32_t, 43 * 32> legacy{};'))
        self.assertIn('inventory_chest_43x32_bitmap', metrics)
        metrics = set(check_md_remnants._source_line_metrics(
            'src/ui/menu.cpp', 'unsigned armed = 0xff00u;'))
        self.assertIn('menu_numeric_selection_sentinel', metrics)

    def test_a_tightened_baseline_reports_the_offenders(self):
        findings = repository_findings()
        metric = 'op_select'
        original = check_md_remnants.BASELINES[metric]
        try:
            check_md_remnants.BASELINES[metric] = original - 1
            _, failures, _ = check_md_remnants.evaluate(findings)
        finally:
            check_md_remnants.BASELINES[metric] = original
        self.assertEqual(len(failures), 1)
        self.assertEqual(failures[0]['metric'], metric)
        self.assertEqual(len(failures[0]['locations']), original)

    def test_dialogue_magic_end_event_is_scoped_to_story_sources(self):
        for expression in ('endEvent == 255', 'endEvent != 78', 'endEvent = 255'):
            metrics = set(check_md_remnants._source_line_metrics('src/story/session.cpp', expression))
            self.assertIn('dialogue_magic_end_event', metrics, expression)
        outside = set(check_md_remnants._source_line_metrics('src/render/battle_view.cpp', 'endEvent == 78'))
        self.assertNotIn('dialogue_magic_end_event', outside)

    def test_original_error_strings_detects_literal_in_source_roots(self):
        literal = 'throw std::runtime_error("Original dialogue instruction budget exceeded");'
        for relative in ('src/story/dialogue.cpp', 'include/tt/world/field_effects.hpp'):
            metrics = set(check_md_remnants._source_line_metrics(relative, literal))
            self.assertIn('original_error_strings', metrics, relative)
        outside = set(check_md_remnants._source_line_metrics('tests/story_tests.cpp', literal))
        self.assertNotIn('original_error_strings', outside)
        lowercase = set(check_md_remnants._source_line_metrics(
            'src/story/dialogue.cpp', '// The original layout is documented above.'))
        self.assertNotIn('original_error_strings', lowercase)

    def test_render_battle_json_is_a_zero_baseline(self):
        for relative in ('src/render/battle_view.cpp', 'include/tt/render/battle_view.hpp'):
            metrics = set(check_md_remnants._source_line_metrics(relative, 'Json definitions;'))
            self.assertIn('render_battle_json', metrics, relative)
        outside = set(check_md_remnants._source_line_metrics('src/render/world_view.cpp', 'Json definitions;'))
        self.assertNotIn('render_battle_json', outside)
        self.assertEqual(check_md_remnants.BASELINES['render_battle_json'], 0)

    def test_world_ui_scene_json_is_zero_outside_the_codecs(self):
        for relative in ('src/world/actors.cpp', 'src/world/input.cpp', 'src/ui/shop_model.cpp',
                         'src/scene/motion.cpp', 'include/tt/world/terrain.hpp'):
            metrics = set(check_md_remnants._source_line_metrics(relative, 'const Json& value;'))
            self.assertIn('runtime_world_ui_json', metrics, relative)
        for relative in ('src/world/save.cpp', 'src/world/observe.cpp', 'src/scene/actor_codec.cpp',
                         'include/tt/world/session.hpp'):
            metrics = set(check_md_remnants._source_line_metrics(relative, 'const Json& value;'))
            self.assertNotIn('runtime_world_ui_json', metrics, relative)
        outside = set(check_md_remnants._source_line_metrics('src/render/world_view.cpp', 'const Json& value;'))
        self.assertNotIn('runtime_world_ui_json', outside)
        self.assertEqual(check_md_remnants.BASELINES['runtime_world_ui_json'], 0)

    def test_cln05_window_origin_and_battle_masks_are_zero(self):
        for line in ('WINDOW_ORIGIN = 128', 'WINDOW_ORIGIN=128'):
            metrics = set(check_md_remnants._tool_line_metrics(line))
            self.assertIn('tools_window_origin', metrics, line)
        untouched = set(check_md_remnants._tool_line_metrics('origin = 128'))
        self.assertNotIn('tools_window_origin', untouched)
        for relative in ('src/render/battle_effect_impacts.cpp', 'src/render/battle_view.cpp',
                         'include/tt/render/battle_overlays.hpp'):
            metrics = set(check_md_remnants._source_line_metrics(relative, 'depth = (box[3] & 255);'))
            self.assertIn('battle_render_8bit_mask', metrics, relative)
        outside = set(check_md_remnants._source_line_metrics('src/render/world_view.cpp',
                                                             'depth = (box[3] & 255);'))
        self.assertNotIn('battle_render_8bit_mask', outside)
        self.assertEqual(check_md_remnants.BASELINES['tools_window_origin'], 0)
        self.assertEqual(check_md_remnants.BASELINES['battle_render_8bit_mask'], 0)

    def test_cln06_packed_tiles_and_scene_intermediates_are_zero(self):
        for line in ('codec = "packed4bpp"', 'blocks = read("blocks.bin")', 'layout = read("layout.bin")',
                     'attributes = read("attributes.bin")'):
            metrics = set(check_md_remnants._tool_line_metrics(line))
            self.assertTrue(metrics & {'tool_packed4bpp', 'tool_scene_intermediate_bin'}, line)
        untouched = set(check_md_remnants._tool_line_metrics('codec = "indexed8"'))
        self.assertFalse(untouched & {'tool_packed4bpp', 'tool_scene_intermediate_bin'})
        self.assertEqual(check_md_remnants.BASELINES['tool_packed4bpp'], 0)
        self.assertEqual(check_md_remnants.BASELINES['tool_scene_intermediate_bin'], 0)

    def test_terrain_byte_comparisons_are_scoped_to_the_map_runtime(self):
        for expression in ('attributes[cell] = 0x50;', 'if(value <= 79) return;', 'if(value == 80) return;',
                           'if(target.number != 0) erase();'):
            metrics = set(check_md_remnants._source_line_metrics('src/world/session.cpp', expression))
            self.assertIn('terrain_byte_comparison', metrics, expression)
        outside = set(check_md_remnants._source_line_metrics(
            'src/world/decorations.cpp', 'return { { 224, 248, 0x50 } };'))
        self.assertNotIn('terrain_byte_comparison', outside)

    def test_decimal_map_references_and_placeholders_break_the_ratchet(self):
        document = {
            'maps': {'256': {'region': 1}},
            'world': {'map_music': {'地图256': 1, '5633': 1}},
            'events': {'事件': {'steps': [
                {'op': 'move', 'map': 256},
                {'op': 'move', 'maps': ['楼桑村/主街', 7]},
            ]}},
        }
        findings = check_md_remnants.Findings()
        check_md_remnants._collect_map_remnant_document(findings, '注入.json', document)
        self.assertEqual(findings.count('decimal_map_key'), 2)
        self.assertEqual(findings.count('decimal_map_field'), 2)
        self.assertEqual(findings.count('map_placeholder_name'), 1)
        _, failures, _ = check_md_remnants.evaluate(findings)
        self.assertEqual({failure['metric'] for failure in failures},
                         {'decimal_map_key', 'decimal_map_field', 'map_placeholder_name'})

    def test_story_serials_and_mixed_width_text_break_the_ratchet(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            (root/'story').mkdir()
            (root/'story'/'chapter.json').write_text(json.dumps({
                'events': {'区域00事件001': {'steps': []}},
                'npcs': {'NPC42': 42},
                'battles': {'battles_000': {'kind': 1}},
                'rewards': {'rewards_000': {'kind': 'cash', 'amount': 1}},
                'when': {'flag': '进度·区域00事件001·步骤000'},
                'building': 'mainline.presentation.256.3.3',
            }, ensure_ascii=False), encoding='utf-8')
            (root/'items.json').write_text(json.dumps({
                'items': [{'description': 'HＰ恢复５0'}]}, ensure_ascii=False), encoding='utf-8')
            (root/'skills.json').write_text(json.dumps({
                'skills': [{'description': '恢复我方一人HＰ'}]}, ensure_ascii=False), encoding='utf-8')
            findings = check_md_remnants.Findings()
            check_md_remnants._collect_asset_serials(findings, root)
        self.assertEqual(findings.count('story_event_serial_name'), 2)
        self.assertEqual(findings.count('story_progress_serial_flag'), 1)
        self.assertEqual(findings.count('story_npc_serial_alias'), 1)
        self.assertEqual(findings.count('story_battle_serial_alias'), 1)
        self.assertEqual(findings.count('story_reward_serial_alias'), 1)
        self.assertEqual(findings.count('building_presentation_serial'), 1)
        self.assertEqual(findings.count('items_skills_mixed_width_text'), 2)
        _, failures, _ = check_md_remnants.evaluate(findings)
        self.assertEqual({failure['metric'] for failure in failures},
                         set(check_md_remnants.ASSET_SERIAL_PATTERNS)
                         | {'items_skills_mixed_width_text'})

    @staticmethod
    def _injected_cast():
        actor = {'actor': '注入角色', 'position': [1, 2, 3], 'facing': 255}
        return {'name': '注入步骤', 'op': 'cast', 'actors': [actor]}


if __name__ == '__main__':
    unittest.main()
