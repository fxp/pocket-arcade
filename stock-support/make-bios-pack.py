"""Read regular firmware resources from the owner's stock TF1 into a private runtime archive."""
import argparse
import importlib.util
import posixpath
from pathlib import Path
import tarfile

parser = argparse.ArgumentParser()
parser.add_argument("image", type=Path)
parser.add_argument("archive", type=Path)
args = parser.parse_args()
helper = Path(__file__).with_name("make-core-pack.py")
spec = importlib.util.spec_from_file_location("stock_core", helper)
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)
with args.image.open("rb") as image, tarfile.open(args.archive, "x:gz", compresslevel=2) as archive:
    fs = module.partitions(image)["appfs"]
    def walk(directory, relative):
        for name, node in sorted(directory.listdir().items()):
            if name in {".", ".."} or "/" in name:
                continue
            path = posixpath.join(relative, name)
            if node.filetype == 16384:
                walk(node, path)
            elif node.filetype == 32768 and node.size:
                item = tarfile.TarInfo(path)
                item.size = node.size
                item.mode = 0o644
                archive.addfile(item, node.open())
    walk(fs.get("/deep/retro/system"), "bios")
