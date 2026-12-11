# MU50 Wave ROM1 Reference Audition (Experimental)

This note documents a deliberately separate **reference audition** path. It is not the production CS1x runtime and must not be described as an authentic factory CS1x voice.

## Provenance

The reference is built from the user-supplied 4 MiB XR709A00 candidate image. Its SHA-256 is:

9756A9371D3C057B6FD7E1D6716C5E31FAC9515356D056AB1CE651306A53ACE9

Its CRC32 is 4261C0BC. The bytes match the two MAME MU50 Wave ROM1 files concatenated in the order declared by the MAME MU50 machine driver. The corresponding 4 MiB image is a MU50 reference, not proof that the same file is physically installed in the CS1x board.

The voice and sample directories are decoded from the pinned MU50 v1.05 firmware member xr174c0.ic7 (512 KiB, SHA-256 0E47E63077868960F487D2711DF785ACC0AE4CE4970568911B279344A0CEE6B5). The firmware is word-swapped before parsing its descriptor and voice tables. The selected playable entry is XG Normal Bank 0, Program 1, GrandPno, which references Wave ID 37 and one element. Its 14 sample descriptors are mapped to 14 note ranges using the MU50 descriptor note limits and the voice element note/velocity limits.

The reference audio render uses the SWP00 streaming source read, packed PCM12, PCM8, DPCM predictor, interpolation and loop calculations. The DPCM predictor table and limits follow the pinned MAME SWP00 implementation at commit a66f101c924ed315f0c3dfe12aa2d5a3b7ede99a. The corresponding BSD 3-Clause license is retained under third_party/licenses/BSD-3-Clause-MAME.txt.

## What the Standalone test bundle activates

The downloadable MU50-Wave1-Reference-Bundle.zip is a runtime-format package for the separate menu item **File → Load MU50 Wave ROM1 Reference Bundle…**. It activates only when the user explicitly chooses this experimental menu item; the default runtime loader and AU remain evidence-strict.

- The Wave1 image is the real 4 MiB user-supplied image above.
- The sample table contains the 14 real descriptor records referenced by MU50 Wave ID 37.
- The voice table maps MU50 XG Bank 0 Program 1 Grand Piano to those sample records.
- A generated one-layer CS1x Performance packet selects Bank 0 / Program 1 solely as a MIDI transport/dispatcher harness; it is not a factory preset dump.
- The wave2-not-dumped-placeholder.bin file is 512 KiB of 0xFF, solely to satisfy the current two-chip bundle container. It is not an IC21 dump and no Wave2 bus window maps it.
- The Wave1 logical bus base of zero is a hypothesis. The CS1x board chip-select and address decode have not been closed from the service-manual schematic.
- The 16 SWP00 channel-control bytes and release values are provisional development settings reused from a test fixture, not values traced from CS1x firmware or measured hardware.

This path should produce real recorded Wave1 sample content through the C++ SWP00 renderer, but its envelope/filter/LFO mapping and board-level bus address are not yet factory-accurate. Do not use it to claim CS1x factory-preset fidelity.

## Use

1. Unzip the reference bundle.
2. Launch the matching Intel macOS Standalone build.
3. Select **File → Load MU50 Wave ROM1 Reference Bundle…** and choose the unzipped folder.
4. Send MIDI on channel 1 (a connected controller or a virtual MIDI route from Logic).
5. The app title changes to Yamaha CS1x — MU50 Wave1 Reference (Experimental).

The ordinary **Load Verified Runtime Bundle…** item does not enable hypothesis records. This distinction is intentional.

## Remaining requirements for authentic CS1x audio

1. A binary dump of physical CS1x IC21 (XS291A00 / MSM534021B) and verification of the actual IC20/IC21 device images.
2. Complete board-level tracing of SWP00 MA0–MA23, MD0–MD7, chip-enable/output-enable and decoder equations, especially the IC20 and IC21 logical address windows.
3. CS1x CPU firmware extraction and reverse-engineering of its AWM2 descriptors, element tables, voice selectors, pitch, amplitude/filter envelopes, LFO and effects setup.
4. A verified CS1x factory Performance/SysEx and enough captured reference output or register writes to calibrate the control translation.
5. A run-time bundle generated from those CS1x-specific records; only then should the normal evidence-strict AU/Standalone path be considered authentic.

## DSP output initialization for the reference audition

The current SWP00 model clears its internal coefficient RAM on reset. The final left/right dry-output stages multiply by coefficients at `m_const[0xBE]` and `m_const[0x01]`; when those remain zero, even a correctly mapped and keyed-on waveform is silent. In the explicit hypothesis-enabled reference mode only, the runtime writes `0x0080` to those two coefficient words (unity gain) to expose the dry sample path. No other MEG/chorus/reverb/variation coefficient image is claimed to be recovered. This is an engineering audition bypass, not the Yamaha 8032 DSP initialization sequence.
