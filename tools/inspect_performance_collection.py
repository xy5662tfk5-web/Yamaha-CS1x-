#!/usr/bin/env python3
"""Batch-inspect individual CS1x Performance SysEx files with cs1x_inspect.

Successful reports are written as .txt files so the raw 41-byte layer analyzer
can process them. Invalid wrappers, truncated transfers and unrelated MIDI/SysEx
files are recorded in the JSON manifest and do not abort the collection scan.
"""
from __future__ import annotations

import argparse
import hashlib
from collections import Counter
import json
import pathlib
import subprocess
import tempfile
from typing import Any

VALID_EXTENSIONS = {".syx", ".sx"}
MAX_FILE_BYTES = 1024 * 1024


def candidate_files(root: pathlib.Path) -> list[pathlib.Path]:
    if not root.exists():
        raise FileNotFoundError(f"Performance collection directory does not exist: {root}")
    if not root.is_dir():
        raise NotADirectoryError(f"Performance collection path is not a directory: {root}")
    return sorted(
        path for path in root.rglob("*")
        if path.is_file() and path.suffix.lower() in VALID_EXTENSIONS
    )


def is_successful_inspection(returncode: int, stdout: str) -> bool:
    if returncode != 0:
        return False
    return (
        "parameter_decode=valid" in stdout
        or ("bank_records=" in stdout and "complete=yes" in stdout)
    )


def is_structurally_decoded_unverified(stdout: str) -> bool:
    # --allow-invalid-checksums still runs the semantic decoder; only records
    # with a successful parameter_decode line are kept in the unverified set.
    return "parameter_decode=valid" in stdout


def normalize_crlf_expansion_candidate(data: bytes) -> tuple[bytes, list[dict[str, int]]] | None:
    """Create a diagnostic-only copy with LF removed after CR inside packet data.

    The original bytes are never changed. The candidate is returned only when
    every F0...F7 packet is complete and its post-normalization length exactly
    matches the packet's declared data-byte count. Checksums are deliberately
    left untouched and must remain marked unverified.
    """
    messages: list[bytes] = []
    position = 0
    while position < len(data):
        start = data.find(bytes([0xF0]), position)
        if start < 0:
            if position != len(data):
                return None
            break
        if start != position:
            return None
        end = data.find(bytes([0xF7]), start + 1)
        if end < 0:
            return None
        messages.append(data[start:end + 1])
        position = end + 1

    if len(messages) != 7:
        return None

    normalized_messages: list[bytes] = []
    removed_ranges: list[dict[str, int]] = []
    offset = 0
    for packet_index, message in enumerate(messages):
        if len(message) < 12 or message[0] != 0xF0 or message[-1] != 0xF7:
            return None
        packet = bytearray(message)
        i = 9
        while i < len(packet) - 2:
            if packet[i] == 0x0D and packet[i + 1] == 0x0A:
                removed_ranges.append({
                    "packet": packet_index,
                    "original_offset": offset + i + 1,
                })
                del packet[i + 1]
            i += 1
        if len(packet) != packet[5] + 11:
            return None
        normalized_messages.append(bytes(packet))
        offset += len(message)

    if not removed_ranges:
        return None
    return b"".join(normalized_messages), removed_ranges


def checksum_diagnostics(data: bytes) -> dict[str, Any]:
    """Report per-packet Yamaha checksum results without mutating the stream."""
    messages: list[bytes] = []
    position = 0
    while position < len(data):
        start = data.find(bytes([0xF0]), position)
        if start < 0:
            if position != len(data):
                return {
                    "message_count": len(messages),
                    "framing_complete": False,
                    "checksum_valid_packets": [],
                    "checksum_invalid_packets": [],
                    "all_checksums_valid": False,
                }
            break
        if start != position:
            return {
                "message_count": len(messages),
                "framing_complete": False,
                "checksum_valid_packets": [],
                "checksum_invalid_packets": [],
                "all_checksums_valid": False,
            }
        end = data.find(bytes([0xF7]), start + 1)
        if end < 0:
            return {
                "message_count": len(messages),
                "framing_complete": False,
                "checksum_valid_packets": [],
                "checksum_invalid_packets": [],
                "all_checksums_valid": False,
            }
        messages.append(data[start:end + 1])
        position = end + 1

    valid_packets: list[int] = []
    invalid_packets: list[int] = []
    for index, message in enumerate(messages):
        if len(message) >= 12 and (sum(message[5:-1]) & 0x7F) == 0:
            valid_packets.append(index)
        else:
            invalid_packets.append(index)
    return {
        "message_count": len(messages),
        "framing_complete": True,
        "checksum_valid_packets": valid_packets,
        "checksum_invalid_packets": invalid_packets,
        "all_checksums_valid": bool(messages) and not invalid_packets,
    }


def normalize_cs1x_alternate_framing_candidate(
    data: bytes,
) -> tuple[bytes, dict[str, Any]] | None:
    """Restore the observed CS1Xtreme 0x64...0x2F packet wrapper in a copy.

    The candidate is accepted only when exactly seven packets have the CS1x
    edit-buffer data-count sequence 0x2E, 0x17, 0x09, 0x29 x 4, each packet
    has the same Yamaha/model header, and every packet ends at its declared
    count boundary. A single trailing NUL is recorded as a derived-copy transformation, not assumed to be padding;
    no other trailing bytes are tolerated.
    """
    expected_counts = [0x2E, 0x17, 0x09, 0x29, 0x29, 0x29, 0x29]
    output = bytearray()
    marker_replacements: list[dict[str, int]] = []
    position = 0

    for packet_index, expected_count in enumerate(expected_counts):
        if position + 9 > len(data) or data[position] != 0x64:
            return None
        if data[position + 1:position + 5] != bytes([0x43, 0x00, 0x4B, 0x00]):
            return None
        count = data[position + 5]
        if count != expected_count:
            return None
        packet_length = count + 11
        end = position + packet_length
        if end > len(data) or data[end - 1] != 0x2F:
            return None

        packet = bytearray(data[position:end])
        marker_replacements.append({
            "packet": packet_index,
            "start_offset": position,
            "original_start": 0x64,
            "replacement_start": 0xF0,
            "end_offset": end - 1,
            "original_end": 0x2F,
            "replacement_end": 0xF7,
        })
        packet[0] = 0xF0
        packet[-1] = 0xF7
        output.extend(packet)
        position = end

    trailing = data[position:]
    if trailing not in (b"", b"\x00"):
        return None
    return bytes(output), {
        "marker_replacements": marker_replacements,
        "removed_terminal_nul_bytes": len(trailing),
    }


def diagnose_syx_bytes(data: bytes) -> dict[str, Any]:
    """Describe packet framing/checksum/address issues without changing the file."""
    messages: list[bytes] = []
    non_sysex_prefix_bytes = 0
    non_sysex_ranges: list[dict[str, int]] = []
    position = 0
    while position < len(data):
        start = data.find(bytes([0xF0]), position)
        if start < 0:
            if position < len(data):
                non_sysex_ranges.append({"start": position, "end_exclusive": len(data)})
                non_sysex_prefix_bytes += len(data) - position
            break
        if start > position:
            non_sysex_ranges.append({"start": position, "end_exclusive": start})
            non_sysex_prefix_bytes += start - position
        end = data.find(bytes([0xF7]), start + 1)
        if end < 0:
            non_sysex_ranges.append({"start": start, "end_exclusive": len(data)})
            break
        messages.append(data[start:end + 1])
        position = end + 1

    checksum_invalid = []
    length_mismatches = []
    crlf_candidate = normalize_crlf_expansion_candidate(data)
    alternate_framing_candidate = normalize_cs1x_alternate_framing_candidate(data)
    command_summary = []
    headers = [m for m in messages if len(m) > 8 and m[5] == 0x2e]
    slot_mismatches = []
    for index, message in enumerate(messages):
        command = message[5] if len(message) > 5 else None
        page = message[6] if len(message) > 6 else None
        middle = message[7] if len(message) > 7 else None
        count = message[5] if len(message) > 5 else None
        command_summary.append({
            "packet": index,
            "command_or_count": command,
            "address_high": page,
            "address_middle": middle,
            "length_bytes": len(message),
        })
        if count is not None and len(message) != count + 11:
            length_mismatches.append({
                "packet": index,
                "declared_data_bytes": count,
                "actual_packet_bytes": len(message),
                "expected_packet_bytes": count + 11,
            })
        if len(message) >= 12 and (sum(message[5:-1]) & 0x7f) != 0:
            checksum_invalid.append(index)

    if headers:
        header = headers[0]
        page, slot = header[6], header[7]
        for index, message in enumerate(messages):
            if len(message) < 9:
                continue
            command = message[5]
            if page == 0x70:
                if command in (0x15, 0x17, 0x09) and message[7] != slot:
                    slot_mismatches.append({
                        "packet": index,
                        "kind": "common-block",
                        "expected_slot": slot,
                        "actual_slot": message[7],
                    })
                elif command == 0x29 and message[7] != slot:
                    slot_mismatches.append({
                        "packet": index,
                        "kind": "layer-block",
                        "expected_slot": slot,
                        "actual_slot": message[7],
                    })

    if alternate_framing_candidate is not None:
        classification = "alternate-framing-marker-pair"
    elif not messages:
        classification = "no-complete-sysex-framing"
    elif len(messages) == 3 and [m[5] for m in messages if len(m) > 5][:1] == [0x2e]:
        classification = "common-blocks-only-no-layer-packets"
    elif slot_mismatches:
        classification = "performance-slot-address-mismatch"
    elif non_sysex_prefix_bytes:
        classification = "non-sysex-prefix-or-interleaved-bytes"
    elif length_mismatches and crlf_candidate is not None:
        classification = "crlf-expanded-packet-length"
    elif length_mismatches:
        classification = "packet-length-vs-declared-count-mismatch"
    elif checksum_invalid:
        classification = "checksum-invalid"
    elif len(messages) != 7:
        classification = "unexpected-packet-count"
    else:
        classification = "other-performance-parse-rejection"

    return {
        "classification": classification,
        "message_count": len(messages),
        "non_sysex_byte_count": non_sysex_prefix_bytes,
        "non_sysex_ranges": non_sysex_ranges[:8],
        "first_16_bytes_hex": data[:16].hex(),
        "checksum_invalid_packets": checksum_invalid,
        "packet_length_mismatches": length_mismatches,
        "crlf_expansion_candidate": crlf_candidate is not None,
        "crlf_expansion_removed_bytes": len(crlf_candidate[1]) if crlf_candidate else 0,
        "alternate_framing_candidate": alternate_framing_candidate is not None,
        "alternate_framing_marker_replacements": (
            len(alternate_framing_candidate[1]["marker_replacements"])
            if alternate_framing_candidate else 0
        ),
        "alternate_framing_removed_terminal_nul_bytes": (
            alternate_framing_candidate[1]["removed_terminal_nul_bytes"]
            if alternate_framing_candidate else 0
        ),
        "slot_mismatches": slot_mismatches,
        "packet_headers": command_summary,
    }


def inspect_collection(
    inspector: pathlib.Path,
    input_root: pathlib.Path,
    output_root: pathlib.Path,
    *,
    timeout_seconds: int = 20,
) -> dict[str, Any]:
    if not inspector.is_file():
        raise FileNotFoundError(f"cs1x_inspect executable not found: {inspector}")

    files = candidate_files(input_root)
    if not files:
        raise ValueError(f"No .syx/.sx files found under {input_root}")

    output_root.mkdir(parents=True, exist_ok=True)
    results: list[dict[str, Any]] = []
    valid_files = 0
    valid_banks = 0
    unverified_files = 0
    unverified_performances = 0
    unverified_banks = 0
    crlf_recovery_candidates = 0
    crlf_checksum_valid_recoveries = 0
    alternate_framing_candidates = 0
    alternate_framing_checksum_valid_recoveries = 0
    invalid_files = 0
    skipped_large = 0

    for source in files:
        relative = source.relative_to(input_root)
        size = source.stat().st_size
        if size > MAX_FILE_BYTES:
            skipped_large += 1
            results.append({
                "file": str(relative),
                "status": "skipped",
                "reason": f"file exceeds {MAX_FILE_BYTES} byte inspection limit",
                "size_bytes": size,
            })
            continue

        try:
            completed = subprocess.run(
                [str(inspector), str(source)],
                check=False,
                capture_output=True,
                text=True,
                encoding="utf-8",
                errors="replace",
                timeout=timeout_seconds,
            )
        except subprocess.TimeoutExpired:
            invalid_files += 1
            results.append({
                "file": str(relative),
                "status": "invalid",
                "reason": f"inspector timed out after {timeout_seconds}s",
                "size_bytes": size,
            })
            continue
        except OSError as exc:
            invalid_files += 1
            results.append({
                "file": str(relative),
                "status": "invalid",
                "reason": str(exc),
                "size_bytes": size,
            })
            continue

        stdout = completed.stdout or ""
        stderr = completed.stderr or ""
        if is_successful_inspection(completed.returncode, stdout):
            destination = output_root / "verified" / relative.with_suffix(".txt")
            destination.parent.mkdir(parents=True, exist_ok=True)
            destination.write_text(stdout, encoding="utf-8")
            is_bank = "bank_records=" in stdout
            valid_files += 1
            valid_banks += int(is_bank)
            results.append({
                "file": str(relative),
                "status": "valid-bank" if is_bank else "valid-performance",
                "checksum_status": "valid",
                "output": str(destination),
                "size_bytes": size,
            })
            continue

        # Preserve structurally valid but bad-checksum files in a separate
        # tree. This is an analysis-only path: never mix it with verified data.
        try:
            fallback = subprocess.run(
                [str(inspector), str(source), "--allow-invalid-checksums"],
                check=False,
                capture_output=True,
                text=True,
                encoding="utf-8",
                errors="replace",
                timeout=timeout_seconds,
            )
        except (subprocess.TimeoutExpired, OSError) as exc:
            fallback = None
            fallback_error = str(exc)
        else:
            fallback_error = ""
        fallback_stdout = (fallback.stdout or "") if fallback is not None else ""
        if fallback is not None and is_structurally_decoded_unverified(fallback_stdout):
            destination = output_root / "unverified" / relative.with_suffix(".txt")
            destination.parent.mkdir(parents=True, exist_ok=True)
            destination.write_text(fallback_stdout, encoding="utf-8")
            is_bank = "bank_records=" in fallback_stdout
            unverified_files += 1
            unverified_banks += int(is_bank)
            unverified_performances += int(not is_bank)
            results.append({
                "file": str(relative),
                "status": "unverified-bank" if is_bank else "unverified-performance",
                "checksum_status": "invalid-or-missing",
                "output": str(destination),
                "size_bytes": size,
                "strict_returncode": completed.returncode,
                "fallback_returncode": fallback.returncode,
            })
        else:
            message = (fallback_error or
                       ((fallback.stderr or "").strip() if fallback is not None else "") or
                       stderr.strip() or stdout.strip() or
                       f"cs1x_inspect exit code {completed.returncode}")
            try:
                original_bytes = source.read_bytes()
                source_sha256 = hashlib.sha256(original_bytes).hexdigest()
                structure = diagnose_syx_bytes(original_bytes)
            except OSError as read_error:
                original_bytes = b""
                source_sha256 = None
                structure = {"classification": "file-read-error", "reason": str(read_error)}

            candidate = normalize_crlf_expansion_candidate(original_bytes)
            candidate_info = None
            if candidate is not None:
                candidate_bytes, removed_ranges = candidate
                candidate_checksums = checksum_diagnostics(candidate_bytes)
                strict_candidate_run = None
                fallback_candidate_run = None
                candidate_error = ""
                try:
                    with tempfile.NamedTemporaryFile(
                        mode="wb", suffix=source.suffix, dir=output_root, delete=False
                    ) as temporary:
                        temporary.write(candidate_bytes)
                        temporary_path = pathlib.Path(temporary.name)
                    try:
                        strict_candidate_run = subprocess.run(
                            [str(inspector), str(temporary_path)],
                            check=False,
                            capture_output=True,
                            text=True,
                            encoding="utf-8",
                            errors="replace",
                            timeout=timeout_seconds,
                        )
                        if not is_successful_inspection(
                            strict_candidate_run.returncode,
                            strict_candidate_run.stdout or "",
                        ):
                            fallback_candidate_run = subprocess.run(
                                [str(inspector), str(temporary_path), "--allow-invalid-checksums"],
                                check=False,
                                capture_output=True,
                                text=True,
                                encoding="utf-8",
                                errors="replace",
                                timeout=timeout_seconds,
                            )
                    finally:
                        temporary_path.unlink(missing_ok=True)
                except (OSError, subprocess.TimeoutExpired) as exc:
                    strict_candidate_run = None
                    fallback_candidate_run = None
                    candidate_error = str(exc)

                strict_candidate_stdout = (
                    strict_candidate_run.stdout or ""
                    if strict_candidate_run is not None else ""
                )
                fallback_candidate_stdout = (
                    fallback_candidate_run.stdout or ""
                    if fallback_candidate_run is not None else ""
                )
                if (
                    candidate_checksums["all_checksums_valid"]
                    and strict_candidate_run is not None
                    and is_successful_inspection(
                        strict_candidate_run.returncode, strict_candidate_stdout
                    )
                ):
                    destination = output_root / "crlf_recovery_checksum_valid" / relative
                    destination.parent.mkdir(parents=True, exist_ok=True)
                    destination.write_bytes(candidate_bytes)
                    report_destination = destination.with_suffix(".txt")
                    report_destination.write_text(strict_candidate_stdout, encoding="utf-8")
                    crlf_recovery_candidates += 1
                    crlf_checksum_valid_recoveries += 1
                    candidate_info = {
                        "status": "derived-crlf-checksum-valid",
                        "transformation": "removed LF after CR within packet payload; packet checksum bytes were not changed",
                        "removed_bytes": len(removed_ranges),
                        "removed_ranges": removed_ranges,
                        "checksum_diagnostics": candidate_checksums,
                        "source_sha256": source_sha256,
                        "candidate_sha256": hashlib.sha256(candidate_bytes).hexdigest(),
                        "strict_returncode": strict_candidate_run.returncode,
                        "candidate_file": str(destination),
                        "inspection_report": str(report_destination),
                        "warning": "Derived copy only; the transformed stream passes the strict parser and packet checksums, but the original bytes remain unchanged and the LF-removal hypothesis still requires independent source confirmation.",
                    }
                elif (
                    fallback_candidate_run is not None
                    and is_structurally_decoded_unverified(fallback_candidate_stdout)
                ):
                    destination = output_root / "crlf_recovery_candidates" / relative
                    destination.parent.mkdir(parents=True, exist_ok=True)
                    destination.write_bytes(candidate_bytes)
                    report_destination = destination.with_suffix(".txt")
                    report_destination.write_text(fallback_candidate_stdout, encoding="utf-8")
                    crlf_recovery_candidates += 1
                    candidate_info = {
                        "status": "candidate-semantic-decoded-checksum-unverified",
                        "transformation": "removed LF after CR within packet payload; original checksum bytes retained",
                        "removed_bytes": len(removed_ranges),
                        "removed_ranges": removed_ranges,
                        "checksum_diagnostics": candidate_checksums,
                        "source_sha256": source_sha256,
                        "candidate_sha256": hashlib.sha256(candidate_bytes).hexdigest(),
                        "strict_returncode": (
                            strict_candidate_run.returncode
                            if strict_candidate_run is not None else None
                        ),
                        "fallback_returncode": fallback_candidate_run.returncode,
                        "candidate_file": str(destination),
                        "inspection_report": str(report_destination),
                        "warning": "Derived copy only; semantic decoding succeeds only with checksum bypassed. One or more packet checksums remain invalid, so this is not a verified Performance.",
                    }
                else:
                    candidate_info = {
                        "status": "candidate-not-accepted",
                        "transformation": "removed LF after CR within packet payload",
                        "removed_bytes": len(removed_ranges),
                        "removed_ranges": removed_ranges,
                        "checksum_diagnostics": candidate_checksums,
                        "source_sha256": source_sha256,
                        "candidate_sha256": hashlib.sha256(candidate_bytes).hexdigest(),
                        "strict_returncode": (
                            strict_candidate_run.returncode
                            if strict_candidate_run is not None else None
                        ),
                        "fallback_returncode": (
                            fallback_candidate_run.returncode
                            if fallback_candidate_run is not None else None
                        ),
                        "error": candidate_error or None,
                        "warning": "Derived candidate did not pass strict validation or the checksum-bypassed semantic decoder; original bytes remain unchanged.",
                    }

            alternate_info = None
            if candidate is None:
                alternate = normalize_cs1x_alternate_framing_candidate(original_bytes)
                if alternate is not None:
                    alternate_bytes, alternate_transform = alternate
                    alternate_checksums = checksum_diagnostics(alternate_bytes)
                    strict_alternate_run = None
                    fallback_alternate_run = None
                    alternate_error = ""
                    try:
                        with tempfile.NamedTemporaryFile(
                            mode="wb", suffix=source.suffix, dir=output_root, delete=False
                        ) as temporary:
                            temporary.write(alternate_bytes)
                            temporary_path = pathlib.Path(temporary.name)
                        try:
                            strict_alternate_run = subprocess.run(
                                [str(inspector), str(temporary_path)],
                                check=False,
                                capture_output=True,
                                text=True,
                                encoding="utf-8",
                                errors="replace",
                                timeout=timeout_seconds,
                            )
                            if not (
                                alternate_checksums["all_checksums_valid"]
                                and is_successful_inspection(
                                    strict_alternate_run.returncode,
                                    strict_alternate_run.stdout or "",
                                )
                            ):
                                fallback_alternate_run = subprocess.run(
                                    [str(inspector), str(temporary_path), "--allow-invalid-checksums"],
                                    check=False,
                                    capture_output=True,
                                    text=True,
                                    encoding="utf-8",
                                    errors="replace",
                                    timeout=timeout_seconds,
                                )
                        finally:
                            temporary_path.unlink(missing_ok=True)
                    except (OSError, subprocess.TimeoutExpired) as exc:
                        strict_alternate_run = None
                        fallback_alternate_run = None
                        alternate_error = str(exc)

                    strict_alternate_stdout = (
                        strict_alternate_run.stdout or ""
                        if strict_alternate_run is not None else ""
                    )
                    fallback_alternate_stdout = (
                        fallback_alternate_run.stdout or ""
                        if fallback_alternate_run is not None else ""
                    )
                    strict_alternate_valid = (
                        alternate_checksums["all_checksums_valid"]
                        and strict_alternate_run is not None
                        and is_successful_inspection(
                            strict_alternate_run.returncode, strict_alternate_stdout
                        )
                    )
                    if strict_alternate_valid:
                        destination = output_root / "alternate_framing_checksum_valid" / relative
                        destination.parent.mkdir(parents=True, exist_ok=True)
                        destination.write_bytes(alternate_bytes)
                        report_destination = destination.with_suffix(".txt")
                        report_destination.write_text(strict_alternate_stdout, encoding="utf-8")
                        alternate_framing_candidates += 1
                        alternate_framing_checksum_valid_recoveries += 1
                        alternate_info = {
                            "status": "derived-alternate-framing-checksum-valid",
                            "transformation": "replaced seven 0x64/0x2F packet boundary pairs with 0xF0/0xF7",
                            **alternate_transform,
                            "checksum_diagnostics": alternate_checksums,
                            "source_sha256": source_sha256,
                            "candidate_sha256": hashlib.sha256(alternate_bytes).hexdigest(),
                            "strict_returncode": strict_alternate_run.returncode,
                            "candidate_file": str(destination),
                            "inspection_report": str(report_destination),
                            "warning": "Derived copy only; all seven packet checksums and the strict parser pass, but the original alternate-framing source remains unchanged.",
                        }
                    elif (
                        fallback_alternate_run is not None
                        and is_structurally_decoded_unverified(fallback_alternate_stdout)
                    ):
                        destination = output_root / "alternate_framing_candidates" / relative
                        destination.parent.mkdir(parents=True, exist_ok=True)
                        destination.write_bytes(alternate_bytes)
                        report_destination = destination.with_suffix(".txt")
                        report_destination.write_text(fallback_alternate_stdout, encoding="utf-8")
                        alternate_framing_candidates += 1
                        alternate_info = {
                            "status": "candidate-alternate-framing-semantic-decoded-checksum-unverified",
                            "transformation": "replaced seven 0x64/0x2F packet boundary pairs with 0xF0/0xF7",
                            **alternate_transform,
                            "checksum_diagnostics": alternate_checksums,
                            "source_sha256": source_sha256,
                            "candidate_sha256": hashlib.sha256(alternate_bytes).hexdigest(),
                            "strict_returncode": (
                                strict_alternate_run.returncode
                                if strict_alternate_run is not None else None
                            ),
                            "fallback_returncode": fallback_alternate_run.returncode,
                            "candidate_file": str(destination),
                            "inspection_report": str(report_destination),
                            "warning": "Derived copy only; semantic decoding succeeds only with checksum bypassed. One or more packet checksums remain invalid.",
                        }
                    else:
                        alternate_info = {
                            "status": "candidate-not-accepted",
                            "transformation": "replaced seven 0x64/0x2F packet boundary pairs with 0xF0/0xF7",
                            **alternate_transform,
                            "checksum_diagnostics": alternate_checksums,
                            "source_sha256": source_sha256,
                            "candidate_sha256": hashlib.sha256(alternate_bytes).hexdigest(),
                            "strict_returncode": (
                                strict_alternate_run.returncode
                                if strict_alternate_run is not None else None
                            ),
                            "fallback_returncode": (
                                fallback_alternate_run.returncode
                                if fallback_alternate_run is not None else None
                            ),
                            "error": alternate_error or None,
                            "warning": "Derived candidate did not pass strict validation or checksum-bypassed semantic decoding.",
                        }


            invalid_files += 1
            results.append({
                "file": str(relative),
                "status": "invalid",
                "reason": message[-1200:],
                "structure": structure,
                "source_sha256": source_sha256,
                "crlf_recovery": candidate_info,
                "alternate_framing_recovery": alternate_info,
                "size_bytes": size,
                "returncode": completed.returncode,
                "fallback_returncode": fallback.returncode if fallback is not None else None,
            })

    invalid_classifications = Counter(
        item.get("structure", {}).get("classification", "no-structure-diagnostic")
        for item in results
        if item.get("status") == "invalid"
    )

    return {
        "input_root": str(input_root),
        "inspector": str(inspector),
        "candidate_files": len(files),
        "valid_files": valid_files,
        "valid_performance_files": valid_files - valid_banks,
        "valid_bank_files": valid_banks,
        "unverified_files": unverified_files,
        "unverified_performance_files": unverified_performances,
        "unverified_bank_files": unverified_banks,
        "crlf_recovery_candidates": crlf_recovery_candidates,
        "crlf_checksum_valid_recoveries": crlf_checksum_valid_recoveries,
        "alternate_framing_candidates": alternate_framing_candidates,
        "alternate_framing_checksum_valid_recoveries": alternate_framing_checksum_valid_recoveries,
        "invalid_files": invalid_files,
        "skipped_large_files": skipped_large,
        "invalid_classifications": dict(invalid_classifications),
        "successful_reports_written": valid_files,
        "unverified_reports_written": unverified_files,
        "results": results,
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--inspector", required=True, type=pathlib.Path,
                        help="built cs1x_inspect executable")
    parser.add_argument("--input", required=True, type=pathlib.Path,
                        help="root of the extracted Performance .syx/.sx collection")
    parser.add_argument("--out", required=True, type=pathlib.Path,
                        help="directory for successful text inspection reports")
    parser.add_argument("--json", required=True, type=pathlib.Path,
                        help="JSON manifest of valid/invalid files")
    parser.add_argument("--timeout", type=int, default=20,
                        help="per-file inspector timeout in seconds")
    args = parser.parse_args()

    try:
        report = inspect_collection(
            args.inspector, args.input, args.out, timeout_seconds=args.timeout
        )
    except (OSError, ValueError, NotADirectoryError) as exc:
        parser.error(str(exc))

    args.json.parent.mkdir(parents=True, exist_ok=True)
    args.json.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(json.dumps({
        key: report[key] for key in (
            "candidate_files", "valid_files", "valid_performance_files",
            "valid_bank_files", "unverified_files", "unverified_performance_files",
            "unverified_bank_files", "crlf_recovery_candidates", "crlf_checksum_valid_recoveries",
            "alternate_framing_candidates", "alternate_framing_checksum_valid_recoveries",
            "invalid_files", "skipped_large_files",
            "invalid_classifications",
        )
    }, indent=2))
    return 0 if report["valid_files"] > 0 else 1


if __name__ == "__main__":
    raise SystemExit(main())
