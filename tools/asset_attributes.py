"""Public packed tile/sprite attribute word codec."""
def decode_cell(word):
    return {'tile': word & 2047, 'flip_x': bool(word & 2048), 'flip_y': bool(word & 4096),
            'palette_bank': (word >> 13) & 3, 'foreground': bool(word & 32768)}


def encode_cell(cell):
    if type(cell['tile']) is not int or not 0 <= cell['tile'] <= 2047:
        raise ValueError('tile must be an integer in 0..2047')
    if type(cell['palette_bank']) is not int or not 0 <= cell['palette_bank'] <= 3:
        raise ValueError('palette_bank must be an integer in 0..3')
    for key in ('flip_x', 'flip_y', 'foreground'):
        if type(cell[key]) is not bool:
            raise ValueError(f'{key} must be boolean')
    return (cell['tile'] | cell['flip_x'] << 11 | cell['flip_y'] << 12 |
            cell['palette_bank'] << 13 | cell['foreground'] << 15)
