"""Play every chapter with normal buttons and verify the three epilogues and cold saves."""
import argparse
from collections import deque
from pathlib import Path
import shutil
import struct
import sys
import tempfile
import zlib

from pyboy import PyBoy

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'mist-atlas'))
from atlas_data import COMMON, chapters, route, wrap

FONT='0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ/ '
MOVES={'up':-10,'down':10,'left':-1,'right':1}


class Run:
    def __init__(self, rom):
        self.rom=rom
        self.gb=PyBoy(str(rom),window='null',sound_emulated=False,
                      color_palette=[0xf9ebc5,0xbbcd9e,0x759f91,0x23414d])
        self.gb.set_emulation_speed(0)
        self.tick(150)
        assert self.text(1,0,10)=='MIST ATLAS'

    def tick(self,n):
        self.gb.tick(n,True)

    def tap(self,key,wait=18):
        self.gb.button_press(key)
        self.tick(3)
        self.gb.button_release(key)
        self.tick(wait)

    def tile(self,x,y):
        return self.gb.memory[0x9800+32*y+x]

    def text(self,x,y,n):
        return ''.join(FONT[v] if v<len(FONT) else '?' for v in
                       (self.tile(x+i,y) for i in range(n)))

    def export(self,path):
        pixels=self.gb.screen.ndarray[:,:,:3].repeat(3,axis=0).repeat(3,axis=1)
        def chunk(tag,p):
            return struct.pack('>I',len(p))+tag+p+struct.pack('>I',zlib.crc32(tag+p))
        path.write_bytes(b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',480,432,8,2,0,0,0))
                         +chunk(b'IDAT',zlib.compress(b''.join(b'\0'+row.tobytes() for row in pixels)))
                         +chunk(b'IEND',b''))

    def text_pixels(self):
        return self.gb.screen.ndarray[16:112,8:152,0].tobytes()

    def read(self, story,heading='TIDE LOG',check_ink=True):
        pages=len(wrap(story))//54
        first=None
        for pg in range(pages):
            assert self.text(1,0,len(heading))==heading, (story[:12], self.text(1,0,10))
            assert self.text(1,17,5)==f'{pg+1:02d}/{pages:02d}'
            if pg==0:
                first=self.text_pixels()
                if check_ink: assert len(set(first))>1
            self.tap('a')
        return first

    def walk(self,chapter,position,goal):
        terrain,_=route(chapter)
        queue=deque([(position,[])])
        seen={position}
        while queue:
            p,path=queue.popleft()
            if p==goal:break
            for k,delta in MOVES.items():
                n=p+delta
                if 0<=n<60 and abs(n%10-p%10)+abs(n//10-p//10)==1 and n not in seen and terrain[n] in (0,1,5):
                    seen.add(n)
                    queue.append((n,path+[k]))
        else:raise AssertionError('inaccessible objective')
        for k in path:
            self.tap(k,4)
        assert self.text(0,15,9)=='A INSPECT', (chapter,position,goal)
        self.tap('a')
        return goal

    def capture(self,species,retry):
        assert self.text(2,10,6)=='SIGNAL'
        if retry:
            self.tap('b')
            assert self.text(13,0,2)=='CH'
            self.tap('a')
            # Trigger a miss and verify that retreat/retry and mistakes preserve progress.
            while self.tile(2,11)!=39:self.tick(1)
            self.tap('a')
            assert self.text(2,15,2)=='00'
        required=2 if species<10 else 3
        for n in range(required):
            left=2+(species*3+n*5)%10
            for _ in range(220):
                if self.tile(2+left+1,11)==39:break
                self.tick(1)
            else:raise AssertionError('motion stopped')
            self.tap('a')
            if n+1<required:
                assert self.text(2,15,2)==f'{n+1:02d}'
        assert self.text(1,0,8)=='TIDE LOG'


def play(rom, decisions, artwork):
    h=Run(rom)
    if artwork:h.export(artwork)
    h.tap('a')
    cs=chapters()
    for ch,c in enumerate(cs):
        if ch==2:
            h.tap('a')
            assert h.text(1,17,2)=='02'
            snapshot=h.text_pixels()
            h.gb.stop()
            h=Run(rom)
            assert h.text(2,16,10)=='A CONTINUE'
            h.tap('a')
            assert h.text(1,17,2)=='02' and h.text_pixels()==snapshot
            h.tap('b')
        h.read(c['intro'])
        assert h.text(13,0,2)=='CH' and h.text(16,0,2)==f'{ch+1:02d}'
        if ch==0:
            h.tap('select')
            h.read(COMMON['help'],'FIELD GUIDE')
            h.tap('b')
            assert h.text(0,15,7)=='B TRACK'
            h.tap('b')
        _,positions=route(ch)
        p=positions[0]
        for stage,k in enumerate(('clue1','join0','clue2','join1','question')):
            p=h.walk(ch,p,positions[stage+1])
            if stage%2:
                h.capture(2*ch+stage//2, retry=(ch==0 and stage==1))
                k='join1' if stage==1 else 'join2'
            h.read(c[k])
            if stage==1 and ch==2:
                h.tap('start')
                assert h.text(1,13,5)=='05/05'
                h.tap('a')
                h.read(c['note0'],'FIELD NOTES')
                h.tap('b')
        pick=(decisions>>ch)&1
        if pick:h.tap('down')
        h.tap('a')
        h.read(c['after'+str(pick)])
    votes=bin(decisions).count('1')
    ending='ending'+('2' if votes==4 else '1' if votes>4 else '0')
    epilogue=h.read(COMMON[ending])
    assert h.text(1,11,16).startswith('16/16 COMPANIONS')
    h.tap('start')
    assert h.text(1,13,5)=='16/16'
    h.tap('a')
    h.read(cs[-1]['note1'],'FIELD NOTES')
    h.tap('b')
    h.gb.stop()
    h=Run(rom)
    h.tap('a')
    assert h.text(1,9,17)=='TIDE LOG COMPLETE'
    h.gb.stop(save=False)
    print(ending, '8 chapters, 16 companions, mid-page and post-game resumes passed',flush=True)
    return epilogue


if __name__=='__main__':
    args=argparse.ArgumentParser(description=__doc__)
    args.add_argument('--artwork',type=Path)
    opt=args.parse_args()
    result=[]
    for choices in (0,255,85):
        with tempfile.TemporaryDirectory() as folder:
            rom=Path(folder)/'MistAtlas.gb'
            shutil.copyfile(ROOT/'mist-atlas'/rom.name,rom)
            result.append(play(rom,choices,opt.artwork if not result else None))
    assert len(set(result))==3
