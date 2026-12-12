#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Replace the raw ARM64 Image in a verified, zero-padded Xperia 5 Linux boot image."""
import argparse
import hashlib
import struct
from pathlib import Path

from fdtlib import Fdt
from mkboot import build_header, page_align, parse_header, split_sections


def read_template(template, expected_hash):
    if hashlib.sha256(template).hexdigest().lower() != expected_hash.lower():
        raise ValueError("boot template SHA-256 does not match")
    if len(template) != 64 * 1024 * 1024:
        raise ValueError("expected a complete 64 MiB Xperia 5 boot image")
    header = parse_header(template)
    if header["header_version"] != 2 or header["page_size"] != 4096:
        raise ValueError("expected Android boot header version 2 and 4096-byte pages")
    sections = split_sections(template, header)
    if sections.get("recovery_dtbo") or template[-64:-60] == b"AVBf":
        raise ValueError("recovery DTBO and AVB templates are unsupported")
    if sections["kernel"][0x38:0x3c] != b"ARMd":
        raise ValueError("template kernel must be an uncompressed ARM64 Image")
    if not sections.get("dtb"):
        raise ValueError("template has no external DTB")
    page = header["page_size"]
    keys = ("kernel", "ramdisk", "second", "dtb")
    body_end = page + sum(page_align(len(sections[k]), page) for k in keys)
    if any(template[body_end:]):
        raise ValueError("template contains data after boot sections")
    return header, sections


def board_dtb(kernel):
    signature = b"\xd0\x0d\xfe\xed"
    matches = []
    offset = kernel.find(signature)
    while offset >= 0:
        remaining = len(kernel) - offset
        if offset % 8 == 0 and remaining >= 40:
            size = struct.unpack_from(">I", kernel, offset + 4)[0]
            if 40 <= size <= min(remaining, 2**20):
                blob = kernel[offset:offset + size]
                try:
                    tree = Fdt(blob)
                    compatible = tree.get("/", "compatible") or b""
                    if b"sony,bahamut-generic" in compatible.split(b"\0"):
                        matches.append(blob)
                except (ValueError, IndexError, struct.error):
                    pass
        offset = kernel.find(signature, offset + len(signature))
    if len(matches) != 1:
        raise ValueError("expected one embedded Bahamut DTB in the template kernel")
    return matches[0]


def replace(template, image, expected_hash):
    header, sections = read_template(template, expected_hash)
    if image[0x38:0x3c] != b"ARMd":
        raise ValueError("replacement kernel must be an uncompressed ARM64 Image")
    if image[0x08:0x10] != sections["kernel"][0x08:0x10]:
        raise ValueError("ARM64 Image text offset differs from the template")
    if board_dtb(image) != board_dtb(sections["kernel"]):
        raise ValueError("replacement embedded Bahamut DTB differs from the verified template")
    page = header["page_size"]
    keys = ("kernel", "ramdisk", "second", "dtb")
    sections["kernel"] = image
    blobs = [sections[key] for key in keys]
    result = build_header(header, *blobs).ljust(page, b"\0")
    result += b"".join(blob.ljust(page_align(len(blob), page), b"\0") for blob in blobs)
    if len(result) > len(template):
        raise ValueError("replacement kernel does not fit in the boot partition")
    result = result.ljust(len(template), b"\0")
    if split_sections(result, parse_header(result)) != sections:
        raise ValueError("repacked image failed section verification")
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--template", type=Path, required=True)
    parser.add_argument("--template-sha256", required=True)
    action = parser.add_mutually_exclusive_group(required=True)
    action.add_argument("--image", type=Path)
    action.add_argument("--extract-board-dtb", action="store_true",
                        help="extract the DTB embedded in the verified template kernel")
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    try:
        template = args.template.read_bytes()
        if args.extract_board_dtb:
            _, sections = read_template(template, args.template_sha256)
            result = board_dtb(sections["kernel"])
        else:
            result = replace(template, args.image.read_bytes(), args.template_sha256)
        with args.output.open("xb") as stream:
            stream.write(result)
    except (ValueError, OSError, struct.error) as error:
        parser.exit(1, f"{error}\n")
    print(f"{hashlib.sha256(result).hexdigest()}  {args.output}")


if __name__ == "__main__":
    main()
