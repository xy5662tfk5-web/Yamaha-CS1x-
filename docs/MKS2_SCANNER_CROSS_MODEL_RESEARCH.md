# MKS2 keyboard-scanner MCU: cross-model donor research

Last checked: 2026-12-01. This research is specifically about the keyboard-side HD63B05V0 controller, not the H8 main CPU or the SWP00 sound ASIC.

## Why this is a useful lead

The CS1x service manual identifies an HD63B05V0D73P on MKS2, Yamaha custom part XR951A00. Its role is strongly indicated by the MKS2 placement in the keyboard block and the H8/3002 RXD1 pin being documented as "Receive data (Keyboard)".

A search of other Yamaha service manuals found two close cross-model references:

| Model | Board | Hitachi MCU marking | Yamaha custom part code | Clock shown | Evidence value |
|---|---|---|---|---|---|
| CS1x | MKS2 | HD63B05V0D73P | XR951A00 | 8 MHz resonator in keyboard block | Exact target |
| CS2x | MKS2 | HD63B05V0F073P | XR951A00 | 8 MHz resonator in keyboard block | Same Yamaha custom part code; different suffix on MCU marking |
| PSR-520 | MKS | HD63B05V0D73P | XJ450A00 | 8 MHz resonator in keyboard board parts list | Same full Hitachi marking as CS1x; different Yamaha custom part code |
| PSR-530 / PSR-740 family | MKS | HD63B05V0F073P | XR951A00 | 8 MHz resonator | Further evidence of a shared Yamaha scanner-controller family |

The cross-model evidence suggests a reusable keyboard-scanner design. It does **not** yet prove that the internal mask-ROM bytes are identical. The suffix D73P versus F073P and different Yamaha custom part codes may indicate different firmware revisions or board-specific pin behavior.

## Highest-value donor candidates

1. **CS2x MKS2 board / MCU XR951A00** — same Yamaha custom part code as CS1x, same MKS2 board name and same keyboard-scanner placement. This is the best candidate for comparing the scanner interface and possibly its firmware lineage. CS2x uses a different main CPU and SWP30B sound ASIC; its sound ROMs are not CS1x substitutes.
2. **PSR-520 MKS board / HD63B05V0D73P** — exact Hitachi MCU marking match to the CS1x service manual, 8 MHz resonator and 61-key keyboard assembly. Its Yamaha part code is XJ450A00, so do not presume code identity.
3. **PSR-530 / PSR-740 MKS boards** — related HD63B05V0F073P / XR951A00 implementations, useful as additional serial-scan comparisons.

MAME's driver for the related AN1x configures an HD6305V0 keyboard/panel CPU but declares a different variant's 4 KiB ROM NO_DUMP. MAMEDEV's machine-not-working list also identifies the missing HD63B05V0D73P dump for the PSR-400 family. This corroborates that the scanner MCU firmware is a real missing preservation item, not an image already available in the normal MAME ROM set.

## What can be reused safely

- The Hitachi HD6305V0 CPU core and register/peripheral model are reusable at the MCU-family level.
- Pin descriptions for ports A–D, reset, serial TX, serial RX and serial clock are useful when wiring a scanner model.
- The MKS/MKS2 board architecture and 8 MHz external resonator are useful for timing experiments.
- A donor board can provide a logic-analyser target for key-matrix scan and serial TX capture.

What cannot be reused without proof:

- PSR, CS2x or AN1x internal mask-ROM contents as CS1x scanner firmware.
- A keyboard matrix map from another Yamaha model without comparing the key-contact PCB and wiring.
- Serial framing, velocity timing or reset behavior inferred only from the MCU model number.

## Recommended capture plan

1. Obtain a donor MKS2 from a CS1x or CS2x, or a PSR-520 MKS board with the exact HD63B05V0D73P marking.
2. Photograph both PCB sides and record the exact MCU marking, Yamaha part number, oscillator, crystal/resonator and board revision.
3. Identify the MCU reset, TX, RX and serial-clock signals from the service-manual pin table and continuity-test them to the board connector before probing.
4. With an isolated logic analyser, capture reset/start-up and the serial line while pressing a single key slowly, quickly, holding it, releasing it, and then repeating on several key positions. Do not connect a logic analyser ground or probe to mains/power circuitry without appropriate isolation.
5. Decode frame boundaries, key identifiers, contact order and velocity interval. Repeat on CS2x/PSR donor boards and compare byte streams.
6. If only the protocol is needed, implement the scanner's external behavior directly; this avoids needing the 4 KiB on-chip mask-ROM image.
7. If booting original CS1x firmware is mandatory, pursue a verified 4 KiB dump or a specialist MCU extraction method. The HD63B05V0 uses internal mask ROM, not a separate socketed ROM device.

For the native AU/VST3 target, the scanner can be bypassed completely: host MIDI already supplies note, velocity and note-off events. The MKS2 research becomes necessary only for full machine emulation or for reproducing the physical keyboard's electrical behavior.

## Sources

- Yamaha CS1x Service Manual, HD63B05V0D73P (XR951A00), MKS2 board and H8 RXD1 keyboard receive pin: https://www.manualslib.com/manual/4081037/Yamaha-Cs1x.html
- Yamaha CS2x Service Manual, HD63B05V0F073P (XR951A00), MKS2 board: https://www.manualslib.com/manual/3474933/Yamaha-Cs2x.html
- Yamaha PSR-520 Service Manual, HD63B05V0D73P on the MKS board: https://www.manuels.solutions/files/PSR520.pdf
- Yamaha PSR-530 service manual / pin description for HD63B05V0F073P (XR951A00): https://device.report/m/f40dfea1492f075c88fb3f76d13843f67dad82e4cae199b4de7099aca89bfaf1.pdf
- Hitachi HD6305 Series Handbook: https://bitsavers.trailing-edge.com/components/hitachi/_dataBooks/1988_U08_HD6305_Series_Handbook.pdf
- MAME AN1x driver (different HD6305V0 variant, 4 KiB pks image NO_DUMP): https://github.com/mamedev/mame/blob/master/src/mame/yamaha/yman1x.cpp
- MAMEDEV machine-not-working list (PSR-400 HD63B05V0D73P dump missing): https://wiki.mamedev.org/index.php/MNW
