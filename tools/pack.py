"""turns the linked elf into the resident.hbapp file the NanoApps loader wants

usage: pack.py in.elf out.hbapp version"""
import struct, sys
from elftools.elf.elffile import ELFFile

ABI, FIRMWARE, ABS32 = 2, 0x00010102, 2

elf = ELFFile(open(sys.argv[1], "rb"))
alloc = [s for s in elf.iter_sections() if s["sh_flags"] & 2 and s["sh_size"]]
bits = [s for s in alloc if s["sh_type"] == "SHT_PROGBITS"]
assert min(s["sh_addr"] for s in alloc) == 0
image = bytearray(max(s["sh_addr"] + s["sh_size"] for s in bits))
span = max(s["sh_addr"] + s["sh_size"] for s in alloc)
for s in bits:
    image[s["sh_addr"]:s["sh_addr"] + s["sh_size"]] = s.data()

relocs = set()
for s in elf.iter_sections():
    if s["sh_type"] != "SHT_REL" or not elf.get_section(s["sh_info"])["sh_flags"] & 2:
        continue
    for r in s.iter_relocations():
        kind = r["r_info_type"]
        # 10, 30, 102: branches inside the image, they don't move
        assert kind in (ABS32, 10, 30, 102), f"relocation type {kind} can't be loaded"
        if kind == ABS32:
            relocs.add(r["r_offset"])
relocs = sorted(relocs)
assert all(r % 4 == 0 and r + 4 <= len(image) for r in relocs)

out = struct.pack("<6I", 0x314C5248, elf["e_entry"] & ~1, len(image), span, len(relocs), 16)
out += bytes(image) + struct.pack(f"<{len(relocs)}I", *relocs)
out += struct.pack("<4s3I", b"HBVR", ABI, FIRMWARE, int(sys.argv[3]))
h = 0x811C9DC5
for b in out:
    h = (h ^ b) * 0x01000193 & 0xFFFFFFFF
open(sys.argv[2], "wb").write(out + struct.pack("<I", h))
print(f"{sys.argv[2]}: {len(out) + 4} bytes")
