"""Pixel rects of the two continuous arm unwraps in the player's skin atlas."""
SIZE = 512
DIGITS = ('Thumb', 'Index', 'Middle', 'Ring', 'Little')


def rect(side, region):
    x = 256 if side == 'R' else 0
    if region == 'arm':
        return x+5, 5, 246, 248
    if region == 'palm':
        return x+5, 263, 246, 111
    if region in DIGITS:
        return x+5+DIGITS.index(region)*50, 384, 45, 86
    return {'nail': (x+5,480,110,26), 'tip': (x+126,480,54,26),
            'cap': (x+191,480,60,26)}[region]


def skin_uv(side, region, uv):
    x,y,w,h=rect(side,region)
    return ((x+.5+uv[0]*(w-1))/SIZE, 1-(y+.5+uv[1]*(h-1))/SIZE)
