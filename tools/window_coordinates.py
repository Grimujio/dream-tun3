"""Normalize compiled window coordinates from the ROM's 128-centred space to screen space.

The original sprites were placed in a window whose origin sat at 128, so every published position
was 128 pixels to the right and below the screen position the renderer actually draws at. The
editable sources keep those authored positions; this module rewrites only the compiled resources so
the runtime works in an ordinary top-left origin.
"""

WINDOW_ORIGIN = 128


def _shift(value, location):
    if type(value) is not int:
        raise ValueError(f"{location}: expected an integer coordinate")
    if not -WINDOW_ORIGIN <= value <= 512:
        raise ValueError(f"{location}: coordinate {value} is outside the compiled window")
    return value - WINDOW_ORIGIN


def _shift_xy(values, location):
    if not isinstance(values, list) or len(values) % 2:
        raise ValueError(f"{location}: expected an even list of x/y pairs")
    for index in range(0, len(values), 2):
        values[index] = _shift(values[index], f"{location}/{index}")
        values[index + 1] = _shift(values[index + 1], f"{location}/{index + 1}")


def normalize_interface(doc):
    """Shift the authored cursor and command-menu anchors of the compiled interface table."""
    _shift_xy(doc["menu"]["cursor_xy"], "original_interface.json/menu/cursor_xy")
    _shift_xy(doc["battle"]["command_xy"], "original_interface.json/battle/command_xy")


def normalize_encounters(doc):
    """Shift every compiled enemy formation position into the battle viewport."""
    for kind, encounter in enumerate(doc["encounters"]):
        for formation in encounter["formations"]:
            for index, member in enumerate(formation["members"]):
                location = f"encounters.json/encounters/{kind}/formations/{formation['choice']}/members/{index}"
                member["x"] = _shift(member["x"], f"{location}/x")
                member["y"] = _shift(member["y"], f"{location}/y")


def _shift_rows(rows, columns, location):
    for index, row in enumerate(rows):
        for column in columns:
            row[column] = _shift(row[column], f"{location}/{index}/{column}")


def normalize_battle_art(doc):
    """Shift the absolute placements of every effect family that addresses the battle window directly."""
    absolute = {
        "poison_mist": (1, 2),
        "escape_smoke": (1, 2, 3),
        "frost_pulse": (1, 2),
        "serpent_scene": (0, 1),
        "sword_servant": (0, 1),
        "wind_portrait": (0, 1),
        "monk_scene": (0, 1),
        "sky_figure": (0, 1),
        "row_storm": (0, 1),
        "ice_veil": (0, 1),
        "summon_portrait": (0, 1),
        "summon_scene": (0, 1),
    }
    for skill, effect in doc["skill_effects"].items():
        family = effect["family"]
        location = f"original_battle_art.json/skill_effects/{skill}/placements"
        if family == "falling_sparks" and effect.get("group"):
            _shift_rows(effect["placements"], (0, 1), location)
        elif family == "staggered_tempest" and not effect.get("relative", True):
            _shift_rows(effect["placements"], (1, 2), location)
        elif family in absolute:
            _shift_rows(effect["placements"], absolute[family], location)
        elif family == "wind_field":
            _shift_rows(effect["placements"], (0,), location)
        elif family == "snow_field":
            # The flake columns are offsets from the chosen half of the field; only the fall height
            # is an absolute window position.
            _shift_rows(effect["placements"], (1,), location)
        if family == "snow_field":
            for index, row in enumerate(effect["snowflakes"]):
                for column in (0, 1):
                    row[column] = _shift(row[column], f"original_battle_art.json/skill_effects/{skill}/snowflakes/{index}/{column}")
