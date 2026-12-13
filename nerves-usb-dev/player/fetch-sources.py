"""Fetch the pinned upstream source archives used by the Linux core builds."""
import hashlib
from pathlib import Path
import shutil
import tempfile
import urllib.request

VENDOR = Path(__file__).resolve().parent / "vendor"
# Directory, upstream repository, revision, SHA-256 of the source tarball.
SOURCES = [
    ("fceumm", "libretro/libretro-fceumm", "fb919fb6fa881aaa6279b765d480220579e5c606",
     "2e4c1dd61f20d5686d1dc6f7484ff7bad1e8140c5b17254b59c846e908f689a2"),
    ("snes9x2010", "libretro/snes9x2010", "82904a95e9bab2c3e63395e4b9ece8fdca8b785d",
     "bf41252ffe1cada7d83134da78ce3ed35729da5d266bf9f891ab423992dd2c00"),
    ("genesis-plus-gx", "libretro/Genesis-Plus-GX", "51348f65738b0c75f4b8b4488fbc67645e3769af",
     "b7714f7956e36403f4c064af7c78b903c975e6fb5f2e373c14389b92c2f49848"),
    ("mgba", "libretro/mgba", "7a12d6d4b9acb14c0ae62c9166b6a2f3d08007f6",
     "5cbf639e527fb586bf33e14d59037eab35f78f45154e0b79c784fff474c3bc37"),
    ("beetle-pce-fast", "libretro/beetle-pce-fast-libretro", "4cf066e22533186d0cfad85a0fec2aced93e4e29",
     "6832f9c4b3b960d30f9019d54a64224a0cd4717b18cc45eb0e7ba65115d39934"),
]


def verify(path, digest):
    with path.open("rb") as stream:
        if hashlib.file_digest(stream, "sha256").hexdigest() != digest:
            raise ValueError(f"Unexpected checksum for {path}")


def fetch(folder, repo, revision, digest):
    name = "source.tar.gz" if folder == "fceumm" else digest + ".tar.gz"
    dest = VENDOR / folder / name
    if dest.exists():
        verify(dest, digest)
    else:
        url = f"https://codeload.github.com/{repo}/tar.gz/{revision}"
        with tempfile.TemporaryDirectory(dir=dest.parent) as tmp:
            archive = Path(tmp) / name
            with urllib.request.urlopen(url, timeout=90) as src, archive.open("wb") as out:
                shutil.copyfileobj(src, out)
            verify(archive, digest)
            archive.replace(dest)
    print(f"{repo} {revision[:12]} verified", flush=True)


if __name__ == "__main__":
    for source in SOURCES:
        fetch(*source)
