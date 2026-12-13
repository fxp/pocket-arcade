"""Build the cartridge's banked dialogue, playable routes and font subset."""
from collections import deque
import gzip
from pathlib import Path
import random
import re

ROOT = Path(__file__).resolve().parent
OUT = ROOT/'build'
COLS, ROWS, FONT_BANK = 9, 6, 11
KEYS = 'place intro clue1 species0 join1 clue2 species1 join2 question option0 option1 after0 after1 note0 note1'.split()
COMMON = dict(
    title='雾潮图鉴', subtitle='寻回失落的航路', clue='调查潮痕', track='追踪潮兽', tower='前往潮台',
    meet='在亮区内按Ａ共鸣', miss='错过了，再听一拍', hit='听见了，再试一次', choose='你决定怎样做？',
    library='潮兽图鉴', newrun='重新启程？', prompter='Ａ确认　Ｂ返回', newhelp='选项键查看指引',
    help='沿路调查闪动的路标。方向键行走；靠近路标或潮兽，按Ａ调查。地图上按Ｂ显示或收起方位和距离。遇到潮兽时，让游标进入亮区再按Ａ；失手可以重试。开始键翻阅已结伴的图鉴，选择键重读指引。进度自动记录。退出掌机游戏时，请按菜单键返回游戏库。',
    empty='尚未结伴。沿潮痕前进，第一位伙伴就在不远处。',
    ending0='尾声　往来的灯。三个月后，折纸港换了新的班次牌。正式航线最下面，留着一行每天可以擦写的空格，专给迟到的人、小船和正在迁徙的潮兽。你外婆没有铜像。每到四时十七分，卖豆花的、掌舵的、去上学的轮流报潮，那是港口给她留下的工作，也是给大家的。小汀已经学会把鞋买得大半号，她说以后还有得走。',
    ending1='尾声　退潮的路。三个月后，有些小路依旧没有画进公共地图。想走的人要先去芦田问鸟什么时候出巢，到盐井问当班的人哪处能落脚。你把潮册留给后来者，每位借走它的人都要归还一个新发现的声音。时生归还的是妹妹睡着时轻轻的呼吸。听完这一页，整座港口安静了一小会儿。',
    ending2='尾声　两张潮图。三个月后，港口把潮图印成了可以分开的两层。一层标航班和避难处，免费挂在渡亭；一层由岸上的居民和巡林人每季重画。两层叠起来时，才看得见完整的白鹭号。你把最后一张渡票投入旧邮筒。这次终点清清楚楚写着“家”。当天下午，阿斐的豆花卖完了，大家就坐着聊了一会儿。'
)
ROUTES = [
    ['..gg.w..g.', '.hw..w.g..', 'ggw.==.hh.', '...g.w....', '.ww..w.g..', '.gg..=..g.'],
    ['gg..ww.g.g', '.wgg.wg.gg', '.w..=..w..', 'g..ggg.wg.', '.gg.ww.=..', 'g...gg..g.'],
    ['.r..w.r.r.', '..w.w..r..', 'r.=..r..w.', '..w..w..=.', 'r..r.=..w.', '..r..w.r..'],
    ['..t.r..t..', '.t..rr..t.', '..r..t....', 'r...t..r..', '.t.r.r..t.', '..r....r..'],
    ['.h.g.ww..g', '..w..==.h.', 'ggw..ww...', 'h....g..h.', '..w.==..g.', '.g...ww.h.'],
    ['..w.r..w..', '.r=..w.=r.', '..w..=..w.', 'r...wwr.=.', '.w.r..w...', '..r...=..r'],
    ['.t....h.t.', '.r.w..r...', '...=....h.', '.t.w.tr...', '.....=..t.', 'h.r..w....'],
    ['.g..rr.w..', '...w...=..', 'tg.=.r.wg.', '...w...t..', '.r...t..r.', '..gg...g..']
]


def chapters():
    result = []
    for line in (ROOT/'story.txt').read_text().splitlines():
        if line.startswith('['):
            number,name=line[1:-1].split('　',1)
            result.append({'name': name})
        elif line:
            k,v = line.split('=',1)
            assert k not in result[-1]
            if k=='intro':
                v='第'+number+'章　'+name+'。'+v
            result[-1][k] = v
    assert len(result) == 8 and all(set(c) == set(KEYS) | {'name'} for c in result)
    return result


def route(index):
    cells = ''.join(ROUTES[index])
    assert len(cells) == 60
    open_cells = {i for i,c in enumerate(cells) if c not in 'wrth'}
    def distance(start):
        dist, q = {start: 0}, deque([start])
        while q:
            p = q.popleft()
            for n in (p-10,p+10,p-1,p+1):
                if n in open_cells and n not in dist and abs(n%10-p%10)+abs(n//10-p//10)==1:
                    dist[n] = dist[p]+1
                    q.append(n)
        return dist
    rng = random.Random(773 + index)
    positions = [0]
    for _ in range(5):
        d = distance(positions[-1])
        choices = sorted(p for p in d if p not in positions and d[p] >= max(d.values())-2)
        positions.append(rng.choice(choices))
    return ['.grw t=h'.replace(' ','').index(c) for c in cells], positions


def wrap(text):
    # Keep closing punctuation on the same line as the preceding character.
    chunks = []
    while text:
        width = min(COLS, len(text))
        while width > 1 and width < len(text) and text[width] in '。！？，、：；”）':
            width -= 1
        if width > 1 and text[width-1] in '“（':
            width -= 1
        chunks.append(text[:width].ljust(COLS, '　'))
        text = text[width:]
    while len(chunks) % ROWS:
        chunks.append('　'*COLS)
    return ''.join(chunks)


def array(ctype, name, values):
    return 'const %s %s[] = {\n%s\n};\n' % (ctype, name, ',\n'.join(','.join(map(str, values[k:k+24])) for k in range(0,len(values),24)))


def build():
    OUT.mkdir(exist_ok=True)
    cs=chapters()
    groups=[list(COMMON.items())]+[[(k,c[k]) for k in ['name',*KEYS]] for c in cs]
    alphabet=sorted(set(''.join(v for docs in groups for _,v in docs)) | {'　'})
    ids={c:((i//448)<<9)|(i%448) for i,c in enumerate(alphabet)}
    with gzip.open(ROOT/'unifont.hex.gz','rt') as stream:
        glyphs = {chr(int(code,16)):bytes.fromhex(bits.strip()) for code,bits in
                  (line.split(':') for line in stream) if chr(int(code,16)) in ids}
    assert set(glyphs)==set(ids), set(ids)-set(glyphs)
    headers=['#pragma once\n#include <stdint.h>\ntypedef struct {uint8_t bank, pages, length; const uint16_t *text;} Doc;']
    dispatch=[]
    for bank,group in enumerate(groups,1):
        unit=[f'#pragma bank {bank}\n#include <stdint.h>']
        for key,value in group:
            symbol=f'd{bank}_{key}'
            if bank < 3:
                name=('D_' if bank==1 else 'K_')+key.upper()
                code=len(dispatch) if bank==1 else len(unit)-1
                headers.append(f'#define {name} {code}')
            data=wrap(value)
            unit.append(array('uint16_t',symbol,[ids[c] for c in data]))
            headers.append(f'extern const uint16_t {symbol}[];')
            dispatch.append('{%d,%d,%d,%s}' % (bank,len(data)//54,min(len(value),255),symbol))
        (OUT/f'chapter{bank}.c').write_text('\n'.join(unit))
    headers += [f'#define CHAPTER_BASE {len(COMMON)}', f'#define FIELDS {len(groups[1])}',
                'static const Doc docs[] = {'+',\n'.join(dispatch)+'};']
    font_ptrs=[]
    for j in range(0,len(alphabet),448):
        name=f'font{j//448}'
        bits=[]
        for c in alphabet[j:j+448]:
            raw=glyphs[c]
            if len(raw)==16:
                raw=b''.join((row<<4).to_bytes(2,'big') for row in raw)
            assert len(raw)==32, c
            for half_y in (0,8):
                for half_x in (0,1):
                    bits += [raw[2*(y+half_y)+half_x] for y in range(8)]
        (OUT/f'{name}.c').write_text(f'#pragma bank {FONT_BANK+j//448}\n#include <stdint.h>\n'+array('uint8_t',name,bits))
        headers.append(f'extern const uint8_t {name}[];')
        font_ptrs.append(name)
    assert FONT_BANK+len(font_ptrs)<=16
    headers.extend([f'#define FONT_BANK {FONT_BANK}', 'static const uint8_t *const fonts[] = {'+','.join(font_ptrs)+'};'])
    for i in range(8):
        terrain,points=route(i)
        headers.extend([array('uint8_t',f'land{i}',terrain),array('uint8_t',f'points{i}',points)])
    for symbol in ('land','points'):
        headers.append(f'static const uint8_t *const {symbol}[] = '+'{'+','.join(f'{symbol}{i}' for i in range(8))+'};')
    (OUT/'story.h').write_text('\n'.join(headers))
    print(f'{len(alphabet)} Chinese glyphs, {len(dispatch)} passages, {sum(len(wrap(s))//54 for g in groups for _,s in g)} pages')


if __name__=='__main__':
    build()
