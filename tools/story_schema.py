"""Shared finite-schema checks for scene fragments and independent events."""

# Facing names in walking order; the standing pose of a facing is its index times four.
FACINGS=('north','south','west','east')

# The palette bank groups a fade can target: the scene tiles, the sprite
# palettes and the palette the character colour shift cycles through.
FADE_SCOPES={
    'all':(0,1,2,3),
    'scene':(0,1),
    'sprites':(2,3),
    'sprite_palette':(2,),
    'shifted_sprite_palette':(3,),
}

# The terrain byte of a cell states its passage; the walkable classes stay
# below the conditional byte and the blocked classes above it.
TERRAIN_PASSAGES={'open':0,'conditional':80,'blocked':81}


def fade_scope(value):
    if value not in FADE_SCOPES:raise ValueError('Unknown fade scope: '+str(value))
    return FADE_SCOPES[value]


def terrain_attribute(value):
    if value not in TERRAIN_PASSAGES:raise ValueError('Unknown terrain passage: '+str(value))
    return TERRAIN_PASSAGES[value]


def progress_trigger(value):
    """Validate the trigger a map progress rule installs on its cell."""
    if value is None:return None
    if not isinstance(value,dict) or set(value)!={'on','event'}:
        raise ValueError('Map progress trigger needs on and event')
    if value['on'] not in ('step','bump','interact'):
        raise ValueError('Unknown map progress trigger operation: '+str(value['on']))
    if not isinstance(value['event'],str) or not value['event']:
        raise ValueError('Map progress trigger needs a named event')
    return {'on':value['on'],'event':value['event']}


def progress_attribute(trigger, passage=None):
    """The terrain byte a progress rule writes: a step trigger opens the cell,
    a bump or interact trigger blocks it, and a rule without a trigger states
    whether the cell stays open or conditionally passable."""
    if trigger is not None:
        return TERRAIN_PASSAGES['open'] if trigger['on']=='step' else TERRAIN_PASSAGES['blocked']
    if passage not in ('open','conditional'):
        raise ValueError('Map progress rule without trigger needs passage open or conditional')
    return TERRAIN_PASSAGES[passage]

def fields(value,required,optional=()):
    if not isinstance(value,dict) or set(value)-set(required)-set(optional) or set(required)-set(value):
        raise ValueError('Story fields mismatch: '+str(value.keys() if isinstance(value,dict) else value))


def number(value,maximum,minimum=0):
    if type(value) is not int or not minimum<=value<=maximum:raise ValueError('Story number outside supported range')
    return value


def name(value):
    if not isinstance(value,str) or not value or len(value.encode('utf-8'))>100 or '/' in value or any(ord(c)<32 for c in value):
        raise ValueError('Invalid story name')
    return value


def pixel_coordinate(value):
    return number(value,1048576,-1048576)


def grid_coordinate(value):
    return number(value,32768,-32768)


def facing_index(value):
    if value not in FACINGS:raise ValueError('Unknown story facing: '+str(value))
    return FACINGS.index(value)


def facing_pose(row):
    """Return the pose index of a row that names a facing or the special pose."""
    if 'pose' in row:
        if row['pose']!='special':raise ValueError('Story pose must be "special"')
        if 'facing' in row or 'frame' in row:raise ValueError('Story pose mixes a special pose with a facing')
        return 16
    facing=row.get('facing')
    if facing is None:raise ValueError('Story row needs a facing')
    if facing=='keep':return 0
    frame=row.get('frame',0)
    if type(frame) is not int or not 0<=frame<=3:raise ValueError('Story frame outside 0..3')
    return facing_index(facing)*4+frame


def placement(row,maximum,minimum=0):
    """Return the [x, y, pose] of a placement that states an explicit facing."""
    at=row.get('at')
    if not isinstance(at,list) or len(at)!=2:raise ValueError('Story placement needs x and y')
    return [number(at[0],maximum,minimum),number(at[1],maximum,minimum),facing_pose(row)]
