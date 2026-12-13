"""Translate the RG40XXV factory input device for the Pocket Arcade player."""
import fcntl
import os
from pathlib import Path
import struct
import subprocess
import time

EVENT = struct.Struct("@llHHi")
ABS_INFO = struct.Struct("=6i")
# Factory evdev -> Linux gamepad positions used by the player (A is east).
KEYS = {
    304: 305, 305: 304,     # A, B
    306: 307, 307: 308,     # X, Y
    308: 310, 309: 311,     # L1, R1
    310: 314, 311: 315,     # Select, Start
    312: 316,               # Menu. The driver also emits 354 after a short release.
    313: 317, 316: 317,     # The V has a single stick; the factory declares two clicks.
    314: 312, 315: 313,     # L2, R2
}
DIRECTIONS = ((546, 547), (544, 545))  # negative/positive X, Y
STICK_AXES = (2, 3)  # first two axes of the factory js0


def volume_step(code):
    # Bound the change to one hardware gain step per key press.
    subprocess.run(["/usr/bin/amixer", "-q", "-D", "hw:audiocodec", "sset",
                    "lineout volume", "playback", "1+" if code == 115 else "1-"], check=False)


def run(src, pad):
    axis_info = []
    for axis in STICK_AXES:
        buf = bytearray(ABS_INFO.size)
        fcntl.ioctl(src, 0x80184540 + axis, buf, True)  # EVIOCGABS
        axis_info.append(ABS_INFO.unpack(buf))
    fcntl.ioctl(pad, 0x40045564, 1)  # UI_SET_EVBIT EV_KEY
    for code in sorted(set(KEYS.values()) | {544, 545, 546, 547}):
        fcntl.ioctl(pad, 0x40045565, code)
    fcntl.ioctl(pad, 0x40045564, 3)  # EV_ABS
    for axis in (0, 1):
        fcntl.ioctl(pad, 0x40045567, axis)  # UI_SET_ABSBIT
    # Linux 4.9 uinput_user_dev layout: identity, absmax, absmin, absfuzz, absflat.
    layout = struct.pack("=80sHHHHI", b"Pocket Arcade Gamepad", 3, 0x1209, 0x0040, 1, 0)
    for index in (2, 1, 3, 4):
        layout += struct.pack("=64i", axis_info[0][index], axis_info[1][index], *([0] * 62))
    pad.write(layout)
    fcntl.ioctl(pad, 0x5501)  # UI_DEV_CREATE

    held = set()
    raw_keys = set()
    hat = [0, 0]
    stick = [0, 0]

    def event(kind, code, value):
        pad.write(EVENT.pack(0, 0, kind, code, value))

    def key(code, down):
        if down != (code in held):
            if down:
                held.add(code)
            else:
                held.discard(code)
            event(1, code, int(down))

    def direction(axis):
        # The D-pad takes priority until released. Centering an independent
        # stick must never cancel a direction still held on the D-pad.
        value = hat[axis] or stick[axis]
        negative, positive = DIRECTIONS[axis]
        key(negative, value < 0)
        key(positive, value > 0)

    def absolute(code, value):
        if code in (16, 17):
            axis = code - 16
            hat[axis] = value
        elif code in STICK_AXES:
            axis = STICK_AXES.index(code)
            event(3, axis, value)
            _, low, high, _, _, _ = axis_info[axis]
            offset = 2 * value - high - low
            # Digital-only menus/games use the outer half of the travel.
            threshold = (high - low) // (3 if stick[axis] else 2)
            stick[axis] = (offset > threshold) - (offset < -threshold)
        else:
            return
        direction(axis)

    def resync():
        # Also handles a key already held when the bridge is replaced.
        buf = bytearray(96)
        fcntl.ioctl(src, 0x80604518, buf, True)  # EVIOCGKEY
        raw_keys.clear()
        raw_keys.update(raw for raw in KEYS if buf[raw // 8] & (1 << (raw % 8)))
        active = {KEYS[raw] for raw in raw_keys}
        for code in set(KEYS.values()):
            key(code, code in active)
        for code in (*STICK_AXES, 16, 17):
            info = bytearray(ABS_INFO.size)
            fcntl.ioctl(src, 0x80184540 + code, info, True)
            absolute(code, ABS_INFO.unpack(info)[0])
        event(0, 0, 0)

    try:
        resync()
        dropped = False
        while True:
            events = os.read(src.fileno(), EVENT.size * 32)
            if not events:
                break
            for _, __, kind, code, value in EVENT.iter_unpack(events):
                if kind == 0 and code == 3:  # SYN_DROPPED
                    dropped = True
                elif dropped:
                    if kind == 0 and code == 0:
                        resync()
                        dropped = False
                elif kind == 1 and code in (114, 115):
                    if value == 1:
                        volume_step(code)
                elif kind == 1 and code in KEYS:
                    if value:
                        raw_keys.add(code)
                    else:
                        raw_keys.discard(code)
                    key(KEYS[code], any(KEYS[k] == KEYS[code] for k in raw_keys))
                elif kind == 3:
                    absolute(code, value)
                elif kind == 0 and code == 0:
                    event(0, 0, 0)
    finally:
        fcntl.ioctl(pad, 0x5502)  # UI_DEV_DESTROY


def main():
    with open("/run/pocket-dock/pad.lock", "w") as lock:
        try:
            fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except BlockingIOError:
            return
        directory = Path("/sys/class/input")
        deadline = time.monotonic() + 20
        while True:
            node = next((n for n in directory.glob("event*")
                         if (n/"device/name").read_text().strip() == "ANBERNIC-keys"), None)
            if node:
                break
            if time.monotonic() >= deadline:
                raise RuntimeError("Factory gamepad did not appear")
            time.sleep(.3)
        with open("/dev/input/" + node.name, "rb", buffering=0) as src, open("/dev/uinput", "wb", buffering=0) as pad:
            run(src, pad)


if __name__ == "__main__":
    main()
