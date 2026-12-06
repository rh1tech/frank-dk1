#!/usr/bin/env python3
"""
frank-dk1 — files onto the board's card over its USB console, the card
staying in the board (src/port/kfx_put.c receives them).

  tools/put.py FILE... DEST          (frank-sdk's venv python, or pyserial)

DEST is a folder of the game's (music) and each FILE goes into it under its
own name; with one FILE, DEST may be the file's path (music/keeper02.fdm).
The board must be running the game (any screen): its console takes the
command between frames. DK_SERIAL picks the board (the bench's PGA by
default).

Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
SPDX-License-Identifier: GPL-2.0-or-later
"""
import os
import sys
import time

import serial
import serial.tools.list_ports

SERIAL = os.environ.get("DK_SERIAL", "FD08C8E69C8F5C2D")
BLOCK = 4096


def open_port():
    for _ in range(30):
        for p in serial.tools.list_ports.comports():
            if p.serial_number == SERIAL:
                return serial.Serial(p.device, 115200, timeout=0.1)
        time.sleep(1)
    sys.exit("no console with serial %s" % SERIAL)


class Lines:
    def __init__(self, port):
        self.port = port
        self.buf = b""

    def wait(self, prefix, seconds):
        """The first line from the board starting with "PUT ": it, or None."""
        end = time.time() + seconds
        while time.time() < end:
            while b"\n" in self.buf:
                line, self.buf = self.buf.split(b"\n", 1)
                line = line.decode("utf-8", "replace").strip()
                if line.startswith(prefix):
                    return line
            self.buf += self.port.read(self.port.in_waiting or 1)  # no wait for a full 4 KB
        return None


def fnv(data):
    h = 2166136261
    for b in data:
        h = ((h ^ b) * 16777619) & 0xFFFFFFFF
    return h


def put(port, lines, src, dest):
    data = open(src, "rb").read()
    port.reset_input_buffer()
    lines.buf = b""
    port.write(("~C put %s %d~" % (dest, len(data))).encode())
    port.flush()
    r = lines.wait("PUT ", 15)
    if r != "PUT READY":
        sys.exit("%s: the board said %r" % (dest, r))
    t0 = time.time()
    for at in range(0, len(data), BLOCK):
        port.write(data[at:at + BLOCK])
        r = lines.wait("PUT ", 15)
        if not r or not r.startswith("PUT ACK"):
            sys.exit("%s: the board said %r at %d" % (dest, r, at))
        done = at + len(data[at:at + BLOCK])
        if done % (BLOCK * 64) == 0 or done == len(data):
            s = time.time() - t0
            sys.stdout.write("\r%s: %d of %d KB, %.0f KB/s " % (dest, done >> 10, len(data) >> 10,
                                                               done / 1024 / max(s, 0.01)))
            sys.stdout.flush()
    r = lines.wait("PUT ", 30)
    if r and r.startswith("PUT TIME"):
        print("\n" + r[4:], end="")
        r = lines.wait("PUT ", 30)
    want = "PUT DONE %d %08x" % (len(data), fnv(data))
    print()
    if r != want:
        sys.exit("%s: the board said %r, not %r" % (dest, r, want))


def main():
    args = sys.argv[1:]
    if len(args) < 2:
        sys.exit(__doc__)
    files, dest = args[:-1], args[-1].strip("/")
    port = open_port()
    lines = Lines(port)
    for f in files:
        target = dest if len(files) == 1 and os.path.splitext(dest)[1] else dest + "/" + os.path.basename(f)
        put(port, lines, f, target)


if __name__ == "__main__":
    main()
