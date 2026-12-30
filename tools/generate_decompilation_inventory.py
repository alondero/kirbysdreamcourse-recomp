#!/usr/bin/env python3
"""Generate the Stage 0 whole-ROM inventory in recomp/symbols.toml.

The generator uses the pinned framework decoder for control-flow recovery and
the pinned Rust analyzer for width-exit facts. It writes metadata only: every
generated function remains non-emitting inventory evidence.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import re
import shutil
import subprocess
import sys
import tempfile
import tomllib
from collections import defaultdict
from dataclasses import dataclass, field
from pathlib import Path
from typing import Any

TARGET_SHA256 = "0f984dc5fe8293f75e3b8fad98b0cb564706d9b1e3902b56415aa399c2d4df2b"
BANK_SIZE = 0x8000
DEFAULT_PHYSICAL_BANKS = 0x20
KEY_RE = re.compile(r"([0-9A-Fa-f]{6}):M([01])X([01])")


@dataclass(frozen=True)
class Seed:
    pc24: int
    m: int
    x: int


@dataclass(frozen=True)
class Edge:
    source: Seed
    site: int
    target: Seed
    kind: str


@dataclass(frozen=True)
class StrideRunway:
    bank: int
    adc_pc: int
    pha_pc: int
    rts_pc: int
    base: int
    count: int
    first_target: int
    last_target: int

    @property
    def end(self) -> int:
        return self.base + self.count * 3


@dataclass
class Row:
    pc24: int
    variants: list[dict[str, Any]]
    ranges: list[tuple[int, int, frozenset[str]]]
    terminals: set[str]
    unresolved: set[str]
    caveats: set[str]
    entry_class: str
    evidence: set[str]
    runway: StrideRunway | None = None
    terminal_mnems: dict[int, str] = field(default_factory=dict)

    @property
    def size(self) -> int:
        return sum(end - start for start, end, _kinds in self.ranges)


def physical_bank(bank: int, physical_banks: int) -> int:
    return bank % physical_banks


def canonical_bank(bank: int, physical_banks: int) -> int:
    physical = physical_bank(bank, physical_banks)
    low = physical
    high = physical + 0x80
    if bank in (low, high):
        return bank
    return high


def canonical_pc24(pc24: int, physical_banks: int) -> int:
    bank = (pc24 >> 16) & 0xFF
    return (canonical_bank(bank, physical_banks) << 16) | (pc24 & 0xFFFF)


def _json_string(value: str) -> str:
    return json.dumps(value, ensure_ascii=False)


def _array(values: list[str] | tuple[str, ...]) -> str:
    return "[" + ", ".join(_json_string(v) for v in values) + "]"


def _merge_ranges(intervals: list[tuple[int, int, str]]) -> list[tuple[int, int, frozenset[str]]]:
    merged: list[list[Any]] = []
    for start, end, kind in sorted(intervals):
        if end <= start:
            continue
        if merged and (start < merged[-1][1] or (start == merged[-1][1] and merged[-1][2] == {kind})):
            if end > merged[-1][1]:
                merged[-1][1] = end
            merged[-1][2].add(kind)
        else:
            merged.append([start, end, {kind}])
    return [(start, end, frozenset(kinds)) for start, end, kinds in merged]


def _parse_manifest_key(text: str) -> tuple[int, int, int]:
    match = KEY_RE.fullmatch(text)
    if match is None:
        raise ValueError(f"unsupported manifest variant key {text!r}")
    return int(match.group(1), 16), int(match.group(2)), int(match.group(3))


def _import_framework(framework: Path):
    recompiler = framework / "recompiler"
    if not (recompiler / "v2" / "decoder.py").is_file():
        raise ValueError(f"pinned patched framework is not prepared at {framework}")
    sys.path.insert(0, str(recompiler))
    import snes65816  # type: ignore[import-not-found]
    import v2.decoder as decoder  # type: ignore[import-not-found]
    return snes65816, decoder


def _read_vectors(rom: bytes) -> dict[str, int]:
    # LoROM vectors are physically at $7FE0-$7FFF. The offsets below match the
    # native analyzer: emulation RESET at +$1C, native NMI at +$0A, IRQ +$0E.
    base = 0x7FE0

    def u16(offset: int) -> int:
        return rom[base + offset] | (rom[base + offset + 1] << 8)

    return {
        "I_RESET": u16(0x1C),
        "I_NMI": u16(0x0A),
        "I_IRQ": u16(0x0E),
    }


def _extract_edges(graph, snes65816, physical_banks: int) -> tuple[list[Edge], list[dict[str, Any]]]:
    edges: list[Edge] = []
    unresolved: list[dict[str, Any]] = []
    entry_seed = Seed(canonical_pc24(graph.entry.pc, physical_banks), graph.entry.m, graph.entry.x)
    for key, decoded in graph.insns.items():
        insn = decoded.insn
        bank = (insn.addr >> 16) & 0xFF
        source = entry_seed

        def add(target: int, kind: str) -> None:
            if not 0x8000 <= (target & 0xFFFF) <= 0xFFFF:
                return
            target_pc = canonical_pc24(target, physical_banks)
            edges.append(Edge(source, insn.addr, Seed(target_pc, key.m, key.x), kind))

        if insn.mnem == "JSR" and insn.mode == snes65816.ABS:
            add((bank << 16) | (insn.operand & 0xFFFF), "direct_call")
        elif insn.mnem == "JSL" and insn.mode == snes65816.LONG:
            add(insn.operand, "direct_call")
        elif insn.mnem == "JML" or (insn.mnem == "JMP" and insn.mode == snes65816.LONG):
            add(insn.operand, "direct_tail_call")
        for target in getattr(insn, "dispatch_entries", ()) or ():
            add(target, "static_dispatch_call" if insn.mnem == "JSR" else "static_dispatch")
    for item in graph.unresolved_indirects:
        unresolved.append(
            {
                "site": item.site_pc24,
                "mnem": item.mnem,
                "mode": item.mode,
                "operand": item.operand,
                "entry": item.function_entry_pc24,
            }
        )
    return edges, unresolved


def discover_seeds(rom: bytes, decoder, snes65816, physical_banks: int) -> tuple[dict[Seed, set[str]], list[Edge], list[dict[str, Any]]]:
    vectors = _read_vectors(rom)
    seeds: dict[Seed, set[str]] = {}

    def seed(pc24: int, m: int, x: int, evidence: str, *, architectural: bool = False) -> None:
        if not 0x8000 <= (pc24 & 0xFFFF) or (pc24 & 0xFFFF) in (0x0000, 0xFFFF):
            return
        canonical = pc24 if architectural else canonical_pc24(pc24, physical_banks)
        key = Seed(canonical, m, x)
        seeds.setdefault(key, set()).add(evidence)

    # RESET entry width is architecturally M=1,X=1 after the processor reset.
    seed(vectors["I_RESET"], 1, 1, "vector-table", architectural=True)
    # One interrupt-width variant is enough for entry discovery. The Rust
    # analyzer independently adds all four architectural interrupt variants.
    for name in ("I_NMI", "I_IRQ"):
        seed(vectors[name], 1, 1, "vector-table", architectural=True)

    # Sprite queue/layout ABI entries proven by the manual audit in
    # docs/sprite-emission-contract.md. They are not discoverable from direct
    # static edges alone: the clear and direct-expansion entries are reached
    # through computed/vectorized flow, and $8841 is an interior fallthrough
    # of the reset routine. Seed only the public boundaries; interior joins
    # such as $8C12 remain part of their owning control-flow body.
    for addr in (0x8841, 0x8AE1, 0x8A1A, 0x8A1E):
        seed(0x800000 | addr, 0, 0, "manual-review", architectural=True)
    # Viewport-culling draw callbacks and sprite producers proven by the
    # contract audit in docs/widescreen-sprites.md and
    # docs/sprite-emission-contract.md. These entries are stored as task or
    # actor callbacks rather than reached only through direct static edges.
    for addr in (0xE55A, 0xE55E, 0xE5A2, 0xE5A6, 0xE5E2, 0xE60B, 0xE635, 0x9E8E):
        seed(0x800000 | addr, 0, 0, "manual-review", architectural=True)
    seed(0x819661, 0, 0, "direct_call")

    processed: set[Seed] = set()
    all_edges: list[Edge] = []
    unresolved: list[dict[str, Any]] = []
    for _round in range(24):
        added = 0
        for key in sorted(seeds, key=lambda s: (s.pc24, s.m, s.x)):
            if key in processed:
                continue
            try:
                graph = decoder.decode_function(
                    rom,
                    (key.pc24 >> 16) & 0xFF,
                    key.pc24 & 0xFFFF,
                    key.m,
                    key.x,
                    max_insns=12000,
                    stop_on_unknown_callee_exit=False,
                )
            except Exception:
                processed.add(key)
                continue
            edges, sites = _extract_edges(graph, snes65816, physical_banks)
            all_edges.extend(edges)
            unresolved.extend(sites)
            for edge in edges:
                target = edge.target
                if target not in seeds:
                    seeds[target] = {edge.kind}
                    added += 1
                else:
                    seeds[target].add(edge.kind)
            processed.add(key)
        if not added:
            break
    return seeds, all_edges, unresolved


def detect_stride_runways(rom: bytes, physical_banks: int) -> list[StrideRunway]:
    """Detect validated ADC-immediate/PHA/RTS stride-three STA runways.

    The structural check is deliberately strict: at least four consecutive
    three-byte ``STA absolute`` slots must exist, and their store addresses
    must advance by four bytes per slot. This is a code-shape fact, not a
    guessed indirect target list.
    """
    hits: list[StrideRunway] = []
    seen: set[tuple[int, int]] = set()

    def offset(bank: int, addr: int) -> int:
        return physical_bank(bank, physical_banks) * BANK_SIZE + addr - 0x8000

    for bank in range(physical_banks):
        for pc in range(0x8000, 0xFFF0):
            off = offset(bank, pc)
            if off + 2 >= len(rom) or rom[off] != 0x69:  # ADC #imm16
                continue
            immediate = rom[off + 1] | (rom[off + 2] << 8)
            found = False
            for pha in range(pc + 3, min(pc + 13, 0x10000)):
                if rom[offset(bank, pha)] != 0x48:  # PHA
                    continue
                for rts in range(pha + 1, min(pha + 10, 0x10000)):
                    if rom[offset(bank, rts)] != 0x60:  # RTS
                        continue
                    base = (immediate + 1) & 0xFFFF  # RTS increments the pulled PC.
                    entries: list[tuple[int, int]] = []
                    first_store: int | None = None
                    for index in range(1024):
                        target = base + index * 3
                        if target + 2 > 0xFFFF:
                            break
                        target_off = offset(bank, target)
                        if target_off + 2 >= len(rom) or rom[target_off] != 0x8D:
                            break
                        store = rom[target_off + 1] | (rom[target_off + 2] << 8)
                        if first_store is None:
                            first_store = store
                        if store != ((first_store + index * 4) & 0xFFFF):
                            break
                        entries.append((target, store))
                    if len(entries) >= 4 and (bank, rts) not in seen:
                        seen.add((bank, rts))
                        canonical = bank + 0x80
                        hits.append(
                            StrideRunway(
                                bank=canonical,
                                adc_pc=(canonical << 16) | pc,
                                pha_pc=(canonical << 16) | pha,
                                rts_pc=(canonical << 16) | rts,
                                base=(canonical << 16) | base,
                                count=len(entries),
                                first_target=(canonical << 16) | entries[0][0],
                                last_target=(canonical << 16) | entries[-1][0],
                            )
                        )
                    found = True
                    break
                if found:
                    break
    return hits


def vector_roles(rom: bytes) -> dict[int, list[str]]:
    roles: dict[int, list[str]] = defaultdict(list)
    for name, addr in _read_vectors(rom).items():
        if 0x8000 <= addr and addr not in (0x0000, 0xFFFF):
            roles[addr].append(name)
    return dict(roles)


def function_name(pc24: int, roles: dict[int, list[str]]) -> str:
    bank = (pc24 >> 16) & 0xFF
    addr = pc24 & 0xFFFF
    if bank == 0 and addr in roles:
        for preferred in ("I_RESET", "I_NMI", "I_IRQ"):
            if preferred in roles[addr]:
                return preferred
    return f"KdcFn_{pc24:06X}"


def kept_names(path: Path | None, rows) -> dict[int, str]:
    """Names that the present inventory gives these addresses; tools/name_inventory.py put them there."""
    if path is None or not path.is_file():
        return {}
    table = tomllib.loads(path.read_text(encoding="utf-8-sig")).get("func", [])
    named = {row.get("bank", 0) << 16 | int(row["addr"], 16): row["name"] for row in table}
    return {pc: name for pc, name in named.items() if pc in rows}


def write_discovery_cfg(cfg_dir: Path, seeds: dict[Seed, set[str]], rom: bytes) -> None:
    roles = vector_roles(rom)
    by_bank: dict[int, set[int]] = defaultdict(set)
    for seed in seeds:
        by_bank[(seed.pc24 >> 16) & 0xFF].add(seed.pc24 & 0xFFFF)
    # Architectural vector entries must exist even if a vector points to a
    # bare RTI and therefore does not discover any outgoing control flow.
    for addr in roles:
        by_bank[0].add(addr)
    cfg_dir.mkdir(parents=True, exist_ok=True)
    for bank, addresses in sorted(by_bank.items()):
        lines = [f"bank = {bank:02x}"]
        if bank == 0:
            lines.append("auto_vectors")
        for addr in sorted(addresses):
            lines.append(f"func {function_name((bank << 16) | addr, roles)} {addr:04x}")
        (cfg_dir / f"bank{bank:02x}.cfg").write_text("\n".join(lines) + "\n", encoding="ascii")


def analyzer_path(framework: Path) -> Path:
    suffix = ".exe" if sys.platform == "win32" else ""
    return framework / "recompiler-rs" / "target" / "release" / f"snesrecomp-analyze{suffix}"


def ensure_analyzer(framework: Path) -> Path:
    binary = analyzer_path(framework)
    if binary.is_file():
        return binary
    cargo = shutil.which("cargo")
    if cargo is None:
        raise ValueError("cargo is required to build the native analyzer")
    subprocess.run(
        [cargo, "build", "--release", "--manifest-path", str(framework / "recompiler-rs" / "Cargo.toml")],
        check=True,
    )
    if not binary.is_file():
        raise ValueError(f"native analyzer build did not produce {binary}")
    return binary


def run_native_analyzer(rom_path: Path, cfg_dir: Path, roots: dict[Seed, set[str]], framework: Path, work: Path) -> dict[str, Any]:
    roots_path = work / "roots.txt"
    with roots_path.open("w", encoding="ascii") as stream:
        for seed in sorted(roots, key=lambda s: (s.pc24, s.m, s.x)):
            stream.write(f"{seed.pc24:06x}:{seed.m}:{seed.x}\n")
    manifest_path = work / "manifest.json"
    command = [
        str(ensure_analyzer(framework)),
        "--rom",
        str(rom_path),
        "--cfg-dir",
        str(cfg_dir),
        "--manifest",
        str(manifest_path),
        "--roots-file",
        str(roots_path),
        "--max-nodes",
        "200000",
    ]
    result = subprocess.run(command, text=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE, check=False)
    if result.returncode != 0:
        raise ValueError(f"native analyzer failed: {result.stderr or result.stdout}")
    return json.loads(manifest_path.read_text(encoding="utf-8"))


def _exit_fact_maps(manifest: dict[str, Any]) -> tuple[dict[tuple[int, int, int], tuple[int, int]], dict[tuple[int, int, int], list[tuple[int, int]]]]:
    exact: dict[tuple[int, int, int], tuple[int, int]] = {}
    for key, value in manifest.get("exit_modes", {}).items():
        exact[_parse_manifest_key(key)] = (int(value["m"]), int(value["x"]))
    mode_sets: dict[tuple[int, int, int], list[tuple[int, int]]] = {}
    for key, values in manifest.get("exit_mode_sets", {}).items():
        mode_sets[_parse_manifest_key(key)] = sorted((int(v["m"]), int(v["x"])) for v in values)
    return exact, mode_sets


def _entry_class(evidence: set[str]) -> str:
    if "vector-table" in evidence:
        return "vector"
    if any(v.startswith("static_dispatch") for v in evidence):
        return "dispatch-target"
    if "direct_tail_call" in evidence:
        return "direct-tail"
    if "direct_call" in evidence:
        return "direct-call"
    return "primary"


def build_rows(
    rom: bytes,
    manifest: dict[str, Any],
    decoder,
    seeds: dict[Seed, set[str]],
    physical_banks: int,
) -> dict[int, Row]:
    exact, mode_sets = _exit_fact_maps(manifest)
    nodes = manifest.get("nodes", {})
    variants_by_pc: dict[int, list[tuple[int, int, str, dict[str, Any]]]] = defaultdict(list)
    for key_text, node in nodes.items():
        pc, m, x = _parse_manifest_key(key_text)
        variants_by_pc[pc].append((m, x, key_text, node))

    siblings: dict[int, set[int]] = defaultdict(set)
    for pc in variants_by_pc:
        siblings[(pc >> 16) & 0xFF].add(pc & 0xFFFF)

    seed_evidence: dict[int, set[str]] = defaultdict(set)
    for seed, evidence in seeds.items():
        seed_evidence[seed.pc24].update(evidence)

    rows: dict[int, Row] = {}
    graph_cache: dict[tuple[int, int, int], Any] = {}

    def decode(pc: int, m: int, x: int):
        cache_key = (pc, m, x)
        if cache_key in graph_cache:
            return graph_cache[cache_key]
        bank = (pc >> 16) & 0xFF
        sibling_set = set(siblings.get(bank, ()))
        sibling_set.discard(pc & 0xFFFF)
        graph = decoder.decode_function(
            rom,
            bank,
            pc & 0xFFFF,
            m,
            x,
            max_insns=12000,
            callee_exit_mx=exact,
            callee_exit_mx_modes=mode_sets,
            sibling_entry_pcs=sibling_set,
            stop_on_unknown_callee_exit=True,
        )
        graph_cache[cache_key] = graph
        return graph

    def add_graph(row: Row, graph, node: dict[str, Any] | None, m: int, x: int) -> tuple[set[str], bool, list[tuple[int, int]]]:
        intervals: list[tuple[int, int, str]] = []
        terminals: set[str] = set()
        boundary_sites = {site for site, _target in graph.boundary_exits}
        seen_instruction_addresses: set[int] = set()
        for _key, decoded in graph.insns.items():
            insn = decoded.insn
            if insn.addr in seen_instruction_addresses:
                continue
            seen_instruction_addresses.add(insn.addr)
            if insn.addr in runway_sites:
                runway_widths[insn.addr].add((insn.m_flag, insn.x_flag))
            intervals.append((insn.addr, insn.addr + insn.length, "code"))
            if getattr(insn, "dispatch_entries", None):
                count = len(insn.dispatch_entries)
                entry_size = 3 if insn.dispatch_kind == "long" else 2
                table_bank = (insn.addr >> 16) & 0xFF
                table_start = (table_bank << 16) | ((insn.operand + insn.dispatch_index_bias) & 0xFFFF)
                intervals.append((table_start, table_start + count * entry_size, "dispatch-table"))
            if not decoded.successors or insn.addr in boundary_sites:
                terminals.add(insn.mnem)
                row.terminal_mnems[insn.addr] = insn.mnem
        if not terminals and graph.insns and all(
            any(successor in graph.insns for successor in decoded.successors)
            for decoded in graph.insns.values()
        ):
            terminals.add("INFINITE-LOOP")
            row.terminal_mnems[graph.entry.pc] = "INFINITE-LOOP"
        partial = bool(graph.unknown_callee_exit_sites)
        if node is not None:
            for reason in node.get("reasons", []):
                if (
                    reason == "truncated_call_continuation"
                    or reason == "unproven_callee_exit"
                    or reason.startswith("unproven_call_at_")
                ):
                    partial = True
        return terminals, partial, [(s, e, k) for s, e, k in intervals]

    all_runways = detect_stride_runways(rom, physical_banks)
    runway_sites = {runway.rts_pc for runway in all_runways}
    runway_widths: dict[int, set[tuple[int, int]]] = defaultdict(set)

    for pc in sorted(variants_by_pc):
        seed_facts = set(seed_evidence.get(pc, ()))
        evidence = {"native-analysis"}
        if "vector-table" in seed_facts:
            evidence.add("vector-table")
        row = Row(
            pc24=pc,
            variants=[],
            ranges=[],
            terminals=set(),
            unresolved=set(),
            caveats=set(),
            entry_class=_entry_class(set(seed_evidence.get(pc, ()))),
            evidence=evidence,
        )
        raw_intervals: list[tuple[int, int, str]] = []
        for m, x, key_text, node in sorted(variants_by_pc[pc]):
            graph = decode(pc, m, x)
            terminals, partial, intervals = add_graph(row, graph, node, m, x)
            raw_intervals.extend(intervals)
            row.terminals.update(terminals)
            row.caveats.update(str(v) for v in node.get("reasons", []))
            variant: dict[str, Any] = {"m": m, "x": x}
            fact_key = (pc, m, x)
            if fact_key in exact:
                variant["exit_m"], variant["exit_x"] = exact[fact_key]
            elif fact_key in mode_sets:
                variant["exit_modes"] = [f"m{em}x{ex}" for em, ex in mode_sets[fact_key]]
            variant_partial = partial
            for demand in node.get("demands", []):
                if demand.get("resolution") == "lle_dynamic" or demand.get("kind") in {"unresolved_indirect", "dynamic_dispatch"}:
                    variant_partial = True
                    detail = str(demand.get("detail", ""))
                    suffix = f":{detail}" if detail else ""
                    row.unresolved.add(f"{int(demand['site_pc24']):06x}:{demand.get('kind', 'indirect')}{suffix}")
            variant["boundary"] = "partial" if variant_partial else ("complete" if terminals else "unknown")
            row.variants.append(variant)
        row.ranges = _merge_ranges(raw_intervals)
        rows[pc] = row

    # A validated stride runway is a behavioral continuation of every entry
    # whose decoded control flow contains its PHA/RTS transfer. Extend those
    # rows through the runway slots and decode the post-runway tail at the
    # M/X widths observed when control reaches the computed RTS transfer.
    for runway in all_runways:
        owners = [
            row for row in rows.values()
            if any(start <= runway.pha_pc < end for start, end, _kinds in row.ranges)
        ]
        for row in owners:
            flattened: list[tuple[int, int, str]] = []
            for start, end, kinds in row.ranges:
                flattened.extend((start, end, kind) for kind in sorted(kinds))
            flattened.append((runway.base, runway.end, "runway"))
            tail_pc = runway.end
            try:
                transfer_widths = runway_widths.get(runway.rts_pc) or {(1, 1)}
                if len(transfer_widths) > 1:
                    row.caveats.add("runway_multiple_transfer_widths")
                for transfer_m, transfer_x in sorted(transfer_widths):
                    tail = decoder.decode_function(
                        rom,
                        (tail_pc >> 16) & 0xFF,
                        tail_pc & 0xFFFF,
                        transfer_m,
                        transfer_x,
                        max_insns=12000,
                        callee_exit_mx=exact,
                        callee_exit_mx_modes=mode_sets,
                        sibling_entry_pcs=set(siblings.get((tail_pc >> 16) & 0xFF, ())),
                        stop_on_unknown_callee_exit=True,
                    )
                    seen: set[int] = set()
                    boundary_sites = {site for site, _target in tail.boundary_exits}
                    for _key, decoded in tail.insns.items():
                        insn = decoded.insn
                        if insn.addr in seen:
                            continue
                        seen.add(insn.addr)
                        flattened.append((insn.addr, insn.addr + insn.length, "runway-tail"))
                        if not decoded.successors or insn.addr in boundary_sites:
                            row.terminals.add(insn.mnem)
                            row.terminal_mnems[insn.addr] = insn.mnem
            except Exception as exc:
                row.caveats.add(f"runway_tail_decode_failed:{type(exc).__name__}")
            row.terminal_mnems.pop(runway.rts_pc, None)
            row.terminals = set(row.terminal_mnems.values())
            row.ranges = _merge_ranges(flattened)
            row.runway = runway
            row.evidence.add("structural-pattern")
    return rows


def invert_static_callers(edges: list[Edge], names: dict[int, str]) -> dict[int, list[str]]:
    callers: dict[int, set[tuple[int, str]]] = defaultdict(set)
    for edge in edges:
        caller_name = names.get(edge.source.pc24)
        target_name = names.get(edge.target.pc24)
        if caller_name is None or target_name is None:
            continue
        callers[edge.target.pc24].add((edge.source.pc24, f"{caller_name}@{edge.site:06x}:{edge.kind}"))
    # By address, so that a new name moves nothing.
    return {pc: [text for _, text in sorted(values)] for pc, values in callers.items()}


def overlap_groups(rows: dict[int, Row], names: dict[int, str], physical_banks: int) -> list[dict[str, Any]]:
    by_physical: dict[int, list[Row]] = defaultdict(list)
    for row in rows.values():
        by_physical[physical_bank((row.pc24 >> 16) & 0xFF, physical_banks)].append(row)
    adjacent: dict[int, set[int]] = defaultdict(set)
    for functions in by_physical.values():
        ordered = sorted(functions, key=lambda row: row.pc24)
        for index, left in enumerate(ordered):
            for right in ordered[index + 1:]:
                hit = any(
                    ls < re and rs < le
                    for ls, le, _lk in left.ranges
                    for rs, re, _rk in right.ranges
                )
                if hit:
                    adjacent[left.pc24].add(right.pc24)
                    adjacent[right.pc24].add(left.pc24)
    groups: list[dict[str, Any]] = []
    seen: set[int] = set()
    for start in sorted(adjacent):
        if start in seen:
            continue
        stack = [start]
        seen.add(start)
        component: list[int] = []
        while stack:
            pc = stack.pop()
            component.append(pc)
            for other in adjacent[pc]:
                if other not in seen:
                    seen.add(other)
                    stack.append(other)
        component.sort()
        kind = "computed-runway" if any(rows[pc].runway is not None for pc in component) else "shared-control-flow"
        groups.append(
            {
                "kind": kind,
                "members": [names[pc] for pc in component],
                "note": "Connected overlapping control-flow entries; byte coverage is unioned, not double-counted.",
            }
        )
    return groups


def _variant_inline(variant: dict[str, Any]) -> str:
    parts = [f"m = {variant['m']}", f"x = {variant['x']}"]
    if "exit_m" in variant:
        parts.extend((f"exit_m = {variant['exit_m']}", f"exit_x = {variant['exit_x']}"))
    elif variant.get("exit_modes"):
        parts.append(f"exit_modes = {_array(variant['exit_modes'])}")
    parts.append(f"boundary = {_json_string(variant['boundary'])}")
    return "{ " + ", ".join(parts) + " }"


def _row_boundary(row: Row) -> str:
    order = {"unknown": 0, "partial": 1, "complete": 2}
    if not row.variants:
        return "unknown"
    return min((str(v.get("boundary", "unknown")) for v in row.variants), key=lambda b: order[b])


def _classification(row: Row) -> str:
    if row.size == 1 and row.terminals and row.terminals <= {"RTS", "RTL", "RTI"}:
        return "stub"
    if not row.terminals and row.unresolved:
        return "unresolved"
    return "code"


def render_inventory(
    rom_sha256: str,
    rom_size: int,
    physical_banks: int,
    rows: dict[int, Row],
    names: dict[int, str],
    callers: dict[int, list[str]],
    overlaps: list[dict[str, Any]],
    roles: dict[int, list[str]],
) -> str:
    lines: list[str] = [
        "# Stage 0 whole-ROM inventory for Kirby's Dream Course (USA).",
        "# Generated by tools/generate_decompilation_inventory.py; do not hand-edit generated metadata.",
        "# Ranges are half-open bank-local hexadecimal spans: start..end[:kind+kind].",
        "",
        "[inventory]",
        f"schema_version = 1",
        f"rom_sha256 = {_json_string(rom_sha256)}",
        f"rom_size = {rom_size}",
        'mapper = "fast_lorom"',
        f"physical_banks = {physical_banks}",
        "",
    ]
    for bank in range(physical_banks):
        lines.extend(
            [
                "[[inventory_bank]]",
                f"bank = 0x{bank:02x}",
                f"offset = 0x{bank * BANK_SIZE:06x}",
                f"size = 0x{BANK_SIZE:x}",
                f"mirror_banks = [0x{bank:02x}, 0x{bank + 0x80:02x}]",
                "",
            ]
        )
    for group in overlaps:
        lines.extend(
            [
                "[[inventory_overlap]]",
                f"kind = {_json_string(str(group['kind']))}",
                f"members = {_array(group['members'])}",
            ]
        )
        if group.get("note"):
            lines.append(f"note = {_json_string(str(group['note']))}")
        lines.append("")

    for pc in sorted(rows):
        row = rows[pc]
        name = names[pc]
        bank = (pc >> 16) & 0xFF
        addr = pc & 0xFFFF
        primary = row.variants[0]
        boundary = _row_boundary(row)
        range_texts = [
            f"{start & 0xFFFF:04x}..{end - (bank << 16):x}:{'+'.join(sorted(kinds))}"
            for start, end, kinds in row.ranges
        ]
        inventory_only = name != "I_NMI"
        lines.extend(
            [
                "[[func]]",
                f"name = {_json_string(name)}",
                f"addr = {_json_string(f'{addr:04x}')}",
                f"bank = 0x{bank:02x}",
                "emit = false",
                f"inventory = {'true' if inventory_only else 'false'}",
                f"size = {row.size}",
                f"ranges = {_array(range_texts)}",
                f"entry_m = {primary['m']}",
                f"entry_x = {primary['x']}",
            ]
        )
        exact_exits = {
            (v["exit_m"], v["exit_x"]) for v in row.variants if "exit_m" in v
        }
        if len(exact_exits) == 1 and all("exit_m" in v and "exit_x" in v for v in row.variants):
            exit_m, exit_x = next(iter(exact_exits))
            lines.extend((f"exit_m = {exit_m}", f"exit_x = {exit_x}"))
        lines.extend(
            [
                f"boundary = {_json_string(boundary)}",
                f"terminals = {_array(sorted(row.terminals))}",
                f"evidence = {_array(sorted(row.evidence))}",
                f"entry_class = {_json_string(row.entry_class)}",
                f"classification = {_json_string(_classification(row))}",
                "variants = [" + ", ".join(_variant_inline(v) for v in row.variants) + "]",
            ]
        )
        if callers.get(pc):
            lines.append(f"callers = {_array(callers[pc])}")
        if row.unresolved:
            lines.append(f"unresolved = {_array(sorted(row.unresolved))}")
        if row.caveats:
            lines.append(f"caveats = {_array(sorted(row.caveats))}")
        if row.runway is not None:
            runway = row.runway
            transfer = (
                "{ "
                + ", ".join(
                    [
                        'kind = "pha-rts-stride-runway"',
                        f"site = {_json_string(f'{runway.rts_pc & 0xFFFF:04x}')}",
                        f"base = {_json_string(f'{runway.base & 0xFFFF:04x}')}",
                        "stride = 3",
                        f"count = {runway.count}",
                        f"first_target = {_json_string(f'{runway.first_target & 0xFFFF:04x}')}",
                        f"last_target = {_json_string(f'{runway.last_target & 0xFFFF:04x}')}",
                    ]
                )
                + " }"
            )
            lines.append(f"computed_transfers = [{transfer}]")
        notes: list[str] = []
        if bank == 0 and addr in roles:
            vector_text = "/".join(roles[addr])
            notes.append(f"Interrupt vector entry: {vector_text}")
        if row.runway is not None:
            notes.append(
                f"Computed stride runway: {row.runway.count} validated three-byte STA slots"
            )
        if notes:
            lines.append(f"note = {_json_string('; '.join(notes))}")
        lines.append("")
    return "\n".join(lines).rstrip() + "\n"


def _declared_union(rows: dict[int, Row], physical_banks: int) -> int:
    total = 0
    for bank in range(physical_banks):
        intervals: list[tuple[int, int]] = []
        for row in rows.values():
            row_bank = (row.pc24 >> 16) & 0xFF
            if physical_bank(row_bank, physical_banks) != bank:
                continue
            intervals.extend((start & 0xFFFF, end - (row_bank << 16)) for start, end, _kinds in row.ranges)
        intervals.sort()
        cur: tuple[int, int] | None = None
        for start, end in intervals:
            if cur is None:
                cur = (start, end)
            elif start <= cur[1]:
                cur = (cur[0], max(cur[1], end))
            else:
                total += cur[1] - cur[0]
                cur = (start, end)
        if cur is not None:
            total += cur[1] - cur[0]
    return total


def generate(args: argparse.Namespace) -> tuple[str, dict[str, int]]:
    root = args.root.resolve()
    framework = (args.framework or root / "local" / "guarded-framework").resolve()
    rom = args.rom.read_bytes()
    expected_size = args.physical_banks * BANK_SIZE
    if len(rom) != expected_size:
        raise ValueError(f"ROM size is {len(rom):#x}, expected {expected_size:#x}")
    digest = hashlib.sha256(rom).hexdigest()
    if digest != args.expected_sha256.lower():
        raise ValueError(f"ROM SHA-256 is {digest}, expected {args.expected_sha256.lower()}")

    _snes65816, decoder = _import_framework(framework)
    seeds, edges, _unresolved = discover_seeds(rom, decoder, _snes65816, args.physical_banks)
    if not seeds:
        raise ValueError("static discovery found no function entries")
    with tempfile.TemporaryDirectory(prefix="kdc-inventory-") as tmp:
        work = Path(tmp)
        cfg_dir = work / "cfg"
        write_discovery_cfg(cfg_dir, seeds, rom)
        manifest = run_native_analyzer(args.rom, cfg_dir, seeds, framework, work)
        rows = build_rows(rom, manifest, decoder, seeds, args.physical_banks)
    roles = vector_roles(rom)
    names = {pc: function_name(pc, roles) for pc in rows} | kept_names(args.out, rows)
    if len(set(names.values())) != len(names):
        raise ValueError("generated function names are not unique")
    callers = invert_static_callers(edges, names)
    overlaps = overlap_groups(rows, names, args.physical_banks)
    text = render_inventory(
        digest,
        len(rom),
        args.physical_banks,
        rows,
        names,
        callers,
        overlaps,
        roles,
    )
    stats = {
        "functions": len(rows),
        "variants": sum(len(row.variants) for row in rows.values()),
        "declared_bytes": _declared_union(rows, args.physical_banks),
        "overlap_groups": len(overlaps),
        "unresolved": sum(len(row.unresolved) for row in rows.values()),
    }
    return text, stats


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=Path.cwd(), help="project root containing local/guarded-framework")
    parser.add_argument("--framework", type=Path, help="prepared patched framework checkout")
    parser.add_argument("--rom", type=Path, default=Path("Kirby's Dream Course (USA).sfc"))
    parser.add_argument("--out", type=Path, help="output symbols.toml path (default: ROOT/recomp/symbols.toml)")
    parser.add_argument("--expected-sha256", default=TARGET_SHA256)
    parser.add_argument("--physical-banks", type=int, default=DEFAULT_PHYSICAL_BANKS)
    parser.add_argument("--check", action="store_true", help="verify the output is already up to date without writing it")
    args = parser.parse_args(argv)
    if args.out is None:
        args.out = args.root / "recomp" / "symbols.toml"
    try:
        text, stats = generate(args)
        if args.check:
            if not args.out.is_file():
                raise ValueError(f"{args.out} does not exist")
            current = args.out.read_text(encoding="utf-8")
            if current != text:
                raise ValueError(f"{args.out} is not up to date")
            print(
                "inventory generation up to date: "
                f"{stats['functions']} functions, {stats['variants']} width variants, "
                f"{stats['declared_bytes']:,} union bytes"
            )
            return 0
        args.out.parent.mkdir(parents=True, exist_ok=True)
        args.out.write_text(text, encoding="utf-8", newline="\n")
        print(
            "inventory generated: "
            f"{stats['functions']} functions, {stats['variants']} width variants, "
            f"{stats['declared_bytes']:,} union bytes, "
            f"{stats['overlap_groups']} overlap groups, "
            f"{stats['unresolved']} unresolved transfers"
        )
    except (OSError, ValueError, subprocess.CalledProcessError) as exc:
        print(f"inventory generation error: {exc}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
