"""Draw six Mode 5 scenes and pack their consecutive 8x8 CHR pairs."""
from collections import deque
from pathlib import Path
from random import Random
import struct
import importlib.util
from PIL import Image, ImageDraw

HERE = Path(__file__).parent
spec = importlib.util.spec_from_file_location("lettering", HERE.parent / "starline-courier/art.py")
lettering = importlib.util.module_from_spec(spec)
spec.loader.exec_module(lettering)
FONT = lettering.FONT
STAGES = ["RIME BAY", "GLASS VALE", "MOON PASS", "SUN SPIRE", "NORTH ARCH", "LAST LIGHT"]
COLORS = ["101c32","1b304e","254667","376189","487ca1","6fa2ba","93c9d3","bfede3",
          "243757","3f5b87","707eaf","ab92bf","eead99","ffcf8c","ffe7b8","f4faf1"]
BOARD_X, BOARD_Y = 16,64
W,H=9,6


def lettering_at(draw, x, y, text, ink, sx=2, sy=1):
    for c in text:
        for yy, bits in enumerate(FONT[c]):
            for xx in range(5):
                if bits & (16>>xx):
                    px,py=x+xx*sx,y+yy*sy
                    draw.rectangle((px,py,px+sx-1,py+sy-1), fill=ink)
        x+=6*sx


def slide(board, pos, dx, dy):
    x,y=pos%W,pos//W
    while 0<=x+dx<W and 0<=y+dy<H and not board[(y+dy)*W+x+dx]:
        x,y=x+dx,y+dy
    return y*W+x


def puzzle(stage):
    rng=Random(23025+stage)
    while True:
        board=[rng.random()<0.22 for _ in range(W*H)]
        start=rng.randrange(W*H)
        if board[start]:continue
        paths={start:""}
        work=deque([start])
        while work:
            p=work.popleft()
            for dx,dy,k in ((1,0,"R"),(-1,0,"L"),(0,1,"D"),(0,-1,"U")):
                q=slide(board,p,dx,dy)
                if q not in paths:
                    paths[q]=paths[p]+k
                    work.append(q)
        options=[p for p,path in paths.items() if len(path)==stage+3]
        if options:
            target=rng.choice(options)
            return board,start,target,paths[target]


def cell(kind):
    im=Image.new("P",(32,24),2)
    d=ImageDraw.Draw(im)
    d.rectangle((0,0,31,23),outline=1)
    d.line((2,1,28,1),fill=3)
    d.line((1,2,1,20),fill=3)
    d.line((3,17,8,14),fill=3)
    d.line((23,9,26,7),fill=3)
    if kind=="wall":
        d.polygon([(2,14),(7,7),(10,8),(16,2),(24,4),(29,12),(29,19),(23,22),(7,20)],fill=8)
        d.polygon([(4,13),(9,7),(12,9),(17,3),(23,5),(27,12),(20,17),(10,16)],fill=5)
        d.polygon([(4,13),(10,10),(12,9),(17,3),(12,14)],fill=7)
        d.polygon([(17,3),(23,5),(20,14),(13,15)],fill=4)
        d.line((5,16,10,18,20,19,26,15),fill=9)
    if kind in ("dock","docked"):
        for r,c in [(14,4),(10,12),(6,13)]:
            d.polygon([(16,12-r*2//3),(16+r,12),(16,12+r*2//3),(16-r,12)],outline=c)
        d.line((13,12,19,12),fill=14)
        d.line((16,10,16,14),fill=14)
    if kind in ("player","docked"):
        d.polygon([(16,2),(28,14),(17,21),(4,16)],fill=1)
        d.polygon([(16,2),(27,14),(16,17),(5,15)],fill=12)
        d.polygon([(16,2),(16,15),(5,15)],fill=15)
        d.polygon([(17,4),(21,13),(17,14)],fill=13)
        d.line((7,17,16,19,25,16),fill=6)
    return im


def scene(stage,board,start,goal):
    im=Image.new("P",(512,224),0)
    d=ImageDraw.Draw(im)
    # Tall luminous facets pierce the northern horizon. Single-pixel diagonal
    # contours and alternating signal marks take advantage of the wide dots.
    d.rectangle((0,0,511,52),fill=8)
    for y,b in [(8,1),(20,2),(34,3),(46,4)]:d.rectangle((0,y,511,54),fill=b)
    rng=Random(692+stage)
    for _ in range(95):
        x,y=rng.randrange(510),rng.randrange(52)
        d.point((x,y),fill=rng.choice((5,7,14)))
    for offset in range(0,18,3):
        d.line([(220,0+offset),(276,16+offset),(322,10+offset),(362,14+offset),(404,4+offset),(438,0)],fill=5 if offset%2 else 4)
    for x,y,w in [(233,31,45),(289,18,65),(342,23,52),(390,6,77),(465,15,70),(501,24,56)]:
        d.polygon([(x-w,54),(x,y),(x+w,54)],fill=3)
        d.polygon([(x-w,54),(x,y),(x-8,40),(x-1,37),(x-5,49),(x-22,54)],fill=6)
        d.line((x,y,x+w,54),fill=5)
    d.rectangle((0,0,197,53),fill=0)
    d.polygon([(198,0),(228,0),(198,53)],fill=0)
    lettering_at(d,15,6,"PRISM",7,4,2)
    lettering_at(d,15,27,"CROSSING",15,4,3)
    d.line((0,53,511,53),fill=7)
    d.line((0,56,511,56),fill=3)
    d.rectangle((12,61,308,210),fill=1,outline=6)
    for i,v in enumerate(board):
        im.paste(cell("wall" if v else "dock" if i==goal else "floor"),(BOARD_X+32*(i%W),BOARD_Y+24*(i//W)))
    lettering_at(d,323,65,"SECTOR 0"+str(stage+1),6,2,1)
    lettering_at(d,323,78,STAGES[stage],15,2,2)
    d.line((323,98,498,98),fill=4)
    lettering_at(d,323,107,"GLIDE TO THE",6)
    lettering_at(d,323,117,"GOLD BEACON",14)
    lettering_at(d,323,133,"ICE STOPS YOU",6)
    d.line((323,149,498,149),fill=4)
    lettering_at(d,323,158,"FLIGHTS LEFT",7)
    lettering_at(d,323,188,"B  REWIND",6)
    d.line((323,201,498,201),fill=3)
    return im


def strip(msg):
    im=Image.new("P",(512,16),0)
    d=ImageDraw.Draw(im)
    d.line((0,1,511,1),fill=4)
    lettering_at(d,16,5,msg,14,2,1)
    return im


def planes(tile):
    b=bytearray(32)
    for y in range(8):
        for x in range(8):
            px=tile.getpixel((x,y))
            for p in range(4):
                b[(p//2)*16+y*2+(p%2)]|=((px>>p)&1)<<(7-x)
    return bytes(b)


def emit(stage):
    board,start,goal,path=puzzle(stage)
    fuel=len(path)+2
    palette=list(COLORS)
    # Different horizon colors identify the six sectors.
    palette[8:12]=[["243757","3f5b87","707eaf","ab92bf"],["104155","23747b","56aa99","c6d49f"],["332952","554071","796a98","aa91ba"],["4c3343","7a5458","bd8180","edac91"],["1b3953","335978","648a9e","a7c4b5"],["333558","66517b","907990","cda8a3"]][stage]
    rgb=[tuple(bytes.fromhex(v)) for v in palette]
    pal=b"".join(struct.pack("<H",(r>>3)|((g>>3)<<5)|((b>>3)<<10)) for r,g,b in rgb)
    tiles={}
    def tilemap(im):
        result=bytearray()
        for y in range(0,im.height,8):
            for x in range(0,im.width,16):
                pair=planes(im.crop((x,y,x+8,y+8)))+planes(im.crop((x+8,y,x+16,y+8)))
                idx=tiles.setdefault(pair,len(tiles)*2)
                result+=struct.pack("<H",idx)
        return result
    # Clear index zero corresponds to the first blank pair.
    tilemap(Image.new("P",(16,8)))
    data=bytearray(32768)
    def put(offset,block):
        assert offset+len(block)<=len(data),(stage,offset,len(block))
        data[offset:offset+len(block)]=block
    put(0,pal)
    put(32,tilemap(scene(stage,board,start,goal)))
    put(0x820,bytes(board)+bytes([start,goal,fuel]))
    states=["A  LAUNCH","D PAD  GLIDE","DOCKED     A  NEXT","NO FLIGHTS     A  RETRY","ALL BEACONS LIT     A  REPLAY"]
    for i,s in enumerate(states):put(0x900+i*128,tilemap(strip(s)))
    for i,k in enumerate(("floor","dock","player","docked")):put(0xc00+i*12,tilemap(cell(k)))
    for i,on in enumerate([False,True]):
        pip=Image.new("P",(16,8));d=ImageDraw.Draw(pip)
        d.polygon([(1,5),(4,1),(13,1),(10,5)],fill=13 if on else 2)
        put(0xc40+i*2,tilemap(pip))
    chrdata=b"".join(tiles)
    put(0x1000,chrdata)
    put(0xc50,struct.pack("<H",len(chrdata)))
    out=HERE/"build";out.mkdir(exist_ok=True)
    (out/f"sector{stage}.bin").write_bytes(data)
    print(STAGES[stage],path,fuel,len(tiles),"CHR pairs")


if __name__=="__main__":
    for stage in range(6):emit(stage)
