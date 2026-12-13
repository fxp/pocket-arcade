"""Generate native 240×160, indexed-color tile art for the three wire routes."""
from pathlib import Path
import runpy
import struct
import random
from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parent
BUILD = ROOT / "build"
BUILD.mkdir(exist_ok=True)
FONT = runpy.run_path(str(ROOT.parent / "starline-courier/art.py"))["FONT"]
COLORS = [
    "111526", "16253b", "263a50", "415873", "657a94", "99b5bb",
    "f8ead1", "f4c991", "ffa34d", "e36048", "a1385a", "633d67",
    "116a73", "18918a", "61dac2", "bdffdc", "e6a5a1", "383051",
    "13618c", "2b8aaf", "6baecb", "f7dc88", "596699", "b57285",
]


def text(d, x, y, value, color, sx=1, sy=1):
    for c in value:
        for row, bits in enumerate(FONT[c]):
            for col in range(5):
                if bits & (16 >> col):
                    d.rectangle((x+col*sx, y+row*sy, x+(col+1)*sx-1, y+(row+1)*sy-1), fill=color)
        x += 6*sx


def scenery(stage):
    rng = random.Random(921 + stage)
    im = Image.new("P", (240,160))
    draw = ImageDraw.Draw(im)
    sky, band, haze, sun = [(23,16,7,21),(18,19,20,6),(17,11,10,8)][stage]
    draw.rectangle((0,0,239,29), fill=sky)
    draw.rectangle((0,30,239,44), fill=band)
    draw.rectangle((0,45,239,65), fill=haze)
    cx = (172,77,187)[stage]
    draw.ellipse((cx-18,10,cx+18,46), fill=sun)
    for y in (35,39,44):
        draw.line((cx-20,y,cx+20,y), fill=band if y<44 else haze)
    for _ in range(25):
        x,y=rng.randrange(237),rng.randrange(2,43)
        if abs(x-cx)>23:
            draw.line((x,y,x+rng.randrange(2,14),y), fill=haze)
    far = [(x,rng.randint(34,60)) for x in range(-20,275,18)]
    draw.polygon([(-20,66),*far,(265,66)], fill=3 if stage!=2 else 11)
    near = [(x,rng.randint(45,62)) for x in range(-10,260,11)]
    draw.polygon([(-10,66),*near,(260,66)], fill=2)
    # A cable viaduct and substations, silhouetted against the rim light.
    for x in range(12,268,42):
        top=rng.randrange(34,49)
        draw.line((x-5,64,x,top,x+6,64), fill=1,width=2)
        draw.line((x-5,top+2,x+5,top+2), fill=1)
        draw.line((x,top,x+21,top+9,x+41,top+2), fill=3)
    for x in range(0,240):
        h=rng.randrange(1,6)
        draw.line((x,65-h,x,65), fill=1)
    draw.rectangle((0,66,239,147), fill=1)
    for y in range(68,147,5):
        for x in range((y*3)%12,240,12):
            draw.point((x,y), fill=2)
    for i,y in enumerate((81,108,135)):
        draw.line((0,y+5,239,y+5),fill=0,width=3)
        draw.line((0,y+2,239,y+2),fill=3)
        draw.line((0,y,239,y),fill=4)
        for x in range(i*11-10,240,33):
            draw.line((x,y+7,x+6,y+1,x+9,y+1),fill=2,width=2)
    draw.rectangle((0,147,239,159), fill=0)
    return im


def title():
    im=scenery(0)
    d=ImageDraw.Draw(im)
    d.polygon([(0,22),(141,22),(128,72),(0,72)],fill=0)
    d.polygon([(0,22),(5,22),(5,72),(0,72)],fill=14)
    text(d,12,29,"SUNWIRE",6,3,3)
    text(d,12,56,"SPRINT",8,2,2)
    # A close-up of the player craft, with skid, visor and copper pickup arm.
    d.polygon([(69,109),(89,94),(115,93),(129,98),(161,99),(179,104),(153,114),(91,116)], fill=0)
    d.polygon([(73,107),(92,95),(115,95),(131,101),(160,101),(169,104),(149,110),(91,112)],fill=8)
    d.polygon([(97,96),(113,96),(123,100),(94,101)],fill=15)
    d.line((82,113,144,113),fill=9,width=2)
    d.line((146,109,152,113,160,113),fill=6,width=2)
    d.line((66,106,42,106),fill=14,width=2)
    d.line((59,110,30,110),fill=13)
    d.rectangle((0,125,239,159),fill=0)
    text(d,12,131,"UP DOWN   CHANGE WIRE",6)
    text(d,12,144,"A START   RIDE",14)
    return im

images=[title()]+[scenery(i) for i in range(3)]
for i,im in enumerate(images):
    (BUILD/f"scene{i}.bin").write_bytes(im.tobytes())
pal=[]
for color in COLORS:
    r,g,b=bytes.fromhex(color)
    pal.append((r>>3)|((g>>3)<<5)|((b>>3)<<10))
(BUILD/"palette.bin").write_bytes(struct.pack("<"+"H"*len(pal),*pal))
(BUILD/"font.bin").write_bytes(bytes(row for ch in "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ " for row in FONT[ch]))
