#!/usr/bin/env python3
"""Rebuild a 64MiB boot partition image that keeps the stock AVB structure
(stock embedded vbmeta + AVBf footer) but carries our kernel/ramdisk/dtb.

Rationale: xboot reads the AVB footer at the end of the partition; an image
without it is rejected before any boot attempt (slot-retry-count never moves).
"""
import argparse
import struct


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--image', required=True, help='our small boot.img')
    ap.add_argument('--stock', default='dump/boot_a.img')
    ap.add_argument('--out', required=True)
    a = ap.parse_args()

    stock = open(a.stock, 'rb').read()
    ours = open(a.image, 'rb').read()

    footer = stock[-64:]
    assert footer[:4] == b'AVBf', 'stock image has no AVB footer'
    orig, voff, vsz = struct.unpack('>QQQ', footer[12:36])
    print('stock: size=%d orig=%d vbmeta_off=%d vbmeta_size=%d' % (len(stock), orig, voff, vsz))
    print('ours : %d bytes' % len(ours))

    if len(ours) > voff:
        raise SystemExit('our image (%d) does not fit below stock vbmeta offset (%d)' % (len(ours), voff))

    out = bytearray(stock)
    out[0:len(ours)] = ours
    # 清掉残留的旧内核数据，保持结构干净
    for i in range(len(ours), voff):
        out[i] = 0
    open(a.out, 'wb').write(bytes(out))
    print('wrote %s (%d bytes), our image at 0..%d, stock vbmeta kept at %d' % (a.out, len(out), len(ours), voff))


if __name__ == '__main__':
    main()
