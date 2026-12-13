"""Compose original NES title and pier tiles, plus tile/attribute maps."""
from pathlib import Path
import runpy
from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parent
OUT = ROOT / 'build'
FONT = runpy.run_path(str(ROOT.parent / 'starline-courier/art.py'))['FONT']
DIGITS = '0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ /'
OUT.mkdir(exist_ok=True)

def lettering(im, x, y, text, color, scale=1):
    pen = ImageDraw.Draw(im)
    for c in text:
        for row, mask in enumerate(FONT[c]):
            for col in range(5):
                if mask & (16 >> col):
                    px, py = x + col*scale, y + row*scale
                    pen.rectangle([px, py, px+scale-1, py+scale-1], fill=color)
        x += 6*scale

def chart(im):
    patterns=[]
    table=[]
    for y in range(0, 240, 8):
        for x in range(0, 256, 8):
            t=tile(im.crop((x,y,x+8,y+8)))
            if t not in patterns:patterns.append(t)
            table.append(patterns.index(t))
    return patterns,table

def tile(im):
    return bytes(sum(((im.getpixel((i,j))>>b)&1)<<(7-i) for i in range(8)) for b in (0,1) for j in range(8))

def attributes(grid):
    return bytes(sum(grid[min(14,2*y+j//2)][2*x+j%2]<<(2*j) for j in range(4))
                 for y in range(8) for x in range(8))

def title():
    im=Image.new('L',(256,240),0);d=ImageDraw.Draw(im)
    d.rectangle((8,8,247,231),outline=1)
    d.line((16,23,239,23),1)
    lettering(im,22,12,'PORT AUTHORITY',2);lettering(im,195,12,'FC / 01',2)
    lettering(im,24,32,'HARBOR',3,2)
    lettering(im,24,56,'BREAKER',2,2)
    for x,y in ((167,45),(197,31),(218,43),(142,85)):
        d.line([(x-3,y-1),(x,y+1),(x+3,y-1)],fill=2)
    d.ellipse((165,53,221,109), fill=1);d.ellipse((171,59,215,103),outline=2)
    for y in (86,91,96):
        d.line((163,y,222,y),fill=0,width=2)
    # Tall gantry and its hook over the cargo barge.
    d.line([(40,146),(40,95),(111,95),(111,99),(42,99)],fill=3,width=2)
    d.line([(43,94),(53,83),(60,94),(70,83),(80,94),(89,85),(99,94)],fill=2)
    d.line([(52,84),(88,84),(111,95)],fill=2)
    d.line((48,100,48,145),fill=2,width=2)
    for y in range(102,142,10):d.line([(41,y),(47,y+5),(41,y+10)],fill=2)
    d.line((101,100,101,113),fill=2);d.line([(97,114),(101,117),(105,113)],fill=3)
    d.line((17,148,117,148),fill=2,width=4)
    for x in range(22,112,16):
        d.rectangle((x,151,x+3,160),fill=1)
    for x,y in ((53,136),(73,136),(93,136),(64,126),(84,126),(72,116)):
        d.rectangle((x,y,x+18,y+8), fill=2,outline=3)
        for i in range(3,17,4):d.line((x+i,y+2,x+i,y+6),fill=1)
    d.polygon([(130,143),(227,143),(215,155),(145,155)],fill=3)
    d.rectangle((150,134,198,142),fill=2)
    d.rectangle((172,120,190,133),fill=3)
    d.rectangle((174,122,181,126),fill=1)
    d.line((202,140,202,112),2);d.polygon([(203,114),(214,117),(203,120)],2)
    for y in range(160,180,6):
        for x in range(16+(y%4)*4,225,27):d.line((x,y,x+12,y),1)
    lettering(im,58,193,'A OR START TO LAUNCH',3)
    lettering(im,44,210,'LEFT RIGHT   MOVE THE BAT',2)
    patterns,table=chart(im)
    grid=[[0 if y<6 else 1 if y<10 else 2 if y<12 else 0 for _ in range(16)] for y in range(15)]
    # Preserve every lettering tile. Rare nearly identical sea and skyline
    # fragments share their closest four-color CHR pattern when the bank fills.
    if len(patterns)>256:
        exact={t for i,t in enumerate(table) if i//32<11 or i//32>=23}
        popular=sorted(set(table)-exact,key=lambda t:(-table.count(t),t))
        keep=sorted(exact)+popular[:256-len(exact)]
        assert len(keep)==256
        bits=[int.from_bytes(t,'big') for t in patterns]
        mapping={k:i for i,k in enumerate(keep)}
        for t in set(table)-set(keep):
            best=min(keep,key=lambda k:bin(bits[t]^bits[k]).count('1'))
            mapping[t]=mapping[best]
        patterns=[patterns[i] for i in keep]
        table=[mapping[i] for i in table]
    return im,patterns,bytes(table)+attributes(grid)

def field():
    im=Image.new('L',(256,240),0);d=ImageDraw.Draw(im)
    lettering(im,9,9,'HARBOR BREAKER',3)
    lettering(im,144,9,'SCORE',2)
    lettering(im,10,26,'BERTH',2);lettering(im,97,26,'HULL',2)
    lettering(im,161,26,'PORT LEAGUE',1)
    d.line((6,39,249,39),2)
    d.line((5,40,5,208),1);d.line((250,40,250,208),1)
    for y in range(44,209,16):d.point((5,y),3);d.point((250,y),3)
    # Dark distant harbor silhouettes, below the navigable crate grid.
    d.line([(8,173),(23,173),(23,162),(39,155),(39,173),(51,173),(51,158),(69,158),(69,173),(92,173)],fill=1)
    d.line([(153,174),(169,174),(178,166),(194,166),(194,162),(205,162),(205,168),(234,168),(226,174),(247,174)],fill=1)
    for x in range(12,228,32):d.line((x,179,x+8,179),1)
    d.line((8,217,247,217),1)
    lettering(im,140,224,'START PAUSE',2)
    patterns,table=chart(im)
    blank=patterns.index(bytes(16))
    symbols=[]
    for c in DIGITS:
        glyph=Image.new('L',(8,8),0);lettering(glyph,1,0,c,3)
        data=tile(glyph)
        if data not in patterns:patterns.append(data)
        symbols.append(patterns.index(data))
    box=Image.new('L',(32,16),0);b=ImageDraw.Draw(box)
    b.rectangle((1,1,30,13),fill=2,outline=3)
    b.rectangle((3,3,28,11),outline=1)
    for x in (6,10,14,18,22,26):b.line((x,4,x,10),fill=1)
    b.line((1,14,30,14),fill=1)
    indexes=[]
    for y in (0,8):
        for x in range(0,32,8):
            t=tile(box.crop((x,y,x+8,y+8)))
            if t not in patterns:patterns.append(t)
            indexes.append(patterns.index(t))
    grid=[[0]*16 for _ in range(15)]
    for y in range(4,8):
        for x in range(1,15):grid[y][x]=1+(((x-1)//2+y)%3)
    return patterns,bytes(table)+attributes(grid),symbols,indexes,blank

def sprites():
    im=Image.new('L',(32,8),0);d=ImageDraw.Draw(im)
    d.polygon([(0,4),(3,1),(28,1),(31,4),(30,6),(1,6)],3)
    d.line((4,2,27,2),1);d.line((2,5,29,5),2)
    for x in (8,12,16,20):d.point((x,4),2)
    ball=Image.new('L',(8,8),0);p=ImageDraw.Draw(ball);p.ellipse((0,0,5,5),fill=3);p.point((1,1),1)
    return [tile(im.crop((i,0,i+8,8))) for i in range(0,32,8)]+[tile(ball)]

_,page,titlemap=title()
game,fieldmap,chars,crate,blank=field()
assert len(page)<=256 and len(game)<=245,(len(page),len(game))
game.extend([bytes(16)]*(245-len(game)));game.extend(sprites())
def pack(ts):return b''.join(ts).ljust(4096,b'\x00')
(OUT/'chr.bin').write_bytes(pack(page)+pack(game));(OUT/'title.nam').write_bytes(titlemap)
(OUT/'field.nam').write_bytes(fieldmap)
def nums(values):return ','.join(map(str,values))
def string(s):return nums(chars[DIGITS.index(c)] for c in s)
(OUT/'tiles.inc').write_text(f'BLANK = {blank}\ncharset: .byte {nums(chars)}\ncrate_tiles: .byte {nums(crate)}\n'
        +''.join(f'{k}: .byte {string(s)}, $ff\n' for k,s in {
          'msg_serve':'A SERVE','msg_play':'       ','msg_pause':'PAUSED ',
          'msg_loss':'END   A PLAY AGAIN','msg_win':'CLEAR A PLAY AGAIN','msg_space':'                  '}.items()))
