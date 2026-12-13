#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Replace the raw ARM64 Image in a verified, zero-padded Xperia 5 Linux boot image."""
import argparse
import hashlib
import struct
import subprocess
from pathlib import Path
from tempfile import TemporaryDirectory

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


def dt_properties(blob):
    tree = Fdt(blob)
    return {(node, name): bytes(tree.blob[offset:offset + size])
            for node, name, offset, size in tree.walk()}


def panel_reset_properties(board):
    """Only enable the tested GPIO6 reset hold on a matching boot template."""
    props = dt_properties(board)
    tlmm = "soc@0/pinctrl@3100000"
    panel = "soc@0/display-subsystem@ae00000/dsi@ae94000/panel@0"
    state = f"{tlmm}/panel-reset-hold-state"
    controller = props.get((tlmm, "phandle"))
    if (not controller or len(controller) != 4 or
            props.get((panel, "compatible")) != b"sony,bahamut-panel\0" or
            props.get((panel, "reset-gpios")) != controller + struct.pack(">II", 6, 1)):
        raise ValueError("template does not describe the verified active-low GPIO6 OLED reset")

    handle = struct.pack(">I", 0x20000)
    expected = {
        (tlmm, "pinctrl-names"): b"default\0",
        (tlmm, "pinctrl-0"): handle,
        (state, "pins"): b"gpio6\0",
        (state, "phandle"): handle,
        (state, "output-low"): b"",
    }
    if any(key in props for key in expected):
        if all(props.get(key) == value for key, value in expected.items()):
            return props
        raise ValueError("template already has an incompatible panel reset pinctrl state")
    if any(name in ("phandle", "linux,phandle") and value == handle
           for (_, name), value in props.items()):
        raise ValueError("panel reset pinctrl phandle is already in use")
    return props | expected


def add_panel_reset_hold(board):
    expected = panel_reset_properties(board)
    if dt_properties(board) == expected:
        return board

    tlmm = "/soc@0/pinctrl@3100000"
    state = f"{tlmm}/panel-reset-hold-state"
    with TemporaryDirectory() as scratch:
        path = Path(scratch) / "bahamut.dtb"
        path.write_bytes(board)
        for options, tail in (
            (("-c",), (state,)),
            (("-t", "s"), (state, "pins", "gpio6")),
            (("-t", "x"), (state, "phandle", "20000")),
            ((), (state, "output-low")),
            (("-t", "s"), (tlmm, "pinctrl-names", "default")),
            (("-t", "x"), (tlmm, "pinctrl-0", "20000")),
        ):
            subprocess.run(("fdtput", *options, path, *tail), check=True)
        result = path.read_bytes()
    if dt_properties(result) != expected:
        raise ValueError("the resulting DTB differs beyond the verified GPIO6 reset hold")
    return result


def replace(template, image, expected_hash, panel_reset_hold=False):
    header, sections = read_template(template, expected_hash)
    if image[0x38:0x3c] != b"ARMd":
        raise ValueError("replacement kernel must be an uncompressed ARM64 Image")
    if image[0x08:0x10] != sections["kernel"][0x08:0x10]:
        raise ValueError("ARM64 Image text offset differs from the template")
    original_board = board_dtb(sections["kernel"])
    candidate_board = board_dtb(image)
    if panel_reset_hold:
        if dt_properties(candidate_board) != panel_reset_properties(original_board):
            raise ValueError("replacement DTB differs beyond the verified GPIO6 reset hold")
    elif candidate_board != original_board:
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
    parser.add_argument("--panel-reset-hold", action="store_true",
                        help="apply or verify the known Bahamut GPIO6 early panel reset hold")
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    try:
        template = args.template.read_bytes()
        if args.extract_board_dtb:
            _, sections = read_template(template, args.template_sha256)
            result = board_dtb(sections["kernel"])
            if args.panel_reset_hold:
                result = add_panel_reset_hold(result)
        else:
            result = replace(template, args.image.read_bytes(), args.template_sha256,
                             panel_reset_hold=args.panel_reset_hold)
        with args.output.open("xb") as stream:
            stream.write(result)
    except (ValueError, OSError, struct.error, subprocess.CalledProcessError) as error:
        parser.exit(1, f"{error}\n")
    print(f"{hashlib.sha256(result).hexdigest()}  {args.output}")


if __name__ == "__main__":
    main()
