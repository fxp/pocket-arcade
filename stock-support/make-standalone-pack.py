#!/usr/bin/env python3
"""Rebuild the private RG40XXV executable/asset bundle from a read-only TF1 GPT image.

Requires dissect.extfs and dissect.fat. Output is a fresh directory or .tar.gz with stock paths under
root/ and relative SONAME links under runtime/{armhf,aarch64}/. No boot scripts run.
"""
import argparse
import gzip
import hashlib
import json
import os
import posixpath
import re
import runpy
import struct
import tempfile
import tarfile
from collections import defaultdict
from pathlib import Path

from dissect.fat import FATFS
from dissect.util.stream import RangeStream

shared = runpy.run_path(str(Path(__file__).with_name("make-core-pack.py")))
elf_info = shared["elf_info"]
VENDOR = "/mnt/vendor"
GAME = VENDOR + "/bin/game/"
DEEP = VENDOR + "/deep/"
PORTS = "/roms/ports/PortMaster"
JAVA = DEEP + "emuJava/jdk"
MOD = DEEP + "drastic-modify/res"
DR = DEEP + "drastic"
PSP = DEEP + "ppsspp"

OEM = {
    "ngp-native": "ngpc/ngp.dge", "md-native": "md/md_emu.dge",
    "pcsx-native": "pcsx_rearmed/pcsx", "temper": "temper/pce.dge",
    "swanemu": "wswan/swanemu.dge", "gbc-native": "gbc/gbcgb_emu.dge",
    "gba-native": "gba/gba_emu.dge", "vbanext-native": "gba/vbanext.dge",
    "xmame-native": "xmame/xmame.dge", "fbaverti": "fbaverti/fbaverti.dge",
    "fba4arm": "fba4arm/fba4arm.dge", "smsgg-native": "sms/smsgg_emu.dge",
    "fc-native": "fc/fc_emu.dge", "sfc-native": "sfc/sfc_emu.dge",
    "fbasdl": "fbasdl/fbasdl.dge",
}
ENGINES = {name: GAME + path for name, path in OEM.items()} | {
    "ppsspp-native": PSP + "/PPSSPPSDL", "drastic": DR + "/drastic",
    "openbor": DEEP + "openBOR/OpenBOR.dge", "freej2me": JAVA + "/bin/java",
    "flycast-standalone": "/emuelec/flycast/flycast-sa",
    "yaba-standalone": "/emuelec/saturn/yabasanshiro",
}
LAUNCHERS = [VENDOR + "/ctrl/" + name for name in
             ("dmenu_ln", "setNDS.sh", "setPSP.sh", "setFlycast.sh", "setSaturn.sh")]
LAUNCHERS += [VENDOR + "/bin/" + name for name in ("dmenu.bin", "muos1.bin", "muos2.bin")]
LAUNCHERS += [DEEP + "drastic-modify/launch.sh", DEEP + "emuJava/launch.sh",
              DEEP + "openBOR/scripts/openbor.sh", PORTS + "/PortMaster.sh"]
PICO = "/mnt/mmc/EXE/PICO-8/LAUNCH.SH"

# Library search order used by stock loadapp.sh, completed with its GNU multiarch paths.
# JRE and DraStic can override these with their own private library directories.
LIBDIRS = {
    "armhf": ["/usr/lib32", "/usr/lib", VENDOR + "/lib", "/usr/lib/arm-linux-gnueabihf",
              JAVA + "/lib", JAVA + "/lib/server", MOD + "/libs", PORTS + "/libs"],
    "aarch64": ["/usr/lib", VENDOR + "/lib", "/usr/lib/aarch64-linux-gnu", PORTS + "/libs"],
}

EXTERNAL = {
    "all": "Stock executables may expect stock evdev, display/fbdev/Mali, ALSA, writable save paths and compatible kernel drivers. DT_NEEDED closure is not an execution test.",
    "stockMenu": "dmenu_ln reads a shell command from /tmp/.next. Do not use the stock boot or menu scheduler as a Nerves init service. Storage, power, network management, menu-wide apps and init scripts are outside this game runtime.",
    "oem": "The .dge programs embed absolute paths for menu assets, controller profiles, power and storage scripts. Provide new frontend-owned storage and power actions if using these programs.",
    "freej2me": "Keep the JRE runtime tree, JNI libraries, freej2me-sdl.jar, sdl_interface, Timidity patches, an empty writable prefs directory and ROM width×height input folder.",
    "flycast": "Original setFlycast.sh references undefined YA_BIN in its display_id=1 branch; launcher must use flycast-sa there. Configuration references /emuelec/flycast/bios.",
    "yaba": "Stock script supports HLE and external saturn_bios.bin. The program also needs working OpenGL ES and the AArch64 graphics stack.",
    "drastic": "Stock setNDS.sh manages saves and ndsCtrl. The modified variant requests SDL_VIDEODRIVER=anbernic and an Allwinner display_id sysfs file. Supply any necessary BIOS/firmware separately.",
    "portmaster": "PortMaster.sh is a network package-management frontend requiring bash, shell tools, dialog, networking and a writable ports tree. Additional per-port games/data and optional runtimes are separate.",
    "pico8": "The stock PICO-8 launcher expects a licensed pico8_64 under EXE/PICO-8 or EXE/PICO-8/aarch64. The TF1 EXE/PICO-8 directory contains only LAUNCH.SH.",
    "bios": "Platform BIOS, original game media, savedata, account settings, user profiles, screenshots and cheat databases are excluded.",
}
DIRECTORY = 0o040000
REGULAR = 0o100000
SYMLINK = 0o120000


def fat_partition(image):
    image.seek(512 + 72)
    start, count, stride = struct.unpack("<QII", image.read(16))
    image.seek(start * 512)
    table = image.read(count * stride)
    for offset in range(0, len(table), stride):
        row = table[offset:offset + stride]
        if row[56:128].decode("utf-16-le").rstrip("\0").lower() == "roms":
            lo, hi = struct.unpack_from("<QQ", row, 32)
            return FATFS(RangeStream(image, lo * 512, (hi - lo + 1) * 512))
    raise ValueError("No Roms partition")


class StockPack:
    def __init__(self, image, target):
        self.fs = shared["partitions"](image)
        self.fat = fat_partition(image)
        self.target = target
        self.files = {}
        self.required = defaultdict(set)
        self.names = defaultdict(dict)
        self.directories = {}

    def node(self, path):
        for _ in range(32):
            # Linux usrmerge has /lib -> usr/lib, including targets in symlinks.
            if path.startswith("/lib/"):
                path = "/usr" + path
            if path.startswith(VENDOR + "/"):
                node = self.fs["appfs"].get(path[len(VENDOR):])
            else:
                node = self.fs["rootfs"].get(path)
            if node.filetype != SYMLINK:
                return path, node
            path = posixpath.normpath(posixpath.join(posixpath.dirname(path), node.link))
        raise ValueError("Symlink loop: " + path)

    def store(self, dest, source, data, executable=False, sanitized=False):
        if dest in self.files:
            return
        path = self.target / "root" / dest.lstrip("/")
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
        sha = hashlib.sha256(data).hexdigest()
        meta = {"source": source, "sha256": sha, "size": len(data)}
        if data.startswith(b"\x7fELF"):
            arch = elf_info(data)
            meta.update(arch)
            self.required[arch["arch"]].update(arch["needed"])
            if arch["interpreter"]:
                self.required[arch["arch"]].add(posixpath.basename(arch["interpreter"]))
            executable = True
        if sanitized:
            meta["sanitizedTemplate"] = True
        if executable or data.startswith(b"#!"):
            path.chmod(0o755)
        self.files[dest] = meta

    def copy(self, path, dest=None):
        dest = dest or path
        if dest in self.files:
            return
        _, node = self.node(path)
        if node.filetype != REGULAR:
            raise ValueError("Expected regular file: " + path)
        self.store(dest, path, node.open().read(), bool(node.inode.i_mode & 0o111))

    def tree(self, path, skip=()):
        _, node = self.node(path)
        if node.filetype == DIRECTORY:
            for name in sorted(node.listdir()):
                if name not in (".", "..") and name not in skip:
                    self.tree(path + "/" + name, skip)
        else:
            self.copy(path)

    def library(self, arch, name):
        if "/" in name or name in (".", ".."):
            raise ValueError("Invalid SONAME: " + name)
        for directory in LIBDIRS[arch]:
            if directory not in self.directories:
                self.directories[directory] = self.node(directory)[1].listdir()
            if name not in self.directories[directory]:
                continue
            path = directory + "/" + name
            resolved, node = self.node(path)
            with node.open() as handle:
                header = handle.read(20)
            machine = {"armhf": 40, "aarch64": 183}[arch]
            if not header.startswith(b"\x7fELF") or struct.unpack_from("<H", header, 18)[0] != machine:
                continue
            self.copy(resolved)
            rel = self.target / "runtime" / arch / name
            rel.parent.mkdir(parents=True, exist_ok=True)
            actual = self.target / "root" / resolved.lstrip("/")
            rel.symlink_to(os.path.relpath(actual, rel.parent))
            # Keep the SONAME path available as well for programs that dlopen it by path.
            original = self.target / "root" / path.lstrip("/")
            if path != resolved and not original.exists():
                original.parent.mkdir(parents=True, exist_ok=True)
                original.symlink_to(os.path.relpath(actual, original.parent))
            return resolved
        return None

    def populate(self):
        for path in (*ENGINES.values(), *LAUNCHERS):
            self.copy(path)
        self.store(PICO, PICO, self.fat.get(PICO.removeprefix("/mnt/mmc")).open().read(), True)
        for path in ("default.ttf", "arcade-oem.csv", "arcade-plus.csv", "ndsCtrl.dge", "portsCtrl.dge"):
            self.copy(VENDOR + "/bin/" + path)
        for path in ("/oem/board.ini", "/oem/language.ini", "/oem/version.ini", "/res1",
                     "/res2", "/res3", "/res4", "/deep/retro/autoconfig/udev", "/deep/retro/joydefCFG"):
            self.tree(VENDOR + path)
        self.tree(GAME + "pcsx_rearmed/skin")
        self.copy(GAME + "gba/game_config.txt")
        self.tree(PSP + "/assets")
        # Only restore templates and controls; never read the live PSP/SYSTEM directory.
        for file in ("controls.ini", "ppsspp.ini"):
            src = PSP + "/PSP/BACK/" + file
            d = self.node(src)[1].open().read()
            if file == "ppsspp.ini":
                d = re.sub(rb"(?im)^(MacAddress|InfrastructureUsername|AchievementsUserName|NickName|LastRemoteISOServer|FileName\d+)\s*=.*\r?$",
                           rb"\1 =", d)
            for dirname in ("SYSTEM", "BACK"):
                self.store(PSP + "/PSP/" + dirname + "/" + file, src, d, sanitized=file == "ppsspp.ini")
        for prefix in (DR, MOD):
            for name in ("drastic", "drastic_logo_0.raw", "drastic_logo_1.raw", "game_database.xml",
                         "drastic_readme.txt", "config/drastic-back.cfg"):
                self.copy(prefix + "/" + name)
            self.copy(prefix + "/config/drastic-back.cfg", prefix + "/config/drastic.cfg")
        self.tree(MOD + "/resources")
        self.tree(MOD + "/libs")
        self.tree(DEEP + "openBOR/scripts")
        self.tree(JAVA, skip={".java", "config", "rms", "keymap.cfg", "keymap.bak", "management.password",
                             "management.password.template"})
        self.copy(JAVA + "/bin/keymap.bak", JAVA + "/bin/keymap.cfg")
        self.copy(DEEP + "emuJava/sdl_interface")
        self.copy("/mnt/mod/ctrl/ndscheat")
        self.copy("/emuelec/saturn/input.cfg")
        self.copy("/emuelec/flycast/gamecontrollerdb.txt")
        fc = "/emuelec/flycast/emu.cfg"
        data = self.node(fc)[1].open().read()
        self.store(fc, fc, re.sub(rb"(?im)^(Token|UserName)\s*=.*\r?$", rb"\1 =", data), sanitized=True)
        self.tree(PORTS, skip={".Backup"})
        # A stock launcher preloads this exact AArch64 build independent of DT_NEEDED.
        self.copy("/usr/lib/aarch64-linux-gnu/libSDL2-2.0.so.0.2800.5")
        self.required["armhf"].add("libbz2.so.1")  # PCSX uses dlopen.
        for arch in ("armhf", "aarch64"):
            while pending := (self.required[arch] - self.names[arch].keys()):
                name = min(pending)
                self.names[arch][name] = self.library(arch, name)
        missing = {arch: sorted(k for k, v in names.items() if v is None)
                   for arch, names in self.names.items()}
        index = {"schemaVersion": 1, "engines": ENGINES, "launchers": [*LAUNCHERS, PICO],
                 "runtime": self.names, "missing": missing, "external": EXTERNAL, "files": self.files}
        (self.target / "manifest.json").write_text(json.dumps(index, indent=2, sort_keys=True) + "\n")
        print(f"{len(ENGINES)} engines, {len(LAUNCHERS)+1} launch and menu entries, "
              f"{len(self.files)} payload files, missing ELF libraries: {missing}")



def write_archive(stage, destination):
    def normalize(info):
        info.uid = info.gid = info.mtime = 0
        info.uname = info.gname = ""
        return info

    with destination.open("xb") as raw:
        with gzip.GzipFile(filename="", mode="wb", fileobj=raw, mtime=0, compresslevel=4) as gz:
            with tarfile.open(fileobj=gz, mode="w|", format=tarfile.GNU_FORMAT) as archive:
                archive.add(stage, "standalone", filter=normalize)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("image", type=Path)
    parser.add_argument("output", type=Path)
    options = parser.parse_args()
    output = options.output.absolute()
    if output.exists():
        parser.error("Select a new output path")
    output.parent.mkdir(parents=True, exist_ok=True)
    # A failed or interrupted build must not look like a ready-to-install pack.
    with tempfile.TemporaryDirectory(dir=output.parent) as tmp:
        stage = Path(tmp) / "standalone"
        stage.mkdir()
        with options.image.open("rb") as f:
            StockPack(f, stage).populate()
        if output.name.endswith(".tar.gz"):
            archive = Path(tmp) / "standalone.tar.gz"
            write_archive(stage, archive)
            archive.rename(output)
        else:
            stage.rename(output)


if __name__ == "__main__":
    main()
