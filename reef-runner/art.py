"""Encode the illustrated dive charts and sprites as original Mega Drive tiles."""
from collections import deque
from pathlib import Path
import random
import runpy
import struct

from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parent
OUT = ROOT / "build"
FONT = runpy.run_path(str(ROOT.parent / "starline-courier/art.py"))["FONT"]
# Each channel is a Mega Drive 3-bit DAC step.
RGB = [(0,0,0),(0,1,2),(0,2,3),(0,3,4),(0,4,5),(1,6,5),(4,7,6),(7,7,6),
       (7,6,3),(7,4,2),(6,2,2),(3,2,3),(2,3,4),(3,5,5),(5,6,6),(7,6,4)]
CHARTS = [
    ("SUNLIT SHOAL", [
        "S...#......*..", ".##.#..###....", "....#.....#.##", "..*...###.#...",
        ".###..#...#.#.", "...#..#.#...#.", ".#......##*...", ".####........E"]),
    ("GLASS GARDEN", [
        "S...#...*....#", ".#..#.##.###.#", ".#..#.#....#..", "..#...#.##.##.",
        "#.#.###..#...E", "*.....#..#.##.", ".####.#..#.#..", "......*......."]),
    ("EMBER TRENCH", [
        "..*...#...#..E", ".####.#.#.#.#.", "....#.#.#...#.", "S##...#.#####.",
        "...##...*.....", "##.#.####.##.#", "...#......#...", ".*...####...#."])
]


def text(im, x, y, label, ink=7, size=1):
    pen = ImageDraw.Draw(im)
    for char in label:
        for j, row in enumerate(FONT[char]):
            for i in range(5):
                if row & (16 >> i):
                    px, py = x+i*size, y+j*size
                    pen.rectangle((px, py, px+size-1, py+size-1), fill=ink)
        x += 6*size


def ocean(seed):
    im = Image.new("L",(320,224),1)
    d = ImageDraw.Draw(im)
    rng = random.Random(seed)
    for idx, (y, tone) in enumerate(((0,4),(24,3),(52,2),(110,1))):
        d.rectangle((0,y,319,223), fill=tone)
        if idx:
            for x in range(0,320,4):
                d.line((x,y-1,x+2,y-1), fill=tone)
    for x in range(-65,370,44):
        d.polygon(((x,0),(x+24,0),(x-4,39),(x-20,43)),fill=3)
    for _ in range(130):
        x, y = rng.randrange(318), rng.randrange(8,220)
        d.line((x,y,x+rng.randrange(1,4),y),fill=3 if y>30 else 5)
    for x in range(-5,326,11):
        h = rng.randrange(7,25)
        coral(d,x,225,h,rng.choice((3,4,11)),rng)
    return im


def coral(d,x,y,h,color,rng):
    px,py=x,y
    for step in range(0,h,3):
        nx,ny=px+rng.choice((-2,-1,0,1,2)),py-3
        d.line((px,py,nx,ny),fill=color,width=max(1,4-step//7))
        if step%6==0:
            s=rng.choice((-1,1))
            d.line((nx,ny,nx+3*s,ny-2,nx+4*s,ny-5),fill=color,width=2)
        px,py=nx,ny


def submarine(im,x,y,scale):
    # Native indexed sprite. Keep tile edges independent of the host rasterizer.
    pixels = (
        "000000000000000000000099000000000000"
        "000000000000000000000099000000000000"
        "0000000000000e333333ee99000000000000"
        "000000000000ee333333ee99000000000000"
        "000000000bbbee333333ee99bbb000000000"
        "0550000bbb8eeeeeeeeeeeee889b00000000"
        "666660b9998888888888888888999b000000"
        "666669999977729977729977729999900000"
        "666669999925229925229925229999977770"
        "055099999922229922229922229999977770"
        "055eeee99922229922229922229999999b00"
        "055eeee999999999999999999999999bbbb0"
        "44444bb9999988888888899999999bbbbb00"
        "444440bbbbaa88888888aaaabbbbbbbb0000"
        "44444000bba88888888aaaaabbbbbbb00000"
        "055000000bb8888888bbbbbbbbb000000000"
        "00000000000888880000000b000000000000"
        "000000000088800000000000000000000000"
        "000000000080000000000000000000000000"
        "000000000000000000000000000000000000"
    )
    body=Image.frombytes("L",(36,20),bytes(int(value,16) for value in pixels))
    body=body.resize((36*scale,20*scale),Image.Resampling.NEAREST)
    im.paste(body,(x,y),body.point(lambda v:255 if v else 0))


def panel(im,box):
    d=ImageDraw.Draw(im)
    d.rectangle(box,fill=1,outline=4)
    x,y,x1,y1=box
    for xx,yy in ((x,y),(x1,y),(x,y1),(x1,y1)): d.point((xx,yy),fill=6)


def splash(title, subtitle, mode):
    im=ocean(45+mode)
    d=ImageDraw.Draw(im)
    text(im,12,9,"BENTHIC / EXPEDITION LOG",6)
    d.line((12,22,307,22),fill=5)
    if mode==0:
        text(im,13,32,"REEF",7,4)
        text(im,13,65,"RUNNER",8,4)
        submarine(im,177,53,3)
        for x,y,r in ((184,55,3),(179,46,2),(175,40,1)):
            d.ellipse((x-r,y-r,x+r,y+r),outline=6)
    else:
        text(im,14,37,title,7,2)
        text(im,15,61,subtitle,8)
        submarine(im,125,76,2)
    panel(im,(11,124,308,205))
    if mode==0:
        lines=("DIVE ORDERS","COLLECT THREE PEARLS THEN REACH THE BEACON",
               "EACH STEP COSTS ONE AIR","D PAD MOVE    START RETRY")
    elif mode==1:
        lines=("RECOVERY LOG","THE RESCUE BUOY BROUGHT YOU BACK",
               "TAKE A SHORTER ROUTE TO SAVE AIR","A / B / C / START TO RETRY")
    elif mode==2:
        lines=("DIVE LOG","THREE PEARLS RECOVERED",
               "THE DEEPER CURRENT IS NOW OPEN","A / B / C / START TO DESCEND")
    else:
        lines=("FINAL LOG","ALL NINE PEARLS ARE ABOARD",
               "THE REEF OBSERVATORY IS ONLINE","A / B / C / START TO REPLAY")
    for i,line in enumerate(lines):
        text(im,21,135+16*i,line,5 if i==0 else 14)
    if mode==0: text(im,159,135,"PRESS ANY ACTION TO DIVE",8)
    return im


def chart(index,name,rows):
    im=ocean(8+index)
    d=ImageDraw.Draw(im)
    text(im,15,12,"REEF RUNNER",7,2)
    text(im,216,12,"DIVE 0"+str(index+1)+"/03",8)
    d.line((14,33,305,33),fill=5)
    text(im,16,42,name,6)
    panel(im,(13,61,242,194))
    rng=random.Random(44+index)
    for yy,row in enumerate(rows):
        for xx,c in enumerate(row):
            x,y=16+xx*16,64+yy*16
            d.rectangle((x,y,x+15,y+15),fill=2)
            d.point((x,y),fill=4)
            if c=="#":
                d.polygon([(x,y+12),(x+3,y+5),(x+11,y+3),(x+15,y+8),(x+15,y+15),(x,y+15)],fill=11)
                coral(d,x+7,y+12,10,rng.choice((8,9,10)),rng)
                d.line((x+1,y+14,x+6,y+13),fill=10)
            elif c=="E":
                d.rectangle((x+2,y+2,x+13,y+13),outline=6)
                d.line((x+4,y+8,x+8,y+4,x+11,y+8),fill=7)
                d.line((x+8,y+5,x+8,y+12),fill=7)
            else:
                for _ in range(2):
                    d.point((x+rng.randrange(1,15),y+rng.randrange(1,15)),fill=3)
    panel(im,(248,61,306,194))
    text(im,255,73,"AIR",6)
    d.line((255,98,299,98),fill=3)
    text(im,255,110,"PEARLS",6)
    text(im,275,128,"/3",14)
    d.line((255,146,299,146),fill=3)
    d.ellipse((267,155,287,175),outline=4)
    d.line((277,157,272,169,277,166,282,169,277,157),fill=8)
    text(im,15,204,"D PAD  MOVE",14)
    text(im,204,204,"START  RETRY",14)
    return im


def tile(im,x,y):
    crop=list(im.crop((x,y,x+8,y+8)).getdata())
    return bytes(crop[i]*16+crop[i+1] for i in range(0,64,2))


def screen(im):
    tiles=[bytes(32)]
    indices={tiles[0]:0}
    grid=[]
    for y in range(0,224,8):
        for x in range(0,320,8):
            data=tile(im,x,y)
            if data not in indices:
                indices[data]=len(tiles)
                tiles.append(data)
            grid.append(indices[data])
        grid.extend([0]*24)
    assert len(tiles)<1280
    return struct.pack(">H",len(tiles)*16-1)+b"".join(tiles)+struct.pack(">"+"H"*len(grid),*grid)


def puzzle(rows):
    assert len(rows)==8 and all(len(r)==14 for r in rows)
    chars="".join(rows)
    start,goal=chars.index("S"),chars.index("E")
    pearls=[i for i,c in enumerate(chars) if c=="*"]
    assert len(pearls)==3
    queue=deque([(start,0,"")]); seen=set()
    while queue:
        p,mask,path=queue.popleft()
        if (p,mask) in seen: continue
        seen.add((p,mask))
        if p==goal and mask==7:
            return start,goal,pearls,path
        x,y=p%14,p//14
        for dx,dy,letter in ((1,0,"R"),(-1,0,"L"),(0,1,"D"),(0,-1,"U")):
            xx,yy=x+dx,y+dy
            if 0<=xx<14 and 0<=yy<8:
                n=yy*14+xx
                if chars[n]!="#":
                    queue.append((n,mask|(1<<pearls.index(n) if n in pearls else 0),path+letter))
    raise ValueError("Unreachable dive")


def build():
    OUT.mkdir(exist_ok=True)
    assets=[splash("","",0),splash("AIR DEPLETED","RESCUE BUOY  /  SURFACED",1),
            splash("REEF CHARTED","SURVEY STATION  /  ONLINE",2),
            splash("OCEAN RESTORED","EXPEDITION  /  COMPLETE",3)]
    charts=b""
    for index,(name,rows) in enumerate(CHARTS):
        assets.append(chart(index,name,rows))
        start,goal,pearls,path=puzzle(rows)
        charts+=bytes([start,goal,*pearls,len(path)+[8,5,3][index]])
        charts+=bytes(c=="#" for c in "".join(rows))
    (OUT/"charts.bin").write_bytes(charts)
    with (OUT/"screens.inc").open("w") as tables:
        tables.write("screens: .long "+",".join(f"image{i}" for i in range(len(assets)))+"\n")
        for i,asset in enumerate(assets):
            (OUT/f"screen{i}.bin").write_bytes(screen(asset))
            tables.write(f'image{i}: .incbin "build/screen{i}.bin"\n')
    (OUT/"palette.bin").write_bytes(b"".join(struct.pack(">H",b<<9|g<<5|r<<1) for r,g,b in RGB))
    sprites=[]
    sub=Image.new("L",(18,10)); large=Image.new("L",(36,20)); submarine(large,0,0,1)
    sub=large.resize((16,10),Image.Resampling.NEAREST)
    shape=Image.new("L",(16,16));shape.paste(sub,(0,3)); sprites.append(shape)
    shape=Image.new("L",(16,16));d=ImageDraw.Draw(shape)
    d.polygon(((8,1),(12,6),(12,9),(8,13),(4,9),(4,6)),fill=5)
    d.polygon(((8,2),(10,6),(8,10),(6,6)),fill=7);d.point((2,4),fill=6)
    sprites.append(shape)
    hud=bytearray()
    for spr in sprites:
        for x in (0,8):
            for y in (0,8): hud.extend(tile(spr,x,y))
    for n in range(10):
        glyph=Image.new("L",(8,8),1);text(glyph,1,0,str(n),8);hud.extend(tile(glyph,0,0))
    (OUT/"hud.bin").write_bytes(hud)


if __name__=="__main__": build()
