#!/usr/bin/env python3
"""
frank-dk1 — the game's music from its CD image, converted for the board.

Dungeon Keeper's music is CD audio: tracks 2-7 of the disc (27 minutes).
This reads them from your CD image (Nero .nrg, or a .cue with its .bin) and
writes the board's music files into the game folder's music/:
keeper02.fdm .. keeper07.fdm, 22050 Hz stereo 4-bit IMA ADPCM (about 5 MB a
track), streamed from the card while the game plays (src/port/kfx_sound.c).

    tools/extract_music.py IMAGE.nrg|IMAGE.cue /Volumes/FRANK/keeper [--wav]

--wav also writes keeperNN.wav (CD quality) beside them.

The .fdm file: "FDKM", the rate (32 bits), the frames (32 bits), the
channels (16 bits: 2), two zero bytes, then a byte per frame: the left
channel's 4-bit code in the low nibble, the right's in the high, each
channel from a fresh ADPCM state (predictor 0, step index 0).

Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
SPDX-License-Identifier: GPL-2.0-or-later
"""
import array
import os
import struct
import sys
import wave

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from convert_sound import STEPS, INDEX  # noqa: E402

RATE = 22050
CD_SECTOR = 2352


def nrg_tracks(path):
    """[(track number, byte offset, byte length)] of the audio tracks of a Nero image."""
    with open(path, "rb") as f:
        f.seek(0, 2)
        size = f.tell()
        f.seek(size - 12)
        tail = f.read(12)
        if tail[:4] == b"NER5":
            off = struct.unpack(">Q", tail[4:])[0]
        else:
            f.seek(size - 8)
            tail = f.read(8)
            if tail[:4] != b"NERO":
                sys.exit("%s: not a Nero image" % path)
            off = struct.unpack(">I", tail[4:])[0]
        f.seek(off)
        tracks = []
        while True:
            h = f.read(8)
            if len(h) < 8:
                break
            cid, ln = h[:4], struct.unpack(">I", h[4:])[0]
            body = f.read(ln)
            if cid == b"DAOX":
                first, last = body[20], body[21]
                for i in range(last - first + 1):
                    e = body[22 + 42 * i:22 + 42 * (i + 1)]
                    sector = struct.unpack(">H", e[12:14])[0]
                    _, start, end = struct.unpack(">QQQ", e[18:42])
                    if sector == CD_SECTOR and e[14] == 7:  # audio
                        tracks.append((first + i, start, end - start))
            elif cid == b"DAOI":
                first, last = body[20], body[21]
                for i in range(last - first + 1):
                    e = body[22 + 30 * i:22 + 30 * (i + 1)]
                    sector = struct.unpack(">H", e[12:14])[0]
                    _, start, end = struct.unpack(">III", e[18:30])
                    if sector == CD_SECTOR and e[14] == 7:
                        tracks.append((first + i, start, end - start))
            if cid == b"END!":
                break
    return tracks


def cue_tracks(path):
    """(the .bin's path, [(track number, byte offset, byte length)]) of the
    audio tracks of a .cue of one raw .bin (2352-byte sectors)."""
    binpath, cur, starts = None, None, []
    for line in open(path, errors="replace"):
        w = line.split()
        if not w:
            continue
        key = w[0].upper()
        if key == "FILE":
            name = line.split('"')[1] if '"' in line else w[1]
            if binpath:
                sys.exit("%s: more than one FILE (a .cue of one .bin only)" % path)
            binpath = os.path.join(os.path.dirname(path), name)
        elif key == "TRACK":
            cur = (int(w[1]), w[2].upper())
        elif key == "INDEX" and w[1] == "01" and cur:
            m, sec, f = (int(x) for x in w[2].split(":"))
            starts.append((cur[0], cur[1], ((m * 60 + sec) * 75 + f) * CD_SECTOR))
            cur = None
    if not binpath:
        sys.exit("%s: no FILE" % path)
    size = os.path.getsize(binpath)
    tracks = []
    for i, (num, kind, start) in enumerate(starts):
        end = starts[i + 1][2] if i + 1 < len(starts) else size
        if kind == "AUDIO":
            tracks.append((num, start, end - start))
    return binpath, tracks


def pcm_samples(raw):
    """16-bit stereo samples of raw CD audio. The byte order (images differ)
    is the one that makes the music smooth: sample to sample, a channel
    changes far less than its level; byte-swapped it is noise. Measured in
    the middle of the track (its start may be silence)."""
    le = array.array("h", raw[:len(raw) // 4 * 4])
    mid = len(le) // 2 // 2 * 2
    probe = le[mid:mid + 400000]
    be = array.array("h", probe)
    be.byteswap()

    def roughness(a):
        level = sum(abs(a[i]) for i in range(0, len(a), 5)) + 1
        change = sum(abs(a[i] - a[i - 2]) for i in range(2, len(a), 5))
        return change / level
    if roughness(be) < roughness(probe):
        le.byteswap()
    return le


def encode_stereo(samples):
    """22050 Hz stereo IMA ADPCM, a byte a frame, from 44100 Hz stereo samples."""
    n = len(samples) // 4  # output frames: two input frames each
    out = bytearray(n)
    pred = [0, 0]
    index = [0, 0]
    for i in range(n):
        byte = 0
        for ch in (0, 1):
            x = (samples[4 * i + ch] + samples[4 * i + 2 + ch]) >> 1
            step = STEPS[index[ch]]
            diff = x - pred[ch]
            code = 0
            if diff < 0:
                code = 8
                diff = -diff
            delta = step >> 3
            if diff >= step:
                code |= 4
                diff -= step
                delta += step
            step >>= 1
            if diff >= step:
                code |= 2
                diff -= step
                delta += step
            step >>= 1
            if diff >= step:
                code |= 1
                delta += step
            p = pred[ch] - delta if code & 8 else pred[ch] + delta
            pred[ch] = -32768 if p < -32768 else 32767 if p > 32767 else p
            k = index[ch] + INDEX[code]
            index[ch] = 0 if k < 0 else 88 if k > 88 else k
            byte |= code << (4 * ch)
        out[i] = byte
    return n, bytes(out)


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    if len(args) != 2:
        sys.exit(__doc__)
    image, root = args
    wav = "--wav" in sys.argv
    music = os.path.join(root, "music")
    os.makedirs(music, exist_ok=True)
    if image.lower().endswith(".cue"):
        image, tracks = cue_tracks(image)
    else:
        tracks = nrg_tracks(image)
    if not tracks:
        sys.exit("%s: no audio tracks" % image)
    with open(image, "rb") as f:
        for num, start, length in tracks:
            f.seek(start)
            raw = f.read(length)
            samples = pcm_samples(raw)
            base = os.path.join(music, "keeper%02d" % num)
            if wav:
                with wave.open(base + ".wav", "wb") as w:
                    w.setnchannels(2)
                    w.setsampwidth(2)
                    w.setframerate(44100)
                    w.writeframes(samples.tobytes())
            frames, data = encode_stereo(samples)
            with open(base + ".fdm.tmp", "wb") as o:
                o.write(b"FDKM" + struct.pack("<IIHH", RATE, frames, 2, 0) + data)
            os.replace(base + ".fdm.tmp", base + ".fdm")
            print("track %d: %.0f s -> %s.fdm (%d KB)" % (num, len(samples) / 2 / 44100, base, (len(data) + 16) >> 10))


if __name__ == "__main__":
    main()
