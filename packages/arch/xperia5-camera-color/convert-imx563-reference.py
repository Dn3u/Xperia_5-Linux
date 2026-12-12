#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Convert the Xperia 5 main camera's Android forward matrices to a libcamera profile."""

import argparse
from pathlib import Path
import re

# White-point adaptation and linear sRGB conversion from CSS Color 4.
D50_TO_D65 = (
    (0.955473421488075, -0.023098454948765, 0.063259243200571),
    (-0.028369709333864, 1.009995398081304, 0.021041441191917),
    (0.012314014864482, -0.020507649298899, 1.330365926242124),
)
XYZ_TO_RGB = (
    (12831 / 3959, -329 / 214, -1974 / 3959),
    (-851781 / 878810, 1648619 / 878810, 36519 / 878810),
    (705 / 12673, -2585 / 12673, 705 / 667),
)
ILLUMINANTS = {"D65": 6504, "21": 6504, "17": 2856}
WHITE_POINTS = {2856: (1.09850, 1.0, 0.35585), 6504: (0.95047, 1.0, 1.08883)}


def matrix_from_camera2(camera, tag):
    values = metadata_values(camera, tag)
    ratios = re.findall(r"\((-?\d+)\s*/\s*(\d+)\)", values)
    if len(ratios) != 9 or any(int(denominator) == 0 for _, denominator in ratios):
        raise ValueError(f"invalid Camera2 matrix {tag}")
    flat = tuple(int(n) / int(d) for n, d in ratios)
    return (flat[:3], flat[3:6], flat[6:])



def multiply(left, right):
    return tuple(
        tuple(sum(x * y for x, y in zip(row, column)) for column in zip(*right))
        for row in left
    )


def metadata_values(camera, tag):
    match = re.search(
        rf"(?m)^ +{re.escape(tag)} \([^\n]+\):[^\n]+\n"
        r"((?: +\[[^\n]*\]\n)+)",
        camera,
    )
    if match is None:
        raise ValueError(f"missing Camera2 tag {tag}")
    return match[1]


def parse_main_matrices(dump):
    physical_main = re.search(
        r"(?ms)^== Camera HAL device device@[^/\n]+/internal/2 "
        r"\([^\n]+\) static information: ==\n(.*?)(?=^== |\Z)",
        dump,
    )
    if physical_main is None:
        raise ValueError("Xperia 5 physical main camera (ID 2) not found")
    camera = physical_main[1]
    focal_length = metadata_values(camera, "android.lens.info.availableFocalLengths")
    focal_length = re.fullmatch(r"\s*\[\s*([0-9.]+)\s*\]\s*", focal_length)
    if "Facing: Back" not in camera or not focal_length or abs(float(focal_length[1]) - 4.26) > 0.01:
        raise ValueError("camera ID 2 does not match the Xperia 5 main module")

    matrices = {}
    for index in (1, 2):
        suffix = str(index)
        illuminant = metadata_values(camera, "android.sensor.referenceIlluminant" + suffix)
        illuminant = illuminant.strip().strip("[]").strip()
        if illuminant not in ILLUMINANTS:
            raise ValueError(f"unsupported reference illuminant {illuminant!r}")
        forward = matrix_from_camera2(camera, "android.sensor.forwardMatrix" + suffix)
        calibration = matrix_from_camera2(camera, "android.sensor.calibrationTransform" + suffix)
        colour = matrix_from_camera2(camera, "android.sensor.colorTransform" + suffix)
        temperature = ILLUMINANTS[illuminant]
        # Camera2's calibration transform maps the reference module to this module.
        white = WHITE_POINTS[temperature]
        response = tuple(sum(value * component for value, component in zip(row, white))
                         for row in multiply(calibration, colour))
        if min(response) <= 0:
            raise ValueError(f"invalid response to reference white at {temperature} K")
        gains = response[1] / response[0], response[1] / response[2]
        # The input is white-balanced sensor RGB and the forward matrix targets XYZ D50.
        matrix = multiply(multiply(XYZ_TO_RGB, D50_TO_D65), forward)
        if any(abs(sum(row) - 1.0) > 0.01 for row in matrix):
            raise ValueError(f"forwardMatrix{suffix} does not map neutral to the expected white")
        # Account for the small white-point rounding in the Android metadata.
        matrices[temperature] = (gains, tuple(
            tuple(coefficient / sum(row) for coefficient in row) for row in matrix
        ))
    if set(matrices) != {2856, 6504}:
        raise ValueError("expected Standard A and D65 calibration endpoints")
    return matrices


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("dump", type=Path, help="dumpsys media.camera output from the Xperia 5")
    parser.add_argument("--awb-only", action="store_true", help="omit the colour correction matrix")
    parser.add_argument("--fast-scene-exposure", action="store_true",
                        help="enable faster exposure recovery after large brightness changes")
    args = parser.parse_args()
    try:
        matrices = parse_main_matrices(args.dump.read_text(encoding="utf-8"))
    except (OSError, ValueError) as error:
        parser.exit(1, f"{error}\n")

    print("%YAML 1.1\n---\nversion: 1\nalgorithms:")
    print("  - BlackLevel:\n  - Awb:\n      referenceIlluminants:")
    for temperature, (gains, _) in sorted(matrices.items()):
        print(f"        - ct: {temperature}\n          redGain: {gains[0]:.8f}\n          blueGain: {gains[1]:.8f}")
    if not args.awb_only:
        print("  - Ccm:\n      ccms:")
        for temperature, (_, matrix) in sorted(matrices.items()):
            fields = ",\n                 ".join(", ".join(f"{value:.8f}" for value in row)
                                                  for row in matrix)
            print(f"        - ct: {temperature}\n          ccm: [ {fields} ]")
    print("  - Adjust:\n  - Agc:")
    if args.fast_scene_exposure:
        print("      fastSceneRecovery: true")
    print("...")


if __name__ == "__main__":
    main()
