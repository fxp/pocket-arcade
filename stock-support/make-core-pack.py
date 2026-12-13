#!/usr/bin/env python3
"""Extract this RG40XXV stock image's ARMHF cores and their DT_NEEDED library closure.

Requires Python 3 and dissect.extfs. The input TF1 image is opened read-only.
Example: python make-core-pack.py TF1.img /path/to/new/armhf
"""
import argparse
import hashlib
import json
import posixpath
from pathlib import Path
import struct

from dissect.extfs import ExtFS
from dissect.util.stream import RangeStream


def partitions(image):
    image.seek(512)
    header = image.read(512)
    if header[:8] != b"EFI PART":
        raise ValueError("Not a GPT TF1 image")
    lba, count, stride = struct.unpack_from("<QII", header, 72)
    if not (1 <= count <= 4096 and 128 <= stride <= 4096):
        raise ValueError("Invalid GPT table")
    image.seek(512*lba)
    table = image.read(count*stride)
    result = {}
    for offset in range(0, len(table), stride):
        row = table[offset:offset+stride]
        name = row[56:128].decode("utf-16-le").rstrip("\0")
        if name in ("rootfs", "appfs"):
            start, end = struct.unpack_from("<QQ", row, 32)
            result[name] = ExtFS(RangeStream(image, 512*start, 512*(end-start+1)))
    if set(result) != {"rootfs","appfs"}:
        raise ValueError("TF1 requires rootfs and appfs partitions")
    return result


def elf_info(blob):
    if len(blob)<64 or blob[:4]!=b"\x7fELF" or blob[5]!=1:
        raise ValueError("Expected little-endian ELF")
    wide = blob[4]==2
    fmt = "<IIQQQQQQ" if wide else "<IIIIIIII"
    machine = struct.unpack_from("<H", blob, 18)[0]
    phoff = struct.unpack_from("<Q" if wide else "<I", blob, 32 if wide else 28)[0]
    stride, count = struct.unpack_from("<HH", blob, 54 if wide else 42)
    loads, dyn = [], []
    interp = None
    for i in range(count):
        p = struct.unpack_from(fmt, blob, phoff+i*stride)
        typ, off, va, size = (p[0],p[2],p[3],p[5]) if wide else (p[0],p[1],p[2],p[4])
        if typ == 1:
            loads.append((va,off,size))
        elif typ == 3:
            interp=blob[off:off+size].rstrip(b"\0").decode("ascii")
        elif typ == 2:
            for tag,value in struct.iter_unpack("<QQ" if wide else "<II",blob[off:off+size]):
                if tag==0:
                    break
                dyn.append((tag,value))
    base = next((value for tag,value in dyn if tag==5),None)
    names = []
    if base is not None:
        start = next(fileoff + base - va for va,fileoff,size in loads if va<=base<va+size)
        for tag, value in dyn:
            if tag==1:
                offset = start+value
                names.append(blob[offset:blob.index(b"\0",offset)].decode('ascii'))
    return {"arch":{40:"armhf",183:"aarch64"}.get(machine,str(machine)),
            "bits":64 if wide else 32,"needed":names,"interpreter":interp}


def resolve(fs, path):
    for _ in range(16):
        node = fs.get(path)
        if node.filetype != 0o120000:
            return path,node
        path = posixpath.normpath(posixpath.join(posixpath.dirname(path),node.link))
    raise ValueError("Too many links in "+path)


def build(image, output):
    image_fs = partitions(image)
    output.mkdir(parents=True, exist_ok=True)
    if any(output.iterdir()):
        raise ValueError("Use a new empty output directory")
    (output/"cores").mkdir()
    (output/"lib").mkdir()
    (output/"bin").mkdir()
    index = {"cores":{}, "libraries":{}, "binaries":{}, "missing":[]}
    core_dir="/deep/retro/cores"
    needed={"ld-linux-armhf.so.3","libdl.so.2","libc.so.6","libm.so.6","libpthread.so.0"}
    for name,node in sorted(image_fs["appfs"].get(core_dir).listdir().items()):
        if not name.endswith("_libretro.so"):
            continue
        blob=node.open().read()
        meta=elf_info(blob)
        if meta["arch"]!="armhf":
            raise ValueError("Unexpected ABI for "+name)
        (output/"cores"/name).write_bytes(blob)
        index["cores"][name]={**meta,"source":"/mnt/vendor"+core_dir+"/"+name,
                              "size":len(blob),"sha256":hashlib.sha256(blob).hexdigest()}
        needed.update(meta["needed"])
    if not index["cores"]:
        raise ValueError("No stock cores found")

    # Follow the stock launcher's library order; confirm ABI before accepting a duplicate name.
    roots=[("rootfs","/usr/lib32"),("rootfs","/usr/lib/arm-linux-gnueabihf"),
           ("appfs","/lib"),("rootfs","/usr/lib")]
    blob = image_fs["appfs"].get("/deep/retro/retroarch").open().read()
    meta = elf_info(blob)
    if meta["arch"] != "armhf":
        raise ValueError("Unexpected architecture for stock RetroArch")
    executable = output/"bin"/"retroarch"
    executable.write_bytes(blob)
    executable.chmod(0o755)
    index["binaries"]["retroarch"] = {**meta,"source":"/mnt/vendor/deep/retro/retroarch",
                                     "size":len(blob),"sha256":hashlib.sha256(blob).hexdigest()}
    needed.update(meta["needed"])
    sources = {}

    while needed:
        name = min(needed)
        needed.remove(name)
        if name in index["libraries"] or name in index["missing"]:
            continue
        if '/' in name or name in {'.','..'}:
            raise ValueError("Unsafe DT_NEEDED name")
        for partition,folder in roots:
            candidates=image_fs[partition].get(folder).listdir()
            if name not in candidates:
                continue
            path,node=resolve(image_fs[partition],folder+"/"+name)
            blob=node.open().read()
            meta=elf_info(blob)
            if meta["arch"]!="armhf":
                continue
            src=(partition,path)
            dest=output/"lib"/name
            if src in sources:
                dest.symlink_to(sources[src])
            else:
                dest.write_bytes(blob)
                dest.chmod(0o755)
                sources[src]=name
            index["libraries"][name]={**meta,"source":("/mnt/vendor" if partition=="appfs" else "")+path,
                                      "size":len(blob),"sha256":hashlib.sha256(blob).hexdigest()}
            needed.update(meta["needed"])
            break
        else:
            index["missing"].append(name)
    (output/"manifest.json").write_text(json.dumps(index,indent=2,sort_keys=True)+"\n")
    print(f"{len(index['cores'])} cores and {len(index['libraries'])} runtime libraries; absent on this image: {index['missing']}")


if __name__=="__main__":
    args=argparse.ArgumentParser(description=__doc__)
    args.add_argument("image",type=Path)
    args.add_argument("output",type=Path)
    opts=args.parse_args()
    with opts.image.open("rb") as f:
        build(f,opts.output)
