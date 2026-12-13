#!/usr/bin/env python3
"""Build and deploy original GB, FC, SFC and Mega Drive games, or install them from Pocket Arcade."""
import argparse
import base64
import hashlib
import json
import os
from pathlib import Path
import re
import secrets
import shutil
import subprocess
import sys
import tempfile
import urllib.request

ROOT = Path(__file__).resolve().parent

ORIGIN = "https://pocket-arcade-rg.chopinfeng.chatgpt.site"
LIBRARY = "/data/pocket-arcade"
MAX_ROM = 8 * 1024 * 1024


class SameOrigin(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        raise ValueError("商店返回了重定向地址，请检查站点。")


def digest(path):
    with path.open("rb") as stream:
        checksum = hashlib.sha256()
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            checksum.update(block)
    return checksum.hexdigest()


def request(path, limit, payload=None):
    if not path.startswith("/") or path.startswith("//") or "\\" in path:
        raise ValueError("无效的商店地址")
    req = urllib.request.Request(ORIGIN + path, data=payload, headers={"User-Agent": "PocketArcade-Agent/2", "Content-Type": "application/json"})
    with urllib.request.build_opener(SameOrigin()).open(req, timeout=25) as response:
        data = response.read(limit + 1)
    if len(data) > limit:
        raise ValueError("响应超过预期大小")
    return data


def catalog(version=4):
    body = json.loads(request(f"/api/catalog?v={version}", 1024 * 1024))
    if body.get("version") not in (1,2,3,4):
        raise ValueError("不支持这个版本的游戏目录")
    return {game["id"]: game for game in body["games"]}


def check_name(name):
    if not re.fullmatch(r"[\w][\w .()-]{0,90}\.(?:gb|nes|sfc|md|gba|pce)", name, flags=re.I):
        raise ValueError("需要有效的 .gb、.nes、.sfc、.md、.gba 或 .pce 文件名")


ROM_TYPES = {".gb": ("GB",32768), ".nes": ("FC",16400), ".sfc": ("SFC",32768), ".md": ("MD",512), ".gba": ("GBA",192), ".pce": ("PCE",8192)}

def rom_type(name):
    return ROM_TYPES[Path(name).suffix.lower()]


def rom_limit(name):
    return 32 * 1024 * 1024 if Path(name).suffix.lower()==".gba" else MAX_ROM


def get_release(g, dest):
    name = g["filename"]
    check_name(name)
    platform,minimum=rom_type(name)
    if (g["system"] != platform or type(g["size"]) is not int or not minimum <= g["size"] <= rom_limit(name)
            or not re.fullmatch("[0-9a-f]{64}", g["sha256"])):
        raise ValueError("无效的游戏发布信息")
    data = request(g["download"], g["size"])
    if len(data) != g["size"] or hashlib.sha256(data).hexdigest() != g["sha256"]:
        raise ValueError("下载文件与发布的校验值不符")
    path = dest / name
    path.write_bytes(data)
    return path


def is_game_file(path):
    if not path.is_file() or path.suffix.lower() not in ROM_TYPES:
        return False
    if path.suffix.lower() == ".md":
        with path.open("rb") as stream:
            stream.seek(0x100)
            return stream.read(4) == b"SEGA"
    return True


def build_project(folder, name=None):
    folder = folder.resolve(strict=True)
    sdk = os.getenv("GBDK_HOME")
    if not sdk:
        for candidate in [Path.home() / "Library/Application Support/PocketArcade/gbdk-4.6.0", Path("/opt/gbdk")]:
            if (candidate / "bin/lcc").is_file():
                sdk = str(candidate)
                break
    env = os.environ.copy()
    if sdk:
        env["GBDK_HOME"] = sdk
    subprocess.run(["make", "-C", str(folder)], env=env, check=True)
    matches = [folder / name] if name else sorted(p for p in folder.iterdir() if is_game_file(p))
    if len(matches) != 1 or not matches[0].is_file():
        raise ValueError("请用 --rom 指定工程中构建生成的 ROM 文件名")
    return matches[0]


def usb_endpoint():
    if sys.platform != "darwin":
        return []
    # The gadget is the DHCP server on its own USB Ethernet interface.
    def read(command):
        return subprocess.run(command, text=True, capture_output=True, timeout=4).stdout.strip()
    ports = read(["networksetup", "-listallhardwareports"])
    interfaces = re.findall(r"Hardware Port: RG40XXV USB development[^\n]*\s+Device: (en[0-9]+)", ports)
    for interface in interfaces:
        peer = read(["ipconfig", "getoption", interface, "server_identifier"])
        local = read(["ipconfig", "getifaddr", interface])
        if not all(re.fullmatch(r"(?:[0-9]{1,3}\.){3}[0-9]{1,3}", ip) for ip in (local, peer)):
            continue
        route = read(["route", "-n", "get", peer])
        if re.search(r"^\s*interface: " + interface + r"\s*$", route, re.M):
            return ["-oHostName=" + peer, "-oBindAddress=" + local, "-oHostKeyAlias=rg40xxv.local"]
    return []


def ssh_options():
    opts = ["-oBatchMode=yes", "-oConnectTimeout=20", "-oStrictHostKeyChecking=accept-new"]
    config = os.getenv("POCKET_ARCADE_SSH_CONFIG")
    return ["-F", config, *opts] if config else [*usb_endpoint(), *opts]


def sftp(batch, directory):
    args = ["sftp", "-q", *ssh_options(), "-b", "-", "root@rg40xxv.local"]
    subprocess.run(args, cwd=directory, input=batch+"\n", text=True, check=True)


def send_nerves(roms):
    with tempfile.TemporaryDirectory() as folder:
        temp = Path(folder)
        sftp("get "+LIBRARY+"/device-id marker", temp)
        if (temp / "marker").read_text().strip() != "RG40XXV-POCKET-ARCADE-v1":
            raise ValueError("USB 对端缺少 RG40XXV 固件标识")
        print("已连接 RG40XXV 开源开发固件", flush=True)
        for rom in roms:
            check_name(rom.name)
            token = secrets.token_hex(16)
            blob = temp / "upload.gb"
            shutil.copyfile(rom,blob)
            sha = digest(blob)
            stage = f"{LIBRARY}/incoming/{token}.part"
            name64 = base64.b64encode(rom.name.encode()).decode()
            expr = f'UsbDev.Library.install("{token}", Base.decode64!("{name64}"), "{sha}")'
            args = ["ssh", "-T", *ssh_options(),
                    "root@rg40xxv.local", expr]
            try:
                sftp(f"put upload.gb {stage}", temp)
                reply = subprocess.check_output(args, text=True).strip()
                if json.loads(reply) != "ok "+sha:
                    raise RuntimeError(f"Nerves 安装失败：{reply}")
            except (OSError, ValueError, RuntimeError, subprocess.SubprocessError):
                # A checksum or transport failure must preserve the previously published ROM.
                try:
                    sftp(f"-rm {stage}", temp)
                except (OSError, subprocess.SubprocessError):
                    pass
                raise
            sftp(f'get "{LIBRARY}/Roms/{rom_type(rom.name)[0]}/{rom.name}" received.gb', temp)
            if digest(temp / "received.gb") != sha:
                raise RuntimeError("Nerves 回读校验失败")
            print(f"已回读校验 {rom.name}  SHA-256 {sha}")


def device_eval(expr):
    return subprocess.check_output(["ssh","-T",*ssh_options(),"root@rg40xxv.local",expr],text=True).strip()


def sync_scores():
    send_nerves([])
    records=json.loads(json.loads(device_eval("UsbDev.Scores.pending_json()")))
    for row in records:
        answer=json.loads(request("/api/scores",4096,json.dumps(row).encode()))
        if (answer.get("game")!=row["game"] or answer.get("player")!=row["player"]
                or answer.get("best",-1)<row["score"]):
            raise RuntimeError("商店尚未确认该成绩")
        if not re.fullmatch("[a-z0-9-]+",row["game"]) or not re.fullmatch("[a-f0-9]{64}",row["player"]) or type(row["score"])!=int:
            raise ValueError("掌机返回无效记录")
        expr='UsbDev.Scores.acknowledge("{}", {}, "{}")'.format(row["game"],row["score"],row["player"])
        if device_eval(expr)!=":ok":
            raise RuntimeError("掌机尚未确认同步结果")
        print(f'{row["game"]} 个人最高 {answer["best"]}')
    version = int(device_eval("cond do function_exported?(UsbDev.Library,:catalog_version,0) -> UsbDev.Library.catalog_version(); function_exported?(UsbDev.Library,:systems,0) -> 3; true -> 2 end"))
    games=catalog(version)
    boards=[json.loads(request("/api/scores?game="+g["id"],65536)) for g in games.values() if g.get("scoreRule")]
    data=base64.b64encode(json.dumps(boards,separators=(",",":")).encode()).decode()
    if device_eval(f'UsbDev.Scores.cache_boards(Base.decode64!("{data}"))')!=":ok":
        raise RuntimeError("成绩榜缓存失败")
    snapshot=json.dumps({"version":version,"games":list(games.values())},ensure_ascii=False,separators=(",",":")).encode()
    data=base64.b64encode(snapshot).decode()
    if device_eval(f'UsbDev.Catalog.cache(Base.decode64!("{data}"))')!=":ok":
        raise RuntimeError("游戏目录缓存失败")
    print(f"同步 {len(records)} 条最佳成绩，已更新 {len(boards)} 个掌机成绩榜")


def list_card_games(query, platform, card):
    with (ROOT / "game-center" / "data" / "card-titles.json").open() as stream:
        groups = json.load(stream)["platforms"]
    found = 0
    for system, rows in groups.items():
        if platform and system != platform.upper():
            continue
        for game in rows:
            names = " ".join([game["id"], game["title"], game.get("alias", "")])
            if query.casefold() not in names.casefold() or (card and card not in game["cards"]):
                continue
            print(f'{game["id"]}  {system:10s} {"/".join(game["cards"]):8s} {game["title"]}')
            found += 1
    print(f"共 {found} 项")


def launch_card_game(identifier=None, card=None, check=False):
    if identifier and not re.fullmatch("[0-9a-f]{16}", identifier):
        raise ValueError("请输入双卡目录里的 16 位条目编号")
    send_nerves([])
    launcher = LIBRARY + "/stock/card-launch"
    if device_eval(f'File.exists?("{launcher}")') != "true":
        raise RuntimeError("掌机尚未安装双卡目录")
    if device_eval('File.exists?("/usr/local/bin/card-launch")') == "true":
        launcher = "/usr/local/bin/card-launch"
    args = (["--check"] if check else []) + ([identifier] if identifier else ["--menu"])
    if card:
        args.append(card)
    params = json.dumps(args)
    if check:
        reply = device_eval(f'{{log, status}} = System.cmd("{launcher}", {params}, stderr_to_stdout: true); '
                            'tail = binary_part(log, max(byte_size(log) - 2200, 0), min(byte_size(log), 2200)); '
                            'Base.encode64(<<status::32, tail::binary>>)')
        result = base64.b64decode(json.loads(reply))
        status = int.from_bytes(result[:4], "big")
        print(result[4:].decode(errors="replace"), end="")
        if status:
            raise RuntimeError(f"模拟器检测返回 {status}")
        return
    receipt = "/tmp/card-session-" + secrets.token_hex(8)
    expr = (f'{{:ok, _}} = Task.start(fn -> {{_, code}} = System.cmd("/bin/sh",'
            f'["-c", ~S(exec "$@" >/dev/null 2>&1), "card-session", "{launcher}" | {params}]); '
            f'File.write!("{receipt}", Integer.to_string(code)); Process.sleep(10_000); File.rm("{receipt}") end); :ok')
    if device_eval(expr) != ":ok":
        raise RuntimeError("掌机未接受启动请求")
    import time
    time.sleep(1)
    reply = device_eval(f'case File.read("{receipt}") do {{:ok, code}} -> File.rm("{receipt}"); code; _ -> "active" end')
    status = json.loads(reply)
    if status not in ("active", "0"):
        reasons = {"20":"请检查卡槽和游戏文件","21":"运行核心未安装","22":"该平台需要运行时适配","23":"压缩包条目未通过校验","24":"已有卡内游戏会话"}
        raise RuntimeError(reasons.get(status, "模拟器启动失败") + f" ({status})")
    print("掌机已接受请求。按 Menu 返回。")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    subs = parser.add_subparsers(dest="cmd", required=True)
    for key in ("list","rank","status","scores"):
        subs.add_parser(key)
    cards = subs.add_parser("cards", help="搜索最近一次读卡的游戏目录")
    cards.add_argument("query", nargs="?", default="")
    cards.add_argument("--platform")
    cards.add_argument("--card", choices=("TF1","TF2"))
    subs.add_parser("card-library", help="在掌机显示中文双卡目录")
    play = subs.add_parser("play-card", help="按商店的条目编号从设备卡启动")
    play.add_argument("id")
    play.add_argument("--card", choices=("TF1","TF2"))
    play.add_argument("--check", action="store_true", help="检测游戏帧，不切换屏幕")
    install = subs.add_parser("install", help="从公开商店下载、校验并安装")
    install.add_argument("ids",nargs="+")
    build = subs.add_parser("build", help="编译本地可信的 GB、FC、SFC、MD、GBA 或 PCE Makefile 工程")
    build.add_argument("directory",type=Path)
    build.add_argument("--rom",help="输出文件名")
    build.add_argument("--push", action="store_true")
    push = subs.add_parser("push",help="通过 USB 部署已编译的 GB、FC、SFC、MD、GBA 或 PCE ROM")
    push.add_argument("roms",nargs="+",type=Path)
    args = parser.parse_args()
    if args.cmd in ("list","rank"):
        games = list(catalog().values())
        if args.cmd == "rank":
            games.sort(key=lambda g:(-g["downloads"],g["id"]))
        for g in games:
            print(f'{g["id"]:18s} {g["title"]} · {g["genre"]} · {g["downloads"]} 次下载')
    elif args.cmd == "cards":
        list_card_games(args.query, args.platform, args.card)
    elif args.cmd == "card-library":
        launch_card_game()
    elif args.cmd == "play-card":
        launch_card_game(args.id, args.card, args.check)
    elif args.cmd == "scores":
        sync_scores()
    elif args.cmd == "status":
        send_nerves([])
    elif args.cmd == "install":
        games = catalog()
        if any(k not in games for k in args.ids):
            raise ValueError("游戏未收录，请用 list 查看游戏 ID")
        with tempfile.TemporaryDirectory() as tmp:
            send_nerves([get_release(games[k], Path(tmp)) for k in args.ids])
    elif args.cmd == "build":
        if args.rom:
            check_name(args.rom)
        game = build_project(args.directory,args.rom)
        print(game, digest(game), flush=True)
        if args.push:
            send_nerves([game])
    else:
        roms = [p.resolve(strict=True) for p in args.roms]
        for p in roms:
            check_name(p.name)
            if not rom_type(p.name)[1] <= p.stat().st_size <= rom_limit(p.name):
                raise ValueError("无效的 ROM 大小")
        send_nerves(roms)


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, KeyError, RuntimeError, subprocess.SubprocessError) as error:
        sys.exit(str(error))
