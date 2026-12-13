"""Build the original four-shade skyline, sign lettering and sprite tiles."""
from pathlib import Path

FONT = {
 '0':(14,17,19,21,25,17,14),'1':(4,12,4,4,4,4,14),'2':(14,17,1,2,4,8,31),
 '3':(30,1,1,14,1,1,30),'4':(2,6,10,18,31,2,2),'5':(31,16,16,30,1,1,30),
 '6':(6,8,16,30,17,17,14),'7':(31,1,2,4,8,8,8),'8':(14,17,17,14,17,17,14),
 '9':(14,17,17,15,1,2,12),'A':(14,17,17,31,17,17,17),'B':(30,17,17,30,17,17,30),
 'C':(15,16,16,16,16,16,15),'D':(30,17,17,17,17,17,30),'E':(31,16,16,30,16,16,31),
 'F':(31,16,16,30,16,16,16),'G':(15,16,16,19,17,17,15),'H':(17,17,17,31,17,17,17),
 'I':(14,4,4,4,4,4,14),'J':(7,2,2,2,2,18,12),'K':(17,18,20,24,20,18,17),
 'L':(16,16,16,16,16,16,31),'M':(17,27,21,21,17,17,17),'N':(17,25,25,21,19,19,17),
 'O':(14,17,17,17,17,17,14),'P':(30,17,17,30,16,16,16),'Q':(14,17,17,17,21,18,13),
 'R':(30,17,17,30,20,18,17),'S':(15,16,16,14,1,1,30),'T':(31,4,4,4,4,4,4),
 'U':(17,17,17,17,17,17,14),'V':(17,17,17,17,17,10,4),'W':(17,17,17,21,21,21,10),
 'X':(17,17,10,4,10,17,17),'Y':(17,17,10,4,4,4,4),'Z':(31,1,2,4,8,16,31),
 '/':(1,1,2,4,8,16,16),' ': (0,)*7,
}

def rect(img, x, y, width, height, shade):
    for row in img[max(0,y):y+height]:
        for col in range(max(0,x), min(len(row), x+width)):
            row[col] = shade

def skyline():
    img = [[3]*160 for _ in range(144)]
    # The planet and its rings sit behind the traffic lanes.
    for y in range(22,62):
        for x in range(71,132):
            dx,dy = x-102, y-40
            if dx*dx+dy*dy <= 13*13:
                img[y][x] = 1 if (y//3 + x//11)%5 == 0 else 2
                if (dx+3)**2+(dy+1)**2>13**2: img[y][x]=3
            ring = (dy*6 + dx*2)**2 + dx*dx
            if 600<ring<760 and (dy*2+dx>0 or dx*dx+dy*dy>13*13):
                img[y][x]=1
    for x,y in ((10,26),(35,44),(52,27),(67,59),(126,20),(139,32),(73,83),
                (20,79),(117,69),(44,97),(131,89),(28,54),(88,64),(82,27),
                (58,115),(106,97),(148,72),(57,76),(23,33),(114,112)):
        rect(img,x,y,1,1,1)
        if x%5==0:
            rect(img,x-2,y,5,1,2);rect(img,x,y-2,1,5,2);img[y][x]=0
    # Staggered buildings carry separate strips of dark and illuminated windows.
    for x,top,w in ((0,68,6),(5,83,8),(11,94,8),(17,103,7),(23,115,6),
                    (130,122,7),(135,107,9),(142,76,7),(148,66,9),(155,84,5)):
        rect(img,x,top,w,136-top,2)
        rect(img,x+2,top-2,max(1,w-4),2,2)
        rect(img,x+1,top+3,w-2,1,1)
        for row in range(top+7,134,7):
            for col in range(x+1,x+w-1,3):
                rect(img,col,row,1,2,1 if (row+col)%3 else 3)
    for x in (54,105):
        for y in range(69,128,13):rect(img,x,y,1,3,2)
    rect(img,0,13,160,1,2);rect(img,0,133,160,1,2)
    for x in range(2,160,5): rect(img,x,138,2,1,2)
    return img

JET = [
'.......11.......','......1221......','......1221......','.....122221.....',
'.....123321.....','....11233211....','...1212332121...','...1212222121...',
'..122122221221..','.12231222213221.','1222312222132221','1111112112111111',
'..1..123321..1..','.....121121.....','......2..2......','......1..1......']
BEACON = [
'................','.......11.......','......1211......','.....122121.....',
'....12221221....','...1232112221...','..123211112221..','.12321111112221.',
'.12332111122221.','..123321122221..','...1233212221...','....12321221....',
'.....122121.....','......1211......','.......11.......','................']
ROCK = [
'................','.......22211....','....211111221...','...12222222221..',
'..1222133222221.','.12221332221121.','.12222322211221.','1222222221223221',
'1221322222233321','1223322122223221','.12322131222221.','.12222333222121.',
'..122223222221..','...1222222211...','.....111111.....','................']
def encode(tile):
    return bytes(sum(((p>>bit)&1)<<(7-x) for x,p in enumerate(row)) for row in tile for bit in (0,1))

def slice_tiles(pixels):
    return [encode([row[x:x+8] for row in pixels[y:y+8]]) for y in range(0,len(pixels),8) for x in range(0,len(pixels[0]),8)]

def array(name, data):
    vals = [str(v) for v in data]
    rows = [','.join(vals[i:i+20]) for i in range(0,len(vals),20)]
    return 'static const uint8_t '+name+'[] = {\n'+',\n'.join(rows)+'\n};\n'

def build():
    # Font starts with digits, then upper-case letters, slash and space.
    glyphs=[]
    for pattern in FONT.values():
        pixels=[[3]*8 for _ in range(8)]
        for y,bits in enumerate(pattern):
            for x in range(5):
                if bits & (16>>x):pixels[y][x+1]=0
        glyphs.append(encode(pixels))
    tiles=glyphs.copy()
    screen=[]
    for tile in slice_tiles(skyline()):
        if tile not in tiles:tiles.append(tile)
        screen.append(tiles.index(tile))
    # GBDK's unsigned background tiles share VRAM with sprite tiles.
    sprite_base=len(tiles)
    for sprite in (JET, BEACON, ROCK):
        pixels=[[int(c) if c!='.' else 0 for c in line] for line in sprite]
        assert all(len(row)==16 for row in pixels)
        tiles.extend(slice_tiles(pixels))
    assert len(tiles)<=256, len(tiles)
    return '#define SPRITE_BASE '+str(sprite_base)+'\n#define TILE_COUNT '+str(len(tiles))+'\n'+array('tiles',b''.join(tiles))+array('city_map',screen)

if __name__=='__main__':
    Path('art.h').write_text(build())
