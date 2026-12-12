#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Extract Sony Xperia 5 camera mode data from a local libcammw.so."""

import argparse
from pathlib import Path
import struct
import subprocess


VULTURE = "_ZN5cammw23CameraSensorSonyVulture"
TELEPHOTO = "_ZN5cammw22CameraSensorSonyS5k3m3"
ULTRAWIDE = "_ZN5cammw24CameraSensorSonyS5k3m3sn"
MODE_WORDS = 131
REG = struct.Struct("<III")
CAMREG = struct.Struct("<HHBxH")


class SonyCameraLibrary:
    def __init__(self, path, sensor=VULTURE):
        self.sensor = sensor
        self.blob = path.read_bytes()
        # The proprietary Xperia 5 library uses little-endian ARM ELF32.
        if self.blob[:7] != b"\x7fELF\x01\x01\x01":
            raise ValueError("expected little-endian ELF32")
        if struct.unpack_from("<H", self.blob, 18)[0] != 40:
            raise ValueError("expected an ARM library")
        phoff = struct.unpack_from("<I", self.blob, 28)[0]
        entsize, count = struct.unpack_from("<HH", self.blob, 42)
        if entsize != 32 or phoff + count * entsize > len(self.blob):
            raise ValueError("invalid ELF program table")
        self.load_segments = []
        for entry in range(phoff, phoff + count * entsize, entsize):
            kind, offset, va, _, size, _, _, _ = struct.unpack_from(
                "<8I", self.blob, entry
            )
            if kind == 1 and offset + size <= len(self.blob):
                self.load_segments.append((va, size, offset))

        symbols = subprocess.check_output(
            ["nm", "-D", "--defined-only", "--format=posix", str(path)],
            text=True,
        )
        self.symbols = {}
        for line in symbols.splitlines():
            fields = line.split()
            if len(fields) == 4 and fields[0].startswith(sensor):
                name, _, address, size = fields
                self.symbols[name] = (int(address, 16), int(size, 16))

    def read(self, address, size):
        for va, length, offset in self.load_segments:
            if 0 <= address - va <= length - size:
                start = offset + address - va
                return self.blob[start : start + size]
        raise ValueError(f"table at {address:#x} exceeds file-backed memory")

    def symbol(self, suffix, size):
        address, actual_size = self.symbols[self.sensor + suffix]
        if actual_size != size:
            raise ValueError(f"unexpected layout for {suffix}")
        return self.read(address, size)

    def register_list(self, count, address):
        if not 2 <= count <= 512:
            raise ValueError("invalid register list length")
        records = list(REG.iter_unpack(self.read(address, count * REG.size)))
        if records.pop() != (0, 0, 0xF0000000):
            raise ValueError("register list has no terminator")
        table = []
        for reg, value, operation in records:
            if operation != 0xFFFF0000 or reg > 0xFFFF or value > 0xFF:
                raise ValueError("expected only byte register writes")
            if reg == 0x0100 and value:
                raise ValueError("mode tables must leave the sensor in standby")
            table.append((reg, value))
        return table


def extract(library):
    sequences = library.symbol("10defaultSeqE", 0x170)
    params = library.symbol("13defaultParamsE", 22 * MODE_WORDS * 4)
    csi = library.symbol("15mCsiInfoDefaultE", 0x1C0)

    lanes, lane_map, cphy = struct.unpack_from("<3I", csi)
    if (lanes, lane_map, cphy) != (3, 0x210, 1):
        raise ValueError("unexpected original CSI configuration")

    # The first primary-sensor entry is the normal full-resolution mode.
    mode = struct.unpack_from(f"<{MODE_WORDS}I", params)
    if mode[12:17] != (4032, 3024, 987430000, 17, 1):
        raise ValueError("unexpected full-resolution mode")
    tables = {
        "init": library.register_list(*struct.unpack_from("<2I", sequences)),
        "size": library.register_list(*mode[115:117]),
        "pll": library.register_list(*mode[117:119]),
        "timing": library.register_list(*mode[119:121]),
    }

    registers = {register: value for table in tables.values() for register, value in table}
    expected = {
        0x0111: 3, 0x0112: 10, 0x0113: 10, 0x0114: 2,
        0x0136: 24, 0x0137: 0,
        0x034C: 0x0F, 0x034D: 0xC0, 0x034E: 0x0B, 0x034F: 0xD0,
    }
    if any(registers.get(reg) != value for reg, value in expected.items()):
        raise ValueError("register tables do not configure the expected mode")
    return tables


def s5k3m3_records(library, count, address):
    if not 1 <= count <= 1024:
        raise ValueError("invalid S5K3M3 register list length")
    records = list(REG.iter_unpack(library.read(address, count * REG.size)))
    if records.pop() != (0, 0, 0xF0000000):
        raise ValueError("S5K3M3 register list has no terminator")
    for reg, value, operation in records:
        if operation == 0x00020000 and reg == 0 and 1 <= value <= 10:
            yield (0, 0, 0, value * 1000)
        elif (operation == 0xFFFE0000 and reg <= 0xffff and value <= 0xffff
              and not (reg == 0x0100 and value)):
            yield (reg, value, 2, 0)
        else:
            raise ValueError("unexpected S5K3M3 register operation")


def extract_s5k3m3(library):
    sequences = library.symbol("10defaultSeqE", 0xA0)
    params = library.symbol("13defaultParamsE", 11 * MODE_WORDS * 4)
    csi = library.symbol("15mCsiInfoDefaultE", 0xE0)
    if struct.unpack_from("<3I", csi) != (4, 0x4320, 0):
        raise ValueError("unexpected S5K3M3 CSI configuration")

    if library.sensor == ULTRAWIDE:
        mode_rect = (8, 8, 4208, 3120)
        crop = (8, 8, 4215, 3127)
    else:
        mode_rect = (0, 0, 4032, 3024)
        crop = (96, 56, 4127, 3079)
    mode = struct.unpack_from(f"<{MODE_WORDS}I", params)
    width, height = mode_rect[2:]
    if mode[:4] != mode_rect or mode[12:15] != (width, height, 588000000):
        raise ValueError("unexpected S5K3M3 full-resolution mode")

    init = struct.unpack_from("<2I", sequences)
    lists = (init, mode[115:117], mode[117:119], mode[119:121], mode[121:123])
    records = [record for pair in lists for record in s5k3m3_records(library, *pair)]
    registers = {reg: value for reg, value, width, _ in records if width == 2}
    expected = {
        0x0136: 0x1800, 0x0114: 0x0300, 0x0340: 3399, 0x0342: 4704,
        0x0344: crop[0], 0x0346: crop[1], 0x0348: crop[2], 0x034a: crop[3],
        0x034c: width, 0x034e: height,
    }
    if any(registers.get(reg) != value for reg, value in expected.items()):
        raise ValueError("register tables do not configure the expected S5K3M3 mode")
    return (struct.pack("<8sI", b"S5KREGS1", len(records))
            + b"".join(CAMREG.pack(*record) for record in records))


def encode(tables):
    result = bytearray(struct.pack("<8sI", b"CAMREGS1", len(tables)))
    for name, table in tables.items():
        result.extend(struct.pack("<16sI", name.encode("ascii"), len(table)))
        for address, value in table:
            result.extend(CAMREG.pack(address, value, 1, 0))
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("library", type=Path, help="vendor/lib/libcammw.so")
    parser.add_argument("output", type=Path, help="local register-table firmware")
    parser.add_argument("--sensor", choices=("imx563", "s5k3m3-tele", "s5k3m3-ultrawide"),
                        default="imx563")
    args = parser.parse_args()

    try:
        if args.sensor == "imx563":
            tables = extract(SonyCameraLibrary(args.library))
            data = encode(tables)
        else:
            sensor = TELEPHOTO if args.sensor == "s5k3m3-tele" else ULTRAWIDE
            data = extract_s5k3m3(SonyCameraLibrary(args.library, sensor))
        with args.output.open("xb") as output:
            output.write(data)
    except (KeyError, OSError, ValueError, struct.error, subprocess.CalledProcessError) as error:
        parser.exit(1, f"{error}\n")

    print(f"{args.sensor}: {len(data)} bytes of mode data")


if __name__ == "__main__":
    main()
