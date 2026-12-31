"""runs a resident.hbapp on an emulated arm cpu with stock 1.1.2 bytes in place

usage: test.py file.hbapp volume, or "curve" for the curved one"""
import struct, sys
from unicorn import Uc, UC_ARCH_ARM, UC_MODE_THUMB, UC_HOOK_INTR, UC_HOOK_CODE
from unicorn.arm_const import *

RTP, DI = 0x082B2BD6, 0x080F34C0
RX, CMD, CHAN = 0x080E3750, 0x080F0948, 0x080F2058
RX_STOCK, CMD_STOCK = bytes.fromhex("38b50d464ff00001"), bytes.fromhex("034b1b690bb110f0")
SLOTS = {"raw": 0x087CBB64, "action": 0x087CBB6C, "template": 0x087AB8A4}
STOCK = {"raw": 0x081C4505, "action": 0x082AE8DD, "template": 0x081E0A03}
RTP_STOCK = bytes.fromhex("01ee10ca91ed010ab8ee400bb8ee411b08ee010bbceec00b81ed010a")
DI_STOCK = bytes.fromhex("2de9f04f4ff00707")
STOP, SCRATCH, SP = 0x09F00000, 0x09E00000, 0x09D00000
REGS = [UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_R3]
SAVED = [UC_ARM_REG_R4, UC_ARM_REG_R5, UC_ARM_REG_R6, UC_ARM_REG_R7, UC_ARM_REG_R8,
         UC_ARM_REG_R9, UC_ARM_REG_R10, UC_ARM_REG_R11]

slot = open(sys.argv[1], "rb").read()
h = 0x811C9DC5
for b in slot[:-4]: h = (h ^ b) * 0x01000193 & 0xFFFFFFFF
assert h == struct.unpack("<I", slot[-4:])[0], "checksum"
tag, abi, firmware, version = struct.unpack("<4s3I", slot[-20:-4])
assert (tag, abi, firmware) == (b"HBVR", 2, 0x00010102)
hrl = slot[:-20]
_, entry, image, span, count, align = struct.unpack_from("<6I", hrl)
assert len(hrl) == 24 + image + 4 * count
assert version

CURVED = sys.argv[2] == "curve"
VOL, POST, MANAGER, VTABLE, MAX_FN = 0x081E47A8, 0x084173DC, 0x08812CE0, 0x087A04B0, 0x08200000
MAXIMUM = 1000

class Nano:
    def __init__(self, base, rtp=RTP_STOCK, di=DI_STOCK, rx=RX_STOCK, cmd=CMD_STOCK):
        self.base, self.irq, self.hits, self.cmds, self.posts = base, [], [], [], []
        m = self.m = Uc(UC_ARCH_ARM, UC_MODE_THUMB)
        m.mem_map(0x08000000, 0x02000000)
        m.reg_write(UC_ARM_REG_C1_C0_2, m.reg_read(UC_ARM_REG_C1_C0_2) | (0xF << 20))
        m.reg_write(UC_ARM_REG_FPEXC, 0x40000000)
        m.mem_write(RTP, rtp); m.mem_write(DI, di)
        m.mem_write(DI + 8, bytes.fromhex("bde8f08f"))  # pop {r4-fp,pc}, stands in for the rest
        # set(manager, route, volume): just stores the volume, like the real one ends up doing
        m.mem_write(VOL, bytes.fromhex("2de9f047044600200229" "e266" "bde8f087"))
        m.mem_write(POST, bytes.fromhex("1346002203f0eabe"))
        m.mem_write(MANAGER, struct.pack("<I", SCRATCH + 0xC00)); m.mem_write(SCRATCH + 0xC00, struct.pack("<I", VTABLE))
        m.mem_write(VTABLE + 0x84, struct.pack("<I", MAX_FN | 1))
        m.mem_write(RX, rx + bytes.fromhex("38bd")); m.mem_write(CMD, cmd)
        for k, a in SLOTS.items(): m.mem_write(a, struct.pack("<I", STOCK[k]))
        img = bytearray(span); img[:image] = hrl[24:24 + image]
        for off in struct.unpack_from(f"<{count}I", hrl, 24 + image):
            struct.pack_into("<I", img, off, struct.unpack_from("<I", img, off)[0] + base)
        m.mem_write(base, bytes(img))
        m.hook_add(UC_HOOK_INTR, self.svc)
        m.hook_add(UC_HOOK_CODE, self.code)
    def svc(self, m, *_):
        sel = m.reg_read(UC_ARM_REG_R12); assert sel in (0, 1, 7), sel
        if sel == 0: self.irq.append("off"); m.reg_write(UC_ARM_REG_R0, 0x1234)
        if sel == 1: assert m.reg_read(UC_ARM_REG_R0) == 0x1234; self.irq.append("on")
        for r in (UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_R3): m.reg_write(r, 0xDEAD)
    def code(self, m, a, *_):
        if a in (POST, MAX_FN):
            if a == POST: self.posts.append(m.reg_read(UC_ARM_REG_R0))
            m.reg_write(UC_ARM_REG_R0, 0 if a == POST else MAXIMUM); m.reg_write(UC_ARM_REG_PC, m.reg_read(UC_ARM_REG_LR))
        if a == CMD:
            peer, cmd = m.reg_read(UC_ARM_REG_R0), bytes(m.mem_read(m.reg_read(UC_ARM_REG_R2), 12))
            body, size = struct.unpack("<IH", cmd[4:10])
            self.cmds.append((bytes(m.mem_read(peer, 6)), cmd[:4], bytes(m.mem_read(body, size))))
            m.reg_write(UC_ARM_REG_R0, 0); m.reg_write(UC_ARM_REG_PC, m.reg_read(UC_ARM_REG_LR))
        for k, s in STOCK.items():
            if a == s & ~1:
                self.hits.append((k, [m.reg_read(r) for r in REGS]))
                m.reg_write(UC_ARM_REG_R0, 0x77); m.reg_write(UC_ARM_REG_PC, m.reg_read(UC_ARM_REG_LR))
    def call(self, fn, *args):
        m = self.m
        for i, r in enumerate(SAVED): m.reg_write(r, 0xA0 + i)
        for r, v in zip(REGS, args): m.reg_write(r, v)
        m.reg_write(UC_ARM_REG_SP, SP); m.reg_write(UC_ARM_REG_LR, STOP | 1)
        m.emu_start(fn | 1, STOP, count=20000)
        assert m.reg_read(UC_ARM_REG_PC) == STOP and m.reg_read(UC_ARM_REG_SP) == SP
        assert [m.reg_read(r) for r in SAVED] == [0xA0 + i for i in range(8)]
        return m.reg_read(UC_ARM_REG_R0)
    def boot(self): self.call(self.base + entry, self.base, span, version); return self
    def word(self, a): return struct.unpack("<I", self.m.mem_read(a, 4))[0]
    def send_packet(self, before, frames):
        m = self.m
        m.mem_write(SCRATCH + 4, struct.pack("<I", before))
        m.reg_write(UC_ARM_REG_R1, SCRATCH); m.reg_write(UC_ARM_REG_R12, frames)
        m.reg_write(UC_ARM_REG_D8, struct.unpack("<Q", struct.pack("<d", 128 / 44.1))[0])
        m.emu_start(RTP | 1, RTP + 28)
        return self.word(SCRATCH + 4)

def record(*v): return struct.pack("<4HI2H", *v[:3], 0, 1, v[3], 0)

for base in (0x09A00000, 0x08C41230):
    n = Nano(base).boot()
    assert n.irq == ["off", "on"] * (4 if CURVED else 3)
    for k, a in SLOTS.items():
        assert n.word(a) & 1 and base <= n.word(a) - 1 < base + image, k
    print(f"base {base:#x}: loader checks pass")

    ts = 0
    for i in range(3000): ts = n.send_packet(ts, 5)
    assert ts == 3000 * 640, ts
    assert n.send_packet(0xFFFFFF00, 5) == (0xFFFFFF00 + 640) & 0xFFFFFFFF
    print("  timestamps go up 640 a packet, wraparound ok")

    n.m.mem_write(SCRATCH, record(0x05AC, 0x1266, 0, 2)); n.call(DI, SCRATCH, 0x5555)
    assert bytes(n.m.mem_read(SCRATCH, 16)) == record(0x1D6B, 0x0246, 0x0542, 2)
    other = record(0x004C, 0x1266, 0, 1)
    n.m.mem_write(SCRATCH, other); n.call(DI, SCRATCH, 0x5555)
    assert bytes(n.m.mem_read(SCRATCH, 16)) == other
    print("  device id swapped, stock function still runs, other records left alone")

    n.m.mem_write(SCRATCH, b"HandleGotoMainScreen\0"); n.m.mem_write(SCRATCH + 64, b"NanoAppsInitialize\0")
    args = {"raw": (1, 2), "action": (1, SCRATCH, 3), "template": (1, 2, 3, 4)}
    for k, a in args.items():
        n.hits.clear(); r = n.call(n.word(SLOTS[k]) & ~1, *a)
        assert n.hits[0][0] == k and tuple(n.hits[0][1][:len(a)]) == a and r == 0x77, k
    n.hits.clear(); assert n.call(n.word(SLOTS["action"]) & ~1, 1, SCRATCH + 64, 0) == 1 and not n.hits
    n.call(n.word(SLOTS["action"]) & ~1, 1, 0, 3); assert n.hits
    print("  home screen calls pass straight through to stock")

    peer, events = bytes(range(1, 7)), bytes.fromhex("02110e0c480000195810000005030301")
    n.m.mem_write(CHAN, struct.pack("<I", SCRATCH + 0x800))
    n.m.mem_write(SCRATCH + 0x800, struct.pack("<HHI", 0, 1, SCRATCH + 0x900))
    n.m.mem_write(SCRATCH + 0x900, struct.pack("<BBHH", 2, 0, 0x304, 0x17))
    n.m.mem_write(SCRATCH + 0x92E, peer)
    def receive(p, channel=0x304):
        n.cmds.clear(); n.m.mem_write(SCRATCH + 0x400, p); n.call(RX, channel, SCRATCH + 0x400, len(p))
        return n.cmds
    def command(v): return [(peer, bytes([0, 9, 0, 0]), bytes([0, 0x19, 0x58, 0x50, 0, 0, 1, v]))]
    def set_volume(v, route=5): n.call(VOL, SCRATCH + 0xC00, route, v, 0)
    if CURVED:
        set_volume(500); assert not n.posts                # nothing connected yet
    want = command(57 if CURVED else int(sys.argv[2]))
    assert receive(events + b"\x0d\x02") == want
    assert not receive(events + b"\x03\x02")           # no remote volume
    assert not receive(events + b"\x0d\x02", 0x999)    # not an open channel
    assert not receive(events[:9])                     # cut off
    print("  volume set once, only on headphones that have it")
    if CURVED:
        got = []
        for v in range(0, MAXIMUM + 1, 50):
            n.cmds.clear(); n.posts.clear()
            set_volume(v); set_volume(v)
            assert len(n.posts) == 1 and n.word(SCRATCH + 0xC6C) == v   # two quick clicks, one message
            n.call(n.posts[0] & ~1, 0)
            got.append(n.cmds[0][2][7]); assert n.cmds == command(got[-1])
            assert abs(got[-1] - 127 * 0.2 * 5 ** (v / MAXIMUM)) < 1.6, (v, got[-1])
        assert got == sorted(set(got)) and got[-1] == 127
        n.cmds.clear(); n.posts.clear()
        set_volume(MAXIMUM); n.call(n.posts[0] & ~1, 0); assert not n.cmds   # same volume, no repeat
        n.posts.clear(); set_volume(300, route=1); assert not n.posts        # wired headphones left alone
        n.m.mem_write(SCRATCH + 0x900, b"\0"); set_volume(400); n.call(n.posts[0] & ~1, 0); assert not n.cmds
        n.posts.clear(); set_volume(500); assert not n.posts                 # disconnected, so it stops
        print("  curve:", " ".join(f"{g * 100 // 127}%" for g in got[::2]))

bad = Nano(0x09A00000, rtp=b"\xAA" * 28, di=b"\xBB" * 8, rx=b"\xCC" * 8).boot()
assert bytes(bad.m.mem_read(RX, 8)) == b"\xCC" * 8
assert bytes(bad.m.mem_read(RTP, 28)) == b"\xAA" * 28 and bytes(bad.m.mem_read(DI, 8)) == b"\xBB" * 8
print("wrong firmware bytes: nothing patched")
stock = Nano(0x09A00000)
print("stock code for comparison goes up", stock.send_packet(0, 5), "from 0 (int store)")
print("ALL GOOD")
