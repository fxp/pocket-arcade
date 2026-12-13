#!/bin/sh
# Pocket Arcade for RG40XXV. Requires Python 3, PySDL2 and Pillow.
export PYSDL2_DLL_PATH=/usr/lib
exec python3 - "$@" <<'PY'
import ctypes
import fcntl
import hashlib
import json
import os
from pathlib import Path
import queue
import re
import secrets
import struct
import threading
from urllib.error import HTTPError, URLError
from urllib.parse import urlsplit
from urllib.request import build_opener, HTTPRedirectHandler, Request

BASE = 'https://pocket-arcade-rg.chopinfeng.chatgpt.site'
CARD = Path('/mnt/sdcard')
MAX_ROM = 8 * 1024 * 1024


class StoreError(Exception):
    pass


class FixedOrigin(HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        raise StoreError('服务器地址已变更，请更新商店应用。')


def fetch(path):
    url = urlsplit(path)
    if not path.startswith('/') or path.startswith('//') or url.scheme or url.netloc or url.fragment or '\\' in path:
        raise StoreError('商店提供的下载地址无效。')
    return build_opener(FixedOrigin).open(
        Request(BASE + path, headers={'User-Agent': 'PocketArcade-RG40XXV/1'}),
        timeout=12)


def catalog():
    with fetch('/api/catalog?v=2') as reply:
        data = reply.read(512 * 1024 + 1)
    if len(data) > 512 * 1024:
        raise StoreError('游戏目录过大，请稍后重试。')
    listing = json.loads(data)
    if not isinstance(listing, dict) or listing.get('version') not in (1,2) or not isinstance(listing.get('games'), list):
        raise StoreError('游戏目录格式已变更，请更新商店。')
    result = []
    seen = set()
    for g in listing['games']:
        if not isinstance(g, dict) or g.get('system') not in ('GB','FC'):
            continue
        if not all(isinstance(g.get(k), str) and g[k].strip()
                   for k in ('title', 'filename', 'sha256', 'download')):
            raise StoreError('游戏资料不完整。')
        name = g['filename']
        if (not re.fullmatch(r'[A-Za-z0-9][A-Za-z0-9 ._-]{0,90}\.(?:gb|nes)', name, re.I)
                or not name.lower().endswith('.nes' if g['system']=='FC' else '.gb')
                or not re.fullmatch(r'[0-9a-f]{64}', g['sha256'])
                or type(g.get('size')) != int or not 0 < g['size'] <= MAX_ROM
                or type(g.get('downloads')) != int or g['downloads'] < 0
                or name.casefold() in seen):
            raise StoreError('游戏目录包含无效条目。')
        seen.add(name.casefold())
        result.append(g)
    return result


def game_directory(system='GB'):
    for line in Path('/proc/self/mountinfo').read_text().splitlines():
        mount, sep, device = line.partition(' - ')
        fields = mount.split()
        source = device.split()
        if (sep and len(fields) > 5 and fields[4] == str(CARD)
                and len(source) > 1 and source[0] in ('vfat', 'exfat')
                and re.fullmatch(r'/dev/mmcblk[12](p1)?', source[1])
                and 'rw' in fields[5].split(',')):
            folder = CARD / 'Roms' / system
            if folder.is_dir() and folder.resolve() == folder and folder.stat().st_dev == CARD.stat().st_dev:
                return folder
    raise StoreError('请插入 TF2 游戏卡，确认卡内有 Roms/GB 目录。')


def install(g):
    folder = game_directory(g['system'])
    name, expected, size = g['filename'], g['sha256'], g['size']
    tmp = '.pocket-' + secrets.token_hex(10) + '.part'
    dfd = os.open(folder, os.O_RDONLY | os.O_DIRECTORY)
    created = False
    try:
        fcntl.flock(dfd, fcntl.LOCK_EX | fcntl.LOCK_NB)
        with fetch(g['download']) as reply:
            fd = os.open(tmp, os.O_WRONLY | os.O_CREAT | os.O_EXCL | os.O_NOFOLLOW, 0o644, dir_fd=dfd)
            created = True
            total = 0
            with os.fdopen(fd, 'wb') as out:
                while True:
                    block = reply.read(min(65536, size + 1 - total))
                    if not block:
                        break
                    total += len(block)
                    if total > size:
                        raise StoreError('文件长度不符，已取消安装。')
                    out.write(block)
                out.flush()
                os.fsync(out.fileno())
        if total != size:
            raise StoreError('下载未完成，请重试。')
        sha = hashlib.sha256()
        with os.fdopen(os.open(tmp, os.O_RDONLY | os.O_NOFOLLOW, dir_fd=dfd), 'rb') as saved:
            for block in iter(lambda: saved.read(65536), b''):
                sha.update(block)
        if sha.hexdigest() != expected:
            raise StoreError('文件校验失败，请重试。')
        location = game_directory().stat()
        pinned = os.fstat(dfd)
        if (location.st_dev, location.st_ino) != (pinned.st_dev, pinned.st_ino):
            raise StoreError('游戏卡在下载时已更换。')
        os.replace(tmp, name, src_dir_fd=dfd, dst_dir_fd=dfd)
        created = False
        os.fsync(dfd)
    finally:
        if created:
            os.unlink(tmp, dir_fd=dfd)
        os.close(dfd)
    return '已安装 ' + name + '。返回外置卡 GB 分类即可游玩。'


def explain(error):
    if isinstance(error, StoreError):
        return str(error)
    if isinstance(error, HTTPError):
        return '服务器返回 HTTP %d，请稍后再试。' % error.code
    if isinstance(error, (URLError, TimeoutError, ConnectionError)):
        return '无法连接商店，请检查 Wi-Fi 和掌机日期后重试。'
    if isinstance(error, (ValueError, KeyError, TypeError)):
        return '服务器没有返回有效的游戏目录。'
    if isinstance(error, OSError):
        return '操作失败，请检查网络和 TF2 剩余空间。'
    return '无法完成操作，请重试。'


class Store:
    def __init__(self):
        self.games = []
        self.rank = False
        self.index = 0
        self.detail = False
        self.busy = None
        self.notice = ''
        self.done = queue.Queue()

    def start(self, op):
        if self.busy:
            return
        self.busy = op
        self.notice = ''
        action = catalog if op == 'list' else lambda: install(self.games[self.index])

        def work():
            try:
                self.done.put((True, action()))
            except Exception as e:
                self.done.put((False, explain(e)))
        threading.Thread(target=work, daemon=True).start()

    def sort(self):
        self.games.sort(key=lambda g: ((-g['downloads'] if self.rank else 0), g['title'], g['filename']))

    def update(self):
        try:
            ok, data = self.done.get_nowait()
        except queue.Empty:
            return False
        task, self.busy = self.busy, None
        if task == 'list' and ok:
            self.games = data
            self.sort()
            self.index = 0
            self.notice = '' if data else '还没有可下载的 GB 游戏。'
        else:
            self.notice = data
        return True

    def press(self, key):
        if self.busy:
            return True
        if key == 'back':
            if not self.detail:
                return False
            self.detail = False
            self.notice = ''
        elif key == 'ok':
            if not self.games:
                self.start('list')
            elif self.detail:
                self.start('rom')
            else:
                self.detail = True
        elif not self.detail and key == 'refresh':
            self.start('list')
        elif not self.detail and key in ('left', 'right'):
            self.rank = not self.rank
            self.index = 0
            self.sort()
        elif not self.detail and self.games and key in ('up', 'down'):
            self.index = (self.index + (1 if key == 'down' else -1)) % len(self.games)
        return True


class Display:
    def __init__(self, sdl, fontfile):
        from PIL import Image, ImageDraw, ImageFont
        self.sdl = sdl
        self.page = Image.new('RGBA', (640, 480), '#112720')
        self.draw = ImageDraw.Draw(self.page)
        self.font = {s: ImageFont.truetype(fontfile, s) for s in (16, 18, 20, 24, 30, 34)}
        self.window = sdl.SDL_CreateWindow(b'Pocket Arcade', 0, 0, 640, 480, sdl.SDL_WINDOW_FULLSCREEN_DESKTOP)
        if not self.window:
            raise RuntimeError(sdl.SDL_GetError())
        self.renderer = sdl.SDL_CreateRenderer(self.window, -1, sdl.SDL_RENDERER_ACCELERATED)
        if not self.renderer:
            self.renderer = sdl.SDL_CreateRenderer(self.window, -1, sdl.SDL_RENDERER_SOFTWARE)
        if not self.renderer:
            raise RuntimeError(sdl.SDL_GetError())
        self.texture = sdl.SDL_CreateTexture(self.renderer, sdl.SDL_PIXELFORMAT_RGBA32,
                                             sdl.SDL_TEXTUREACCESS_STREAMING, 640, 480)
        if not self.texture:
            raise RuntimeError(sdl.SDL_GetError())

    def text(self, xy, msg, size=20, color='#edeee2', width=570):
        f = self.font[size]
        line = str(msg)[:256]
        if self.draw.textlength(line, font=f) > width:
            while line and self.draw.textlength(line + '…', font=f) > width:
                line = line[:-1]
            line += '…'
        self.draw.text(xy, line, fill=color, font=f)

    def wrap(self, xy, text, lines, width=566):
        x, y = xy
        line = ''
        for char in str(text)[:512]:
            if self.draw.textlength(line + char, font=self.font[20]) > width:
                self.text((x, y), line)
                y += 29
                lines -= 1
                if not lines:
                    return
                line = ''
            line += char
        self.text((x, y), line)

    def paint(self, store):
        accent = '#c7ef80'
        dark = '#112720'
        muted = '#afc2b6'
        self.draw.rectangle((0, 0, 640, 480), fill=dark)
        self.text((26, 17), '口袋游廊', 34)
        self.text((476, 32), 'POCKET ARCADE', 16, accent)
        self.draw.line((24, 76, 616, 76), fill='#50705f', width=2)
        games = store.games
        if store.detail and games:
            g = games[store.index]
            self.text((27, 96), g.get('englishTitle') or g['filename'], 18, accent)
            self.text((25, 128), g['title'], 34)
            self.text((26, 193), f"GB  /  {g.get('genre', '')}  /  {g['size'] / 1024:g} KiB", 20, muted)
            self.wrap((26, 239), g.get('summary', ''), 3)
            if not store.busy and not store.notice:
                self.text((26, 356), 'A   下载到游戏卡', 24, accent)
            footer = 'B  返回' if not store.busy else '写入时请保持游戏卡连接'
        else:
            self.text((26, 90), '下载排行' if store.rank else '游戏目录', 24, accent)
            self.text((437, 100), '◀  切换栏目  ▶', 18, muted)
            begin = max(0, store.index - 3)
            for i, g in enumerate(games[begin:begin + 4], begin):
                y = 137 + (i - begin) * 56
                selected = i == store.index
                self.draw.rounded_rectangle((24, y, 616, y + 49), radius=6, fill=accent if selected else '#21392f')
                fg = dark if selected else '#edeee2'
                x = 40
                if store.rank:
                    self.text((x, y + 12), str(i + 1), 20, fg, 48)
                    x = 92
                self.text((x, y + 9), g['title'], 24, fg, 402)
                self.text((500, y + 14), f"{g['downloads']} 次", 16, fg, 106)
            footer = '↑ ↓  选择     A  查看     X  刷新     B  退出'
        if store.busy:
            self.text((26, 383), '正在获取游戏目录…' if store.busy == 'list' else '正在下载并校验…', 20, accent)
        elif store.notice:
            self.wrap((26, 377), store.notice, 2)
            if not games:
                footer = 'A  重试     B  退出'
        self.draw.line((24, 434, 616, 434), fill='#50705f')
        self.text((26, 445), footer, 18, muted)
        pixels = self.page.tobytes()
        sdl = self.sdl
        if sdl.SDL_UpdateTexture(self.texture, None, pixels, 640 * 4) < 0:
            raise RuntimeError(sdl.SDL_GetError())
        sdl.SDL_RenderCopy(self.renderer, self.texture, None, None)
        sdl.SDL_RenderPresent(self.renderer)

    def close(self):
        self.sdl.SDL_DestroyTexture(self.texture)
        self.sdl.SDL_DestroyRenderer(self.renderer)
        self.sdl.SDL_DestroyWindow(self.window)


EVENT = struct.Struct('@llHHi')


def button(event_type, code, value):
    if event_type == 1 and value == 1:
        return {304: 'ok', 305: 'back', 307: 'refresh', 312: 'back'}.get(code)
    if event_type == 3 and value in (-1, 1):
        return {(16, -1): 'left', (16, 1): 'right', (17, -1): 'up', (17, 1): 'down'}.get((code, value))
    return None


def main():
    import sdl2 as sdl

    if sdl.SDL_Init(sdl.SDL_INIT_VIDEO | sdl.SDL_INIT_EVENTS) != 0:
        raise RuntimeError(sdl.SDL_GetError())
    font = '/mnt/vendor/bin/default.ttf'
    try:
        display = Display(sdl, font)
        # The stock RG40XXV maps its built-in pad to event1.
        pad = os.open('/dev/input/event1', os.O_RDONLY | os.O_NONBLOCK)
        try:
            store = Store()
            store.start('list')
            display.paint(store)
            event = sdl.SDL_Event()
            while True:
                dirty = store.update()
                while sdl.SDL_PollEvent(ctypes.byref(event)):
                    if event.type == sdl.SDL_QUIT and not store.busy:
                        return
                try:
                    events = os.read(pad, EVENT.size * 16)
                except BlockingIOError:
                    events = b''
                for _, _, event_type, code, value in EVENT.iter_unpack(events):
                    key = button(event_type, code, value)
                    if key:
                        if not store.press(key):
                            return
                        dirty = True
                if dirty:
                    display.paint(store)
                sdl.SDL_Delay(25)
        finally:
            os.close(pad)
            display.close()
    finally:
        sdl.SDL_Quit()


if __name__ == '__main__':
    main()
PY
