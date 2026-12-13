"""Draw the original overworld blocks, coastal panorama, and sixteen field portraits."""
from pathlib import Path
import random
import runpy
from PIL import Image, ImageDraw
from atlas_data import OUT, ROOT, array

font=runpy.run_path(str(ROOT.parent/'starline-courier/art.py'))['FONT']


def tile(im):
    p=im.load()
    return [sum(((p[x,y]>>b)&1)<<(7-x) for x in range(8)) for y in range(8) for b in (0,1)]


def tiles(im):
    return [tile(im.crop((x,y,x+8,y+8))) for y in range(0,im.height,8) for x in range(0,im.width,8)]


def terrain(kind):
    im=Image.new('L',(16,16),1)
    d=ImageDraw.Draw(im)
    for x,y in ((2,3),(10,9),(5,14),(14,2)):
        d.point((x,y),0)
    if kind in (1,4):
        for x,y in ((4,8),(11,13),(12,5)):
            d.line([(x-2,y-2),(x,y),(x+1,y-3)],fill=2)
    if kind==2:
        d.polygon([(1,13),(4,7),(7,6),(12,7),(15,13),(13,15),(4,15)],2,3)
        d.line([(4,10),(7,7),(10,8)],fill=0)
    elif kind==3:
        d.rectangle((0,0,15,15),fill=2)
        for y,x in ((3,0),(9,8),(14,1)):
            d.line([(x,y),(x+3,y+1),(x+6,y)],fill=1)
    elif kind==4:
        d.rectangle((6,9,9,15),3)
        d.polygon([(1,11),(4,7),(2,7),(7,0),(10,3),(14,9),(12,9),(15,12),(10,13),(5,12)],2,3)
        d.line([(5,7),(7,4),(9,5)],fill=1)
    elif kind==5:
        d.rectangle((0,0,15,15),2)
        for y in (0,4,8,12):
            d.rectangle((1,y,14,y+2),1)
            d.point((3,y+1),3)
    elif kind==6:
        d.rectangle((3,7,13,14),0,3)
        d.polygon([(0,8),(7,1),(15,7),(15,9),(1,9)],2,3)
        d.rectangle((7,11,10,14),3)
    elif kind==7:  # A tide record tied to a survey stake.
        d.rectangle((6,3,8,14),2,3)
        d.polygon([(3,2),(12,2),(14,5),(11,8),(3,8)],0,3)
        d.line((5,5,10,5),fill=2)
    elif kind==8:
        for x,y in ((5,7),(11,11)):
            d.ellipse((x-2,y-2,x+1,y+1),3)
            d.point((x-3,y-3),3);d.point((x,y-4),3)
    elif kind==9:
        d.polygon([(3,14),(5,7),(10,7),(12,14)],0,3)
        d.rectangle((4,3,11,7),3)
        d.rectangle((6,3,9,6),0)
        d.polygon([(2,3),(7,0),(13,3)],2)
    elif kind==10:
        d.ellipse((2,12,13,15),2)
        d.line((6,11,5,14),fill=3,width=2);d.line((10,11,11,14),fill=3,width=2)
        d.rectangle((5,7,11,12),2,3)
        d.rectangle((3,8,5,11),1,3)
        d.ellipse((5,2,12,9),0,3)
        d.polygon([(3,5),(5,2),(5,1),(9,0),(12,3),(14,5)],2,3)
        d.point((10,6),3)
    return im


def portrait(n):
    im=Image.new('L',(48,48),0)
    d=ImageDraw.Draw(im)
    rng=random.Random(n+191)
    for _ in range(29):
        x,y=rng.randrange(1,47),rng.randrange(2,46)
        d.point((x,y),1)
    d.ellipse((5,37,43,42),1)
    def oval(box,c=2): d.ellipse(box,fill=c,outline=3)
    def shape(points,c=2): d.polygon(points,fill=c,outline=3)
    def eye(x,y):
        d.ellipse((x-1,y-1,x+2,y+2),3)
        d.point((x,y-1),0)
    def feet(x,y):
        for j in (0,9): d.line([(x+j,y),(x+j-1,y+5),(x+j+3,y+5)],fill=3)
    if n==0:  # spiral bell shell
        oval((5,29,41,38),1); oval((8,13,31,35),2)
        d.arc((12,17,27,31),12,325,0,width=2);d.arc((16,20,23,28),85,359,3)
        oval((29,25,41,35),1)
        for x in (33,39): d.line((x,27,x+1,21),3);eye(x+1,21)
    elif n in (1,7,9,13):
        if n==7:
            shape([(9,13),(15,17),(30,17),(38,11),(35,29),(31,36),(18,38),(11,28)],2)
            for x in (17,27): oval((x-4,18,x+4,27),0);eye(x,23)
            shape([(20,26),(25,26),(23,30)],1)
            d.line([(8,13),(24,4),(40,11)],3,width=2)
            feet(18,34)
        else:
            y=22 if n==13 else 25
            feet(20,32);oval((9,21,32,34),1 if n==13 else 2)
            shape([(13,25),(3,20),(7,29),(19,31)],3)
            d.line([(19,29),(29,y),(29,14 if n==13 else 18)],2,width=4)
            oval((26,9 if n==13 else 14,36,19 if n==13 else 24),1 if n!=9 else 3)
            by=15 if n==13 else 20
            shape([(35,by-1),(46,by+int(n==1)*2),(35,by+2)],2)
            eye(32,by-2)
            d.line([(12,25),(18,28),(24,25)],0)
            if n==9:
                for x in (9,14,19):d.line((x,14,x+3,7),2)
            if n==13:d.ellipse((2,3,11,12),outline=2);d.line([(6,5),(6,9),(9,8)],2)
    elif n in (2,8,12,14):
        oval((9,23,34,34),2)
        for x in (16,28):d.line([(x,30),(x-2,36),(x+2,36)],3,width=2)
        shape([(12,31),(6,32),(2,26),(3,14),(7,20),(7,26),(15,25)],1 if n==14 else 2)
        oval((25,14,40,28),1)
        shape([(25,18),(25,8),(31,15)],2)
        shape([(33,15),(38,8),(39,19)],2)
        shape([(35,21),(45,22),(39,26),(34,25)],1)
        eye(35,19);d.point((43,22),3)
        if n==2:
            for i in range(3):d.line((33+i*3,28,36+i*3,21),3)
        if n==8:shape([(9,24),(12,13),(23,21),(28,22)],0);d.line((12,14,20,21),2)
        if n==12:
            for x,y in ((8,9),(18,6),(41,13)):shape([(x,y),(x-2,y+3),(x-1,y+5),(x+2,y+4)],1)
        if n==14:
            shape([(3,20),(1,13),(5,5),(5,11),(9,8),(9,16)],1)
            d.line([(17,25),(22,27),(25,24)],0)
    elif n==3:
        for side in (-1,1):
            def wing(points): return [(24+side*x,y) for x,y in points]
            shape(wing([(1,24),(5,14),(17,7),(21,11),(16,24),(8,30)]),1)
            shape(wing([(2,25),(13,25),(15,33),(8,36),(2,31)]),2)
            d.line(wing([(2,26),(10,18),(17,12)]),3)
            d.line(wing([(1,20),(5,12),(8,11)]),3)
        oval((22,17,26,33),3)
    elif n==4:
        for x in (6,31):
            shape([(x,26),(x-4,21),(x-3,12),(x+2,18),(x+6,11),(x+8,19),(x+5,25)],1)
        oval((11,22,36,35),2)
        for x in (12,29):
            d.line((x+1,23,x+1,19),3);eye(x+1,19)
        for y in (28,32,35):
            d.line([(12,y),(6,y+1),(3,y+4)],3);d.line([(33,y),(40,y+1),(44,y+3)],3)
    elif n in (5,15):
        if n==15:
            shape([(13,24),(7,21),(1,14),(3,24),(0,30),(10,28),(15,31)],2)
            oval((10,17,45,36),2);d.arc((15,20,43,36),15,150,0,width=2)
            shape([(20,18),(25,8),(30,7),(29,20)],1)
            shape([(22,28),(20,39),(29,32)],1);eye(37,23)
            for x in (14,18,22):d.point((x,22),0)
        else:
            shape([(14,26),(3,14),(5,24),(2,32)],1);oval((10,18,41,33),2)
            shape([(17,19),(23,12),(28,18)],1);eye(35,23)
            for x in (17,22,27):d.arc((x,22,x+4,29),300,80,0)
    elif n==6:
        oval((7,24,30,34),2);feet(13,32);feet(22,32)
        shape([(24,28),(28,15),(34,13),(40,18),(39,23),(33,23),(30,31)],1);eye(34,17)
        for x,dx in ((29,-1),(33,1)):
            d.line([(x,15),(x+dx*2,10),(x+dx,4)],3,width=2)
            d.line((x+dx*2,10,x+dx*6,7),3)
        d.line((7,26,4,22),2,width=2)
    elif n==10:
        shape([(5,15),(18,19),(23,14),(28,17),(43,14),(37,26),(25,32),(13,29)],2)
        d.line([(25,30),(29,37),(38,39),(43,35)],3)
        for x in (19,28):eye(x,22)
        d.arc((16,8,32,21),158,360,1,width=2)
    else: # the whale carries lit windows along its flank
        oval((5,18,37,35),2);shape([(34,25),(39,19),(46,16),(43,23),(46,28),(39,26),(35,30)],2)
        eye(11,27);d.arc((6,25,29,34),35,150,0)
        for x in (14,20,26):d.rectangle((x,16,x+4,21),0,3)
        d.line([(10,18),(8,12),(3,11)],1,width=2)
    return im


def panorama():
    im=Image.new('L',(160,64),1);d=ImageDraw.Draw(im)
    d.ellipse((83,4,103,24),0)
    d.polygon([(0,38),(15,26),(29,31),(51,17),(76,33),(93,25),(115,36),(146,29),(159,35),(159,48),(0,48)],2)
    d.rectangle((0,42,159,63),2)
    rng=random.Random(91)
    for _ in range(134):
        x,y=rng.randrange(160),rng.randrange(43,64)
        d.line((x,y,x+rng.randrange(1,8),y),rng.choice((0,1,3)))
    d.polygon([(0,55),(14,50),(21,48),(35,50),(47,57),(56,63),(0,63)],3)
    d.polygon([(15,50),(19,22),(26,22),(31,50)],0,3)
    d.polygon([(17,35),(28,32),(29,37),(16,40)],2)
    d.rectangle((17,18,28,24),3);d.rectangle((19,19,25,22),0)
    d.polygon([(14,18),(22,12),(31,18)],3);d.point((22,11),3)
    d.polygon([(98,48),(129,47),(123,52),(105,53)],3)
    d.line((115,47,115,27),3);d.polygon([(114,29),(103,44),(114,44)],0)
    for x,y in ((44,8),(51,11),(107,4)):
        d.line([(x-2,y),(x,y+1),(x+2,y-1)],3)
    return im


def build():
    OUT.mkdir(exist_ok=True)
    simple=[]
    for patt in font.values():
        im=Image.new('L',(8,8),3);d=ImageDraw.Draw(im)
        for y,bits in enumerate(patt):
            for x in range(5):
                if bits & (16>>x):d.point((x+1,y),0)
        simple.extend(tile(im))
    zone=Image.new('L',(8,8),3)
    ImageDraw.Draw(zone).rectangle((0,2,7,5),fill=1)
    needle=Image.new('L',(8,8),3)
    ImageDraw.Draw(needle).polygon([(0,0),(6,0),(4,3),(4,7),(2,7),(2,3)],fill=0)
    simple+=tile(zone)+tile(needle)
    art=[array('uint8_t','letters',simple)]
    art.append(array('uint8_t','blocks',[v for i in range(11) for t in tiles(terrain(i)) for v in t]))
    art.append(array('uint8_t','beasts',[v for i in range(16) for t in tiles(portrait(i)) for v in t]))
    art_tiles=[];screen=[]
    for t in tiles(panorama()):
        if t not in art_tiles:art_tiles.append(t)
        screen.append(40+art_tiles.index(t))
    assert len(art_tiles)<=160
    art.extend([array('uint8_t','coast',[v for t in art_tiles for v in t]),array('uint8_t','coastmap',screen)])
    (OUT/'art.c').write_text('#pragma bank 10\n#include <stdint.h>\n'+'\n'.join(art))
    (OUT/'art.h').write_text('extern const uint8_t letters[],blocks[],beasts[],coast[],coastmap[];\n#define COAST_TILES %d\n'%len(art_tiles))


if __name__=='__main__':build()
