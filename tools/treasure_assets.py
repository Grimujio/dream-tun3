"""Compile the original field-container frames from editable indexed pixels."""
import hashlib
from editable_assets import open_indices
from resource_pipeline import read_json, safe


def compile_field_containers(source):
    manifest=read_json(source/'manifest.json')
    if manifest['schema']!=1 or manifest['closed_frame']!=50 or manifest['open_frame']!=51:
        raise ValueError('Unsupported field container manifest')
    image=open_indices(safe(source,manifest['source']),(64,32))
    pixels=image.load()
    packed=bytearray()
    for frame in range(2):
        for tile in range(16):
            tile_x=frame*32+(tile//4)*8
            tile_y=(tile%4)*8
            for y in range(8):
                for x in range(0,8,2):
                    packed.append((pixels[tile_x+x,tile_y+y]<<4)|pixels[tile_x+x+1,tile_y+y])
    if hashlib.sha256(packed).hexdigest()!=manifest['packed_sha256']:
        raise ValueError('Field container pixels differ from approved ROM frames')
    return manifest['resource'],bytes(packed)
