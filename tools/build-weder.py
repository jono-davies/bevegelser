#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
"""Pack the Met Office's daily records in data/weder/ into the one table
that Weder loads, res/weder/weder.bin, and write the notice that goes with
it. Run from the repo's root: python3 -I tools/build-weder.py

The table, little-endian:
  "WEDR", int32 version (1)
  int32 first day and int32 count, for each of: the mean, the lowest and
    highest (one pair for both), the rain. A day is counted from
    1 January 1772, which is 0.
  int16 the mean of each day, in tenths of a degree C
  int16 the lowest of each day, then int16 the highest of each day
  uint16 the rain of each day, in hundredths of a millimetre
"""
import datetime
import os
import struct
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DATA = os.path.join(ROOT, "data", "weder")
OUT = os.path.join(ROOT, "res", "weder")
EPOCH = datetime.date(1772, 1, 1)

NOTICE = """The weather record in this folder (weder.bin) is not under the plugin's
own licence. It is packed from four files of the Met Office Hadley Centre:

  HadCET, the Central England Temperature series: the mean of each day
  from 1 January 1772, and the lowest and highest of each day from
  1 January 1878.
  HadUKP, England and Wales Precipitation: each day's total from
  1 January 1931.

Contains Met Office data, Crown copyright. The Met Office's pages say that
the HadCET and HadUKP datasets "are freely available for use under Open
Government License" and ask that the source be acknowledged:
www.metoffice.gov.uk/hadobs
https://www.nationalarchives.gov.uk/doc/open-government-licence/

Parker, D.E., T.P. Legg and C.K. Folland, 1992: A new daily Central England
Temperature series, 1772-1991. Int. J. Clim., 12, 317-342.
Legg et al., 2025: An update to the Central England Temperature series,
HadCET v2.1. Geoscience Data Journal, doi:10.1002/gdj3.284.
Alexander, L.V. and P.D. Jones, 2001: Updated precipitation series for the
U.K. and discussion of recent extremes. Atmospheric Science Letters,
doi:10.1006/asle.2001.0025.

The files as fetched, and the script that packs them, are in the plugin's
source: data/weder/ and tools/build-weder.py.
"""


def read(name):
    """The days of one file, in order, as (day number, value)."""
    days = []
    with open(os.path.join(DATA, name), encoding="ascii", errors="replace") as f:
        for line in f:
            parts = line.split()
            if len(parts) != 2 or len(parts[0]) != 10 or parts[0][4] != "-":
                continue
            date = datetime.date(int(parts[0][:4]), int(parts[0][5:7]), int(parts[0][8:10]))
            days.append(((date - EPOCH).days, float(parts[1])))
    if not days:
        sys.exit("no days read from " + name)
    for (a, _), (b, _) in zip(days, days[1:]):
        if b != a + 1:
            sys.exit("%s: a day is missing after day %d" % (name, a))
    return days[0][0], [v for _, v in days]


def main():
    mean_first, mean = read("meantemp_daily_totals.txt")
    low_first, low = read("mintemp_daily_totals.txt")
    high_first, high = read("maxtemp_daily_totals.txt")
    rain_first, rain = read("HadEWP_daily_totals.txt")
    if mean_first != 0:
        sys.exit("the mean does not begin on 1 January 1772")
    if low_first != high_first or len(low) != len(high):
        sys.exit("the lowest and highest do not cover the same days")
    for v in mean + low + high:
        if not -60.0 < v < 60.0:
            sys.exit("a temperature out of all reason: %r" % v)
    for v in rain:
        if not 0.0 <= v < 600.0:
            sys.exit("a day's rain out of all reason: %r" % v)

    def tenths(values):
        return [int(round(v * 10.0)) for v in values]

    blob = b"WEDR" + struct.pack("<i", 1)
    blob += struct.pack("<6i", mean_first, len(mean), low_first, len(low), rain_first, len(rain))
    blob += struct.pack("<%dh" % len(mean), *tenths(mean))
    blob += struct.pack("<%dh" % len(low), *tenths(low))
    blob += struct.pack("<%dh" % len(high), *tenths(high))
    blob += struct.pack("<%dH" % len(rain), *[int(round(v * 100.0)) for v in rain])

    os.makedirs(OUT, exist_ok=True)
    with open(os.path.join(OUT, "weder.bin"), "wb") as f:
        f.write(blob)
    with open(os.path.join(OUT, "NOTICE.txt"), "w", encoding="utf-8") as f:
        f.write(NOTICE)

    def last(first, values):
        return (EPOCH + datetime.timedelta(first + len(values) - 1)).isoformat()

    print("mean: %d days to %s" % (len(mean), last(mean_first, mean)))
    print("lowest and highest: %d days from %s to %s" % (len(low), (EPOCH + datetime.timedelta(low_first)).isoformat(), last(low_first, low)))
    print("rain: %d days from %s to %s" % (len(rain), (EPOCH + datetime.timedelta(rain_first)).isoformat(), last(rain_first, rain)))
    print("res/weder/weder.bin: %d bytes" % len(blob))


if __name__ == "__main__":
    main()
