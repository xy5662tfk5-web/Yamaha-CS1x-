# Third-party notices

## Yamaha SWP00 implementation adapted from MAME

The SWP00 voice engine, interpolation, envelope, filter, LFO, mixer and MEG DSP algorithms in src/swp00.cpp are adapted from:

- Project: MAME
- Upstream file: https://github.com/mamedev/mame/blob/master/src/devices/sound/swp00.cpp
- Upstream interface: https://github.com/mamedev/mame/blob/master/src/devices/sound/swp00.h
- Upstream copyright holder identified in the source: Olivier Galibert
- License declared upstream: BSD-3-Clause

The MAME device framework integration has been removed and replaced with a portable ROM accessor, register dispatcher and float audio renderer. The DSP/voice algorithms remain derived from the upstream source. See third_party/licenses/BSD-3-Clause-MAME.txt for the applicable license text.
