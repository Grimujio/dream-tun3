"""Share one guarded end-to-end resource build across Python tool tests."""
import atexit
import os
import shutil
import tempfile
from pathlib import Path
from unittest.mock import patch

import resource_build as builder


ROOT = builder.ROOT
_configured_cache = os.environ.get('TUNSHI_RESOURCE_CACHE')
_CACHE_DIRECTORY = (Path(_configured_cache) if _configured_cache
                    else Path(tempfile.mkdtemp(prefix='tunshi-resource-cache-')))
_CACHE_DIRECTORY.mkdir(parents=True, exist_ok=True)
_CACHE = builder.build_cache(ROOT / 'editable_assets', _CACHE_DIRECTORY)
_BUILDS = {}
_ORIGINAL_OPEN = Path.open


def shared_cache():
    return _CACHE


def _guarded_build(source):
    def guard(path, *args, **kwargs):
        if Path(path).resolve().is_relative_to(ROOT / 'content'):
            raise AssertionError('Compiler read runtime baseline')
        return _ORIGINAL_OPEN(path, *args, **kwargs)
    with patch.object(Path, 'open', guard):
        return builder.build(Path(source), _CACHE)


def full_build(source=None):
    """Return a read-only view of one shared full build for this test process."""
    key = str(Path(source or ROOT / 'editable_assets').resolve())
    if key not in _BUILDS:
        _BUILDS[key] = _guarded_build(key)
    return dict(_BUILDS[key])


def _cleanup():
    if not _configured_cache:
        shutil.rmtree(_CACHE_DIRECTORY, ignore_errors=True)


atexit.register(_cleanup)
