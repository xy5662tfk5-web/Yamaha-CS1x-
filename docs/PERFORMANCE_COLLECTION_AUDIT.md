# Full CS1x Performance Collection Audit

## Source collection

The CI workflow extracts the CS1x Editor Performance library and scans all .syx / .sx files with the repository's cs1x_inspect executable.

The scan preserves source files unchanged. A strict pass requires the current parser's exact seven-packet Performance or complete 128-slot bank structure and valid Yamaha checksums. A second, explicitly unverified pass uses the --allow-invalid-checksums option; it is only accepted if the full semantic decoder still reports parameter_decode=valid.

## Collection counts

Snapshot: CI run 46570234212 (before the additional aggregate count field was added; the same per-file diagnostic logic was already active).

| Classification | Files | Treatment |
|---|---:|---|
| Checksum-valid individual Performances | 878 | Stored under verified/ |
| Checksum-valid Performance banks | 16 | Stored under verified/ |
| Structurally decoded, checksum-invalid/missing | 74 | Stored separately under unverified/ |
| Not semantically decoded | 27 | Kept in manifest with structural reason |
| Too large / skipped | 0 | — |
| **Total candidate files** | **995** | — |

The unverified set is not mixed into the verified reports. It is available for exploratory comparison only, because a failed checksum means the bytes cannot be treated as authoritative. Eleven checksum-valid alternate-framing derivatives are also kept separately; they are not included in the 894 original files.

## Diagnostic categories for the 27 rejected files

The categories below are mutually exclusive in the current diagnostic precedence. Checksum-invalid packet indices and packet-length details are also retained separately in the JSON manifest.

| Structural classification | Files | Observed reason |
|---|---:|---|
| alternate-framing-marker-pair | 12 | Seven CS1x edit-buffer packets use 0x64 at each start and 0x2F at each end. Replacing those boundary bytes in a derived copy restores standard F0…F7 framing; 11 pass all seven checksums and the strict parser. |
| crlf-expanded-packet-length | 12 | Seven packet boundaries are complete; one LF follows a CR inside a packet payload. Removing that LF in a derived copy restores the declared packet length, but none of the 12 candidates passes all seven checksums. |
| performance-slot-address-mismatch | 2 | The Performance header slot differs from one or more common/layer packet address bytes. |
| common-blocks-only-no-layer-packets | 1 | Only the three common blocks are present; all four layer parameter blocks are absent. |
| **Total** | **27** | — |

### Examples of each category

- Alternate framing marker pair: CS1Xtreme/Bros.syx, Jarre.syx, ambirak.syx, amtrance.syx, crybass.syx, cs01dist.syx, drbitch.syx, filtsek.syx, foggyday.syx, magchoir.syx, strange.syx, wigglinx.syx.
- CRLF-expanded packet length: CS1Xtreme/Churchor.syx, Hammond.syx, Hammond2.syx, bubblens.syx, cookkit.syx, goa2.syx, jarre1.syx, newsquid.syx, reverse.syx, strdrops.syx, underwrl.syx, xfiles.syx.
- Slot mismatch: Ete 2.2/CO_EuroKit.SYX and Ete 2.3/PD_MW 2 Pad.SYX.
- Common-only: Extra_Perf/LD_UniLead.SYX.

### CRLF-derived candidate validation

Snapshot: CI run [46620639669](https://github.com/xy5662tfk5-web/Yamaha-CS1x-/actions/runs/46620501033). The inspector builds a separate candidate by removing LF only when it immediately follows CR inside one of the seven packet payloads and the resulting packet length matches the declared byte count. The original source file is never changed.

All 12 derived candidates passed the checksum-bypassed semantic decoder, but none passed all seven packet checksums:

| Post-normalization checksum result | Files | Candidate files |
|---|---:|---|
| 0 of 7 packets valid | 3 | Churchor, Hammond, Hammond2 |
| 6 of 7 packets valid | 7 | bubblens, goa2, newsquid, reverse, strdrops, underwrl, xfiles |
| 5 of 7 packets valid | 2 | cookkit, jarre1 |
| **7 of 7 packets valid** | **0** | **No candidate** |

The current inspector now runs the strict C++ parser first. It writes a derivative under `crlf_recovery_checksum_valid/` only when the strict parse succeeds **and** the independent packet-checksum audit says all checksums are valid. Candidates that decode only with `--allow-invalid-checksums` remain under `crlf_recovery_candidates/` with their per-packet checksum results. The manifest records the source SHA-256, derived-candidate SHA-256 and each removed byte offset so the source and transformed copy remain independently identifiable. In the current snapshot, `crlf_checksum_valid_recoveries` is zero. No transformed copy is merged into the verified Performance set.

A CRLF pattern is a recovery hypothesis, not provenance proof: the original `0D 0A` pair could in principle be legitimate data, and a derived candidate must remain distinguishable from the source file.

### Alternate-framing candidate validation

Snapshot: CI run [46623702186](https://github.com/xy5662tfk5-web/Yamaha-CS1x-/actions/runs/46621998856). These 12 files are not random binary data: each has the exact seven-packet CS1x edit-buffer count sequence `2E, 17, 09, 29, 29, 29, 29`, the Yamaha/model header `43 00 4B 00`, and repeated boundary markers `0x64` / `0x2F` instead of standard SysEx `F0` / `F7`.

The inspector creates a separate candidate by replacing only those 14 packet-boundary bytes. Eleven files (Bros, Jarre, ambirak, amtrance, cs01dist, drbitch, filtsek, foggyday, magchoir, strange and wigglinx) become exactly 319 bytes, pass all seven Yamaha checksums, and pass the strict C++ Performance parser. They are written to `alternate_framing_checksum_valid/`; original files remain untouched.

`crybass.syx` is different: it has one trailing `00` after the seven packets. The derived copy records removal of that byte but all seven packet checksums remain invalid, so it is kept only under `alternate_framing_candidates/` and is not promoted.

The 11 strict candidates add 44 decoded layer rows, 44 unique 41-byte payloads and 42 unique Bank/Program selectors. The automated exact comparison covers 11,704 reference layer rows (5,064 unique payloads): three candidate payloads are byte-identical to layers in the existing `Preset_Perf/FX_Omnivor` Performance, while the other 41 are new to the verified layer set. Thirty-eight of the 42 selectors already occur in verified data; four are new: XG Bank 0 programs 96 (`amtrance`) and 127 (`strange`), Bank 1 program 54 (`magchoir`), and Bank 40 program 53 (`Jarre`). The last now resolves to `ChoirStr` from the official Data List; Bank 1 program 54 remains valid but unnamed. The workflow calculates and writes these matches and new selectors to `layer_parameter_distribution_alternate_framing.json` and `.md`; the derived set is not folded into original verified/unverified source counts.

## Raw parameter coverage

The expanded collection and TD01 material currently produce:

| Dataset | Layer rows | Unique 41-byte payloads | Bank/Program selectors |
|---|---:|---:|---:|
| Verified Performance collection | 11,704 | 5,064 | 1,835 |
| Checksum-unverified but decoded collection | 296 | 274 | 167 |
| Alternate-framing checksum-valid derived set (separate) | 44 | 44 | 42 |
| Combined CI analysis including TD01 material | 13,048 | 5,348 | 1,846 |

These rows include duplicated/overlapping records from individual files, banks and TD01 fixtures; they are not independent physical measurements. The raw layer analyzer groups the 41-byte Data List block by byte offset and by Bank MSB/LSB/Program Change. It does not infer parameter scaling or SWP00 register curves.

## Reproduction and artifacts

- Successful full collection + alternate-framing recovery workflow: https://github.com/xy5662tfk5-web/Yamaha-CS1x-/actions/runs/46621998856
- Raw structural diagnostics are included in td01-review/performance-collection-manifest.json in that run's artifact.
- The current branch aggregates invalid classifications and CRLF candidate checksum diagnostics in the top-level manifest; every rejected source remains byte-for-byte unchanged.
- Re-run via the GitHub Actions workflow after updating the extracted archive or the inspector.

## Interpretation boundary

1. The 74 checksum-unverified files are useful to explore, but their bytes are not considered verified factory data.
2. The 12 files with 0x64/0x2F alternate packet markers are transformed only in separate copies. Eleven copies pass strict checksum validation; crybass remains unverified after a recorded trailing-NUL removal. The original bytes and SHA-256 hashes are preserved.
3. Slot-index mismatches are not normalized automatically; the expected/actual addresses remain in the manifest.
4. The common-only file is a partial Performance, not a complete four-layer voice definition.
5. No file in this audit has been converted to SWP00 envelope/filter/LFO values. It is a source-quality and raw-parameter coverage report only.


## Follow-up: exact same-name duplicate recovery

The initial CRLF-derived-candidate check found 12 files with failing packet checksums. A stricter cross-reference pass now compares them against checksum-valid same-name .syx files elsewhere in the uploaded archive. Nine files (bubblens, cookkit, goa2, jarre1, newsquid, reverse, strdrops, underwrl, xfiles) are recovered by 11 exact payload substitutions from 0x0D to 0x0A. Each reconstructed stream passes the seven-packet CS1x edit-buffer structure and every Yamaha checksum; its SHA-256 is identical to the chosen valid reference. The duplicate copies in allpatch/ and Planet Groove/ agree. The other three (Churchor, Hammond, Hammond2) remain unresolved and are not modified.

The reproducible implementation is tools/recover_cs1x_crlf_duplicates.py, with three unit tests. It writes only to crlf_recovered_checksum_valid/, never overwrites an input file, and rejects any candidate whose only supported change is not proven by a checksum-valid reference. See CRLF_PERFORMANCE_RECOVERY.md.


## Full 128-slot bank inventory (December 2026 archive export)

The December 4, 2026 uploaded-asset review separately enumerated every full bank source. It found **12 complete 128-slot banks (1,536 slot occurrences)**, with **1,316 unique Performance record contents by SHA-256** across those banks. This is a source-archive count, not a count of independent factory presets or of playable emulator programs.

| Source bank | Origin | Slots |
|---|---|---:|
| CS1x_Extra.syx | Performances.zip / EASYSOUNDS | 128 |
| PowerGenerator.syx | Performances.zip / EASYSOUNDS | 128 |
| LondonCD.syx | Performances.zip / EASYSOUNDS | 128 |
| TutorialPFM.syx | Performances.zip / EASYSOUNDS | 128 |
| EquiDance.syx | Performances.zip / EASYSOUNDS | 128 |
| UniversalCollection.syx | Performances.zip / EASYSOUNDS | 128 |
| AnalogPower.syx | Performances.zip / EASYSOUNDS | 128 |
| Emty_Bank.syx | Performances.zip / EASYSOUNDS | 128 |
| Extra.bank | CS1x Editor archive | 128 |
| Preset.bank | CS1x Editor archive | 128 |
| User.bank | CS1x Editor archive | 128 |
| default.bank | CS1x Editor archive | 128 |

The same archive report found 880 checksum-valid individual seven-packet SysEx files in Performances.zip and 27 checksum-valid individual files in the CS1x Editor archive. The export tool deduplicates individual records by SHA-256 while preserving all source paths in the manifest. Some records also occur inside one or more 128-slot banks; these are not additive preset counts.

The reproducible exporter is:

```sh
python3 tools/export_cs1x_performance_library.py \
  --asset-review build/asset-review \
  --output build/td01-review/CS1x-Performance-Library-Verified.zip
```

It verifies each source file's SHA-256 against the asset report, requires complete ordered 128-slot banks with zero recorded checksum failures, copies source bytes unchanged, and writes a slot/name/hash manifest. GitHub Actions publishes the resulting ZIP as `CS1x-Performance-Library-Verified`.

**Runtime boundary:** the AU still loads one `performance.syx` as the active edit buffer. The new library archive is a verified source catalogue, not yet a runtime-switchable factory bank. Selecting a Performance can only produce its intended voice when the loaded runtime bundle also contains matching AWM2 zones, sample records, bus mapping and SWP00 voice-control data for every active layer. The archive contains none of those missing Wave ROM assets.
