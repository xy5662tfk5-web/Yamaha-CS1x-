# CS1x CR-to-LF duplicate recovery

The CI collection contains 12 CRLF-derived candidates in CS1Xtreme. A byte-for-byte cross-check against checksum-valid same-name SysEx copies elsewhere in the uploaded archive proves that 9 of 12 can be reconstructed.

Nine reconstructed files: BUBBLENS (1 byte), COOKKIT (2), GOA2 (1), JARRE1 (2), NEWSQUID (1), REVERSE (1), STRDROPS (1), UNDERWRL (1), XFILES (1). There are 11 substitutions total. In every case, only payload bytes 0x0D become 0x0A; packet framing, headers, byte counts, addresses, checksums and end markers match the reference. All seven checksums pass after reconstruction, and the recovered SHA-256 equals the valid reference SHA-256. Independent copies in allpatch and Planet Groove agree.

Churchor.syx, Hammond.syx and Hammond2.syx remain unresolved because no checksum-valid same-name reference with matching framing exists. They are preserved without modification. The tool never guesses a byte from checksum arithmetic alone.

The reproducible implementation is tools/recover_cs1x_crlf_duplicates.py. It writes only to a separate derived directory, preserves source inputs, records each changed offset and stores candidate/reference/recovered SHA-256 hashes. Three unit tests cover exact single/multiple-byte recovery, refusal to guess without a valid reference, and source preservation.
