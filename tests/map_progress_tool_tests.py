"""Map flags and progress rules compile to semantic passages and cells."""
import json
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from editable_assets import WORLD_PASSAGE_CELLS
from map_progress import compile_map_progress
from story_chapters import load_bindings


def write(root, name, value):
    path = root / name
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(value, ensure_ascii=False), encoding="utf-8")


class MapProgressTests(unittest.TestCase):
    def compile(self, rules, width=4, height=3, map_id=0, visual=0):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            write(root, f"scenes/{map_id:04X}_{visual:04X}/scene.json", {"width": width, "height": height})
            write(root, "scenes/maps.json", {
                "schema": 2,
                "maps": {"大地图": {"id": map_id, "region": 0}},
                "scenes": {"大地图/夹具": {"map": "大地图", "visual": visual}},
            })
            write(root, "story/bindings.json", {"schema": 2, "flags": {"夹具·门": "persistent.gate"}})
            write(root, "story/map_progress.json", {"schema": 3, "maps": {"大地图": rules}})
            flags = load_bindings(root, "story/bindings.json")["flags"]
            return compile_map_progress(root, "story/map_progress.json", flags)

    def test_rules_compile_the_declared_passage(self):
        compiled = self.compile([
            {"when": {"flag": "夹具·门"}, "x": 1, "y": 1, "passage": "open"},
            {"when": {"flag": "夹具·门"}, "x": 2, "y": 1, "passage": "conditional"},
        ])
        self.assertEqual([rule["passage"] for rule in compiled["maps"]["0"]], ["open", "conditional"])
        self.assertTrue(all("trigger" not in rule for rule in compiled["maps"]["0"]))
        self.assertEqual(compiled["maps"]["0"][0]["when"], {"flag": "persistent.gate"})

    def test_triggered_rules_keep_their_explicit_passage(self):
        triggered = self.compile([
            {"when": {"flag": "夹具·门"}, "x": 1, "y": 1, "passage": "open",
             "trigger": {"on": "step", "target": "夹具/开门"}},
            {"when": {"flag": "夹具·门"}, "x": 2, "y": 1, "passage": "blocked",
             "trigger": {"on": "bump", "target": "夹具/关门"}},
        ])
        self.assertEqual([rule["passage"] for rule in triggered["maps"]["0"]], ["open", "blocked"])
        self.assertEqual(triggered["maps"]["0"][1]["trigger"]["target"], "夹具/关门")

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

    def test_map_and_visual_id_storage_boundaries(self):
        rule = {"when": True, "x": 0, "y": 0, "passage": "open"}
        self.assertEqual(self.compile([rule], map_id=65535, visual=65535)["maps"]["65535"][0]["cell"], 0)
        for ids, field in (((65536, 0), "id"), ((0, 65536), "visual")):
            with self.subTest(ids=ids), self.assertRaisesRegex(ValueError, f"/{field}:"):
                self.compile([rule], map_id=ids[0], visual=ids[1])

    def test_final_cell_and_area_budget(self):
        for width, height in ((72, 60), (128, 64), (128, 65), (256, 16), (2048, 8)):
            with self.subTest(width=width, height=height):
                rule = {"when": True, "x": width - 1, "y": height - 1, "passage": "open"}
                self.assertEqual(self.compile([rule], width, height)["maps"]["0"][0]["cell"], width * height - 1)
        rectangle = {"when": True, "rect": [0, 0, 256, 64], "passage": "open"}
        rules = self.compile([rectangle], 256, 64)["maps"]["0"]
        self.assertEqual(len(rules), WORLD_PASSAGE_CELLS)
        self.assertEqual(rules[-1]["cell"], WORLD_PASSAGE_CELLS - 1)
        with self.assertRaisesRegex(ValueError, "16384 rules"):
            self.compile([rectangle, {"when": True, "x": 0, "y": 0, "passage": "open"}], 256, 64)
        with self.assertRaisesRegex(ValueError, "16384-cell map budget"):
            self.compile([], 145, 113)
        with self.assertRaisesRegex(ValueError, "1..2048"):
            self.compile([], 2049, 1)


if __name__ == "__main__":
    unittest.main()
