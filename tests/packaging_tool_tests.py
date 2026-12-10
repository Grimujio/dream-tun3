"""Package publication boundaries; fixtures are files, not runnable game builds."""
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
import package_game
from resource_build import publish_build
from resource_pack import INDEX_NAME, PACK_FORMAT, PACK_VERSION


class PackagingTests(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory(prefix='tunshi-package-tests-')
        self.addCleanup(self.temporary.cleanup)
        self.root = Path(self.temporary.name)
        self.exe = self.root / 'game.exe'
        # A synthetic PE header exercises copying only; it is never executed.
        self.executable_bytes = bytearray(152)
        self.executable_bytes[:2] = b'MZ'
        self.executable_bytes[60:64] = (128).to_bytes(4, 'little')
        self.executable_bytes[128:132] = b'PE\0\0'
        self.exe.write_bytes(self.executable_bytes)
        self.game_settings = self.root / 'settings.exe'
        self.game_settings.write_bytes(self.executable_bytes)
        self.save_repair = self.root / 'repair.exe'
        self.save_repair.write_bytes(self.executable_bytes)
        self.content = self.root / 'compiled'
        source = self.root / 'source'
        source.mkdir()
        (source / 'sample.txt').write_bytes(b'authoring fixture')
        self.index = publish_build({'font_glyphs.json': b'{"schema":1,"glyphs":{}}',
                                    'opening.json': b'{}', 'assets/data.bin': bytes(range(256))},
                                   self.content, source)
        self.output = self.root / 'output'
        self.sentinel = self.root / 'published/keep.bin'
        self.sentinel.parent.mkdir()
        self.sentinel.write_bytes(b'published output must survive')

    def stage(self, **overrides):
        args = dict(executable=self.exe, content=self.content,
                    destination=self.output, runtime_files=[], revision='fixture',
                    game_settings=self.game_settings, save_repair=self.save_repair)
        args.update(overrides)
        return package_game.package(**args)

    def assert_unpublished(self):
        self.assertFalse(self.output.exists())
        self.assertEqual(self.sentinel.read_bytes(), b'published output must survive')
        self.assertFalse(list(self.root.glob('.tunshi-package-*')))

    def test_selected_inputs_and_every_manifest_hash(self):
        dll = self.root / 'explicit.dll'
        dll.write_bytes(b'explicit fixture DLL')
        license_file = self.root / 'runtime-license.txt'
        license_file.write_bytes(b'explicit runtime notice')
        (self.root / 'unselected.dll').write_bytes(b'do not discover me')
        self.stage(runtime_files=[dll], runtime_licenses=[license_file])
        manifest = json.loads((self.output / 'package-manifest.json').read_text(encoding='utf-8'))
        expected = {row['path'] for row in manifest['files']}
        actual = {p.relative_to(self.output).as_posix()
                  for p in self.output.rglob('*') if p.is_file()}
        self.assertEqual(actual, expected | {'package-manifest.json'})
        self.assertIn('游戏设置.exe', expected)
        self.assertIn('tunshi_save_repair.exe', expected)
        self.assertIn('explicit.dll', expected)
        self.assertIn('licenses/runtime-license.txt', expected)
        self.assertNotIn('unselected.dll', expected)
        self.assertEqual(manifest['resource_pack'], {
            'format': PACK_FORMAT, 'schema': PACK_VERSION, 'source_id': self.index['source_id'],
            'content_id': self.index['content_id']})
        for row in manifest['files']:
            data = (self.output / row['path']).read_bytes()
            self.assertEqual(len(data), row['bytes'])
            self.assertEqual(hashlib.sha256(data).hexdigest(), row['sha256'])
        self.assertEqual(manifest['validation'], 'not performed by packaging')

    def test_missing_inputs_and_missing_font_do_not_publish(self):
        for args in ({'executable': self.root / 'missing.exe'},
                     {'content': self.root / 'missing-content'},
                     {'save_repair': self.root / 'missing-repair.exe'},
                     {'runtime_files': [self.root / 'missing.dll']}):
            with self.subTest(args=args), self.assertRaises((ValueError, OSError)):
                self.stage(**args)
            self.assert_unpublished()
        (self.content / 'font_glyphs.json').unlink()
        with self.assertRaisesRegex(ValueError, 'font_glyphs'):
            self.stage()
        self.assert_unpublished()

    def test_pack_index_rejects_loose_old_and_modified_content(self):
        index = self.content / INDEX_NAME
        original = index.read_bytes()
        data = self.content / 'assets/data.bin'
        payload = data.read_bytes()
        loose = self.content / 'editable.json'
        for path, replacement, message in (
            (index, None, INDEX_NAME),
            (index, json.dumps(self.index | {'schema': 2}).encode(), 'Unsupported resource pack'),
            (loose, b'{}', 'extra:.*editable.json'),
            (data, None, 'missing:.*assets/data.bin'),
            (data, payload[::-1], 'checksum mismatch: assets/data.bin'),
        ):
            with self.subTest(path=path.name, message=message):
                if replacement is None:
                    path.unlink()
                else:
                    path.write_bytes(replacement)
                with self.assertRaisesRegex(ValueError, message):
                    self.stage()
                self.assert_unpublished()
                index.write_bytes(original)
                data.write_bytes(payload)
                loose.unlink(missing_ok=True)

    def test_file_directory_types_and_non_windows_executable(self):
        for args in ({'content': self.exe}, {'executable': self.content}):
            with self.subTest(args=args), self.assertRaises((ValueError, OSError)):
                self.stage(**args)
            self.assert_unpublished()
        for data in (b'\x7fELF', b'MZ', b'MZ' + bytes(150),
                     bytes(self.executable_bytes[:128]) + b'NOPE' + bytes(20)):
            self.exe.write_bytes(data)
            with self.subTest(data=data[:4]), self.assertRaisesRegex(ValueError, 'Windows executable'):
                self.stage()
            self.assert_unpublished()

    def test_runtime_extension_and_case_insensitive_collisions(self):
        text = self.root / 'not-a-dll.txt'
        text.write_bytes(b'not a DLL')
        with self.assertRaisesRegex(ValueError, 'DLL'):
            self.stage(runtime_files=[text])
        dlls = []
        for directory, name in (('one', 'Runtime.dll'), ('two', 'runtime.DLL')):
            folder = self.root / directory
            folder.mkdir()
            dll = folder / name
            dll.write_bytes(b'fixture')
            dlls.append(dll)
        for selected in ([dlls[0], dlls[0]], dlls):
            with self.subTest(selected=selected), self.assertRaisesRegex(ValueError, 'Duplicate'):
                self.stage(runtime_files=selected)
            self.assert_unpublished()

    def test_existing_output_and_input_overlap_preserve_files(self):
        self.output.mkdir()
        keep = self.output / 'keep'
        keep.write_bytes(b'keep')
        with self.assertRaisesRegex(ValueError, 'already exists'):
            self.stage()
        self.assertEqual(keep.read_bytes(), b'keep')
        with self.assertRaisesRegex(ValueError, 'outside compiled content'):
            self.stage(destination=self.content / 'package')
        with self.assertRaisesRegex(ValueError, 'already exists'):
            self.stage(destination=self.root)
        self.assertEqual(self.exe.read_bytes(), self.executable_bytes)

    def test_copy_interruption_leaves_no_package_and_preserves_release(self):
        copy_file = shutil.copyfile
        calls = 0

        def interrupted(source, target):
            nonlocal calls
            calls += 1
            if calls == 3:
                raise OSError('injected copy interruption')
            return copy_file(source, target)

        with patch.object(package_game.shutil, 'copyfile', side_effect=interrupted):
            with self.assertRaisesRegex(OSError, 'copy interruption'):
                self.stage()
        self.assert_unpublished()

    @unittest.skipUnless(os.name == 'nt', 'Windows rename semantics')
    def test_output_created_during_publication_is_preserved(self):
        rename = os.rename

        def competing_output(source, target):
            Path(target).mkdir()
            (Path(target) / 'competing').write_bytes(b'other publisher')
            return rename(source, target)

        with patch.object(package_game.os, 'rename', side_effect=competing_output):
            with self.assertRaises(OSError):
                self.stage()
        self.assertEqual((self.output / 'competing').read_bytes(), b'other publisher')
        self.assertFalse((self.output / 'tunshi_game.exe').exists())
        self.assertFalse(list(self.root.glob('.tunshi-package-*')))

    @unittest.skipUnless(os.name == 'nt', 'Windows junction boundary')
    def test_content_junction_root_and_nested_junction_are_rejected(self):
        link = self.root / 'junction'
        result = subprocess.run(['cmd', '/c', 'mklink', '/J', str(link), str(self.content)],
                                stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        self.assertEqual(result.returncode, 0, result.stderr)
        try:
            with self.assertRaisesRegex(ValueError, 'link/reparse'):
                self.stage(content=link)
        finally:
            os.rmdir(link)
        nested = self.content / 'linked-assets'
        result = subprocess.run(['cmd', '/c', 'mklink', '/J', str(nested), str(self.sentinel.parent)],
                                stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        self.assertEqual(result.returncode, 0, result.stderr)
        try:
            with self.assertRaisesRegex(ValueError, 'link/reparse'):
                self.stage()
        finally:
            os.rmdir(nested)
        self.assert_unpublished()


if __name__ == '__main__':
    unittest.main()
