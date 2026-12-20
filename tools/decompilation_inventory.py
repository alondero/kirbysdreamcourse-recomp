"""Load and validate Stage 0 whole-ROM inventory metadata.

The public seams are ``tools/generate_decompilation_inventory.py`` and
``tools/audit_decompilation_inventory.py``. This module keeps parsing and
validation separate so tests and the progress generator can reuse the same
inventory facts without shelling out.
"""

from __future__ import annotations

import re
import tomllib
from dataclasses import dataclass, field
from pathlib import Path
from typing import Any

INVENTORY_SCHEMA_VERSION = 1
ROM_SHA256_RE = re.compile(r"[0-9a-f]{64}")
RANGE_RE = re.compile(r"([0-9a-f]{4})\.\.([0-9a-f]{4,5})(?::([a-z0-9+-]+))?")
EXIT_MODE_RE = re.compile(r"m[01]x[01]")
VALID_MAPPERS = {"fast_lorom", "lorom"}
VALID_BOUNDARIES = {"complete", "partial", "unknown"}
VALID_EVIDENCE = {
    "native-analysis",
    "manual-review",
    "runtime-coverage",
    "vector-table",
    "structural-pattern",
}
VALID_RANGE_KINDS = {"code", "data", "dispatch-table", "runway", "runway-tail"}
VALID_OVERLAP_KINDS = {
    "shared-control-flow",
    "alternate-entry",
    "mirror-alias",
    "computed-runway",
}
VALID_CLASSIFICATIONS = {"code", "stub", "native-runtime", "unresolved"}
VALID_ENTRY_CLASSES = {
    "primary",
    "vector",
    "direct-call",
    "direct-tail",
    "dispatch-target",
    "runtime-only",
    "unclassified",
}


@dataclass(frozen=True)
class InventoryInfo:
    rom_sha256: str
    rom_size: int
    mapper: str
    physical_banks: int


@dataclass(frozen=True)
class InventoryBank:
    bank: int
    offset: int
    size: int
    mirror_banks: tuple[int, ...]


@dataclass(frozen=True)
class InventoryRange:
    start: int
    end: int
    kinds: tuple[str, ...]
    text: str

    @property
    def size(self) -> int:
        return self.end - self.start


@dataclass(frozen=True)
class InventoryVariant:
    m: int
    x: int
    exit_m: int | None
    exit_x: int | None
    exit_modes: tuple[tuple[int, int], ...]
    boundary: str
    raw: dict[str, Any] = field(compare=False, repr=False)


@dataclass(frozen=True)
class InventoryOverlap:
    kind: str
    members: tuple[str, ...]
    note: str


@dataclass(frozen=True)
class InventoryFunction:
    name: str
    bank: int
    addr: int
    emit: bool | None
    inventory: bool
    size: int | None
    ranges: tuple[InventoryRange, ...]
    entry_m: int | None
    entry_x: int | None
    exit_m: int | None
    exit_x: int | None
    boundary: str
    terminals: tuple[str, ...]
    evidence: tuple[str, ...]
    variants: tuple[InventoryVariant, ...]
    entry_class: str
    classification: str
    callers: tuple[str, ...]
    unresolved: tuple[str, ...]
    caveats: tuple[str, ...]
    note: str
    raw: dict[str, Any] = field(compare=False, repr=False)

    @property
    def pc24(self) -> int:
        return (self.bank << 16) | self.addr


@dataclass(frozen=True)
class Inventory:
    path: Path
    info: InventoryInfo
    banks: tuple[InventoryBank, ...]
    overlaps: tuple[InventoryOverlap, ...]
    functions: tuple[InventoryFunction, ...]

    @property
    def rom_covered_bytes(self) -> int:
        return sum(bank.size for bank in self.banks)

    @property
    def declared_bytes(self) -> int:
        """Union of inventoried function bytes in physical ROM space."""
        total = 0
        for physical in sorted({physical_bank(fn.bank, self.info) for fn in self.functions}):
            intervals = []
            for fn in self.functions:
                if physical_bank(fn.bank, self.info) != physical:
                    continue
                intervals.extend((r.start, r.end) for r in fn.ranges)
            total += _union_length(intervals)
        return total

    @property
    def unattributed_bytes(self) -> int:
        return self.rom_covered_bytes - self.declared_bytes


def _union_length(intervals: list[tuple[int, int]]) -> int:
    valid = sorted((start, end) for start, end in intervals if end > start)
    if not valid:
        return 0
    total = 0
    cur_start, cur_end = valid[0]
    for start, end in valid[1:]:
        if start <= cur_end:
            cur_end = max(cur_end, end)
        else:
            total += cur_end - cur_start
            cur_start, cur_end = start, end
    return total + cur_end - cur_start


def _hex_int(value: object, context: str) -> int:
    if isinstance(value, bool):
        raise ValueError(f"{context}: expected integer or hex string, got {value!r}")
    if isinstance(value, int):
        return value
    if isinstance(value, str):
        try:
            return int(value.strip().lstrip("$"), 16)
        except ValueError as exc:
            raise ValueError(f"{context}: expected integer or hex string, got {value!r}") from exc
    raise ValueError(f"{context}: expected integer or hex string, got {value!r}")


def _plain_int(value: object, context: str) -> int:
    if isinstance(value, bool) or not isinstance(value, int):
        raise ValueError(f"{context}: expected integer, got {value!r}")
    return value


def _required_str(mapping: dict[str, Any], key: str, context: str) -> str:
    value = mapping.get(key)
    if not isinstance(value, str) or not value.strip():
        raise ValueError(f"{context}: field '{key}' must be a non-empty string")
    return value.strip()


def _width(raw: dict[str, Any], key: str, context: str) -> int | None:
    if key not in raw:
        return None
    value = raw[key]
    if value not in (0, 1) or isinstance(value, bool):
        raise ValueError(f"{context}: '{key}' must be 0 or 1")
    return int(value)


def _str_list(raw: dict[str, Any], key: str, context: str) -> tuple[str, ...]:
    value = raw.get(key, [])
    if not isinstance(value, list) or any(not isinstance(v, str) for v in value):
        raise ValueError(f"{context}: {key} must be a list of strings")
    return tuple(v.strip() for v in value if v.strip())


def _load_toml(path: Path) -> dict[str, Any]:
    try:
        with path.open("rb") as stream:
            data = tomllib.load(stream)
    except tomllib.TOMLDecodeError as exc:
        raise ValueError(f"{path}: invalid TOML: {exc}") from exc
    if not isinstance(data, dict):
        raise ValueError(f"{path}: expected a TOML table")
    return data


def _parse_range(text: str, context: str) -> InventoryRange:
    match = RANGE_RE.fullmatch(text.strip())
    if match is None:
        raise ValueError(
            f"{context}: range {text!r} must use half-open form 'start..end[:kind+kind]'"
        )
    start = int(match.group(1), 16)
    end = int(match.group(2), 16)
    if end <= start:
        raise ValueError(f"{context}: range {text!r} is empty or reversed")
    kinds = tuple(sorted((match.group(3) or "code").split("+")))
    unknown = sorted(set(kinds) - VALID_RANGE_KINDS)
    if unknown or len(set(kinds)) != len(kinds):
        raise ValueError(f"{context}: range {text!r} has unsupported or duplicate kinds")
    return InventoryRange(start, end, kinds, text.strip())


def _parse_ranges(raw: dict[str, Any], context: str, addr: int, size: int | None) -> tuple[InventoryRange, ...]:
    if "ranges" not in raw:
        if size is None:
            return ()
        return (InventoryRange(addr, addr + size, ("code",), f"{addr:04x}..{addr + size:04x}:code"),)
    value = raw["ranges"]
    if not isinstance(value, list) or not value or any(not isinstance(v, str) for v in value):
        raise ValueError(f"{context}: ranges must be a non-empty list of strings")
    ranges = tuple(_parse_range(v, context) for v in value)
    if tuple(sorted(ranges, key=lambda r: (r.start, r.end))) != ranges:
        raise ValueError(f"{context}: ranges must be sorted")
    for previous, current in zip(ranges, ranges[1:]):
        if current.start < previous.end:
            raise ValueError(f"{context}: ranges overlap within the same function")
    if not any(r.start <= addr < r.end for r in ranges):
        raise ValueError(f"{context}: entry addr must be inside one of the function ranges")
    if size is not None and sum(r.size for r in ranges) != size:
        raise ValueError(
            f"{context}: size {size} does not match ranges total {sum(r.size for r in ranges)}"
        )
    return ranges


def _parse_variants(raw: dict[str, Any], context: str, fallback_boundary: str) -> tuple[InventoryVariant, ...]:
    value = raw.get("variants", [])
    if value in (None, []):
        return ()
    if not isinstance(value, list) or any(not isinstance(v, dict) for v in value):
        raise ValueError(f"{context}: variants must be a list of tables")
    variants: list[InventoryVariant] = []
    seen: set[tuple[int, int]] = set()
    for index, item in enumerate(value):
        item_context = f"{context}.variants[{index}]"
        m = _width(item, "m", item_context)
        x = _width(item, "x", item_context)
        if m is None or x is None:
            raise ValueError(f"{item_context}: variants require m and x")
        if (m, x) in seen:
            raise ValueError(f"{item_context}: duplicate width variant m{m}x{x}")
        seen.add((m, x))
        exit_m = _width(item, "exit_m", item_context)
        exit_x = _width(item, "exit_x", item_context)
        if (exit_m is None) != (exit_x is None):
            raise ValueError(f"{item_context}: exit_m and exit_x must appear together")
        raw_modes = item.get("exit_modes", [])
        if not isinstance(raw_modes, list) or any(not isinstance(v, str) or not EXIT_MODE_RE.fullmatch(v) for v in raw_modes):
            raise ValueError(f"{item_context}: exit_modes must use strings like 'm0x1'")
        modes = tuple(sorted((int(v[1]), int(v[3])) for v in raw_modes))
        if len(set(modes)) != len(modes):
            raise ValueError(f"{item_context}: duplicate exit mode")
        boundary = str(item.get("boundary", fallback_boundary))
        if boundary not in VALID_BOUNDARIES:
            raise ValueError(f"{item_context}: unsupported boundary {boundary!r}")
        variants.append(InventoryVariant(m, x, exit_m, exit_x, modes, boundary, dict(item)))
    return tuple(variants)


def parse_symbols(path: Path) -> Inventory:
    data = _load_toml(path)
    raw_info = data.get("inventory")
    if not isinstance(raw_info, dict):
        raise ValueError(f"{path}: missing required [inventory] table")

    context = f"{path.name} [inventory]"
    schema = raw_info.get("schema_version")
    if schema != INVENTORY_SCHEMA_VERSION:
        raise ValueError(
            f"{context}: unsupported schema_version {schema!r}; expected {INVENTORY_SCHEMA_VERSION}"
        )
    sha = _required_str(raw_info, "rom_sha256", context).lower()
    if not ROM_SHA256_RE.fullmatch(sha):
        raise ValueError(f"{context}: rom_sha256 must be 64 lowercase hex digits")
    rom_size = _hex_int(raw_info.get("rom_size"), f"{context}.rom_size")
    if rom_size <= 0:
        raise ValueError(f"{context}: rom_size must be positive")
    mapper = _required_str(raw_info, "mapper", context)
    if mapper not in VALID_MAPPERS:
        raise ValueError(f"{context}: unsupported mapper {mapper!r}")
    physical_banks = _plain_int(raw_info.get("physical_banks"), f"{context}.physical_banks")
    if physical_banks <= 0:
        raise ValueError(f"{context}: physical_banks must be positive")
    info = InventoryInfo(sha, rom_size, mapper, physical_banks)

    raw_banks = data.get("inventory_bank")
    if not isinstance(raw_banks, list) or not raw_banks:
        raise ValueError(f"{path}: missing required [[inventory_bank]] entries")
    banks: list[InventoryBank] = []
    seen_banks: set[int] = set()
    total_size = 0
    for index, raw_bank in enumerate(raw_banks):
        bank_context = f"{path.name} [[inventory_bank]][{index}]"
        if not isinstance(raw_bank, dict):
            raise ValueError(f"{bank_context}: expected a table")
        bank = _plain_int(raw_bank.get("bank"), f"{bank_context}.bank")
        if not 0 <= bank <= 0xFF or bank in seen_banks:
            raise ValueError(f"{bank_context}: duplicate or out-of-range bank {bank!r}")
        seen_banks.add(bank)
        offset = _hex_int(raw_bank.get("offset"), f"{bank_context}.offset")
        size = _hex_int(raw_bank.get("size"), f"{bank_context}.size")
        if size <= 0:
            raise ValueError(f"{bank_context}: size must be positive")
        if offset < 0 or offset + size > rom_size:
            raise ValueError(f"{bank_context}: range exceeds rom_size")
        mirrors_raw = raw_bank.get("mirror_banks")
        if (not isinstance(mirrors_raw, list) or not mirrors_raw or
                any(isinstance(v, bool) or not isinstance(v, int) or not 0 <= v <= 0xFF for v in mirrors_raw)):
            raise ValueError(f"{bank_context}: mirror_banks must be a non-empty list of byte banks")
        mirrors = tuple(int(v) for v in mirrors_raw)
        if bank not in mirrors or len(set(mirrors)) != len(mirrors):
            raise ValueError(f"{bank_context}: mirror_banks must contain bank once")
        total_size += size
        banks.append(InventoryBank(bank, offset, size, mirrors))
    if len(banks) != physical_banks:
        raise ValueError(
            f"{path}: physical_banks is {physical_banks}, found {len(banks)} [[inventory_bank]] entries"
        )
    if total_size != rom_size:
        raise ValueError(f"{path}: inventory banks cover {total_size:#x} bytes, expected {rom_size:#x}")
    bank_intervals = sorted((bank.offset, bank.offset + bank.size) for bank in banks)
    for previous, current in zip(bank_intervals, bank_intervals[1:]):
        if current[0] < previous[1]:
            raise ValueError(f"{path}: inventory bank ROM ranges overlap")
    if _union_length(bank_intervals) != rom_size:
        raise ValueError(f"{path}: inventory banks do not cover the whole ROM")

    raw_overlaps = data.get("inventory_overlap", [])
    if not isinstance(raw_overlaps, list):
        raise ValueError(f"{path}: [[inventory_overlap]] entries must be tables")
    overlaps: list[InventoryOverlap] = []
    for index, raw_overlap in enumerate(raw_overlaps):
        overlap_context = f"{path.name} [[inventory_overlap]][{index}]"
        if not isinstance(raw_overlap, dict):
            raise ValueError(f"{overlap_context}: expected a table")
        kind = _required_str(raw_overlap, "kind", overlap_context)
        if kind not in VALID_OVERLAP_KINDS:
            raise ValueError(f"{overlap_context}: unsupported kind {kind!r}")
        members_raw = raw_overlap.get("members")
        if (not isinstance(members_raw, list) or len(members_raw) < 2 or
                any(not isinstance(v, str) or not v.strip() for v in members_raw)):
            raise ValueError(f"{overlap_context}: members must contain at least two names")
        members = tuple(v.strip() for v in members_raw)
        if len(set(members)) != len(members):
            raise ValueError(f"{overlap_context}: duplicate member")
        overlaps.append(InventoryOverlap(kind, members, str(raw_overlap.get("note", "")).strip()))

    raw_functions = data.get("func", [])
    if not isinstance(raw_functions, list):
        raise ValueError(f"{path}: [[func]] entries must be tables")
    functions: list[InventoryFunction] = []
    names: set[str] = set()
    for index, raw in enumerate(raw_functions):
        fn_context = f"{path.name} [[func]][{index}]"
        if not isinstance(raw, dict):
            raise ValueError(f"{fn_context}: expected a table")
        name = _required_str(raw, "name", fn_context)
        if name in names:
            raise ValueError(f"{fn_context}: duplicate function name {name!r}")
        names.add(name)
        bank = _plain_int(raw.get("bank"), f"{fn_context}.bank")
        if not 0 <= bank <= 0xFF:
            raise ValueError(f"{fn_context}: bank out of range")
        addr = _hex_int(raw.get("addr"), f"{fn_context}.addr")
        if not 0 <= addr <= 0xFFFF:
            raise ValueError(f"{fn_context}: addr out of range")
        size = None
        if "size" in raw:
            size = _hex_int(raw.get("size"), f"{fn_context}.size")
            if size <= 0:
                raise ValueError(f"{fn_context}: size must be positive")
        ranges = _parse_ranges(raw, fn_context, addr, size)
        if size is None and ranges:
            size = sum(r.size for r in ranges)
        emit = raw.get("emit")
        if emit is not None and not isinstance(emit, bool):
            raise ValueError(f"{fn_context}: emit must be a boolean")
        inventory_only = raw.get("inventory", False)
        if not isinstance(inventory_only, bool):
            raise ValueError(f"{fn_context}: inventory must be a boolean")
        if inventory_only and emit:
            raise ValueError(f"{fn_context}: inventory-only symbols cannot emit")
        boundary = str(raw.get("boundary", "unknown"))
        if boundary not in VALID_BOUNDARIES:
            raise ValueError(f"{fn_context}: unsupported boundary {boundary!r}")
        if boundary == "complete" and size is None:
            raise ValueError(f"{fn_context}: complete boundary requires size")
        evidence = _str_list(raw, "evidence", fn_context)
        unknown_evidence = sorted(set(evidence) - VALID_EVIDENCE)
        if unknown_evidence:
            raise ValueError(f"{fn_context}: unsupported evidence {unknown_evidence}")
        terminals = _str_list(raw, "terminals", fn_context)
        legacy_terminal = str(raw.get("terminal", "")).strip().upper()
        if legacy_terminal:
            terminals = (*terminals, legacy_terminal)
        terminals = tuple(sorted({v.upper() for v in terminals}))
        entry_m = _width(raw, "entry_m", fn_context)
        entry_x = _width(raw, "entry_x", fn_context)
        exit_m = _width(raw, "exit_m", fn_context)
        exit_x = _width(raw, "exit_x", fn_context)
        if (exit_m is None) != (exit_x is None):
            raise ValueError(f"{fn_context}: exit_m and exit_x must appear together")
        if boundary == "complete":
            if not evidence:
                raise ValueError(f"{fn_context}: complete boundary requires evidence")
            if entry_m is None or entry_x is None:
                raise ValueError(f"{fn_context}: complete boundary requires entry_m and entry_x")
            if not terminals:
                raise ValueError(f"{fn_context}: complete boundary requires terminal")
        variants = _parse_variants(raw, fn_context, boundary)
        if variants and entry_m is not None and entry_x is not None:
            if (variants[0].m, variants[0].x) != (entry_m, entry_x):
                raise ValueError(f"{fn_context}: first variant must match the primary entry widths")
        entry_class = str(raw.get("entry_class", "primary"))
        if entry_class not in VALID_ENTRY_CLASSES:
            raise ValueError(f"{fn_context}: unsupported entry_class {entry_class!r}")
        classification = str(raw.get("classification", "code"))
        if classification not in VALID_CLASSIFICATIONS:
            raise ValueError(f"{fn_context}: unsupported classification {classification!r}")
        unresolved = _str_list(raw, "unresolved", fn_context)
        if boundary == "complete" and unresolved:
            raise ValueError(f"{fn_context}: complete boundary cannot carry unresolved transfers")
        functions.append(
            InventoryFunction(
                name=name,
                bank=bank,
                addr=addr,
                emit=emit,
                inventory=inventory_only,
                size=size,
                ranges=ranges,
                entry_m=entry_m,
                entry_x=entry_x,
                exit_m=exit_m,
                exit_x=exit_x,
                boundary=boundary,
                terminals=terminals,
                evidence=evidence,
                variants=variants,
                entry_class=entry_class,
                classification=classification,
                callers=_str_list(raw, "callers", fn_context),
                unresolved=unresolved,
                caveats=_str_list(raw, "caveats", fn_context),
                note=str(raw.get("note", "")).strip(),
                raw=dict(raw),
            )
        )
    return Inventory(path, info, tuple(banks), tuple(overlaps), tuple(functions))


def load_inventory(root: Path) -> Inventory:
    return parse_symbols(root / "recomp" / "symbols.toml")


def physical_bank(bank: int, info: InventoryInfo) -> int:
    if info.mapper in {"lorom", "fast_lorom"} and info.physical_banks > 0:
        return bank % info.physical_banks
    return bank


def _function_intervals(fn: InventoryFunction) -> tuple[tuple[int, int], ...]:
    if fn.ranges:
        return tuple((r.start, r.end) for r in fn.ranges)
    if fn.size is None:
        return ()
    return ((fn.addr, fn.addr + fn.size),)


def validate_inventory(root: Path) -> Inventory:
    inventory = load_inventory(root)
    # LoROM physical banks in this project are exposed in both halves of the
    # cartridge space. Requiring the high mirror in each mirror list keeps the
    # physical/executing alias distinction explicit and auditable.
    for bank in inventory.banks:
        if inventory.info.mapper in {"lorom", "fast_lorom"}:
            expected_high = bank.bank + 0x80
            if expected_high not in bank.mirror_banks:
                raise ValueError(
                    f"{inventory.path}: bank {bank.bank:02x} missing LoROM high mirror {expected_high:02x}"
                )
            bad_mirrors = [
                mirror for mirror in bank.mirror_banks
                if mirror % inventory.info.physical_banks != bank.bank
            ]
            if bad_mirrors:
                raise ValueError(
                    f"{inventory.path}: bank {bad_mirrors[0]:02x} does not alias physical bank {bank.bank:02x}"
                )

    by_name = {fn.name: fn for fn in inventory.functions}
    overlap_pairs: set[frozenset[str]] = set()
    for group in inventory.overlaps:
        missing = sorted(set(group.members) - set(by_name))
        if missing:
            raise ValueError(f"{inventory.path}: overlap group references unknown functions {missing}")

    for fn in inventory.functions:
        for interval in _function_intervals(fn):
            if interval[1] > 0x10000:
                raise ValueError(f"{inventory.path}: {fn.name} range crosses its bank window")

    by_physical: dict[int, list[InventoryFunction]] = {}
    for fn in inventory.functions:
        by_physical.setdefault(physical_bank(fn.bank, inventory.info), []).append(fn)
    for bank, functions in by_physical.items():
        for index, left in enumerate(functions):
            left_intervals = _function_intervals(left)
            if not left_intervals:
                continue
            for right in functions[index + 1:]:
                right_intervals = _function_intervals(right)
                hit = any(
                    lstart < rend and rstart < lend
                    for lstart, lend in left_intervals
                    for rstart, rend in right_intervals
                )
                if hit:
                    overlap_pairs.add(frozenset((left.name, right.name)))

    covered_pairs: set[frozenset[str]] = set()
    for group in inventory.overlaps:
        members = set(group.members)
        for pair in overlap_pairs:
            if pair <= members:
                covered_pairs.add(pair)
    missing = sorted(
        tuple(sorted(pair)) for pair in overlap_pairs - covered_pairs
    )
    if missing:
        first = missing[0]
        raise ValueError(
            f"{inventory.path}: {first[1]} physically overlaps {first[0]} "
            "without explicit overlap metadata"
        )

    stale = []
    for index, group in enumerate(inventory.overlaps):
        members = set(group.members)
        if not any(pair <= members for pair in overlap_pairs):
            stale.append(index)
    if stale:
        raise ValueError(
            f"{inventory.path}: overlap group {stale[0]} does not describe a physical overlap"
        )
    return inventory
