import struct, sys

def dump(name):
    d = open(name, 'rb').read()
    code0, code1 = struct.unpack('<II', d[0:8])
    text_offset, image_size, flags = struct.unpack('<QQQ', d[8:32])
    res2, res3, res4 = struct.unpack('<QQQ', d[32:56])
    magic = d[56:60]
    res5, = struct.unpack('<I', d[60:64])
    print('===', name)
    print('  code0=%08x code1=%08x' % (code0, code1))
    print('  text_offset=0x%x image_size=0x%x (%d MiB)' % (text_offset, image_size, image_size // 1048576))
    print('  flags=0x%x  (BE=%d, 64K=%d, phys_placement=%d, relocatable=%d)' % (
        flags, flags & 1, (flags >> 1) & 1, (flags >> 2) & 1, (flags >> 3) & 1))
    print('  magic=%r res5=0x%x' % (magic, res5))

dump('build/Image')
dump('dump/derived/boot_stock/kernel.bin')
