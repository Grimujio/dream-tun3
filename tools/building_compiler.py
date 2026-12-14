"""Compile semantic building prototypes, visuals and scene instances into buildings.json."""
import json
import struct
from pathlib import Path

from map_catalog import load as load_map_catalog
from npc_appearances import resolve as resolve_appearance
from story_schema import fields, name, number, terrain_passage, facing_index


PART_KINDS = ('gate', 'door', 'exit')
PART_STATES = ('closed', 'open')
TRIGGER_MODES = ('step', 'bump', 'interact')
TRIGGER_STATES = ('any', 'open', 'closed')
RENDER_MODES = ('scenery_frame', 'overlay', 'none')
OVERLAY_KINDS = ('door', 'exit')


def _read_json(path):
    return json.loads(Path(path).read_text(encoding='utf-8'))


def _scene_keys_for_map(files, map_id):
    prefix = f'{map_id:04X}_'
    keys = []
    for key in sorted(files):
        if key.startswith('assets/scenes/') and key.endswith('/scene'):
            scene_key = key.split('/')[2]
            if scene_key.startswith(prefix):
                keys.append(scene_key)
    return keys


def _scene(files, scene_key):
    return files[f'assets/scenes/{scene_key}/scene']


def _scene_dimensions(files, scene_key):
    scene = _scene(files, scene_key)
    return scene.width, scene.height


def _foreground_rects(value, location):
    if not isinstance(value, list):
        raise ValueError(f'{location}: expected a list of [x0, y0, x1, y1] rectangles')
    rects = []
    for index, row in enumerate(value):
        if not isinstance(row, list) or len(row) != 4 or any(type(part) is not int for part in row):
            raise ValueError(f'{location}[{index}]: expected [x0, y0, x1, y1] pixel integers')
        if any(part % 8 for part in row):
            raise ValueError(f'{location}[{index}]: rectangle must align to 8-pixel tiles')
        if row[0] >= row[2] or row[1] >= row[3]:
            raise ValueError(f'{location}[{index}]: rectangle must have positive area')
        rects.append(row)
    return rects


def _apply_foreground(files, scene_key, rects, origin, location):
    """Raise the shared block's foreground flag for every 8-pixel tile in a rectangle."""
    prefix = f'assets/scenes/{scene_key}/'
    width, height = _scene_dimensions(files, scene_key)
    ox, oy = origin
    masks = {}
    for index, (x0, y0, x1, y1) in enumerate(rects):
        ax0, ay0 = ox * 32 + x0, oy * 32 + y0
        ax1, ay1 = ox * 32 + x1, oy * 32 + y1
        if ax0 < 0 or ay0 < 0 or ax1 > width * 32 or ay1 > height * 32:
            raise ValueError(f'{location}[{index}]: rectangle outside scene {scene_key} ({width*32}x{height*32})')
        for gy in range(ay0 // 32, (ay1 - 1) // 32 + 1):
            for gx in range(ax0 // 32, (ax1 - 1) // 32 + 1):
                mask = 0
                for sy in range(max(ay0, gy * 32) // 8, (min(ay1, gy * 32 + 32) - 1) // 8 + 1):
                    for sx in range(max(ax0, gx * 32) // 8, (min(ax1, gx * 32 + 32) - 1) // 8 + 1):
                        mask |= 1 << ((sy - gy * 4) * 4 + (sx - gx * 4))
                if mask:
                    masks[(gx, gy)] = masks.get((gx, gy), 0) | mask

    if not masks:
        return
    if prefix + 'scene' not in files:
        raise ValueError(f'{location}: scene {scene_key} lacks a block table for a foreground mask')
    scene = _scene(files, scene_key)
    layout = scene.layout
    blocks = scene.blocks
    # Clone the touched blocks instead of mutating shared ones, so distant cells that reuse
    # the same tile block keep their own foreground state.
    block_map = {}
    for index in range(len(blocks) // 16):
        block_map.setdefault(tuple(blocks[index * 16:(index + 1) * 16]), index)
    for (gx, gy), mask in masks.items():
        cell = gy * width + gx
        source = layout[cell]
        if (source + 1) * 16 > len(blocks):
            raise ValueError(f'{location}: block reference out of range at ({gx},{gy})')
        chunk = list(blocks[source * 16:(source + 1) * 16])
        for part in range(16):
            if mask >> part & 1:
                tile, bank, flip_x, flip_y, _foreground = chunk[part]
                chunk[part] = (tile, bank, flip_x, flip_y, True)
        key = tuple(chunk)
        if key in block_map:
            target = block_map[key]
        else:
            target = len(blocks) // 16
            blocks.extend(chunk)
            block_map[key] = target
        layout[cell] = target


def _apply_tile_patch(files, target_key, patch, origin, location):
    template_key = patch.get('template_scene')
    if not isinstance(template_key, str) or f'assets/scenes/{template_key}/scene' not in files:
        raise ValueError(f'{location}: unknown template_scene {template_key!r}')
    tw, th = _scene_dimensions(files, target_key)
    sw, sh = _scene_dimensions(files, template_key)
    if (tw, th) != (sw, sh):
        raise ValueError(f'{location}: template_scene {template_key} size {sw}x{sh} != target {tw}x{th}')
    ox, oy = origin
    for row in patch['cells']:
        if not isinstance(row, list) or len(row) != 2:
            raise ValueError(f'{location}/cells: expected [dx, dy]')
        gx, gy = ox + row[0], oy + row[1]
        if not (0 <= gx < tw and 0 <= gy < th):
            raise ValueError(f'{location}: tile patch cell ({gx},{gy}) outside {tw}x{th}')
    if f'assets/scenes/{target_key}/scene' not in files:
        return

    target = _scene(files, target_key)
    template = _scene(files, template_key)
    t_layout = target.layout
    s_layout = template.layout
    t_blocks = target.blocks
    s_blocks = template.blocks
    if len(t_blocks) % 16 != 0 or len(s_blocks) % 16 != 0:
        raise ValueError(f'{location}: invalid block table length')

    # Reuse identical sixteen-cell blocks or append missing blocks from template_scene.
    block_map = {}
    t_count = len(t_blocks) // 16
    for idx in range(t_count):
        chunk = tuple(t_blocks[idx * 16:(idx + 1) * 16])
        block_map.setdefault(chunk, idx)

    for row in patch['cells']:
        gx, gy = ox + row[0], oy + row[1]
        cell = gy * tw + gx
        src_block_idx = s_layout[cell]
        if src_block_idx * 16 >= len(s_blocks):
            raise ValueError(f'{location}: source block index {src_block_idx} out of range')
        chunk = tuple(s_blocks[src_block_idx * 16:(src_block_idx + 1) * 16])
        if chunk in block_map:
            dst_idx = block_map[chunk]
        else:
            dst_idx = len(t_blocks) // 16
            t_blocks.extend(chunk)
            block_map[chunk] = dst_idx
        t_layout[cell] = dst_idx


def load_building_sources(source):
    root = Path(source) / 'buildings'
    if not root.is_dir():
        return None
    prototypes_doc = _read_json(root / 'prototypes.json')
    visuals_doc = _read_json(root / 'visuals.json')
    instances_doc = _read_json(root / 'instances.json')
    fields(prototypes_doc, ('schema', 'prototypes'))
    fields(visuals_doc, ('schema', 'visuals'))
    fields(instances_doc, ('schema', 'instances'))
    if prototypes_doc['schema'] != 1 or visuals_doc['schema'] != 1 or instances_doc['schema'] != 1:
        raise ValueError('Unsupported buildings schema version')
    return prototypes_doc['prototypes'], visuals_doc['visuals'], instances_doc['instances']


def compile_buildings_static(source, files, npc_scenes):
    """Validate building definitions, synthesize tiles/collisions, and inject building NPCs."""
    loaded = load_building_sources(source)
    if loaded is None:
        return None
    catalog = load_map_catalog(source)
    prototypes_src, visuals_src, instances_src = loaded
    if not isinstance(prototypes_src, dict) or not isinstance(visuals_src, dict) or not isinstance(instances_src, list):
        raise ValueError('buildings: invalid top-level containers')

    # Validate prototypes and visuals (logic and presentation separated).
    compiled_prototypes = {}
    proto_ids = {}
    for idx, proto_id in enumerate(sorted(prototypes_src), start=1):
        name(proto_id)
        proto = prototypes_src[proto_id]
        loc = f'buildings/prototypes/{proto_id}'
        fields(proto, ('size', 'collision', 'anchors', 'npc_slots', 'parts'), ('foreground',))
        size = proto['size']
        if not isinstance(size, list) or len(size) != 2:
            raise ValueError(f'{loc}/size: expected [w, h]')
        pw, ph = number(size[0], 64, 1), number(size[1], 64, 1)

        collision = []
        seen_coll = set()
        for row in proto['collision']:
            if not isinstance(row, list) or len(row) != 3:
                raise ValueError(f'{loc}/collision: expected [dx, dy, attr]')
            dx, dy, passage = number(row[0], pw - 1), number(row[1], ph - 1), terrain_passage(row[2])
            if (dx, dy) in seen_coll:
                raise ValueError(f'{loc}/collision: duplicate cell ({dx},{dy})')
            seen_coll.add((dx, dy))
            collision.append([dx, dy, passage])

        foreground = _foreground_rects(proto.get('foreground', []), f'{loc}/foreground')

        anchors = {}
        if not isinstance(proto['anchors'], dict):
            raise ValueError(f'{loc}/anchors: expected object')
        for anchor_name, pos in proto['anchors'].items():
            name(anchor_name)
            if not isinstance(pos, list) or len(pos) != 3:
                raise ValueError(f'{loc}/anchors/{anchor_name}: expected [px, py, pose]')
            if type(pos[0]) is not int or type(pos[1]) is not int:
                raise ValueError(f'{loc}/anchors/{anchor_name}: pixel offsets must be integers')
            anchors[anchor_name] = [pos[0], pos[1], number(pos[2], 16)]

        npc_slots = {}
        if not isinstance(proto['npc_slots'], dict):
            raise ValueError(f'{loc}/npc_slots: expected object')
        for slot_name, slot in proto['npc_slots'].items():
            name(slot_name)
            sloc = f'{loc}/npc_slots/{slot_name}'
            fields(slot, ('offset', 'facing', 'embedded'), ('frame',))
            off = slot['offset']
            if not isinstance(off, list) or len(off) != 2:
                raise ValueError(f'{sloc}/offset: expected [dx, dy]')
            if type(slot['embedded']) is not bool:
                raise ValueError(f'{sloc}/embedded: expected boolean')
            npc_slots[slot_name] = {
                'offset': [number(off[0], pw - 1), number(off[1], ph - 1)],
                'facing': slot['facing'],
                'frame': number(slot.get('frame', 0), 3),
                'embedded': slot['embedded'],
            }
            facing_index(npc_slots[slot_name]['facing'])

        if proto_id not in visuals_src:
            raise ValueError(f'{loc}: missing matching visual definition in visuals.json')
        vis = visuals_src[proto_id]
        vloc = f'buildings/visuals/{proto_id}'
        fields(vis, ('parts',), ('tile_patches',))
        if not isinstance(vis['parts'], dict):
            raise ValueError(f'{vloc}/parts: expected object')

        parts = []
        seen_parts = set()
        for part in proto['parts']:
            fields(part, ('name', 'kind', 'default_state', 'cells', 'closed_passage',
                          'open_passage', 'transition_ticks'), ('trigger',))
            pname = name(part['name'])
            if pname in seen_parts:
                raise ValueError(f'{loc}/parts: duplicate part {pname!r}')
            seen_parts.add(pname)
            if part['kind'] not in PART_KINDS:
                raise ValueError(f'{loc}/parts/{pname}: unknown kind {part["kind"]!r}')
            if part['default_state'] not in PART_STATES:
                raise ValueError(f'{loc}/parts/{pname}: unknown default_state {part["default_state"]!r}')
            cells = []
            for cell in part['cells']:
                if not isinstance(cell, list) or len(cell) != 2:
                    raise ValueError(f'{loc}/parts/{pname}/cells: expected [dx, dy]')
                cells.append([number(cell[0], pw - 1), number(cell[1], ph - 1)])
            if not cells:
                raise ValueError(f'{loc}/parts/{pname}/cells: must be non-empty')
            trigger = part.get('trigger')
            if trigger is not None:
                fields(trigger, ('on', 'when_state'))
                if trigger['on'] not in TRIGGER_MODES:
                    raise ValueError(f'{loc}/parts/{pname}/trigger/on: invalid {trigger["on"]!r}')
                if trigger['when_state'] not in TRIGGER_STATES:
                    raise ValueError(f'{loc}/parts/{pname}/trigger/when_state: invalid {trigger["when_state"]!r}')
            if pname not in vis['parts']:
                raise ValueError(f'{vloc}/parts: missing visual for part {pname!r}')
            pv = vis['parts'][pname]
            fields(pv, ('render_mode',), ('frame', 'offset', 'visible_when', 'overlay', 'sound_open',
                                          'sound_close', 'presentation_only', 'replaces_object'))
            if pv['render_mode'] not in RENDER_MODES:
                raise ValueError(f'{vloc}/parts/{pname}/render_mode: invalid {pv["render_mode"]!r}')
            if 'presentation_only' in pv and type(pv['presentation_only']) is not bool:
                raise ValueError(f'{vloc}/parts/{pname}/presentation_only: expected boolean')
            if 'replaces_object' in pv:
                if pv['render_mode'] != 'scenery_frame' or pv.get('presentation_only') is not True:
                    raise ValueError(f'{vloc}/parts/{pname}/replaces_object: requires a presentation-only scenery_frame')
                name(pv['replaces_object'])
            if pv['render_mode'] == 'scenery_frame':
                number(pv['frame'], 65535)
                if not isinstance(pv.get('offset'), list) or len(pv['offset']) != 2:
                    raise ValueError(f'{vloc}/parts/{pname}/offset: expected [px, py]')
                if pv.get('visible_when', 'closed') not in PART_STATES:
                    raise ValueError(f'{vloc}/parts/{pname}/visible_when: invalid')
            elif pv['render_mode'] == 'overlay':
                if pv.get('overlay') not in OVERLAY_KINDS:
                    raise ValueError(f'{vloc}/parts/{pname}/overlay: invalid')

            parts.append({
                'name': pname,
                'kind': part['kind'],
                'default_state': part['default_state'],
                'cells': cells,
                'closed_passage': part['closed_passage'],
                'open_passage': part['open_passage'],
                'transition_ticks': number(part['transition_ticks'], 600),
                'trigger': trigger,
                'visual': dict(pv),
            })

        proto_ids[proto_id] = idx
        compiled_prototypes[proto_id] = {
            'numeric_id': idx,
            'id': proto_id,
            'size': [pw, ph],
            'collision': collision,
            'foreground': foreground,
            'anchors': anchors,
            'npc_slots': npc_slots,
            'parts': parts,
            'tile_patches': vis.get('tile_patches'),
        }

    # Validate and synthesize instances.
    npc_scenes_maps = npc_scenes['maps']
    occupied_cells = {}  # scene_key -> {(x, y): instance_id}
    compiled_instances = []
    seen_inst_ids = set()
    building_part_cells = {}  # scene_key -> {(x, y): (instance_id, part_name)}
    building_npc_maps = {}  # map_id -> list of compiled npc dicts
    building_anchors = {}  # (instance_id, anchor_name) -> [px, py, pose]
    map_npc_cells = {}  # (map_id, gx, gy) -> (instance_id, npc_name)

    for inst_idx, inst in enumerate(instances_src, start=1):
        loc = f'buildings/instances[{inst_idx - 1}]'
        fields(inst, ('id', 'prototype', 'map', 'origin'),
               ('visuals', 'part_overrides', 'npcs', 'tile_patch', 'foreground'))
        inst_id = name(inst['id'])
        if inst_id in seen_inst_ids:
            raise ValueError(f'{loc}: duplicate building instance id {inst_id!r}')
        seen_inst_ids.add(inst_id)
        proto_id = inst['prototype']
        if proto_id not in compiled_prototypes:
            raise ValueError(f'{loc}: unknown prototype {proto_id!r}')
        proto = compiled_prototypes[proto_id]
        map_id = catalog.map_id(inst['map'])
        origin = inst['origin']
        if not isinstance(origin, list) or len(origin) != 2:
            raise ValueError(f'{loc}/origin: expected [x, y]')
        ox, oy = number(origin[0], 255), number(origin[1], 255)
        pw, ph = proto['size']

        all_keys = _scene_keys_for_map(files, map_id)
        if not all_keys:
            raise ValueError(f'{loc}: map {map_id} has no compiled scenes')
        if 'visuals' in inst:
            visuals = [number(v, 65535) for v in inst['visuals']]
            scene_keys = [f'{map_id:04X}_{v:04X}' for v in visuals]
            for sk in scene_keys:
                if sk not in all_keys:
                    raise ValueError(f'{loc}: unknown visual scene {sk}')
        else:
            scene_keys = all_keys
            visuals = [int(sk.split('_')[1], 16) for sk in scene_keys]

        # Synthesize tile patches & static collisions into each matching scene binary.
        patch = inst.get('tile_patch') or proto.get('tile_patches')
        foreground = (_foreground_rects(inst['foreground'], f'{loc}/foreground')
                      if 'foreground' in inst else proto['foreground'])
        for sk in scene_keys:
            sw, sh = _scene_dimensions(files, sk)
            if ox + pw > sw or oy + ph > sh:
                raise ValueError(f'{loc}: instance {inst_id} ({ox},{oy})+{pw}x{ph} exceeds scene {sk} ({sw}x{sh})')
            if patch:
                _apply_tile_patch(files, sk, patch, (ox, oy), f'{loc}/tile_patch')
            if foreground:
                _apply_foreground(files, sk, foreground, (ox, oy), f'{loc}/foreground')

            scene = _scene(files, sk)
            attrs = bytearray(scene.passage)
            occ = occupied_cells.setdefault(sk, {})
            for dx, dy, passage in proto['collision']:
                gx, gy = ox + dx, oy + dy
                if (gx, gy) in occ and occ[(gx, gy)] != inst_id:
                    raise ValueError(f'{loc}: cell ({gx},{gy}) overlaps building {occ[(gx, gy)]!r} in {sk}')
                occ[(gx, gy)] = inst_id
                attrs[gy * sw + gx] = passage

            for part in proto['parts']:
                for dx, dy in part['cells']:
                    gx, gy = ox + dx, oy + dy
                    if (gx, gy) in occ and occ[(gx, gy)] != inst_id:
                        raise ValueError(f'{loc}: part cell ({gx},{gy}) overlaps building {occ[(gx, gy)]!r} in {sk}')
                    occ[(gx, gy)] = inst_id
                    building_part_cells.setdefault(sk, {})[(gx, gy)] = (inst_id, part['name'])
            scene.passage = bytes(attrs)

        # Resolve semantic anchors in world pixel coordinates.
        inst_anchors = {}
        for aname, (adx, ady, apose) in proto['anchors'].items():
            world_pos = [ox * 32 + adx, oy * 32 + ady, apose]
            inst_anchors[aname] = world_pos
            building_anchors[(inst_id, aname)] = world_pos

        # Validate part overrides.
        overrides = inst.get('part_overrides', {})
        if not isinstance(overrides, dict):
            raise ValueError(f'{loc}/part_overrides: expected object')
        proto_part_names = {p['name'] for p in proto['parts']}
        for pname in overrides:
            if pname not in proto_part_names:
                raise ValueError(f'{loc}/part_overrides: unknown part {pname!r}')

        compiled_parts = []
        for p_idx, part in enumerate(proto['parts'], start=1):
            ov = overrides.get(part['name'], {})
            fields(ov, (), ('default_state', 'target', 'target_scene'))
            dstate = ov.get('default_state', part['default_state'])
            if dstate not in PART_STATES:
                raise ValueError(f'{loc}/part_overrides/{part["name"]}: invalid default_state {dstate!r}')
            compiled_parts.append({
                'numeric_id': p_idx,
                'name': part['name'],
                'kind': part['kind'],
                'default_state': dstate,
                'cells': [[ox + dx, oy + dy] for dx, dy in part['cells']],
                'closed_passage': part['closed_passage'],
                'open_passage': part['open_passage'],
                'transition_ticks': part['transition_ticks'],
                'trigger': part['trigger'],
                'target': ov.get('target', ''),
                'target_scene': ov.get('target_scene', ''),
                'visual': dict(part['visual']),
            })

        # Validate NPCs bound to prototype slots against synthesized scene walkability.
        first_sk = scene_keys[0]
        sw, sh = _scene_dimensions(files, first_sk)
        first_passage = _scene(files, first_sk).passage
        inst_npcs = []
        inst_npc_cells = {}  # (gx, gy) -> (first_name, slot_name, visible_name)
        for n_idx, npc in enumerate(inst.get('npcs', [])):
            nloc = f'{loc}/npcs[{n_idx}]'
            fields(npc, ('name', 'slot', 'appearance', 'conversation', 'visible', 'layout'),
                   ('roaming', 'role', 'heading'))
            nname = name(npc['name'])
            slot_name = npc['slot']
            if slot_name not in proto['npc_slots']:
                raise ValueError(f'{nloc}: unknown slot {slot_name!r} on prototype {proto_id!r}')
            slot = proto['npc_slots'][slot_name]
            gx, gy = ox + slot['offset'][0], oy + slot['offset'][1]
            if not (0 <= gx < sw and 0 <= gy < sh):
                raise ValueError(f'{nloc}: slot ({gx},{gy}) out of bounds')
            # A cell may host one visible NPC: a shared slot is a declared visibility
            # switch, while two different slots on one cell would double up the actors.
            visible = bool(npc['visible'])
            occupant = inst_npc_cells.get((gx, gy))
            if occupant is not None:
                other_name, other_slot, visible_name = occupant
                if other_slot == slot_name:
                    if visible_name is not None and visible:
                        raise ValueError(
                            f'{nloc}: NPC {nname!r} and {visible_name!r} share slot {slot_name!r} '
                            'and are both visible')
                    inst_npc_cells[(gx, gy)] = (other_name, slot_name, nname if visible else visible_name)
                else:
                    raise ValueError(
                        f'{nloc}: NPC {nname!r} stands on cell ({gx},{gy}) already occupied by '
                        f'{other_name!r} on slot {other_slot!r}')
            else:
                inst_npc_cells[(gx, gy)] = (nname, slot_name, nname if visible else None)
            map_occupant = map_npc_cells.get((map_id, gx, gy))
            if map_occupant is not None and map_occupant[0] != inst_id:
                raise ValueError(
                    f'{nloc}: NPC {nname!r} stands on cell ({gx},{gy}) already occupied by '
                    f'{map_occupant[1]!r} of building {map_occupant[0]!r}')
            map_npc_cells[(map_id, gx, gy)] = (inst_id, nname)
            cell_passage = first_passage[gy * sw + gx]
            if not slot['embedded'] and cell_passage != terrain_passage('open'):
                raise ValueError(
                    f'{nloc}: normal NPC slot {slot_name!r} for {nname!r} at ({gx},{gy}) is not open')
            if 'roaming' in npc:
                rloc = f'{nloc}/roaming'
                fields(npc['roaming'], ('area',))
                area = npc['roaming']['area']
                if not isinstance(area, list) or len(area) != 4:
                    raise ValueError(f'{rloc}/area: expected [left, top, right, bottom]')
                l, t, r, b = area
                if any(type(v) is not int for v in area) or l > r or t > b:
                    raise ValueError(f'{rloc}/area: invalid bounds {area}')
                if l < 0 or t < 0 or r >= sw * 32 or b >= sh * 32:
                    raise ValueError(f'{rloc}/area: roaming box {area} exceeds scene {sw*32}x{sh*32}')
                for ry in range(t // 32, b // 32 + 1):
                    for rx in range(l // 32, r // 32 + 1):
                        if first_passage[ry * sw + rx] != terrain_passage('open'):
                            raise ValueError(
                                f'{rloc}/area: roaming box for {nname!r} covers blocked cell ({rx},{ry})')
                px, py = gx * 32, gy * 32
                if not (l <= px <= r and t <= py <= b):
                    raise ValueError(f'{rloc}/area: NPC {nname!r} start ({px},{py}) outside roaming area {area}')
            if 'heading' in npc and 'roaming' not in npc:
                raise ValueError(f'{nloc}/heading: only a roaming NPC declares a heading')
            if 'roaming' in npc and 'heading' not in npc:
                raise ValueError(f'{nloc}/heading: a roaming NPC declares its initial heading')
            if 'heading' in npc:
                facing_index(npc['heading'])

            entry = {
                'name': nname,
                'graphic': resolve_appearance(source, npc['appearance'], f'{nloc}/appearance'),
                'position': [gx * 32, gy * 32],
                'facing': slot['facing'],
                'frame': slot['frame'],
                'conversation': name(npc['conversation']) if npc['conversation'] else '',
                'visible': bool(npc['visible']),
                'layout': name(npc['layout']),
            }
            if 'heading' in npc:
                entry['heading'] = npc['heading']
            if 'role' in npc:
                entry['role'] = name(npc['role'])
            if 'roaming' in npc:
                entry['roaming'] = {'area': list(npc['roaming']['area'])}
            inst_npcs.append(entry)
            building_npc_maps.setdefault(map_id, []).append(entry)

        compiled_instances.append({
            'numeric_id': inst_idx,
            'id': inst_id,
            'prototype': proto_id,
            'prototype_id': proto['numeric_id'],
            'map': map_id,
            'visuals': visuals,
            'origin': [ox, oy],
            'size': [pw, ph],
            'anchors': inst_anchors,
            'parts': compiled_parts,
            'npcs': [n['name'] for n in inst_npcs],
            'foreground': foreground,
        })

    # Inject building-owned NPCs into npc_scenes.json and reject duplicate legacy declarations.
    for map_id, npcs in building_npc_maps.items():
        mkey = str(map_id)
        existing = npc_scenes_maps.get(mkey, {}).get('actors', [])
        existing_names = {a['name'] for a in existing}
        for npc in npcs:
            if npc['name'] in existing_names:
                raise ValueError(
                    f'buildings: NPC {npc["name"]!r} on map {map_id} is duplicated in story/npc_scenes.json')
            existing_names.add(npc['name'])
        npc_scenes_maps.setdefault(mkey, {'actors': []})['actors'] = list(existing) + npcs

    return {
        'prototypes': compiled_prototypes,
        'instances': compiled_instances,
        'part_cells': building_part_cells,
        'anchors': building_anchors,
    }


def finalize_buildings(source, files, documents, compiled):
    """Resolve event targets/sounds, reject legacy conflicts, and emit buildings.json."""
    if compiled is None:
        return
    events = documents['events.json']
    nodes = events['nodes']
    map_triggers = documents['map_triggers.json']['scenes']
    map_progress = documents['map_progress.json']['maps']
    decorations = documents['decorations.json']
    decoration_names = {row['name'] for row in decorations.get('objects', [])}
    replaced_scene_objects = set()
    for inst in compiled['instances']:
        for part in inst['parts']:
            replaced = part['visual'].get('replaces_object')
            if not replaced:
                continue
            if replaced not in decoration_names:
                raise ValueError(
                    f'buildings: {inst["id"]}.{part["name"]} replaces unknown scene object {replaced!r}')
            if replaced in replaced_scene_objects:
                raise ValueError(f'buildings: scene object {replaced!r} is claimed by two building parts')
            replaced_scene_objects.add(replaced)

    # Build sound symbol lookup from world.json symbols if available.
    sound_symbols = {}
    world_path = Path(source) / 'story/chapters/world.json'
    if world_path.is_file():
        world_doc = _read_json(world_path)
        initial_objects = set(world_doc.get('world', {}).get('start', {}).get('visible_objects', []))
        still_initial = sorted(initial_objects & replaced_scene_objects)
        if still_initial:
            raise ValueError(
                f'buildings: initial visible scene objects are managed by building parts: {still_initial}')
        sound_symbols = {
            **world_doc.get('symbols', {}).get('sounds', {}),
            **world_doc.get('resources', {}).get('sounds', {}),
        }

    # 1. Reject native map_triggers or map_progress rules colliding with building part cells.
    presentation = {
        (inst['id'], part['name'])
        for inst in compiled['instances'] for part in inst['parts']
        if part['visual'].get('presentation_only', False)
    }
    for sk, cells in compiled['part_cells'].items():
        sw, _ = _scene_dimensions(files, sk)
        map_id = int(sk.split('_')[0], 16)
        scene_trigs = map_triggers.get(sk, {})
        for (gx, gy), (inst_id, pname) in cells.items():
            if (inst_id, pname) in presentation:
                continue
            cell_key = str(gy * sw + gx)
            if cell_key in scene_trigs:
                raise ValueError(
                    f'buildings: native map_trigger at {sk} ({gx},{gy}) conflicts with building {inst_id}.{pname}')
        for idx, rule in enumerate(map_progress.get(str(map_id), [])):
            if 'cell' in rule:
                index = int(rule['cell'])
                rx, ry = index % sw, index // sw
            else:
                rx, ry = rule['x'], rule['y']
            if (rx, ry) in cells:
                inst_id, pname = cells[(rx, ry)]
                if (inst_id, pname) in presentation:
                    continue
                raise ValueError(
                    f'buildings: legacy map_progress rule #{idx} on map {map_id} ({rx},{ry}) '
                    f'conflicts with building {inst_id}.{pname}')

    # 2. Validate targets and resolve sounds.
    catalog_instances = []
    for inst in compiled['instances']:
        inst_copy = dict(inst)
        resolved_parts = []
        for part in inst['parts']:
            p = dict(part)
            vis = dict(part['visual'])
            if p['target']:
                if p['target'] not in nodes or nodes[p['target']]['op'] in ('invalid', 'unsupported'):
                    raise ValueError(f'buildings: {inst["id"]}.{p["name"]} target {p["target"]!r} not found in events')
            if 'sound_open' in vis:
                s = vis['sound_open']
                vis['sound_open_id'] = s if isinstance(s, int) else number(sound_symbols[s], 65535)
            if 'sound_close' in vis:
                s = vis['sound_close']
                vis['sound_close_id'] = s if isinstance(s, int) else number(sound_symbols[s], 65535)
            p['visual'] = vis
            resolved_parts.append(p)
        inst_copy['parts'] = resolved_parts
        catalog_instances.append(inst_copy)

    # Reject scene_object on objects owned by a presentation building or removed gate decoration.
    for node_id, node in nodes.items():
        if node['op'] == 'scene_object':
            obj = node.get('object', '')
            if obj in replaced_scene_objects:
                raise ValueError(f'buildings: event {node_id} still drives building-managed scene_object {obj!r}')

    documents['buildings.json'] = {
        'schema': 1,
        'prototypes': [compiled['prototypes'][k] for k in sorted(compiled['prototypes'])],
        'instances': catalog_instances,
    }
