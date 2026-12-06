#!/usr/bin/env python3
"""
frank-dk1 — converts the game's sound banks for the board.

KeeperFX's sound.dat is 43 MB of WAV files (22-48 kHz, 8 or 16 bits, mono or
stereo), the speech banks 5-15 MB each: more than the board's flash can hold.
This writes beside each bank a .fdk file the board plays from its flash:
mono, 11025 Hz, 4-bit IMA ADPCM (sound.dat -> sound.fdk, about 7 MB;
speech_eng.dat -> speech_eng.fdk, about 1.4 MB). Run it once on the card
(or on the game folder before copying it):

    tools/convert_sound.py /Volumes/FRANK/keeper

It converts sound/sound.dat, sound/speech.dat and every sound/speech_*.dat
it finds; -f converts again ones already done; NAMES limits it to some
banks ("sound", "speech_eng").

The .fdk file (src/port/kfx_sndconv.c reads it): "FDKS", the number of
samples (16 bits), two zero bytes, then for each sample its offset from the
file's start, its frames (32 bits each), its sfx id, a valid flag and the
rate (16 bits), then the samples: two frames to a byte, low nibble first,
each from a fresh ADPCM state (predictor 0, step index 0).

Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
SPDX-License-Identifier: GPL-2.0-or-later
"""
import os
import struct
import sys
import time

RATE = 11025

STEPS = [
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97,
    107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796,
    876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871,
    5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385,
    24623, 27086, 29794, 32767,
]
INDEX = [-1, -1, -1, -1, 2, 4, 6, 8, -1, -1, -1, -1, 2, 4, 6, 8]


def adpcm_encode(samples):
    """IMA ADPCM of 16-bit samples: bytes, two to a byte, low nibble first."""
    pred, index = 0, 0
    out = bytearray((len(samples) + 1) // 2)
    for i, x in enumerate(samples):
        step = STEPS[index]
        diff = x - pred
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
        pred = pred - delta if code & 8 else pred + delta
        pred = max(-32768, min(32767, pred))
        index = max(0, min(88, index + INDEX[code]))
        if i & 1:
            out[i >> 1] |= code << 4
        else:
            out[i >> 1] = code
    return bytes(out)


def wave_pcm(w):
    """(rate, mono 16-bit samples) of a RIFF WAVE, or None (ADPCM, odd ones)."""
    if len(w) < 12 or w[:4] != b"RIFF" or w[8:12] != b"WAVE":
        return None
    at, fmt = 12, None
    while at + 8 <= len(w):
        cid, ln = w[at:at + 4], struct.unpack_from("<I", w, at + 4)[0]
        body = w[at + 8:at + 8 + ln]
        if cid == b"fmt " and ln >= 16:
            fmt = struct.unpack_from("<HHIIHH", body)
        elif cid == b"data" and fmt:
            tag, ch, rate, _, _, bits = fmt
            if tag != 1 or ch not in (1, 2) or bits not in (8, 16) or rate < 4000:
                return None
            if bits == 8:
                v = [(b - 128) << 8 for b in body]
            else:
                v = list(struct.unpack("<%dh" % (len(body) // 2), body[:len(body) // 2 * 2]))
            if ch == 2:
                v = [(v[i] + v[i + 1]) // 2 for i in range(0, len(v) - 1, 2)]
            return rate, v
        at += 8 + ln + (ln & 1)
    return None


def resample(rate, v):
    """Down (or up) to RATE: each output frame the mean of the input it covers."""
    n_out = len(v) * RATE // rate
    out = []
    acc = nacc = phase = 0
    for x in v:
        acc += x
        nacc += 1
        phase += RATE
        while phase >= rate and len(out) < n_out:
            phase -= rate
            out.append(int(acc / nacc) if nacc else 0)
            acc = nacc = 0
    out += [0] * (n_out - len(out))
    return out


def bank_samples(data):
    """The bank's samples: (sfx id, WAV bytes or None)."""
    head = struct.unpack_from("<I", data, len(data) - 4)[0]
    d = head + 18 + 2 * 16  # 14-byte signature, version, the third of 9 directories
    first_sample, first_data, total, _ = struct.unpack_from("<IIII", data, d)
    for i in range(total // 32):
        e = first_sample + 32 * i
        off, _rate, size = struct.unpack_from("<III", data, e + 18)
        sfx = data[e + 30]
        p = first_data + off
        yield sfx, data[p:p + size] if p < len(data) else None


def convert(src, dst):
    t0 = time.time()
    data = open(src, "rb").read()
    entries, blobs = [], []
    for sfx, w in bank_samples(data):
        pcm = wave_pcm(w) if w else None
        if pcm:
            v = resample(*pcm)
            blobs.append(adpcm_encode(v))
            entries.append((len(v), sfx, 1 if v else 0))
        else:
            blobs.append(b"")
            entries.append((0, sfx, 0))
    out = bytearray(b"FDKS" + struct.pack("<HH", len(entries), 0))
    off = 8 + 12 * len(entries)
    for (frames, sfx, valid), blob in zip(entries, blobs):
        out += struct.pack("<IIBBH", off if valid else 0, frames if valid else 0, sfx, valid, RATE)
        off += len(blob)
    for blob in blobs:
        out += blob
    with open(dst + ".tmp", "wb") as f:
        f.write(out)
    os.replace(dst + ".tmp", dst)
    ok = sum(1 for e in entries if e[2])
    print("%s -> %s: %d of %d samples, %d KB (%.0f s)" % (src, dst, ok, len(entries), len(out) >> 10,
                                                       time.time() - t0))


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("-")]
    force = "-f" in sys.argv
    if not args:
        sys.exit(__doc__)
    root, names = args[0], args[1:]
    sound = os.path.join(root, "sound")
    if not os.path.isdir(sound):
        sys.exit("no sound folder in %s" % root)
    banks = sorted(f for f in os.listdir(sound) if f.lower().endswith(".dat") and
                   (f.lower() == "sound.dat" or f.lower().startswith("speech")))
    for f in banks:
        base = f[:-4]
        if names and base.lower() not in [n.lower() for n in names]:
            continue
        src = os.path.join(sound, f)
        dst = os.path.join(sound, base + ".fdk")
        if not force and os.path.exists(dst) and os.path.getmtime(dst) >= os.path.getmtime(src):
            print("%s: done already (-f converts it again)" % dst)
            continue
        convert(src, dst)


if __name__ == "__main__":
    main()
