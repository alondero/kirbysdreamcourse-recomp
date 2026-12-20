#!/usr/bin/env python3
"""Validate the Stage 0 whole-ROM inventory in recomp/symbols.toml."""

from __future__ import annotations

import argparse
import sys
from pathlib import Path

from decompilation_inventory import validate_inventory


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=Path.cwd())
    args = parser.parse_args(argv)
    try:
        inventory = validate_inventory(args.root)
    except (OSError, ValueError) as exc:
        print(f"inventory error: {exc}", file=sys.stderr)
        return 1
    print(
        "inventory ok: "
        f"{len(inventory.functions)} functions, "
        f"{len(inventory.banks)} physical banks, "
        f"{inventory.declared_bytes:,} ROM bytes attributed, "
        f"{inventory.unattributed_bytes:,} bytes unclassified"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
