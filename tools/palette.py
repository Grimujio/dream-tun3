"""Display palette helpers.

Editable tables write colors as RGB triples. Compiled tables store each triple
as one 0xRRGGBB value so the runtime works entirely in 8-bit channels.
"""


def rgb(value):
    """Split a compiled 0xRRGGBB value into its three channels."""
    return [(value >> 16) & 255, (value >> 8) & 255, value & 255]


def color(color, location):
    if not isinstance(color, list) or len(color) != 3 or any(type(channel) is not int for channel in color):
        raise ValueError(f'{location}: expected an [r, g, b] color')
    result = 0
    for shift, channel in zip((16, 8, 0), color):
        if not 0 <= channel <= 255:
            raise ValueError(f'{location}: channel value {channel} is outside 0..255')
        result |= channel << shift
    return result


def pack(value, location):
    """Pack a color, a list of colors or a mapping of element name to colors."""
    if isinstance(value, dict):
        return {key: [color(item, f'{location}/{key}/{index}') for index, item in enumerate(colors)]
                for key, colors in value.items()}
    if value and isinstance(value, list) and isinstance(value[0], list):
        return [color(item, f'{location}/{index}') for index, item in enumerate(value)]
    return color(value, location)


def pack_words(colors, location):
    return [color(item, f'{location}/{index}') for index, item in enumerate(colors)]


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
