"""Build a private thumbnail cache from the Imgs folders in a user's card backup."""
import argparse
import csv
from io import BytesIO
from pathlib import Path, PurePosixPath
import sys
from PIL import Image, ImageOps, ImageFilter, ImageEnhance
from dissect.fat import FATFS
from dissect.util.stream import RangeStream

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/"nerves-usb-dev/player/art"))
from pack import Pack

parser = argparse.ArgumentParser()
parser.add_argument("catalog", type=Path)
parser.add_argument("backup", type=Path)
parser.add_argument("slot", choices=["TF1", "TF2"])
parser.add_argument("offset", type=int, help="byte offset of the FAT partition")
parser.add_argument("output", type=Path)
args = parser.parse_args()
pack = Pack()
with args.backup.open("rb") as disk, args.catalog.open() as table:
    fs = FATFS(RangeStream(disk, args.offset, args.backup.stat().st_size-args.offset))
    folders = {}
    for key, system, path, title, ext, slot in csv.reader(table, delimiter="\t"):
        if slot != args.slot:
            continue
        rom = PurePosixPath(path)
        folder = str(rom.parent/"Imgs")
        if folder not in folders:
            try:
                folders[folder] = {e.name.casefold(): e for e in fs.get(folder).iterdir()}
            except FileNotFoundError:
                folders[folder] = {}
        entry = folders[folder].get((rom.stem+".png").casefold())
        if entry:
            with Image.open(BytesIO(entry.open().read())) as im:
                art = im.convert("RGBA")
                art.thumbnail((288, 160), Image.Resampling.LANCZOS)
                flat = Image.new("RGB", art.size, "#17242e")
                flat.paste(art, mask=art.getchannel("A"))
                thumb = ImageOps.fit(flat, (288, 79)).filter(ImageFilter.GaussianBlur(9))
                thumb = ImageEnhance.Brightness(thumb).enhance(.45)
                flat.thumbnail((288, 79), Image.Resampling.LANCZOS)
                thumb.paste(flat, ((288-flat.width)//2, (79-flat.height)//2))
                pack.add(key, thumb)
pack.save(args.output)
print(len(pack.index), "card images in", args.output)
