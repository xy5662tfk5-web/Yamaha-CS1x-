# CS1x IC15 Main ROM: identity, dump status and AWM2 research path

## Confirmed physical identity

The June 1996 Yamaha CS1x Service Manual parts list identifies a separate Main ROM:

| Field | Value |
|---|---|
| DM reference | IC15 |
| Yamaha part number | XR725C00 |
| Physical marking | 272AV*** |
| Capacity | 8 Mbit = 1,048,576 bytes (1 MiB) |
| Board role | MAIN ROM for the HD6413002 H8/3002 host CPU |

This is not either waveform ROM:

- IC20 / XR709A00 / MX23C3210MC-12: 32 Mbit, 4 MiB, Wave ROM 1.
- IC21 / XS291A00 / MSM534021B: 4 Mbit, 512 KiB, Wave ROM 2.
- IC15 / XR725C00 / 272AV***: 8 Mbit, 1 MiB, Main ROM.

The three devices must be audited and stored as separate raw images. The Main ROM must not be fed to the SWP00 wave-bus loader.

Primary source: Yamaha CS1x Service Manual, electrical parts list, printed p.60 (PDF page 60 in the searchable 61-page copy):
https://medias.audiofanzine.com/files/yamaha-cs1x-service-manual-477994.pdf#page=60

## Public dump search

A public search pass found a Gearspace request posted on 2026-09-26 asking for any CS1x 8-Mbit IC15 firmware dump in .bin or .hex form. The post mentions version 1.05 as a possible latest revision, but does not provide evidence for that version. At the time of this check the thread shows zero replies. This is evidence that the dump remains a difficult public acquisition target, not proof that no private dump exists.

Source: https://gearspace.com/threads/yamaha-cs1x-firmware-dump.1469082/

No verified IC15 image or cryptographic fingerprint is currently included in this repository. Do not use MU10, MU50, AN1x or another Yamaha H8 firmware as a substitute. Their CPU family or sound ASIC compatibility does not establish identical voice tables, firmware layout or control behavior.

## Audit a lawful physical read

The ROM audit utility now has a dedicated profile:

```sh
python3 tools/rom_audit.py /path/to/CS1x_IC15_Main.bin --cs1x-chip main \
  --json-report ./CS1x_IC15_Main.audit.json
```

The profile enforces exactly 1,048,576 bytes and labels the image IC15 / XR725C00 / 272AV***. It records CRC32, SHA-1 and SHA-256. The tool never treats a matching size, filename or part label as proof of physical provenance.

Preserve the untouched raw read. If a programmer emits multiple reads, retain each read and compare hashes before deciding whether they are stable. Keep any byte-swapped or otherwise transformed copy separate and describe the transformation in the manifest. The repository should store hashes and provenance only, not copyrighted Yamaha firmware bytes.

## Public discussion and unresolved OS revision claims

Two separate public requests for the CS1x Main ROM were checked on 2026-12-04:

- [Gearspace: Yamaha CS1X firmware dump](https://gearspace.com/threads/yamaha-cs1x-firmware-dump.1469082/) was started on 2026-09-26 and explicitly asks for the 8-Mbit IC15 .bin/.hex image. The page still contains the opening request only; no dump or verified revision is attached.
- [Sequencer.de: Firmware für Yamaha CS1X](https://www.sequencer.de/synthesizer/threads/firmware-fuer-yamaha-cs1x.179923/) was started on 2026-09-24. The author says they had seen commercial offers described as version 1.05; a reply repeats version 1.02 as the latest, but explicitly attributes that statement to an AI answer. Neither version claim is backed by a readable IC15 ROM image, dump hash or Yamaha bulletin in the thread.

Therefore **neither v1.02 nor v1.05 is treated as verified firmware identity**. Record the complete physical IC15 marking, programmer read mode, raw dump size and SHA-256 for any future file. Different version labels must not be inferred from a seller listing or forum post alone.

## How IC15 could contribute to original AWM2 recovery

IC15 is the next likely research target for the factory voice/sample directory because related Yamaha SWP00 systems store voice tables, sample descriptors and selector relationships in host firmware. That is a cross-model lead, not yet a confirmed CS1x fact.

Once a verified CS1x IC15 dump is available:

1. Record raw size and hashes; repeat the read if possible to confirm stability.
2. Inspect byte order, address-bus mapping and fixed strings without altering the source image.
3. Search for repeated record structures and pointer tables, retaining raw offsets and byte ranges.
4. Test candidate element records against CS1x voice selectors and the documented element-count catalogue. Do not equate Performance layer count with AWM2 element count.
5. Resolve candidate Wave IDs and sample descriptors against independently dumped IC20 and IC21 contents.
6. Validate key/velocity boundaries, root pitch, loop anchor, pre-loop length, loop length and sample format against SWP00 behavior and reference captures.
7. Promote a descriptor to the production runtime only when the firmware bytes, physical ROM range and interpretation are independently supported. All MU10-derived offsets remain tagged MU10_REFERENCE_ONLY until confirmed against CS1x bytes.

The local MU10 parser is a format comparison tool. Its 1,141 sample descriptors, 247 sample-set references and 743 normal voice records are not asserted to exist at the same offsets or in the same layout in IC15.

## Scope boundary

A native MIDI-driven plugin does not need to execute IC15 if its CS1x Performance and SWP00 register behavior have been independently reconstructed. IC15 is nevertheless high priority for discovering factory AWM2 voice/sample metadata and is mandatory for a bootable original-firmware machine emulation.

The project currently has no verified IC15 dump, no verified CS1x Wave ROM 1/2 dumps and no production IC20/IC21 SWP00 address map. These are real external-data dependencies, not code tasks that can be satisfied by adding more synthetic fixtures.


## Research methodology reference: JP-8000 reverse-engineering case study

A separate methodological note records lessons from the Habr article on The Usual Suspects' Roland JP-8000/JE8086 work: controlled black-box experiments, bus observation, differential tests against hardware, audio-output validation, and optimization only after correctness. These methods are adapted to CS1x's H8/3002 + SWP00 architecture; JP-8000 DSP opcodes, memory layout, SuperSaw constants and multi-DSP schedule are explicitly not treated as CS1x data.

See [Reverse-engineering method notes](CS1X_REVERSE_ENGINEERING_METHODS.md).


## Targeted public-source refresh — 2026-12-14

A second search pass used the exact strings `XR725C00`, `272AV`, `CS1x H8/3002 firmware dump` and `IC15 .bin/.hex`. It still did not locate a raw CS1x IC15 image, a reproducible SHA-256 fingerprint, or a Yamaha firmware-update package containing the Main ROM bytes.

The two public discussion leads remain requests/discussion rather than firmware sources:
- Gearspace still presents the request for a 1-MiB IC15 `.bin` or `.hex` dump without an attached dump or verified reply.
- Sequencer.de discusses the fact that CS1x OS is physically stored on the board and is not updated through MIDI; a reply repeats a version claim attributed to an AI answer, not to a ROM image, hash or Yamaha bulletin.

The same search pass for IC21's exact marking `MSM534021B` did not produce an exact-target OKI datasheet or pinout. The public OKI material found describes related parts such as `MSM534001E` and `MSM534002E`; their package tables and pins are not promoted to IC21 evidence. Keep IC21's physical package, address pins, CE/OE pins and DM net connections unresolved.

Sources checked:
- Gearspace IC15 dump request: https://gearspace.com/threads/yamaha-cs1x-firmware-dump.1469082/
- Sequencer.de CS1x ROM discussion: https://www.sequencer.de/synthesizer/threads/firmware-fuer-yamaha-cs1x.179923/
- OKI Datasheet CD-ROM (1999), mask-ROM tables: https://en.wikichip.org/w/images/3/3e/OKI_Datasheet_%28July%2C_1999%29.pdf
- OKI Memory Data Book (1990): https://deramp.com/downloads/mfe_archive/050-Component%20Specifications/OKI/1990_OKI_Memory_Data_Book.pdf

This refresh is a record of the search scope and its negative result, not proof that no privately held or unindexed dump exists.


## Physical replacement-chip acquisition lead — 2026-12-14

A new commercial lead is now available: [Studio Supplies — Yamaha CS1X V1.05 OS EPROM](https://www.studio.supplies/product/yamaha-cs1x-v1-05-os-eprom/). The seller's product page describes one EPROM, labels it CS1X V1.05 OS, states CS1X-only compatibility, and shows it as in stock at the time of review. The same seller's [Reverb listing](https://reverb.com/item/70057367-yamaha-cs1x-v1-05-os-eprom-new) also describes one CS1X V1.05 OS EPROM; the Reverb page displayed eight in stock when checked.

This is a **physical-media acquisition lead, not a verified IC15 dump**. The pages do not publish:
- a photograph that lets us read the actual chip's top marking and identify its package/pin count;
- the exact EPROM device type, organization or capacity;
- a raw 1,048,576-byte binary image or any CRC/SHA digest;
- evidence that the offered part is the original 272AV*** / XR725C00, rather than a programmed replacement device;
- a verified compatibility/pinout statement for the specific IC15 footprint on every DM revision.

The Yamaha service manual still defines the board's IC15 as 272AV*** / XR725C00, 8-Mbit Main ROM. Therefore do not record the offered EPROM as an IC15-equivalent or label its contents V1.05 in the ROM manifest until the seller supplies device details and the data is read back.

### Acquisition verification request

Before treating this as an IC15 source, request from the seller:
1. Sharp top-side photo of the actual EPROM marking, plus package outline and pin count.
2. Exact programmed memory part number, capacity and organization.
3. Confirmation that the contents are the CS1x V1.05 image and that the device is intended as an IC15 replacement for the CS1x DM board.
4. Preferably the raw binary before shipment, exactly 1,048,576 bytes, plus SHA-256; alternatively permission to read the chip and publish a hash-only verification record.

If a chip is obtained without a binary, first identify its exact part and electrical pinout. Read it twice with a matching programmer/adapter, preserve both untouched reads, compare hashes, and run the existing rom_audit.py --cs1x-chip main profile. Do not assume a pin-compatible programmer profile from the product title alone.

This lead improves the practical acquisition route: it may supply a programmed OS device that can be read, but it does not yet close the IC15 dependency or reveal the factory AWM2 descriptor layout.

 
### Independent board-listing clue: OS EPROM is a separate physical item

A historical Studio.Supplies/Reverb listing for a Yamaha CS1X main board explicitly said that the board was sold **without the OS EPROM**, and suggested using an existing OS EPROM or purchasing the seller's separate V1.05 EPROM. This supports treating the OS EPROM as a separate replaceable item in the seller's acquisition workflow; it does not establish the exact IC15 package, physical marking, capacity or compatibility with every DM revision.

The current separate EPROM listing describes one chip and provides a boot-time version-check procedure (hold `0`, `-` and `ENTER` while powering up). Treat that shortcut as seller-supplied operational guidance, not as a Yamaha service-manual verification procedure. A returned version screen would corroborate the installed instrument's software label, but it would still not replace a raw read, chip identity and SHA-256 verification.

Sources:
- Historical CS1X main-board listing (states OS EPROM not included): https://reverb.com/item/70047773-yamaha-cs1x-main-board-xr669
- Separate CS1X V1.05 EPROM listing (one EPROM; seller version-check guidance): https://reverb.com/item/70057367-yamaha-cs1x-v1-05-os-eprom

### Additional public EPROM-directory check — 2026-12-14

A current public EPROM catalogue maintained by Alex's Piano Service says it was updated 2026-05-30 and contains 435 ROM/EPROM files across several manufacturers. Its Yamaha section includes many unrelated instruments (for example RX5, RX11, SY35, SY55, SY77, SY85, SY99, TG-33, TG500, TX802, and others), but a direct search of the catalogue page returns no `CS1x` or `Yamaha CS1` entry. This is a separate directory-level negative check; it does not rule out an unindexed file, a differently named dump, or a private archive.

Source: [Alex's Piano Service — EPROM BINs](https://www.alexanderpeppe.com/eprom-bins/) (updated 2026-05-30; Yamaha catalogue excerpt and no-match result).

The directory provides a public contribution route, so a future verified CS1x IC15 read could be contributed after preserving the original raw file, device provenance and SHA-256. The existing project policy remains to store provenance and hashes, not redistribute Yamaha firmware bytes in this repository.

## Archived XR669 donor-board EPROM photo — 2026-12-14

A second, historical Reverb donor-board listing contains a useful physical image and an explicit seller claim that the OS EPROM was included:

- Listing: [Yamaha CS1X original main board XR669 DM EPROM BIOS XR72500](https://reverb.com/en-fr/item/78987049-yamaha-cs1x-original-main-board-full-working-part-xr669-dm-eprom-bios-xr72500).
- The seller description explicitly states "INCLUYED OS EPROM BIOS XR72500".
- The first listing photograph shows an installed socketed DIP device with a white label reading **"CS1X YAMAHA"** and a second line whose visible ending appears to be **"72500"**. The first characters are not sharp enough to transcribe reliably; this is not a verified photograph of the full `272AV***` top marking.
- The same photograph shows the board silkscreen approximately `XR669 A0272 DM YAMAHA`, linking the labelled OS device to a physical XR669-family board. The board image is an overview, not a close-up of the EPROM pins, package marking or IC15 reference designator.
- The listing is ended and the seller account is now removed. It is a historical evidence source, not a currently purchasable donor or a route to a verified dump.

This is stronger physical evidence than a generic board overview: it supports the existence of a replaceable, labelled CS1x OS device described by its seller as `XR72500`. It does **not** prove the device's raw internal data, exact EPROM component, byte count, full Yamaha part number, OS version or hash. The service manual still defines IC15 as `272AV*** / XR725C00`, 8 Mbit. Preserve the difference between the seller's abbreviated `XR72500` string and Yamaha's service-manual part number; do not silently normalize them.

Potential follow-up path is archival retrieval/contact with the previous board owner or another owner of an XR669 board whose OS EPROM is socketed. A read becomes useful to the project only after the physical device is identified and two stable 1-MiB reads are hashed with the existing `rom_audit.py --cs1x-chip main` profile.

Sources:
- [Reverb listing and seller's OS EPROM claim](https://reverb.com/en-fr/item/78987049-yamaha-cs1x-original-main-board-full-working-part-xr669-dm-eprom-bios-xr72500)
- [Listing image 1 — labelled chip and XR669 A0272 board](https://rvb-img.reverb.com/i/s--Lyu6BsmD--/quality=medium-low,height=800,width=800,fit=contain/ltd3hj6qvkcbmnhvsmaa.jpg)

## IC15 host-bus context from the DM sheet — 2026-12-14

The structured extraction of the original DM circuit sheet (printed p.62) places **IC15** in a separate block labelled `ROM`, distinct from the lower `WAVE ROW` block. The IC15 block is identified as an 8-Mbit ROM and shows CPU-side address labels `A0–A19`, data labels `D0–D15`, and control labels `RD` / `OE`. The H8/3002 CPU (IC11) is shown in the same central host-logic region.

This is useful for reading strategy, but it is **not a package pinout**: the `A` and `D` labels are circuit-net names around the ROM block, not IC15 physical terminal numbers. The service parts list remains the controlling evidence for physical designation `272AV*** / XR725C00` and 8-Mbit capacity (1 MiB). The extracted `D0–D15` host-bus labels do not, by themselves, prove whether the custom ROM is wired as a 16-bit word device, whether some bus lanes are multiplexed, or which physical ROM terminal corresponds to each net.

Therefore, when a physical IC15 is obtained, preserve the raw programmer read exactly as emitted, record the programmer's device/organization setting and byte-order mode, and compare repeated reads. Do not assume 8-bit versus 16-bit programming organization from the external CPU bus labels alone. If a transformed byte-lane or word-swapped copy is needed later, keep it separate from the untouched raw dump and record the transform.

The Wave Row `WA/WD` lines and the SWP00 `MA/MD` pins are a separate sound-sample memory path. Do not feed IC15 bytes into the SWP00 sample ROM set or treat its CPU-side `A/D` lines as Wave ROM address/data.

Source: Yamaha CS1x Service Manual, Circuit Diagram 1/2 (DM), printed p.62 / PDF p.52; structured extraction describes separate IC15 ROM block and IC20/IC21 Wave Row block: https://analogpolyphonic.com/public/files/yamaha-cs1x-service-manual.pdf#page=52

## New public firmware-dump request — 2026-12-14

A new Sequencer.de thread titled **Firmware für Yamaha CS1X** was started on 2026-12-13 (the page rendered as "Gestern" during the 2026-12-14 review). The author asks for any CS1x firmware dump and reports that the Synth EPROM Pack (DBWBP.COM), version dated 2025-07-16, had already been checked without finding a CS1x image. The author mentions V1.05 as a version they believe exists, but provides no binary, chip photograph, hash or Yamaha bulletin.

A reply states that the CS1x OS resides on a physical ROM/EPROM and is not updated through MIDI, SysEx or diskette. Treat this as a forum participant's statement, not as a formal Yamaha source. It is consistent with the service manual's separate physical IC15 Main ROM, but it is not evidence of the IC15 contents or version.

This new request is independent of the 2026-09-26 Gearspace thread. Neither currently provides a verified CS1x IC15 BIN/HEX. Keep the acquisition status unchanged: exact chip identity and capacity known from the service manual; binary and SHA-256 not found.

Source: https://www.sequencer.de/synthesizer/threads/firmware-fuer-yamaha-cs1x.179923/
