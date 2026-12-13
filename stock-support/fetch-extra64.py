#!/usr/bin/env python3
"""Restore the checked AArch64 emulator assets from publisher archives.

Usage: python3 fetch-extra64.py NEW_DIRECTORY [--cache ARCHIVE_DIRECTORY]
The cache retains content-addressed ZIP, Debian and source archives over nightly rotations.
The target may contain privately licensed executables and must stay off the public store.
"""
import argparse
import hashlib
import io
import json
import os
from pathlib import Path, PurePosixPath
import shutil
import struct
import subprocess
import tarfile
import tempfile
import zipfile


def digest(data):
    return hashlib.sha256(data).hexdigest()


def checked_asset(record, key, cache):
    """Use the digest as the cache key, including across parallel rebuilds."""
    expected = record[key]
    target = cache / expected
    if target.is_file() and digest(target.read_bytes()) == expected:
        return target
    with tempfile.NamedTemporaryFile(dir=cache, delete=False) as temp:
        path = Path(temp.name)
    try:
        subprocess.run(["curl", "--fail", "--silent", "--show-error", "--location",
                        "--retry", "2", "--max-time", "180", "--output", str(path), record["url"]],
                       check=True)
        if digest(path.read_bytes()) != expected:
            raise ValueError(f"Publisher archive has changed. Restore cached SHA-256 {expected} "
                             f"for {record['url']}")
        os.replace(path, target)
    finally:
        path.unlink(missing_ok=True)
    return target


def write_checked(data, expected, dest, elf=False):
    if digest(data) != expected:
        raise ValueError(f"Unexpected content at {dest.name}")
    if elf and (data[:6] != b"\x7fELF\x02\x01" or struct.unpack_from("<H", data, 18)[0] != 183):
        raise ValueError(f"{dest.name} must be a little-endian AArch64 ELF64 object")
    dest.parent.mkdir(parents=True, exist_ok=True)
    dest.write_bytes(data)


def deb_payload(path):
    with path.open("rb") as f:
        if f.read(8) != b"!<arch>\n":
            raise ValueError("Invalid Debian package")
        while header := f.read(60):
            name = header[:16].decode().rstrip(" /")
            size = int(header[48:58])
            if name.startswith("data.tar"):
                return io.BytesIO(f.read(size))
            f.seek(size + (size % 2), 1)
    raise ValueError("Debian package has no data archive")


def extract(target, cache, manifest):
    for core in manifest["cores"]:
        archive = checked_asset(core, "archiveSha256", cache)
        with zipfile.ZipFile(archive) as z:
            write_checked(z.read(core["name"]), core["sha256"], target / core["name"], elf=True)
    for name, package in manifest["libraries"].items():
        deb = checked_asset(package, "debSha256", cache)
        with tarfile.open(fileobj=deb_payload(deb)) as tar:
            for member in tar:
                basename = PurePosixPath(member.name).name
                if member.isfile() and (basename == name or basename.startswith(name + ".")):
                    write_checked(tar.extractfile(member).read(), package["sha256"],
                                  target / "ppsspp-libs" / name, elf=True)
                    break
            else:
                raise ValueError(f"Library {name} missing in {deb}")
    assets = manifest["pspAssets"]
    archive = checked_asset(assets, "archiveSha256", cache)
    remaining = set(assets["files"])
    with tarfile.open(archive, "r:gz") as tar:
        for member in tar:
            path = PurePosixPath(member.name)
            if not member.isfile() or len(path.parts) < 3 or path.parts[1] != "assets":
                continue
            rel = PurePosixPath(*path.parts[2:]).as_posix()
            if rel in remaining and ".." not in path.parts:
                write_checked(tar.extractfile(member).read(), assets["files"][rel], target / "PPSSPP" / rel)
                remaining.remove(rel)
    if remaining:
        raise ValueError(f"Missing PPSSPP assets: {sorted(remaining)}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("--cache", type=Path, default=Path.home() / ".cache/rg40xxv-extra64")
    opts = parser.parse_args()
    output = opts.output.absolute()
    if output.exists():
        parser.error("Choose a new output path")
    output.parent.mkdir(parents=True, exist_ok=True)
    opts.cache.mkdir(parents=True, exist_ok=True)
    source = Path(__file__).with_name("extra64-sources.json")
    with tempfile.TemporaryDirectory(dir=output.parent) as tmp:
        stage = Path(tmp) / "extra64"
        stage.mkdir()
        extract(stage, opts.cache, json.loads(source.read_text()))
        shutil.copyfile(source, stage / "manifest.json")
        stage.rename(output)


if __name__ == "__main__":
    main()
