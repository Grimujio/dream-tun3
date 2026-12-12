"""Load chapter indexes, their script files and the project's progress vocabulary."""
from dataclasses import dataclass
from pathlib import PurePosixPath

from character_packages import read_source
from story_schema import fields, name
from story_script import symbol, validate_blocks


MANIFEST = 'story/campaign.json'
TABLES = ('characters', 'npcs', 'events', 'dialogues', 'state', 'items', 'conditions',
          'scene_actors', 'battles', 'rewards', 'regions', 'npc_placements', 'resources',
          'conversations', 'entries', 'blocks')
SINGLE = ('actors', 'start', 'world')


@dataclass
class StoryProject:
    manifest: dict
    namespaces: dict
    chapters: dict
    locations: dict
    chapter_packages: dict
    owners: dict
    flags: dict

    @property
    def entry(self):
        return self.namespaces[self.manifest['entry_namespace']]

    def location(self, package, table, key):
        return self.locations.get((package, table, key), self.locations[package])

    def selection(self, chapter):
        package = self.chapter_packages[chapter]
        return tuple({key for key in self.namespaces[package][table]
                      if self.owners[self.location(package, table, key)] == chapter}
                     for table in ('events', 'dialogues'))


def _json_path(path, parent):
    if (not isinstance(path, str) or not path.endswith('.json') or '\\' in path
            or PurePosixPath(path).parent != parent or PurePosixPath(path).as_posix() != path):
        raise ValueError(f'Expected a canonical JSON file in {parent}: {path!r}')
    return path


def load_bindings(source_root, path):
    """Separate author-facing names from the stable keys stored in world saves."""
    source = read_source(source_root, path)
    fields(source, ("schema", "flags"), ("building_parts",))
    flags = source["flags"]
    if type(source["schema"]) is not int or source["schema"] != 2:
        raise ValueError(f"{path}: expected progress vocabulary schema 2")
    if not isinstance(flags, dict) or not flags:
        raise ValueError(f"{path}: expected named progress flags")
    for alias, key in flags.items():
        symbol(alias)
        name(key)
    if len(set(flags.values())) != len(flags):
        raise ValueError(f"{path}: duplicate persistent progress key")
    parts = source.get("building_parts", {})
    if not isinstance(parts, dict):
        raise ValueError(f"{path}: expected named building parts")
    seen = set()
    for alias, target in parts.items():
        symbol(alias)
        fields(target, ("building", "part"))
        key = name(target["building"]), name(target["part"])
        if key in seen:
            raise ValueError(f"{path}: duplicate building part {alias}")
        seen.add(key)
    return source


def load_chapters(source):
    manifest = read_source(source, MANIFEST)
    try:
        fields(manifest, ('schema', 'entry_namespace', 'chapters', 'npc_scenes', 'npc_dialogues',
                          'bindings', 'map_progress'))
        if type(manifest['schema']) is not int or manifest['schema'] != 5:
            raise ValueError('Expected chapter manifest schema 5')
        entry = symbol(manifest['entry_namespace'])
        paths = manifest['chapters']
        if not isinstance(paths, list) or not paths:
            raise ValueError('Expected story chapter paths')
    except (KeyError, TypeError, ValueError) as error:
        raise ValueError(f'{MANIFEST}: {error}') from error
    bindings = load_bindings(source, manifest['bindings'])
    project = StoryProject(manifest, {}, {}, {}, {}, {}, bindings['flags'])

    def merge(document, path, chapter, package):
        if path in project.owners:
            raise ValueError(f'Duplicate script path: {path}')
        project.owners[path] = chapter
        namespace = project.namespaces[package]
        for table in TABLES:
            if table not in document:
                continue
            rows = document[table]
            if not isinstance(rows, dict):
                raise ValueError(f'{table}: expected a named table')
            if table == 'blocks':
                validate_blocks(rows)
            destination = namespace.setdefault(table, {})
            for key, value in rows.items():
                if table in ('events', 'dialogues', 'battles', 'regions'):
                    symbol(key)
                if key in destination:
                    previous = project.location(package, table, key)
                    raise ValueError(f'{table}/{key}: duplicate declaration in {previous}')
                destination[key] = value
                project.locations[(package, table, key)] = path
        for key in SINGLE:
            if key in document:
                if key in namespace:
                    raise ValueError(f'{key}: declared twice in namespace {package}')
                if package != entry:
                    raise ValueError(f'{key}: only the entry namespace declares world settings')
                namespace[key] = document[key]
                project.locations[package] = path
        triggers = document.get('triggers', [])
        if not isinstance(triggers, list):
            raise ValueError('triggers: expected a list')
        namespace['triggers'].extend(triggers)

    for path in paths:
        try:
            _json_path(path, PurePosixPath('story/chapters'))
            document = read_source(source, path)
            fields(document, ('schema', 'chapter', 'package'), (*TABLES, *SINGLE, 'triggers', 'scripts'))
            if type(document['schema']) is not int or document['schema'] != 3:
                raise ValueError('Expected chapter schema 3')
            chapter, package = name(document['chapter']), symbol(document['package'])
            if chapter in project.chapters:
                raise ValueError(f'Duplicate chapter {chapter}')
            project.chapters[chapter] = path
            project.chapter_packages[chapter] = package
            if package not in project.namespaces:
                project.namespaces[package] = {'package': package, 'events': {}, 'dialogues': {},
                                               'characters': {}, 'triggers': [],
                                               'building_parts': bindings.get('building_parts', {})}
                project.locations[package] = path
            merge(document, path, chapter, package)
            scripts = document.get('scripts', [])
            if not isinstance(scripts, list):
                raise ValueError('scripts: expected filenames')
            directory = PurePosixPath(path).with_suffix('')
            for filename in scripts:
                _json_path(filename, PurePosixPath('.'))
                script = str(directory / filename)
                try:
                    body = read_source(source, script)
                    fields(body, ('events',), ('dialogues', 'conditions', 'blocks', 'triggers'))
                    merge(body, script, chapter, package)
                except (KeyError, OSError, TypeError, ValueError) as error:
                    raise ValueError(f'{script}: {error}') from error
        except (KeyError, OSError, TypeError, ValueError) as error:
            raise ValueError(f'{path}: {error}') from error
    if entry not in project.namespaces:
        raise ValueError(f'{MANIFEST}/entry_namespace: unknown namespace {entry}')
    return project
