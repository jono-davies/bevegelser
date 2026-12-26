#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
"""Makes Stede's rooms from the Sonic Palimpsest Impulse Response Library.

    python3 tools/build-rooms.py "<the unzipped library's folder>"

The library is at https://research.kent.ac.uk/sonic-palimpsest/impulse-responses/
and is licensed CC BY 4.0. It is not kept in this repository; what this makes
from it is, in res/rooms/, with src/StedePlaces.inc listing them.

For each response: it is cut to start 1 ms before the first arrival (the
first sample within 26 dB of the loudest) and to end with the last 10 ms in
which anything is within 70 dB of the loudest; its last twentieth is faded;
and it is scaled so that its loudest sample is just under full. The module
brings them all to the same energy when it reads them. Only the standard
library is used.
"""
import math
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
OUT = os.path.join(ROOT, "res", "rooms")
TABLE = os.path.join(ROOT, "src", "StedePlaces.inc")

# The sites, in the module's order: (folder begins, the site's number).
# The spots: (what the file's name contains, the spot in words, the file made).
PLACES = [
    ("01", 0, [
        ("KM184-Binaural", "cardioid pair", "ropery-cardioid"),
        ("ST450-Binaural", "soundfield, binaural", "ropery-soundfield-binaural"),
        ("ST450-Stereo", "soundfield, stereo", "ropery-soundfield-stereo"),
    ]),
    ("02", 1, [
        ("02-TYS-DPA4061", "omni pair", "yarn-store-omni"),
        ("02-TYS-KM184", "cardioid pair", "yarn-store-cardioid"),
        ("02a-TYS-ST450-BInaural", "first spot, soundfield, binaural", "yarn-store-a-soundfield-binaural"),
        ("02a-TYS-ST450-Stereo", "first spot, soundfield, stereo", "yarn-store-a-soundfield-stereo"),
        ("02b-TYS-ST450-BInaural", "second spot, soundfield, binaural", "yarn-store-b-soundfield-binaural"),
        ("02b-TYS-ST450-Stereo", "second spot, soundfield, stereo", "yarn-store-b-soundfield-stereo"),
    ]),
    ("03", 2, [
        ("Mezz-DPA4061", "mezzanine, omni pair", "slip-mezzanine-omni"),
        ("Mezz-KM184-Centre-", "mezzanine, cardioid pair, centre", "slip-mezzanine-cardioid-centre"),
        ("Mezz-KM184-CentreInwards", "mezzanine, cardioid pair, centre inwards", "slip-mezzanine-cardioid-inwards"),
        ("Mezz-KM184-Distant", "mezzanine, cardioid pair, distant", "slip-mezzanine-cardioid-distant"),
        ("Mezz-KM184-MidSpace", "mezzanine, cardioid pair, mid space", "slip-mezzanine-cardioid-mid"),
        ("Mezz-KM184-NorthSide", "mezzanine, cardioid pair, north side", "slip-mezzanine-cardioid-north"),
        ("Mezz-ST540", "Binaural", "mezzanine, soundfield, binaural", "slip-mezzanine-soundfield-binaural"),
        ("Mezz-ST540", "Stereo", "mezzanine, soundfield, stereo", "slip-mezzanine-soundfield-stereo"),
        ("Ground-DPA4061", "ground floor, omni pair", "slip-ground-omni"),
        ("Ground-ST450", "Binaural", "ground floor, soundfield, binaural", "slip-ground-soundfield-binaural"),
        ("Ground-ST450", "Stereo", "ground floor, soundfield, stereo", "slip-ground-soundfield-stereo"),
    ]),
    ("04", 3, [
        ("RearMess01", "rear mess, first", "cavalier-rear-mess-1"),
        ("RearMess02", "rear mess, second", "cavalier-rear-mess-2"),
        ("FrontMess01", "front mess, first", "cavalier-front-mess-1"),
        ("FrontMess02", "front mess, second", "cavalier-front-mess-2"),
    ]),
    ("05", 4, [
        ("Ocelot_Front", "front", "ocelot-front"),
        ("Ocelot_Rear", "rear", "ocelot-rear"),
    ]),
    ("06", 5, [
        ("06a_", "cellar, omni pair", "house-cellar-omni"),
        ("06a-", "cellar, cardioid pair", "house-cellar-cardioid"),
        ("06b_", "billiard room, omni pair", "house-billiard-room-omni"),
        ("06b-", "billiard room, cardioid pair", "house-billiard-room-cardioid"),
        ("06c_", "drawing room, omni pair", "house-drawing-room-omni"),
        ("06c-", "drawing room, cardioid pair", "house-drawing-room-cardioid"),
        ("06d_", "landing, omni pair", "house-landing-omni"),
        ("06d-", "landing, cardioid pair", "house-landing-cardioid"),
        ("06e_", "large bedroom, omni pair", "house-bedroom-omni"),
        ("06e-", "large bedroom, cardioid pair", "house-bedroom-cardioid"),
        ("06f_", "Admiral's dressing room, omni pair", "house-dressing-room-omni"),
        ("06f-", "Admiral's dressing room, cardioid pair", "house-dressing-room-cardioid"),
    ]),
    ("07", 6, [
        ("07a-AirRaidShelterCentre-DPA", "balloon at the centre, omni pair", "shelter-centre-omni"),
        ("07a-AirRaidShelterCenter-KM184", "balloon at the centre, cardioid pair", "shelter-centre-cardioid"),
        ("07b-AirRaidShelterRear-DPA", "balloon at the rear, omni pair", "shelter-rear-omni"),
        ("07b-AirRaidShelterRear-KM184", "balloon at the rear, cardioid pair", "shelter-rear-cardioid"),
        ("07c-AirRaidShelterFront-DPA", "balloon at the front, omni pair", "shelter-front-omni"),
        ("07c-AirRaidShelterFront-KM184", "balloon at the front, cardioid pair", "shelter-front-cardioid"),
    ]),
]

RATE = 48000


def read(path):
    """A 24-bit stereo WAV at 48 kHz, which every file in the library is."""
    with open(path, "rb") as f:
        b = f.read()
    if b[:4] != b"RIFF" or b[8:12] != b"WAVE":
        raise ValueError("not a WAV file")
    i, fmt, data = 12, None, None
    while i + 8 <= len(b):
        ident, size = b[i:i + 4], struct.unpack("<I", b[i + 4:i + 8])[0]
        if ident == b"fmt ":
            fmt = struct.unpack("<HHIIHH", b[i + 8:i + 24])
        elif ident == b"data":
            data = b[i + 8:i + 8 + size]
        i += 8 + size + (size & 1)
    if not fmt or data is None or fmt[1] != 2 or fmt[2] != RATE or fmt[5] != 24:
        raise ValueError("not 24-bit stereo at 48 kHz")
    n = len(data) // 6
    v = [int.from_bytes(data[3 * k:3 * k + 3], "little", signed=True) for k in range(2 * n)]
    return v[0::2], v[1::2]


def decay(l, r):
    """Seconds to fall 60 dB, from the fall between 5 and 25 dB down."""
    e = [a * a + b * b for a, b in zip(l, r)]
    peak = max(range(len(e)), key=e.__getitem__)
    left, acc = [0.0] * (len(e) - peak), 0.0
    for k in range(len(e) - 1, peak - 1, -1):
        acc += e[k]
        left[k - peak] = acc
    def when(db):
        limit = left[0] * 10 ** (db / 10)
        for k, v in enumerate(left):
            if v <= limit:
                return k / RATE
        return None
    a, b = when(-5), when(-25)
    return 3 * (b - a) if a is not None and b is not None else 0.0


def main():
    if len(sys.argv) != 2 or not os.path.isdir(sys.argv[1]):
        sys.exit(__doc__)
    source = sys.argv[1]
    folders = sorted(d for d in os.listdir(source) if os.path.isdir(os.path.join(source, d)))
    os.makedirs(OUT, exist_ok=True)
    rows, total = [], 0
    for begins, site, spots in PLACES:
        folder = [d for d in folders if d.startswith(begins)]
        if len(folder) != 1:
            sys.exit(f"no folder beginning {begins}")
        wavs = []
        for d, _, files in os.walk(os.path.join(source, folder[0])):
            wavs += [os.path.join(d, f) for f in files if f.lower().endswith(".wav")]
        for spot in spots:
            *needles, words, name = spot
            found = [w for w in wavs if all(n in os.path.basename(w) for n in needles)]
            if len(found) != 1:
                sys.exit(f"{needles}: {len(found)} files, not one")
            l, r = read(found[0])
            n = len(l)
            size = [max(abs(a), abs(b)) for a, b in zip(l, r)]
            peak = max(size)
            start = max(0, next(k for k in range(n) if size[k] > 0.05 * peak) - RATE // 1000)
            window, limit, end = RATE // 100, peak * 10 ** (-70 / 20), n
            for k in range((n // window) * window - window, 0, -window):
                if max(size[k:k + window]) > limit:
                    end = min(n, k + window)
                    break
            l, r = l[start:end], r[start:end]
            n = len(l)
            fade = max(1, n // 20)
            gain = 8388607 * 0.98 / peak
            out = bytearray()
            for k in range(n):
                g = gain * (0.5 - 0.5 * math.cos(math.pi * (n - k) / fade) if k >= n - fade else 1.0)
                out += int(round(l[k] * g)).to_bytes(3, "little", signed=True)
                out += int(round(r[k] * g)).to_bytes(3, "little", signed=True)
            with open(os.path.join(OUT, name + ".wav"), "wb") as f:
                f.write(b"RIFF" + struct.pack("<I", 36 + len(out)) + b"WAVEfmt ")
                f.write(struct.pack("<IHHIIHH", 16, 1, 2, RATE, RATE * 6, 6, 24))
                f.write(b"data" + struct.pack("<I", len(out)) + out)
            total += len(out)
            rows.append((site, words, name + ".wav", n / RATE, decay(l, r)))
            print(f"{name:40s} {n / RATE:5.2f} s  decay {rows[-1][4]:4.2f} s  (from {start / RATE * 1000:3.0f} ms)")
    with open(TABLE, "w") as f:
        f.write("// Made by tools/build-rooms.py; not to be edited by hand.\n")
        f.write("// The site, the spot in words, its file in res/rooms/, its length and its decay in seconds.\n")
        for site, words, name, seconds, t in rows:
            f.write(f'{{{site}, "{words}", "{name}", {seconds:.3f}f, {t:.2f}f}},\n')
    print(f"{len(rows)} rooms, {total / 1e6:.1f} MB")


if __name__ == "__main__":
    main()
