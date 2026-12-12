#!/usr/bin/env python3
"""Wrap the Xperia 5 WCN3990 calibration data in the ath10k board API 2 format."""

import argparse
import struct
from pathlib import Path


def entry(kind: int, data: bytes) -> bytes:
    return struct.pack("<II", kind, len(data)) + data + bytes(-len(data) % 4)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("destination", type=Path)
    args = parser.parse_args()

    magic = b"QCA-ATH10K-BOARD\0"
    calibration = args.source.read_bytes()
    if not calibration or calibration.startswith(magic):
        parser.error("expected raw Sony board calibration data")
    # See ath10k/hw.h for the BOARD, BOARD_NAME and BOARD_DATA entry IDs.
    name = b"bus=snoc,qmi-board-id=ff,qmi-chip-id=30224"
    board = entry(0, name) + entry(1, calibration)
    args.destination.write_bytes(magic + bytes(-len(magic) % 4) + entry(0, board))


if __name__ == "__main__":
    main()
