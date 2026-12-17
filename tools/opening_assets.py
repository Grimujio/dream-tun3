"""Compile declared title images and menu transition; preserve image bytes."""
import io
import json
from PIL import Image
from resource_pipeline import read_json, safe
from story_schema import fields, number

def compile_opening(source):
    if not source.exists():
        return {}
    manifest=read_json(source/'manifest.json')
    fields(manifest,('schema','images','channel_levels','menu_transition'))
    if type(manifest['schema']) is not int or manifest['schema']!=3:
        raise ValueError('Unsupported opening source schema')
    images=manifest['images'];fields(images,('background','start','continue','attract','notice'))
    levels=manifest['channel_levels']
    if not isinstance(levels,list) or len(levels)!=8:raise ValueError('Title needs eight channel levels')
    levels=[number(value,255) for value in levels]
    if levels[0]!=0 or levels[-1]!=255 or levels!=sorted(set(levels)):
        raise ValueError('Title channel levels must increase from black to white')
    transition=manifest['menu_transition'];fields(transition,('fade_out_frames','fade_in_frames'))
    for frames in transition.values():
        if not isinstance(frames,list) or len(frames)!=7:raise ValueError('Title fade needs seven color steps')
        for frame in frames:number(frame,3600,1)
        if frames!=sorted(set(frames)):raise ValueError('Title fade frames must strictly increase')
    if transition['fade_out_frames'][-1]>=transition['fade_in_frames'][0]:
        raise ValueError('Title fade-in must follow the black interval')
    result={};paths={};names=set()
    def validate_channels(image):
        colors=image.convert('RGB').getcolors(512)
        if colors is None or any(channel not in levels for _,color in colors for channel in color):
            raise ValueError('Title image channel is absent from its declared color levels')
    for role,name in images.items():
        if not isinstance(name,str):raise ValueError('Title image path must be text')
        output='assets/interface/'+name
        if output.casefold() in names:raise ValueError('Duplicate title image output')
        names.add(output.casefold())
        data=safe(source,name).read_bytes()
        with Image.open(io.BytesIO(data)) as image:
            if image.size!=(320,224) or image.format!=('GIF' if role=='attract' else 'PNG'):
                raise ValueError('Opening source must retain 320x224 image format')
            if role=='attract':
                if image.n_frames<2:
                    raise ValueError('Opening animation has no timed frames')
                for frame in range(image.n_frames):
                    image.seek(frame)
                    if image.size!=(320,224) or image.info.get('duration',0)<=0:
                        raise ValueError('Invalid opening animation frame timing')
                    validate_channels(image)
            elif role != 'notice':
                image.load()
                validate_channels(image)
            elif image.mode != 'RGBA' or image.getchannel('A').getextrema()[0] != 0:
                raise ValueError('Opening notice must be an RGBA overlay with a transparent background')
        paths[role]=output;result[output]=data
    result['opening.json']=(json.dumps({'schema':2,'images':paths,'channel_levels':levels,
                                     'menu_transition':transition},ensure_ascii=False,indent=2)+'\n').encode('utf-8')
    return result
