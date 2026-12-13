"""Build the ink-and-leaf tiles from original four-shade artwork."""
from pathlib import Path
from PIL import Image, ImageDraw
import runpy

here = Path(__file__).resolve().parent
font = runpy.run_path(str(here.parent / 'starline-courier' / 'art.py'))['FONT']
tiles = []
defines = []

def encode(im):
    p = im.load()
    return tuple(sum(((p[x, y] >> bit) & 1) << (7-x) for x in range(8))
                 for y in range(8) for bit in (0, 1))

def insert(name, im):
    defines.append(f'#define {name} {len(tiles)}')
    tiles.append(encode(im))

for c, pattern in font.items():
    im = Image.new('L',(8,8),3)
    draw = ImageDraw.Draw(im)
    for y,bits in enumerate(pattern):
        for x in range(5):
            if bits & (16>>x): draw.point((x+1,y),0)
    tiles.append(encode(im))

def pixel(name, lines):
    im = Image.new('L',(8,8))
    im.putdata([int(i) for row in lines for i in row])
    insert(name,im)

pixel('DIRT',['00000000','00000000','00000000','00000000','00000000','00000000','00000000','00000000'])
pixel('SPROUT',['00000000','00000000','00000000','00000000','00100000','00011000','00000000','00000000'])
pixel('FRUIT',['00003110','00013100','00333220','03201223','03211223','03222223','00322230','00033030'])
pixel('RAIL',['00000000','22222222','03333033','01111111','00000000','00130000','00230000','00230000'])
pixel('HEDGE',['02102310','00223310','01023100','02233110','00331100','00230120','01232200','02231000'])

for direction in range(4):
    im=Image.new('L',(8,8),0); d=ImageDraw.Draw(im)
    d.ellipse((0,0,7,7),2,3)
    d.line((2,2,4,2),1)
    d.point((5,2),3); d.point((5,5),3); d.point((7,4),1)
    # The base face points right; directions proceed clockwise.
    insert('HEAD_'+str(direction),im.rotate(-90*direction))
for mask in range(16):
    im=Image.new('L',(8,8),0); d=ImageDraw.Draw(im)
    for bit,box in enumerate(((3,1,7,6),(1,3,6,7),(0,1,4,6),(1,0,6,4))):
        if mask & (1<<bit): d.rectangle(box,3)
    d.ellipse((1,1,6,6),2,3)
    for bit,line in enumerate(((4,3,7,4),(3,4,4,7),(0,3,4,4),(3,0,4,4))):
        if mask & (1<<bit): d.rectangle(line,2)
    d.point((3,2),1);d.point((4,3),1)
    insert('BODY_'+str(mask),im)

# A terraced apple orchard for the title scene.
im=Image.new('L',(160,72),0);d=ImageDraw.Draw(im)
d.ellipse((96,4,112,20),1)
d.polygon([(0,31),(20,22),(31,26),(54,17),(79,30),(109,19),(130,27),(146,21),(159,27),(159,52),(0,52)],1)
d.polygon([(0,34),(24,31),(47,35),(80,29),(108,33),(128,28),(159,35),(159,71),(0,71)],0)
for n in range(-6,8):
    d.line([(79+4*n,34),(79+7*n,41),(76+15*n,61),(68+22*n,71)],1,width=1)
for x,y,size in [(20,48,14),(42,40,7),(54,37,4),(115,39,6),(136,47,13)]:
    d.rectangle((x-1,y-size//2,x+1,y),2)
    d.ellipse((x-size//2,y-size-2,x+size//2,y-4),2,3)
    d.point((x-1,y-size),0)
    d.point((x+2,y-6),1)
d.line([(61,60),(46,60),(44,58),(44,51),(46,49),(66,49),(69,52),(69,58),(72,61),(91,61)],3,width=7)
d.line([(61,59),(46,59),(45,57),(45,52),(47,50),(65,50),(68,52),(68,58),(72,60),(90,60)],2,width=4)
d.ellipse((86,54,98,65),2,3);d.point((94,57),0);d.point((95,58),3);d.line([(98,61),(101,60),(103,61)],3)
d.ellipse((112,53,122,63),2,3);d.line([(117,54),(117,51),(120,50)],3);d.point((114,56),0)
title=[]
for y in range(0,72,8):
    for x in range(0,160,8):
        t=encode(im.crop((x,y,x+8,y+8)))
        if t not in tiles: tiles.append(t)
        title.append(tiles.index(t))
assert len(tiles)<=255, len(tiles)
def carray(name, vals):
    return 'static const uint8_t '+name+'[] = {\n'+',\n'.join(
        ','.join(map(str,vals[k:k+16])) for k in range(0,len(vals),16))+'\n};\n'
(here/'art.h').write_text('\n'.join(defines)+f'\n#define TILE_COUNT {len(tiles)}\n'
                          +carray('tiles',[v for t in tiles for v in t])+carray('title_map',title))
