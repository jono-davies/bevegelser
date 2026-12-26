# The rooms

These 44 files are impulse responses of spaces at Chatham Historic Dockyard,
from the **Sonic Palimpsest Impulse Response Library**:

> Sonic Palimpsest Impulse Response library © 2022 by Sonic Palimpsest team
> is licensed under CC BY 4.0

- The library and the project: <https://research.kent.ac.uk/sonic-palimpsest/impulse-responses/>
- The licence: <https://creativecommons.org/licenses/by/4.0/>

They are not covered by the licence of the plugin's code. They remain under
CC BY 4.0, and anyone passing them on must keep this credit.

## What was changed

The files here are not the library's own. Each was made from one of its
files by `tools/build-rooms.py`:

- cut to start 1 ms before the first arrival (the first sample within 26 dB
  of the loudest);
- cut to end with the last hundredth of a second in which anything is
  within 70 dB of the loudest, and its last twentieth faded out;
- scaled so that its loudest sample is just under full;
- renamed.

Nothing else was done: they are still 24-bit stereo at 48 kHz, and the two
sides are the library's two sides. The photographs and notes that come with
the library are not here.

`src/StedePlaces.inc` lists them with the site and spot each is, its length
and its decay as that tool measured it.
