"""Pad the cartridge and write the standard big-endian Mega Drive checksum."""
import struct
import sys
from pathlib import Path

image = bytearray(Path(sys.argv[1]).read_bytes())
if len(image) < 0x204 or len(image) > 0x40000 or image[0x100:0x104] != b"SEGA":
    raise ValueError("unexpected cartridge image")
image.extend(b"\xff" * (0x40000 - len(image)))
checksum = sum(word for word, in struct.iter_unpack(">H", image[0x200:])) & 0xffff
struct.pack_into(">H", image, 0x18e, checksum)
Path(sys.argv[2]).write_bytes(image)
