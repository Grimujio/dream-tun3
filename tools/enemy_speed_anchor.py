"""Derive enemy speed from the recommended clear level.

The compiled speed is the nine-character party average at the recommended
clear level times a multiplier. Playthrough one still authors that multiplier
through its legacy speed tier; later playthroughs take an explicit role
multiplier times a per-playthrough factor from enemies/speed_roles.json.
"""
import json
import math
from pathlib import Path

TIER_REFERENCE = 120
TIER_MINIMUM = 0.5
TIER_MAXIMUM = 2.5


def _rounded(value):
    return int(math.floor(value + 0.5))


def _shape(name, t, width):
    if t <= 0:
        return 0.0
    z = t / width
    if name == "erf":
        return t - 0.5 * math.sqrt(math.pi) * width * math.erf(z)
    if name == "exp":
        return t + width * math.expm1(-z)
    if name == "log":
        return t - width * math.log1p(z)
    if name == "square":
        return t - width * math.atan(z)
    if name == "arctan":
        return (2 / math.pi) * (t * math.atan(z) - 0.5 * width * math.log1p(z * z))
    if name == "tanh":
        return width * (z + math.log1p(math.exp(-2 * z)) - math.log(2.0))
    if name == "root":
        return t - 2 * width * (math.sqrt(1 + z) - 1)
    if name == "inverse-square":
        return t - width * t / (width + t)
    raise ValueError(f"Unknown growth shape {name!r}")


def _stat_at(growth, stat, level):
    """Mirror CharacterGrowthCurve::at for one stat."""
    if level == 1:
        return stat["level_1"]
    if level == 15:
        return stat["level_15"]
    if level < 15:
        x = level - 1
        return _rounded(stat["level_1"] + stat["initial_slope"] * x + 0.5 * stat["slope_acceleration"] * x * x)
    t = level - 15
    after_middle = level - growth["middle_level"] if level > growth["middle_level"] else 0
    after_tail = level - growth["tail_start_level"] if level > growth["tail_start_level"] else 0
    return _rounded(stat["level_15"] + stat["slope_at_15"] * t
                    + stat["growth_after_15"] * _shape(growth["shape"], t, stat["width_after_15"])
                    + stat["growth_after_middle"] * _shape(growth["shape"], after_middle,
                                                           stat["width_after_middle"])
                    + stat["growth_after_tail"] * _shape(growth["shape"], after_tail, growth["tail_width"]))


class SpeedAnchor:
    """Party-average speed per level, read from the character growth sources."""

    def __init__(self, source):
        source = Path(source)
        packages = json.loads((source / "characters" / "packages.json").read_text(encoding="utf-8"))["packages"]
        self._definitions = {package["key"]: json.loads((source / package["definition"]).read_text(encoding="utf-8"))
                             for package in packages}
        self._averages = {}

    @staticmethod
    def _reference_key(path):
        # Compiled derived-growth references read characters/<key>/definition.json.
        return path.split("/")[1]

    def character_speed(self, key, level):
        definition = self._definitions[key]
        if "derived_growth" in definition:
            zhao_yun = self._definitions[self._reference_key(definition["derived_growth"]["zhaoyun"])]
            zhao_yun_speed = _stat_at(zhao_yun["growth"], zhao_yun["growth"]["stats"]["speed"], level)
            return _rounded(88.0 / 91.0 * zhao_yun_speed + 24.0 / 91.0)
        return _stat_at(definition["growth"], definition["growth"]["stats"]["speed"], level)

    def party_average(self, level):
        if level not in self._averages:
            speeds = [self.character_speed(key, level) for key in self._definitions]
            self._averages[level] = sum(speeds) / len(speeds)
        return self._averages[level]

    def multiplier_speed(self, multiplier, level):
        return max(1, _rounded(self.party_average(level) * multiplier))

    def derived_speed(self, tier, level):
        """Playthrough-one path: the authored tier is the relative multiplier."""
        multiplier = min(TIER_MAXIMUM, max(TIER_MINIMUM, tier / TIER_REFERENCE))
        return self.multiplier_speed(multiplier, level)
