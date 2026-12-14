"""Install/rollback contract checks, including actual Windows junction entries."""
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
import resource_build as builder
from resource_pipeline import atomic_rename,read_json,write_json
from resource_pack import PACK_VERSION


def junction(link,target):
    subprocess.run(['cmd','/c','mklink','/J',str(link),str(target)],check=True,
                   capture_output=True,creationflags=getattr(subprocess,'CREATE_NO_WINDOW',0))


class InstallContractTests(unittest.TestCase):
    def build(self,root):
        source=root/'source';source.mkdir();(source/'sample.txt').write_text('input')
        output=root/'build';manifest=builder.write_build({'sample.json':b'{}'},output,source)
        write_json(output/'build-manifest.json',manifest)
        return output

    def test_compile_publishes_only_complete_builds(self):
        with tempfile.TemporaryDirectory() as folder:
            root=Path(folder);source=root/'source';source.mkdir();(source/'input.txt').write_text('input')
            output=root/'resources';output.mkdir()
            manifest=builder.publish_build({'sample.json':b'{}'},output,source)
            self.assertEqual(read_json(output/'build-manifest.json'),manifest)
            self.assertEqual((output/'sample.json').read_bytes(),b'{}')
            failed=root/'failed'
            def interrupt(files,staging,build_source,**kwargs):
                (staging/'partial.json').write_text('partial')
                raise OSError('interrupted')
            with patch.object(builder,'write_build',side_effect=interrupt):
                with self.assertRaisesRegex(OSError,'interrupted'):
                    builder.publish_build({'sample.json':b'{}'},failed,source)
            self.assertFalse(failed.exists())
            self.assertFalse(list(root.glob('failed.staging-*')))

    def test_rebuild_restores_previous_output_if_publish_rename_fails(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            output = self.build(root)
            previous = (output/'build-manifest.json').read_bytes()
            rename = Path.rename

            def interrupt(staging, target):
                if staging.name.startswith(output.name+'.staging-'):
                    raise OSError('publication interrupted')
                return rename(staging, target)

            with patch.object(Path, 'rename', interrupt):
                with self.assertRaisesRegex(OSError, 'publication interrupted'):
                    builder.publish_build({'replacement.json': b'{}'}, output, root/'source')
            self.assertEqual((output/'build-manifest.json').read_bytes(), previous)
            self.assertEqual((output/'sample.json').read_bytes(), b'{}')
            self.assertFalse((output/'replacement.json').exists())
            self.assertFalse(list(root.glob('build.staging-*')))
            self.assertFalse(list(root.glob('build.replaced-*')))

            builder.publish_build({'replacement.json': b'{}'}, output, root/'source')
            self.assertEqual((output/'replacement.json').read_bytes(), b'{}')
            self.assertFalse((output/'sample.json').exists())

    def test_transient_sharing_violation_is_retried(self):
        with tempfile.TemporaryDirectory() as folder:
            root=Path(folder);staging=root/'staging';staging.mkdir()
            (staging/'sample.txt').write_text('staged');target=root/'target'
            rename=Path.rename
            attempts=[]
            def transient(self,destination):
                attempts.append(destination)
                if len(attempts)==1:raise PermissionError('access denied')
                return rename(self,destination)
            with patch.object(Path,'rename',transient):
                atomic_rename(staging,target)
            self.assertEqual(len(attempts),2)
            self.assertEqual((target/'sample.txt').read_text(),'staged')

    def test_scanner_hold_of_several_seconds_is_retried(self):
        with tempfile.TemporaryDirectory() as folder:
            root=Path(folder);staging=root/'staging';staging.mkdir()
            (staging/'sample.txt').write_text('staged');target=root/'target'
            rename=Path.replace
            attempts=[]
            def held(self,destination):
                attempts.append(destination)
                if len(attempts)<=120:raise PermissionError('access denied')
                return rename(self,destination)
            with patch.object(Path,'replace',held),patch('resource_pipeline.time.sleep'):
                atomic_rename(staging,target,replace=True)
            self.assertEqual(len(attempts),121)
            self.assertEqual((target/'sample.txt').read_text(),'staged')

    def test_lasting_denial_is_reported(self):
        with tempfile.TemporaryDirectory() as folder:
            root=Path(folder);staging=root/'staging';staging.mkdir()
            (staging/'sample.txt').write_text('staged');target=root/'target'
            attempts=[]
            def denied(self,destination):
                attempts.append(destination)
                raise PermissionError('access denied')
            with patch.object(Path,'rename',denied),patch('resource_pipeline.time.sleep'):
                with self.assertRaises(PermissionError):
                    atomic_rename(staging,target)
            self.assertGreater(len(attempts),120)
            self.assertFalse(target.exists())

    def test_manifest_identifies_source_and_rejects_changed_file_list(self):
        with tempfile.TemporaryDirectory() as folder:
            root=Path(folder);build=self.build(root)
            manifest=read_json(build/'build-manifest.json')
            self.assertEqual(manifest['schema'],PACK_VERSION)
            self.assertIn('sample.txt',manifest['inputs'])
            self.assertEqual(set(manifest['files']),{'sample.json'})
            manifest['files']['sample.json']['bytes']=999
            write_json(build/'build-manifest.json',manifest)
            with self.assertRaisesRegex(ValueError,'manifest identity'):
                builder.install(build,root/'content')
            self.assertFalse((root/'content').exists())

    def test_first_install_can_restore_original_absence(self):
        with tempfile.TemporaryDirectory() as folder:
            root=Path(folder);target=root/'content';receipt=builder.install(self.build(root),target)
            self.assertEqual(read_json(target/'build-manifest.json')['schema'],PACK_VERSION)
            self.assertEqual((target/'build-manifest.json').read_bytes(),(root/'build/build-manifest.json').read_bytes())
            withdrawn=builder.rollback(receipt)
            self.assertFalse(target.exists());self.assertEqual((withdrawn/'sample.json').read_bytes(),b'{}')

    def test_receipt_publish_failure_restores_old_content_and_receipt(self):
        with tempfile.TemporaryDirectory() as folder:
            root=Path(folder);target=root/'content';target.mkdir();(target/'old.txt').write_text('keep')
            receipt=root/'content.install-receipt.json';receipt.write_text('old receipt')
            with patch.object(builder.os,'replace',side_effect=PermissionError('publication denied')):
                with self.assertRaises(PermissionError):builder.install(self.build(root),target)
            self.assertEqual((target/'old.txt').read_text(),'keep');self.assertEqual(receipt.read_text(),'old receipt')

    def test_receipt_from_another_location_is_rejected(self):
        with tempfile.TemporaryDirectory() as folder:
            root=Path(folder);target=root/'content';receipt=builder.install(self.build(root),target)
            forged=root/'another.json';forged.write_bytes(receipt.read_bytes())
            with self.assertRaisesRegex(ValueError,'does not belong'):builder.rollback(forged)
            self.assertEqual((target/'sample.json').read_bytes(),b'{}')

    def test_symbolic_link_is_not_hidden_by_resolve(self):
        with tempfile.TemporaryDirectory() as folder:
            root=Path(folder);real=root/'real';real.mkdir();(real/'keep').write_text('keep');link=root/'content'
            try:link.symlink_to(real,target_is_directory=True)
            except OSError as error:self.skipTest(f'symbolic-link creation unavailable: {error}')
            with self.assertRaisesRegex(ValueError,'symbolic link or junction'):builder.install(self.build(root),link)
            self.assertEqual((real/'keep').read_text(),'keep');self.assertTrue(link.is_symlink())

    @unittest.skipUnless(os.name=='nt','Windows junction contract')
    def test_install_rejects_actual_windows_junction(self):
        with tempfile.TemporaryDirectory() as folder:
            root=Path(folder);real=root/'real';real.mkdir();(real/'keep').write_text('keep');link=root/'content';junction(link,real)
            with self.assertRaisesRegex(ValueError,'symbolic link or junction'):builder.install(self.build(root),link)
            self.assertEqual((real/'keep').read_text(),'keep')

    @unittest.skipUnless(os.name=='nt','Windows junction contract')
    def test_rollback_rejects_junction_target_without_touching_destination(self):
        with tempfile.TemporaryDirectory() as folder:
            root=Path(folder);target=root/'content';receipt=builder.install(self.build(root),target);target.rename(root/'installed')
            real=root/'other';real.mkdir();(real/'keep').write_text('keep');junction(target,real)
            with self.assertRaisesRegex(ValueError,'symbolic link or junction'):builder.rollback(receipt)
            self.assertEqual((real/'keep').read_text(),'keep');self.assertEqual((root/'installed/sample.json').read_bytes(),b'{}')

    @unittest.skipUnless(os.name=='nt','Windows junction contract')
    def test_rollback_rejects_junction_backup(self):
        with tempfile.TemporaryDirectory() as folder:
            root=Path(folder);target=root/'content';target.mkdir();(target/'old').write_text('keep');receipt=builder.install(self.build(root),target)
            backup=Path(read_json(receipt)['backup']);backup.rename(root/'old-backup');real=root/'other';real.mkdir();(real/'keep').write_text('other');junction(backup,real)
            with self.assertRaisesRegex(ValueError,'symbolic link or junction'):builder.rollback(receipt)
            self.assertEqual((target/'sample.json').read_bytes(),b'{}');self.assertEqual((real/'keep').read_text(),'other');self.assertEqual((root/'old-backup/old').read_text(),'keep')


if __name__=='__main__':unittest.main()
