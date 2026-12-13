"""Render the offline interface at the RG40XXV panel's native resolution."""
from functools import lru_cache
import json
from pathlib import Path
from PIL import Image as I, ImageDraw as D, ImageFont as F, ImageOps
from pack import Pack

here=Path(__file__).resolve().parent
rg=here.parents[2]
pack=Pack()
games=json.loads((rg/'game-center/data/games.json').read_text())
paper='#f4efdf'; ink='#172d34'; muted='#526b6a'; gold='#ffd16a'
fontdir=Path('/System/Library/Fonts')
@lru_cache(None)
def font(size, typ='regular'):
    if not fontdir.exists():
        fonts = Path('/usr/share/fonts')
        if typ in ('mono', 'latin'):
            name = 'DejaVuSansMono.ttf' if typ == 'mono' else 'DejaVuSans.ttf'
            return F.truetype(str(fonts/'truetype/dejavu'/name), size)
        weight = 'Bold' if typ == 'bold' else 'Regular'
        return F.truetype(str(fonts/'opentype/noto'/f'NotoSansCJK-{weight}.ttc'), size, index=2)
    if typ=='mono': return F.truetype(str(fontdir/'Menlo.ttc'),size)
    if typ=='latin': return F.truetype(str(fontdir/'Avenir Next Condensed.ttc'),size,index=0)
    return F.truetype(str(fontdir/'Hiragino Sans GB.ttc'),size,index=int(typ=='bold'))

def text(im,x,y,s,size,color=ink,typ='regular'):
    D.Draw(im).text((x,y),s,font=font(size,typ),fill=color,anchor='lt')
def box(im,xy,c): D.Draw(im).rectangle(xy,fill=c)
def line(im,xy,c,w=1): D.Draw(im).line(xy,fill=c,width=w)
def logo(im,x,y):
    d=D.Draw(im)
    d.rounded_rectangle((x,y,x+35,y+31),radius=8,fill=ink)
    for i,(a,b) in enumerate([(7,20),(14,12),(21,6)]):
        box(im,(x+a,y+b,x+a+4,y+24),['#79ccb6','#e5bd68','#ff8b59'][i])
def footer(im,controls):
    box(im,(0,438,639,479),ink)
    x=19
    for key,desc in controls:
        w=round(font(13,'mono').getlength(key))+12
        D.Draw(im).rounded_rectangle((x,449,x+w,470),radius=4,outline='#9eb7b3')
        text(im,x+6,453,key,13,paper,'mono');x+=w+5
        text(im,x,452,desc,15,'#e0ece1');x+=round(font(15).getlength(desc))+18
def base(key,cn,en,controls):
    im=I.new('RGB',(640,480),paper);logo(im,19,12)
    text(im,66,14,cn,25,ink,'bold')
    w=font(16,'latin').getlength(en);text(im,620-w,21,en,16,muted,'latin')
    line(im,(0,54,639,54),'#9baba3');footer(im,controls)
    pack.add('base/'+key,im)
base('home','口袋游廊','POCKET ARCADE',[('◀▶','切换'),('▲▼','选区域'),('A','打开')])
base('local','本机游戏','GAME LIBRARY',[('D-PAD','选游戏'),('L/R','翻页'),('A','开始'),('B','返回')])
base('store','游戏商店','GAME STORE',[('A','安装'),('X','双卡'),('SELECT','榜单'),('START','同步'),('B','返回')])
base('scores','成绩榜','HIGH SCORES',[('▲▼','翻页'),('START','同步'),('B','返回')])
base('cards','双卡目录','CARD LIBRARY',[('D-PAD','选平台'),('L/R','换卡'),('A','进入'),('B','返回')])
base('titles','双卡目录','CARD LIBRARY',[('D-PAD','选游戏'),('L/R','翻页'),('A','开始'),('B','返回')])
coast=I.open(here/'mist-coast.png').convert('RGB')
colors=['#2b5666','#5d4661','#23524b','#643d49','#374d72','#584d35']
systems={'GB':'Game Boy','FC':'Famicom','MD':'Mega Drive','SFC':'Super Famicom','GBA':'Game Boy Advance','PCE':'PC Engine'}
def waves(im,x,y,color):
    for t in range(4):
        line(im,[(x+i,y+t*6+[0,2,4,2][(i//4)%4]) for i in range(50)],color)
def art(im,game,shot):
    w,h=im.size
    if game and game['id']=='mist-atlas':
        scene=ImageOps.fit(coast,(int(w*.77),h),centering=(.52,.40))
        im.paste(scene,(w-scene.width,0))
        for x in range(0,w*2//3):
            a=min(1,max(0,(w*.67-x)/(w*.41)))
            if a: im.paste((13,20,46),(x,0,x+1,h),I.new('L',(1,h),int(255*a)))
    elif shot:
        art=ImageOps.fit(shot,(int(w*.51),h),method=I.Resampling.NEAREST,centering=(.5,.55))
        mask=I.new('L',art.size,255)
        for i in range(38): D.Draw(mask).line((i,0,i,h),fill=i*255//38)
        im.paste(art,(w-art.width,0),mask)
    else:
        waves(im,int(w*.65),int(h*.55),'#87a79b')
for i,g in enumerate(games+[None]):
    key=g['id'] if g else 'other'; color=colors[i%len(colors)] if g else '#2a4d56'
    shot=I.open(rg/'game-center/game-art'/(key+'.png')).convert('RGB') if g else None
    hero=I.new('RGB',(640,237),color);art(hero,g,shot)
    text(hero,24,21,systems.get(g['system'],g['system']).upper() if g else 'LOCAL ROM',15,'#a8e0ce','mono')
    if g:
        text(hero,21,61,g['title'],46,'#fff3d5','bold')
        text(hero,25,121,g['englishTitle'],25,'#c8e0da','latin')
        text(hero,25,177,g['genre'],17,'#fff3d5')
    pack.add('hero/'+key,hero)
    tile=I.new('RGB',(192,142), '#fcf9ee')
    if g:
        if key=='mist-atlas':pic=ImageOps.fit(coast,(192,82),centering=(.5,.40))
        else:
            pic=I.new('RGB',(192,82),color)
            crop=ImageOps.fit(shot,(146,82),method=I.Resampling.NEAREST,centering=(.5,.51));pic.paste(crop,(46,0))
            for t in range(3):line(pic,(9,51+t*5,30-t*3,51+t*5),'#aec3ae',2)
        tile.paste(pic,(0,0));text(tile,8,91,g['title'],19,ink,'bold')
        text(tile,8,119,g['system']+'  /  '+g['genre'],13,muted)
    else:
        box(tile,(0,0,191,81),color);waves(tile,70,27,'#91bdaf')
    pack.add('tile/'+key,tile)
    if g:
        wide=I.new('RGB',(288,79),color)
        wide.paste(ImageOps.fit(coast if key=='mist-atlas' else shot,(168,79),centering=(.5,.45)),(120,0))
        text(wide,10,24,g['system'],18,'#fff2cf','mono')
        pack.add('wide/'+key,wide)
def icon(im,x,y,n,fg):
    d=D.Draw(im)
    if n==0:
        for offset in (12,6,0):
            r=(x+offset,y+12-offset//2,x+24+offset,y+40-offset//2)
            d.rounded_rectangle(r,radius=3,fill=fg,outline=ink,width=2)
        box(im,(x+5,y+18,x+18,y+26),ink)
    elif n==1:
        for a,b in [(15,0),(0,7)]:
            d.polygon([(x+a,y+b+8),(x+a+8,y+b),(x+a+27,y+b),(x+a+27,y+b+32),(x+a,y+b+32)],fill=fg,outline=ink,width=2)
            for i in range(3): box(im,(x+a+10+i*5,y+b+3,x+a+12+i*5,y+b+11),ink)
    else:
        box(im,(x+2,y+15,x+38,y+38),fg); d.rectangle((x+2,y+15,x+38,y+38),outline=ink,width=2)
        for i in range(4): d.polygon([(x+2+i*9,y+3),(x+9+i*9,y+3),(x+12+i*9,y+15),(x+i*9,y+15)],fill=[ink,fg][i%2],outline=ink)
        box(im,(x+12,y+21,x+27,y+36),ink)
for i,(title,sub,tint) in enumerate([('本机游戏','LIBRARY','#badac5'),('双卡目录','TF1  /  TF2','#f2ca85'),('游戏商店','STORE','#ecc1a9')]):
    for hot in (0,1):
        im=I.new('RGB',(192,91),tint)
        icon(im,12,19,i,'#fff2cd')
        text(im,67,20,title,22,ink,'bold');text(im,68,56,sub,13,ink,'mono')
        if hot: D.Draw(im).rectangle((1,1,190,89),outline=ink,width=4)
        pack.add(f'nav/{i}/{hot}',im)
# Catalog platform illustrations with a distinct silhouette for each hardware family.
inventory = rg/'stock-support/catalog/games.tsv'
catalog = inventory.read_text() if inventory.is_file() else ''
platforms = (here/'platforms.txt').read_text().splitlines()
names=sorted(set(platforms) | {r.split('\t')[1] for r in catalog.splitlines()} | {'other'})
for idx,s in enumerate(names):
    active=('#d1ead5','#efc9ab','#ced5ec','#d0e4de','#f4dab0')[idx%5]
    im=I.new('RGB',(288,88),active);d=D.Draw(im)
    handheld=s in 'GB GBA GBC GG GW NDS PSP WS VB'.split()
    arcade=s in 'ATOMISWAVE CPS1 CPS2 CPS3 FBNEO HBMAME MAME NAOMI NEOGEO VARCADE'.split()
    x,y=194,14
    if handheld:
        d.rounded_rectangle((x,y,x+60,y+59),7,fill=ink);box(im,(x+9,y+6,x+48,y+29),active)
        box(im,(x+9,y+42,x+22,y+45),active);box(im,(x+14,y+38,x+17,y+50),active)
        for j in range(2):d.ellipse((x+37+9*j,y+43-5*j,x+43+9*j,y+49-5*j),fill=active)
    elif arcade:
        d.polygon([(x+12,y),(x+55,y),(x+57,y+8),(x+52,y+30),(x+62,y+39),(x+59,y+61),(x+4,y+61),(x+6,y+40),(x+16,y+32)],fill=ink)
        d.polygon([(x+21,y+9),(x+48,y+9),(x+45,y+29),(x+22,y+29)],fill=active);line(im,(x+16,y+41,x+52,y+41),active,2)
    else:
        d.polygon([(x-4,y+18),(x+14,y+5),(x+63,y+5),(x+73,y+15),(x+70,y+37),(x-4,y+37)],fill=ink)
        line(im,(x+6,y+17,x+62,y+17),active,2);line(im,(x+18,y+10,x+48,y+10),active,2)
        d.rounded_rectangle((x+11,y+44,x+58,y+63),8,fill=ink)
        box(im,(x+18,y+52,x+30,y+55),active);box(im,(x+22,y+48,x+25,y+59),active);d.ellipse((x+43,y+50,x+49,y+56),fill=active)
    text(im,13,18,s if s!='other' else 'ROM',min(26,225//max(1,len(s))),ink,'bold')
    pack.add('platform/'+s,im)
# One small antialiased glyph set for live filenames, counters and status.
strings=(rg/'stock-support/card-menu.c').read_text()+catalog+''.join(str(g) for g in games)+'左右换封面 游戏入口 本机已安装 全部游戏 浏览 手柄选择 开始游玩 暂无游戏通过USB安装 商店正在同步 暂无缓存成绩 选择 双卡目录不可用 无法启动 游戏菜单 已返回 平台 个款页 内置卡 外置卡 系统卡 本机记录 下载 次 外置 本机精选 已收录 模拟器 游戏库 无记录'
chars={chr(n) for n in range(32,127)}|{c for c in strings if ord(c)>127}
for c in sorted(chars):
    f=font(19);w=max(1,round(f.getlength(c)))
    g=I.new('RGB',(w,24));D.Draw(g).text((0,19),c,font=f,anchor='ls',fill='white')
    pack.add('g/%x'%ord(c),g)
(here.parent/'gallery-games.h').write_text("static const struct { const char *name, *id; } gallery_titles[] = {\n"+''.join(f'    {{"{g["filename"]}", "{g["id"]}"}},\n' for g in games)+"};\n")
dest=rg/'nerves-usb-dev/rootfs_overlay/usr/local/share/pocket-ui/gallery.pak'
dest.parent.mkdir(parents=True, exist_ok=True)
pack.save(dest)
print(dest, dest.stat().st_size)
