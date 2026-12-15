#!/usr/bin/env python3
"""Measure B0: SIM object archive unresolved symbols requiring legacy_frontends
or UI libs."""

from __future__ import annotations

import argparse
from collections import Counter, defaultdict
from pathlib import Path
import json
import re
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

# Directories under build/obj-* that do not belong to SIM (or are
# vendored/non-SIM layers).
SKIP_OBJ_TOP_DIRS = frozenset(
    {
        "third-party",
        "lua",
        "sol",
        "chkjson",
        "obj-lua",
        "legacy_frontends",
        "scripting",
        "session",
    }
)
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
EXTERNAL_UI_CURSES_EXACT = frozenset(
    {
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
    }
)


def partition_objects(
    obj_dir: Path,
) -> tuple[list[Path], list[Path], list[Path]]:
    """Partition .o files under obj_dir into (sim_objs, legacy_frontend_objs,
    upper_non_ui_objs)."""
    resolved = obj_dir.resolve()
    ensure_no_obj_lua(resolved)
    if not resolved.is_dir():
        raise FileNotFoundError(f"Object directory does not exist: {resolved}")

    sim_objs: list[Path] = []
    lf_objs: list[Path] = []
    upper_objs: list[Path] = []

    for path in sorted(resolved.rglob("*.o")):
        if "obj-lua" in path.parts:
            raise ValueError(
                f"obj-lua is forbidden in link-wall checks: {path}"
            )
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
    """Run nm with given flag on target object/archive paths in chunks and
    return symbol set."""
    syms: set[str] = set()
    if not targets:
        return syms
    str_targets = [str(p) for p in targets]
    for i in range(0, len(str_targets), 200):
        chunk = str_targets[i: i + 200]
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


def _nm_archive_undefined_by_object(
    archive_path: Path,
) -> tuple[set[str], dict[str, list[str]]]:
    """Return (undefined_symbols_set, symbol -> sample referencing .o names)
    for archive."""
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
    """Return True when an unresolved symbol references external
    UI/graphics/curses libraries."""
    if (
        mangled.startswith(EXTERNAL_UI_C_PREFIXES) or
        mangled in EXTERNAL_UI_CURSES_EXACT
    ):
        return True
    if (
        demangled.startswith(("catacurses::", "ImGui::", "ImTui")) or
        "catacurses::" in demangled or
        "ImGui::" in demangled or
        "ImTui::" in demangled
    ):
        return True
    return False


def analyze_sim_link_wall(obj_dir: Path, limit: int = 30) -> dict[str, Any]:
    """Archive SIM objects into a temporary libccb_sim.a and measure B0 UI link
    dependencies."""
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
                ["ar", "qcT", str(archive), *sim_strs[i: i + 200]],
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
        sym
        for sym in remaining_undef
        if is_external_ui_symbol(sym, rem_demangled.get(sym, sym))
    ]

    lf_only_list = sorted(lf_only_set)
    all_flagged = lf_only_list + ext_ui_list
    flagged_demangled = _demangle_batch(all_flagged)

    rows: list[dict[str, Any]] = []
    for sym in all_flagged:
        rows.append(
            {
                "mangled": sym,
                "demangled": flagged_demangled.get(sym, sym),
                "category": "legacy_frontends"
                if sym in lf_only_set
                else "external_ui_lib",
                "referencing_objects": ref_map.get(sym, []),
            }
        )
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


UNDEF_REF_RE = re.compile(r"undefined reference to [`']([^`']+)[`']")
NON_UI_THIRD_PARTY_DIRS = frozenset({"flatbuffers", "fmt", "zstd"})
UI_THIRD_PARTY_DIRS = frozenset({"imgui", "imtui"})


def _partition_probe_objects(
    obj_dir: Path,
) -> dict[str, list[Path]]:
    """Partition build objects for full-SIM link probing without
    legacy_frontends or UI libs."""
    resolved = obj_dir.resolve()
    ensure_no_obj_lua(resolved)
    if not resolved.is_dir():
        raise FileNotFoundError(f"Object directory does not exist: {resolved}")

    buckets: dict[str, list[Path]] = {
        "sim": [],
        "non_ui_support": [],
        "legacy_frontends": [],
        "ui_third_party": [],
        "upper_scripting": [],
        "upper_session": [],
    }
    for path in sorted(resolved.rglob("*.o")):
        if "obj-lua" in path.parts:
            raise ValueError(
                f"obj-lua is forbidden in link-wall checks: {path}"
            )
        parts = path.relative_to(resolved).parts
        if len(parts) == 1:
            if parts[0] not in SIM_ENTRY_OBJS:
                buckets["sim"].append(path)
        elif parts[0] == "legacy_frontends":
            buckets["legacy_frontends"].append(path)
        elif parts[0] == "scripting":
            buckets["upper_scripting"].append(path)
        elif parts[0] == "session":
            buckets["upper_session"].append(path)
        elif parts[0] == "third-party":
            sub = parts[1] if len(parts) > 1 else ""
            if sub in UI_THIRD_PARTY_DIRS:
                buckets["ui_third_party"].append(path)
            elif sub in NON_UI_THIRD_PARTY_DIRS:
                buckets["non_ui_support"].append(path)
        elif parts[0] == "lua":
            buckets["non_ui_support"].append(path)
        elif parts[0] not in SKIP_OBJ_TOP_DIRS:
            buckets["sim"].append(path)
    return buckets


def _classify_probe_symbol(
    mangled: str,
    demangled: str,
    provider: str,
    ref_objs: list[str],
) -> tuple[str, str]:
    """Return (owner_subsystem, planned_wp) for an unresolved full-SIM
    link-probe symbol."""
    low = demangled.lower()
    if provider == "upper_scripting" or "lua_platform" in low:
        return "lua_script_hooks", "WP5.6"
    if (
        provider == "upper_session" or
        "world_session" in low or
        "dev_bridge" in low
    ):
        return "session_bridge", "WP6.4 / WP7.1"
    if provider == "external_ui_lib":
        return "external_ui_lib", "WP4.H-B"
    if provider == "legacy_frontends":
        if any(
            tok in low
            for tok in (
                "worldfactory",
                "options_manager",
                "copt",
                "uistatedata",
                "widget",
                "bodygraph",
                "character::initialize",
                "character::randomize",
                "add_profession_items",
                "pick_name",
                "debug_menu",
                "is_debug_character",
                "do_debug_quick_setup",
                "export_save_archive",
            )
        ):
            return "non_ui_reverse_logic", "WP4.H-B5"
        if any(
            tok in low
            for tok in (
                "legacy_frontends::menus",
                "popup",
                "query_",
                "uilist",
                "string_input",
                "number_input",
                "prompt",
                "choose_",
                "confirm_",
                "notify_",
                "trade_ui",
                "veh_interact",
                "gunmod",
                "computer_ui",
                "crafting_gui",
                "overmap_ui",
                "game_inventory",
                "inv_ui",
                "item_action_menu",
                "dialogue_window",
                "input_context",
            )
        ):
            return "prompts_and_menus_ui", "WP4.H-B6"
        if any(
            tok in low
            for tok in (
                "cata_tiles",
                "sdltiles",
                "draw_",
                "pixel_minimap",
                "tileset",
                "catacurses",
                "curses",
                "ui_adaptor",
                "ui_manager",
                "loading_ui",
                "panel_manager",
                "live_view",
                "render3d",
                "sfx::",
                "sound",
                "fullscreen",
                "animation",
                "weather_printable",
                "viewport",
            )
        ):
            return "viewport_presentation_and_audio", "WP4.H-B6 / WP4.6"
        if any(
            tok in low for tok in ("game::", "avatar_action::", "main_menu")
        ):
            return "game_shell", "WP4.6 / WP6.4"
        return "legacy_frontends_misc", "WP4.H-B"
    if any("mp_" in o for o in ref_objs):
        return "multiplayer_runtime", "WP5.0 / WP7.1"
    return "other_runtime", "WP7.1"


def run_sim_link_probe(
    obj_dir: Path,
    limit: int = 50,
) -> dict[str, Any]:
    """Invoke g++ linker on all SIM objects + non-UI support libs without
    legacy_frontends/UI libs (§4.9 #5)."""
    buckets = _partition_probe_objects(obj_dir)
    sim_objs = buckets["sim"]
    if not sim_objs:
        return {
            "available": False,
            "obj_dir": str(obj_dir),
            "linked_cleanly": False,
            "missing_count": 0,
            "by_provider": {},
            "by_planned_wp": {},
            "by_owner_subsystem": {},
            "missing_symbols": [],
        }

    d_lf = _nm_symbols("--defined-only", buckets["legacy_frontends"])
    d_ui_tp = _nm_symbols("--defined-only", buckets["ui_third_party"])
    d_scr = _nm_symbols("--defined-only", buckets["upper_scripting"])
    d_sess = _nm_symbols("--defined-only", buckets["upper_session"])

    with tempfile.TemporaryDirectory(prefix="ccb_link_probe_") as tmp:
        tmp_path = Path(tmp)
        stub_cpp = tmp_path / "probe_main.cpp"
        stub_obj = tmp_path / "probe_main.o"
        probe_bin = tmp_path / "sim_probe_bin"
        stub_cpp.write_text("int main() { return 0; }\n", encoding="utf-8")
        subprocess.check_call(
            ["g++", "-std=c++17", "-c", str(stub_cpp), "-o", str(stub_obj)],
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )

        # Build SIM archive briefly to capture exact referencing .o files via
        # nm -A -u.
        sim_archive = tmp_path / "libccb_sim_probe.a"
        sim_strs = [str(p) for p in sim_objs]
        for i in range(0, len(sim_strs), 200):
            subprocess.check_call(
                ["ar", "qcT", str(sim_archive), *sim_strs[i: i + 200]],
                stdout=subprocess.DEVNULL,
                stderr=subprocess.DEVNULL,
            )
        _, ref_map = _nm_archive_undefined_by_object(sim_archive)

        rsp_entries = [str(stub_obj), *sim_strs]
        if buckets["non_ui_support"]:
            sup_archive = tmp_path / "libccb_non_ui_support.a"
            sup_strs = [str(p) for p in buckets["non_ui_support"]]
            for i in range(0, len(sup_strs), 200):
                subprocess.check_call(
                    ["ar", "qcT", str(sup_archive), *sup_strs[i: i + 200]],
                    stdout=subprocess.DEVNULL,
                    stderr=subprocess.DEVNULL,
                )
            subprocess.check_call(
                ["ranlib", str(sup_archive)],
                stdout=subprocess.DEVNULL,
                stderr=subprocess.DEVNULL,
            )
            rsp_entries.append(str(sup_archive))

        rsp_file = tmp_path / "probe_inputs.rsp"
        rsp_file.write_text("\n".join(rsp_entries) + "\n", encoding="utf-8")

        link_cmd = [
            "g++",
            f"@{rsp_file}",
            "-Wl,--no-demangle",
            "-lz",
            "-lpthread",
            "-ldl",
            "-lm",
            "-o",
            str(probe_bin),
        ]
        proc = subprocess.run(
            link_cmd,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
            errors="replace",
            check=False,
        )

    linked_cleanly = proc.returncode == 0
    raw_missing: set[str] = set()
    if not linked_cleanly:
        for line in (proc.stderr + "\n" + proc.stdout).splitlines():
            m = UNDEF_REF_RE.search(line)
            if m:
                raw_missing.add(m.group(1).strip())

    sorted_missing = sorted(raw_missing)
    demangled_map = _demangle_batch(sorted_missing)

    by_provider: Counter[str] = Counter()
    by_wp: Counter[str] = Counter()
    by_owner: Counter[str] = Counter()
    rows: list[dict[str, Any]] = []

    for sym in sorted_missing:
        dem = demangled_map.get(sym, sym)
        if sym in d_lf:
            provider = "legacy_frontends"
        elif sym in d_ui_tp or is_external_ui_symbol(sym, dem):
            provider = "external_ui_lib"
        elif sym in d_scr:
            provider = "upper_scripting"
        elif sym in d_sess:
            provider = "upper_session"
        else:
            provider = "other"
        refs = ref_map.get(sym, [])
        owner, planned_wp = _classify_probe_symbol(sym, dem, provider, refs)
        by_provider[provider] += 1
        by_wp[planned_wp] += 1
        by_owner[owner] += 1
        rows.append(
            {
                "mangled": sym,
                "demangled": dem,
                "provider": provider,
                "owner_subsystem": owner,
                "planned_wp": planned_wp,
                "referencing_objects": refs,
            }
        )

    rows.sort(
        key=lambda r: (
            r["provider"],
            r["planned_wp"],
            r["owner_subsystem"],
            r["demangled"],
        )
    )
    return {
        "available": True,
        "obj_dir": str(obj_dir),
        "linked_cleanly": linked_cleanly,
        "linker_returncode": proc.returncode,
        "sim_object_count": len(sim_objs),
        "non_ui_support_object_count": len(buckets["non_ui_support"]),
        "excluded_legacy_frontend_object_count": len(
            buckets["legacy_frontends"]
        ),
        "excluded_ui_third_party_object_count": len(buckets["ui_third_party"]),
        "missing_count": len(rows),
        "by_provider": dict(sorted(by_provider.items())),
        "by_planned_wp": dict(sorted(by_wp.items())),
        "by_owner_subsystem": dict(sorted(by_owner.items())),
        "missing_symbols": rows[:limit] if limit > 0 else rows,
        "all_missing_symbols_count": len(rows),
    }


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=REPO_ROOT)
    parser.add_argument("--obj-dir", type=Path, default=None)
    parser.add_argument("--limit", type=int, default=30)
    parser.add_argument(
        "--link-probe",
        action="store_true",
        help="Invoke g++ linker on all SIM objects + non-UI support libs "
        "without legacy_frontends/UI libs (§4.9 #5).",
    )
    parser.add_argument(
        "--write-probe-inventory",
        type=Path,
        default=None,
        help="Write complete JSON inventory from --link-probe (all missing "
        "symbols, untruncated) to PATH.",
    )
    parser.add_argument("--json", action="store_true")
    args = parser.parse_args(argv)

    root = args.root.resolve()
    ensure_no_obj_lua(root)
    obj_dir = (
        args.obj_dir if args.obj_dir is not None else (root / DEFAULT_OBJ_DIR)
    ).resolve()
    if not obj_dir.is_dir():
        print(f"Object directory not found: {obj_dir}", file=sys.stderr)
        return 2

    if args.link_probe or args.write_probe_inventory is not None:
        full_probe = run_sim_link_probe(obj_dir, limit=0)
        if args.write_probe_inventory is not None:
            inv_path = args.write_probe_inventory.resolve()
            inv_path.parent.mkdir(parents=True, exist_ok=True)
            inv_path.write_text(
                json.dumps(full_probe, indent=2) + "\n", encoding="utf-8"
            )
        res = dict(full_probe)
        if args.limit > 0:
            res["missing_symbols"] = full_probe["missing_symbols"][
                : args.limit
            ]
        if args.json:
            print(json.dumps(res, indent=2))
        else:
            print(
                "SIM Full Link Probe (§4.9 #5): "
                f"linked_cleanly={res['linked_cleanly']}, "
                f"missing={res['missing_count']} "
                f"(sim_objs={res['sim_object_count']}, "
                f"excluded_lf={res['excluded_legacy_frontend_object_count']})"
            )
            print(f"  by_provider: {res['by_provider']}")
            print(f"  by_planned_wp: {res['by_planned_wp']}")
            print(f"  by_owner_subsystem: {res['by_owner_subsystem']}")
            for row in res["missing_symbols"]:
                objs = ", ".join(row["referencing_objects"][:3])
                print(
                    f"  [{row['provider']} | {row[(
                        'owner_subsystem'
                    )]} | {row['planned_wp']}] "
                    f"{row['demangled']} <- {objs}"
                )
        return 0

    res = analyze_sim_link_wall(obj_dir, limit=args.limit)
    if args.json:
        print(json.dumps(res, indent=2))
    else:
        print(
            f"SIM Link Wall (B0): {res['B0']} "
            f"(legacy_frontends_only={res[(
                'lf_only_coun'
                't'
            )]}, external_ui_lib={res['external_ui_count']}; "
            f"sim_objs={res['sim_object_count']}, "
            f"lf_objs={res['legacy_frontend_object_count']})"
        )
        for row in res["top_symbols"]:
            objs = ", ".join(row["referencing_objects"][:3])
            print(f"  [{row['category']}] {row['demangled']} <- {objs}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
