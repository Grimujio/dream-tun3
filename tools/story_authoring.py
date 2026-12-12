"""Find or show authored events, dialogue, and progress rules without editing source."""

import argparse
from collections import defaultdict
import json
from pathlib import Path
import sys

from character_packages import read_source
from story_chapters import load_chapters
from story_script import actions


ROOT = Path(__file__).resolve().parents[1]
BRANCHES = ('yes', 'no', 'success', 'failure', 'victory', 'defeat')
BRANCH_TABLES = ('branch_facing', 'branch_flag_count')


def compact(value):
    return json.dumps(value, ensure_ascii=False, separators=(',', ':'))


def dialogue_sites(definition, path):
    turns = definition['segments'] if isinstance(definition, dict) else definition
    for index, turn in enumerate(turns):
        yield f'{path}[{index}]', compact(turn)
    if isinstance(definition, dict):
        for index, variant in enumerate(definition.get('variants', [])):
            variant_path = f'{path}.variants[{index}]'
            yield variant_path, compact({key: value for key, value in variant.items() if key != 'turns'})
            yield from dialogue_sites(variant['turns'], variant_path + '.turns')


def condition_sites(condition, conditions, path, seen=frozenset()):
    if isinstance(condition, str) and condition in conditions and condition not in seen:
        expression = conditions[condition]
        yield path + '/' + condition, compact(expression)
        yield from condition_sites(expression, conditions, path, seen | {condition})
    elif isinstance(condition, dict):
        for key, value in condition.items():
            if key in ('all', 'any'):
                for child in value:
                    yield from condition_sites(child, conditions, path, seen)
            elif key == 'not':
                yield from condition_sites(value, conditions, path, seen)


def step_sites(rows, path, project, namespace):
    package = namespace['package']
    for index, row in enumerate(rows):
        location = f'{path}[{index}]'
        if 'use' in row:
            block = row['use']
            file = project.location(package, 'blocks', block)
            yield location + '/use', f'{compact(row)} ({file})'
            expanded = list(actions([row], namespace.get('blocks', {})))
            yield from step_sites(expanded, f'{location}/{block}', project, namespace)
            continue

        details = row.copy()
        nested = []
        for field in BRANCHES:
            if isinstance(row.get(field), list):
                nested.append((field, details.pop(field)))
        if row.get('op') in BRANCH_TABLES:
            details['targets'] = {}
            for case, target in row['targets'].items():
                if isinstance(target, list):
                    nested.append((f'targets.{case}', target))
                else:
                    details['targets'][case] = target
        dialogue = details.get('dialogue')
        if isinstance(dialogue, (dict, list)):
            del details['dialogue']
        yield location, compact(details)
        if 'when' in row:
            yield from condition_sites(row['when'], namespace.get('conditions', {}), location + '.when')
        if isinstance(dialogue, str) and dialogue in namespace['dialogues']:
            file = project.location(package, 'dialogues', dialogue)
            yield from dialogue_sites(namespace['dialogues'][dialogue], f'{location}.dialogue/{dialogue} ({file})')
        elif isinstance(dialogue, (dict, list)):
            yield from dialogue_sites(dialogue, location + '.dialogue')
        for branch, steps in nested:
            yield f'{location}.{branch}', f'{len(steps)} steps'
            yield from step_sites(steps, f'{location}.{branch}', project, namespace)


def progress_sites(source, project):
    path = project.manifest['map_progress']
    document = read_source(source, path)
    references = defaultdict(list)
    passages = []
    for area, rules in document['maps'].items():
        for index, rule in enumerate(rules):
            location = f'{path}/maps/{area}[{index}]'
            site = location, compact(rule)
            target = (rule.get('trigger') or {}).get('target')
            if isinstance(target, str):
                references['/'.join(target.split('/', 2)[:2])].append(site)
            else:
                passages.append(site)
    return references, passages


def search(source, project, query):
    query = query.casefold()

    def display(title, details):
        matches = []
        for path, value in details:
            position = value.casefold().find(query)
            if query and (position >= 0 or query in path.casefold()):
                start = max(0, position - 32)
                excerpt = ('…' if start else '') + value[start:start + 160]
                if start + 160 < len(value):
                    excerpt += '…'
                matches.append(f'  {path}: {excerpt}')
        if query in title.casefold() or matches:
            print(title)
            for match in matches[:3]:
                print(match)
            if len(matches) > 3:
                print(f'  … {len(matches) - 3} more matches')

    def declared(namespace, table, alias):
        package = namespace['package']
        path = project.location(package, table, alias)
        return f'{package}/{alias} [{project.owners[path]} · {path}]'

    progress, passages = progress_sites(source, project)
    for namespace in project.namespaces.values():
        for alias, event in namespace['events'].items():
            key = f'{namespace["package"]}/{alias}'
            details = [('title', event['title'])] if 'title' in event else []
            details.extend((f'tiles[{index}]', compact(tile)) for index, tile in enumerate(event.get('tiles', [])))
            details.extend(progress.get(key, ()))
            details.extend(step_sites(event['steps'], 'steps', project, namespace))
            display(declared(namespace, 'events', alias) + f' ({len(event["steps"])} top-level steps)', details)
        for table in ('dialogues', 'conversations'):
            for alias, definition in namespace.get(table, {}).items():
                display(f'{table}: ' + declared(namespace, table, alias), dialogue_sites(definition, table))

    for path, passage in passages:
        display(path, [('rule', passage)])
    flags_path = project.manifest['bindings']
    for alias, key in project.flags.items():
        display(f'flag {alias} [{flags_path}]', [('persistent key', key)])
    for alias, binding in read_source(source, flags_path).get('building_parts', {}).items():
        display(f'part {alias} [{flags_path}]', [('building part', compact(binding))])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('command', choices=['search', 'show'])
    parser.add_argument('--source', type=Path, default=ROOT / 'editable_assets')
    parser.add_argument('--contains', default='')
    parser.add_argument('--event', help='Event name, optionally prefixed by its package and /')
    args = parser.parse_args()
    if hasattr(sys.stdout, 'reconfigure'):
        sys.stdout.reconfigure(encoding='utf-8')
    project = load_chapters(args.source)
    if args.command == 'search':
        search(args.source, project, args.contains)
        return
    if not args.event:
        parser.error('show requires --event')
    if '/' in args.event:
        package, alias = args.event.split('/', 1)
    else:
        package, alias = project.manifest['entry_namespace'], args.event
    event = project.namespaces.get(package, {}).get('events', {}).get(alias)
    if event is None:
        parser.error('Unknown named event: ' + args.event)
    path = project.location(package, 'events', alias)
    print(json.dumps({'event': f'{package}/{alias}', 'chapter': project.owners[path], 'source': path,
                      'definition': event}, ensure_ascii=False, indent=2))


if __name__ == '__main__':
    main()
