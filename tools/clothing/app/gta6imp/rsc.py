"""RAGE9 resource container (GTA VI 1.0.2.1), as decoded by vicerpf.

A decoded resource is the virtual (system) block followed by the physical (graphics)
block. Pointers: 0x5xxxxxxx = virtual offset, 0x6xxxxxxx = physical offset.
The u64 at sys+0x08 points to the page map: 8 zero bytes, u8 virtual-block count (+8), u8 physical-block
count (+9), 6 pad bytes, then one u64 per block from +16 (zero on disk, filled by the loader).
"""
import struct
from dataclasses import dataclass, field

SYS_BASE = 0x50000000
GFX_BASE = 0x60000000


def u16(b, o):
    return struct.unpack_from('<H', b, o)[0]


def u32(b, o):
    return struct.unpack_from('<I', b, o)[0]


def u64(b, o):
    return struct.unpack_from('<Q', b, o)[0]


def f32(b, o):
    return struct.unpack_from('<f', b, o)[0]


@dataclass
class Resource:
    sys: bytearray
    gfx: bytearray
    # location-word flag bits (low 4 bits of each size word + bit 31 of word 0), kept verbatim
    vflags: int = 0
    pflags: int = 0
    name: str = ''

    @classmethod
    def from_decoded(cls, data, virtual_size, name=''):
        return cls(bytearray(data[:virtual_size]), bytearray(data[virtual_size:]), name=name)

    def decoded(self):
        return bytes(self.sys) + bytes(self.gfx)

    def sys_off(self, p):
        if p >> 28 == 5:
            o = p & 0x0FFFFFFF
            if o < len(self.sys):
                return o
        return None

    def gfx_off(self, p):
        if p >> 28 == 6:
            o = p & 0x0FFFFFFF
            if o <= len(self.gfx):
                return o
        return None

    def page_map(self):
        pm = u64(self.sys, 8)
        o = self.sys_off(pm)
        if o is None:
            return None
        # layout (proven on 24 resources, e.g. full+hi at sys 0xf430: 8 zero bytes, then 02 02, 6 pad bytes,
        # then the block entries); the writer edits the physical count at +9
        nv, np_ = self.sys[o + 8], self.sys[o + 9]
        return dict(offset=o, virtual_blocks=nv, physical_blocks=np_,
                    entries=[u64(self.sys, o + 16 + 8 * i) for i in range(nv + np_)])


def block_sizes(total, cap=None):
    """Split a page into memory-map blocks the way the location size word does.

    GUESS (vicerpf FORMAT.md 'memory map'): the u32 size word encodes the page size;
    the loader builds up to 2 blocks per page: size & 0x7FFF0000 (one big block, a
    multiple of 64 KiB) and size & 0xFFF0 (the 16-byte-aligned tail). Proven on the
    sweatshirt: virtual 67504 = 65536 + 1968, physical 391392 = 327680 + 63712, and the
    page map holds 02 02 (two blocks each), matching vicerpf's chunk sizes.
    """
    big = total & 0x7FFF0000
    small = total & 0xFFF0
    assert big + small == total, f'size {total:#x} not representable as big+small'
    return [s for s in (big, small) if s]
