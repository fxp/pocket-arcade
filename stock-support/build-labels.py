#!/usr/bin/env -S uv run --script
# /// script
# requires-python = ">=3.11"
# dependencies = ["Pillow==13.0.0", "fonttools==4.68.0"]
# ///
"""Build private offline shelf labels from the two card inventory manifests.

uv run build-labels.py --titles titles.json --manifest install-manifest.json --out ui

games.tsv is UTF-8 without a header: id, system, relative card path, full title,
extension, card slot. For each line labels.bin contains 24 rows of 60 bytes,
leftmost pixel first (MSB), with set bits indicating foreground pixels.
"""

import argparse
import json
import os
import re
import tempfile
from collections import Counter
from pathlib import Path, PurePosixPath

from fontTools.ttLib import TTFont
from PIL import Image, ImageDraw, ImageFont


WIDTH, HEIGHT = 480, 24
ROW_BYTES = WIDTH // 8 * HEIGHT
ELLIPSIS = "…"


def text_field(value):
    if not isinstance(value, str) or not value.strip() or not value.isprintable():
        raise ValueError(f"Unsafe or empty TSV field: {value!r}")
    return value


def card_location(location, system, extension):
    slot = location["card"]
    raw = text_field(location["entry"])
    parts = raw.split("/")
    if (
        slot not in {"TF1", "TF2"} or len(parts) < 3 or parts[:2] != ["Roms", system]
        or "\\" in raw or any(not part or part.startswith(".") for part in parts)
        or PurePosixPath(raw).suffix[1:].lower() != extension
    ):
        raise ValueError(f"Invalid {system}/{extension} card location: {slot} {raw!r}")
    return slot, raw


def read_rows(public, private):
    entries = private["entries"]
    seen_ids, seen_paths, rows = set(), set(), []
    for system, titles in public["platforms"].items():
        if not re.fullmatch(r"[A-Z0-9_]+", system):
            raise ValueError(f"Invalid platform: {system!r}")
        for item in titles:
            ident, title, ext = item["id"], text_field(item["title"]), item["format"]
            if (
                not re.fullmatch(r"[a-z0-9-]+", ident) or ident in seen_ids
                or not re.fullmatch(r"[a-z0-9]+", ext) or entries[ident]["platform"] != system
            ):
                raise ValueError(f"Invalid or duplicate entry: {ident!r}")
            seen_ids.add(ident)
            entry = entries[ident]
            locations = {card_location(entry, system, ext)}
            locations.update(card_location(loc, system, ext) for loc in entry.get("locations", []))
            if "cards" in item and {s for s, _ in locations} != set(item["cards"]):
                raise ValueError(f"Public/private card mismatch: {ident}")
            for slot, path in locations:
                if (slot, path) in seen_paths:
                    raise ValueError(f"Two titles claim the same card path: {slot} {path}")
                seen_paths.add((slot, path))
                rows.append((ident, system, path, title, ext, slot))
    if seen_ids != set(entries):
        raise ValueError("Title and installation IDs differ")
    return sorted(rows, key=lambda r: (r[1], r[3].casefold(), r[3], r[0], r[5], r[2]))


def render(title, fonts):
    def width(text):
        left, _, right, _ = font.getbbox(text, anchor="ls")
        return right - left

    max_width = WIDTH - 4
    shown = title
    for font in fonts:
        if width(title) <= max_width:
            break
    else:
        while shown and width(shown + ELLIPSIS) > max_width:
            shown = shown[:-1]
        shown += ELLIPSIS

    left, top, _, bottom = font.getbbox(shown, anchor="ls")
    if bottom - top > HEIGHT:
        raise ValueError(f"Title exceeds label height: {title!r}")
    baseline = max(-top, min(HEIGHT - bottom, (HEIGHT + font.size) // 2 - 2))
    image = Image.new("L", (WIDTH, HEIGHT))
    ImageDraw.Draw(image).text((2 - left, baseline), shown, 255, font, anchor="ls")
    bitmap = image.point(lambda gray: 255 if gray >= 96 else 0, mode="1").tobytes()
    if len(bitmap) != ROW_BYTES or not any(bitmap):
        raise ValueError(f"Empty or invalid bitmap for {title!r}")
    return bitmap, shown != title


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--titles", type=Path, required=True)
    parser.add_argument("--manifest", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--font", type=Path, default=Path("/System/Library/Fonts/STHeiti Medium.ttc"))
    parser.add_argument("--font-index", type=int, default=1, help="Heiti SC is face 1; use 0 for a standalone font.")
    args = parser.parse_args()
    public, private = (json.loads(path.read_text(encoding="utf-8")) for path in (args.titles, args.manifest))
    rows = read_rows(public, private)
    if not rows:
        raise ValueError("The catalog contains no titles")
    characters = set("".join(r[3] for r in rows) + ELLIPSIS)
    with TTFont(args.font, fontNumber=args.font_index) as face:
        cmap = face.getBestCmap()
        missing = sorted(c for c in characters if cmap.get(ord(c), ".notdef") == ".notdef")
    if missing:
        raise ValueError(f"{args.font} is missing glyphs: {missing}")
    fonts = [ImageFont.truetype(str(args.font), size, index=args.font_index,
                                layout_engine=ImageFont.Layout.BASIC) for size in (20, 18, 16)]
    args.out.mkdir(parents=True, exist_ok=True)
    shortened = 0
    with tempfile.TemporaryDirectory(dir=args.out) as tmp:
        atlas, tsv = Path(tmp) / "labels.bin", Path(tmp) / "games.tsv"
        with atlas.open("wb") as pixels, tsv.open("w", encoding="utf-8", newline="\n") as index:
            for row in rows:
                bitmap, trimmed = render(row[3], fonts)
                pixels.write(bitmap)
                index.write("\t".join(row) + "\n")
                shortened += trimmed
        if atlas.stat().st_size != len(rows) * ROW_BYTES:
            raise ValueError("Atlas and TSV row counts differ")
        for path in (atlas, tsv):
            os.replace(path, args.out / path.name)
    print(json.dumps({"titles": len(private["entries"]), "rows": len(rows),
                      "cards": Counter(row[5] for row in rows), "uniqueGlyphs": len(characters),
                      "shortened": shortened, "rowBytes": ROW_BYTES, "font": fonts[0].getname()}))


if __name__ == "__main__":
    main()
