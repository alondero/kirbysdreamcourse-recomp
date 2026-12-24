#!/usr/bin/env python3
"""Generate the deterministic HTML decompilation progress report.

Reads ``decompilation.toml``, the configured symbol table (either the SNES
``[[func]]`` layout in ``recomp/symbols.toml`` or the portable ``[[section]]``
layout shared with ``automobililamborghini-recomp``), and any configured
recompiler config / ``recomp/bank*.cfg`` files.

Usage:
    python tools/build_decompilation_progress.py
    python tools/build_decompilation_progress.py --check
    python tools/build_decompilation_progress.py --root <path> [--check]
"""

from __future__ import annotations

import argparse
import html
import re
import sys
import tomllib
from dataclasses import dataclass, field
from pathlib import Path

from decompilation_inventory import parse_symbols as parse_inventory_symbols
from decompilation_inventory import physical_bank as inventory_physical_bank

SCHEMA_VERSION = 1
VALID_STATUSES = ("behavioral", "matching")
REQUIRED_REPLACEMENT_FIELDS = (
    "symbol",
    "label",
    "unit",
    "status",
    "source",
    "documentation",
    "verification",
)
OPTIONAL_REPLACEMENT_FIELDS = ("absorbs", "notes")
ENTRY_HOOK_RE = re.compile(r"^\s*entry_hook\s+([0-9a-fA-F]+)\s+(\S+)")
# The general table, and two that it registers as groups.
RECOVERED_ENTRIES = ("src/recovered_entries.c", "src/decomp_special_floors.c",
                     "src/decomp_aim_controls.c")
CODE_COVERAGE = "recomp/code_coverage.toml"
CODE_TIERS = ("maintained", "lifted", "interpreted")
RECOVERED_ENTRY_RE = re.compile(r"^    (?:\{ |X\()0x[0-9a-f]{6},", re.MULTILINE)


@dataclass(frozen=True)
class SymbolEntry:
    name: str
    section: str
    address: int
    size: int | None
    emit: bool | None = None
    inventory: bool = False
    note: str = ""
    bank: int | None = None
    ranges: tuple[tuple[int, int], ...] = ()


@dataclass(frozen=True)
class SectionInfo:
    name: str
    rom: int | None
    vram: int | None
    size: int | None


@dataclass(frozen=True)
class ReplacementEntry:
    symbol: str
    label: str
    unit: str
    status: str
    source: str
    documentation: str
    verification: str
    absorbs: tuple[str, ...] = ()
    notes: str = ""


@dataclass(frozen=True)
class EntryHook:
    config: str
    bank: int | None
    addr: str
    handler: str


@dataclass
class Metrics:
    total_declared_entries: int
    absorbed_entries: int
    independent_entries: int
    replacement_entries: int
    behavioral_entries: int
    matching_entries: int
    stub_entries: int
    ignored_entries: int
    bytes_bounded: bool
    declared_bytes: int
    covered_bytes: int
    matched_bytes: int
    overlapping_bytes: int
    mixed_source_bytes: int
    unclassified_bytes: int | None
    section_total_bytes: int | None
    observer_hooks: list[EntryHook] = field(default_factory=list)
    recovered_entries: int = 0
    # {tier: {bank: (instructions, bytes)}} from recomp/code_coverage.toml
    code_tiers: dict[str, dict[str, tuple[int, int]]] = field(default_factory=dict)


@dataclass
class LoadedProject:
    name: str
    target: str
    method: str
    symbols_path: str
    recompile_config_path: str
    documentation_path: str
    report_output: str
    report_title: str
    sections: list[SectionInfo]
    symbols: list[SymbolEntry]
    replacements: list[ReplacementEntry]
    stubs: set[str]
    ignored: set[str]
    observer_hooks: list[EntryHook]
    metrics: Metrics


def _require_str(mapping: dict, key: str, context: str) -> str:
    value = mapping.get(key)
    if not isinstance(value, str) or not value.strip():
        raise ValueError(f"{context}: field '{key}' must be a non-empty string")
    return value.strip()


def _require_int_or_hex(value: object, context: str) -> int:
    if isinstance(value, int) and not isinstance(value, bool):
        return value
    if isinstance(value, str):
        return int(value.strip().lstrip("$"), 16)
    raise ValueError(f"{context}: expected integer or hex string, got {value!r}")


def _union_length(intervals: list[tuple[int, int]]) -> int:
    if not intervals:
        return 0
    sorted_iv = sorted((start, end) for start, end in intervals if end > start)
    if not sorted_iv:
        return 0
    total = 0
    cur_start, cur_end = sorted_iv[0]
    for start, end in sorted_iv[1:]:
        if start <= cur_end:
            if end > cur_end:
                cur_end = end
        else:
            total += cur_end - cur_start
            cur_start, cur_end = start, end
    total += cur_end - cur_start
    return total


def _overlap_length(intervals: list[tuple[int, int]]) -> int:
    """Return total byte count covered by 2 or more intervals."""
    events: list[tuple[int, int]] = []
    for start, end in intervals:
        if end > start:
            events.append((start, 1))
            events.append((end, -1))
    if not events:
        return 0
    events.sort()
    depth = 0
    prev_pos = events[0][0]
    overlap = 0
    for pos, delta in events:
        if depth >= 2 and pos > prev_pos:
            overlap += pos - prev_pos
        depth += delta
        prev_pos = pos
    return overlap


def _symbol_intervals(sym: SymbolEntry) -> list[tuple[int, int]]:
    if sym.ranges:
        return list(sym.ranges)
    if sym.size is None:
        return []
    return [(sym.address, sym.address + sym.size)]


def _intersection_length(
    a_intervals: list[tuple[int, int]], b_intervals: list[tuple[int, int]]
) -> int:
    if not a_intervals or not b_intervals:
        return 0
    a_merged = _merge_intervals(a_intervals)
    b_merged = _merge_intervals(b_intervals)
    i = j = total = 0
    while i < len(a_merged) and j < len(b_merged):
        lo = max(a_merged[i][0], b_merged[j][0])
        hi = min(a_merged[i][1], b_merged[j][1])
        if hi > lo:
            total += hi - lo
        if a_merged[i][1] < b_merged[j][1]:
            i += 1
        else:
            j += 1
    return total


def _merge_intervals(intervals: list[tuple[int, int]]) -> list[tuple[int, int]]:
    valid = sorted((s, e) for s, e in intervals if e > s)
    if not valid:
        return []
    merged = [valid[0]]
    for start, end in valid[1:]:
        prev_s, prev_e = merged[-1]
        if start <= prev_e:
            merged[-1] = (prev_s, max(prev_e, end))
        else:
            merged.append((start, end))
    return merged


def _parse_symbols(path: Path) -> tuple[list[SectionInfo], list[SymbolEntry]]:
    with path.open("rb") as fh:
        data = tomllib.load(fh)

    sections: list[SectionInfo] = []
    symbols: list[SymbolEntry] = []

    if "section" in data:
        for idx, raw_sec in enumerate(data["section"]):
            sec_ctx = f"{path.name} [[section]][{idx}]"
            sec_name = _require_str(raw_sec, "name", sec_ctx)
            rom = _require_int_or_hex(raw_sec["rom"], f"{sec_ctx}.rom") if "rom" in raw_sec else None
            vram = _require_int_or_hex(raw_sec["vram"], f"{sec_ctx}.vram") if "vram" in raw_sec else None
            size = int(raw_sec["size"]) if "size" in raw_sec else None
            sections.append(SectionInfo(name=sec_name, rom=rom, vram=vram, size=size))
            for f_idx, raw_fn in enumerate(raw_sec.get("functions", [])):
                fn_ctx = f"{sec_ctx}.functions[{f_idx}]"
                fn_name = _require_str(raw_fn, "name", fn_ctx)
                fn_addr = _require_int_or_hex(raw_fn["vram"], f"{fn_ctx}.vram")
                fn_size = int(raw_fn["size"]) if "size" in raw_fn else None
                if fn_size is not None and fn_size < 0:
                    raise ValueError(f"{fn_ctx}: negative size {fn_size}")
                symbols.append(
                    SymbolEntry(
                        name=fn_name,
                        section=sec_name,
                        address=fn_addr,
                        size=fn_size,
                    )
                )
    elif "func" in data and "inventory" in data:
        inventory = parse_inventory_symbols(path)
        for bank in inventory.banks:
            sections.append(
                SectionInfo(name=f"bank{bank.bank:02x}", rom=bank.offset, vram=None, size=bank.size)
            )
        for fn in inventory.functions:
            physical = inventory_physical_bank(fn.bank, inventory.info)
            ranges = tuple((r.start, r.end) for r in fn.ranges)
            symbols.append(
                SymbolEntry(
                    name=fn.name,
                    section=f"bank{physical:02x}",
                    address=fn.addr,
                    size=fn.size,
                    emit=fn.emit,
                    inventory=fn.inventory,
                    note=fn.note,
                    bank=fn.bank,
                    ranges=ranges,
                )
            )
    elif "func" in data:
        seen_banks: set[int] = set()
        for idx, raw_fn in enumerate(data["func"]):
            fn_ctx = f"{path.name} [[func]][{idx}]"
            fn_name = _require_str(raw_fn, "name", fn_ctx)
            bank = int(raw_fn["bank"])
            addr = _require_int_or_hex(raw_fn["addr"], f"{fn_ctx}.addr")
            size = int(raw_fn["size"]) if "size" in raw_fn else None
            if size is not None and size < 0:
                raise ValueError(f"{fn_ctx}: negative size {size}")
            emit = raw_fn.get("emit")
            if emit is not None and not isinstance(emit, bool):
                raise ValueError(f"{fn_ctx}: 'emit' must be a boolean")
            note = str(raw_fn.get("note", "")).strip()
            sec_name = f"bank{bank:02x}"
            seen_banks.add(bank)
            symbols.append(
                SymbolEntry(
                    name=fn_name,
                    section=sec_name,
                    address=addr,
                    size=size,
                    emit=emit,
                    note=note,
                    bank=bank,
                )
            )
        for bank in sorted(seen_banks):
            sections.append(SectionInfo(name=f"bank{bank:02x}", rom=None, vram=None, size=None))
    else:
        raise ValueError(f"{path}: expected either [[section]] or [[func]] entries")

    return sections, symbols


def _parse_recompile_config(
    root: Path, rel_path: str
) -> tuple[set[str], set[str], list[EntryHook]]:
    cfg_path = root / rel_path
    stubs: set[str] = set()
    ignored: set[str] = set()
    hooks: list[EntryHook] = []

    if cfg_path.suffix.lower() == ".toml":
        with cfg_path.open("rb") as fh:
            data = tomllib.load(fh)
        patches = data.get("patches", {})
        if isinstance(patches, dict):
            for s in patches.get("stubs", []):
                stubs.add(str(s))
            for ig in patches.get("ignored", []):
                ignored.add(str(ig))
        return stubs, ignored, hooks

    # SNES snesrecomp bank*.cfg layout: scan all sibling bank*.cfg files in order.
    cfg_dir = cfg_path.parent
    bank_cfgs = sorted(cfg_dir.glob("bank*.cfg"))
    if not bank_cfgs and cfg_path.is_file():
        bank_cfgs = [cfg_path]
    for bcfg in bank_cfgs:
        bank_num: int | None = None
        rel = bcfg.relative_to(root).as_posix()
        for line in bcfg.read_text(encoding="utf-8").splitlines():
            stripped = line.strip()
            if stripped.startswith("bank") and "=" in stripped:
                rhs = stripped.split("=", 1)[1].strip()
                if rhs.isdigit():
                    bank_num = int(rhs)
            m = ENTRY_HOOK_RE.match(line)
            if m:
                hooks.append(
                    EntryHook(
                        config=rel,
                        bank=bank_num,
                        addr=m.group(1).lower(),
                        handler=m.group(2),
                    )
                )
    return stubs, ignored, hooks


def load_project(root: Path, registry_path: Path | None = None) -> LoadedProject:
    reg_file = registry_path or (root / "decompilation.toml")
    with reg_file.open("rb") as fh:
        reg = tomllib.load(fh)

    schema_version = reg.get("schema_version")
    if schema_version != SCHEMA_VERSION:
        raise ValueError(
            f"Unsupported schema_version {schema_version!r} (expected {SCHEMA_VERSION})"
        )

    project = reg.get("project")
    if not isinstance(project, dict):
        raise ValueError("Missing [project] table in decompilation.toml")
    report = reg.get("report")
    if not isinstance(report, dict):
        raise ValueError("Missing [report] table in decompilation.toml")

    name = _require_str(project, "name", "[project]")
    target = _require_str(project, "target", "[project]")
    method = _require_str(project, "method", "[project]")
    symbols_path = _require_str(project, "symbols", "[project]")
    recompile_config_path = _require_str(project, "recompile_config", "[project]")
    documentation_path = _require_str(project, "documentation", "[project]")
    report_output = _require_str(report, "output", "[report]")
    report_title = _require_str(report, "title", "[report]")

    sym_file = root / symbols_path
    if not sym_file.is_file():
        raise ValueError(f"Configured symbols file not found: {symbols_path}")
    if not (root / recompile_config_path).is_file():
        raise ValueError(f"Configured recompile_config not found: {recompile_config_path}")
    if not (root / documentation_path).is_file():
        raise ValueError(f"Configured documentation not found: {documentation_path}")

    sections, symbols = _parse_symbols(sym_file)
    by_name: dict[str, SymbolEntry] = {}
    for sym in symbols:
        if sym.name in by_name:
            raise ValueError(f"Duplicate symbol '{sym.name}' in {symbols_path}")
        by_name[sym.name] = sym

    stubs, ignored, hooks = _parse_recompile_config(root, recompile_config_path)

    replacements: list[ReplacementEntry] = []
    seen_rep_symbols: set[str] = set()
    absorbed_all: set[str] = set()

    for idx, raw_rep in enumerate(reg.get("replacement", [])):
        ctx = f"[[replacement]][{idx}]"
        if not isinstance(raw_rep, dict):
            raise ValueError(f"{ctx} must be a table")
        unknown_keys = set(raw_rep) - set(REQUIRED_REPLACEMENT_FIELDS) - set(OPTIONAL_REPLACEMENT_FIELDS)
        if unknown_keys:
            raise ValueError(f"{ctx}: unknown fields {sorted(unknown_keys)}")
        vals = {k: _require_str(raw_rep, k, ctx) for k in REQUIRED_REPLACEMENT_FIELDS}
        if vals["status"] not in VALID_STATUSES:
            raise ValueError(
                f"{ctx}: invalid status {vals['status']!r} (expected one of {VALID_STATUSES})"
            )
        if vals["symbol"] not in by_name:
            raise ValueError(f"{ctx}: symbol '{vals['symbol']}' not found in {symbols_path}")
        if vals["symbol"] in seen_rep_symbols:
            raise ValueError(f"{ctx}: duplicate replacement for symbol '{vals['symbol']}'")
        seen_rep_symbols.add(vals["symbol"])

        if not (root / vals["source"]).is_file():
            raise ValueError(f"{ctx}: source file not found: {vals['source']}")
        if not (root / vals["documentation"]).is_file():
            raise ValueError(f"{ctx}: documentation file not found: {vals['documentation']}")

        raw_absorbs = raw_rep.get("absorbs", [])
        if not isinstance(raw_absorbs, list) or not all(isinstance(x, str) and x.strip() for x in raw_absorbs):
            raise ValueError(f"{ctx}: 'absorbs' must be a list of non-empty strings")
        absorbs = tuple(x.strip() for x in raw_absorbs)
        for abs_sym in absorbs:
            if abs_sym not in by_name:
                raise ValueError(f"{ctx}: absorbed symbol '{abs_sym}' not found in {symbols_path}")
            absorbed_all.add(abs_sym)

        notes = str(raw_rep.get("notes", "")).strip()
        replacements.append(
            ReplacementEntry(
                symbol=vals["symbol"],
                label=vals["label"],
                unit=vals["unit"],
                status=vals["status"],
                source=vals["source"],
                documentation=vals["documentation"],
                verification=vals["verification"],
                absorbs=absorbs,
                notes=notes,
            )
        )

    overlap_rep_abs = seen_rep_symbols & absorbed_all
    if overlap_rep_abs:
        raise ValueError(
            f"Symbols cannot be both replacements and absorbed fragments: {sorted(overlap_rep_abs)}"
        )

    independent_entries = len(symbols) - len(absorbed_all)
    behavioral_entries = sum(1 for r in replacements if r.status == "behavioral")
    matching_entries = sum(1 for r in replacements if r.status == "matching")

    bytes_bounded = bool(symbols) and all(s.size is not None for s in symbols)
    declared_bytes = 0
    covered_bytes = 0
    matched_bytes = 0
    overlapping_bytes = 0
    mixed_source_bytes = 0
    section_total_bytes: int | None = None
    unclassified_bytes: int | None = None

    if bytes_bounded:
        by_section: dict[str, list[SymbolEntry]] = {}
        for sym in symbols:
            by_section.setdefault(sym.section, []).append(sym)

        all_sections_sized = bool(sections) and all(sec.size is not None for sec in sections)
        if all_sections_sized:
            section_total_bytes = sum(sec.size for sec in sections if sec.size is not None)
            unclassified_bytes = 0

        for sec in sections:
            sec_syms = by_section.get(sec.name, [])
            all_iv = [iv for s in sec_syms for iv in _symbol_intervals(s)]
            src_iv = [
                iv
                for s in sec_syms
                if s.name in seen_rep_symbols or s.name in absorbed_all
                for iv in _symbol_intervals(s)
            ]
            match_names = {r.symbol for r in replacements if r.status == "matching"}
            for r in replacements:
                if r.status == "matching":
                    match_names.update(r.absorbs)
            match_iv = [
                iv
                for s in sec_syms
                if s.name in match_names
                for iv in _symbol_intervals(s)
            ]
            non_src_iv = [
                iv
                for s in sec_syms
                if s.name not in seen_rep_symbols and s.name not in absorbed_all
                for iv in _symbol_intervals(s)
            ]

            sec_declared = _union_length(all_iv)
            declared_bytes += sec_declared
            covered_bytes += _union_length(src_iv)
            matched_bytes += _union_length(match_iv)
            overlapping_bytes += _overlap_length(all_iv)
            mixed_source_bytes += _intersection_length(src_iv, non_src_iv)

            if all_sections_sized and sec.size is not None and unclassified_bytes is not None:
                unclassified_bytes += max(0, sec.size - sec_declared)

    recovered_entries = sum(
        len(RECOVERED_ENTRY_RE.findall((root / name).read_text(encoding="utf-8")))
        for name in RECOVERED_ENTRIES
        if (root / name).is_file()
    )

    code_tiers = {}
    coverage_path = root / CODE_COVERAGE
    if coverage_path.is_file():
        code_tiers = {
            tier: {bank: (counts[0], counts[1]) for bank, counts in banks.items()}
            for tier, banks in tomllib.loads(coverage_path.read_text(encoding="utf-8")).items()
        }

    metrics = Metrics(
        total_declared_entries=len(symbols),
        absorbed_entries=len(absorbed_all),
        independent_entries=independent_entries,
        replacement_entries=len(replacements),
        behavioral_entries=behavioral_entries,
        matching_entries=matching_entries,
        stub_entries=sum(1 for s in symbols if s.name in stubs),
        ignored_entries=sum(1 for s in symbols if s.name in ignored),
        bytes_bounded=bytes_bounded,
        declared_bytes=declared_bytes,
        covered_bytes=covered_bytes,
        matched_bytes=matched_bytes,
        overlapping_bytes=overlapping_bytes,
        mixed_source_bytes=mixed_source_bytes,
        unclassified_bytes=unclassified_bytes,
        section_total_bytes=section_total_bytes,
        observer_hooks=hooks,
        recovered_entries=recovered_entries,
        code_tiers=code_tiers,
    )

    return LoadedProject(
        name=name,
        target=target,
        method=method,
        symbols_path=symbols_path,
        recompile_config_path=recompile_config_path,
        documentation_path=documentation_path,
        report_output=report_output,
        report_title=report_title,
        sections=sections,
        symbols=symbols,
        replacements=replacements,
        stubs=stubs,
        ignored=ignored,
        observer_hooks=hooks,
        metrics=metrics,
    )


def _fmt_pct(num: int, den: int) -> str:
    if den <= 0:
        return "0.0%"
    return f"{(num / den) * 100.0:.1f}%"


def _fmt_int(value: int) -> str:
    return f"{value:,}"


def _fmt_addr(sym: SymbolEntry) -> str:
    if sym.bank is not None:
        return f"${sym.bank:02X}:{sym.address:04X}"
    return f"0x{sym.address:08X}"


def _rel_href(from_output: str, target_rel: str) -> str:
    depth = len(Path(from_output).parent.parts)
    prefix = "../" * depth
    return html.escape(prefix + target_rel.replace("\\", "/"), quote=True)


def _render_code_tiers(tiers: dict[str, dict[str, tuple[int, int]]]) -> str:
    """The whole game's code by who runs it; nothing without recomp/code_coverage.toml."""
    if not tiers:
        return ""
    banks = sorted({bank for tier in tiers.values() for bank in tier})
    totals = {tier: sum(size for _, size in tiers.get(tier, {}).values()) for tier in CODE_TIERS}
    whole = sum(totals.values())
    rows = []
    for bank in [*banks, None]:
        sizes = [totals[tier] if bank is None else tiers.get(tier, {}).get(bank, (0, 0))[1]
                 for tier in CODE_TIERS]
        label = "All" if bank is None else f"${bank.upper()}"
        cells = "".join(f"<td>{_fmt_int(size)} ({_fmt_pct(size, sum(sizes))})</td>" for size in sizes)
        rows.append(f"<tr><td>{label}</td><td>{_fmt_int(sum(sizes))}</td>{cells}</tr>")
    return f"""
  <section>
    <h2>All game code: {_fmt_int(whole)} bytes</h2>
    <p class="muted">Every instruction that <code>tools/scene_lifter</code> reaches from the
    game's entry points, tasks, callbacks and scripts. <strong>Maintained</strong> code is
    hand-written C in this repository. <strong>Lifted</strong> code is structured C that a tool
    writes from the ROM during a private build: it runs natively and passes the same
    instruction-by-instruction comparison, but it is not published and mostly not named, so it is
    not finished decompilation. The entries and bytes above count only maintained code, and
    only against the symbol inventory, which does not list all code.</p>
    <table>
      <thead><tr><th>Bank</th><th>Bytes</th><th>Maintained</th><th>Lifted</th><th>Interpreted only</th></tr></thead>
      <tbody>
        {"".join(rows)}
      </tbody>
    </table>
  </section>
"""


def render_html(proj: LoadedProject) -> str:
    m = proj.metrics
    e = html.escape

    entry_pct = _fmt_pct(m.replacement_entries, m.independent_entries)
    if m.bytes_bounded:
        byte_value = _fmt_pct(m.covered_bytes, m.declared_bytes)
        byte_detail = f"{_fmt_int(m.covered_bytes)} / {_fmt_int(m.declared_bytes)} declared bytes"
        matched_value = _fmt_pct(m.matched_bytes, m.declared_bytes)
        matched_detail = f"{_fmt_int(m.matched_bytes)} byte-matched bytes"
        unclass_value = (
            _fmt_int(m.unclassified_bytes) if m.unclassified_bytes is not None else "—"
        )
        unclass_detail = (
            f"of {_fmt_int(m.section_total_bytes)} section bytes"
            if m.section_total_bytes is not None
            else "section sizes not declared"
        )
    else:
        byte_value = "Unbounded"
        byte_detail = "symbol byte sizes not yet recorded"
        matched_value = "0.0%"
        matched_detail = "no byte-matched preservation checks yet"
        unclass_value = "—"
        unclass_detail = "awaiting Stage 0 bank/function boundaries"

    rep_rows = []
    if proj.replacements:
        for r in proj.replacements:
            abs_text = ", ".join(e(a) for a in r.absorbs) if r.absorbs else "—"
            src_href = _rel_href(proj.report_output, r.source)
            doc_href = _rel_href(proj.report_output, r.documentation)
            note_html = f'<div class="muted">{e(r.notes)}</div>' if r.notes else ""
            rep_rows.append(
                "<tr>"
                f"<td><code>{e(r.symbol)}</code></td>"
                f"<td>{e(r.label)}{note_html}</td>"
                f"<td>{e(r.unit)}</td>"
                f'<td><span class="badge badge-{e(r.status)}">{e(r.status)}</span></td>'
                f'<td><a href="{src_href}"><code>{e(r.source)}</code></a></td>'
                f'<td><a href="{doc_href}"><code>{e(r.documentation)}</code></a></td>'
                f"<td>{e(r.verification)}</td>"
                f"<td><code>{abs_text}</code></td>"
                "</tr>"
            )
    else:
        rep_rows.append(
            '<tr><td colspan="8" class="empty">'
            "No complete behavioral or matching replacements recorded yet (Stage 0)."
            "</td></tr>"
        )

    sym_rows = []
    rep_map = {r.symbol: r for r in proj.replacements}
    absorbed_set = {a for r in proj.replacements for a in r.absorbs}
    for sym in proj.symbols:
        if sym.name in rep_map:
            ownership = rep_map[sym.name].status
        elif sym.name in absorbed_set:
            ownership = "absorbed"
        elif sym.name in proj.stubs:
            ownership = "stub"
        elif sym.name in proj.ignored:
            ownership = "ignored"
        else:
            ownership = "unreplaced"
        tier = "—" if sym.emit is None else ("emit" if sym.emit else ("inventory" if sym.inventory else "interpreted"))
        size_text = f"{sym.size:,} B" if sym.size is not None else "unbounded"
        sym_rows.append(
            "<tr>"
            f"<td><code>{e(sym.name)}</code></td>"
            f"<td><code>{e(_fmt_addr(sym))}</code></td>"
            f"<td>{e(sym.section)}</td>"
            f"<td>{e(size_text)}</td>"
            f"<td>{e(tier)}</td>"
            f'<td><span class="badge badge-{e(ownership)}">{e(ownership)}</span></td>'
            f"<td>{e(sym.note) if sym.note else '—'}</td>"
            "</tr>"
        )

    hook_section = ""
    if m.observer_hooks:
        hook_rows = []
        for hk in m.observer_hooks:
            addr_disp = f"${hk.bank:02X}:{hk.addr.upper()}" if hk.bank is not None else f"${hk.addr.upper()}"
            hook_rows.append(
                "<tr>"
                f"<td><code>{e(hk.config)}</code></td>"
                f"<td><code>{e(addr_disp)}</code></td>"
                f"<td><code>{e(hk.handler)}</code></td>"
                "</tr>"
            )
        hook_section = f"""
<section>
  <h2>Observer hooks (non-replacement)</h2>
  <p class="muted">Presentation observers declared via <code>entry_hook</code> in
  <code>recomp/bank*.cfg</code>. Tracked for visibility only; they do <strong>not</strong>
  count toward decompilation replacement coverage.</p>
  <table>
    <thead><tr><th>Config</th><th>Entry</th><th>Handler</th></tr></thead>
    <tbody>
      {"".join(hook_rows)}
    </tbody>
  </table>
</section>
"""

    doc_href = _rel_href(proj.report_output, proj.documentation_path)
    sym_href = _rel_href(proj.report_output, proj.symbols_path)
    reg_href = _rel_href(proj.report_output, "decompilation.toml")

    return f"""<!doctype html>
<html lang="en">
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <title>{e(proj.report_title)}</title>
  <style>
    :root {{
      color-scheme: light dark;
      --bg: #f6f7f9;
      --card: #ffffff;
      --border: #d8dee6;
      --text: #1b222c;
      --muted: #5b6676;
      --accent: #2f6feb;
      --ok: #1a7f37;
      --warn: #9a6700;
      --pill-bg: #eef2f6;
    }}
    @media (prefers-color-scheme: dark) {{
      :root {{
        --bg: #0d1117;
        --card: #161b22;
        --border: #30363d;
        --text: #e6edf3;
        --muted: #8b949e;
        --accent: #58a6ff;
        --ok: #3fb950;
        --warn: #d29922;
        --pill-bg: #21262d;
      }}
    }}
    * {{ box-sizing: border-box; }}
    body {{
      margin: 0;
      padding: 2rem 1.25rem 3rem;
      font-family: -apple-system, BlinkMacSystemFont, "Segoe UI", Roboto, sans-serif;
      background: var(--bg);
      color: var(--text);
      line-height: 1.5;
    }}
    main {{ max-width: 1100px; margin: 0 auto; }}
    h1 {{ margin: 0 0 0.25rem; font-size: 1.75rem; }}
    h2 {{ margin: 2rem 0 0.75rem; font-size: 1.2rem; }}
    p {{ margin: 0.4rem 0 1rem; }}
    a {{ color: var(--accent); text-decoration: none; }}
    a:hover {{ text-decoration: underline; }}
    code {{ font-family: ui-monospace, SFMono-Regular, Menlo, Consolas, monospace; font-size: 0.9em; }}
    .muted {{ color: var(--muted); font-size: 0.92rem; }}
    .cards {{
      display: grid;
      grid-template-columns: repeat(auto-fit, minmax(200px, 1fr));
      gap: 0.85rem;
      margin: 1.25rem 0 1.5rem;
    }}
    .card {{
      background: var(--card);
      border: 1px solid var(--border);
      border-radius: 10px;
      padding: 0.9rem 1rem;
    }}
    .card .k {{ color: var(--muted); font-size: 0.8rem; text-transform: uppercase; letter-spacing: 0.04em; }}
    .card .v {{ font-size: 1.45rem; font-weight: 600; margin: 0.2rem 0; }}
    .card .d {{ color: var(--muted); font-size: 0.84rem; }}
    table {{
      width: 100%;
      border-collapse: collapse;
      background: var(--card);
      border: 1px solid var(--border);
      border-radius: 10px;
      overflow: hidden;
      font-size: 0.9rem;
    }}
    th, td {{
      padding: 0.55rem 0.7rem;
      border-bottom: 1px solid var(--border);
      text-align: left;
      vertical-align: top;
    }}
    th {{ background: var(--pill-bg); font-weight: 600; }}
    tr:last-child td {{ border-bottom: none; }}
    .empty {{ text-align: center; color: var(--muted); padding: 1.25rem; }}
    .badge {{
      display: inline-block;
      padding: 0.1rem 0.45rem;
      border-radius: 999px;
      font-size: 0.78rem;
      font-weight: 600;
      background: var(--pill-bg);
      border: 1px solid var(--border);
    }}
    .badge-matching {{ color: var(--ok); }}
    .badge-behavioral {{ color: var(--warn); }}
    footer {{ margin-top: 2.5rem; color: var(--muted); font-size: 0.85rem; }}
  </style>
</head>
<body>
<main>
  <header>
    <h1>{e(proj.report_title)}</h1>
    <p class="muted">{e(proj.name)} &mdash; {e(proj.target)}<br>
    Method: {e(proj.method)} &middot;
    <a href="{doc_href}">Decompilation approach</a> &middot;
    <a href="{reg_href}"><code>decompilation.toml</code></a> &middot;
    <a href="{sym_href}"><code>{e(proj.symbols_path)}</code></a></p>
  </header>

  <div class="cards">
    <div class="card">
      <div class="k">Function entries</div>
      <div class="v">{e(entry_pct)}</div>
      <div class="d">{_fmt_int(m.replacement_entries)} / {_fmt_int(m.independent_entries)} independent declared</div>
    </div>
    <div class="card">
      <div class="k">Code bytes</div>
      <div class="v">{e(byte_value)}</div>
      <div class="d">{e(byte_detail)}</div>
    </div>
    <div class="card">
      <div class="k">Byte-matched</div>
      <div class="v">{e(matched_value)}</div>
      <div class="d">{e(matched_detail)}</div>
    </div>
    <div class="card">
      <div class="k">Unclassified bytes</div>
      <div class="v">{e(unclass_value)}</div>
      <div class="d">{e(unclass_detail)}</div>
    </div>
    <div class="card">
      <div class="k">Observer hooks</div>
      <div class="v">{_fmt_int(len(m.observer_hooks))}</div>
      <div class="d">non-replacement entry_hook entries</div>
    </div>
    <div class="card">
      <div class="k">Recovered entries</div>
      <div class="v">{_fmt_int(m.recovered_entries)}</div>
      <div class="d">PCs where the interpreter runs recovered C, in whole routines and single blocks; not a replacement count</div>
    </div>
  </div>

{_render_code_tiers(m.code_tiers)}
  <section>
    <h2>Complete replacements</h2>
    <table>
      <thead>
        <tr>
          <th>Symbol</th>
          <th>Label</th>
          <th>Unit</th>
          <th>Status</th>
          <th>Source</th>
          <th>Evidence</th>
          <th>Verification</th>
          <th>Absorbs</th>
        </tr>
      </thead>
      <tbody>
        {"".join(rep_rows)}
      </tbody>
    </table>
  </section>

  <section>
    <h2>Declared symbols ({_fmt_int(m.total_declared_entries)})</h2>
    <table>
      <thead>
        <tr>
          <th>Symbol</th>
          <th>Address</th>
          <th>Bank / section</th>
          <th>Size</th>
          <th>Tier</th>
          <th>Ownership</th>
          <th>Note</th>
        </tr>
      </thead>
      <tbody>
        {"".join(sym_rows)}
      </tbody>
    </table>
  </section>

  {hook_section}

  <footer>
    Generated deterministically by <code>tools/build_decompilation_progress.py</code>.
    Contains no ROM bytes. Overlapping bytes: {_fmt_int(m.overlapping_bytes)};
    mixed-source bytes: {_fmt_int(m.mixed_source_bytes)};
    absorbed fragments: {_fmt_int(m.absorbed_entries)};
    stubs: {_fmt_int(m.stub_entries)};
    ignored: {_fmt_int(m.ignored_entries)}.
  </footer>
</main>
</body>
</html>
"""


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--root",
        type=Path,
        default=Path(__file__).resolve().parent.parent,
        help="Repository root containing decompilation.toml",
    )
    parser.add_argument(
        "--check",
        action="store_true",
        help="Verify the checked-in HTML report matches generated output",
    )
    args = parser.parse_args(argv)

    root = args.root.resolve()
    proj = load_project(root)
    output_path = root / proj.report_output
    rendered = render_html(proj)

    if args.check:
        if not output_path.is_file():
            print(f"ERROR: missing report file: {proj.report_output}", file=sys.stderr)
            return 1
        existing = output_path.read_text(encoding="utf-8")
        if existing != rendered:
            print(
                f"ERROR: {proj.report_output} is out of date; run "
                "python tools/build_decompilation_progress.py",
                file=sys.stderr,
            )
            return 1
        print(f"OK: {proj.report_output} is up to date.")
        return 0

    output_path.parent.mkdir(parents=True, exist_ok=True)
    output_path.write_text(rendered, encoding="utf-8", newline="\n")
    print(f"Wrote {proj.report_output}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
