#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Replace the raw ARM64 Image in a verified, zero-padded Xperia 5 Linux boot image."""
import argparse
import hashlib
import struct
from pathlib import Path

from mkboot import build_header, page_align, parse_header, split_sections


def replace(template, image, expected_hash):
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
    if sections["kernel"][0x38:0x3c] != b"ARMd" or image[0x38:0x3c] != b"ARMd":
        raise ValueError("both kernels must be uncompressed ARM64 Images")
    if image[0x08:0x10] != sections["kernel"][0x08:0x10]:
        raise ValueError("ARM64 Image text offset differs from the template")
    if not sections.get("dtb"):
        raise ValueError("template has no external DTB")
    page = header["page_size"]
    keys = ("kernel", "ramdisk", "second", "dtb")
    body_end = page + sum(page_align(len(sections[k]), page) for k in keys)
    if any(template[body_end:]):
        raise ValueError("template contains data after boot sections")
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
    parser.add_argument("--image", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    try:
        result = replace(args.template.read_bytes(), args.image.read_bytes(), args.template_sha256)
        with args.output.open("xb") as stream:
            stream.write(result)
    except (ValueError, OSError, struct.error) as error:
        parser.exit(1, f"{error}\n")
    print(f"{hashlib.sha256(result).hexdigest()}  {args.output}")


if __name__ == "__main__":
    main()
