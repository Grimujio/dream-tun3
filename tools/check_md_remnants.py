#!/usr/bin/env python3
"""Ratchet gate for the MD/ROM remnants that the ``MD-*`` batch removes.

Every metric counts one concrete remnant of the original ROM encoding that is
still present in the editable assets, the C++ sources or the resource tooling.
``BASELINES`` is the ratchet: a metric may only shrink, a new or larger remnant
fails the run.  Each ``MD-*`` task lowers the metrics it owns down to zero.

Counting rules:
  JSON metrics count offending data items, not files.  A ``cast`` actor with a
  three element integer ``position`` is one remnant.
  C++ metrics count source lines.  A line that mentions several remnants of
  the same kind is one remnant, so removing a line can never leave the ratchet
  stuck behind a stale occurrence count.
"""
from __future__ import annotations

import argparse
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SELF = Path(__file__).resolve()

CHAPTERS = ROOT/'editable_assets/story/chapters'
STORY = ROOT/'editable_assets/story'
BUILDINGS = ROOT/'editable_assets/buildings'
MAP_ASSETS = (
    ROOT/'editable_assets/scenes/overworld_locations.json',
    ROOT/'editable_assets/story/map_progress.json',
    ROOT/'editable_assets/story/map_triggers.json',
    ROOT/'editable_assets/story/npc_scenes.json',
    ROOT/'editable_assets/buildings/instances.json',
    ROOT/'editable_assets/encounters/encounters.json',
    ROOT/'editable_assets/documents/json/field.json',
    ROOT/'editable_assets/documents/json/inventory.json',
    ROOT/'editable_assets/documents/json/decorations.json',
)
SOURCE_ROOTS = ('include/tt', 'src')
SOURCE_SUFFIXES = {'.c', '.cc', '.cpp', '.cxx', '.h', '.hh', '.hpp', '.hxx', '.inl', '.ipp'}

# Every metric is "number of remaining remnants".  The value is the current
# ceiling; a task that removes remnants lowers the ceiling by the same amount.
BASELINES = {
    # editable_assets/story/chapters/*.json
    'cast_3tuple_int_pose': 0,
    'move_3tuple_int_pose': 0,
    'cast_facing_255': 0,
    'set_pose_int': 0,
    'op_select': 0,
    'op_read_facing': 0,
    'op_count_progress': 0,
    'op_fade_settings_banks': 0,
    'op_scene_overlay': 0,
    'op_toggle_scene_object': 0,
    'op_audio_magic_int': 0,
    'chapter_invalid_operation': 0,
    'chapter_legacy_symbols': 0,
    'chapter_legacy_role_layouts': 0,
    # other editable assets
    'npc_facing_255': 0,
    'npc_int_graphic': 0,
    'building_npc_raw_graphic': 0,
    'building_npc_facing_255': 0,
    'chapter_raw_end_event': 0,
    'chapter_numeric_speaker': 0,
    'npc_dialogue_header_byte': 0,
    'tool_rom_dialogue_codes': 0,
    'raw_attribute_rules': 0,
    'raw_scene_passage_bytes': 0,
    'map_trigger_progress_section': 0,
    'building_raw_attribute': 0,
    # editable map references use scenes/maps.json; compiled resources stay numeric.
    'decimal_map_key': 0,
    'decimal_map_field': 0,
    'map_placeholder_name': 0,
    # NAM-02: story identities and authored text use names, not ROM serials.
    'story_event_serial_name': 0,
    'story_progress_serial_flag': 0,
    'story_npc_serial_alias': 0,
    'story_battle_serial_alias': 0,
    'story_reward_serial_alias': 0,
    'building_presentation_serial': 0,
    'items_skills_mixed_width_text': 0,
    # Rendering consumes decoded resources, regardless of view filenames.
    'render_runtime_json': 0,
    # CLN-04: world/UI/scene runtime reads decoded state; Json only survives
    # inside the save and observation codecs listed by RUNTIME_JSON_CODEC_FILES.
    'runtime_world_ui_json': 0,
    # CLN-05: authored coordinates already live in the viewport, and battle
    # rendering no longer truncates coordinates or timers to eight bits.
    'tools_window_origin': 0,
    'render_position_or_time_truncation': 0,
    'arithmetic_intermediate_truncation': 0,
    'ability_by_numeric_identity': 0,
    'cross_layer_numeric_range': 0,
    # include/tt and src
    'mdColorToRgb_or_9bit_color': 0,
    'oam_offset_128': 0,
    'vdp_bitflags': 0,
    'vdp_4bpp_nibble': 0,
    'vram_magic_tiles': 0,
    'rom_facing_255_or_pose_shift': 0,
    'rom_map_div_256': 0,
    'rom_8bit_limits': 0,
    'unicode_0x10000_offset': 0,
    'Original_class_or_type': 0,
    'original_error_strings': 0,
    'dialogue_magic_end_event': 0,
    'rom_lcg_or_sw': 0,
    'rom_sound_hex': 0,
    'bin_asset_load': 0,
    'terrain_byte_comparison': 0,
    'combat_effect_literal_item_id': 0,
    'forge_failure_literal_item': 0,
    'inventory_chest_43x32_bitmap': 0,
    'menu_numeric_selection_sentinel': 0,
    # tools
    'rom_tool_scripts': 0,
    'tools_rom_map_division': 0,
    'tool_one_off_gate_migration': 0,
    # CLN-06: scenes and sprites compile directly from PNG/indexed8 data.
    'tool_packed4bpp': 0,
    'tool_scene_intermediate_bin': 0,
}

# Line based detectors for include/tt and src.
SOURCE_METRICS = {
    # 9-bit MD palette values and the 16-bit palette arrays that carry them.
    'mdColorToRgb_or_9bit_color': r'mdColorToRgb|0xeee\b|array<uint16_t,\s*(?:64|16)>',
    # OAM coordinates keep the ROM +128 origin.
    'oam_offset_128': r'oamOrigin|oamToScreen|screenToOam|0x130\b',
    # VDP attribute words in tile/attribute/cell context. Other 16-bit masks
    # (keyboard state, PSG LFSR and button flags) are unrelated hardware data.
    'vdp_bitflags': (
        r'(?i)\b(?:tile|attr|attribute|cell|map|palette|flip|foreground)\b'
        r'.*(?:0x8000|0x1000|0x800|0x2000|&\s*2047|-\s*512)'
        r'|(?:0x8000|0x1000|0x800|0x2000|&\s*2047|-\s*512)'
        r'.*\b(?:tile|attr|attribute|cell|map|palette|flip|foreground)\b'),
    # 4bpp nibble unpacking: pick the high or low nibble of a packed byte.
    'vdp_4bpp_nibble': r'(?=.*&\s*1\b)(?=.*&\s*15\b)(?=.*>>\s*4\b)',
    # Hard coded VRAM tile indices (frame, battle HUD and number tiles).
    'vram_magic_tiles': (r'\b0x[89][1-9a-f][0-9a-f]{2}\b|(?<!-=)\b0x2[0-9a-f]{2}\b'
                          r'|\b0x700\b'),
    # The ROM facing sentinel and the packed pose byte.
    'rom_facing_255_or_pose_shift': r'direction\s*=\s*255|pose\s*>>\s*2',
    # A region comes from the catalog, including when the old split is written as a shift.
    'rom_map_div_256': r'(?i)\bmap(?:[._]?id)?\s*(?:/\s*(?:256|0x100)|>>\s*8)[uUlL]*\b',
    # 8-bit enemy ids, the 8 KiB terrain workspace and the ROM change codes.
    'rom_8bit_limits': r'\buint8_t\s+enemyId\b|\bworkspaceSize\b|\b0x81\b',
    # Pseudo Unicode glyph ids that are offset by 0x10000.
    'unicode_0x10000_offset': r'0x10000u?\b',
    # Types still named after the reverse engineering phase.
    'Original_class_or_type': r'\b(?:class|struct)\s+Original[A-Za-z0-9_]*',
    # The ROM linear congruential generator and the 16-bit sign helper.
    'rom_lcg_or_sw': r'\bsw\s*\(|0x7fcf\b|0x7fed\b',
    # Versionless binary assets loaded straight from the resource bundle.
    'bin_asset_load': r'\.bin\b',
}

# Scoped line detectors: only lines below one of the listed source roots count.
SCOPED_SOURCE_METRICS = {
    # Dialogue end actions stay strongly typed instead of ROM sentinel codes.
    'dialogue_magic_end_event': (r'endEvent\s*(?:==|!=|=)\s*(?:255|78)\b', ('src/story/',)),
    # Error text still naming the reverse engineering phase.
    'original_error_strings': (r'"Original\s+', ('src/', 'include/tt/')),
    'terrain_byte_comparison': (
        r'0x50\b|<=\s*79\b|==\s*80\b|number\s*!=\s*0',
        ('src/world/session.cpp', 'src/world/building_system.cpp', 'src/world/terrain.cpp',
         'src/world/map_progress.cpp'),
    ),
    # CLN-03: rule paths consume decoded fields instead of ROM identities or
    # sentinels. Keep these checks scoped so unrelated numeric data stays valid.
    'combat_effect_literal_item_id': (
        r'\b(?:347|349|351|352)\b',
        ('src/rules/combat_effects.cpp',),
    ),
    'forge_failure_literal_item': (
        r'forgeFailure\s*=\s*(?:ItemAmount\s*)?\{\s*12\b',
        ('src/inventory/economy.cpp',),
    ),
    'inventory_chest_43x32_bitmap': (
        r'\b43\s*\*\s*32\b|\blegacyCollectedWords\b|\blegacy_flag\b',
        ('src/inventory/inventory.cpp',),
    ),
    'menu_numeric_selection_sentinel': (
        r'\b0xff00u?\b',
        ('src/ui/menu.cpp', 'src/render/interface_menu_view.cpp', 'src/inventory/inventory.cpp'),
    ),
}

SOURCE_PATTERNS = {metric: re.compile(pattern) for metric, pattern in SOURCE_METRICS.items()}
SCOPED_SOURCE_PATTERNS = {
    metric: (re.compile(pattern), scopes)
    for metric, (pattern, scopes) in SCOPED_SOURCE_METRICS.items()
}

# The sound request table still spells every effect as a hex ROM command.
SOUND_TABLE = ROOT/'include/tt/audio/requests.hpp'
SOUND_METRIC = 'rom_sound_hex'
SOUND_PATTERN = r'=\s*0x[0-9a-f]{2}\b'
DECIMAL_KEY_PATTERN = re.compile(r'^[0-9]+$')
MAP_PLACEHOLDER_PATTERN = re.compile(r'地图[0-9]{3}')
ASSETS_ROOT = ROOT/'editable_assets'
ASSET_SERIAL_PATTERNS = {
    'story_event_serial_name': re.compile(r'区域\d+事件\d+'),
    'story_progress_serial_flag': re.compile(r'进度·区域\d+事件\d+'),
    'story_npc_serial_alias': re.compile(r'"NPC\d{2}"'),
    'story_battle_serial_alias': re.compile(r'"battles_\d{3}"'),
    'story_reward_serial_alias': re.compile(r'"rewards_\d{3}"'),
    'building_presentation_serial': re.compile(r'mainline\.presentation\.'),
}
MIXED_WIDTH_PATTERN = re.compile(r'[Ａ-Ｚａ-ｚ０-９]')
RENDER_ROOTS = ('src/render/', 'include/tt/render/')
RENDER_JSON_PATTERN = re.compile(r'\bJson\b|\bnlohmann::(?:ordered_)?json\b|(?:\.|->)json(?:Document)?\s*\(')
PRESENTATION_ROOTS = RENDER_ROOTS + ('src/world/', 'src/ui/', 'src/scene/',
                                     'include/tt/world/', 'include/tt/ui/', 'include/tt/scene/')
RUNTIME_DEFINITION_ROOTS = ('src/battle/', 'src/rules/', 'src/world/', 'src/ui/', 'src/inventory/',
                            'src/content/', 'include/tt/battle/', 'include/tt/rules/', 'include/tt/world/')
NARROWING = (
    r'(?<!&)&=?\s*(?:255|65535|0x(?:ff|ffff))[ul]*\b'
    r'|(?<!%)%=?\s*(?:256|65536|0x(?:100|10000))[ul]*\b'
    r'|\b(?:static_cast<\s*)?(?:std::)?uint(?:8|16)_t\s*(?:>\s*)?[({]'
    r'|\((?:std::)?uint(?:8|16)_t\)'
)
AGGREGATE = r'\b\w*(?:average|avg|sum|total|accum(?:ulator)?)\w*\b'
ARITHMETIC_NARROWING_PATTERN = re.compile(
    rf'(?=.*{AGGREGATE})(?=.*(?:{NARROWING}|\b(?:std::)?uint(?:8|16)_t\s+{AGGREGATE}))'
    r'(?!.*\b\w*(?:checksum|crc|hash)\w*\b)', re.IGNORECASE)
POSITION_ASSIGNMENT = re.compile(
    r'\b(?:[xy]|d[xy]|width|height|depth|elapsed|timer|ticks?|(?:\w*(?:Position|Coord|Offset|Origin|Camera|Target)[XY]?))'
    r'(?:\[\w+\])?\s*(?:=(?!=)|&=|%=)\s*([^;]+)', re.IGNORECASE)
NARROW_VALUE = re.compile(NARROWING, re.IGNORECASE)
SAFE_PRESENTATION_VALUE = re.compile(
    r'\b(?:bounded|positive)\s*\(|^uint(?:8|16)_t\(\s*ticks\s*-\s*1\s*\)$'
    r'|\b(?:color|colour|rgba|rgb|channel|palette)\w*\b', re.IGNORECASE)
ABILITY_ID_PATTERN = re.compile(
    r'\b(?:skill(?:_?id)?|tactic(?:_?id)?|item_?id)\s*(?:<=?|>=?)\s*[1-9][0-9]*[uUlL]*\b'
    r'|\b(?:effect_?band|attack_?band)\s*=.*\b(?:enemy(?:[._]?id)?|definition\.id)\s*/\s*10[uUlL]*\b',
    re.IGNORECASE)
# CLN-04 runtime boundary. Every file below is a serialization or observation
# codec (encode/decode/snapshot/restore or campaign save); any other world, UI
# or scene line mentioning Json reintroduces a runtime JSON dependency.
RUNTIME_JSON_ROOTS = ('src/world/', 'src/ui/', 'src/scene/',
                      'include/tt/world/', 'include/tt/ui/', 'include/tt/scene/')
RUNTIME_JSON_CODEC_FILES = frozenset((
    'include/tt/scene/actors.hpp',
    'include/tt/scene/camera.hpp',
    'include/tt/scene/flash.hpp',
    'include/tt/scene/overlay.hpp',
    'include/tt/scene/reaction.hpp',
    'include/tt/ui/field_interaction.hpp',
    'include/tt/world/building_system.hpp',
    'include/tt/world/credits.hpp',
    'include/tt/world/decorations.hpp',
    'include/tt/world/field.hpp',
    'include/tt/world/narration.hpp',
    'include/tt/world/session.hpp',
    'include/tt/world/wave.hpp',
    'src/scene/actor_codec.cpp',
    'src/scene/camera.cpp',
    'src/scene/overlay.cpp',
    'src/scene/reaction.cpp',
    'src/ui/field_interaction.cpp',
    'src/world/building_system.cpp',
    'src/world/credits.cpp',
    'src/world/decorations.cpp',
    'src/world/field.cpp',
    'src/world/narration.cpp',
    'src/world/npcs.cpp',
    'src/world/observe.cpp',
    'src/world/save.cpp',
    'src/world/save_slots.cpp',
    'src/world/wave.cpp',
))
RUNTIME_JSON_PATTERN = re.compile(r'\bJson\b')

# Tooling that still depends on the original ROM image.
ROM_TOOL_MARKERS = ('\u541e\u98df\u5929\u57303.bin', 'source_rom_sha256', 'original-bin')
ROM_TOOL_METRIC = 'rom_tool_scripts'
DIALOGUE_TOOL_MARKERS = ('end_event', 'speaker_id', 'header_byte')
TOOL_SOURCE_PATTERNS = {
    'tools_rom_map_division': re.compile(
        r'\bmap(?:[._]?id)?\s*(?://\s*(?:256|0x100)|>>\s*8)\b', re.IGNORECASE),
    'tool_one_off_gate_migration': re.compile(r'map-2868|-gate-door'),
    'tools_window_origin': re.compile(r'WINDOW_ORIGIN\s*=\s*128'),
    'tool_packed4bpp': re.compile(r'\bpacked4bpp\b'),
    'tool_scene_intermediate_bin': re.compile(r'\b(?:blocks|layout|attributes)\.bin\b'),
}

NUMERIC_RANGE_CONTRACTS = (
    ('recovery divisor',
     ('include/tt/characters/combat_data.hpp', r'\bmaxRecoveryDivisor\s*=\s*(\w+)\s*;'),
     ('tools/combat_compiler.py', r'^MAX_RECOVERY_DIVISOR\s*=\s*(\w+)')),
    ('enemy effect band',
     ('src/content/combat_catalog.cpp', r'bounded\(row.at\("effect_band"\),\s*(\w+)\)'),
     ('tools/combat_compiler.py', r'^MAX_EFFECT_BAND\s*=\s*(\w+)')),
)

def _is_int(value):
    return isinstance(value, int) and not isinstance(value, bool)


def _is_triple(value):
    return isinstance(value, list) and len(value) == 3 and all(_is_int(item) for item in value)


def _walk(node, path=()):
    """Yield ``(path, object)`` for every object inside a JSON document."""
    if isinstance(node, dict):
        yield path, node
        for key, value in node.items():
            yield from _walk(value, path + (key,))
    elif isinstance(node, list):
        for index, value in enumerate(node):
            yield from _walk(value, path + (index,))


def _format(path):
    text = ''
    for part in path:
        text += f'[{part}]' if isinstance(part, int) else f'.{part}' if text else str(part)
    return text or '<root>'


def _relative(path):
    try:
        return path.relative_to(ROOT).as_posix()
    except ValueError:
        return path.as_posix()


def _source_files():
    for name in SOURCE_ROOTS:
        for path in sorted((ROOT/name).rglob('*')):
            if path.is_file() and path.suffix.lower() in SOURCE_SUFFIXES:
                yield path


def _source_lines():
    for path in _source_files():
        relative = _relative(path)
        text = path.read_text(encoding='utf-8', errors='replace')
        for number, line in enumerate(text.splitlines(), 1):
            yield relative, number, line


class Findings:
    """Remnant locations grouped by metric name."""

    def __init__(self):
        self._items = {}

    def record(self, metric, location):
        self._items.setdefault(metric, []).append(location)

    def locations(self, metric):
        return self._items.get(metric, [])

    def count(self, metric):
        return len(self._items.get(metric, ()))

    def metrics(self):
        return sorted(self._items)


def _collect_story(findings):
    for path in sorted(CHAPTERS.glob('*.json')):
        relative = _relative(path)
        document = json.loads(path.read_text(encoding='utf-8'))
        for event_name, event in document.get('events', {}).items():
            for index, step in enumerate(event.get('steps', [])):
                where = f'{relative}:{event_name}[{index}]'
                operation = step.get('op')
                if operation == 'cast':
                    for actor in step.get('actors', []):
                        label = f'{where} cast {actor.get("actor")}'
                        if _is_triple(actor.get('position')):
                            findings.record('cast_3tuple_int_pose', f'{label} position')
                        if actor.get('facing') == 255:
                            findings.record('cast_facing_255', f'{label} facing')
                elif operation == 'move':
                    for entry in step.get('paths', []):
                        if _is_triple(entry.get('position')):
                            findings.record('move_3tuple_int_pose',
                                            f'{where} move {entry.get("actor")} position')
                elif operation == 'set_pose':
                    if _is_int(step.get('pose')):
                        findings.record('set_pose_int', f'{where} set_pose {step.get("actor")}')
                elif operation == 'fade_settings':
                    if 'banks' in step:
                        findings.record('op_fade_settings_banks', f'{where} fade_settings banks')
                elif operation in ('select', 'read_facing', 'count_progress'):
                    findings.record(f'op_{operation}', f'{where} {operation}')
                elif operation in ('scene_overlay', 'toggle_scene_object'):
                    findings.record(f'op_{operation}', f'{where} {operation}')
                elif operation == 'invalid':
                    findings.record('chapter_invalid_operation', f'{where} invalid')
                if operation in ('music', 'sound'):
                    reference = step.get('track', step.get('sound'))
                    if _is_int(reference):
                        findings.record('op_audio_magic_int', f'{where} {operation} {reference}')

    scenes = json.loads((STORY/'npc_scenes.json').read_text(encoding='utf-8'))
    for path, node in _walk(scenes):
        if node.get('facing') == 255:
            findings.record('npc_facing_255', f'npc_scenes.json:{_format(path)} facing')
        if 'graphic' in node and _is_int(node['graphic']):
            findings.record('npc_int_graphic', f'npc_scenes.json:{_format(path)} graphic')

    instances = json.loads((BUILDINGS/'instances.json').read_text(encoding='utf-8'))
    for path, node in _walk(instances):
        if 'graphic' in node and _is_int(node['graphic']):
            findings.record('building_npc_raw_graphic', f'buildings/instances.json:{_format(path)} graphic')
        if node.get('facing') == 255:
            findings.record('building_npc_facing_255', f'buildings/instances.json:{_format(path)} facing')

    for chapter in sorted(CHAPTERS.glob('*.json')):
        document = json.loads(chapter.read_text(encoding='utf-8'))
        for path, node in _walk(document):
            if 'end_event' in node:
                findings.record('chapter_raw_end_event', f'{_relative(chapter)}:{_format(path)} end_event')
            if 'speaker_id' in node:
                findings.record('chapter_numeric_speaker', f'{_relative(chapter)}:{_format(path)} speaker_id')
            if 'symbols' in node:
                findings.record('chapter_legacy_symbols', f'{_relative(chapter)}:{_format(path)} symbols')
            if 'role_layouts' in node:
                findings.record('chapter_legacy_role_layouts',
                                f'{_relative(chapter)}:{_format(path)} role_layouts')

    npc_dialogues = json.loads((STORY/'npc_dialogues.json').read_text(encoding='utf-8'))
    for path, node in _walk(npc_dialogues):
        if 'header_byte' in node:
            findings.record('npc_dialogue_header_byte', f'npc_dialogues.json:{_format(path)} header_byte')

    progress = json.loads((STORY/'map_progress.json').read_text(encoding='utf-8'))
    if 'flags' in progress:
        findings.record('raw_attribute_rules', 'map_progress.json.flags')
    for path, node in _walk(progress):
        if 'attribute' in node and _is_int(node['attribute']):
            findings.record('raw_attribute_rules', f'map_progress.json:{_format(path)} attribute')

    for scene in sorted((ROOT/'editable_assets/scenes').glob('*/scene.json')):
        document = json.loads(scene.read_text(encoding='utf-8'))
        for path, node in _walk(document):
            if 'attributes' in node:
                findings.record('raw_scene_passage_bytes', f'{_relative(scene)}:{_format(path)} attributes')
            if path and path[-1] == 'passage' and isinstance(node, list):
                for row_index, row in enumerate(node):
                    if isinstance(row, list) and any(_is_int(value) for value in row):
                        findings.record(
                            'raw_scene_passage_bytes',
                            f'{_relative(scene)}:{_format(path + (row_index,))} integer passage',
                        )

    triggers = json.loads((STORY/'map_triggers.json').read_text(encoding='utf-8'))
    if 'progress' in triggers:
        findings.record('map_trigger_progress_section', 'map_triggers.json.progress')

    locations = json.loads((ROOT/'editable_assets/scenes/overworld_locations.json').read_text(encoding='utf-8'))
    for path, node in _walk(locations):
        if 'attribute' in node:
            findings.record('raw_scene_passage_bytes',
                            f'overworld_locations.json:{_format(path)} attribute')
        if 'passage' in node and 'x' in node and _is_int(node['passage']):
            findings.record('raw_scene_passage_bytes',
                            f'overworld_locations.json:{_format(path)} integer passage')

    for path in sorted(BUILDINGS.glob('*.json')):
        relative = _relative(path)
        document = json.loads(path.read_text(encoding='utf-8'))
        for node_path, node in _walk(document):
            for key in ('closed_attribute', 'open_attribute'):
                if key in node and _is_int(node[key]):
                    findings.record('building_raw_attribute',
                                    f'{relative}:{_format(node_path)} {key}')


def _source_line_metrics(relative, line):
    """Yield every source metric one line violates."""
    for metric, regex in SOURCE_PATTERNS.items():
        if regex.search(line):
            yield metric
    for metric, (regex, scopes) in SCOPED_SOURCE_PATTERNS.items():
        if relative.startswith(scopes) and regex.search(line):
            yield metric
    code = line.partition('//')[0]
    if relative.startswith(RENDER_ROOTS) and RENDER_JSON_PATTERN.search(code):
        yield 'render_runtime_json'
    if relative.startswith(PRESENTATION_ROOTS):
        for match in POSITION_ASSIGNMENT.finditer(code):
            expression = match[0] if '&=' in match[0] or '%=' in match[0] else match[1]
            if NARROW_VALUE.search(expression) and not SAFE_PRESENTATION_VALUE.search(expression):
                yield 'render_position_or_time_truncation'
                break
    if relative.startswith(RUNTIME_DEFINITION_ROOTS):
        if any(ARITHMETIC_NARROWING_PATTERN.match(statement) for statement in code.split(';')):
            yield 'arithmetic_intermediate_truncation'
        if ABILITY_ID_PATTERN.search(code):
            yield 'ability_by_numeric_identity'
    if any(relative.startswith(prefix) for prefix in RUNTIME_JSON_ROOTS) and \
            relative not in RUNTIME_JSON_CODEC_FILES and RUNTIME_JSON_PATTERN.search(line):
        yield 'runtime_world_ui_json'


def _collect_sources(findings):
    for relative, number, line in _source_lines():
        for metric in _source_line_metrics(relative, line):
            findings.record(metric, f'{relative}:{number}')

    sound = re.compile(SOUND_PATTERN)
    relative = _relative(SOUND_TABLE)
    for number, line in enumerate(SOUND_TABLE.read_text(encoding='utf-8').splitlines(), 1):
        if sound.search(line):
            findings.record(SOUND_METRIC, f'{relative}:{number}')


def _tool_line_metrics(line):
    """Yield tooling remnants found on one source line."""
    for metric, pattern in TOOL_SOURCE_PATTERNS.items():
        if pattern.search(line):
            yield metric


def _numeric_range(findings, source_root, contract):
    label, *definitions = contract
    limits = []
    locations = []
    for name, pattern in definitions:
        text = (source_root/name).read_text(encoding='utf-8')
        matches = list(re.finditer(pattern, text, flags=re.MULTILINE))
        if len(matches) != 1:
            findings.record('cross_layer_numeric_range', f'{name}: expected one definition for {label}')
            return
        match = matches[0]
        token = match[1]
        line = text.count('\n', 0, match.start()) + 1
        locations.append(f'{name}:{line} ({token})')
        fixed_width = {'UINT8_MAX': 255, 'UINT16_MAX': 65535, 'UINT32_MAX': 4294967295}
        try:
            limits.append(fixed_width[token] if token in fixed_width else int(token.rstrip('uUlL'), 0))
        except ValueError:
            findings.record('cross_layer_numeric_range', f'{locations[-1]}: unsupported range for {label}')
            return
    if len(set(limits)) != 1:
        findings.record('cross_layer_numeric_range', f'{label}: ' + ' differs from '.join(locations))


def _collect_tools(findings):
    for path in sorted((ROOT/'tools').glob('*.py')):
        if path.resolve() == SELF:
            continue
        text = path.read_text(encoding='utf-8', errors='replace')
        relative = _relative(path)
        if any(marker in text for marker in ROM_TOOL_MARKERS):
            findings.record(ROM_TOOL_METRIC, relative)
        if any(marker in text for marker in DIALOGUE_TOOL_MARKERS):
            findings.record('tool_rom_dialogue_codes', relative)
        for number, line in enumerate(text.splitlines(), 1):
            for metric in _tool_line_metrics(line):
                findings.record(metric, f'{relative}:{number}')


def _collect_map_remnant_document(findings, relative, document):
    """Count authored map identities outside the catalog in one asset document."""
    for path, node in _walk(document):
        if not isinstance(node, dict):
            continue
        for key, value in node.items():
            key_path = _format(path + (key,))
            if path and path[-1] in ('maps', 'map_music') and DECIMAL_KEY_PATTERN.fullmatch(key):
                findings.record('decimal_map_key', f'{relative}:{key_path} key {key}')
            if key == 'map' and _is_int(value):
                findings.record('decimal_map_field', f'{relative}:{key_path} {value}')
            if key == 'maps' and isinstance(value, list):
                for index, item in enumerate(value):
                    if _is_int(item):
                        findings.record('decimal_map_field', f'{relative}:{key_path}[{index}] {item}')
            if MAP_PLACEHOLDER_PATTERN.search(key):
                findings.record('map_placeholder_name', f'{relative}:{key_path} key {key}')
            if isinstance(value, str) and MAP_PLACEHOLDER_PATTERN.search(value):
                findings.record('map_placeholder_name', f'{relative}:{key_path} {value}')


def _collect_map_remnants(findings):
    paths = [*sorted(CHAPTERS.glob('*.json')), *MAP_ASSETS]
    for path in paths:
        document = json.loads(path.read_text(encoding='utf-8'))
        _collect_map_remnant_document(findings, _relative(path), document)


def _collect_asset_serials(findings, root=None):
    """Count ROM serials and mixed-width text still authored in the assets."""
    root = ASSETS_ROOT if root is None else root
    for path in sorted(root.rglob('*.json')):
        relative = _relative(path)
        text = path.read_text(encoding='utf-8', errors='replace')
        for metric, pattern in ASSET_SERIAL_PATTERNS.items():
            for match in pattern.finditer(text):
                line = text.count('\n', 0, match.start()) + 1
                findings.record(metric, f'{relative}:{line} {match.group(0)}')
        if path.name in ('items.json', 'skills.json'):
            document = json.loads(text)
            rows = document.get('items', document.get('skills', []))
            for index, row in enumerate(rows):
                description = row.get('description')
                if isinstance(description, str) and MIXED_WIDTH_PATTERN.search(description):
                    findings.record('items_skills_mixed_width_text',
                                    f'{relative}:{index} {description}')


def collect():
    findings = Findings()
    _collect_story(findings)
    _collect_map_remnants(findings)
    _collect_asset_serials(findings)
    _collect_sources(findings)
    _collect_tools(findings)
    for contract in NUMERIC_RANGE_CONTRACTS:
        _numeric_range(findings, ROOT, contract)
    return findings


def evaluate(findings):
    """Return ``(rows, failures, unknown)`` for the collected findings."""
    rows = []
    failures = []
    for metric, baseline in BASELINES.items():
        count = findings.count(metric)
        rows.append({'metric': metric, 'count': count, 'baseline': baseline,
                     'status': 'ok' if count <= baseline else 'over'})
        if count > baseline:
            failures.append({'metric': metric, 'count': count, 'baseline': baseline,
                             'locations': findings.locations(metric)})
    unknown = [metric for metric in findings.metrics() if metric not in BASELINES]
    return rows, failures, unknown


def _report(rows, failures, unknown):
    width = max(len(row['metric']) for row in rows)
    print(f'{"metric".ljust(width)}  count  limit  status')
    for row in rows:
        print(f'{row["metric"].ljust(width)}  {row["count"]:5}  {row["baseline"]:5}  {row["status"]}')
    for metric in unknown:
        print(f'WARNING untracked metric: {metric}')
    for failure in failures:
        print(f'FAIL {failure["metric"]}: {failure["count"]} remnants exceed the limit of '
              f'{failure["baseline"]}')
        for location in failure['locations']:
            print(f'  {location}')
    return not failures and not unknown


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--json', action='store_true', help='Emit the summary as JSON')
    arguments = parser.parse_args()
    findings = collect()
    rows, failures, unknown = evaluate(findings)
    if arguments.json:
        print(json.dumps({'rows': rows, 'failures': failures, 'unknown': unknown},
                         indent=2, ensure_ascii=False))
    else:
        _report(rows, failures, unknown)
    if failures or unknown:
        return 1
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
