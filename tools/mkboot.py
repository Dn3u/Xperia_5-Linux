#!/usr/bin/env python3
"""Pack/unpack Android boot images (header v0..v2) for Xperia 5 bring-up.

Usage:
  pack    mkboot.py pack   --kernel Image.gz --ramdisk initramfs.cpio.gz \
                           --dtb my.dtb [--template dump/boot_a.img] \
                           [--replace-idx 7] --out images/boot.img
  unpack  mkboot.py unpack --in boot.img --outdir dump/derived/boot

The Xperia 5 bootloader picks the appended DTB by msm-id match; the stock image
carries 9 concatenated FDTs (idx 7 = SM8150 v2, idx 8 = SM8150 v1).  With
--template we keep that exact layout and only swap FDT #7 for our own DTB.
"""
import argparse
import hashlib
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from fdtlib import split_fdts  # noqa: E402

MAGIC = b'ANDROID!'


def page_align(n, page):
    return (n + page - 1) // page * page


def parse_header(data):
    if data[:8] != MAGIC:
        raise SystemExit('not an Android boot image')
    (kernel_size, kernel_addr, ramdisk_size, ramdisk_addr, second_size, second_addr,
     tags_addr, page_size, header_version, os_version) = struct.unpack('<10I', data[8:48])
    hdr = dict(
        kernel_size=kernel_size, kernel_addr=kernel_addr,
        ramdisk_size=ramdisk_size, ramdisk_addr=ramdisk_addr,
        second_size=second_size, second_addr=second_addr,
        tags_addr=tags_addr, page_size=page_size,
        header_version=header_version, os_version=os_version,
        name=data[48:64].rstrip(b'\x00'),
        cmdline=data[64:576].rstrip(b'\x00'),
        id=data[576:608],
        extra_cmdline=data[608:1632].rstrip(b'\x00'),
    )
    if header_version >= 1:
        rsz, roff, hsize = struct.unpack('<IQI', data[1632:1648])
        hdr.update(recovery_dtbo_size=rsz, recovery_dtbo_offset=roff, header_size=hsize)
    if header_version >= 2:
        dsz, daddr = struct.unpack('<IQ', data[1648:1660])
        hdr.update(dtb_size=dsz, dtb_addr=daddr)
    return hdr


def split_sections(data, hdr):
    page = hdr['page_size']
    out = {}
    off = page
    def take(size):
        nonlocal off
        if size == 0:
            return b''
        start = off
        off += page_align(size, page)
        return data[start:start + size]
    out['kernel'] = take(hdr['kernel_size'])
    out['ramdisk'] = take(hdr['ramdisk_size'])
    out['second'] = take(hdr['second_size'])
    if hdr['header_version'] >= 1 and hdr.get('recovery_dtbo_size'):
        out['recovery_dtbo'] = take(hdr['recovery_dtbo_size'])
    if hdr['header_version'] >= 2 and hdr.get('dtb_size'):
        out['dtb'] = take(hdr['dtb_size'])
    return out


def build_header(hdr, kernel, ramdisk, second, dtb, recovery_dtbo=b''):
    page = hdr['page_size']
    hv = hdr['header_version']
    name = (hdr['name'] or b'')[:16].ljust(16, b'\x00')
    cmdline = hdr['cmdline'][:511].ljust(512, b'\x00')
    extra = hdr['extra_cmdline'][:1023].ljust(1024, b'\x00')

    h = bytearray()
    h += MAGIC
    h += struct.pack('<10I', len(kernel), hdr['kernel_addr'], len(ramdisk), hdr['ramdisk_addr'],
                     len(second), hdr['second_addr'], hdr['tags_addr'], page, hv, hdr['os_version'])
    h += name
    h += cmdline
    h += b'\x00' * 32          # id, filled below
    h += extra
    if hv >= 1:
        h += struct.pack('<IQI', len(recovery_dtbo), hdr.get('recovery_dtbo_offset', 0) if recovery_dtbo else 0, 1660)
    if hv >= 2:
        h += struct.pack('<IQ', len(dtb), hdr.get('dtb_addr', 0x01F00000))

    digest = hashlib.sha1()
    for blob in (kernel, ramdisk, second) + ((dtb,) if hv >= 2 else ()):
        digest.update(blob + struct.pack('<I', len(blob)))
    idx = 576
    h[idx:idx + 32] = digest.digest() + b'\x00' * 12
    return bytes(h)


def cmd_pack(a):
    hdr = {
        'kernel_addr': 0x00008000, 'ramdisk_addr': 0x01000000, 'second_addr': 0x00F00000,
        'tags_addr': 0x00000100, 'page_size': 4096, 'header_version': 2,
        'os_version': 0x1C000192, 'name': b'', 'cmdline': b'', 'extra_cmdline': b'',
        'dtb_addr': 0x01F00000, 'recovery_dtbo_offset': 0,
    }
    template_dtb = b''
    if a.template:
        tdata = open(a.template, 'rb').read()
        hdr = parse_header(tdata)
        sec = split_sections(tdata, hdr)
        template_dtb = sec.get('dtb', b'')

    if a.cmdline is not None:
        hdr['cmdline'] = a.cmdline.encode()
    kernel = open(a.kernel, 'rb').read()
    ramdisk = open(a.ramdisk, 'rb').read()
    dtb = open(a.dtb, 'rb').read()

    if template_dtb:
        parts = split_fdts(template_dtb)
        print('template DTB layout: %d FDTs, sizes %s' % (len(parts), [len(p) for p in parts]))
        if not (0 <= a.replace_idx < len(parts)):
            raise SystemExit('replace-idx out of range')
        parts[a.replace_idx] = dtb
        dtb_blob = b''.join(parts)
        print('replacing FDT #%d with %d bytes -> blob %d bytes' % (a.replace_idx, len(dtb), len(dtb_blob)))
    else:
        dtb_blob = dtb

    h = build_header(hdr, kernel, ramdisk, b'', dtb_blob)
    out = bytearray()
    out += h.ljust(hdr['page_size'], b'\x00')
    out += kernel.ljust(page_align(len(kernel), hdr['page_size']), b'\x00')
    out += ramdisk.ljust(page_align(len(ramdisk), hdr['page_size']), b'\x00')
    out += dtb_blob.ljust(page_align(len(dtb_blob), hdr['page_size']), b'\x00')

    os.makedirs(os.path.dirname(os.path.abspath(a.out)), exist_ok=True)
    open(a.out, 'wb').write(bytes(out))
    print('wrote %s (%d bytes, header v%d, kernel %d, ramdisk %d, dtb %d)' % (
        a.out, len(out), hdr['header_version'], len(kernel), len(ramdisk), len(dtb_blob)))
    if len(out) > 67108864:
        print('WARNING: image larger than the 64 MiB boot partition!')


def cmd_unpack(a):
    data = open(a.input, 'rb').read()
    hdr = parse_header(data)
    sec = split_sections(data, hdr)
    os.makedirs(a.outdir, exist_ok=True)
    for k, v in sec.items():
        p = os.path.join(a.outdir, k + '.bin')
        open(p, 'wb').write(v)
        print('%-14s %8d -> %s' % (k, len(v), p))
    open(os.path.join(a.outdir, 'cmdline.txt'), 'wb').write(hdr['cmdline'])
    print('cmdline: %s' % hdr['cmdline'].decode('utf8', 'replace'))
    print('pagesize=%d header_version=%d dtb_addr=0x%x' % (
        hdr['page_size'], hdr['header_version'], hdr.get('dtb_addr', 0)))


def main():
    ap = argparse.ArgumentParser()
    sub = ap.add_subparsers(dest='cmd', required=True)
    p = sub.add_parser('pack')
    p.add_argument('--kernel', required=True)
    p.add_argument('--ramdisk', required=True)
    p.add_argument('--dtb', required=True)
    p.add_argument('--template')
    p.add_argument('--replace-idx', type=int, default=7)
    p.add_argument('--cmdline', help='override command line stored in the boot image header')
    p.add_argument('--out', required=True)
    p.set_defaults(func=cmd_pack)
    u = sub.add_parser('unpack')
    u.add_argument('--in', dest='input', required=True)
    u.add_argument('--outdir', required=True)
    u.set_defaults(func=cmd_unpack)
    a = ap.parse_args()
    a.func(a)


if __name__ == '__main__':
    main()
