"""Keyed little-endian RGB565 sprite sheets, read by gallery.c."""
import struct
from PIL import Image, ImageChops
from tempfile import TemporaryFile


class Pack:
    def __init__(self):
        self.pixels = TemporaryFile()
        self.index = {}

    def add(self, key, image):
        if key in self.index or len(key.encode()) >= 64:
            raise ValueError(key)
        self.index[key] = (*image.size, self.pixels.tell())
        r, g, b = image.convert("RGB").split()
        # Pillow performs channel quantization in native code.
        lo = ImageChops.add(
            b.point(lambda n: n >> 3), g.point(lambda n: (n >> 2 & 7) << 5))
        hi = ImageChops.add(
            r.point(lambda n: n & 248), g.point(lambda n: n >> 5))
        self.pixels.write(Image.merge("LA", (lo, hi)).tobytes())

    def save(self, path):
        import shutil
        table = 8 + len(self.index)*72
        with open(path, "wb") as f:
            f.write(struct.pack("<4sI", b"PAG1", len(self.index)))
            for key, (w, h, pos) in sorted(self.index.items()):
                f.write(struct.pack("<64sHHI", key.encode(), w, h, table+pos))
            self.pixels.seek(0)
            shutil.copyfileobj(self.pixels, f)
