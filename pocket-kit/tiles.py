"""Compile four-shade Game Boy tile graphics and deduplicate their maps."""
import math
from pathlib import Path
import runpy
import sys

previous = runpy.run_path(str(Path(__file__).resolve().parents[1] / 'starline-courier/art.py'))
encode, font = previous['encode'], previous['FONT']
tiles, maps = [], {}


def sheet(size, color=3):
    return [[color] * size for _ in range(size)]


def rect(im, x, y, w, h, color):
    for row in im[y:y+h]:
        row[x:x+w] = [color] * w


def line(im, x, y, end_x, end_y, color):
    n = max(abs(end_x-x), abs(end_y-y), 1)
    for i in range(n+1):
        im[round(y+(end_y-y)*i/n)][round(x+(end_x-x)*i/n)] = color


def register(name, im):
    result = []
    for y in range(0, len(im), 8):
        for x in range(0, len(im[0]), 8):
            tile = encode([row[x:x+8] for row in im[y:y+8]])
            if tile not in tiles:
                tiles.append(tile)
            result.append(tiles.index(tile))
    maps[name] = result


def lantern(on, focus):
    im = sheet(16)
    line(im, 5, 3, 10, 3, 1)
    rect(im, 4, 4, 8, 1, 0 if on else 2)
    for y in range(5, 11):
        inset = int(y in (5, 10))
        rect(im, 3+inset, y, 10-2*inset, 1, 1 if on else 2)
        rect(im, 5+inset, y, 6-2*inset, 1, 0 if on else 3)
    line(im, 5, 11, 10, 11, 1 if on else 2)
    line(im, 7, 12, 7, 13, 1)
    if focus:
        for x, dx in ((0, 1), (15, -1)):
            for y, dy in ((0, 1), (15, -1)):
                line(im, x, y, x+3*dx, y, 0)
                line(im, x, y, x, y+3*dy, 0)
    return im


def buoy(direction, active):
    im = sheet(24)
    for y in range(1, 21):
        for x in range(1, 23):
            d = (x-11.5)**2 + (y-10.5)**2
            if d <= 98:
                im[y][x] = (0 if active else 1) if d < 74 else 2
    for y in range(5, 17):
        for x in range(5, 18):
            dx, dy = x-11, y-11
            u, v = [(dx, dy), (-dy, dx), (-dx, -dy), (dy, -dx)][direction]
            if (-5 <= v <= 0 and abs(u) <= 5+v) or (0 <= v <= 5 and abs(u) <= 1):
                im[y][x] = 3
    for x in range(1, 23):
        im[21+(x//3 % 2)][x] = 1 if active else 2
    return im


def metronome(position):
    im = sheet(48)
    for y in range(5, 41):
        extent = 3+(y-5)*14//36
        rect(im, 23-extent, y, 2*extent+1, 1, 1)
        rect(im, 24-extent, y, 2*extent-1, 1, 2)
        if 9 < y < 35:
            rect(im, 25-extent, y, max(1,2*extent-5), 1, 3)
        if y in (15, 21, 27, 33):
            rect(im, 22, y, 4, 1, 2)
    rect(im, 6, 40, 36, 3, 1)
    rect(im, 8, 43, 5, 2, 2)
    rect(im, 35, 43, 5, 2, 2)
    angle = math.radians(position * 12)
    tip_x, tip_y = 24+round(34*math.sin(angle)), 37-round(34*math.cos(angle))
    line(im, 24, 37, tip_x, tip_y, 0)
    rect(im, 22+round(20*math.sin(angle)), 36-round(20*math.cos(angle)), 5, 3, 1)
    rect(im, 23, 36, 3, 3, 0)
    return im


def build(app):
    for pattern in font.values():
        im = sheet(8)
        for y, bits in enumerate(pattern):
            for x in range(5):
                if bits & (16 >> x):
                    im[y][x+1] = 0
        tiles.append(encode(im))
    im = sheet(8)
    rect(im, 0, 3, 8, 1, 2)
    im[3][0] = 1
    register('rule', im)
    if app == 'LanternGrove':
        for on in range(2):
            for focus in range(2):
                register(f'lamp_{on}{focus}', lantern(on, focus))
    elif app == 'EchoBuoys':
        for direction in range(4):
            for active in range(2):
                register(f'buoy_{direction}{active}', buoy(direction, active))
    elif app == 'TideTempo':
        for i in range(7):
            register(f'pendulum_{i}', metronome(i-3))
    else:
        raise ValueError(app)
    assert len(tiles) < 256
    array = previous['array']
    return (f'#define TILE_COUNT {len(tiles)}\n#define RULE {maps.pop("rule")[0]}\n'
            + array('tiles', b''.join(tiles)) + ''.join(array(k,v) for k,v in maps.items()))


if __name__ == '__main__':
    Path(sys.argv[2]).write_text(build(sys.argv[1]))
