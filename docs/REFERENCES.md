# References

## Primary sources to collect and cite precisely

- Yamaha CS1x Service Manual (record exact document revision and page numbers).
- Yamaha CS1x Owner's Manual.
- Yamaha CS1x Data List / MIDI Data Format.
- Datasheets for each IC confirmed on the target PCB.
- Photographs of the actual CS1x main PCB, with legible IC markings.

## Open implementation research

- MAME SWP00 implementation: https://github.com/mamedev/mame/blob/master/src/devices/sound/swp00.cpp
- MAME SWP00 header/register map: https://github.com/mamedev/mame/blob/master/src/devices/sound/swp00.h
- MAME Yamaha MU10 driver: https://github.com/mamedev/mame/blob/master/src/mame/yamaha/ymmu10.cpp
- MAME Yamaha MU50 driver: https://github.com/mamedev/mame/blob/master/src/mame/yamaha/ymmu50.cpp
- MAME Yamaha DB50XG driver: https://github.com/mamedev/mame/blob/master/src/devices/bus/waveblaster/db50xg.cpp

## Provenance note

Cross-model ROM declarations are research leads only. Never infer a CS1x ROM match merely because a different Yamaha product uses an identically sized ROM or a related sound chip.
