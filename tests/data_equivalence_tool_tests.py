"""Counterexamples to false equivalence and overbroad migration exemptions."""
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from audit_data_equivalence import compare, describe, differences, digest, source_fingerprint
from t9_verify import route_result_valid, verify_resource_files
from audit_rule_data import CONTRACTS, project, migrate_field_reference
from audit_scene_data import ARTIFACTS, REMOVED, compare_scenes


class DataEquivalenceTests(unittest.TestCase):
    def test_field_mapping_preserves_geometry_and_rejects_unknown_modes(self):
        actor = {"id": 2, "mode": 0, "direction": 255, "x": 32, "y": 64, "bank": 1}
        source = {"maps": {"256": {"objects": [actor], "graphics": []}}}
        actual = migrate_field_reference(source)["maps"]["256"]["objects"][0]
        self.assertEqual(actual, {"id": 2, "x": 32, "y": 64, "bank": 1,
                                  "name": "field-256-32-64-kind-2", "behavior": "wander",
                                  "facing": "east", "walking": False})
        self.assertEqual(actor["direction"], 255)
        actor["mode"] = 9
        with self.assertRaises(ValueError):
            migrate_field_reference(source)

    def test_scene_assets_require_complete_shape_and_bytes(self):
        with tempfile.TemporaryDirectory() as tmp:
            reference, current = Path(tmp) / "reference", Path(tmp) / "current"
            a, b = reference / "0000_0000", current / "0000_0000"
            a.mkdir(parents=True); b.mkdir(parents=True)
            for name in ARTIFACTS:
                (a / name).write_bytes(b"asset"); (b / name).write_bytes(b"asset")
            (a / REMOVED).write_bytes(b"old slots")
            self.assertTrue(compare_scenes(reference, current)["passed"])
            (b / "attributes.bin").write_bytes(b"changed terrain")
            self.assertFalse(compare_scenes(reference, current)["passed"])
            (b / "attributes.bin").write_bytes(b"asset")
            (b / REMOVED).write_bytes(b"unwanted slots")
            self.assertFalse(compare_scenes(reference, current)["passed"])
            (b / REMOVED).unlink()
            (b / "new.bin").write_bytes(b"unreviewed")
            self.assertFalse(compare_scenes(reference, current)["passed"])

    def test_projection_compares_skill_operation_and_timing(self):
        omit = CONTRACTS["original_combat.json"]["omit"]
        reference = {"skills": [{"id": 1, "semantic_callback": "1234", "operation": "damage", "timing": 14}]}
        current = {"skills": [{"id": 1, "operation": "damage", "timing": 14}]}
        self.assertEqual(project(reference, omit), project(current, omit))
        current["skills"][0]["timing"] = 15
        self.assertTrue(list(differences(project(reference, omit), project(current, omit))))
        current["skills"][0]["timing"] = 14
        current["skills"][0]["operation"] = "heal"
        self.assertTrue(list(differences(project(reference, omit), project(current, omit))))

    def test_projection_preserves_missing_rules_arrays_and_unknown_fields(self):
        omit = CONTRACTS["original_combat.json"]["omit"]
        for a, b in [({"enemies": []}, {}), ({"skills": [None]}, {"skills": []}),
                     ({"skills": [{"new_rule": 1}]}, {"skills": [{}]})]:
            self.assertTrue(list(differences(project(a, omit), project(b, omit))))

    def test_missing_empty_container_and_type_changes_are_visible(self):
        for a, b in [({"hp": 10}, {}), ({"rows": []}, {}), ([], {}), (True, 1), (1, 1.0), (None, {})]:
            with self.subTest(before=a, after=b):
                self.assertTrue(list(differences(a, b)))

    def test_timing_and_program_values_are_not_exempt(self):
        changes = list(differences({"timing": 14, "program": {"damage": 3}},
                                   {"timing": 60, "program": {"damage": 9}}))
        self.assertEqual({c["path"] for c in changes}, {"/timing", "/program/damage"})

    def test_json_pointer_escapes_keys(self):
        self.assertEqual(next(differences({"a/b~c": 1}, {"a/b~c": 2}))["path"], "/a~1b~0c")

    def test_files_and_exact_reviewed_changes(self):
        with tempfile.TemporaryDirectory() as tmp:
            ref, cur = Path(tmp) / "reference", Path(tmp) / "current"
            ref.mkdir(); cur.mkdir()
            (ref / "rules.json").write_text('{"hp": 10}', encoding="utf-8")
            self.assertFalse(compare(ref, cur)["passed"])
            (cur / "rules.json").write_text('{"hp": 11}', encoding="utf-8")
            approval = {"file": "rules.json", "path": "/hp", "before": describe(10),
                        "after": describe(11), "reason": "explicit fixture", "evidence": "test input"}
            self.assertTrue(compare(ref, cur, [approval])["passed"])
            (cur / "rules.json").write_text('{"hp": 12}', encoding="utf-8")
            stale = compare(ref, cur, [approval])
            self.assertFalse(stale["passed"])
            self.assertEqual(stale["pending_count"], 1)
            self.assertEqual(len(stale["unused_reviewed_changes"]), 1)
            (cur / "new.json").write_text('[]', encoding="utf-8")
            self.assertEqual(compare(ref, cur)["pending_count"], 2)

    def test_duplicate_and_undocumented_approvals_rejected(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            item = {"file": "rules.json", "path": "", "reason": "", "evidence": ""}
            with self.assertRaises(ValueError):
                compare(root, root, [item])
            item.update(reason="fixture", evidence="fixture")
            with self.assertRaises(ValueError):
                compare(root, root, [item, item])

    def test_empty_inputs_do_not_prove_equivalence(self):
        with tempfile.TemporaryDirectory() as tmp:
            self.assertFalse(compare(Path(tmp), Path(tmp))["passed"])

    def test_route_report_requires_exit_and_full_input_identity(self):
        report = {"passed": True, "content_id": "content", "route_sha256": "plan"}
        self.assertTrue(route_result_valid({"returncode": 0}, report, "content", "plan"))
        for result in ({"returncode": 1}, {"returncode": None}):
            self.assertFalse(route_result_valid(result, report, "content", "plan"))
        self.assertFalse(route_result_valid({"returncode": 0}, report, "other", "plan"))
        self.assertFalse(route_result_valid({"returncode": 0}, report, "content", "other"))
        self.assertFalse(route_result_valid({"returncode": 0}, {}, "content", "plan"))

    def test_fingerprint_binds_path_as_well_as_bytes(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "CMakeLists.txt").write_bytes(b"project(example)")
            (root / "src").mkdir()
            original = root / "src/a.cpp"
            original.write_bytes(b"int value;")
            before = source_fingerprint(root)
            original.rename(root / "src/b.cpp")
            self.assertNotEqual(before[1], source_fingerprint(root)[1])

    def test_resource_manifest_cannot_hide_missing_or_modified_file(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            manifest = {"files": {"item.bin": {"bytes": 1, "sha256": digest(b"a")}}}
            self.assertFalse(verify_resource_files(root, manifest)["passed"])
            (root / "item.bin").write_bytes(b"a")
            self.assertTrue(verify_resource_files(root, manifest)["passed"])
            (root / "item.bin").write_bytes(b"b")
            self.assertFalse(verify_resource_files(root, manifest)["passed"])


if __name__ == "__main__":
    unittest.main()
