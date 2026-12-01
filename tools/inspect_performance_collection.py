#!/usr/bin/env python3
"""Batch-inspect individual CS1x Performance SysEx files with cs1x_inspect.

Successful reports are written as .txt files so the raw 41-byte layer analyzer
can process them. Invalid wrappers, truncated transfers and unrelated MIDI/SysEx
files are recorded in the JSON manifest and do not abort the collection scan.
"""
from __future__ import annotations

import argparse
import json
import pathlib
import subprocess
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
            destination = output_root / relative.with_suffix(".txt")
            destination.parent.mkdir(parents=True, exist_ok=True)
            destination.write_text(stdout, encoding="utf-8")
            is_bank = "bank_records=" in stdout
            valid_files += 1
            valid_banks += int(is_bank)
            results.append({
                "file": str(relative),
                "status": "valid-bank" if is_bank else "valid-performance",
                "output": str(destination),
                "size_bytes": size,
            })
        else:
            invalid_files += 1
            message = (stderr.strip() or stdout.strip() or
                       f"cs1x_inspect exit code {completed.returncode}")
            results.append({
                "file": str(relative),
                "status": "invalid",
                "reason": message[-1200:],
                "size_bytes": size,
                "returncode": completed.returncode,
            })

    return {
        "input_root": str(input_root),
        "inspector": str(inspector),
        "candidate_files": len(files),
        "valid_files": valid_files,
        "valid_performance_files": valid_files - valid_banks,
        "valid_bank_files": valid_banks,
        "invalid_files": invalid_files,
        "skipped_large_files": skipped_large,
        "successful_reports_written": valid_files,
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
            "valid_bank_files", "invalid_files", "skipped_large_files",
        )
    }, indent=2))
    return 0 if report["valid_files"] > 0 else 1


if __name__ == "__main__":
    raise SystemExit(main())
