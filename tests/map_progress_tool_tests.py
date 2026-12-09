"""Map flags and progress rules compile to semantic passages and cells."""
import json
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from map_progress import compile_map_progress, compile_progress_flags


def write(root, name, value):
    path = root / name
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(value, ensure_ascii=False), encoding="utf-8")


class MapProgressTests(unittest.TestCase):
    def compile(self, rules):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            write(root, "scenes/0000_0000/scene.json", {"width": 4, "height": 3})
            write(root, "scenes/maps.json", {
                "schema": 1,
                "maps": {"大地图": {"id": 0}},
                "scenes": {"大地图/夹具": {"map": "大地图", "visual": 0}},
            })
            write(root, "story/flags.json", {"schema": 1, "flags": ["夹具·门"]})
            write(root, "story/map_progress.json", {"schema": 3, "maps": {"大地图": rules}})
            flags = compile_progress_flags(root, "story/flags.json")
            return compile_map_progress(root, "story/map_progress.json", flags)

    def test_rules_compile_the_declared_passage(self):
        compiled = self.compile([
            {"when": {"flag": "夹具·门"}, "x": 1, "y": 1, "passage": "open"},
            {"when": {"flag": "夹具·门"}, "x": 2, "y": 1, "passage": "conditional"},
        ])
        self.assertEqual([rule["passage"] for rule in compiled["maps"]["0"]], ["open", "conditional"])
        self.assertTrue(all("trigger" not in rule for rule in compiled["maps"]["0"]))

    def test_triggered_rules_keep_their_explicit_passage(self):
        triggered = self.compile([
            {"when": {"flag": "夹具·门"}, "x": 1, "y": 1, "passage": "open",
             "trigger": {"on": "step", "target": "夹具/开门/步骤000"}},
            {"when": {"flag": "夹具·门"}, "x": 2, "y": 1, "passage": "blocked",
             "trigger": {"on": "bump", "target": "夹具/关门/步骤000"}},
        ])
        self.assertEqual([rule["passage"] for rule in triggered["maps"]["0"]], ["open", "blocked"])
        self.assertEqual(triggered["maps"]["0"][1]["trigger"]["target"], "夹具/关门/步骤000")

    def test_cells_and_rect_expand_and_stay_in_bounds(self):
        compiled = self.compile([
            {"when": True, "cells": [[0, 0], [3, 2]], "passage": "open"},
            {"when": True, "rect": [1, 1, 2, 2], "passage": "conditional"},
        ])
        self.assertEqual([rule["cell"] for rule in compiled["maps"]["0"]], [0, 11, 5, 6, 9, 10])
        with self.assertRaisesRegex(ValueError, "duplicate cell"):
            self.compile([{"when": True, "cells": [[1, 1], [1, 1]], "passage": "open"}])
        with self.assertRaisesRegex(ValueError, "outside the map"):
            self.compile([{"when": True, "rect": [3, 2, 2, 2], "passage": "open"}])

    def test_unknown_flags_and_selectors_are_rejected(self):
        with self.assertRaisesRegex(ValueError, "unknown map progress flag"):
            self.compile([{"when": {"flag": "不存在"}, "x": 1, "y": 1, "passage": "open"}])
        with self.assertRaisesRegex(ValueError, "declare exactly one"):
            self.compile([{"when": True, "x": 1, "y": 1, "cells": [[2, 2]], "passage": "open"}])


if __name__ == "__main__":
    unittest.main()
