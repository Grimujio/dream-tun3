"""Compile the text written inside interface and narration tables into glyph cells."""
from unicode_font import register

INTERFACE_SOURCE_SCHEMA = 3
NARRATION_SCHEMA = 1
NARRATION_COLUMNS = 16
NARRATION_CELLS = 144
PANEL_TEXT_LIMIT = 65_535
INTERFACE_TEXT = (('menu', 'labels'), ('shop', 'labels'), ('battle', 'party_names'))
INTERFACE_TEXT_LISTS = (('key_names',), ('cash_names',), ('skill_names',), ('prompts',),
                        ('treasure', 'party_names'))


def glyph_cells(text, glyphs, location):
    """One glyph cell per character, in the order the cells are laid out."""
    if not isinstance(text, str):
        raise ValueError(f'{location}: expected text with one glyph per cell')
    return [register(char, glyphs, f'{location}/{offset}') for offset, char in enumerate(text)]


def panel_glyphs(text, glyphs, location, *, allow_lines=False, minimum=0):
    """Encode display text without deciding how many glyphs a panel can show."""
    if not isinstance(text, str) or len(text) > PANEL_TEXT_LIMIT:
        raise ValueError(f'{location}: expected text within the {PANEL_TEXT_LIMIT}-glyph resource limit')
    result = []
    for offset, char in enumerate(text.ljust(minimum, '　')):
        if char == '\n' and allow_lines:
            result.append(ord(char))
            continue
        if ord(char) < 32 or 127 <= ord(char) <= 159:
            raise ValueError(f'{location}/{offset}: unsupported panel text control')
        result.append(register(char, glyphs, f'{location}/{offset}'))
    return result


def resolve(document, path):
    node = document
    for key in path[:-1]:
        node = node[key]
    return node


def compile_interface_text(document, glyphs):
    if document.get('schema') != INTERFACE_SOURCE_SCHEMA:
        raise ValueError(f'interface.json: expected source interface schema {INTERFACE_SOURCE_SCHEMA}')
    for path in INTERFACE_TEXT:
        location = 'interface.json/' + '/'.join(path)
        node = resolve(document, path)
        node[path[-1]] = glyph_cells(node[path[-1]], glyphs, location)
    for path in INTERFACE_TEXT_LISTS:
        location = 'interface.json/' + '/'.join(path)
        node = resolve(document, path)
        node[path[-1]] = [glyph_cells(row, glyphs, f'{location}/{index}') for index, row in enumerate(node[path[-1]])]
    enemy_names = document['battle']['enemy_names']
    if not isinstance(enemy_names, dict) or not enemy_names:
        raise ValueError('interface.json/battle/enemy_names: expected names by enemy ID')
    for key, row in enemy_names.items():
        location = f'interface.json/battle/enemy_names/{key}'
        if (not key.isascii() or not key.isdecimal() or key.startswith('0') or len(key) > 5
                or int(key) > 65535 or not isinstance(row, str) or len(row) != 3):
            raise ValueError(f'{location}: expected an enemy ID in 1..65535 with three glyphs')
        enemy_names[key] = glyph_cells(row, glyphs, location)
    # The runtime keeps one cash-then-skill table; the authored source keeps the
    # currency labels separate from the skill names.
    cash = document.pop('cash_names')
    document['skill_names'] = cash + document['skill_names']
    return document


def compile_narration(document, glyphs):
    """Each line of a message fills one row of cells; a whitespace character leaves its cell blank."""
    if document.get('schema') != NARRATION_SCHEMA or set(document) != {'schema', 'messages'}:
        raise ValueError(f'narration.json: expected narration schema {NARRATION_SCHEMA} with messages')
    if not isinstance(document['messages'], dict) or not document['messages']:
        raise ValueError('narration.json: messages must be a nonempty table')
    for key, message in document['messages'].items():
        location = f'narration.json/{key}'
        if set(message) != {'interval', 'lines'}:
            raise ValueError(f'{location}: expected interval and lines')
        interval, lines = message['interval'], message['lines']
        if type(interval) is not int or not 1 <= interval <= 256:
            raise ValueError(f'{location}/interval: outside 1..256')
        if not isinstance(lines, list) or not lines:
            raise ValueError(f'{location}/lines: expected at least one row')
        if len(lines) * NARRATION_COLUMNS > NARRATION_CELLS:
            raise ValueError(f'{location}/lines: narration exceeds the authored layout')
        program = [{'op': 'interval', 'frames': interval}]
        for index, line in enumerate(lines):
            width = NARRATION_COLUMNS if index + 1 < len(lines) else None
            if not isinstance(line, str) or not 1 <= len(line) <= NARRATION_COLUMNS or (width and len(line) != width):
                raise ValueError(f'{location}/lines/{index}: expected {width or "the last"} row of {NARRATION_COLUMNS} cells')
            for column, char in enumerate(line):
                if char.isspace():
                    program.append({'op': 'blank'})
                else:
                    program.append({'op': 'glyph', 'glyph': register(char, glyphs, f'{location}/lines/{index}/{column}')})
        message['program'] = program + [{'op': 'end'}]
        del message['lines']
    return document
