"""Compile authoritative plaintext and controls using the bundled Unicode font."""
import copy
from pathlib import Path
from resource_pipeline import ROOT, read_json, safe
from unicode_font import register


def compile_text_stream(path, source, *, glyphs=None):
    document = read_json(path)
    if document.get('schema') != 2 or set(document) != {'schema', 'name', 'shape', 'parts'}:
        raise ValueError(f'{path}: expected plaintext source schema 2')
    shape = document['shape']
    if shape not in ('tokens', 'cells', 'narration'):
        raise ValueError(f'{path}: unknown text shape')
    if not isinstance(document['parts'], list):
        raise ValueError(f'{path}: text parts must be a list')
    result = []
    for index, part in enumerate(document['parts']):
        location = f'{path}/parts/{index}'
        if isinstance(part, dict) and set(part) == {'text'}:
            if not isinstance(part['text'], str):
                raise ValueError(f'{location}: expected plaintext')
            for offset, char in enumerate(part['text']):
                if char == chr(10) and shape == 'tokens':
                    result.append({'type': 'newline'})
                    continue
                identity = register(char, glyphs, f'{location}/text/{offset}')
                if shape == 'cells':
                    result.append(identity)
                elif shape == 'tokens':
                    result.append({'type': 'authored_glyph', 'value': identity})
                else:
                    result.append({'op': 'glyph', 'glyph': identity})
        elif shape == 'cells' and part == {'empty': True}:
            result.append(0)
        elif isinstance(part, dict) and set(part) == {'control'}:
            control = part['control']
            allowed = {'newline', 'ink_toggle', 'speed'} if shape == 'tokens' else {'blank', 'end', 'rate'}
            if shape == 'cells' or not isinstance(control, dict) or control.get('type', control.get('op')) not in allowed:
                raise ValueError(f'{location}: unsupported text control')
            result.append(copy.deepcopy(control))
        else:
            raise ValueError(f'{location}: expected text, control or empty cell')
    return result


def hydrate_text(value, source, glyphs=None):
    if isinstance(value, dict):
        if set(value) == {'tile_words'}:
            from resource_pipeline import encode_cell
            return [encode_cell(cell) for cell in value['tile_words']]
        if set(value) == {'text_source'}:
            return compile_text_stream(safe(source / 'text_sources', value['text_source']), source, glyphs=glyphs)
        return {key: hydrate_text(child, source, glyphs) for key, child in value.items()}
    if isinstance(value, list):
        return [hydrate_text(child, source, glyphs) for child in value]
    return value


if __name__ == '__main__':
    import argparse
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('command', choices=['list', 'show'])
    parser.add_argument('--contains', default='')
    parser.add_argument('--name')
    parser.add_argument('--source', type=Path, default=ROOT/'editable_assets')
    args = parser.parse_args()
    for entry in read_json(args.source/'text_sources/manifest.json')['streams']:
        if args.contains not in entry['name'] or (args.name and args.name != entry['name']):
            continue
        print(entry['name'])
        if args.command == 'show':
            print(''.join(part.get('text', '') for part in read_json(args.source/'text_sources'/entry['source'])['parts']))
