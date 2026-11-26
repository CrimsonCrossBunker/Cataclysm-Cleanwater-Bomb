#!/usr/bin/env python3
"""Unified R-Plan v2 refactor completion and ratchet gate.

Measures all R-Plan v2 §2.2 metrics across SIM scope (excluding obj-lua/ and
src/third-party/), supports --wp, --phase N, --final, --json,
--update-ratchet, and --compile-commands, and reports baseline, current,
phase target, final target, pass/fail, and top-20 offenders.
"""

from __future__ import annotations

import argparse
from collections import Counter
from dataclasses import dataclass, field
import json
import math
import multiprocessing as mp
import os
from pathlib import Path
import re
import subprocess
import sys
from typing import Any

import yaml

try:
    from check_arch_boundaries import (
        FORBIDDEN_SYSTEM_HEADERS,
        INCLUDE_RE,
        LEGACY_FRONTEND_HEADERS,
        check_repository as check_arch_boundaries_repo,
        ensure_no_obj_lua,
        strip_comments_and_strings,
    )
    from check_ui_blocking import (
        check_repository as check_ui_blocking_repo,
    )
    import check_include_hygiene
    import function_metrics
except ImportError:  # pragma: no cover
    from tools.agent.check_arch_boundaries import (
        FORBIDDEN_SYSTEM_HEADERS,
        INCLUDE_RE,
        LEGACY_FRONTEND_HEADERS,
        check_repository as check_arch_boundaries_repo,
        ensure_no_obj_lua,
        strip_comments_and_strings,
    )
    from tools.agent.check_ui_blocking import (
        check_repository as check_ui_blocking_repo,
    )
    from tools.agent import check_include_hygiene
    from tools.agent import function_metrics


REPO_ROOT = Path(__file__).resolve().parents[2]
DEFAULT_RATCHET = Path("ai/refactor/ratchet.json")
DEFAULT_EXEMPTIONS = Path("ai/refactor/exemptions.yml")
DEFAULT_L1_DOMAINS = Path("ai/refactor/l1-promoted-domains.txt")
DEFAULT_LUA_CONTRACT = Path("data/lua/reference/ccb_platform_api_v1.json")

SIM_SKIP_DIRS = function_metrics.SIM_SKIP_DIRS
NON_VENDORED_SKIP_DIRS = frozenset({"third-party", "lua", "sol", "chkjson", "obj-lua"})
SIM_ENTRY_FILES = function_metrics.SIM_ENTRY_FILES
SOURCE_SUFFIXES = function_metrics.SOURCE_SUFFIXES

H1_HEADERS = ("character.h", "map.h", "item.h", "vehicle.h", "npc.h")
PHASE_4_HEADER_LIMITS = {
    "src/character.h": 800,
    "src/item.h": 800,
    "src/map.h": 800,
    "src/vehicle.h": 800,
    "src/game.h": 600,
}

G1_PATTERNS: dict[str, re.Pattern[str]] = {
    "g->": re.compile(r"(?<![A-Za-z0-9_])g\s*->"),
    "get_map(": re.compile(r"\bget_map\s*\("),
    "reality_bubble(": re.compile(r"\breality_bubble\s*\("),
    "get_avatar(": re.compile(r"\bget_avatar\s*\("),
    "get_player_character(": re.compile(r"\bget_player_character\s*\("),
    "get_player_view(": re.compile(r"\bget_player_view\s*\("),
    "overmap_buffer": re.compile(r"\bovermap_buffer\b"),
}

G2_PATTERNS: dict[str, re.Pattern[str]] = {
    "get_creature_tracker(": re.compile(r"\bget_creature_tracker\s*\("),
    "get_talker_for(": re.compile(r"\bget_talker_for\s*\("),
    "get_event_bus(": re.compile(r"\bget_event_bus\s*\("),
    "get_weather(": re.compile(r"\bget_weather\s*\("),
    "get_timed_events(": re.compile(r"\bget_timed_events\s*\("),
    "get_globals(": re.compile(r"\bget_globals\s*\("),
    "get_item_wakeups(": re.compile(r"\bget_item_wakeups\s*\("),
    "get_stats(": re.compile(r"\bget_stats\s*\("),
    "get_achievements(": re.compile(r"\bget_achievements\s*\("),
    "get_scent(": re.compile(r"\bget_scent\s*\("),
    "get_memorial(": re.compile(r"\bget_memorial\s*\("),
    "get_scenario(": re.compile(r"\bget_scenario\s*\("),
}

G3_INCLUDE_RE = re.compile(
    r'^\s*#\s*include\s*[<"](?:[^">]*/)?(?:game|avatar)\.h[>"]',
    re.MULTILINE,
)

G4_PATTERNS: dict[str, re.Pattern[str]] = {
    "calendar::turn": re.compile(r"\bcalendar::turn\b"),
    "MAPBUFFER": re.compile(r"\bMAPBUFFER\b"),
    "world_generator": re.compile(r"\bworld_generator\b"),
    "active_world": re.compile(r"\bactive_world\b"),
    "zone_manager::get_manager(": re.compile(r"\bzone_manager::get_manager\s*\("),
    "mission::find/reserve": re.compile(
        r"\bmission::(?:find|reserve[A-Za-z0-9_]*)\s*\("
    ),
    "get_options(": re.compile(r"\bget_options\s*\("),
    "add_msg(": re.compile(r"\badd_msg\s*\("),
    "Messages::": re.compile(r"\bMessages::"),
    "global_rng": re.compile(
        r"(?<![.\w>:])(?<!->)\b(?:rng|rng_bits|one_in|x_in_y)\s*\("
    ),
}

U1_RE = re.compile(
    r"\b(?:string_input_popup_imgui|string_input_popup|number_input_popup)"
    r"(?:\s*<[^>\n]+>)?\s+popup\s*\("
    r"|\bquery_yn\s*\("
    r"|\bquery_ynq\s*\("
    r"|\builist\b"
    r"|\bpopup\s*\("
    r"|\bquery_popup\b"
    r"|\bstring_input_popup_imgui\b"
    r"|\bstring_input_popup\b"
    r"|\bnumber_input_popup\b"
    r"|\bget_input_event\s*\("
)

U2_RE = re.compile(
    r"\btry_headless_[A-Za-z0-9_]+\b|\bhas_active_ui_prompt_hook\b"
)

U3_EXTRA_UI_HEADERS = frozenset({
    "output_ui.h",
    "input_popup.h",
    "string_input_popup.h",
})
U3_CATACURSES_RE = re.compile(r"\bcatacurses::")

T1_RE = re.compile(r"\b(?:is_avatar|as_avatar)\s*\(")
T2_RE = re.compile(
    r"\b(?:is_npc|as_npc|is_monster|as_monster|as_character)\s*\("
    r"|\bdynamic_cast\s*<"
)

D1_RE = re.compile(r"\bactivity_handlers::")
D2_RE = re.compile(
    r"\bqueued_eocs\b"
    r"|\bqueued_global_effect_on_conditions\b"
    r"|\beffect_on_conditions::(?:process_[A-Za-z0-9_]*|queue_[A-Za-z0-9_]*|"
    r"prevent_death|avatar_death|load_new_character|load_existing_character|"
    r"write_[A-Za-z0-9_]*|finalize_all|reset|load|check_consistency)\b"
    r"|\beffect_on_condition::(?:activate|activate_activation_only|"
    r"check_deactivate|test_condition|apply_true_effects)\b"
)

D3_MP_DYNAMIC_CAST_RE = re.compile(r"\bdynamic_cast\s*<[^>]*activity_actor")
D3_MP_YOU_SUB_RE = re.compile(
    r'\bfix_you_verb\b'
    r'|\bmp_addressee_to_you\b'
    r'|\baction_msgs_pending\b'
    r'|\bhost_action_msgs_pending\b'
    r'|\.replace\s*\([^;\n]*"You"'
)
D3_IS_REMOTE_PLAYER_RE = re.compile(r"\bis_remote_player\s*\(")

D4_MOVE_LOGIC_RE = re.compile(
    r"\b(?:move_cost|open_door|vertical_move|climb_cost)\b"
)
D5_SESSION_CTRL_RE = re.compile(
    r"\bsession_controller\b|\bcontroller_state\b"
)
D5_ENTITY_HANDLE_RE = re.compile(r"\bstruct\s+entity_handle\b|\bentity_handle\b")

ROOT_FORBIDDEN_UI_FILES = frozenset({
    "sdlsound.cpp",
    "sound_backend_sdl3.cpp",
    "cursesport.cpp",
    "ncurses_def.cpp",
    "cata_imgui.cpp",
    "uilist.cpp",
    "popup.cpp",
    "widget.cpp",
    "tileset_loader.cpp",
    "surroundings_menu.cpp",
    "ui_manager.cpp",
    "render3d.cpp",
})


@dataclass
class MetricEvaluation:
    metric_id: str
    description: str
    baseline: int | float | None
    current: int | float
    phase_target: str
    final_target: str
    passed: bool
    offenders: list[dict[str, Any]] = field(default_factory=list)
    details: dict[str, Any] = field(default_factory=dict)


def _is_forbidden_system_header(inc_path: str) -> bool:
    for prefix in FORBIDDEN_SYSTEM_HEADERS:
        if prefix.endswith("/") or prefix.endswith(".h"):
            if inc_path.startswith(prefix) or inc_path == prefix:
                return True
        elif inc_path.startswith(prefix):
            return True
    return False


def _is_legacy_frontend_header(inc_path: str) -> bool:
    return (
        inc_path in LEGACY_FRONTEND_HEADERS
        or Path(inc_path).name in LEGACY_FRONTEND_HEADERS
        or inc_path.endswith("/imtui/imtui.h")
    )


def _scan_one_file(task: tuple[str, str]) -> dict[str, Any]:
    """Scan a single src/ file for regex, include, and line-count metrics."""
    abs_path_str, rel_posix = task
    path = Path(abs_path_str)
    raw = path.read_text(encoding="utf-8", errors="replace")
    raw_lines = raw.splitlines()
    line_count = len(raw_lines)
    stripped = strip_comments_and_strings(raw)
    stripped_lines = stripped.splitlines()

    parts = Path(rel_posix).parts
    # parts[0] == "src"
    in_legacy_frontends = len(parts) >= 2 and parts[1] == "legacy_frontends"
    in_sim = (
        len(parts) >= 2
        and parts[1] not in SIM_SKIP_DIRS
        and path.suffix in SOURCE_SUFFIXES
        and rel_posix not in SIM_ENTRY_FILES
    )
    in_mp = (
        rel_posix.startswith("src/domains/multiplayer/")
        or (len(parts) == 2 and parts[1].startswith("mp_") and path.suffix in SOURCE_SUFFIXES)
    )
    in_domains = len(parts) >= 2 and parts[1] == "domains"

    # H1 fanout applies to all non-vendored src/ files.
    h1_hits: list[str] = []
    domains_lua_inc = 0
    u3_hits = 0
    g3_hits = 0

    for raw_ln, code_ln in zip(raw_lines, stripped_lines):
        m = INCLUDE_RE.match(raw_ln)
        if not m:
            continue
        inc = m.group("path")
        inc_name = Path(inc).name
        if inc_name in H1_HEADERS:
            h1_hits.append(inc_name)
        if in_domains and inc_name.startswith("lua_platform"):
            domains_lua_inc += 1
        if in_sim:
            if inc_name in ("game.h", "avatar.h"):
                g3_hits += 1
            if (
                _is_legacy_frontend_header(inc)
                or _is_forbidden_system_header(inc)
                or inc_name in U3_EXTRA_UI_HEADERS
            ):
                u3_hits += 1

    # Exclude #include lines from code-level symbol matching.
    non_include_code = "\n".join(
        code_ln
        for raw_ln, code_ln in zip(raw_lines, stripped_lines)
        if not INCLUDE_RE.match(raw_ln)
    )

    res: dict[str, Any] = {
        "rel_posix": rel_posix,
        "suffix": path.suffix,
        "line_count": line_count,
        "in_sim": in_sim,
        "in_legacy_frontends": in_legacy_frontends,
        "h1_hits": h1_hits,
        "domains_lua_inc": domains_lua_inc,
        "g1": 0,
        "g2": 0,
        "g3": g3_hits,
        "g4": 0,
        "u1": 0,
        "u2": 0,
        "u3": u3_hits,
        "t1": 0,
        "t2": 0,
        "d1": 0,
        "d2": 0,
        "d3_dyn": 0,
        "d3_you": 0,
        "d3_remote": 0,
        "d5_sess": 0,
        "d5_handle": 0,
        "g1_sub": {},
        "g2_sub": {},
        "g4_sub": {},
    }

    if in_sim:
        g1_sub = {k: len(p.findall(non_include_code)) for k, p in G1_PATTERNS.items()}
        g2_sub = {k: len(p.findall(non_include_code)) for k, p in G2_PATTERNS.items()}
        g4_sub = {k: len(p.findall(non_include_code)) for k, p in G4_PATTERNS.items()}
        res["g1_sub"] = g1_sub
        res["g2_sub"] = g2_sub
        res["g4_sub"] = g4_sub
        res["g1"] = sum(g1_sub.values())
        res["g2"] = sum(g2_sub.values())
        res["g4"] = sum(g4_sub.values())
        res["u1"] = len(U1_RE.findall(non_include_code))
        res["u2"] = len(U2_RE.findall(non_include_code))
        res["u3"] += len(U3_CATACURSES_RE.findall(non_include_code))
        res["t1"] = len(T1_RE.findall(non_include_code))
        res["t2"] = len(T2_RE.findall(non_include_code))
        res["d1"] = len(D1_RE.findall(non_include_code))
        res["d2"] = len(D2_RE.findall(non_include_code))
        res["d3_remote"] = len(D3_IS_REMOTE_PLAYER_RE.findall(non_include_code))
        res["d5_sess"] = len(D5_SESSION_CTRL_RE.findall(non_include_code))
        res["d5_handle"] = len(D5_ENTITY_HANDLE_RE.findall(non_include_code))

    if in_mp:
        res["d3_dyn"] = len(D3_MP_DYNAMIC_CAST_RE.findall(non_include_code))
        res["d3_you"] = len(D3_MP_YOU_SUB_RE.findall(non_include_code))

    return res


def load_exemptions(path: Path) -> list[dict[str, Any]]:
    if not path.is_file():
        return []
    data = yaml.safe_load(path.read_text(encoding="utf-8")) or {}
    entries = data.get("exemptions", [])
    return entries if isinstance(entries, list) else []


def load_l1_promoted_domains(path: Path) -> list[str]:
    if not path.is_file():
        return []
    domains: list[str] = []
    for raw in path.read_text(encoding="utf-8").splitlines():
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        domains.append(line)
    return domains


def _evaluate_d4_d5_b1_b2_q(
    root: Path,
    func_res: function_metrics.MetricsResult,
    file_results: list[dict[str, Any]],
    l1_domains: list[str],
    run_slow_meta: bool,
) -> dict[str, Any]:
    """Evaluate structural checks D4, D5, B1, B2, and Q1-Q4."""
    # D4: Movement consolidation
    d4_violations: list[dict[str, Any]] = []
    has_movement_system = False
    for sub in ("src/sim", "src/domains"):
        base = root / sub
        if base.is_dir():
            for p in base.rglob("*"):
                if p.is_file() and p.suffix in SOURCE_SUFFIXES:
                    txt = p.read_text(encoding="utf-8", errors="replace")
                    if "MovementSystem::execute" in txt or (
                        "class MovementSystem" in txt and "execute(" in txt
                    ):
                        has_movement_system = True
                        break
        if has_movement_system:
            break
    if not has_movement_system:
        d4_violations.append({"file": "src/", "reason": "missing MovementSystem::execute", "value": 1})

    target_move_wrappers = {
        "game::walk_move",
        "game::vertical_move",
        "avatar_action::move",
    }
    decision_only_moves = {"npc::move", "monster::move"}
    for fn in func_res.functions:
        if fn.qualified_name in target_move_wrappers and fn.body_lines > 40:
            d4_violations.append({
                "file": f"{fn.path}:{fn.start_line}",
                "reason": f"{fn.qualified_name} has {fn.body_lines} lines (>40)",
                "value": fn.body_lines,
            })
        if fn.qualified_name in decision_only_moves:
            fpath = root / fn.path
            if fpath.is_file():
                lines = fpath.read_text(encoding="utf-8", errors="replace").splitlines()
                body = "\n".join(lines[max(0, fn.start_line - 1):fn.end_line])
                if D4_MOVE_LOGIC_RE.search(strip_comments_and_strings(body)):
                    d4_violations.append({
                        "file": f"{fn.path}:{fn.start_line}",
                        "reason": f"{fn.qualified_name} still contains terrain/door/stair logic",
                        "value": fn.body_lines,
                    })

    # D5: Control & handles
    d5_violations: list[dict[str, Any]] = []
    has_pcr = False
    for cand in (root / "src/player_control.h", root / "src/sim"):
        if cand.is_file():
            if "player_control_registry" in cand.read_text(encoding="utf-8", errors="replace"):
                has_pcr = True
        elif cand.is_dir():
            for p in cand.rglob("*.h"):
                if "player_control_registry" in p.read_text(encoding="utf-8", errors="replace"):
                    has_pcr = True
                    break
    if not has_pcr:
        d5_violations.append({"file": "src/player_control.h", "reason": "missing player_control_registry", "value": 1})

    sess_ctrl_hits = sum(r["d5_sess"] for r in file_results)
    handle_hits = sum(r["d5_handle"] for r in file_results)
    if sess_ctrl_hits > 0:
        d5_violations.append({"file": "src/sim/control/", "reason": "session_controller/controller_state references", "value": sess_ctrl_hits})
    if handle_hits > 0:
        d5_violations.append({"file": "src/protocol/handles.h", "reason": "parallel entity_handle references", "value": handle_hits})

    # B1: Build isolation in src/CMakeLists.txt
    cmake_file = root / "src/CMakeLists.txt"
    b1_violations: list[dict[str, Any]] = []
    if cmake_file.is_file():
        cm = cmake_file.read_text(encoding="utf-8", errors="replace")
        if "add_library(ccb_sim" not in cm or "domains" not in cm.split("add_library(ccb_sim", 1)[1].split(")", 1)[0]:
            b1_violations.append({"file": "src/CMakeLists.txt", "reason": "ccb_sim does not compile domains/ + activities/ + sim/", "value": 1})
        if "ccb_headless" not in cm:
            b1_violations.append({"file": "src/CMakeLists.txt", "reason": "missing ccb_headless target", "value": 1})
    else:
        b1_violations.append({"file": "src/CMakeLists.txt", "reason": "missing src/CMakeLists.txt", "value": 1})

    # B2: Existing gates
    arch_report = check_arch_boundaries_repo(root, strict_target=True)
    ui_report = check_ui_blocking_repo(root)
    meta_ok = True
    if run_slow_meta and (root / "ai/project-map.yml").is_file():
        proc = subprocess.run(
            [sys.executable, str(root / "tools/agent/check_project_metadata.py")],
            cwd=root,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
            check=False,
        )
        meta_ok = proc.returncode == 0

    # Q4: Lua contract
    lua_classes = 0
    lua_functions = 0
    lua_contract_ok = True
    lua_contract_path = root / DEFAULT_LUA_CONTRACT
    if lua_contract_path.is_file():
        ldata = json.loads(lua_contract_path.read_text(encoding="utf-8"))
        luals = ldata.get("lua_luals", {})
        lua_classes = int(luals.get("class_count", 0))
        lua_functions = int(luals.get("function_count", 0))
        if run_slow_meta:
            for script in (
                "tools/lua_api/check_luals_declarations.py",
                "tools/lua_api/check_platform_contract.py",
            ):
                sp = root / script
                if sp.is_file():
                    p = subprocess.run(
                        [sys.executable, str(sp)],
                        cwd=root,
                        stdout=subprocess.DEVNULL,
                        stderr=subprocess.DEVNULL,
                        check=False,
                    )
                    if p.returncode != 0:
                        lua_contract_ok = False

    # L1 domain promotion coverage
    domains_dir = root / "src/domains"
    all_domain_names = (
        sorted(d.name for d in domains_dir.iterdir() if d.is_dir())
        if domains_dir.is_dir()
        else []
    )
    promoted_set = set(l1_domains)
    unpromoted_domains = [d for d in all_domain_names if d not in promoted_set]
    if (root / "src/activities").is_dir() and "activities" not in promoted_set:
        unpromoted_domains.append("activities")

    manifest_path = root / "ai/refactor/include-cleaner-protected.yml"
    checker_path = root / "tools/agent/check_include_hygiene.py"
    include_hygiene_manifest_ok = (
        checker_path.is_file()
        and manifest_path.is_file()
        and not check_include_hygiene.verify_manifest(manifest_path)
    )

    return {
        "d4_violations": d4_violations,
        "d5_violations": d5_violations,
        "d5_total_refs": sess_ctrl_hits + handle_hits + (0 if has_pcr else 1),
        "b1_violations": b1_violations,
        "arch_errors": len(arch_report.errors),
        "arch_warnings": len(arch_report.warnings),
        "ui_errors": len(ui_report.errors),
        "ui_legacy_calls": ui_report.total_legacy_calls,
        "meta_ok": meta_ok,
        "lua_classes": lua_classes,
        "lua_functions": lua_functions,
        "lua_contract_ok": lua_contract_ok,
        "unpromoted_domains": unpromoted_domains,
        "include_hygiene_manifest_ok": include_hygiene_manifest_ok,
    }


def collect_metrics(
    root: Path,
    compile_commands: Path | None = None,
    exemptions_path: Path | None = None,
    l1_domains_path: Path | None = None,
    workers: int | None = None,
    run_slow_meta: bool = True,
) -> dict[str, Any]:
    """Scan repository and compute raw metrics dictionary."""
    resolved_root = root.resolve()
    ensure_no_obj_lua(resolved_root)

    src_dir = resolved_root / "src"
    if not src_dir.is_dir():
        raise FileNotFoundError(f"Missing src/ under {resolved_root}")

    scan_targets: list[tuple[str, str]] = []
    root_cpp_h_count = 0
    root_forbidden_ui_lua = 0

    for path in sorted(src_dir.rglob("*")):
        ensure_no_obj_lua(path)
        if not path.is_file() or path.suffix not in SOURCE_SUFFIXES:
            continue
        rel_parts = path.relative_to(src_dir).parts
        if rel_parts and rel_parts[0] in NON_VENDORED_SKIP_DIRS:
            continue
        rel_posix = path.relative_to(resolved_root).as_posix()
        if len(rel_parts) == 1:
            root_cpp_h_count += 1
            if (
                path.name in ROOT_FORBIDDEN_UI_FILES
                or path.name.endswith("_ui.cpp")
                or path.name.startswith("sdl_")
                or (path.name.startswith("lua_platform") and path.suffix == ".cpp")
            ):
                root_forbidden_ui_lua += 1
        scan_targets.append((str(path), rel_posix))

    n_workers = workers or min(4, os.cpu_count() or 2, max(1, len(scan_targets)))
    if n_workers <= 1 or len(scan_targets) < 32:
        file_results = [_scan_one_file(t) for t in scan_targets]
    else:
        ctx = mp.get_context("spawn")
        with ctx.Pool(processes=n_workers) as pool:
            file_results = pool.map(_scan_one_file, scan_targets)

    func_res = function_metrics.measure_repository(
        resolved_root,
        compile_commands=compile_commands,
        workers=workers,
    )

    exemptions = load_exemptions(exemptions_path or (resolved_root / DEFAULT_EXEMPTIONS))
    exempt_paths = {
        str(e.get("path"))
        for e in exemptions
        if isinstance(e, dict) and e.get("path")
    }
    l1_domains = load_l1_promoted_domains(
        l1_domains_path or (resolved_root / DEFAULT_L1_DOMAINS)
    )

    extra = _evaluate_d4_d5_b1_b2_q(
        resolved_root,
        func_res,
        file_results,
        l1_domains,
        run_slow_meta=run_slow_meta,
    )

    def top_offenders(key: str) -> list[dict[str, Any]]:
        rows = [
            {"file": r["rel_posix"], "count": r[key]}
            for r in file_results
            if r[key] > 0
        ]
        rows.sort(key=lambda x: (-x["count"], x["file"]))
        return rows[:20]

    h1_counts = Counter()
    for r in file_results:
        for h in r["h1_hits"]:
            h1_counts[h] += 1
    h1_per_header = {h: int(h1_counts.get(h, 0)) for h in H1_HEADERS}

    s2_over = [
        {"file": r["rel_posix"], "lines": r["line_count"]}
        for r in file_results
        if r["in_sim"] and r["suffix"] == ".cpp" and r["line_count"] > 1000
    ]
    s2_over.sort(key=lambda x: (-x["lines"], x["file"]))

    s3_over = [
        {"file": r["rel_posix"], "lines": r["line_count"]}
        for r in file_results
        if (
            r["in_sim"]
            and r["suffix"] == ".h"
            and r["line_count"] > 800
            and r["rel_posix"] not in exempt_paths
        )
    ]
    s3_over.sort(key=lambda x: (-x["lines"], x["file"]))

    phase4_header_lines = {
        rel: next((r["line_count"] for r in file_results if r["rel_posix"] == rel), 0)
        for rel in PHASE_4_HEADER_LIMITS
    }

    f1_funcs = [f for f in func_res.functions if f.body_lines >= 300]
    f2_funcs = [f for f in func_res.functions if f.body_lines >= 150]

    g1_val = sum(r["g1"] for r in file_results)
    g2_val = sum(r["g2"] for r in file_results)
    g3_val = sum(r["g3"] for r in file_results)
    g4_val = sum(r["g4"] for r in file_results)
    u1_val = sum(r["u1"] for r in file_results)
    u2_val = sum(r["u2"] for r in file_results)
    u3_val = sum(r["u3"] for r in file_results)
    t1_val = sum(r["t1"] for r in file_results)
    t2_val = sum(r["t2"] for r in file_results)
    d1_val = sum(r["d1"] for r in file_results)
    d2_val = sum(r["d2"] for r in file_results)
    d3_val = sum(r["d3_dyn"] + r["d3_you"] + r["d3_remote"] for r in file_results)
    domains_lua_inc = sum(r["domains_lua_inc"] for r in file_results)

    t3_item_methods = func_res.item_class.method_count
    t3_item_forbidden = func_res.item_class.forbidden_method_count
    t3_dispatch_chains = len(func_res.dispatch_chains)

    return {
        "function_metrics_mode": func_res.mode,
        "metrics": {
            "G1": g1_val,
            "G2": g2_val,
            "G3": g3_val,
            "G4": g4_val,
            "U1": u1_val,
            "U2": u2_val,
            "U3": u3_val,
            "T1": t1_val,
            "T2": t2_val,
            "T3_item_methods": t3_item_methods,
            "T3_item_forbidden_methods": t3_item_forbidden,
            "T3_dispatch_chains": t3_dispatch_chains,
            "F1": len(f1_funcs),
            "F2": len(f2_funcs),
            "S1": root_cpp_h_count,
            "S2": len(s2_over),
            "S3": len(s3_over),
            "H1_total": sum(h1_per_header.values()),
            "D1": d1_val,
            "D2": d2_val,
            "D3": d3_val,
            "D4": len(extra["d4_violations"]),
            "D5": extra["d5_total_refs"],
            "B1": len(extra["b1_violations"]),
            "B2": extra["arch_errors"] + extra["arch_warnings"] + extra["ui_errors"] + (0 if extra["meta_ok"] else 1),
            "Q4_lua_classes": extra["lua_classes"],
            "Q4_lua_functions": extra["lua_functions"],
        },
        "details": {
            "H1_per_header": h1_per_header,
            "root_forbidden_ui_and_lua": root_forbidden_ui_lua,
            "domains_lua_platform_includes": domains_lua_inc,
            "exemptions_count": len(exemptions),
            "phase4_header_lines": phase4_header_lines,
            "l1_promoted_domains": l1_domains,
            "unpromoted_domains": extra["unpromoted_domains"],
            "ui_legacy_calls": extra["ui_legacy_calls"],
            "ui_errors": extra["ui_errors"],
            "arch_errors": extra["arch_errors"],
            "arch_warnings": extra["arch_warnings"],
            "meta_ok": extra["meta_ok"],
            "lua_contract_ok": extra["lua_contract_ok"],
            "include_hygiene_manifest_ok": extra["include_hygiene_manifest_ok"],
            "q1_catch2_baseline_present": (resolved_root / "ai/refactor/catch2-baseline.json").is_file(),
            "q2_safety_nets_present": (
                (resolved_root / "tests/refactor_save_roundtrip_test.cpp").is_file()
                and (resolved_root / "tests/refactor_mp_replay_test.cpp").is_file()
                and (resolved_root / "tools/dev_mcp/scenario_regression.py").is_file()
            ),
            "q3_perf_baseline_present": (resolved_root / "ai/refactor/perf-baseline.json").is_file(),
            "item_class": {
                "method_count": t3_item_methods,
                "ui_methods": func_res.item_class.ui_methods,
                "ballistic_methods": func_res.item_class.ballistic_methods,
                "armor_methods": func_res.item_class.armor_methods,
            },
        },
        "offenders": {
            "G1": top_offenders("g1"),
            "G2": top_offenders("g2"),
            "G3": top_offenders("g3"),
            "G4": top_offenders("g4"),
            "U1": top_offenders("u1"),
            "U2": top_offenders("u2"),
            "U3": top_offenders("u3"),
            "T1": top_offenders("t1"),
            "T2": top_offenders("t2"),
            "T3_dispatch_chains": [
                {
                    "file": f"{c.path}:{c.start_line}",
                    "branches": c.branches,
                    "predicates": c.predicates,
                }
                for c in func_res.dispatch_chains[:20]
            ],
            "F1": [
                {
                    "file": f"{f.path}:{f.start_line}",
                    "name": f.qualified_name,
                    "lines": f.body_lines,
                }
                for f in f1_funcs[:20]
            ],
            "F2": [
                {
                    "file": f"{f.path}:{f.start_line}",
                    "name": f.qualified_name,
                    "lines": f.body_lines,
                }
                for f in f2_funcs[:20]
            ],
            "S2": s2_over[:20],
            "S3": s3_over[:20],
            "D1": top_offenders("d1"),
            "D2": top_offenders("d2"),
            "D3": [
                {"file": r["rel_posix"], "count": r["d3_dyn"] + r["d3_you"] + r["d3_remote"]}
                for r in sorted(
                    file_results,
                    key=lambda x: (-(x["d3_dyn"] + x["d3_you"] + x["d3_remote"]), x["rel_posix"]),
                )
                if (x_sum := r["d3_dyn"] + r["d3_you"] + r["d3_remote"]) > 0
            ][:20],
            "D4": extra["d4_violations"][:20],
            "D5": extra["d5_violations"][:20],
            "B1": extra["b1_violations"][:20],
        },
    }


def build_phase_thresholds(baseline: dict[str, Any]) -> dict[str, Any]:
    """Encode R-Plan v2 §2.3 phase thresholds + §2.2 final thresholds."""
    bm = baseline.get("metrics", {})
    bd = baseline.get("details", {})
    bh1 = bd.get("H1_per_header", {h: 0 for h in H1_HEADERS})
    g1_base = int(bm.get("G1", 0))
    t2_base = int(bm.get("T2", 0))
    q4_cls_base = max(1387, int(bm.get("Q4_lua_classes", 1387)))
    q4_fn_base = max(1804, int(bm.get("Q4_lua_functions", 1804)))
    return {
        "0": {
            "description": "P0: compile_commands + baseline + existing boundary/ui/lua gates",
            "Q4_lua_classes_min": q4_cls_base,
            "Q4_lua_functions_min": q4_fn_base,
        },
        "1": {
            "description": "P1: D1=0, D2=0, D5=0, root_forbidden_ui_and_lua=0, H1<=70% baseline",
            "D1": 0,
            "D2": 0,
            "D5": 0,
            "root_forbidden_ui_and_lua": 0,
            "H1_max_per_header": {
                h: math.floor(int(bh1.get(h, 0)) * 0.70) for h in H1_HEADERS
            },
        },
        "2": {
            "description": "P2: l1-promoted-domains.txt established; zero regressions",
            "require_l1_domains": ["core", "protocol", "sim"],
        },
        "3": {
            "description": "P3: D3=0, D4=0, U1=0, U2=0, U3=0, G1<=85% baseline",
            "D3": 0,
            "D4": 0,
            "U1": 0,
            "U2": 0,
            "U3": 0,
            "G1": math.floor(g1_base * 0.85),
        },
        "4": {
            "description": "P4: T1=0, T2<=40% baseline, T3=done, core headers <=800/600",
            "T1": 0,
            "T2": math.floor(t2_base * 0.40),
            "T3_item_methods": 150,
            "T3_item_forbidden_methods": 0,
            "T3_dispatch_chains": 0,
            "phase4_header_limits": PHASE_4_HEADER_LIMITS,
        },
        "5": {
            "description": "P5: F1=0, F2<=40, T2<=15% baseline, domains lua_platform*=0",
            "F1": 0,
            "F2": 40,
            "T2": math.floor(t2_base * 0.15),
            "domains_lua_platform_includes": 0,
        },
        "6": {
            "description": "P6: G1=G2=G3=G4=0, 100% domains & activities promoted to L1",
            "G1": 0,
            "G2": 0,
            "G3": 0,
            "G4": 0,
            "require_all_l1_promoted": True,
        },
        "7": {
            "description": "P7 / Final: All R-Plan v2 §2.2 hard targets",
            "final": True,
        },
    }


def evaluate_report(
    snapshot: dict[str, Any],
    ratchet: dict[str, Any],
    mode: str,
    phase: int | None = None,
) -> dict[str, Any]:
    """Compare snapshot against baseline, last ratchet, phase target, and final target."""
    baseline = ratchet.get("baseline") or snapshot
    last = ratchet.get("last") or baseline
    bm = baseline.get("metrics", {})
    lm = last.get("metrics", {})
    cm = snapshot["metrics"]
    cd = snapshot["details"]
    bd = baseline.get("details", {})

    t2_15 = math.floor(int(bm.get("T2", cm["T2"])) * 0.15)
    t2_40 = math.floor(int(bm.get("T2", cm["T2"])) * 0.40)
    g1_85 = math.floor(int(bm.get("G1", cm["G1"])) * 0.85)
    q4_cls_min = max(1387, int(bm.get("Q4_lua_classes", 1387)))
    q4_fn_min = max(1804, int(bm.get("Q4_lua_functions", 1804)))
    bh1 = bd.get("H1_per_header", cd["H1_per_header"])
    h1_70 = {h: math.floor(int(bh1.get(h, 0)) * 0.70) for h in H1_HEADERS}
    h1_50 = {h: math.floor(int(bh1.get(h, 0)) * 0.50) for h in H1_HEADERS}

    final_limits: dict[str, tuple[str, Any]] = {
        "G1": ("le", 0),
        "G2": ("le", 0),
        "G3": ("le", 0),
        "G4": ("le", 0),
        "U1": ("le", 0),
        "U2": ("le", 0),
        "U3": ("le", 0),
        "T1": ("le", 0),
        "T2": ("le", t2_15),
        "T3_item_methods": ("le", 150),
        "T3_item_forbidden_methods": ("le", 0),
        "T3_dispatch_chains": ("le", 0),
        "F1": ("le", 0),
        "F2": ("le", 40),
        "S1": ("le", 5),
        "S2": ("le", 0),
        "S3": ("le", 0),
        "H1_total": ("le", sum(h1_50.values())),
        "D1": ("le", 0),
        "D2": ("le", 0),
        "D3": ("le", 0),
        "D4": ("le", 0),
        "D5": ("le", 0),
        "B1": ("le", 0),
        "B2": ("le", 0),
        "Q4_lua_classes": ("ge", q4_cls_min),
        "Q4_lua_functions": ("ge", q4_fn_min),
    }

    phase_limits: dict[str, tuple[str, Any]] = {}
    if mode == "final" or (mode == "phase" and phase == 7):
        phase_limits = dict(final_limits)
    elif mode == "phase" and phase is not None:
        if phase == 0:
            phase_limits = {
                "Q4_lua_classes": ("ge", q4_cls_min),
                "Q4_lua_functions": ("ge", q4_fn_min),
            }
        elif phase == 1:
            phase_limits = {
                "D1": ("le", 0),
                "D2": ("le", 0),
                "D5": ("le", 0),
                "H1_total": ("le", sum(h1_70.values())),
            }
        elif phase == 3:
            phase_limits = {
                "D3": ("le", 0),
                "D4": ("le", 0),
                "U1": ("le", 0),
                "U2": ("le", 0),
                "U3": ("le", 0),
                "G1": ("le", g1_85),
            }
        elif phase == 4:
            phase_limits = {
                "T1": ("le", 0),
                "T2": ("le", t2_40),
                "T3_item_methods": ("le", 150),
                "T3_item_forbidden_methods": ("le", 0),
                "T3_dispatch_chains": ("le", 0),
            }
        elif phase == 5:
            phase_limits = {
                "F1": ("le", 0),
                "F2": ("le", 40),
                "T2": ("le", t2_15),
            }
        elif phase == 6:
            phase_limits = {
                "G1": ("le", 0),
                "G2": ("le", 0),
                "G3": ("le", 0),
                "G4": ("le", 0),
            }

    evaluations: list[MetricEvaluation] = []
    overall_passed = True

    for metric_id, (op, fin_val) in final_limits.items():
        cur_val = cm[metric_id]
        base_val = bm.get(metric_id)
        last_val = lm.get(metric_id)

        fin_str = f"<= {fin_val}" if op == "le" else f">= {fin_val}"
        if mode == "wp":
            if last_val is None:
                p_passed = True
                pt_str = "no-ratchet"
            elif op == "le":
                p_passed = cur_val <= last_val
                pt_str = f"<= {last_val} (ratchet)"
            else:
                p_passed = cur_val >= last_val
                pt_str = f">= {last_val} (ratchet)"
        elif metric_id in phase_limits:
            pop, pval = phase_limits[metric_id]
            pt_str = f"<= {pval}" if pop == "le" else f">= {pval}"
            p_passed = cur_val <= pval if pop == "le" else cur_val >= pval
        else:
            pt_str = "-"
            p_passed = True

        # Extra per-header / structural checks for H1, S3, B2, etc.
        extra_ok = True
        if mode in ("final", "phase") and metric_id == "H1_total":
            if mode == "final" or phase == 7:
                for h in H1_HEADERS:
                    if cd["H1_per_header"].get(h, 0) > h1_50[h]:
                        extra_ok = False
            elif phase == 1:
                for h in H1_HEADERS:
                    if cd["H1_per_header"].get(h, 0) > h1_70[h]:
                        extra_ok = False
        if (mode == "final" or (mode == "phase" and phase == 7)) and metric_id == "S3":
            if cd["exemptions_count"] > 5:
                extra_ok = False
        if (mode == "final" or (mode == "phase" and phase == 7)) and metric_id == "B2":
            if cd["ui_legacy_calls"] != 0 or not cd["lua_contract_ok"]:
                extra_ok = False

        passed = p_passed and extra_ok
        if not passed:
            overall_passed = False

        evaluations.append(
            MetricEvaluation(
                metric_id=metric_id,
                description=metric_id,
                baseline=base_val,
                current=cur_val,
                phase_target=pt_str,
                final_target=fin_str,
                passed=passed,
                offenders=snapshot["offenders"].get(metric_id, [])[:20],
            )
        )

    # Phase-specific non-scalar structural gates
    extra_failures: list[str] = []
    if mode == "phase" and phase == 0:
        if cd["arch_errors"] > 0:
            extra_failures.append(f"arch_boundaries errors={cd['arch_errors']} (expected 0)")
        if cd["ui_errors"] > 0:
            extra_failures.append(f"ui_blocking errors={cd['ui_errors']} (expected 0)")
        if not cd["lua_contract_ok"]:
            extra_failures.append("Lua contract check failed")
    elif mode == "phase" and phase == 1:
        if cd["root_forbidden_ui_and_lua"] > 0:
            extra_failures.append(
                f"root_forbidden_ui_and_lua={cd['root_forbidden_ui_and_lua']} (expected 0)"
            )
        if not cd.get("include_hygiene_manifest_ok", False):
            extra_failures.append("include-cleaner-protected.yml or check_include_hygiene.py missing/invalid")
    if (mode == "final" or (mode == "phase" and phase == 7)) and not cd.get("include_hygiene_manifest_ok", False):
        extra_failures.append("include-cleaner-protected.yml or check_include_hygiene.py missing/invalid")
    elif mode == "phase" and phase == 2:
        promoted = set(cd["l1_promoted_domains"])
        for req in ("core", "protocol", "sim"):
            if req not in promoted:
                extra_failures.append(f"l1-promoted-domains.txt missing '{req}'")
    elif mode == "phase" and phase == 4:
        for hdr, lim in PHASE_4_HEADER_LIMITS.items():
            actual = cd["phase4_header_lines"].get(hdr, 0)
            if actual > lim:
                extra_failures.append(f"{hdr} has {actual} lines (>{lim})")
    elif mode == "phase" and phase == 5:
        if cd["domains_lua_platform_includes"] > 0:
            extra_failures.append(
                f"domains lua_platform* includes={cd['domains_lua_platform_includes']} (expected 0)"
            )
    elif mode == "phase" and phase == 6:
        if cd["unpromoted_domains"]:
            extra_failures.append(
                f"unpromoted L1 domains remain: {cd['unpromoted_domains'][:10]}"
            )

    if extra_failures:
        overall_passed = False

    return {
        "mode": mode,
        "phase": phase,
        "function_metrics_mode": snapshot["function_metrics_mode"],
        "passed": overall_passed,
        "extra_failures": extra_failures,
        "details": cd,
        "evaluations": [
            {
                "id": ev.metric_id,
                "baseline": ev.baseline,
                "current": ev.current,
                "phase_target": ev.phase_target,
                "final_target": ev.final_target,
                "passed": ev.passed,
                "offenders": ev.offenders,
            }
            for ev in evaluations
        ],
    }


def format_report_table(report: dict[str, Any]) -> str:
    lines = [
        f"Refactor Completion Gate (mode={report['mode']}, phase={report['phase']}, "
        f"ast={report['function_metrics_mode']})",
        f"{'ID':<26} | {'Baseline':>10} | {'Current':>10} | {'Phase Target':<18} | {'Final Target':<14} | {'Status':<6}",
        f"{'-'*26}-+-{'-'*10}-+-{'-'*10}-+-{'-'*18}-+-{'-'*14}-+-{'-'*6}",
    ]
    for ev in report["evaluations"]:
        base_str = "-" if ev["baseline"] is None else str(ev["baseline"])
        status = "PASS" if ev["passed"] else "FAIL"
        lines.append(
            f"{ev['id']:<26} | {base_str:>10} | {str(ev['current']):>10} | "
            f"{ev['phase_target']:<18} | {ev['final_target']:<14} | {status:<6}"
        )
    if report["extra_failures"]:
        lines.append("Extra Failures:")
        for msg in report["extra_failures"]:
            lines.append(f"  - {msg}")
    failing_offenders = [
        ev for ev in report["evaluations"] if not ev["passed"] and ev["offenders"]
    ]
    if failing_offenders:
        lines.append("Top Offenders (failing metrics):")
        for ev in failing_offenders:
            lines.append(f"  [{ev['id']}]")
            for off in ev["offenders"][:20]:
                lines.append(f"    {off}")
    lines.append(f"Overall: {'PASSED' if report['passed'] else 'FAILED'}")
    return "\n".join(lines)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=REPO_ROOT)
    mode_group = parser.add_mutually_exclusive_group()
    mode_group.add_argument("--wp", action="store_true", help="Compare against ratchet last recorded values.")
    mode_group.add_argument("--phase", type=int, choices=range(0, 8), help="Check Phase N thresholds.")
    mode_group.add_argument("--final", action="store_true", help="Check R-Plan v2 §2.2 final thresholds.")
    parser.add_argument("--ratchet", type=Path, default=None)
    parser.add_argument("--exemptions", type=Path, default=None)
    parser.add_argument("--l1-domains", type=Path, default=None)
    parser.add_argument("--compile-commands", type=Path, default=None)
    parser.add_argument("--update-ratchet", action="store_true")
    parser.add_argument("--workers", type=int, default=None)
    parser.add_argument("--skip-slow-meta", action="store_true")
    parser.add_argument("--check-include-cleaner", action="store_true")
    parser.add_argument("--json", action="store_true")
    args = parser.parse_args()

    resolved_root = args.root.resolve()
    ensure_no_obj_lua(resolved_root)
    ratchet_path = (args.ratchet or (resolved_root / DEFAULT_RATCHET)).resolve()
    exemptions_path = (args.exemptions or (resolved_root / DEFAULT_EXEMPTIONS)).resolve()
    l1_path = (args.l1_domains or (resolved_root / DEFAULT_L1_DOMAINS)).resolve()
    cc_path = args.compile_commands.resolve() if args.compile_commands else None

    if args.final:
        mode = "final"
        phase = 7
    elif args.phase is not None:
        mode = "phase"
        phase = args.phase
    else:
        mode = "wp"
        phase = None

    ratchet: dict[str, Any] = {}
    if ratchet_path.is_file():
        ratchet = json.loads(ratchet_path.read_text(encoding="utf-8"))

    snapshot = collect_metrics(
        resolved_root,
        compile_commands=cc_path,
        exemptions_path=exemptions_path,
        l1_domains_path=l1_path,
        workers=args.workers,
        run_slow_meta=not args.skip_slow_meta,
    )
    report = evaluate_report(snapshot, ratchet, mode=mode, phase=phase)

    if args.check_include_cleaner:
        ih_cmd = [
            sys.executable,
            str(resolved_root / "tools/agent/check_include_hygiene.py"),
            "--root",
            str(resolved_root),
            "--check",
            "--dirs",
            "src/domains",
            "src/activities",
            "src/session",
            "src/scripting",
        ]
        if cc_path is not None:
            ih_cmd.extend(["--compile-commands", str(cc_path)])
        if args.workers:
            ih_cmd.extend(["--workers", str(args.workers)])
        ih_proc = subprocess.run(ih_cmd, cwd=resolved_root, check=False)
        if ih_proc.returncode != 0:
            report["extra_failures"].append("check_include_hygiene --check failed")
            report["passed"] = False

    if args.update_ratchet and report["passed"]:
        if "baseline" not in ratchet or (mode == "phase" and phase == 0):
            ratchet["schema_version"] = 1
            ratchet["baseline"] = {
                "function_metrics_mode": snapshot["function_metrics_mode"],
                "metrics": snapshot["metrics"],
                "details": {
                    "H1_per_header": snapshot["details"]["H1_per_header"],
                    "root_forbidden_ui_and_lua": snapshot["details"]["root_forbidden_ui_and_lua"],
                    "domains_lua_platform_includes": snapshot["details"]["domains_lua_platform_includes"],
                },
            }
            ratchet["phase_thresholds"] = build_phase_thresholds(ratchet["baseline"])
        ratchet["last"] = {
            "function_metrics_mode": snapshot["function_metrics_mode"],
            "metrics": snapshot["metrics"],
            "details": {
                "H1_per_header": snapshot["details"]["H1_per_header"],
                "root_forbidden_ui_and_lua": snapshot["details"]["root_forbidden_ui_and_lua"],
                "domains_lua_platform_includes": snapshot["details"]["domains_lua_platform_includes"],
            },
        }
        ratchet_path.parent.mkdir(parents=True, exist_ok=True)
        ratchet_path.write_text(json.dumps(ratchet, indent=2) + "\n", encoding="utf-8")

    if args.json:
        print(json.dumps(report, indent=2))
    else:
        print(format_report_table(report))

    return 0 if report["passed"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
