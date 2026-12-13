#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Prepare an Arch package from the matching, locally extracted firmware."""
import argparse
import hashlib
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
RADIO = REPO / "device/radio/usr/lib/xperia5-radio"
VOICE = HERE.parent / "xperia5-voice/xperia5-voice-calibration"


def checksum(path):
    with path.open("rb") as source:
        return hashlib.file_digest(source, "sha256").hexdigest()


def copy_file(source, destination, expected=None, mode=0o644):
    if not source.is_file() or not source.stat().st_size:
        raise ValueError(f"Missing or empty input: {source}")
    if expected and checksum(source) != expected:
        raise ValueError(f"Firmware does not match the tested build: {source}")
    destination.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(source, destination)
    destination.chmod(mode)


def stage(extract, wifi_image, android_runtime, target):
    modem = extract / "modem/image"
    bluetooth = extract / "bluetooth/image"
    vendor = extract / "vendor-b"
    kernel = target / "kernel"
    for record in (HERE / "stock-firmware.map").read_text().splitlines():
        family, digest, name, dest = record.split()
        if family == "bluetooth":
            source = bluetooth
        elif family in {"gpu", "zap", "ipa", "egista"}:
            source = vendor / "firmware"
        else:
            source = modem
        copy_file(source / name, kernel / dest, digest)

    for suffix in ("b00", "b01", "b02", "b03", "b04", "b05", "b06", "b08", "b10", "mdt"):
        name = f"cdsp.{suffix}"
        copy_file(modem / name, kernel / "sony/sov41" / name)

    wifi = target / "radio"
    for record in (RADIO / "payload/SHA256SUMS").read_text().splitlines():
        digest, name = record.split()
        if re.fullmatch(r"fw/(modem\.(mdt|b[0-9]{2})|wlanmdsp\.mbn)", name):
            basename = Path(name).name
            copy_file(modem / basename, wifi / basename, digest)
        elif name.endswith("/firmware-5.bin"):
            copy_file(wifi_image, wifi / "firmware-5.bin", digest)
        elif name.endswith("/board.bin"):
            copy_file(vendor / "etc/wifi/bdwlan.bin", wifi / "bdwlan.bin", digest)

    if android_runtime:
        subprocess.run(
            [REPO / "tools/stage-sony-radio-runtime.sh", android_runtime, target / "android-runtime"],
            check=True,
        )
        for name in ("tad", "sct_service", "ta_qmi_service", "mlog_qmi_service"):
            copy_file(vendor / "bin" / name, target / "sony/bin" / name, mode=0o755)
        libraries = {"libmiscta", "libqmi_common_so", "libqmi_csi", "libqmi_encdec", "libta"}
        for library in (target / "android-runtime/lib").glob("*.so"):
            if library.stem != "ld-android" and (vendor / "lib64" / library.name).is_file():
                libraries.add(library.stem)
        for library in sorted(libraries):
            name = f"{library}.so"
            copy_file(vendor / "lib64" / name, target / "sony/lib" / name)

    calibration = kernel / "qcom/sm8150/sony/bahamut"
    calibration.mkdir(parents=True, exist_ok=True)
    for name, args in (
        ("rx-topology.bin", ["--speaker-rx-topology"]),
        ("static.bin", ["--speaker-table", "static"]),
        ("dynamic.bin", ["--speaker-table", "dynamic"]),
        ("static.col", ["--speaker-table", "static", "--columns"]),
        ("dynamic.col", ["--speaker-table", "dynamic", "--columns"]),
    ):
        data = subprocess.check_output(["python3", VOICE, vendor / "etc", *args])
        if not data:
            raise ValueError(f"Empty speakerphone calibration: {name}")
        (calibration / name).write_bytes(data)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("extract", type=Path, help="directory with modem/image, bluetooth/image, vendor-b")
    parser.add_argument("wifi_image", type=Path, help="uncompressed WCN3990 hw1.0 firmware-5.bin")
    parser.add_argument("output", type=Path, help="empty output directory outside the repository")
    parser.add_argument("--android-runtime", type=Path, help="locally extracted optional Android runtime")
    args = parser.parse_args()
    output = args.output.resolve(strict=True)
    if output.is_relative_to(REPO) or not output.is_dir() or any(output.iterdir()):
        parser.error("output must be an empty directory outside the repository")

    with tempfile.TemporaryDirectory(prefix=".firmware-", dir=output) as work:
        work = Path(work)
        target = work / "usr/lib/xperia5-firmware"
        stage(args.extract, args.wifi_image, args.android_runtime, target)
        manifest = target / "SHA256SUMS"
        manifest.write_text("".join(
            f"{checksum(file)}  {file.relative_to(target)}\n"
            for file in sorted(target.rglob("*")) if file.is_file()
        ))
        archive = work / "firmware.tar.zst"
        subprocess.run(
            ["tar", "--sort=name", "--owner=0", "--group=0", "--numeric-owner",
             "--mtime=@0", "-C", work, "--zstd", "-cf", archive, "usr"],
            check=True,
        )
        recipe = (HERE / "PKGBUILD").read_text().replace("@FIRMWARE_SHA256@", checksum(archive))
        (output / "PKGBUILD").write_text(recipe)
        archive.rename(output / archive.name)


if __name__ == "__main__":
    main()
