# Third-party notices

## Yamaha SWP00 implementation adapted from MAME

The SWP00 voice engine, interpolation, envelope, filter, LFO, mixer and MEG DSP algorithms in src/swp00.cpp are adapted from:

- Project: MAME
- Upstream file: https://github.com/mamedev/mame/blob/master/src/devices/sound/swp00.cpp
- Upstream interface: https://github.com/mamedev/mame/blob/master/src/devices/sound/swp00.h
- Upstream copyright holder identified in the source: Olivier Galibert
- License declared upstream: BSD-3-Clause

The MAME device framework integration has been removed and replaced with a portable ROM accessor, register dispatcher and float audio renderer. The DSP/voice algorithms remain derived from the upstream source. See third_party/licenses/BSD-3-Clause-MAME.txt for the applicable license text.

## MU50 firmware table-layout reference

The metadata-only extractor in tools/extract_mu50_tables.py uses the publicly documented Yamaha MU50 v1.05 table layout and field descriptions in:

- Project: MUTable
- Upstream source: https://github.com/TaleTN/MUTable/blob/main/mu50.cpp
- Upstream documentation: https://github.com/TaleTN/MUTable
- Copyright: 2019-2025 Theo Niessink
- Upstream license: Do What The Fuck You Want To Public License, Version 2

The extractor in this repository is a separate Python implementation. It does not copy or distribute the upstream C++ source, the Yamaha ROM, waveform bytes or extracted voice/sample data. A copy of the upstream license is preserved at third_party/licenses/WTFPL-v2-MUTable.txt.

## H8 instruction decoder/disassembler

The research-only command-line program under tools/cs1x-h8-disasm uses the external Rust crate:

- Project: h8-asm
- Author: Matthew Jackson
- Source: https://github.com/MattJackson/h8-asm
- Version pinned in Cargo.toml: 0.5.0
- License: MIT

The project is used as a dependency; its source is not copied into this repository. The MIT license notice is preserved at third_party/licenses/MIT-h8-asm.txt.


## Independent Yamaha MU50 decoder cross-reference

The MU50 metadata extraction work was independently compared against the public project:

- Project: SXG-Create-NF
- Repository: https://github.com/NightFright2k19/SXG-Create-NF
- Relevant files reviewed: `utility/decMU50.py`, `utility/decBase.py`, `utility/dataenum.py`, `utility/SampleConvert.py`
- Upstream revision reviewed: `573159fdc95c6d9f1953e35c2609873c3a352381`
- License declared upstream: BSD 3-Clause (copyright Soundshock)

No source code from this project is copied or linked as a build dependency. Its MU50 decoder is used as an independent reference for table offsets, Normal Voice/Element structure, Wave ID references, descriptor fields and sample-format flags. The comparison and the remaining source-field/native-register distinction are documented in `docs/MU50_V105_TABLE_EXTRACTION.md`.
