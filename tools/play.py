#!/usr/bin/env python3
"""
frank-dk1 — plays a test script on the board over its USB CDC console and
reports what it measured.

  tools/play.py SCRIPT [LOG]        (frank-sdk's venv python: tools/play.sh)

A script line is "MS COMMAND": MS from the start, or "+MS" after the line
before. Commands:
  waitfor SECONDS REGEX   send "where" every second until its WHERE line
                          matches (or give up: the script stops)
  audio SECONDS [LABEL]   record the HDMI capture's sound: its RMS
  snap NAME               an HDMI frame to build/play/<script>/NAME.png
  echo TEXT               a line in the log
  reset                   the board restarted (~RST~), the port opened again
  quit                    the end
anything else is sent as "~C COMMAND~" (src/port/kfx_harness.c: key, mouse,
click, perf, where; snd, game, ...). Lines from "#" on are comments. The
board's output is printed and logged; at the end, every PERF line and every
audio measure in a summary.

Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
SPDX-License-Identifier: GPL-2.0-or-later
"""
import os
import re
import sys
import time

import serial
import serial.tools.list_ports

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SDK_MCP = os.path.join(os.path.dirname(ROOT), "frank-sdk", "mcp")
sys.path.insert(0, SDK_MCP)
try:
    from frank_mcp import bench  # grab_frame, grab_audio
except ImportError:
    bench = None

SERIAL = os.environ.get("DK_SERIAL", "FD08C8E69C8F5C2D")  # the bench's PGA


def open_port():
    for _ in range(30):
        for p in serial.tools.list_ports.comports():
            if p.serial_number == SERIAL:
                return serial.Serial(p.device, 115200, timeout=0.05)
        time.sleep(1)
    sys.exit("no console with serial %s" % SERIAL)


class Board:
    def __init__(self, log):
        self.port = open_port()
        self.log = log
        self.buf = ""
        self.lines = []

    def pump(self, seconds):
        end = time.time() + seconds
        while True:
            try:
                data = self.port.read(4096)
            except (serial.SerialException, OSError):
                # the board went away (rebooted): its boot lines say why
                note = "\n[play.py: the console went away; reopening]\n"
                sys.stdout.write(note)
                self.log.write(note)
                self.lines.append("REBOOTED")
                try:
                    self.port.close()
                except Exception:
                    pass
                time.sleep(2)
                self.port = open_port()
                continue
            if data:
                text = data.decode("utf-8", "replace")
                sys.stdout.write(text)
                sys.stdout.flush()
                self.log.write(text)
                self.buf += text
                while "\n" in self.buf:
                    line, self.buf = self.buf.split("\n", 1)
                    self.lines.append(line.strip())
            if time.time() >= end:
                return

    def send(self, cmd):
        self.port.write(("~C %s~" % cmd).encode())
        self.port.flush()


def main():
    script = sys.argv[1]
    name = os.path.splitext(os.path.basename(script))[0]
    outdir = os.path.join(ROOT, "build", "play", name)
    os.makedirs(outdir, exist_ok=True)
    log = open(sys.argv[2] if len(sys.argv) > 2 else os.path.join(outdir, "log.txt"), "w")
    board = Board(log)
    results = []
    t0 = time.time()
    at = 0.0
    for raw in open(script):
        line = raw.split("#", 1)[0].strip()
        if not line:
            continue
        ms, _, cmd = line.partition(" ")
        at = at + int(ms[1:]) / 1000.0 if ms.startswith("+") else int(ms) / 1000.0
        board.pump(max(0.0, t0 + at - time.time()))
        cmd = cmd.strip()
        word = cmd.split(" ", 1)[0]
        if word == "quit":
            break
        elif word == "reset":
            board.port.write(b"~RST~")
            board.port.flush()
            board.port.close()
            time.sleep(4)
            board.port = open_port()
            at = time.time() - t0
        elif word == "echo":
            log.write("\n# %s\n" % cmd[5:])
            print("\n# %s" % cmd[5:])
        elif word == "waitfor":
            _, secs, rx = cmd.split(" ", 2)
            deadline = time.time() + float(secs)
            seen = len(board.lines)
            ok = False
            while time.time() < deadline and not ok:
                board.send("where")
                board.pump(1.0)
                ok = any(l.startswith("WHERE") and re.search(rx, l) for l in board.lines[seen:])
            if not ok:
                print("\nwaitfor %s: not reached in %s s" % (rx, secs))
                results.append("FAILED waitfor %s" % rx)
                break
            at = time.time() - t0
        elif word == "audio":
            parts = cmd.split(" ", 2)
            secs = float(parts[1]) if len(parts) > 1 else 3.0
            label = parts[2] if len(parts) > 2 else ""
            if bench:
                a = bench.grab_audio(secs)
                results.append("audio %-20s rms %5s %s" % (label, a["rms"], "silent" if a.get("silent") else ""))
                print("\naudio %s: %s" % (label, a))
            at = time.time() - t0
        elif word == "snap":
            path = os.path.join(outdir, cmd.split(" ", 1)[1] + ".png")
            if bench:
                bench.grab_frame(path)
                results.append("snap %s" % path)
            at = time.time() - t0
        else:
            board.send(cmd)
    board.pump(1.0)
    perf = [l for l in board.lines if l.startswith("PERF fps")]
    print("\n==== %s" % name)
    log.write("\n==== summary\n")
    for r in perf + results:
        print(r)
        log.write(r + "\n")


if __name__ == "__main__":
    main()
