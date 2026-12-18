# Opal 4.0.0

This directory contains the C core and header from [Opal](https://github.com/RealBitdancer/opal).
See [LICENSE.txt](LICENSE.txt) for the MIT license. The following excerpt from the
upstream third-party notices covers the files used here.

## Opal OPL3 emulator (`src/opal.c`, `include/opal/opal.h`)

- **Core:** Copyright (c) 2026 Bitdancer. MIT. See LICENSE. Written from scratch, except for the
  output resampler.
- **Output resampler and name:** from Opal by Shayde / Reality (Reality Adlib Tracker 2). Public
  domain per [PUBLIC_DOMAIN_PROOF.txt](PUBLIC_DOMAIN_PROOF.txt).
- **Lookup tables** (`opalLogSinTable`, `opalExponentRom`): numeric values from decapped Yamaha
  OPL2/OPL3 chip ROM. They are hardware constants, not original expressive code. The same values
  appear in many emulators (MAME, Nuked-OPL3, ymfm, etc.) because they come from the silicon.
- **Accuracy:** the chip is the reference. Output was compared with
  [Nuked-OPL3](https://github.com/nukeykt/Nuked-OPL3), and chip behavior was read from
  [YMF262-LLE](https://github.com/nukeykt/YMF262-LLE), ymfm, and public YMF262 documentation. No
  third-party emulator source is included in this repository or linked into the `opal` library.
