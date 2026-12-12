#!/usr/bin/env python3
"""Supervise Xperia's Sony AP services in the radio service's mount sandbox."""

from contextlib import ExitStack
import os
from pathlib import Path
import signal
import socket
import subprocess
import sys
import time


def stop(process):
    if process.poll() is None:
        process.terminate()
        try:
            process.wait(timeout=2)
        except subprocess.TimeoutExpired:
            process.kill()
            process.wait()


def main():
    root, loop = map(Path, sys.argv[1:])
    stopping = False

    def request_stop(_signum, _frame):
        nonlocal stopping
        stopping = True

    signal.signal(signal.SIGTERM, request_stop)
    env = {"LD_LIBRARY_PATH": str(root / "lib"), "PATH": "/usr/bin"}
    with ExitStack() as stack:
        listener = stack.enter_context(socket.socket(socket.AF_UNIX, socket.SOCK_STREAM))
        socket_path = "/dev/socket/tad"
        listener.bind(socket_path)
        os.chown(socket_path, -1, 2993)
        os.chmod(socket_path, 0o660)

        def launch(name, *args, extra_env=None, pass_fds=()):
            process = subprocess.Popen(
                [root / "linker64", root / "bin" / name, *args],
                env={**env, **(extra_env or {})},
                pass_fds=pass_fds,
                stdout=subprocess.DEVNULL,
                stderr=subprocess.DEVNULL,
            )
            stack.callback(stop, process)
            return process

        tad = launch("tad", loop, "0,16",
                     extra_env={"ANDROID_SOCKET_tad": str(listener.fileno())},
                     pass_fds=(listener.fileno(),))
        deadline = time.monotonic() + 5
        while not stopping:
            try:
                with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as client:
                    client.settimeout(0.25)
                    client.connect(socket_path)
                break
            except ConnectionRefusedError:
                if tad.poll() is not None or time.monotonic() >= deadline:
                    raise
                time.sleep(0.1)
        if stopping:
            return

        names = ("sct_service", "ta_qmi_service", "mlog_qmi_service")
        services = [("tad", tad), *((name, launch(name)) for name in names)]
        while not stopping:
            for name, process in services:
                if process.poll() is not None:
                    raise RuntimeError(f"{name} exited with status {process.returncode}")
            time.sleep(0.25)


if __name__ == "__main__":
    main()
