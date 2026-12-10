"""Reuse deterministic resource compiler outputs from a build directory."""
import json
import tempfile
from pathlib import Path
from zipfile import BadZipFile, ZipFile, ZIP_STORED

from resource_pipeline import atomic_rename


CACHE_FORMAT = 2
INDEX_NAME = '__index__.json'


def _decode_object(tag, data):
    if tag == 'scene':
        from editable_assets import SceneAsset
        return SceneAsset.from_cache_bytes(data)
    raise ValueError(f'Unknown cached object type: {tag}')


class ResourceCache:
    def __init__(self, directory, inputs, compiler, fingerprint):
        self.directory = directory
        self.inputs = inputs
        self.compiler = compiler
        self.fingerprint = fingerprint

    def _key(self, **identity):
        return self.fingerprint({'format': CACHE_FORMAT, 'compiler': self.compiler, **identity})

    def _select(self, roots):
        return {name: value for name, value in self.inputs.items()
                if any(name == root or name.startswith(root + '/') for root in roots)}

    def convert(self, category, roots, read):
        key = self._key(kind=category, inputs=self._select(roots))
        output = self.directory / (category + '.zip')
        try:
            with ZipFile(output) as stored:
                if stored.comment == key.encode('ascii'):
                    entries = [(entry.filename.split('/', 1), stored.read(entry)) for entry in stored.infolist()]
                    print(f'resources: reuse {category}', flush=True)
                    return [(name, json.loads(data) if container == 'documents' else data)
                            for (container, name), data in entries]
        except (FileNotFoundError, BadZipFile, ValueError):
            pass

        print(f'resources: compile {category}', flush=True)
        resources = list(read())
        self.directory.mkdir(parents=True, exist_ok=True)
        staging = self._staging(category)
        try:
            with ZipFile(staging, 'w', compression=ZIP_STORED) as stored:
                stored.comment = key.encode('ascii')
                for name, value in resources:
                    container, data = self._pack(value)
                    stored.writestr(container + '/' + name, data)
            atomic_rename(staging, output, replace=True)
        finally:
            staging.unlink(missing_ok=True)
        return resources

    def convert_units(self, category, units):
        """Compile only units whose own input fingerprint changed.

        Each unit is ``(identity, roots, read)``. The cache index stores one
        content key per unit, so editing one scene never reopens another
        scene's PNG or JSON inputs.
        """
        units = list(units)
        keys = {unit: self._key(kind=category, unit=unit, inputs=self._select(roots))
                for unit, roots, _ in units}
        output = self.directory / (category + '.zip')
        index = {'schema': 1, 'units': {}}
        results = {}
        stale = []
        stored = None
        try:
            stored = ZipFile(output)
            document = json.loads(stored.read(INDEX_NAME))
            if document.get('schema') != 1 or not isinstance(document.get('units'), dict):
                raise ValueError('Unsupported unit cache index')
            index = document
        except (FileNotFoundError, BadZipFile, KeyError, ValueError, json.JSONDecodeError):
            if stored is not None:
                stored.close()
            stored = None

        for unit, _, read in units:
            entry = index['units'].get(unit)
            if stored is not None and entry and entry.get('key') == keys[unit]:
                prefix = entry.get('path', '') + '/'
                resources = []
                for item in stored.infolist():
                    if item.filename.startswith(prefix):
                        relative = item.filename[len(prefix):]
                        if relative.startswith('objects/'):
                            tag, name = relative[len('objects/'):].split('/', 1)
                            container = 'objects/' + tag
                        else:
                            container, name = relative.split('/', 1)
                        resources.append((name, self._unpack(container, stored.read(item))))
                results[unit] = resources
            else:
                stale.append(unit)

        if stale:
            print(f'resources: compile {category} ({len(stale)}/{len(units)} units)', flush=True)
            for unit, _, read in units:
                if unit in results:
                    continue
                results[unit] = list(read())
            self.directory.mkdir(parents=True, exist_ok=True)
            staging = self._staging(category)
            try:
                with ZipFile(staging, 'w', compression=ZIP_STORED) as written:
                    previous = {unit: entry.get('path') for unit, entry in index['units'].items()}
                    for position, (unit, _, _) in enumerate(units):
                        path = f'u/{position}'
                        index['units'][unit] = {'key': keys[unit], 'path': path}
                        resources = results[unit]
                        if unit not in stale and stored is not None and previous.get(unit):
                            prefix = previous[unit] + '/'
                            for item in stored.infolist():
                                if item.filename.startswith(prefix):
                                    written.writestr(path + '/' + item.filename[len(prefix):], stored.read(item))
                        else:
                            for name, value in resources:
                                container, data = self._pack(value)
                                written.writestr(path + '/' + container + '/' + name, data)
                    written.writestr(INDEX_NAME, json.dumps(index, sort_keys=True).encode('utf-8'))
                if stored is not None:
                    stored.close()
                    stored = None
                atomic_rename(staging, output, replace=True)
            finally:
                staging.unlink(missing_ok=True)
                if stored is not None:
                    stored.close()
        elif stored is not None:
            stored.close()
            print(f'resources: reuse {category} ({len(units)} units)', flush=True)
        return [(name, value) for unit, _, _ in units for name, value in results[unit]]

    def load_build(self):
        output = self.directory / 'build.zip'
        key = self._key(kind='build', inputs=self.inputs)
        try:
            with ZipFile(output) as stored:
                if stored.comment != key.encode('ascii'):
                    return None
                print('resources: reuse complete build bundle', flush=True)
                return {item.filename[len('files/'):]: stored.read(item)
                        for item in stored.infolist() if item.filename.startswith('files/')}
        except (FileNotFoundError, BadZipFile, ValueError):
            return None

    def save_build(self, files):
        key = self._key(kind='build', inputs=self.inputs)
        self.directory.mkdir(parents=True, exist_ok=True)
        staging = self._staging('build')
        try:
            with ZipFile(staging, 'w', compression=ZIP_STORED) as stored:
                stored.comment = key.encode('ascii')
                for name, data in sorted(files.items()):
                    stored.writestr('files/' + name, data)
            atomic_rename(staging, self.directory / 'build.zip', replace=True)
        finally:
            staging.unlink(missing_ok=True)

    def _staging(self, label):
        handle = tempfile.NamedTemporaryFile(dir=self.directory, prefix=label + '-', delete=False)
        handle.close()
        return Path(handle.name)

    @staticmethod
    def _pack(value):
        if isinstance(value, dict):
            return 'documents', json.dumps(value, ensure_ascii=False).encode('utf-8')
        if isinstance(value, (bytes, bytearray)):
            return 'files', bytes(value)
        if hasattr(value, 'cache_bytes') and type(value).__name__ == 'SceneAsset':
            return 'objects/scene', value.cache_bytes()
        raise TypeError(f'Unsupported cached resource type: {type(value).__name__}')

    @staticmethod
    def _unpack(container, data):
        if container == 'documents':
            return json.loads(data)
        if container == 'files':
            return data
        if container.startswith('objects/'):
            return _decode_object(container.split('/', 1)[1], data)
        raise ValueError(f'Unknown cache container: {container}')
