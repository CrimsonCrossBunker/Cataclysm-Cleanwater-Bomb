#!/usr/bin/env python3
"""Measure B0: SIM object archive unresolved symbols requiring legacy_frontends or UI libs."""

from __future__ import annotations

import argparse
from collections import defaultdict
from pathlib import Path
import json
import subprocess
import sys
import tempfile
from typing import Any

try:
    from check_arch_boundaries import ensure_no_obj_lua
except ImportError:  # pragma: no cover
    from tools.agent.check_arch_boundaries import ensure_no_obj_lua


REPO_ROOT = Path(__file__).resolve().parents[2]
DEFAULT_OBJ_DIR = Path("build/obj-dev")

# Directories under build/obj-* that do not belong to SIM (or are vendored/non-SIM layers).
SKIP_OBJ_TOP_DIRS = frozenset({
    "third-party",
    "lua",
    "sol",
    "chkjson",
    "obj-lua",
    "legacy_frontends",
    "scripting",
    "session",
})
SIM_ENTRY_OBJS = frozenset({"main.o"})

EXTERNAL_UI_C_PREFIXES = (
    "SDL_",
    "TTF_",
    "Mix_",
    "IMG_",
    "ImGui_",
    "ImTui",
    "ACS_",
)
EXTERNAL_UI_CURSES_EXACT = frozenset({
    "waddch",
    "waddnstr",
    "waddstr",
    "wattr_on",
    "wattr_off",
    "wattrset",
    "wmove",
    "wrefresh",
    "wnoutrefresh",
    "doupdate",
    "wgetch",
    "werase",
    "wclear",
    "newwin",
    "delwin",
    "initscr",
    "endwin",
    "start_color",
    "init_pair",
    "cbreak",
    "nocbreak",
    "noecho",
    "echo",
    "keypad",
    "nodelay",
    "timeout",
    "wtimeout",
    "mvwprintw",
    "mvprintw",
    "mvwhline",
    "mvwvline",
    "getmaxx",
    "getmaxy",
    "curs_set",
    "beep",
    "flash",
    "stdscr",
    "curscr",
    "LINES",
    "COLS",
})


def partition_objects(obj_dir: Path) -> tuple[list[Path], list[Path], list[Path]]:
    """Partition .o files under obj_dir into (sim_objs, legacy_frontend_objs, upper_non_ui_objs)."""
    resolved = obj_dir.resolve()
    ensure_no_obj_lua(resolved)
    if not resolved.is_dir():
        raise FileNotFoundError(f"Object directory does not exist: {resolved}")

    sim_objs: list[Path] = []
    lf_objs: list[Path] = []
    upper_objs: list[Path] = []

    for path in sorted(resolved.rglob("*.o")):
        if "obj-lua" in path.parts:
            raise ValueError(f"obj-lua is forbidden in link-wall checks: {path}")
        rel = path.relative_to(resolved)
        parts = rel.parts
        if len(parts) == 1:
            if parts[0] not in SIM_ENTRY_OBJS:
                sim_objs.append(path)
        elif parts[0] == "legacy_frontends":
            lf_objs.append(path)
        elif parts[0] in ("scripting", "session"):
            upper_objs.append(path)
        elif parts[0] not in SKIP_OBJ_TOP_DIRS:
            sim_objs.append(path)

    return sim_objs, lf_objs, upper_objs


def _nm_symbols(flag: str, targets: list[Path]) -> set[str]:
    """Run nm with given flag on target object/archive paths in chunks and return symbol set."""
    syms: set[str] = set()
    if not targets:
        return syms
    str_targets = [str(p) for p in targets]
    for i in range(0, len(str_targets), 200):
        chunk = str_targets[i:i + 200]
        out = subprocess.check_output(
            ["nm", flag, *chunk],
            text=True,
            errors="replace",
            stderr=subprocess.DEVNULL,
        )
        for line in out.splitlines():
            s = line.strip()
            if not s or s.endswith(":"):
                continue
            parts = s.split()
            if parts:
                syms.add(parts[-1])
    return syms


def _nm_archive_undefined_by_object(archive_path: Path) -> tuple[set[str], dict[str, list[str]]]:
    """Return (undefined_symbols_set, symbol -> sample referencing .o names) for archive."""
    out = subprocess.check_output(
        ["nm", "-A", "-u", str(archive_path)],
        text=True,
        errors="replace",
        stderr=subprocess.DEVNULL,
    )
    undef_set: set[str] = set()
    refs: dict[str, list[str]] = defaultdict(list)
    seen_pairs: set[tuple[str, str]] = set()
    for line in out.splitlines():
        s = line.strip()
        if not s:
            continue
        # Format: /path/to/libccb_sim.a:foo.o: U symbol_name
        # Split off last whitespace-separated token as symbol.
        parts = s.rsplit(None, 2)
        if len(parts) < 3:
            continue
        loc_part, _, sym = parts
        undef_set.add(sym)
        obj_name = loc_part.rstrip(":").split(":", 1)[-1]
        pair = (sym, obj_name)
        if pair not in seen_pairs and len(refs[sym]) < 5:
            seen_pairs.add(pair)
            refs[sym].append(obj_name)
    return undef_set, refs


def _demangle_batch(symbols: list[str]) -> dict[str, str]:
    if not symbols:
        return {}
    try:
        out = subprocess.check_output(
            ["c++filt"],
            input="\n".join(symbols) + "\n",
            text=True,
            errors="replace",
            stderr=subprocess.DEVNULL,
        )
        dem = out.splitlines()
        if len(dem) == len(symbols):
            return dict(zip(symbols, dem))
    except (OSError, subprocess.CalledProcessError):
        pass
    return {s: s for s in symbols}


def is_external_ui_symbol(mangled: str, demangled: str) -> bool:
    """Return True when an unresolved symbol references external UI/graphics/curses libraries."""
    if mangled.startswith(EXTERNAL_UI_C_PREFIXES) or mangled in EXTERNAL_UI_CURSES_EXACT:
        return True
    if (
        demangled.startswith(("catacurses::", "ImGui::", "ImTui"))
        or "catacurses::" in demangled
        or "ImGui::" in demangled
        or "ImTui::" in demangled
    ):
        return True
    return False


def analyze_sim_link_wall(obj_dir: Path, limit: int = 30) -> dict[str, Any]:
    """Archive SIM objects into a temporary libccb_sim.a and measure B0 UI link dependencies."""
    sim_objs, lf_objs, upper_objs = partition_objects(obj_dir)
    if not sim_objs:
        return {
            "available": False,
            "obj_dir": str(obj_dir),
            "sim_object_count": 0,
            "legacy_frontend_object_count": len(lf_objs),
            "upper_non_ui_object_count": len(upper_objs),
            "B0": 0,
            "lf_only_count": 0,
            "external_ui_count": 0,
            "top_symbols": [],
        }

    with tempfile.TemporaryDirectory(prefix="ccb_link_wall_") as tmp:
        archive = Path(tmp) / "libccb_sim.a"
        sim_strs = [str(p) for p in sim_objs]
        for i in range(0, len(sim_strs), 200):
            subprocess.check_call(
                ["ar", "qc", str(archive), *sim_strs[i:i + 200]],
                stdout=subprocess.DEVNULL,
                stderr=subprocess.DEVNULL,
            )
        subprocess.check_call(
            ["ranlib", str(archive)],
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )

        d_sim = _nm_symbols("--defined-only", [archive])
        u_sim, ref_map = _nm_archive_undefined_by_object(archive)

    d_lf = _nm_symbols("--defined-only", lf_objs)
    d_upper = _nm_symbols("--defined-only", upper_objs)

    unresolved = u_sim - d_sim
    lf_only_set = (unresolved & d_lf) - d_upper
    remaining_undef = sorted((unresolved - d_lf) - d_upper)
    rem_demangled = _demangle_batch(remaining_undef)
    ext_ui_list = [
        sym for sym in remaining_undef
        if is_external_ui_symbol(sym, rem_demangled.get(sym, sym))
    ]
    ext_ui_set = set(ext_ui_list)

    lf_only_list = sorted(lf_only_set)
    all_flagged = lf_only_list + ext_ui_list
    flagged_demangled = _demangle_batch(all_flagged)

    rows: list[dict[str, Any]] = []
    for sym in all_flagged:
        rows.append({
            "mangled": sym,
            "demangled": flagged_demangled.get(sym, sym),
            "category": "legacy_frontends" if sym in lf_only_set else "external_ui_lib",
            "referencing_objects": ref_map.get(sym, []),
        })
    rows.sort(key=lambda r: (r["category"], r["demangled"], r["mangled"]))

    return {
        "available": True,
        "obj_dir": str(obj_dir),
        "sim_object_count": len(sim_objs),
        "legacy_frontend_object_count": len(lf_objs),
        "upper_non_ui_object_count": len(upper_objs),
        "d_sim_count": len(d_sim),
        "u_sim_count": len(u_sim),
        "unresolved_count": len(unresolved),
        "B0": len(lf_only_list) + len(ext_ui_list),
        "lf_only_count": len(lf_only_list),
        "external_ui_count": len(ext_ui_list),
        "top_symbols": rows[:limit],
    }


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=REPO_ROOT)
    parser.add_argument("--obj-dir", type=Path, default=None)
    parser.add_argument("--limit", type=int, default=30)
    parser.add_argument("--json", action="store_true")
    args = parser.parse_args(argv)

    root = args.root.resolve()
    ensure_no_obj_lua(root)
    obj_dir = (args.obj_dir if args.obj_dir is not None else (root / DEFAULT_OBJ_DIR)).resolve()
    if not obj_dir.is_dir():
        print(f"Object directory not found: {obj_dir}", file=sys.stderr)
        return 2

    res = analyze_sim_link_wall(obj_dir, limit=args.limit)
    if args.json:
        print(json.dumps(res, indent=2))
    else:
        print(
            f"SIM Link Wall (B0): {res['B0']} "
            f"(legacy_frontends_only={res['lf_only_count']}, external_ui_lib={res['external_ui_count']}; "
            f"sim_objs={res['sim_object_count']}, lf_objs={res['legacy_frontend_object_count']})"
        )
        for row in res["top_symbols"]:
            objs = ", ".join(row["referencing_objects"][:3])
            print(f"  [{row['category']}] {row['demangled']} <- {objs}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
