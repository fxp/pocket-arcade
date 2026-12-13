"""Build the private card lookup from the verified TF1/TF2 inventory."""
from pathlib import Path
import json
import re

base = Path(__file__).resolve().parent / "catalog"
entries = json.loads((base / "install-manifest.json").read_text())["entries"]
rows = []
for key, game in entries.items():
    assert re.fullmatch("[a-f0-9]{16}", key)
    member = game.get("member", {})
    suffix = Path(member.get("name", "")).suffix.lower() or "-"
    for loc in game.get("locations", [game]):
        path = loc["entry"]
        assert path.startswith("Roms/" + game["platform"] + "/") and ".." not in Path(path).parts
        columns = (key, loc["card"], game["platform"], str(loc["size"]), suffix, str(member.get("size", 0)), path)
        assert not any(any(c in field for c in "\t\r\n") for field in columns)
        rows.append("\t".join(columns))
(base / "routes.tsv").write_text("\n".join(sorted(rows)) + "\n")
