#!/usr/bin/env python3
"""Validate generated cataclysm-dda.pot before pushing to Crowdin.

Refuses truncated templates (for example, when recursive C++ or Lua
extraction breaks) so `crowdin upload sources` cannot wipe existing
translations.
"""

from __future__ import annotations

import argparse
from dataclasses import dataclass
from pathlib import Path
import sys

DEFAULT_MIN_TOTAL = 95000
DEFAULT_MIN_CPP = 8000
DEFAULT_MIN_CPP_SUBDIR = 5000
DEFAULT_MIN_LUA = 60000
DEFAULT_SENTINELS = (
    "Saving game, this may take a while.",
)


@dataclass(frozen=True)
class PotStats:
    total_entries: int
    cpp_entries: int
    cpp_subdir_entries: int
    lua_entries: int
    found_sentinels: frozenset[str]


def _unescape_po_literal(quoted: str) -> str:
    if len(quoted) < 2 or quoted[0] != '"' or quoted[-1] != '"':
        return ""
    raw = quoted[1:-1]
    out: list[str] = []
    i = 0
    escapes = {
        "n": "\n",
        "t": "\t",
        "r": "\r",
        '"': '"',
        "\\": "\\",
    }
    while i < len(raw):
        ch = raw[i]
        if ch == "\\" and i + 1 < len(raw):
            nxt = raw[i + 1]
            out.append(escapes.get(nxt, nxt))
            i += 2
        else:
            out.append(ch)
            i += 1
    return "".join(out)


def scan_pot(pot_path: Path, sentinels: tuple[str, ...]) -> PotStats:
    sentinel_set = set(sentinels)
    found_sentinels: set[str] = set()

    total_entries = 0
    cpp_entries = 0
    cpp_subdir_entries = 0
    lua_entries = 0

    refs: list[str] = []
    msgid_parts: list[str] = []
    in_msgid = False
    obsolete = False

    def flush_entry() -> None:
        nonlocal total_entries, cpp_entries, cpp_subdir_entries, lua_entries
        nonlocal refs, msgid_parts, in_msgid, obsolete
        if not obsolete and msgid_parts:
            msgid = "".join(msgid_parts)
            if msgid:
                total_entries += 1
                if msgid in sentinel_set:
                    found_sentinels.add(msgid)
                has_cpp = False
                has_cpp_subdir = False
                has_lua = False
                for ref in refs:
                    file_part = ref.split(":", 1)[0]
                    if file_part.startswith("src/"):
                        has_cpp = True
                        if "/" in file_part[4:]:
                            has_cpp_subdir = True
                    if file_part.endswith(".lua"):
                        has_lua = True
                if has_cpp:
                    cpp_entries += 1
                if has_cpp_subdir:
                    cpp_subdir_entries += 1
                if has_lua:
                    lua_entries += 1
        refs = []
        msgid_parts = []
        in_msgid = False
        obsolete = False

    with pot_path.open("r", encoding="utf-8") as handle:
        for raw_line in handle:
            line = raw_line.rstrip("\r\n")
            if not line:
                flush_entry()
                continue
            if line.startswith("#~"):
                obsolete = True
                in_msgid = False
                continue
            if line.startswith("#: "):
                refs.extend(line[3:].split())
                in_msgid = False
                continue
            if line.startswith("msgid "):
                msgid_parts = [_unescape_po_literal(line[6:].strip())]
                in_msgid = True
                continue
            if in_msgid and line.startswith('"'):
                msgid_parts.append(_unescape_po_literal(line.strip()))
                continue
            in_msgid = False
        flush_entry()

    return PotStats(
        total_entries=total_entries,
        cpp_entries=cpp_entries,
        cpp_subdir_entries=cpp_subdir_entries,
        lua_entries=lua_entries,
        found_sentinels=frozenset(found_sentinels),
    )


def validate_stats(
    stats: PotStats,
    *,
    min_total: int,
    min_cpp: int,
    min_cpp_subdir: int,
    min_lua: int,
    sentinels: tuple[str, ...],
) -> list[str]:
    errors: list[str] = []
    if stats.total_entries < min_total:
        errors.append(
            f"total msgid count {stats.total_entries} < minimum {min_total}"
        )
    if stats.cpp_entries < min_cpp:
        errors.append(
            f"C++ (src/) msgid count {stats.cpp_entries} < minimum {min_cpp}"
        )
    if stats.cpp_subdir_entries < min_cpp_subdir:
        errors.append(
            f"nested C++ (src/*/) msgid count {stats.cpp_subdir_entries} "
            f"< minimum {min_cpp_subdir}"
        )
    if stats.lua_entries < min_lua:
        errors.append(
            f"Lua (*.lua) msgid count {stats.lua_entries} < minimum {min_lua}"
        )
    for sentinel in sentinels:
        if sentinel not in stats.found_sentinels:
            errors.append(f"missing sentinel msgid: {sentinel!r}")
    return errors


def parse_args(argv: list[str]) -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description=(
            "Validate cataclysm-dda.pot coverage before pushing to Crowdin."
        )
    )
    parser.add_argument("pot_path", type=Path, help="Path to POT file")
    parser.add_argument(
        "--min-total", type=int, default=DEFAULT_MIN_TOTAL
    )
    parser.add_argument("--min-cpp", type=int, default=DEFAULT_MIN_CPP)
    parser.add_argument(
        "--min-cpp-subdir", type=int, default=DEFAULT_MIN_CPP_SUBDIR
    )
    parser.add_argument("--min-lua", type=int, default=DEFAULT_MIN_LUA)
    parser.add_argument(
        "--sentinel",
        action="append",
        dest="sentinels",
        default=None,
        help="Required msgid (repeatable; overrides default sentinels)",
    )
    return parser.parse_args(argv)


def main(argv: list[str] | None = None) -> int:
    args = parse_args(sys.argv[1:] if argv is None else argv)
    if not args.pot_path.is_file():
        print(f"ERROR: POT file not found: {args.pot_path}", file=sys.stderr)
        return 1
    sentinels = (
        tuple(args.sentinels)
        if args.sentinels is not None
        else DEFAULT_SENTINELS
    )
    stats = scan_pot(args.pot_path, sentinels)
    errors = validate_stats(
        stats,
        min_total=args.min_total,
        min_cpp=args.min_cpp,
        min_cpp_subdir=args.min_cpp_subdir,
        min_lua=args.min_lua,
        sentinels=sentinels,
    )
    summary = (
        f"POT stats ({args.pot_path}): total={stats.total_entries}, "
        f"cpp={stats.cpp_entries}, cpp_subdir={stats.cpp_subdir_entries}, "
        f"lua={stats.lua_entries}"
    )
    if errors:
        print(f"ERROR: {summary}", file=sys.stderr)
        for err in errors:
            print(f"  - {err}", file=sys.stderr)
        return 1
    print(f"OK: {summary}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
