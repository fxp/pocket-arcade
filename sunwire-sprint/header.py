"""Fill the standard AGB cartridge boot header and complement byte."""
from pathlib import Path
import sys

# Standard boot signature used by devkitPro gba-tools' gbafix.
AGB_SIGNATURE = bytes.fromhex("""
24FFAE51699AA2213D84820A84E409AD11248B98C0817F21A352BE199309CE20
10464A4AF82731EC58C7E83382E3CEBF85F4DF94CE4B09C194568AC01372A7FC
9F844D73A3CA9A615897A327FC039876231DC7610304AE56BF38840040A70EFD
FF52FE036F9530F197FBC08560D68025A963BE03014E38E2F9A234FFBB3E0344
780090CB88113A9465C07C6387F03CAFD625E48B380AAC7221D4F807
""")
rom = bytearray(Path(sys.argv[1]).read_bytes())
rom[4:160] = AGB_SIGNATURE
rom[160:172] = b"SUNWIRE RUN ".ljust(12, b" ")
rom[172:178] = b"SWRNHB"
rom[178] = 0x96
rom[189] = (-sum(rom[160:189])-0x19) & 255
size = 1 << (len(rom)-1).bit_length()
Path(sys.argv[2]).write_bytes(rom.ljust(size,b"\xff"))
