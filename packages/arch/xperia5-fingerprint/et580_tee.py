#!/usr/bin/env python3
"""ET580 communication through the Linux QSEECOM and GPIO interfaces."""

import fcntl
import os
import select
import struct
import time
from pathlib import Path
from ctypes import addressof, c_ubyte

TEE_VERSION = 0x800CA400
TEE_SHM_ALLOC = 0xC010A401
TEE_OPEN_SESSION = 0x8010A402
TEE_INVOKE = 0x8010A403
TEE_CLOSE_SESSION = 0x8004A405
IMPL_QSEECOM = 5

VALUE_INPUT = 1
MEMREF_INPUT = 5
MEMREF_OUTPUT = 6
MEMREF_INOUT = 7

REQUEST_SIZE = 0x880
RESPONSE_SIZE = 0x840
REPLY_SIZE = 0xE4
REQUEST = 0
RESPONSE = 0x1000
REPLY_A = 0x2000
REPLY_B = 0x3000

APP_NAME = b"egista\0"
RBS_HEADER = 0x5C
RBS_SENSOR_ENVELOPE = 0xE0
RBS_INIT_ALGORITHM = 1
RBS_INIT_SENSOR = 2
RBS_UNINIT_SDK = 3
RBS_UNINIT_ALGORITHM = 4
RBS_UNINIT_SENSOR = 5
RBS_CALIBRATE = 6
RBS_GET_HWID = 100
RBS_CAPTURE_FRAME = 8
RBS_GET_ENROLLED_COUNT = 9
RBS_SET_USER_DATA_PATH = 24
RBS_SET_DATA_PATH = 25
RBS_CHECK_FINGER_LOST = 0x25
RBS_OPEN_SPI = 0x29
RBS_CLOSE_SPI = 0x2A
RBS_FINGER_RELEASED = 6


def open_qseecom():
    fd = os.open("/dev/xperia5-et580-tee", os.O_RDWR | os.O_CLOEXEC)
    try:
        version = bytearray(12)
        fcntl.ioctl(fd, TEE_VERSION, version)
        if struct.unpack_from("=I", version)[0] == IMPL_QSEECOM:
            return fd
        raise OSError("The ET580 TEE node is not QSEECOM")
    except BaseException:
        os.close(fd)
        raise


def buffer_ioctl(fd, command, header, params):
    payload = header + b"".join(struct.pack("=QQQQ", *param) for param in params)
    payload = bytearray(payload)
    pointer = (c_ubyte * len(payload)).from_buffer(payload)
    fcntl.ioctl(fd, command, struct.pack("=QQ", addressof(pointer), len(payload)))
    return payload


class SensorCommandError(RuntimeError):
    def __init__(self, command, status, origin, app_status):
        super().__init__(f"ET580 command {command} failed ({status:#x}/{origin:#x}, {app_status})")
        self.status = status
        self.app_status = app_status


def invoke_sensor(fd, session, shm_id, mem, command, argument=0, *,
                  data=b"", reply_size=0, finger_id=0):
    mem[REQUEST:REQUEST + REQUEST_SIZE] = b"\0" * REQUEST_SIZE
    mem[RESPONSE:RESPONSE + RESPONSE_SIZE] = b"\xa5" * RESPONSE_SIZE
    for offset in (REPLY_A, REPLY_B):
        mem[offset:offset + REPLY_SIZE] = b"\xa5" * REPLY_SIZE
    struct.pack_into("<I", mem, REQUEST, RBS_SENSOR_ENVELOPE)
    struct.pack_into("<IIII", mem, REQUEST + RBS_HEADER,
                     RBS_SENSOR_ENVELOPE, command, argument, finger_id)
    if data:
        start = REQUEST + RBS_HEADER + 20
        if len(data) > REQUEST_SIZE - start:
            raise ValueError("Command data exceeds the shared request buffer")
        struct.pack_into("<I", mem, start - 4, len(data))
        mem[start:start + len(data)] = data
    params = [(MEMREF_INPUT, REQUEST, REQUEST_SIZE, shm_id),
              (MEMREF_OUTPUT, RESPONSE, RESPONSE_SIZE, shm_id)]
    if command in (RBS_GET_HWID, RBS_CAPTURE_FRAME, RBS_CHECK_FINGER_LOST):
        reply_size = REPLY_SIZE
    if reply_size:
        struct.pack_into("<I", mem, REQUEST + 12, reply_size)
        mem[REQUEST + 28] = ord("Z")
        params.extend([
            (VALUE_INPUT, 4, 4, 0),
            (MEMREF_INOUT, REPLY_A, reply_size, shm_id),
            (VALUE_INPUT, 8, 4, 0),
            (MEMREF_INOUT, REPLY_B, reply_size, shm_id),
        ])
    header = struct.pack("=IIIIII", 0, session, 0, 0, 0, len(params))
    response = buffer_ioctl(fd, TEE_INVOKE, header, params)
    status, origin = struct.unpack_from("=II", response, 12)
    app_status = struct.unpack_from("<i", mem, RESPONSE + 16)[0]
    if status or app_status:
        raise SensorCommandError(command, status, origin, app_status)


def open_gpio_irq():
    for device in sorted(Path("/dev").glob("gpiochip*")):
        fd = os.open(device, os.O_RDONLY | os.O_CLOEXEC)
        try:
            chip = bytearray(68)
            fcntl.ioctl(fd, 0x8044B401, chip)
            if bytes(chip[32:64]).split(b"\0", 1)[0] != b"3100000.pinctrl":
                continue
            line = bytearray(256)
            struct.pack_into("=I", line, 64, 118)
            fcntl.ioctl(fd, 0xC100B405, line)
            if bytes(line[:32]).split(b"\0", 1)[0] != b"FP_INT":
                raise RuntimeError("unexpected GPIO line name")
            if struct.unpack_from("=Q", line, 72)[0] & 1:
                raise RuntimeError("ET580 GPIO IRQ is already in use")
            request = bytearray(592)
            struct.pack_into("=I", request, 0, 118)
            request[256:268] = b"x5-et580-irq"
            struct.pack_into("=Q", request, 288, 4 | 16 | 32)
            struct.pack_into("=II", request, 560, 1, 16)
            fcntl.ioctl(fd, 0xC250B407, request)
            event_fd = struct.unpack_from("=i", request, 588)[0]
            os.set_blocking(event_fd, False)
            return event_fd
        finally:
            os.close(fd)
    raise FileNotFoundError("Xperia 5 TLMM GPIO chip was not found")


class UnusableSensorStatus(RuntimeError):
    pass


def sensor_status(fd, session, shm_id, mem, command, argument=0):
    # The stock frame and release handlers copy only one status word out of TEE.
    invoke_sensor(fd, session, shm_id, mem, command, argument)
    if any(mem[offset + 4:offset + REPLY_SIZE] != b"\xa5" * (REPLY_SIZE - 4)
           for offset in (REPLY_A, REPLY_B)):
        raise UnusableSensorStatus(f"ET580 command {command} exceeded the status word")
    replies = {struct.unpack_from("<I", mem, offset)[0] for offset in (REPLY_A, REPLY_B)}
    replies.discard(0xA5A5A5A5)
    if len(replies) != 1:
        raise UnusableSensorStatus(f"ET580 command {command} did not return one unambiguous status")
    return replies.pop()


def wait_for_edge(fd, timeout):
    if not select.select([fd], [], [], timeout)[0]:
        return None
    data = os.read(fd, 48)
    if len(data) != 48:
        raise RuntimeError("Incomplete GPIO event")
    return struct.unpack_from("=QI", data)


def wait_for_release(channel, deadline):
    while time.monotonic() < deadline:
        invoke_sensor(*channel, RBS_OPEN_SPI)
        try:
            state = sensor_status(*channel, RBS_CHECK_FINGER_LOST, 30)
        finally:
            invoke_sensor(*channel, RBS_CLOSE_SPI)
        if state == RBS_FINGER_RELEASED:
            return
        time.sleep(.1)
    raise TimeoutError("Fingerprint sensor did not report release")
