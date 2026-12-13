"""Compile original bell illustrations and pixel lettering into HuCard tile data."""
from importlib.util import module_from_spec, spec_from_file_location
from itertools import product
from math import sin, pi
from pathlib import Path
from random import Random
from struct import pack
from PIL import Image, ImageDraw

HERE = Path(__file__).resolve().parent
OUT = HERE / "build"
OUT.mkdir(exist_ok=True)
spec = spec_from_file_location("letters", HERE.parent / "starline-courier/art.py")
letters = module_from_spec(spec)
spec.loader.exec_module(letters)
RGB = ["10142c","222141","39305a","604976","8e7091","dbc0aa","ffda80","fff2b4",
       "182f49","254e62","397c85","65b9b1","a7e8cc","ad584b","e59358","f3d286"]
def caption(d,x,y,s,ink=7,scale=1):
    for c in s:
        for j,mask in enumerate(letters.FONT[c]):
            for i in range(5):
                if mask & (16>>i):
                    u,v=x+i*scale,y+j*scale
                    d.rectangle((u,v,u+scale-1,v+scale-1), fill=ink)
        x+=6*scale

def sky(d):
    d.rectangle((0,0,255,223),fill=0)
    for y,c in [(33,1),(51,2),(69,3),(83,4)]:
        d.rectangle((0,y,255,116),fill=c)
    d.ellipse((192,13,220,41),fill=6)
    d.ellipse((200,8,225,36),fill=1)
    rng=Random(208)
    for _ in range(49):
        x,y=rng.randrange(256),rng.randrange(54)
        d.point((x,y),fill=5)
    for layer,(base,ink) in enumerate([(96,3),(112,2),(128,1)]):
        for x in range(-10,260,14):
            top=base-rng.randrange(12,40)
            d.rectangle((x,top+6,x+13,223), fill=ink)
            d.polygon([(x-2,top+7),(x+7,top-3),(x+15,top+7)],fill=ink)
            if layer==2:
                for yy in range(top+11,126,8):
                    if rng.randrange(3):d.rectangle((x+6,yy,x+7,yy+2), fill=13)

def bell(d,x,y,size):
    def poly(points,color):
        d.polygon([(x+a*size,y+b*size) for a,b in points],fill=color)
    poly([(-1,0),(1,0),(1,6),(-1,6)],5)
    poly([(-8,18),(-6,15),(-5,9),(-4,7),(-2,5),(2,5),(4,7),(5,9),(6,15),(8,18)],13)
    poly([(-7,17),(-5,13),(-4,8),(-2,6),(0,6),(-1,16)],14)
    poly([(-6,16),(-4,12),(-3,8),(-2,8),(-3,14)],6)
    poly([(-8,17),(7,17),(9,19),(-9,19)],6)
    poly([(-8,19),(7,19),(6,20),(-7,20)],13)
    d.ellipse((x-size,y+20*size,x+size,y+22*size),fill=7)

def canvas(): return Image.new("P",(256,224),0)
def screen(mode):
    im=canvas();d=ImageDraw.Draw(im);sky(d)
    if mode=="title":
        d.line((40,11,183,11),fill=4)
        caption(d,40,18,"THE NIGHT GUILD",12)
        for x,k in [(58,2),(116,3),(174,2)]: bell(d,x,33 if k==3 else 43,k)
        d.rectangle((15,116,241,209),fill=8,outline=10)
        caption(d,28,129,"MOONBELL",7,3)
        caption(d,30,157,"C I R C U I T",11,2)
        caption(d,29,183,"TUNE THE SIX MIDNIGHT TOWERS",5)
        caption(d,71,197,"I  /  RUN TO RING",6)
    else:
        caption(d,8,6,"MOONBELL CIRCUIT",7)
        d.line((8,16,145,16),fill=4)
        caption(d,171,1,"TOWER",5)
        caption(d,8,21,"RING THIS BELL AND ITS RIGHT",5)
        for x in (40,96,152,208):bell(d,x,32,2)
        d.rectangle((5,91,250,183),fill=8,outline=10)
        for x in (40,96,152,208):
            d.rectangle((x-19,96,x+26,169),fill=9)
            d.rectangle((x-17,98,x+24,167),fill=8)
            for y in (112,128,144,160):
                d.line((x-14,y+4,x+22,y+4),fill=9)
        d.rectangle((0,185,255,223),fill=0)
        caption(d,9,188,"CYAN NOTE / GOLD TARGET",11)
        caption(d,9,201,"LEFT RIGHT SELECT   I RING",7)
        caption(d,9,216,"II RESET    RINGS LEFT",5)
        if mode!="play":
            d.rectangle((11,88,244,181),fill=0,outline=6)
            caption(d,21,104,{"clear":"TOWER IN TUNE","out":"MISSED CHIME","finish":"DAWN CHORUS"}[mode],7,2)
            caption(d,21,134,{"clear":"THE NEXT DISTRICT CALLS","out":"THE LAST RING HAS FADED","finish":"SIX TOWERS SING AS ONE"}[mode],11)
            caption(d,21,156,{"clear":"I / RUN   NEXT TOWER","out":"I / RUN   TRY AGAIN","finish":"I / RUN   PLAY AGAIN"}[mode],6)
    return im

tiles=[];index={}
def tile(img):
    values=tuple(img.getdata())
    if values not in index:
        index[values]=len(tiles);tiles.append(values)
    return index[values]+0x100

def glyph(char):
    im=Image.new("P",(8,8),0);caption(ImageDraw.Draw(im),0,0,char,6);return tile(im)
def badge(shape):
    im=Image.new("P",(8,8),8);d=ImageDraw.Draw(im);d.line((0,4,7,4),fill=9)
    if shape=="note":
        d.polygon([(1,4),(3,2),(6,2),(6,5),(4,7),(1,7)],fill=11)
        d.line((6,1,6,4),fill=12)
    if shape=="target":
        d.polygon([(3,0),(7,4),(3,7),(0,4)],fill=6)
        d.point((3,4),fill=8)
    return tile(im)
def pointer(on):
    im=Image.new("P",(8,8),8);d=ImageDraw.Draw(im)
    if on:d.polygon([(0,6),(3,2),(6,6)],fill=7)
    return tile(im)
scenes=[]
for mode in ("title","play","clear","out","finish"):
    im=screen(mode)
    scenes.append(b"".join(pack("<H",tile(im.crop((x,y,x+8,y+8)))) for y in range(0,224,8) for x in range(0,256,8)))
ids=[badge("blank"),badge("note"),badge("target"),pointer(False),pointer(True)]+[glyph(c) for c in "0123456789"]
tones=[int(16+10*sin(n*2*pi/32)+4*sin(n*6*pi/32)) for n in range(32)]
(OUT/"ids.inc").write_text("icons: .word "+",".join(map(str,ids[:5]))+"\ndigits: .word "+",".join(map(str,ids[5:]))+"\nwave: .byte "+",".join(map(str,tones))+"\n")
raw=bytearray()
for data in tiles:
    for first in (0,2):
        for y in range(8):
            for plane in (first,first+1):
                raw.append(sum(((data[y*8+x]>>plane)&1)<<(7-x) for x in range(8)))
assert len(raw)<=32768,len(raw)
(OUT/"tiles.bin").write_bytes(raw.ljust(32768,b"\0"))
(OUT/"scenes.bin").write_bytes(b"".join(scenes))
def quant(h):
    r,g,b=bytes.fromhex(h)
    return round(g*7/255)<<6 | round(r*7/255)<<3 | round(b*7/255)
(OUT/"palette.bin").write_bytes(b"".join(pack("<H",quant(h)) for h in RGB))
