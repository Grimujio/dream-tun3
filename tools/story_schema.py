"""Shared finite-schema checks for scene fragments and independent events."""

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


def position(value,maximum,minimum=0):
    if not isinstance(value,list) or len(value)!=3:raise ValueError('Story position needs x, y, pose')
    return [number(value[0],maximum,minimum),number(value[1],maximum,minimum),number(value[2],16)]
