"""Minimal FDT (dtb) reader/writer helpers for Xperia 5 boot bring-up."""
import struct

FDT_MAGIC = 0xD00DFEED
FDT_BEGIN_NODE, FDT_END_NODE, FDT_PROP, FDT_NOP, FDT_END = 1, 2, 3, 4, 9


class Fdt:
    def __init__(self, blob: bytes):
        self.blob = bytearray(blob)
        (magic, totalsize, off_struct, off_strings, off_rsvmap, version,
         lastcomp, boot_cpuid, size_strings, size_struct) = struct.unpack('>10I', bytes(self.blob[:40]))
        if magic != FDT_MAGIC:
            raise ValueError('not an FDT: %08x' % magic)
        self.off_struct, self.off_strings = off_struct, off_strings
        self.size_struct, self.size_strings = size_struct, size_strings
        self.totalsize = totalsize

    def string_at(self, off):
        b = bytes(self.blob[self.off_strings + off:self.off_strings + self.size_strings])
        return b[:b.index(b'\x00')].decode()

    def walk(self):
        """Yield (path, propname, value_abs_offset, length)."""
        pos = self.off_struct
        end = self.off_struct + self.size_struct
        path = []
        while pos < end:
            tok, = struct.unpack('>I', bytes(self.blob[pos:pos + 4]))
            pos += 4
            if tok == FDT_BEGIN_NODE:
                nul = self.blob.index(b'\x00', pos, end)
                name = bytes(self.blob[pos:nul]).decode('utf8', 'replace')
                pos = (nul + 4) & ~3
                path.append(name)
            elif tok == FDT_END_NODE:
                path.pop()
            elif tok == FDT_PROP:
                ln, nameoff = struct.unpack('>II', bytes(self.blob[pos:pos + 8]))
                pos += 8
                yield '/'.join(p for p in path if p) or '/', self.string_at(nameoff), pos, ln
                pos = (pos + ln + 3) & ~3
            elif tok == FDT_NOP:
                continue
            elif tok == FDT_END:
                break

    def get(self, nodepath, prop):
        for p, n, off, ln in self.walk():
            if p == nodepath and n == prop:
                return bytes(self.blob[off:off + ln])
        return None

    def set_inplace(self, nodepath, prop, value: bytes):
        for p, n, off, ln in self.walk():
            if p == nodepath and n == prop:
                if len(value) != ln:
                    raise ValueError('size mismatch for %s/%s: %d != %d' % (nodepath, prop, len(value), ln))
                self.blob[off:off + ln] = value
                return True
        return False

    def u32s(self, nodepath, prop):
        v = self.get(nodepath, prop)
        if v is None:
            return None
        return list(struct.unpack('>%dI' % (len(v) // 4), v))

    def tobytes(self):
        return bytes(self.blob)


def split_fdts(blob: bytes):
    """Split a concatenated FDT blob into individual DTBs, in order."""
    parts = []
    pos = 0
    n = len(blob)
    while pos + 40 <= n:
        magic, totalsize = struct.unpack('>II', blob[pos:pos + 8])
        if magic != FDT_MAGIC:
            break
        if not 40 <= totalsize <= n - pos:
            raise ValueError('invalid size for concatenated FDT at offset %d' % pos)
        parts.append(blob[pos:pos + totalsize])
        pos += totalsize
    return parts
