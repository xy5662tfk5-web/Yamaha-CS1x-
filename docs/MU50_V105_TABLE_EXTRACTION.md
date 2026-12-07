# MU50 v1.05 voice/sample table extraction

The repository now includes a metadata-only extractor for a user-supplied Yamaha MU50 v1.05 program ROM. It is a research aid for the CS1x XG/Multi comparison path; it is **not** a CS1x factory voice-map generator.

## Supported input

- Raw file xr174c0.ic7, or a ZIP containing exactly one file with that basename.
- The input is accepted only when it is 512 KiB and matches the known MU50 v1.05 fingerprint: CRC32 902520A4, SHA-1 9ca892920598f9fdf08544dac4c0e54e7d46ee3c.
- Other MU50 firmware revisions are rejected because their table offsets differ. The parser first swaps bytes in each 16-bit word, matching the documented v1.05 ROM reader.

## Run locally

    python3 tools/extract_mu50_tables.py /path/to/mu50.zip \
      --wave1 /path/to/combined-wave-rom-1.bin \
      --json mu50-v105-tables.json

The optional Wave ROM argument is one combined 4 MiB Wave ROM 1 image. It checks every descriptor's pre-loop data start and interpolation-guard span against that image. The output JSON contains normal-voice elements, program-bank selectors, Wave ID to sample-descriptor ranges, and sample descriptor metadata. It does not contain ROM bytes or exported WAV samples.

The v1.05 audit performed during development produced 743 Normal Voice records, 1,184 elements, 71 program banks, 247 Wave IDs, 1,141 sample descriptors and 43 explicit non-default XG bank expansion selectors. The normal voices reference 186 Wave IDs and 889 unique sample descriptors. All descriptor ranges fit the 4 MiB Wave ROM 1 image used for the comparison. Wave ID 37, referenced by the MU50 Grand Piano voice, resolves to 14 consecutive descriptor zones (179–192), matching the existing experimental Grand Piano fixture.

## Important fidelity boundary

These tables describe the **MU50 v1.05**, not the CS1x's unique PRE Performance voice banks. They can help recover candidate XG Normal/Multi sample zones and voice parameters, but they do not reveal the CS1x physical IC20/IC21 chip-select wiring, prove that every MU50 bank is implemented identically on the CS1x, or provide calibrated SWP00 control-register profiles and root-pitch conversion. Do not use them to mark CS1x Performance selectors such as LD_MegaHook as playable. Existing AWM2/SWP00 loaders must continue to reject missing sample, pitch or control calibration instead of inventing it.

No ROM image, firmware binary, waveform bytes or extracted full table JSON is committed. Keep legally obtained images local; add only hashes and provenance to the ROM manifest.
