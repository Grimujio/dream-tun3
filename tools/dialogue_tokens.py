"""Compile plaintext dialogue and its controls without catalog message slots."""

from unicode_font import register


def compile_tokens(text, glyphs, location='dialogue'):
    if not isinstance(text, str):
        raise ValueError(f'{location}: dialogue text must be a UTF-8 string')
    tokens = []
    added_glyphs = {}
    position = 0
    while position < len(text):
        if text.startswith('[[', position):
            end = text.find(']]', position + 2)
            if end < 0:
                raise ValueError(f'{location}: unterminated dialogue control')
            control = text[position + 2:end]
            if control == 'ink':
                tokens.append({'type': 'ink_toggle'})
            elif control.startswith('speed=') and control[6:].isdigit() and int(control[6:]) <= 255:
                tokens.append({'type': 'speed', 'value': int(control[6:])})
            else:
                raise ValueError(f'{location}: unknown dialogue control: {control}')
            position = end + 2
            continue
        char = text[position]
        if char == '\n':
            tokens.append({'type': 'newline'})
        else:
            tokens.append({'type': 'authored_glyph', 'value': register(char, added_glyphs, f'{location}/text/{position}')})
        position += 1
    if len(tokens) > 65535:
        raise ValueError(f'{location}: too many dialogue tokens')
    controls = 0
    for token in tokens:
        controls = 0 if token['type'] in ('authored_glyph', 'newline') else controls + 1
        if controls > 253:
            raise ValueError(f'{location}: too many consecutive dialogue controls')
    for identity, rows in added_glyphs.items():
        if identity in glyphs and glyphs[identity] != rows:
            raise ValueError(f'{location}: conflicting Unicode glyph {identity}')
    glyphs.update(added_glyphs)
    return tokens
