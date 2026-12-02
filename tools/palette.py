"""Display palette helpers.

Editable tables write colors as RGB triples. The runtime renders 9-bit color
(three bits per channel), so a compiled table stores each triple as one word.
Every channel must already be one of the eight displayable levels.
"""

CHANNELS = (0, 36, 73, 109, 146, 182, 219, 255)
_LEVELS = {channel: level for level, channel in enumerate(CHANNELS)}


def rgb(word):
    def channel(level):
        return (level << 5) | (level << 2) | (level >> 1)
    return [channel((word >> 1) & 7), channel((word >> 5) & 7), channel((word >> 9) & 7)]


def word(color, location):
    if not isinstance(color, list) or len(color) != 3 or any(type(channel) is not int for channel in color):
        raise ValueError(f'{location}: expected an [r, g, b] color')
    result = 0
    for shift, channel in zip((1, 5, 9), color):
        level = _LEVELS.get(channel)
        if level is None:
            raise ValueError(f'{location}: channel value {channel} is not one of {CHANNELS}')
        result |= level << shift
    return result


def pack(value, location):
    """Pack a color, a list of colors or a mapping of element name to colors."""
    if isinstance(value, dict):
        return {key: [word(color, f'{location}/{key}/{index}') for index, color in enumerate(colors)]
                for key, colors in value.items()}
    if value and isinstance(value, list) and isinstance(value[0], list):
        return [word(color, f'{location}/{index}') for index, color in enumerate(value)]
    return word(value, location)


def pack_words(colors, location):
    return [word(color, f'{location}/{index}') for index, color in enumerate(colors)]


def pack_fields(value, keys, location=''):
    """Pack, in place, every list of colors stored under one of `keys` anywhere inside `value`.

    Positional data (trajectories, placements) keeps its numbers; only the named color lists
    of `keys` are colors.
    """
    if isinstance(value, dict):
        for key, child in value.items():
            if key in keys:
                if not isinstance(child, list):
                    raise ValueError(f'{location}/{key}: expected a list of [r, g, b] colors')
                value[key] = pack_words(child, f'{location}/{key}')
            else:
                pack_fields(child, keys, f'{location}/{key}')
    elif isinstance(value, list):
        for index, child in enumerate(value):
            pack_fields(child, keys, f'{location}/{index}')
