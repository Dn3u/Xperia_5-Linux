#!/usr/bin/env python3
"""Control ET580 power and reset using named GPIO lines."""
from contextlib import contextmanager
import fcntl
import os
from pathlib import Path
import struct

GPIO_CHIP_INFO = 0x8044B401
GPIO_LINE_INFO = 0xC100B405
GPIO_GET_LINE = 0xC250B407
GPIO_SET_VALUES = 0xC010B40F
GPIO_OUTPUT = 1 << 3
GPIO_ACTIVE_LOW = 1 << 1
GPIO_ATTR_OUTPUT_VALUES = 2

def c_string(buffer):
    return buffer.split(b"\0", 1)[0]

@contextmanager
def output(chip_label, offset, name, *, active_low=False, value=False):
    for path in sorted(Path("/dev").glob("gpiochip*")):
        with path.open("rb") as chip:
            info = bytearray(68)
            fcntl.ioctl(chip, GPIO_CHIP_INFO, info)
            if c_string(info[32:64]) != chip_label:
                continue
            line = bytearray(256)
            struct.pack_into("=I", line, 64, offset)
            fcntl.ioctl(chip, GPIO_LINE_INFO, line)
            if c_string(line[:32]) != name or struct.unpack_from("=Q", line, 72)[0] & 1:
                raise RuntimeError(f"Unexpected or busy GPIO {name.decode()}")
            request = bytearray(592)
            struct.pack_into("=I", request, 0, offset)
            request[256:269] = b"xperia5-et580"
            flags = GPIO_OUTPUT | (GPIO_ACTIVE_LOW if active_low else 0)
            struct.pack_into("=QI", request, 288, flags, 1)
            struct.pack_into("=IIQQ", request, 320, GPIO_ATTR_OUTPUT_VALUES, 0, value, 1)
            struct.pack_into("=I", request, 560, 1)
            fcntl.ioctl(chip, GPIO_GET_LINE, request)
            fd = struct.unpack_from("=i", request, 588)[0]
        try:
            def set_value(active):
                fcntl.ioctl(fd, GPIO_SET_VALUES, struct.pack("=QQ", active, 1))
            yield set_value
        finally:
            os.close(fd)
        return
    raise RuntimeError(f"GPIO controller is missing: {chip_label.decode()}")

