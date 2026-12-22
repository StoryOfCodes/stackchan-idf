# SPDX-License-Identifier: BSL-1.0
"""Record Tom's serial log without resetting him.

Every read is written to disk at once, so the log survives Ctrl+C or a killed
process. Keeps waiting when the USB port disappears (deep sleep, reboot).

Usage: python scripts/tom_log.py talk.log [--port COM10] [--seconds 300]
Without --seconds it records until stopped.
"""
import argparse
import time

import serial


def open_port(name):
    s = serial.Serial()
    s.port, s.baudrate, s.timeout = name, 115200, 0.3
    s.dtr = s.rts = False  # do not reset the board
    s.open()
    return s


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("file")
    ap.add_argument("--port", default="COM10")
    ap.add_argument("--seconds", type=float, default=float("inf"))
    args = ap.parse_args()

    end = time.monotonic() + args.seconds
    port = None
    with open(args.file, "wb", buffering=0) as f:
        try:
            while time.monotonic() < end:
                try:
                    if port is None:
                        port = open_port(args.port)
                        f.write(time.strftime("\n--- port open %H:%M:%S ---\n").encode())
                    data = port.read(4096)
                    if data:
                        f.write(data)
                except serial.SerialException:
                    if port is not None:
                        port.close()
                        port = None
                        f.write(time.strftime("\n--- port gone %H:%M:%S ---\n").encode())
                    time.sleep(0.3)
        except KeyboardInterrupt:
            pass
        finally:
            if port is not None:
                port.close()
    print(f"saved {args.file}")


if __name__ == "__main__":
    main()
