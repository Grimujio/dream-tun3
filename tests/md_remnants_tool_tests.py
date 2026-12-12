"""The MD/ROM remnant gate must lock the baseline and reject new remnants."""
import json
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


def story_fixture(root):
    assets = root/'editable_assets'
    for filename in ('story/npc_scenes.json', 'story/npc_dialogues.json', 'story/map_progress.json',
                     'scenes/overworld_locations.json', 'buildings/instances.json'):
        path = assets/filename
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text('{}', encoding='utf-8')
    chapters = assets/'story'/'chapters'
    (chapters/'山道').mkdir(parents=True)
    return assets, chapters


def write_document(filename, document):
    filename.write_text(json.dumps(document, ensure_ascii=False), encoding='utf-8')


def story_findings(root, assets, chapters):
    findings = check_md_remnants.Findings()
    with patch.multiple(check_md_remnants, ROOT=root, CHAPTERS=chapters, STORY=assets/'story',
                        BUILDINGS=assets/'buildings', MAP_ASSETS=()):
        check_md_remnants._collect_story(findings)
        check_md_remnants._collect_map_remnants(findings)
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
            root = Path(folder)
            assets, chapters = story_fixture(root)
            write_document(chapters/'山道'/'伏击.json', {'events': {'伏击': {'steps': [
                {'op': 'condition', 'yes': [self._injected_cast()], 'no': [{'op': 'end'}]},
            ]}}})
            findings = story_findings(root, assets, chapters)
        self.assertEqual(findings.count('cast_3tuple_int_pose'),
                         check_md_remnants.BASELINES['cast_3tuple_int_pose'] + 1)
        self.assertEqual(findings.count('cast_facing_255'),
                         check_md_remnants.BASELINES['cast_facing_255'] + 1)
        _, failures, _ = check_md_remnants.evaluate(findings)
        self.assertEqual({failure['metric'] for failure in failures},
                         {'cast_3tuple_int_pose', 'cast_facing_255'})
        self.assertIn('山道/伏击.json:events.伏击.steps[0].yes[0]', findings.locations('cast_facing_255')[0])

    def test_cln03_story_stubs_and_dead_fields_break_the_ratchet(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            assets, chapters = story_fixture(root)
            write_document(chapters/'山道.json', {'symbols': {}, 'role_layouts': {},
                                                'blocks': {'残桩动作': [{'op': 'invalid'}]}})
            findings = story_findings(root, assets, chapters)
        for metric in ('chapter_invalid_operation', 'chapter_legacy_symbols',
                       'chapter_legacy_role_layouts'):
            self.assertEqual(findings.count(metric),
                             check_md_remnants.BASELINES[metric] + 1, metric)
        self.assertIn('山道.json:blocks.残桩动作[0]', findings.locations('chapter_invalid_operation')[0])

    def test_nested_tiles_reject_the_old_trigger_progress_and_decimal_maps(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            assets, chapters = story_fixture(root)
            event = {'events': {'守门': {
                'steps': [{'op': 'battle', 'victory': [{'op': 'prepare_scene', 'map': 256}],
                           'defeat': [{'op': 'set_progress', 'flag': '已试剑'}]}],
                'tiles': [{'map': '山道/岗楼', 'on': 'interact', 'at': [3, 4]}],
            }}}
            path = chapters/'山道'/'守门.json'
            write_document(path, event)
            findings = story_findings(root, assets, chapters)
            self.assertEqual(findings.count('map_trigger_progress_section'), 0)
            self.assertIn('steps[0].victory[0].map', findings.locations('decimal_map_field')[0])
            event['events']['守门']['tiles'][0]['progress'] = '已试剑'
            write_document(path, event)
            write_document(assets/'story'/'map_triggers.json', {})
            findings = story_findings(root, assets, chapters)
        self.assertEqual(findings.count('map_trigger_progress_section'), 2)
        self.assertIn('守门.json:events.守门.tiles[0] progress', findings.locations('map_trigger_progress_section')[0])
        self.assertIn('map_triggers.json legacy trigger table', findings.locations('map_trigger_progress_section')[1])

    def test_cln03_tooling_migrations_are_zero_baseline(self):
        for line in ('region = map_id // 256', 'REGION = MAP_ID // 256', 'region = map_id >> 8'):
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

    def test_all_render_views_use_decoded_data_after_renames(self):
        for relative in ('src/render/encounter.cpp', 'include/tt/render/battle_view.hpp', 'src/render/world_view.cpp',
                         'src/render/interface_new.cpp'):
            for line in ('Json definitions;', 'const auto rows = resources.jsonDocument("interface.json");'):
                metrics = set(check_md_remnants._source_line_metrics(relative, line))
                self.assertIn('render_runtime_json', metrics, relative)
        outside = set(check_md_remnants._source_line_metrics('src/content/sprite_bank.cpp', 'Json definitions;'))
        self.assertNotIn('render_runtime_json', outside)
        self.assertEqual(check_md_remnants.BASELINES['render_runtime_json'], 0)

    def test_repeated_render_truncation_reports_each_source_line(self):
        line = 'int depth = uint16_t(y + height);'
        found = [('src/render/coordinates.cpp', 42, line), ('src/render/coordinates.cpp', 43, line),
                 ('src/render/renamed.cpp', 43, line)]
        with patch.object(check_md_remnants, '_source_lines', return_value=iter(found)):
            findings = check_md_remnants.Findings()
            check_md_remnants._collect_sources(findings)
        metric = 'render_position_or_time_truncation'
        self.assertEqual(findings.locations(metric),
                         ['src/render/coordinates.cpp:42', 'src/render/coordinates.cpp:43',
                          'src/render/renamed.cpp:43'])
        _, failures, _ = check_md_remnants.evaluate(findings)
        self.assertEqual([row['metric'] for row in failures], [metric])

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

    def test_cln05_window_origin_and_position_masks_are_zero(self):
        for line in ('WINDOW_ORIGIN = 128', 'WINDOW_ORIGIN=128'):
            metrics = set(check_md_remnants._tool_line_metrics(line))
            self.assertIn('tools_window_origin', metrics, line)
        untouched = set(check_md_remnants._tool_line_metrics('origin = 128'))
        self.assertNotIn('tools_window_origin', untouched)
        for relative in ('src/render/impacts.cpp', 'src/render/battle_view.cpp',
                         'include/tt/render/overlays.hpp', 'src/render/world_view.cpp',
                         'src/render/interface_view.cpp'):
            for line in ('depth = (box[3] & 255);', 'x = static_cast<uint8_t>(x + offset);'):
                metrics = set(check_md_remnants._source_line_metrics(relative, line))
                self.assertIn('render_position_or_time_truncation', metrics, relative)
        for line in ('const auto red = (color >> 16) & 255;', 'shade = (rgba >> 24) & 0xffu;',
                     'sprite = images[(animationFrame & 255u) / 2];', '// Old x = x & 255;'):
            metrics = set(check_md_remnants._source_line_metrics('src/render/world_view.cpp', line))
            self.assertNotIn('render_position_or_time_truncation', metrics, line)
        self.assertEqual(check_md_remnants.BASELINES['tools_window_origin'], 0)
        self.assertEqual(check_md_remnants.BASELINES['render_position_or_time_truncation'], 0)

    def test_average_intermediate_is_checked_before_and_after_division(self):
        for line in ('average = (average + target.level) & 255;',
                     'if (((levelSum / count) & 0xffu) > target.level) escape();',
                     'uint8_t levelSum = 0;', 'const auto average = uint8_t(totalLevels / count);',
                     'average = (average + target.level) % 65536u;'):
            metrics = set(check_md_remnants._source_line_metrics('src/rules/retreat.cpp', line))
            self.assertIn('arithmetic_intermediate_truncation', metrics, line)
        for line in ('average += level / count; remainder += level % count;',
                     'const unsigned checksum = sum & 255;', 'const auto remainder = frame % 256;',
                     'uint16_t total = checksum & 65535;'):
            metrics = set(check_md_remnants._source_line_metrics('src/rules/retreat.cpp', line))
            self.assertNotIn('arithmetic_intermediate_truncation', metrics, line)

    def test_region_and_ability_cannot_be_inferred_from_an_identity(self):
        for line in ('return mapId >> 8;', 'const auto region = map.id / 0x100U;'):
            metrics = set(check_md_remnants._source_line_metrics('src/world/session.cpp', line))
            self.assertIn('rom_map_div_256', metrics, line)
        for line in ('return (skill <= 5) && cost <= mp;', 'const auto effectBand = enemy.id / 10;'):
            metrics = set(check_md_remnants._source_line_metrics('src/rules/commands.cpp', line))
            self.assertIn('ability_by_numeric_identity', metrics, line)
        for line in ('return scenes.regionOf(mapId);', 'return skill < skills.size();',
                     'return inventory.fieldTactic(skill) != nullptr;'):
            metrics = set(check_md_remnants._source_line_metrics('src/rules/commands.cpp', line))
            self.assertFalse({'rom_map_div_256', 'ability_by_numeric_identity'} & metrics, line)

    def test_numeric_boundary_must_match_across_checked_layers(self):
        contract = ('duration', ('rules.hpp', r'maxDuration = (\w+);'), ('compiler.py', r'MAX_DURATION = (\w+)'))
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            (root/'rules.hpp').write_text('unsigned maxDuration = UINT16_MAX;', encoding='utf-8')
            (root/'compiler.py').write_text('MAX_DURATION = 65_535', encoding='utf-8')
            findings = check_md_remnants.Findings()
            check_md_remnants._numeric_range(findings, root, contract)
            self.assertEqual(findings.count('cross_layer_numeric_range'), 0)
            (root/'compiler.py').write_text('MAX_DURATION = 255', encoding='utf-8')
            check_md_remnants._numeric_range(findings, root, contract)
            _, failures, _ = check_md_remnants.evaluate(findings)
            self.assertEqual([failure['metric'] for failure in failures], ['cross_layer_numeric_range'])
            self.assertIn('rules.hpp:1 (UINT16_MAX) differs from compiler.py:1 (255)', failures[0]['locations'][0])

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
