# MU50 v1.05 XG Bank 0 audition bundle

The research tool \`tools/build_mu50_xg_bank0_reference_bundle.py\` creates a local experimental RuntimeBundle from the supplied \`mu50.zip\` archive. It is deliberately metadata-only in Git: the output ROM binaries are created only in a user-selected local directory and are not to be committed.

Run:

    python3 tools/build_mu50_xg_bank0_reference_bundle.py \
      --input-zip /path/to/mu50.zip \
      --output /path/to/MU50-XG-Bank0-Reference

The builder accepts only the known MU50 v1.05 \`xr174c0.ic7\` firmware fingerprint and the ordered MU50 IC18/IC19 Wave ROM pair that byte-matches the 4-MiB XR709A00/MAME MU10 reference. It creates a 128-slot CS1x SysEx transport bank, with each slot selecting one XG Bank 0 Program Change.

Current output from the supplied archive:
- 128 XG Bank 0 programs.
- 972 key/velocity voice zones.
- 598 referenced AWM2 sample descriptors.
- 4-MiB Wave ROM1 candidate, CRC32 4261C0BC.
- 512-KiB all-FF Wave ROM2 placeholder, deliberately unmapped.

The generator computes sample read windows with interpolation/loop guard bytes for all four SWP00 formats. It intersects each normal voice element's key/velocity range with the sample-set descriptor's key range, carries sample root/fine tune and element note shift/detune, and records all rows as hypothesis evidence.

Important limits:
- Wave ROM1 is a strong same-part-number byte-reference for CS1x IC20, not a physical IC20 dump.
- IC21 is not available; the all-FF file is an unmapped placeholder.
- The logical Wave1 bus base is an explicit hypothesis, not a traced CS1x address decode.
- The single 16-byte dry control profile and 0x0800 root-pitch baseline remain provisional; per-voice Yamaha register conversions are not recovered.
- The bank covers MU50 XG Normal Bank 0 only. It does not contain the unique CS1x PRE Performance voices or reproduce CS1x factory Performances.

Load only through Standalone's **File → Load MU50 Wave ROM1 Reference Bundle…** action, or intentionally install it as the AU's per-user RuntimeBundle for experimental audition. Keep it separate from any evidence-verified CS1x bundle.
