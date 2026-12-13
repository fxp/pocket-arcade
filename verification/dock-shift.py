"""Play every Dock Shift level using public controls and the visible HUD."""
import argparse
from pathlib import Path

from pyboy import PyBoy


SOLUTIONS = (
    "RR",
    "URRRURRDDLU",
    "ULLLUDLUURRR",
    "ULLLURDRULURR",
    "RUURRLLDDRURURURDDLLLDLUURULDRRR",
)
BUTTONS = {"R": "right", "L": "left", "U": "up", "D": "down"}
GLYPHS = " 0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ"


def play(rom, screenshot):
    game = PyBoy(str(rom), window="null", sound_emulated=False)
    game.set_emulation_speed(0)

    def expect(x, y, text):
        addr = 0x9800 + 32 * y + x
        tiles = game.memory[addr:addr + len(text)]
        actual = "".join(GLYPHS[tile] if tile < len(GLYPHS) else "?" for tile in tiles)
        if actual != text:
            raise AssertionError(f"HUD ({x}, {y}): expected {text!r}, got {actual!r}")

    def tap(button):
        game.button_press(button)
        game.tick(3, True)
        game.button_release(button)
        game.tick(4, True)

    try:
        game.tick(200, True)
        expect(4, 16, "PRESS START")
        tap("start")
        for level, solution in enumerate(SOLUTIONS, start=1):
            expect(6, 0, str(level))
            expect(16, 0, "000")
            for direction in solution:
                tap(BUTTONS[direction])
            expect(16, 0, f"{len(solution):03d}")
            if level == len(SOLUTIONS):
                expect(2, 15, "ALL DOCKS CLEAR")
                if screenshot:
                    game.screen.image.save(screenshot)
            else:
                expect(4, 15, "DOCK CLEARED")
            print(f"Dock {level} cleared in {len(solution)} moves")
            tap("a")
        expect(4, 16, "PRESS START")
    finally:
        game.stop(save=False)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    default = Path(__file__).resolve().parents[1] / "dock-shift" / "DockShift.gb"
    parser.add_argument("rom", type=Path, nargs="?", default=default)
    parser.add_argument("--screenshot", type=Path, help="Save the final clear screen (requires Pillow)")
    args = parser.parse_args()
    play(args.rom, args.screenshot)
