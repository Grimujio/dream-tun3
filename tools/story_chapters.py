"""Read and link a project of named story chapters."""
from dataclasses import dataclass
from pathlib import PurePosixPath
from character_packages import read_source
from event_symbols import EventSymbols
from story_schema import fields, name


MANIFEST = 'story/campaign.json'
TABLES = ('characters', 'npcs', 'maps', 'events', 'dialogues', 'state', 'items', 'conditions',
          'scene_actors', 'battles', 'rewards', 'regions', 'npc_placements', 'resources',
          'conversations', 'entries', 'symbols')
SINGLE = ('actors', 'start', 'world')


@dataclass
class StoryProject:
    manifest: dict
    namespaces: dict
    chapters: dict
    locations: dict
    chapter_packages: dict

    @property
    def entry(self):
        return self.namespaces[self.manifest['entry_namespace']]

    def location(self, package, table, key):
        return self.locations.get((package, table, key), self.locations[package])


def load_chapters(source):
    manifest = read_source(source, MANIFEST)
    try:
        fields(manifest, ('schema', 'entry_namespace', 'chapters', 'npc_scenes', 'npc_dialogues',
                          'flags', 'map_progress'),
               ('map_triggers',))
        if type(manifest['schema']) is not int or manifest['schema'] != 4:
            raise ValueError('Expected chapter manifest schema 4')
        entry = name(manifest['entry_namespace'])
        paths = manifest['chapters']
        if not isinstance(paths, list) or not 1 <= len(paths) <= 256:
            raise ValueError('Expected 1..256 story chapter paths')
    except (KeyError, TypeError, ValueError) as error:
        raise ValueError(f'{MANIFEST}: {error}') from error
    namespaces, chapters, locations, chapter_packages = {}, {}, {}, {}
    for path in paths:
        try:
            if not isinstance(path, str) or not path.startswith('story/chapters/') or PurePosixPath(path).as_posix() != path or '..' in PurePosixPath(path).parts or not path.endswith('.json'):
                raise ValueError('Expected a canonical JSON path below story/chapters/')
            document = read_source(source, path)
            fields(document, ('schema', 'chapter', 'package'), (*TABLES, *SINGLE, 'triggers'))
            if type(document['schema']) is not int or document['schema'] != 1:
                raise ValueError('Expected chapter schema 1')
            chapter, package = name(document['chapter']), name(document['package'])
            if chapter in chapters or path in chapters.values():
                raise ValueError(f'Duplicate chapter {chapter}')
            chapters[chapter] = path
            chapter_packages[chapter] = package
            if package not in namespaces:
                namespaces[package] = {'package': package, 'events': {}, 'dialogues': {},
                                       'characters': {}, 'maps': {}, 'triggers': []}
                locations[package] = path
            namespace = namespaces[package]
            for table in TABLES:
                if table not in document:
                    continue
                rows = document[table]
                if not isinstance(rows, dict):
                    raise ValueError(f'{table}: expected a named table')
                destination = namespace.setdefault(table, {})
                for key, value in rows.items():
                    if key in destination:
                        raise ValueError(f'{table}/{key}: duplicate declaration in {locations[(package, table, key)]}')
                    destination[key] = value
                    locations[(package, table, key)] = path
            for key in SINGLE:
                if key in document:
                    if key in namespace:
                        raise ValueError(f'{key}: declared twice in namespace {package}')
                    if package != entry:
                        raise ValueError(f'{key}: only the entry namespace declares world settings')
                    namespace[key] = document[key]
                    locations[package] = path
            triggers = document.get('triggers', [])
            if not isinstance(triggers, list):
                raise ValueError('triggers: expected a list')
            namespace['triggers'].extend(triggers)
            if document.get('events'):
                EventSymbols(package, document['events'])
        except (KeyError, OSError, TypeError, ValueError) as error:
            raise ValueError(f'{path}: {error}') from error
    if entry not in namespaces:
        raise ValueError(f'{MANIFEST}/entry_namespace: unknown namespace {entry}')
    return StoryProject(manifest, namespaces, chapters, locations, chapter_packages)
