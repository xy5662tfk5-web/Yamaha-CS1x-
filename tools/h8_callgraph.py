#!/usr/bin/env python3
"""Expand direct H8 call references from a ROM entry using the H8 disassembler.

Static only: follows direct in-ROM calls, not computed calls or runtime state.
"""
from __future__ import annotations
import argparse, collections, hashlib, json, pathlib, re, subprocess, sys
from dataclasses import dataclass
from typing import Iterable

CALL_RE = re.compile(r"xref:\s*call\s+0x([0-9a-f]{1,6})", re.I)
INSN_RE = re.compile(r"^([0-9A-F]{6}):\s+(.+)$")
SWP_BASE_RE = re.compile(r"(?:#H'400000\b|H'400000:24|0x400000\b|0x4007ff\b)", re.I)

@dataclass
class FunctionResult:
    entry: int
    text: str
    calls: list[int]
    has_swp_base_literal: bool
    instruction_count: int
    error: str | None = None

def parse_direct_calls(text: str, rom_size: int = 512 * 1024) -> list[int]:
    calls = {int(m.group(1), 16) for m in CALL_RE.finditer(text)}
    return sorted(x for x in calls if 0 <= x < rom_size and not (x & 1))

def instruction_count(text: str) -> int:
    return sum(bool(INSN_RE.match(line)) for line in text.splitlines())

def run_one(disassembler: pathlib.Path, firmware: pathlib.Path, entry: int,
            timeout: float = 90.0) -> FunctionResult:
    try:
        p = subprocess.run([str(disassembler), "--firmware", str(firmware),
                            "--entry", hex(entry)], capture_output=True,
                           text=True, timeout=timeout, check=False)
    except subprocess.TimeoutExpired:
        return FunctionResult(entry, "", [], False, 0, f"timeout after {timeout:g}s")
    except OSError as exc:
        return FunctionResult(entry, "", [], False, 0, str(exc))
    if p.returncode:
        return FunctionResult(entry, "", [], False, 0,
                              p.stderr.strip() or f"exit {p.returncode}")
    return FunctionResult(entry, p.stdout, parse_direct_calls(p.stdout),
                          bool(SWP_BASE_RE.search(p.stdout)), instruction_count(p.stdout))

def expand_call_graph(disassembler: pathlib.Path, firmware: pathlib.Path,
                      entry: int = 0x8C7A, max_functions: int = 10000,
                      timeout: float = 90.0):
    if not disassembler.is_file():
        raise FileNotFoundError(f"disassembler not found: {disassembler}")
    if not firmware.is_file():
        raise FileNotFoundError(f"firmware not found: {firmware}")
    if entry < 0 or entry >= 512 * 1024 or entry & 1:
        raise ValueError("entry must be even and inside the 512-KiB ROM")
    if max_functions < 1:
        raise ValueError("max_functions must be at least 1")
    queue = collections.deque([entry])
    queued, seen = {entry}, set()
    results, callers = [], collections.defaultdict(set)
    while queue and len(seen) < max_functions:
        address = queue.popleft()
        queued.discard(address)
        if address in seen:
            continue
        seen.add(address)
        result = run_one(disassembler, firmware, address, timeout)
        results.append(result)
        if result.error:
            continue
        for target in result.calls:
            callers[target].add(address)
            if target not in seen and target not in queued:
                queue.append(target)
                queued.add(target)
    return sorted(results, key=lambda x: x.entry), callers, bool(queue)

def create_summary(results: Iterable[FunctionResult], callers: dict[int, set[int]],
                   firmware: pathlib.Path, entry: int, max_functions: int,
                   limit_reached: bool = False) -> dict:
    items = list(results)
    decoded = [x for x in items if not x.error]
    failed = [x for x in items if x.error]
    return {
        "analysis": "static H8 direct-call expansion; not a dynamic execution trace",
        "firmware": str(firmware),
        "firmware_sha256": hashlib.sha256(firmware.read_bytes()).hexdigest(),
        "entry": f"0x{entry:06X}", "max_functions": max_functions,
        "function_limit_reached": limit_reached,
        "attempted_functions": len(items), "decoded_functions": len(decoded),
        "failed_functions": {f"0x{x.entry:06X}": x.error for x in failed},
        "total_instruction_lines": sum(x.instruction_count for x in decoded),
        "functions_with_direct_calls": sum(bool(x.calls) for x in decoded),
        "functions_with_swp_base_literal": [
            f"0x{x.entry:06X}" for x in decoded if x.has_swp_base_literal
        ],
        "entries": [{
            "entry": f"0x{x.entry:06X}",
            "caller_count": len(callers.get(x.entry, set())),
            "callers": [f"0x{c:06X}" for c in sorted(callers.get(x.entry, set()))],
            "instruction_count": x.instruction_count,
            "direct_calls": [f"0x{t:06X}" for t in x.calls],
            "swp_base_literal": x.has_swp_base_literal, "error": x.error
        } for x in items]
    }

def render_assembly(results: Iterable[FunctionResult], entry: int) -> str:
    items = list(results)
    decoded = [x for x in items if not x.error]
    failed = [x for x in items if x.error]
    out = ["; H8 direct-call expansion",
           "; Static CFG listings; only direct in-ROM calls are followed.",
           "; Computed calls and runtime state are not resolved.",
           f"; Root entry: 0x{entry:06X}",
           f"; Attempted: {len(items)}, decoded: {len(decoded)}, failed: {len(failed)}", ""]
    for x in decoded:
        out.extend([f"; ===== FUNCTION ENTRY 0x{x.entry:06X} =====", x.text, ""])
    if failed:
        out.append("; ===== FUNCTIONS NOT DECODED =====")
        out.extend(f"; 0x{x.entry:06X}: {x.error}" for x in failed)
    return "\n".join(out) + "\n"

def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--disassembler", type=pathlib.Path, required=True)
    ap.add_argument("--firmware", type=pathlib.Path, required=True)
    ap.add_argument("--entry", type=lambda x: int(x, 0), default=0x8C7A)
    ap.add_argument("--max-functions", type=int, default=10000)
    ap.add_argument("--timeout", type=float, default=90.0)
    ap.add_argument("--assembly", type=pathlib.Path)
    ap.add_argument("--summary", type=pathlib.Path)
    args = ap.parse_args(argv)
    try:
        results, callers, limit = expand_call_graph(
            args.disassembler, args.firmware, args.entry, args.max_functions, args.timeout)
        summary = create_summary(results, callers, args.firmware, args.entry,
                                 args.max_functions, limit)
        assembly = render_assembly(results, args.entry)
        if args.assembly:
            args.assembly.parent.mkdir(parents=True, exist_ok=True)
            args.assembly.write_text(assembly, encoding="utf-8")
        elif not args.summary:
            sys.stdout.write(assembly)
        if args.summary:
            args.summary.parent.mkdir(parents=True, exist_ok=True)
            args.summary.write_text(json.dumps(summary, indent=2) + "\n", encoding="utf-8")
        print(json.dumps({k: v for k, v in summary.items() if k != "entries"}, indent=2),
              file=sys.stderr if args.assembly or args.summary else sys.stdout)
        return 0
    except (OSError, ValueError, subprocess.SubprocessError) as exc:
        ap.error(str(exc))
        return 2

if __name__ == "__main__":
    raise SystemExit(main())
