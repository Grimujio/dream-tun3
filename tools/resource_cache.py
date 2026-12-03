"""Reuse resource compiler outputs by source category in a build directory."""
import json
import tempfile
from pathlib import Path
from zipfile import BadZipFile, ZipFile

from resource_pipeline import atomic_rename


class ResourceCache:
    def __init__(self, directory, inputs, compiler, fingerprint):
        self.directory = directory
        self.inputs = inputs
        self.compiler = compiler
        self.fingerprint = fingerprint

    def convert(self, category, roots, read):
        selected = {name: value for name, value in self.inputs.items()
                    if any(name == root or name.startswith(root + '/') for root in roots)}
        key = self.fingerprint({'compiler': self.compiler, 'inputs': selected})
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
        with tempfile.NamedTemporaryFile(dir=self.directory, prefix=category+'-', delete=False) as handle:
            staging = Path(handle.name)
        try:
            with ZipFile(staging, 'w') as stored:
                stored.comment = key.encode('ascii')
                for name, value in resources:
                    if isinstance(value, dict):
                        stored.writestr('documents/' + name, json.dumps(value, ensure_ascii=False).encode('utf-8'))
                    else:
                        stored.writestr('files/' + name, value)
            atomic_rename(staging, output, replace=True)
        finally:
            staging.unlink(missing_ok=True)
        return resources
