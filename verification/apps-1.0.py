"""Exercise the released ROMs in PyBoy; optionally export their actual screens."""
import argparse
from pathlib import Path
import re
import struct
import zlib

from pyboy import PyBoy

ROOT = Path(__file__).resolve().parents[1]
FONT = '0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ/ '
DIRS = ['up', 'left', 'down', 'right']


class Handheld:
    def __init__(self, slug, palette, artwork):
        self.slug, self.artwork = slug, artwork
        self.gb = PyBoy(str(next((ROOT/slug).glob('*.gb'))), window='null',
                        sound_emulated=True, color_palette=palette)
        self.gb.set_emulation_speed(0)
        self.tick(200)
        definitions = (ROOT/slug/'art.h').read_text()
        self.maps = {key: tuple(map(int, re.findall(r'\d+', values)))
                     for key, values in re.findall(r'(\w+)\[\] = \{([^}]*)\}', definitions)}

    def tick(self, frames):
        self.gb.tick(frames, True)

    def tap(self, key):
        self.gb.button_press(key)
        self.tick(3)
        self.gb.button_release(key)
        self.tick(3)

    def tile(self, x, y):
        return self.gb.memory[0x9800 + y*32 + x]

    def label(self, x, y, count):
        return ''.join(FONT[t] if t < len(FONT) else '?' for t in
                       (self.tile(x+i, y) for i in range(count)))

    def square(self, x, y, width):
        return tuple(self.tile(x+i, y+j) for j in range(width) for i in range(width))

    def cover(self):
        if not self.artwork:
            return
        data = self.gb.screen.ndarray[:,:,:3].repeat(3, axis=0).repeat(3, axis=1)

        def chunk(tag, body):
            return struct.pack('>I', len(body)) + tag + body + struct.pack('>I', zlib.crc32(tag+body))
        png = (b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB',480,432,8,2,0,0,0))
               + chunk(b'IDAT', zlib.compress(b''.join(b'\0'+row.tobytes() for row in data), 9))
               + chunk(b'IEND', b''))
        (ROOT/'game-center/game-art'/f'{self.slug}.png').write_bytes(png)

    def close(self):
        self.gb.stop(save=False)


def garden(art):
    h = Handheld('lantern-grove', [0xffe4a3,0xdfab63,0x8c6458,0x352d40], art)
    assert h.label(1,0,13) == 'LANTERN GROVE'
    beds = [[12], [6,18], [2,12,22], [0,8,16,24], [1,9,12,15,23], [2,5,8,12,16,19,22]]
    for n, solution in enumerate(beds):
        assert h.label(5,2,1) == str(n+1)
        if n == 3:
            h.cover()
        h.tap('left')
        before = [h.square(5+2*(i%5),4+2*(i//5),2) for i in range(25)]
        h.tap('a')
        assert h.label(17,2,2) == '01'
        h.tap('b')
        after = [h.square(5+2*(i%5),4+2*(i//5),2) for i in range(25)]
        assert before == after and h.label(17,2,2) == '00'
        h.tap('start')
        index = 12
        for cell in solution:
            while index//5 != cell//5:
                step = 5 if index < cell else -5
                h.tap('down' if step > 0 else 'up')
                index += step
            while index != cell:
                step = 1 if index < cell else -1
                h.tap('right' if step > 0 else 'left')
                index += step
            h.tap('a')
        assert h.label(1,15,12) == ('GARDEN IN BL' if n == 5 else 'THIS BED IS ')
        h.tap('a')
    assert h.label(5,2,1) == '1'
    h.close()


def echo(art):
    h = Handheld('echo-buoys', [0xdcfff2,0x8ed6c4,0x447e93,0x1e354e], art)
    assert h.label(1,0,10) == 'ECHO BUOYS'
    locations = [(8,3),(4,7),(8,10),(12,7)]

    def listen():
        sequence, prev = [], None
        for _ in range(420):
            if h.label(1,15,9) == 'YOUR TURN':
                return sequence
            active = next((d for d,(x,y) in enumerate(locations)
                           if h.square(x,y,3) == h.maps[f'buoy_{d}1']), None)
            if active is not None and active != prev:
                sequence.append(active)
                if len(sequence) == 3:
                    h.cover()
            prev = active
            h.tick(1)
        raise AssertionError('no response window')
    h.tap('a')
    first, = listen()
    h.tap(DIRS[(first+1)%4])
    assert h.label(1,15,11) == 'SIGNAL LOST'
    h.tap('a')
    for n in range(1,9):
        sequence = listen()
        assert len(sequence) == n, (n, sequence)
        if n == 3:
            h.tap('b')
            assert listen() == sequence
        for direction in sequence:
            h.tap(DIRS[direction])
        h.tick(14)
    assert h.label(1,15,17) == 'HARBOR IN HARMONY'
    h.tap('a')
    assert len(listen()) == 1
    h.close()


def tempo(art):
    h = Handheld('tide-tempo', [0xffe9c4,0xe4b887,0xad7864,0x412f3b], art)
    assert h.label(2,10,3) == '096' and h.label(16,10,1) == '4'
    h.tap('left')
    h.tap('up')
    assert h.label(2,10,3) == '097' and h.label(16,10,1) == '3'
    h.tap('a')
    assert h.label(1,13,7) == 'A PAUSE'
    changes, indices, tones = [], [], []
    previous = None
    for frame in range(370):
        current = next((i for i in range(3) if h.tile(4+2*i,11) == i+1), None)
        if current is not None and current != previous:
            changes.append(frame)
            indices.append(current)
        tones.append(h.gb.memory[0xff26] & 2)
        previous = current
        h.tick(1)
        if frame == 31:
            h.cover()
    assert any(tones) and indices[:6] == [0,1,2,0,1,2], indices
    assert all(35 <= b-a <= 39 for a,b in zip(changes[1:],changes[2:])), changes
    h.tap('b')
    assert h.label(11,13,7) == 'B SOUND'
    for _ in range(85):
        assert not h.gb.memory[0xff26] & 2
        h.tick(1)
    h.tap('start')
    assert h.label(1,13,7) == 'A START'
    for button, limit in [('up',240), ('down',30)]:
        h.gb.button_press(button)
        h.tick(950)
        h.gb.button_release(button)
        h.tick(3)
        assert int(h.label(2,10,3)) == limit
    h.close()


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--artwork', action='store_true')
    options = parser.parse_args()
    for test in (garden, echo, tempo):
        test(options.artwork)
        print(test.__name__, 'passed')
