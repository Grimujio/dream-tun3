"""Named map triggers, including map-wide visual broadcasts."""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from map_catalog import MapCatalog, MapRecord, SceneRecord
from map_triggers import compile_map_triggers


class _Scene:
    def __init__(self, width, height):
        self.width = width
        self.height = height


def scene(map_id, visual, width, height):
    prefix = f"assets/scenes/{map_id:04X}_{visual:04X}"
    return {prefix + "/scene": _Scene(width, height)}


class MapTriggerTests(unittest.TestCase):
    def setUp(self):
        self.files = {}
        self.files.update(scene(0x7000, 0x0300, 4, 3))
        self.files.update(scene(0x7000, 0x0301, 4, 3))
        self.files.update(scene(0x7001, 0x0307, 3, 2))
        self.events = {"nodes": {"door": {"op": "end"}}, "entries": {}}
        self.progress = {"schema": 3, "maps": {}}
        self.catalog = MapCatalog(
            {"测试/主城": MapRecord("测试/主城", 0x7000, 0x70),
             "测试/副城": MapRecord("测试/副城", 0x7001, 0x70),
             "测试/空城": MapRecord("测试/空城", 0x7002, 0x70)},
            {"测试/主城/场景一": SceneRecord("测试/主城/场景一", "测试/主城", 0x0300, False),
             "测试/主城/场景二": SceneRecord("测试/主城/场景二", "测试/主城", 0x0301, False),
             "测试/副城/场景一": SceneRecord("测试/副城/场景一", "测试/副城", 0x0307, False)})

    def test_map_declaration_broadcasts_to_every_visual(self):
        declarations = {"schema": 2, "scenes": {}, "maps": {
            "测试/主城": [{"on": "bump", "at": [2, 1], "target": "door"}]}}
        compiled = compile_map_triggers(self.files, self.events, self.progress, declarations,
                                        catalog=self.catalog)
        self.assertEqual(compiled["schema"], 2)
        for key in ("7000_0300", "7000_0301"):
            self.assertEqual(compiled["scenes"][key]["6"], {"on": "bump", "target": "door"})
        self.assertNotIn("6", compiled["scenes"]["7001_0307"])
        self.assertNotIn("progress", compiled)

    def test_unknown_maps_overlaps_and_bounds_are_rejected(self):
        unknown = {"schema": 2, "scenes": {}, "maps": {
            "测试/空城": [{"on": "step", "at": [0, 0], "target": "door"}]}}
        with self.assertRaisesRegex(ValueError, "map has no compiled visual scenes"):
            compile_map_triggers(self.files, self.events, self.progress, unknown,
                                 catalog=self.catalog)
        overlap = {"schema": 2, "scenes": {
            "测试/主城/场景一": [{"on": "step", "at": [2, 1], "target": "door"}]}, "maps": {
            "测试/主城": [{"on": "bump", "at": [2, 1], "target": "door"}]}}
        with self.assertRaisesRegex(ValueError, "duplicate trigger at 2,1"):
            compile_map_triggers(self.files, self.events, self.progress, overlap,
                                 catalog=self.catalog)
        invalid = {"schema": 2, "scenes": {}, "maps": {
            "测试/主城": [{"on": "bump", "at": [4, 1], "target": "door"}]}}
        with self.assertRaisesRegex(ValueError, "Story number outside supported range"):
            compile_map_triggers(self.files, self.events, self.progress, invalid,
                                 catalog=self.catalog)

    def test_final_cell_on_wide_and_tall_maps(self):
        target = {"on": "step", "target": "door"}
        for width, height in ((128, 64), (128, 65), (256, 16), (2048, 8)):
            files = scene(0x7000, 0x0300, width, height)
            declarations = {"schema": 2, "scenes": {"测试/主城/场景一": [
                {**target, "at": [width - 1, height - 1]}]}}
            with self.subTest(width=width, height=height):
                compiled = compile_map_triggers(files, self.events, self.progress, declarations,
                                                catalog=self.catalog)
                self.assertEqual(compiled["scenes"]["7000_0300"], {str(width * height - 1): target})
        with self.assertRaisesRegex(ValueError, "16384-cell map budget"):
            compile_map_triggers(scene(0x7000, 0x0300, 145, 113), self.events, self.progress, declarations,
                                 catalog=self.catalog)


if __name__ == "__main__":
    unittest.main()
