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
    from check_sim_link_wall import analyze_sim_link_wall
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
    from tools.agent.check_sim_link_wall import analyze_sim_link_wall
    from tools.agent import check_include_hygiene
    from tools.agent import function_metrics


REPO_ROOT = Path(__file__).resolve().parents[2]
DEFAULT_RATCHET = Path("ai/refactor/ratchet.json")
DEFAULT_EXEMPTIONS = Path("ai/refactor/exemptions.yml")
DEFAULT_L1_DOMAINS = Path("ai/refactor/l1-promoted-domains.txt")
DEFAULT_LUA_CONTRACT = Path("data/lua/reference/ccb_platform_api_v1.json")

SIM_SKIP_DIRS = function_metrics.SIM_SKIP_DIRS
NON_VENDORED_SKIP_DIRS = frozenset(
    {"third-party", "lua", "sol", "chkjson", "obj-lua"}
)
SIM_ENTRY_FILES = function_metrics.SIM_ENTRY_FILES
SOURCE_SUFFIXES = function_metrics.SOURCE_SUFFIXES

H1_HEADERS = ("character.h", "map.h", "item.h", "vehicle.h", "npc.h")
TRANSFERRED_DEBT_METRICS = ("G1", "G2", "G3", "G4", "T1", "T2", "F1", "F2")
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
    "zone_manager::get_manager(": re.compile(
        r"\bzone_manager::get_manager\s*\("
    ),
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

U1_LEGACY_RE = re.compile(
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
U1_RE = U1_LEGACY_RE

U2_LEGACY_RE = re.compile(
    r"\btry_headless_[A-Za-z0-9_]+\b|\bhas_active_ui_prompt_hook\b"
)
U2_RE = re.compile(
    r"\btry_headless_[A-Za-z0-9_]+\b"
    r"|\btry_choose_headless_[A-Za-z0-9_]+\b"
    r"|\bhas_active_ui_prompt_hook\b"
    r"|\b[A-Za-z0-9_]*_or_headless(?:_[A-Za-z0-9_]+)?\b"
    r"|\b(?:is|has|can|should|use|in|needs|allow|wants|check)_[A-Za-z0-"
    r"9_]*headless[A-Za-z0-9_]*\s*\("
    r"|\b(?!mon_headless_)[A-Za-z0-9_]*headless_(?:choose|menu|prompt|ui)[A-"
    r"Za-z0-9_]*\s*\("
    r"|\bg_in_headless_turn\b"
    r"|\bis_headless\b"
)
# R4.H-A4: Inlined SIM probes for attached prompt/presentation/bridge ports or
# scripted drivers
# outside src/sim/prompts/ and src/sim/session/ are headless UI-presence
# branches (U2).
U2_PORT_PROBE_RE = re.compile(
    r"\b[a-z0-9_]*_(?:prompt|presentation|bridge)_port\s*\("
    r"|\bactive_scripted_prompt_driver\s*\("
    r"|\bhas_interactive_prompt_ports\s*\("
)
U2_PORT_PROBE_SKIP_PREFIXES = ("src/sim/prompts/", "src/sim/session/")

U3_EXTRA_UI_HEADERS = frozenset(
    {
        "output_ui.h",
        "input_popup.h",
        "string_input_popup.h",
    }
)
U3_CATACURSES_RE = re.compile(r"\bcatacurses::")

T1_LEGACY_RE = re.compile(r"\b(?:is_avatar|as_avatar)\s*\(")
T1_PLAYER_FLAG_RE = re.compile(
    r"\b(?:requires_prompts|controllable_by_player)\b"
)
T1_RE = re.compile(
    r"\b(?:is_avatar|as_avatar|is_player_controlled|is_primary_player)\s*\("
    r"|\b(?:requires_prompts|controllable_by_player)\b"
)

T2_LEGACY_RE = re.compile(
    r"\b(?:is_npc|as_npc|is_monster|as_monster|as_character)\s*\("
    r"|\bdynamic_cast\s*<"
)
T2_ARCH_RE = re.compile(
    r"\b(?:is_monster_archetype|is_character_archetype|is_ai_controlled)\s*\("
    r"|\bActorArchetype::(?:monster|character)\b"
)
T2_RE = re.compile(
    r"\b(?:is_npc|as_npc|is_monster|as_monster|as_character"
    r"|is_monster_archetype|is_character_archetype|is_ai_controlled)\s*\("
    r"|\bdynamic_cast\s*<"
    r"|\bActorArchetype::(?:monster|character)\b"
)

K1_SYMBOL_PATTERNS: dict[str, re.Pattern[str]] = {
    "CommandDispatcher": re.compile(r"\bCommandDispatcher\b"),
    "ChoiceSpec": re.compile(r"\bChoiceSpec\b"),
    "MessageSink": re.compile(r"\bMessageSink\b"),
    "WorldRuntime": re.compile(r"\bWorldRuntime\b"),
}
K1_FWD_DECL_RE = re.compile(
    r"^\s*(?:class|struct)\s+(?:CommandDispatcher|ChoiceSpec|MessageSink|"
    r"WorldRuntime)\s*;\s*$"
)

ACTOR_CAPS_FILES = frozenset(
    {
        "src/sim/actors/actor_capabilities.h",
        "src/sim/actors/actor_capabilities.cpp",
    }
)
MP_REACHABLE_DOMAIN_PREFIXES = (
    "src/domains/movement/",
    "src/domains/combat/",
    "src/domains/crafting/",
    "src/domains/dialogue/",
    "src/domains/items/",
    "src/domains/iuse/",
    "src/domains/character/",
    "src/domains/multiplayer/",
    "src/session/multiplayer/",
    "src/mp_",
)
MP_REACHABLE_ACTIVITY_FILES = frozenset(
    {
        "src/activities/p1_move_pickup.cpp",
        "src/activities/p1_drop_stash_farm.cpp",
        "src/activities/p1_reload.cpp",
        "src/activities/p1_craft.cpp",
        "src/activities/p1_aim_ranged.cpp",
        "src/activities/p1_consume_sleep_unload.cpp",
        "src/activities/p1_insert_item.cpp",
    }
)
MP_REACHABLE_ROOT_RE = re.compile(
    r"^src/(?:pickup|ranged.*|melee.*|ballistics|throw|npctalk.*|crafting.*|"
    r"consume|avatar_action|handle_action.*)\.(?:h|cpp)$"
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
    r"\bfix_you_verb\b"
    r"|\bmp_addressee_to_you\b"
    r"|\baction_msgs_pending\b"
    r"|\bhost_action_msgs_pending\b"
    r'|\.replace\s*\([^;\n]*"You"'
)
D3_IS_REMOTE_PLAYER_RE = re.compile(r"\bis_remote_player\s*\(")

D4_MOVE_LOGIC_RE = re.compile(
    r"\b(?:move_cost|open_door|vertical_move|climb_cost)\b"
)
D5_SESSION_CTRL_RE = re.compile(r"\bsession_controller\b|\bcontroller_state\b")
D5_ENTITY_HANDLE_RE = re.compile(
    r"\bstruct\s+entity_handle\b|\bentity_handle\b"
)

ROOT_FORBIDDEN_UI_FILES = frozenset(
    {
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
    }
)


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
    norm = inc_path.replace("\\", "/").lstrip("./")
    return (
        norm.startswith("legacy_frontends/") or
        "/legacy_frontends/" in norm or
        inc_path in LEGACY_FRONTEND_HEADERS or
        Path(inc_path).name in LEGACY_FRONTEND_HEADERS or
        inc_path.endswith("/imtui/imtui.h")
    )


def _is_mp_reachable_sim_path(rel_posix: str) -> bool:
    return (
        rel_posix.startswith(MP_REACHABLE_DOMAIN_PREFIXES) or
        rel_posix in MP_REACHABLE_ACTIVITY_FILES or
        bool(MP_REACHABLE_ROOT_RE.match(rel_posix))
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
        len(parts) >= 2 and
        parts[1] not in SIM_SKIP_DIRS and
        path.suffix in SOURCE_SUFFIXES and
        rel_posix not in SIM_ENTRY_FILES
    )
    in_mp = (
        rel_posix.startswith("src/domains/multiplayer/") or
        rel_posix.startswith("src/session/multiplayer/") or
        (
            len(parts) == 2 and
            parts[1].startswith("mp_") and
            path.suffix in SOURCE_SUFFIXES
        )
    )
    in_domains = len(parts) >= 2 and parts[1] == "domains"
    in_k1_scope = not rel_posix.startswith(("src/sim/", "src/protocol/"))

    # H1 fanout applies to all non-vendored src/ files.
    h1_hits: list[str] = []
    domains_lua_inc = 0
    u3_hits = 0
    g3_hits = 0
    non_include_lines: list[str] = []
    k1_lines: list[str] = []
    u1_legacy_lines: dict[int, int] = {}

    for idx, (raw_ln, code_ln) in enumerate(
        zip(raw_lines, stripped_lines), start=1
    ):
        m = INCLUDE_RE.match(raw_ln)
        if m:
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
                    _is_legacy_frontend_header(inc) or
                    _is_forbidden_system_header(inc) or
                    inc_name in U3_EXTRA_UI_HEADERS
                ):
                    u3_hits += 1
            continue

        non_include_lines.append(code_ln)
        if in_sim:
            u1_cnt = len(U1_LEGACY_RE.findall(code_ln))
            if u1_cnt > 0:
                u1_legacy_lines[idx] = u1_cnt
        if in_k1_scope and not K1_FWD_DECL_RE.match(code_ln):
            k1_lines.append(code_ln)

    non_include_code = "\n".join(non_include_lines)
    k1_code = "\n".join(k1_lines)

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
        "u1_legacy": sum(u1_legacy_lines.values()),
        "u1_legacy_lines": u1_legacy_lines,
        "u2_legacy": 0,
        "u2_port_probes": 0,
        "u2": 0,
        "u3": u3_hits,
        "t1_legacy": 0,
        "t1": 0,
        "t2_legacy": 0,
        "t2": 0,
        "d1": 0,
        "d2": 0,
        "d3_dyn": 0,
        "d3_you": 0,
        "d3_remote": 0,
        "d5_sess": 0,
        "d5_handle": 0,
        "k1": 0,
        "k1_sub": {},
        "k1_mp_host_cmd": False,
        "k1_mcp_cmd": False,
        "g1_sub": {},
        "g2_sub": {},
        "g4_sub": {},
    }

    if in_sim:
        g1_sub = {
            k: len(p.findall(non_include_code)) for k, p in G1_PATTERNS.items()
        }
        g2_sub = {
            k: len(p.findall(non_include_code)) for k, p in G2_PATTERNS.items()
        }
        g4_sub = {
            k: len(p.findall(non_include_code)) for k, p in G4_PATTERNS.items()
        }
        res["g1_sub"] = g1_sub
        res["g2_sub"] = g2_sub
        res["g4_sub"] = g4_sub
        res["g1"] = sum(g1_sub.values())
        res["g2"] = sum(g2_sub.values())
        res["g4"] = sum(g4_sub.values())
        res["u2_legacy"] = len(U2_LEGACY_RE.findall(non_include_code))
        u2_probes = (
            0
            if rel_posix.startswith(U2_PORT_PROBE_SKIP_PREFIXES)
            else len(U2_PORT_PROBE_RE.findall(non_include_code))
        )
        res["u2_port_probes"] = u2_probes
        res["u2"] = len(U2_RE.findall(non_include_code)) + u2_probes
        res["u3"] += len(U3_CATACURSES_RE.findall(non_include_code))
        t1_leg = len(T1_LEGACY_RE.findall(non_include_code))
        res["t1_legacy"] = t1_leg
        res["t1"] = (
            t1_leg
            if rel_posix in ACTOR_CAPS_FILES
            else len(T1_RE.findall(non_include_code))
        )
        t2_leg = len(T2_LEGACY_RE.findall(non_include_code))
        res["t2_legacy"] = t2_leg
        res["t2"] = (
            t2_leg
            if rel_posix in ACTOR_CAPS_FILES
            else len(T2_RE.findall(non_include_code))
        )
        res["d1"] = len(D1_RE.findall(non_include_code))
        res["d2"] = len(D2_RE.findall(non_include_code))
        res["d3_remote"] = len(
            D3_IS_REMOTE_PLAYER_RE.findall(non_include_code)
        )
        res["d5_sess"] = len(D5_SESSION_CTRL_RE.findall(non_include_code))
        res["d5_handle"] = len(D5_ENTITY_HANDLE_RE.findall(non_include_code))

    if in_k1_scope:
        k1_sub = {
            k: len(p.findall(k1_code)) for k, p in K1_SYMBOL_PATTERNS.items()
        }
        res["k1_sub"] = k1_sub
        res["k1"] = sum(k1_sub.values())
        has_cmd = k1_sub["CommandDispatcher"] > 0
        if has_cmd and (
            (
                rel_posix.startswith(
                    ("src/domains/multiplayer/", "src/session/multiplayer/")
                ) and
                "host" in path.name
            ) or
            (
                len(parts) == 2 and
                parts[1].startswith("mp_") and
                "host" in path.name
            )
        ):
            res["k1_mp_host_cmd"] = True
        if has_cmd and rel_posix in (
            "src/dev_bridge.cpp",
            "src/session/dev_bridge.cpp",
        ):
            res["k1_mcp_cmd"] = True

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
        d4_violations.append(
            {
                "file": "src/",
                "reason": "missing MovementSystem::execute",
                "value": 1,
            }
        )

    target_move_wrappers = {
        "game::walk_move",
        "game::vertical_move",
        "avatar_action::move",
    }
    decision_only_moves = {"npc::move", "monster::move"}
    for fn in func_res.functions:
        if fn.qualified_name in target_move_wrappers and fn.body_lines > 40:
            d4_violations.append(
                {
                    "file": f"{fn.path}:{fn.start_line}",
                    "reason": f"{fn.qualified_name} has {fn.body_lines} lines "
                              "(>40)",
                    "value": fn.body_lines,
                }
            )
        if fn.qualified_name in decision_only_moves:
            fpath = root / fn.path
            if fpath.is_file():
                lines = fpath.read_text(
                    encoding="utf-8", errors="replace"
                ).splitlines()
                body = "\n".join(
                    lines[max(0, fn.start_line - 1): fn.end_line]
                )
                if D4_MOVE_LOGIC_RE.search(strip_comments_and_strings(body)):
                    d4_violations.append(
                        {
                            "file": f"{fn.path}:{fn.start_line}",
                            "reason": (
                                f"{fn.qualified_name} still contains terrain/"
                                "door/stair logic"
                            ),
                            "value": fn.body_lines,
                        }
                    )

    # D5: Control & handles
    d5_violations: list[dict[str, Any]] = []
    has_pcr = False
    for cand in (root / "src/player_control.h", root / "src/sim"):
        if cand.is_file():
            if "player_control_registry" in cand.read_text(
                encoding="utf-8", errors="replace"
            ):
                has_pcr = True
        elif cand.is_dir():
            for p in cand.rglob("*.h"):
                if "player_control_registry" in p.read_text(
                    encoding="utf-8", errors="replace"
                ):
                    has_pcr = True
                    break
    if not has_pcr:
        d5_violations.append(
            {
                "file": "src/player_control.h",
                "reason": "missing player_control_registry",
                "value": 1,
            }
        )

    sess_ctrl_hits = sum(r["d5_sess"] for r in file_results)
    handle_hits = sum(r["d5_handle"] for r in file_results)
    if sess_ctrl_hits > 0:
        d5_violations.append(
            {
                "file": "src/sim/control/",
                "reason": "session_controller/controller_state references",
                "value": sess_ctrl_hits,
            }
        )
    if handle_hits > 0:
        d5_violations.append(
            {
                "file": "src/protocol/handles.h",
                "reason": "parallel entity_handle references",
                "value": handle_hits,
            }
        )

    # B1: Build isolation in src/CMakeLists.txt
    cmake_file = root / "src/CMakeLists.txt"
    b1_violations: list[dict[str, Any]] = []
    if cmake_file.is_file():
        cm = cmake_file.read_text(encoding="utf-8", errors="replace")
        if (
            "add_library(ccb_sim" not in cm or
            "domains" not in
            cm.split("add_library(ccb_sim", 1)[1].split(")", 1)[0]
        ):
            b1_violations.append(
                {
                    "file": "src/CMakeLists.txt",
                    "reason": "ccb_sim does not compile domains/ + activities/"
                    " + sim/",
                    "value": 1,
                }
            )
        if "ccb_headless" not in cm:
            b1_violations.append(
                {
                    "file": "src/CMakeLists.txt",
                    "reason": "missing ccb_headless target",
                    "value": 1,
                }
            )
    else:
        b1_violations.append(
            {
                "file": "src/CMakeLists.txt",
                "reason": "missing src/CMakeLists.txt",
                "value": 1,
            }
        )

    # B2: Existing gates
    arch_report = check_arch_boundaries_repo(root, strict_target=True)
    ui_report = check_ui_blocking_repo(root)
    meta_ok = True
    if run_slow_meta and (root / "ai/project-map.yml").is_file():
        proc = subprocess.run(
            [
                sys.executable,
                str(root / "tools/agent/check_project_metadata.py"),
            ],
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
        checker_path.is_file() and
        manifest_path.is_file() and
        not check_include_hygiene.verify_manifest(manifest_path)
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


def compute_frontend_to_sim_line_transfer(
    root: Path,
    base_rev: str,
) -> dict[str, Any]:
    """Verify §4.9 #2 condition: lf_net_deleted >= ceil(0.8 * sim_net_added)
    and sim_net_added > 0."""
    resolved_root = root.resolve()
    ensure_no_obj_lua(resolved_root)

    proc = subprocess.run(
        ["git", "diff", "--numstat", "--no-renames", base_rev, "--", "src/"],
        cwd=resolved_root,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
        errors="replace",
        check=False,
    )
    if proc.returncode != 0:
        return {
            "base_rev": base_rev,
            "eligible": False,
            "error": proc.stderr.strip() or
            f"git diff --numstat failed for {base_rev}",
            "sim_added": 0,
            "sim_deleted": 0,
            "sim_net_added": 0,
            "lf_added": 0,
            "lf_deleted": 0,
            "lf_net_deleted": 0,
            "required_lf_net_deleted": 0,
        }

    def is_sim_rel(rel: str) -> bool:
        p = Path(rel)
        parts = p.parts
        if len(parts) < 2 or parts[0] != "src":
            return False
        if parts[1] in SIM_SKIP_DIRS:
            return False
        if p.suffix not in SOURCE_SUFFIXES:
            return False
        return rel not in SIM_ENTRY_FILES

    def is_lf_rel(rel: str) -> bool:
        p = Path(rel)
        return (
            rel.startswith("src/legacy_frontends/") and
            p.suffix in SOURCE_SUFFIXES
        )

    sim_added = 0
    sim_deleted = 0
    lf_added = 0
    lf_deleted = 0

    for line in proc.stdout.splitlines():
        parts = line.split("\t")
        if len(parts) < 3:
            continue
        add_s, del_s, rel = (
            parts[0].strip(),
            parts[1].strip(),
            parts[2].strip(),
        )
        if add_s == "-" or del_s == "-" or "obj-lua" in rel:
            continue
        add_n = int(add_s)
        del_n = int(del_s)
        if is_sim_rel(rel):
            sim_added += add_n
            sim_deleted += del_n
        elif is_lf_rel(rel):
            lf_added += add_n
            lf_deleted += del_n

    # When comparing a base commit against working tree, also count untracked
    # new src/ files.
    if ".." not in base_rev:
        uproc = subprocess.run(
            [
                "git",
                "ls-files",
                "--others",
                "--exclude-standard",
                "--",
                "src/",
            ],
            cwd=resolved_root,
            stdout=subprocess.PIPE,
            stderr=subprocess.DEVNULL,
            text=True,
            errors="replace",
            check=False,
        )
        if uproc.returncode == 0:
            for raw in uproc.stdout.splitlines():
                rel = raw.strip()
                if not rel or "obj-lua" in rel:
                    continue
                fpath = resolved_root / rel
                if not fpath.is_file():
                    continue
                n_lines = len(
                    fpath.read_text(
                        encoding="utf-8", errors="replace"
                    ).splitlines()
                )
                if is_sim_rel(rel):
                    sim_added += n_lines
                elif is_lf_rel(rel):
                    lf_added += n_lines

    sim_net_added = sim_added - sim_deleted
    lf_net_deleted = lf_deleted - lf_added
    required_lf_net_deleted = (
        math.ceil(0.8 * sim_net_added - 1e-9) if sim_net_added > 0 else 0
    )
    eligible = sim_net_added > 0 and lf_net_deleted >= required_lf_net_deleted
    return {
        "base_rev": base_rev,
        "eligible": eligible,
        "error": "",
        "sim_added": sim_added,
        "sim_deleted": sim_deleted,
        "sim_net_added": sim_net_added,
        "lf_added": lf_added,
        "lf_deleted": lf_deleted,
        "lf_net_deleted": lf_net_deleted,
        "required_lf_net_deleted": required_lf_net_deleted,
    }


def collect_metrics(
    root: Path,
    compile_commands: Path | None = None,
    exemptions_path: Path | None = None,
    l1_domains_path: Path | None = None,
    workers: int | None = None,
    run_slow_meta: bool = True,
    obj_dir: Path | None = None,
    files: list[Path] | None = None,
    wp_base: str | None = None,
    ratchet_path: Path | None = None,
) -> dict[str, Any]:
    """Scan repository (or selected files) and compute raw v2.2 metrics
    dictionary."""
    resolved_root = root.resolve()
    ensure_no_obj_lua(resolved_root)

    src_dir = resolved_root / "src"
    if not src_dir.is_dir():
        raise FileNotFoundError(f"Missing src/ under {resolved_root}")

    scan_targets: list[tuple[str, str]] = []
    root_cpp_h_count = 0
    root_forbidden_ui_lua = 0

    selected_paths: list[Path] | None = None
    if files is not None:
        selected_paths = []
        selected_set: set[str] = set()
        for fp in files:
            rfp = fp.resolve()
            ensure_no_obj_lua(rfp)
            if not rfp.is_file():
                continue
            rel_posix = rfp.relative_to(resolved_root).as_posix()
            if rel_posix in selected_set:
                continue
            selected_set.add(rel_posix)
            selected_paths.append(rfp)
            scan_targets.append((str(rfp), rel_posix))
    else:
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
                    path.name in ROOT_FORBIDDEN_UI_FILES or
                    path.name.endswith("_ui.cpp") or
                    path.name.startswith("sdl_") or
                    (
                        path.name.startswith("lua_platform") and
                        path.suffix == ".cpp"
                    )
                ):
                    root_forbidden_ui_lua += 1
            scan_targets.append((str(path), rel_posix))

    n_workers = workers or min(
        4, os.cpu_count() or 2, max(1, len(scan_targets))
    )
    if n_workers <= 1 or len(scan_targets) < 32:
        file_results = [_scan_one_file(t) for t in scan_targets]
    else:
        ctx = mp.get_context("spawn")
        with ctx.Pool(processes=n_workers) as pool:
            file_results = pool.map(_scan_one_file, scan_targets)

    func_res = function_metrics.measure_repository(
        resolved_root,
        compile_commands=compile_commands,
        files=selected_paths,
        workers=workers,
    )

    exemptions = load_exemptions(
        exemptions_path or (resolved_root / DEFAULT_EXEMPTIONS)
    )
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
        run_slow_meta=run_slow_meta and files is None,
    )

    # Combine libclang U1 callgraph hits and U1_LEGACY_RE per (file, line)
    # without double-counting.
    u1_ast_by_file_line: dict[str, Counter[int]] = {}
    u1_ast_by_file_total: Counter[str] = Counter()
    for call in func_res.u1_calls:
        fpath = call["path"]
        ln = int(call["line"])
        u1_ast_by_file_line.setdefault(fpath, Counter())[ln] += 1
        u1_ast_by_file_total[fpath] += 1

    u4_by_file: Counter[str] = Counter()
    u4_mp_by_file: Counter[str] = Counter()
    u4_calls_filtered: list[dict[str, Any]] = []
    u5_by_file: Counter[str] = Counter()
    u5_calls_filtered: list[dict[str, Any]] = []
    v1_by_file: Counter[str] = Counter()
    v1_calls_filtered: list[dict[str, Any]] = []
    sim_paths_scanned = {r["rel_posix"] for r in file_results if r["in_sim"]}
    for call in func_res.u4_calls:
        fpath = call["path"]
        if files is not None and fpath not in sim_paths_scanned:
            continue
        u4_calls_filtered.append(call)
        u4_by_file[fpath] += 1
        if _is_mp_reachable_sim_path(fpath):
            u4_mp_by_file[fpath] += 1
    for call in func_res.u5_calls:
        fpath = call["path"]
        if files is not None and fpath not in sim_paths_scanned:
            continue
        u5_calls_filtered.append(call)
        u5_by_file[fpath] += 1
    for call in func_res.v1_calls:
        fpath = call["path"]
        if files is not None and fpath not in sim_paths_scanned:
            continue
        v1_calls_filtered.append(call)
        v1_by_file[fpath] += 1

    for r in file_results:
        if not r["in_sim"]:
            r["u1"] = 0
            r["u4"] = 0
            r["u5"] = 0
            r["v1"] = 0
            continue
        rel = r["rel_posix"]
        reg_lines: dict[int, int] = r["u1_legacy_lines"]
        ast_lines = u1_ast_by_file_line.get(rel, Counter())
        if func_res.mode == "libclang":
            merged_u1 = sum(
                max(reg_lines.get(ln, 0), ast_lines.get(ln, 0))
                for ln in (set(reg_lines) | set(ast_lines))
            )
        else:
            merged_u1 = sum(reg_lines.values())
        r["u1"] = merged_u1
        r["u4"] = int(u4_by_file.get(rel, 0))
        r["u5"] = int(u5_by_file.get(rel, 0))
        r["v1"] = int(v1_by_file.get(rel, 0))

    r1_res: dict[str, Any] = {
        "available": False,
        "R1": 0,
        "wp_base": None,
        "diff_range": None,
        "violations": [],
    }
    if files is None and (resolved_root / ".git").exists():
        try:
            try:
                from check_rename_evasion import check_wp_rename_evasion
            except ImportError:  # pragma: no cover
                from tools.agent.check_rename_evasion import (
                    check_wp_rename_evasion,
                )
            r1_raw = check_wp_rename_evasion(
                resolved_root,
                wp_base=wp_base,
                ratchet_path=ratchet_path,
            )
            r1_res = {
                "available": True,
                "R1": int(r1_raw.get("R1", 0)),
                "wp_base": r1_raw.get("wp_base"),
                "diff_range": r1_raw.get("diff_range"),
                "violations": r1_raw.get("violations", []),
            }
        except (OSError, subprocess.CalledProcessError):
            pass

    effective_obj_dir: Path | None = None
    if obj_dir is not None:
        effective_obj_dir = obj_dir.resolve()
    elif files is None:
        default_obj = resolved_root / "build/obj-dev"
        if default_obj.is_dir():
            effective_obj_dir = default_obj

    b0_res: dict[str, Any] = {
        "available": False,
        "B0": 0,
        "lf_only_count": 0,
        "external_ui_count": 0,
        "sim_object_count": 0,
        "legacy_frontend_object_count": 0,
        "top_symbols": [],
    }
    if effective_obj_dir is not None and effective_obj_dir.is_dir():
        b0_res = analyze_sim_link_wall(effective_obj_dir, limit=20)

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
            r["in_sim"] and
            r["suffix"] == ".h" and
            r["line_count"] > 800 and
            r["rel_posix"] not in exempt_paths
        )
    ]
    s3_over.sort(key=lambda x: (-x["lines"], x["file"]))

    phase4_header_lines = {
        rel: next(
            (
                r["line_count"]
                for r in file_results
                if r["rel_posix"] == rel or
                r["rel_posix"].endswith("/" + Path(rel).name)
            ),
            0,
        )
        for rel in PHASE_4_HEADER_LIMITS
    }

    f1_funcs = [f for f in func_res.functions if f.body_lines >= 300]
    f2_funcs = [f for f in func_res.functions if f.body_lines >= 150]

    g1_val = sum(r["g1"] for r in file_results)
    g2_val = sum(r["g2"] for r in file_results)
    g3_val = sum(r["g3"] for r in file_results)
    g4_val = sum(r["g4"] for r in file_results)
    u1_val = sum(r["u1"] for r in file_results)
    u1_legacy_val = sum(r["u1_legacy"] for r in file_results)
    u1_libclang_val = sum(
        u1_ast_by_file_total[rel] for rel in sim_paths_scanned
    )
    u2_val = sum(r["u2"] for r in file_results)
    u2_legacy_val = sum(r["u2_legacy"] for r in file_results)
    u2_port_probes_val = sum(r["u2_port_probes"] for r in file_results)
    u3_val = sum(r["u3"] for r in file_results)
    u4_val = len(u4_calls_filtered)
    u4_mp_val = sum(u4_mp_by_file.values())
    u5_val = len(u5_calls_filtered)
    v1_val = len(v1_calls_filtered)
    r1_val = int(r1_res.get("R1", 0))
    t1_val = sum(r["t1"] for r in file_results)
    t1_legacy_val = sum(r["t1_legacy"] for r in file_results)
    t2_val = sum(r["t2"] for r in file_results)
    t2_legacy_val = sum(r["t2_legacy"] for r in file_results)
    d1_val = sum(r["d1"] for r in file_results)
    d2_val = sum(r["d2"] for r in file_results)
    d3_val = sum(
        r["d3_dyn"] + r["d3_you"] + r["d3_remote"] for r in file_results
    )
    domains_lua_inc = sum(r["domains_lua_inc"] for r in file_results)
    b0_val = int(b0_res.get("B0", 0))
    k1_val = sum(r["k1"] for r in file_results)
    k1_by_symbol = {
        sym: sum(r["k1_sub"].get(sym, 0) for r in file_results)
        for sym in K1_SYMBOL_PATTERNS
    }
    mp_host_uses_cmd = any(r["k1_mp_host_cmd"] for r in file_results)
    mcp_uses_cmd = any(r["k1_mcp_cmd"] for r in file_results)

    t3_item_methods = func_res.item_class.method_count
    t3_item_forbidden = func_res.item_class.forbidden_method_count
    t3_dispatch_chains = len(func_res.dispatch_chains)

    return {
        "function_metrics_mode": func_res.mode,
        "files_mode": files is not None,
        "metrics": {
            "G1": g1_val,
            "G2": g2_val,
            "G3": g3_val,
            "G4": g4_val,
            "U1": u1_val,
            "U2": u2_val,
            "U3": u3_val,
            "U4": u4_val,
            "U5": u5_val,
            "V1": v1_val,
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
            "B0": b0_val,
            "B1": len(extra["b1_violations"]),
            "B2": extra["arch_errors"] +
            extra["arch_warnings"] +
            extra["ui_errors"] +
            (0 if extra["meta_ok"] else 1),
            "K1": k1_val,
            "R1": r1_val,
            "Q4_lua_classes": extra["lua_classes"],
            "Q4_lua_functions": extra["lua_functions"],
        },
        "details": {
            "U1_legacy_regex": u1_legacy_val,
            "U1_libclang_calls": u1_libclang_val,
            "U2_legacy_regex": u2_legacy_val,
            "U2_port_probes": u2_port_probes_val,
            "T1_legacy": t1_legacy_val,
            "T2_legacy": t2_legacy_val,
            "U4_mp_reachable": u4_mp_val,
            "U5_calls": u5_val,
            "V1_calls": v1_val,
            "lf_registered_sim_headers": list(
                func_res.lf_registered_sim_headers
            ),
            "R1_available": bool(r1_res.get("available", False)),
            "R1_wp_base": r1_res.get("wp_base"),
            "R1_diff_range": r1_res.get("diff_range"),
            "B0_available": bool(b0_res.get("available", False)),
            "B0_lf_only_count": int(b0_res.get("lf_only_count", 0)),
            "B0_external_ui_count": int(b0_res.get("external_ui_count", 0)),
            "B0_sim_object_count": int(b0_res.get("sim_object_count", 0)),
            "B0_legacy_frontend_object_count": int(
                b0_res.get("legacy_frontend_object_count", 0)
            ),
            "K1_by_symbol": k1_by_symbol,
            "mp_host_uses_command_dispatcher": mp_host_uses_cmd,
            "mcp_uses_command_dispatcher": mcp_uses_cmd,
            "has_legacy_frontends_dir": (
                resolved_root / "src/legacy_frontends"
            ).is_dir(),
            "has_multiplayer_dir": (
                (resolved_root / "src/domains/multiplayer").is_dir() or
                (resolved_root / "src/session/multiplayer").is_dir()
            ),
            "has_dev_bridge": (
                (resolved_root / "src/dev_bridge.cpp").is_file() or
                (resolved_root / "src/session/dev_bridge.cpp").is_file()
            ),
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
            "include_hygiene_manifest_ok": extra[
                "include_hygiene_manifest_ok"
            ],
            "q1_catch2_baseline_present": (
                resolved_root / "ai/refactor/catch2-baseline.json"
            ).is_file(),
            "q2_safety_nets_present": (
                (
                    resolved_root / "tests/refactor_save_roundtrip_test.cpp"
                ).is_file() and
                (
                    resolved_root / "tests/refactor_mp_replay_test.cpp"
                ).is_file() and
                (
                    resolved_root / "tools/dev_mcp/scenario_regression.py"
                ).is_file()
            ),
            "q3_perf_baseline_present": (
                resolved_root / "ai/refactor/perf-baseline.json"
            ).is_file(),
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
            "U4": top_offenders("u4"),
            "U5": top_offenders("u5"),
            "V1": top_offenders("v1"),
            "R1": r1_res.get("violations", [])[:20],
            "U4_mp_reachable": sorted(
                [{"file": f, "count": c} for f, c in u4_mp_by_file.items()],
                key=lambda x: (-x["count"], x["file"]),
            )[:20],
            "T1": top_offenders("t1"),
            "T2": top_offenders("t2"),
            "B0": b0_res.get("top_symbols", [])[:20],
            "K1": top_offenders("k1"),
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
                {
                    "file": r["rel_posix"],
                    "count": r["d3_dyn"] + r["d3_you"] + r["d3_remote"],
                }
                for r in sorted(
                    file_results,
                    key=lambda x: (
                        -(x["d3_dyn"] + x["d3_you"] + x["d3_remote"]),
                        x["rel_posix"],
                    ),
                )
                if r["d3_dyn"] + r["d3_you"] + r["d3_remote"] > 0
            ][:20],
            "D4": extra["d4_violations"][:20],
            "D5": extra["d5_violations"][:20],
            "B1": extra["b1_violations"][:20],
        },
    }


def build_phase_thresholds(
    baseline: dict[str, Any],
    v21_baseline: dict[str, Any] | None = None,
) -> dict[str, Any]:
    """Encode R-Plan v2.1 §2.3 phase thresholds + §2.2 final thresholds."""
    bm = baseline.get("metrics", {})
    bd = baseline.get("details", {})
    v21m = (v21_baseline or {}).get("metrics", {})
    bh1 = bd.get("H1_per_header", {h: 0 for h in H1_HEADERS})
    g1_base = int(bm.get("G1", 0))
    t2_base = int(bm.get("T2", 0))
    t1_p4_max = int(v21m.get("T1", bm.get("T1", 0)))
    b0_p4_max = int(v21m.get("B0", bm.get("B0", 0)))
    k1_min = int(v21m.get("K1", bm.get("K1", 0)))
    q4_cls_base = max(1387, int(bm.get("Q4_lua_classes", 1387)))
    q4_fn_base = max(1804, int(bm.get("Q4_lua_functions", 1804)))
    return {
        "0": {
            "description": "P0: compile_commands + baseline + existing "
            "boundary/ui/lua gates",
            "Q4_lua_classes_min": q4_cls_base,
            "Q4_lua_functions_min": q4_fn_base,
        },
        "1": {
            "description": "P1: D1=0, D2=0, D5=0, root_forbidden_ui_and_lua=0,"
            " H1<=70% baseline",
            "D1": 0,
            "D2": 0,
            "D5": 0,
            "root_forbidden_ui_and_lua": 0,
            "H1_max_per_header": {
                h: math.floor(int(bh1.get(h, 0)) * 0.70) for h in H1_HEADERS
            },
        },
        "2": {
            "description": "P2: l1-promoted-domains.txt established; zero "
            "regressions",
            "require_l1_domains": ["core", "protocol", "sim"],
        },
        "3": {
            "descriptio"
            "n": "P3: D3=0, D4=0, U1=0, U2=0, U3=0, G1<=85% baseline",
            "D3": 0,
            "D4": 0,
            "U1": 0,
            "U2": 0,
            "U3": 0,
            "G1": math.floor(g1_base * 0.85),
        },
        "4": {
            "description": "P4 (v2.2): U1=U2=U3=U5=0, R1=0, T1<=WP4.H "
            "baseline+xfer_debt & T1_legacy=0, T2<=40% baseline, T3=done,"
            " core headers <=800/600, B0<=WP4.H baseline",
            "U1": 0,
            "U2": 0,
            "U3": 0,
            "U5": 0,
            "R1": 0,
            "T1_legacy": 0,
            "T1": t1_p4_max,
            "T2": math.floor(t2_base * 0.40),
            "T3_item_methods": 150,
            "T3_item_forbidden_methods": 0,
            "T3_dispatch_chains": 0,
            "B0": b0_p4_max,
            "phase4_header_limits": PHASE_4_HEADER_LIMITS,
        },
        "5": {
            "description": "P5: F1=0, F2<=40, T2<=15% baseline, U5=0, R1=0, "
            "domains lua_platform*=0, K1 wiring + U4_mp_reachable=0",
            "F1": 0,
            "F2": 40,
            "T2": math.floor(t2_base * 0.15),
            "U5": 0,
            "R1": 0,
            "domains_lua_platform_includes": 0,
            "U4_mp_reachable": 0,
            "K1_min": k1_min,
            "mp_host_uses_command_dispatcher": True,
            "mcp_uses_command_dispatcher": True,
            "B0": b0_p4_max,
        },
        "6": {
            "description": "P6: G1=G2=G3=G4=0, T1=0, U5=0, R1=0, 100% domains "
            "& activities promoted to L1",
            "G1": 0,
            "G2": 0,
            "G3": 0,
            "G4": 0,
            "T1": 0,
            "U5": 0,
            "R1": 0,
            "require_all_l1_promoted": True,
            "U4_mp_reachable": 0,
            "B0": b0_p4_max,
        },
        "7": {
            "description": "P7 / Final: All R-Plan v2.2 §2.2 & §4.9 hard "
            "targets (including B0=0, U5=0, R1=0, U4<=30% post-inversion)",
            "final": True,
        },
    }


def evaluate_report(
    snapshot: dict[str, Any],
    ratchet: dict[str, Any],
    mode: str,
    phase: int | None = None,
    allow_transferred_debt: dict[str, Any] | None = None,
) -> dict[str, Any]:
    """Compare snapshot against baseline, last ratchet, phase target, and final
    target."""
    baseline = ratchet.get("baseline") or snapshot
    last = ratchet.get("last") or baseline
    v21 = ratchet.get("v2_1_wp4h_baseline") or {}
    bm = baseline.get("metrics", {})
    lm = last.get("metrics", {})
    v21m = v21.get("metrics", {})
    v21d = v21.get("details", {})
    td_totals = (ratchet.get("transferred_debt") or {}).get("totals") or {}
    cm = snapshot["metrics"]
    cd = snapshot["details"]
    bd = baseline.get("details", {})

    t2_15 = math.floor(int(bm.get("T2", cm["T2"])) * 0.15)
    t2_40 = math.floor(int(bm.get("T2", cm["T2"])) * 0.40)
    g1_85 = math.floor(int(bm.get("G1", cm["G1"])) * 0.85)
    t1_p4_max = int(v21m.get("T1", bm.get("T1", cm["T1"]))) + int(
        td_totals.get("T1", 0)
    )
    b0_p4_max = int(v21m.get("B0", lm.get("B0", bm.get("B0", cm["B0"]))))
    u4_locked = ("u4_post_inversion_baseline" in v21d) or (
        "u4_post_inversion_baseline" in ratchet
    )
    u4_base = int(
        ratchet.get(
            "u4_post_inversion_baseline",
            v21d.get(
                "u4_post_inversion_baseline", v21m.get("U4", bm.get("U4", 0))
            ),
        )
    )
    u4_final_limit = math.floor(u4_base * 0.30)
    k1_min = int(bm.get("K1", 0))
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
        "U4": ("le", u4_final_limit),
        "U5": ("le", 0),
        "V1": ("record", None),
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
        "B0": ("le", 0),
        "B1": ("le", 0),
        "B2": ("le", 0),
        "K1": ("ge", k1_min),
        "R1": ("le", 0),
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
                "U1": ("le", 0),
                "U2": ("le", 0),
                "U3": ("le", 0),
                "U5": ("le", 0),
                "R1": ("le", 0),
                "T1": ("le", t1_p4_max),
                "T2": ("le", t2_40),
                "T3_item_methods": ("le", 150),
                "T3_item_forbidden_methods": ("le", 0),
                "T3_dispatch_chains": ("le", 0),
            }
            if cd.get("B0_available", False):
                phase_limits["B0"] = ("le", b0_p4_max)
        elif phase == 5:
            phase_limits = {
                "F1": ("le", 0),
                "F2": ("le", 40),
                "T2": ("le", t2_15),
                "U5": ("le", 0),
                "R1": ("le", 0),
                "K1": ("ge", k1_min),
            }
            if cd.get("B0_available", False):
                phase_limits["B0"] = ("le", b0_p4_max)
        elif phase == 6:
            phase_limits = {
                "G1": ("le", 0),
                "G2": ("le", 0),
                "G3": ("le", 0),
                "G4": ("le", 0),
                "T1": ("le", 0),
                "U5": ("le", 0),
                "R1": ("le", 0),
                "K1": ("ge", k1_min),
            }
            if cd.get("B0_available", False):
                phase_limits["B0"] = ("le", b0_p4_max)

    evaluations: list[MetricEvaluation] = []
    overall_passed = True
    extra_failures: list[str] = []
    transferred_debt_deltas: dict[str, int] = {}
    transferred_debt_rejected_noted = False

    for metric_id, (op, fin_val) in final_limits.items():
        cur_val = cm[metric_id]
        base_val = bm.get(metric_id)
        last_val = lm.get(metric_id)

        if op == "record":
            fin_str = "record-only"
        else:
            fin_str = f"<= {fin_val}" if op == "le" else f">= {fin_val}"

        if op == "record":
            p_passed = True
            pt_str = "record-only"
        elif mode == "files":
            p_passed = True
            pt_str = "files-only"
        elif mode == "wp":
            if metric_id == "B0" and not cd.get("B0_available", False):
                p_passed = True
                pt_str = "no-obj-dir"
            elif metric_id == "R1":
                p_passed = cur_val <= 0
                pt_str = "<= 0 (cum-wp)"
            elif metric_id == "U5":
                u5_lim = 0 if last_val is None else int(last_val)
                p_passed = cur_val <= u5_lim
                pt_str = f"<= {u5_lim} (ratchet)"
            elif metric_id == "U4" and not u4_locked:
                if last_val is None or cur_val <= last_val:
                    p_passed = True
                    pt_str = (
                        f"<= {last_val} (cutover)"
                        if last_val is not None
                        else "cutover"
                    )
                else:
                    delta_u4 = cur_val - int(last_val)
                    last_u12 = int(lm.get("U1", cm["U1"])) + int(
                        lm.get("U2", cm["U2"])
                    )
                    cur_u12 = int(cm["U1"]) + int(cm["U2"])
                    drop_u12 = last_u12 - cur_u12
                    p_passed = drop_u12 >= delta_u4
                    pt_str = f"cutover +{delta_u4}<=d12:{drop_u12}"
            elif last_val is None:
                p_passed = True
                pt_str = "no-ratchet"
            elif op == "le":
                if cur_val <= last_val:
                    p_passed = True
                    pt_str = f"<= {last_val} (ratchet)"
                elif (
                    allow_transferred_debt is not None and
                    metric_id in TRANSFERRED_DEBT_METRICS
                ):
                    if allow_transferred_debt.get("eligible", False):
                        delta = cur_val - int(last_val)
                        transferred_debt_deltas[metric_id] = delta
                        p_passed = True
                        pt_str = f"<= {last_val} (+{delta} xfer)"
                    else:
                        p_passed = False
                        pt_str = f"<= {last_val} (xfer-denied)"
                        if not transferred_debt_rejected_noted:
                            transferred_debt_rejected_noted = True
                            err = allow_transferred_debt.get("error")
                            if err:
                                extra_failures.append(
                                    f"transferred_debt denied: {err}"
                                )
                            else:
                                s_add = allow_transferred_debt.get(
                                    "sim_net_added", 0
                                )
                                l_del = allow_transferred_debt.get(
                                    "lf_net_deleted", 0
                                )
                                extra_failures.append(
                                    "transferred_debt denied: "
                                    f"sim_net_added={s_add}, "
                                    f"lf_net_deleted={l_del} "
                                    f"< required {allow_transferred_debt.get((
                                        'required_lf_net_deleted'
                                    ), 0)} (80%)"
                                )
                else:
                    p_passed = False
                    pt_str = f"<= {last_val} (ratchet)"
            else:
                p_passed = cur_val >= last_val
                pt_str = f">= {last_val} (ratchet)"
        elif metric_id in phase_limits:
            pop, pval = phase_limits[metric_id]
            if pop == "record":
                pt_str = "record-only"
                p_passed = True
            else:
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
        if (
            mode == "final" or (mode == "phase" and phase == 7)
        ) and metric_id == "S3":
            if cd["exemptions_count"] > 5:
                extra_ok = False
        if (
            mode == "final" or (mode == "phase" and phase == 7)
        ) and metric_id == "B2":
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
    if mode == "phase" and phase == 0:
        if cd["arch_errors"] > 0:
            extra_failures.append(
                f"arch_boundaries errors={cd['arch_errors']} (expected 0)"
            )
        if cd["ui_errors"] > 0:
            extra_failures.append(
                f"ui_blocking errors={cd['ui_errors']} (expected 0)"
            )
        if not cd["lua_contract_ok"]:
            extra_failures.append("Lua contract check failed")
    elif mode == "phase" and phase == 1:
        if cd["root_forbidden_ui_and_lua"] > 0:
            extra_failures.append(
                f"root_forbidden_ui_and_lua={cd[(
                    'root_forbidden_ui_and_lua'
                )]} (expected 0)"
            )
        if not cd.get("include_hygiene_manifest_ok", False):
            extra_failures.append(
                "include-cleaner-protected.yml or check_include_hygiene.py "
                "missing/invalid"
            )
    elif mode == "phase" and phase == 2:
        promoted = set(cd["l1_promoted_domains"])
        for req in ("core", "protocol", "sim"):
            if req not in promoted:
                extra_failures.append(
                    f"l1-promoted-domains.txt missing '{req}'"
                )
    elif mode == "phase" and phase == 4:
        for hdr, lim in PHASE_4_HEADER_LIMITS.items():
            actual = cd["phase4_header_lines"].get(hdr, 0)
            if actual > lim:
                extra_failures.append(f"{hdr} has {actual} lines (>{lim})")
        if cd.get("T1_legacy", 0) > 0:
            extra_failures.append(
                f"T1 legacy is_avatar/as_avatar={cd['T1_legacy']} (expected 0)"
            )
    elif mode == "phase" and phase == 5:
        if cd["domains_lua_platform_includes"] > 0:
            extra_failures.append(
                "domains lua_platform* includes="
                f"{cd['domains_lua_platform_includes']} (expected 0)"
            )
    elif mode == "phase" and phase == 6:
        if cd["unpromoted_domains"]:
            extra_failures.append(
                f"unpromoted L1 domains remain: {cd[(
                    'unpromoted_domains'
                )][:10]}"
            )

    if mode == "final" or (mode == "phase" and phase in (5, 6, 7)):
        if cd.get("has_multiplayer_dir", False) and not cd.get(
            "mp_host_uses_command_dispatcher", False
        ):
            extra_failures.append(
                "K1: multiplayer host missing CommandDispatcher wiring"
            )
        if cd.get("has_dev_bridge", False) and not cd.get(
            "mcp_uses_command_dispatcher", False
        ):
            extra_failures.append(
                "K1: dev_bridge/MCP missing CommandDispatcher wiring"
            )
        if cd.get("U4_mp_reachable", 0) > 0:
            extra_failures.append(
                f"U4_mp_reachable={cd['U4_mp_reachable']} (expected 0)"
            )

    if mode == "final" or (mode == "phase" and phase == 7):
        if not cd.get("include_hygiene_manifest_ok", False):
            extra_failures.append(
                "include-cleaner-protected.yml or check_include_hygiene.py "
                "missing/invalid"
            )
        if cd.get("has_legacy_frontends_dir", False) and not cd.get(
            "B0_available", False
        ):
            extra_failures.append(
                "B0 requires valid object directory (build/obj-dev)"
            )

    if extra_failures:
        overall_passed = False

    return {
        "mode": mode,
        "phase": phase,
        "function_metrics_mode": snapshot["function_metrics_mode"],
        "passed": overall_passed,
        "extra_failures": extra_failures,
        "transferred_debt_deltas": transferred_debt_deltas,
        "transferred_debt_transfer": allow_transferred_debt,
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
        f"Refactor Completion Gate (mode={report['mode']}, "
        f"phase={report['phase']}, "
        f"ast={report['function_metrics_mode']})",
        f"{'ID':<26} | {'Baseline':>10} | {'Current':>10} | {(
            'Phase Target'
        ):<18} | {'Final Target':<14} | {'Status':<6}",
        f"{'-' * 26}-+-{'-' * 10}-+-{(
            '-'
        ) * 10}-+-{'-' * 18}-+-{'-' * 14}-+-{'-' * 6}",
    ]
    for ev in report["evaluations"]:
        base_str = "-" if ev["baseline"] is None else str(ev["baseline"])
        status = "PASS" if ev["passed"] else "FAIL"
        lines.append(
            f"{ev['id']:<26} | {base_str:>10} | {str(ev['current']):>10} | "
            f"{ev['phase_targe'
                  't']:<18} | {ev['final_target']:<14} | {status:<6}"
        )
    if report["extra_failures"]:
        lines.append("Extra Failures:")
        for msg in report["extra_failures"]:
            lines.append(f"  - {msg}")
    failing_offenders = [
        ev
        for ev in report["evaluations"]
        if not ev["passed"] and ev["offenders"]
    ]
    if failing_offenders:
        lines.append("Top Offenders (failing metrics):")
        for ev in failing_offenders:
            lines.append(f"  [{ev['id']}]")
            for off in ev["offenders"][:20]:
                lines.append(f"    {off}")
    lines.append(f"Overall: {'PASSED' if report['passed'] else 'FAILED'}")
    return "\n".join(lines)


def _bootstrap_v21_ratchet(
    resolved_root: Path,
    ratchet: dict[str, Any],
    snapshot: dict[str, Any],
) -> dict[str, Any]:
    """Record WP4.H-A v2.1 baseline while preserving original P0 baseline
    metrics."""
    try:
        head_sha = subprocess.check_output(
            ["git", "rev-parse", "--short", "HEAD"],
            cwd=resolved_root,
            text=True,
            stderr=subprocess.DEVNULL,
        ).strip()
    except (OSError, subprocess.CalledProcessError):
        head_sha = "unknown"

    existing_base = ratchet.get("baseline") or {
        "function_metrics_mode": snapshot["function_metrics_mode"],
        "metrics": dict(snapshot["metrics"]),
        "details": {
            "H1_per_header": snapshot["details"]["H1_per_header"],
            "root_forbidden_ui_and_lua": snapshot["details"][
                "root_forbidden_ui_and_lua"
            ],
            "domains_lua_platform_includes": snapshot["details"][
                "domains_lua_platform_includes"
            ],
        },
    }
    base_metrics = existing_base.setdefault("metrics", {})
    for new_key in ("U4", "U5", "V1", "B0", "K1", "R1"):
        base_metrics.setdefault(new_key, snapshot["metrics"][new_key])

    v21_baseline = {
        "commit": head_sha,
        "function_metrics_mode": snapshot["function_metrics_mode"],
        "metrics": dict(snapshot["metrics"]),
        "details": {
            "U1_legacy_regex": snapshot["details"]["U1_legacy_regex"],
            "U1_libclang_calls": snapshot["details"]["U1_libclang_calls"],
            "U2_legacy_regex": snapshot["details"]["U2_legacy_regex"],
            "T1_legacy": snapshot["details"]["T1_legacy"],
            "T2_legacy": snapshot["details"]["T2_legacy"],
            "U4_mp_reachable": snapshot["details"]["U4_mp_reachable"],
            "B0_lf_only_count": snapshot["details"]["B0_lf_only_count"],
            "B0_external_ui_count": snapshot["details"][
                "B0_external_ui_count"
            ],
            "K1_by_symbol": snapshot["details"]["K1_by_symbol"],
            "mp_host_uses_command_dispatcher": snapshot["details"][
                "mp_host_uses_command_dispatcher"
            ],
            "mcp_uses_command_dispatcher": snapshot["details"][
                "mcp_uses_command_dispatcher"
            ],
            "H1_per_header": snapshot["details"]["H1_per_header"],
            "domains_lua_platform_includes": snapshot["details"][
                "domains_lua_platform_includes"
            ],
        },
    }

    return {
        "schema_version": 2,
        "baseline": existing_base,
        "v2_1_wp4h_baseline": v21_baseline,
        "phase_thresholds": build_phase_thresholds(
            existing_base, v21_baseline
        ),
        "last": {
            "function_metrics_mode": snapshot["function_metrics_mode"],
            "metrics": dict(snapshot["metrics"]),
            "details": {
                "H1_per_header": snapshot["details"]["H1_per_header"],
                "root_forbidden_ui_and_lua": snapshot["details"][
                    "root_forbidden_ui_and_lua"
                ],
                "domains_lua_platform_includes": snapshot["details"][
                    "domains_lua_platform_includes"
                ],
                "T1_legacy": snapshot["details"]["T1_legacy"],
                "T2_legacy": snapshot["details"]["T2_legacy"],
                "U4_mp_reachable": snapshot["details"]["U4_mp_reachable"],
                "K1_by_symbol": snapshot["details"]["K1_by_symbol"],
            },
        },
    }


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=REPO_ROOT)
    mode_group = parser.add_mutually_exclusive_group()
    mode_group.add_argument(
        "--wp",
        action="store_true",
        help="Compare against ratchet last recorded values.",
    )
    mode_group.add_argument(
        "--phase",
        type=int,
        choices=range(0, 8),
        help="Check Phase N thresholds.",
    )
    mode_group.add_argument(
        "--final",
        action="store_true",
        help="Check R-Plan v2.1 §2.2 final thresholds.",
    )
    parser.add_argument("--ratchet", type=Path, default=None)
    parser.add_argument("--exemptions", type=Path, default=None)
    parser.add_argument("--l1-domains", type=Path, default=None)
    parser.add_argument("--compile-commands", type=Path, default=None)
    parser.add_argument("--obj-dir", type=Path, default=None)
    parser.add_argument("--files", nargs="+", type=Path, default=None)
    parser.add_argument(
        "--wp-base",
        default=None,
        help="Explicit WP start commit for cumulative R1 check.",
    )
    parser.add_argument(
        "--allow-transferred-debt",
        default=None,
        metavar="BASE_REV",
        help="Allow G1-G4/T1/T2/F1/F2 transferred debt from legacy_frontends-"
        ">SIM moves when LF net deletions >= 80%% of SIM net additions.",
    )
    parser.add_argument(
        "--record-u4-post-inversion-baseline",
        action="store_true",
        help="Lock u4_post_inversion_baseline in ratchet.json at WP4.H-B exit "
        "(requires --update-ratchet).",
    )
    parser.add_argument("--update-ratchet", action="store_true")
    parser.add_argument("--bootstrap-v21-ratchet", action="store_true")
    parser.add_argument("--workers", type=int, default=None)
    parser.add_argument("--skip-slow-meta", action="store_true")
    parser.add_argument("--check-include-cleaner", action="store_true")
    parser.add_argument("--json", action="store_true")
    args = parser.parse_args(argv)

    resolved_root = args.root.resolve()
    ensure_no_obj_lua(resolved_root)

    if args.files is not None and (
        args.update_ratchet or
        args.bootstrap_v21_ratchet or
        args.record_u4_post_inversion_baseline or
        args.allow_transferred_debt is not None or
        args.final or
        args.phase is not None
    ):
        print(
            "--files fast mode cannot be combined with --phase, --final, --"
            "update-ratchet, --bootstrap-v21-ratchet, --allow-"
            "transferred-debt, or --record-u4-post-inversion-baseline",
            file=sys.stderr,
        )
        return 2

    ratchet_path = (
        args.ratchet or (resolved_root / DEFAULT_RATCHET)
    ).resolve()
    exemptions_path = (
        args.exemptions or (resolved_root / DEFAULT_EXEMPTIONS)
    ).resolve()
    l1_path = (
        args.l1_domains or (resolved_root / DEFAULT_L1_DOMAINS)
    ).resolve()
    cc_path = (
        args.compile_commands.resolve() if args.compile_commands else None
    )
    obj_dir_path = args.obj_dir.resolve() if args.obj_dir else None
    file_paths = (
        [
            (p if p.is_absolute() else (resolved_root / p)).resolve()
            for p in args.files
        ]
        if args.files is not None
        else None
    )

    if file_paths is not None:
        mode = "files"
        phase = None
    elif args.final:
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

    transfer_info: dict[str, Any] | None = None
    if args.allow_transferred_debt is not None:
        transfer_info = compute_frontend_to_sim_line_transfer(
            resolved_root, args.allow_transferred_debt
        )

    snapshot = collect_metrics(
        resolved_root,
        compile_commands=cc_path,
        exemptions_path=exemptions_path,
        l1_domains_path=l1_path,
        workers=args.workers,
        run_slow_meta=not args.skip_slow_meta,
        obj_dir=obj_dir_path,
        files=file_paths,
        wp_base=args.wp_base,
        ratchet_path=ratchet_path,
    )
    report = evaluate_report(
        snapshot,
        ratchet,
        mode=mode,
        phase=phase,
        allow_transferred_debt=transfer_info,
    )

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
            report["extra_failures"].append(
                "check_include_hygiene --check failed"
            )
            report["passed"] = False

    if args.bootstrap_v21_ratchet:
        updated_ratchet = _bootstrap_v21_ratchet(
            resolved_root, ratchet, snapshot
        )
        updated_ratchet.setdefault(
            "transferred_debt", {"totals": {}, "entries": []}
        )
        ratchet_path.parent.mkdir(parents=True, exist_ok=True)
        ratchet_path.write_text(
            json.dumps(updated_ratchet, indent=2) + "\n", encoding="utf-8"
        )
    elif args.update_ratchet and report["passed"]:
        if "baseline" not in ratchet or (mode == "phase" and phase == 0):
            ratchet["schema_version"] = ratchet.get("schema_version", 2)
            ratchet["baseline"] = {
                "function_metrics_mode": snapshot["function_metrics_mode"],
                "metrics": snapshot["metrics"],
                "details": {
                    "H1_per_header": snapshot["details"]["H1_per_header"],
                    "root_forbidden_ui_and_lua": snapshot["details"][
                        "root_forbidden_ui_and_lua"
                    ],
                    "domains_lua_platform_includes": snapshot["details"][
                        "domains_lua_platform_includes"
                    ],
                },
            }
            ratchet["phase_thresholds"] = build_phase_thresholds(
                ratchet["baseline"], ratchet.get("v2_1_wp4h_baseline")
            )
        if report.get("transferred_debt_deltas"):
            td = ratchet.setdefault(
                "transferred_debt", {"totals": {}, "entries": []}
            )
            totals = td.setdefault("totals", {})
            entries = td.setdefault("entries", [])
            for mid, dval in report["transferred_debt_deltas"].items():
                totals[mid] = int(totals.get(mid, 0)) + int(dval)
            try:
                head_sha = subprocess.check_output(
                    ["git", "rev-parse", "--short", "HEAD"],
                    cwd=resolved_root,
                    text=True,
                    stderr=subprocess.DEVNULL,
                ).strip()
            except (OSError, subprocess.CalledProcessError):
                head_sha = "unknown"
            entries.append(
                {
                    "base_rev": args.allow_transferred_debt,
                    "head_rev": head_sha,
                    "sim_net_added": int(
                        (transfer_info or {}).get("sim_net_added", 0)
                    ),
                    "lf_net_deleted": int(
                        (transfer_info or {}).get("lf_net_deleted", 0)
                    ),
                    "deltas": dict(report["transferred_debt_deltas"]),
                }
            )
        if args.record_u4_post_inversion_baseline:
            v21_entry = ratchet.setdefault(
                "v2_1_wp4h_baseline", {"metrics": {}, "details": {}}
            )
            v21_entry.setdefault("details", {})[
                "u4_post_inversion_baseline"
            ] = int(snapshot["metrics"]["U4"])
            ratchet["phase_thresholds"] = build_phase_thresholds(
                ratchet["baseline"], ratchet.get("v2_1_wp4h_baseline")
            )
        ratchet["last"] = {
            "function_metrics_mode": snapshot["function_metrics_mode"],
            "metrics": snapshot["metrics"],
            "details": {
                "H1_per_header": snapshot["details"]["H1_per_header"],
                "root_forbidden_ui_and_lua": snapshot["details"][
                    "root_forbidden_ui_and_lua"
                ],
                "domains_lua_platform_includes": snapshot["details"][
                    "domains_lua_platform_includes"
                ],
                "T1_legacy": snapshot["details"]["T1_legacy"],
                "T2_legacy": snapshot["details"]["T2_legacy"],
                "U4_mp_reachable": snapshot["details"]["U4_mp_reachable"],
                "U5_calls": snapshot["details"]["U5_calls"],
                "V1_calls": snapshot["details"]["V1_calls"],
                "R1_wp_base": snapshot["details"]["R1_wp_base"],
                "K1_by_symbol": snapshot["details"]["K1_by_symbol"],
            },
        }
        ratchet_path.parent.mkdir(parents=True, exist_ok=True)
        ratchet_path.write_text(
            json.dumps(ratchet, indent=2) + "\n", encoding="utf-8"
        )

    if args.json:
        print(json.dumps(report, indent=2))
    else:
        print(format_report_table(report))

    return 0 if report["passed"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
