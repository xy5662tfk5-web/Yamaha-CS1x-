# References

## Primary hardware references

- Yamaha CS1x Service Manual, June 1996: https://medias.audiofanzine.com/files/yamaha-cs1x-service-manual-477994.pdf
  - Specifications and 4.5 MB Wave ROM: printed pages 2–3.
  - SWP00 and CPU pin/function descriptions: printed pages 15–16.
  - Circuit diagrams and IC parts list: printed pages 62–63.
  - The parts list identifies TC170C120SF-003 / XQ036A00 (SWP00), HD6413002FP16 / XQ375A00 (CPU), MX23C3210MC-12 (32Mbit Wave ROM 1), MSM534021B (4Mbit Wave ROM 2), and 272AV*** (8Mbit Main ROM).
- Yamaha CS1x Service Manual mirror with page navigation: https://www.manualslib.com/manual/4081037/Yamaha-Cs1x.html
- Yamaha CS1x Owner's Manual / Data List and official feature sheet: https://data.yamaha.com/files/download/other_assets/6/333546/CS1xE1.pdf
- Sound On Sound CS1x review (states the GM/XG voices come from the MU50): https://www.soundonsound.com/reviews/yamaha-cs1x
- Electronic Musician, March 1997 CS1x review archive (describes 4 MB MU50 XG sounds plus 0.5 MB Material Voices): https://www.worldradiohistory.com/Archive-All-Music/Electronic-Musician/1997/Electronic-Musician-1997-03.pdf

## Open implementation research

- MAME SWP00 implementation: https://github.com/mamedev/mame/blob/master/src/devices/sound/swp00.cpp
- MAME SWP00 header/register map: https://github.com/mamedev/mame/blob/master/src/devices/sound/swp00.h
- MAME Yamaha MU10 driver: https://github.com/mamedev/mame/blob/master/src/mame/yamaha/ymmu10.cpp
- MAME Yamaha MU50 driver and ROM declarations: https://github.com/mamedev/mame/blob/master/src/mame/yamaha/ymmu50.cpp
- MAME Yamaha DB50XG driver: https://github.com/mamedev/mame/blob/master/src/devices/bus/waveblaster/db50xg.cpp

## Provenance note

The SWP00 chip identity is confirmed by the CS1x service manual and is shared with the MU50. This does not make the complete MU50 machine interchangeable with the CS1x: CPU firmware, ROM organization, memory map and front-panel control layer differ. Do not label any cross-model ROM image as a verified CS1x dump until byte identity, wiring/address mapping and provenance are established.

- Higher-resolution Yamaha CS1x Service Manual mirror (DM circuit diagram printed p.62 / PDF p.52): https://analogpolyphonic.com/public/files/yamaha-cs1x-service-manual.pdf#page=52
  - Visual check on 2026-12-07 identifies the local WAVE ROW region, IC20/IC21, IC22 SC7SU04F inverter and the WA0–WA22 / WD0–WD15 signal labels. These are schematic labels, not yet a complete pin-to-net transcription.
