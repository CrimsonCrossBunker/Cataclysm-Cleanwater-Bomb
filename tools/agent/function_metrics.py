#!/usr/bin/env python3
"""Measure C++ function length, cyclomatic complexity, class item methods,
and item-type dispatch chains.

Uses Python ``libclang`` + ``compile_commands.json`` when available (with
optional mega-PCH acceleration and per-TU disk caching), and falls back to a
deterministic bracket-counting heuristic when ``compile_commands.json`` is
absent.
"""

from __future__ import annotations

import argparse
from collections import Counter, deque
from dataclasses import asdict, dataclass, field
import hashlib
import json
import multiprocessing as mp
import os
from pathlib import Path
import re
import shlex
import subprocess
from typing import Any

try:
    from check_arch_boundaries import (
        INCLUDE_RE,
        ensure_no_obj_lua,
        strip_comments_and_strings,
    )
except ImportError:  # pragma: no cover
    from tools.agent.check_arch_boundaries import (
        INCLUDE_RE,
        ensure_no_obj_lua,
        strip_comments_and_strings,
    )


REPO_ROOT = Path(__file__).resolve().parents[2]
SIM_SKIP_DIRS = frozenset(
    {
        "third-party",
        "lua",
        "sol",
        "chkjson",
        "obj-lua",
        "legacy_frontends",
    }
)
SIM_ENTRY_FILES = frozenset({"src/main.cpp"})
SOURCE_SUFFIXES = frozenset({".h", ".cpp"})

ITEM_UI_METHOD_EXACT = frozenset(
    {
        "info",
        "get_info",
        "color_in_inventory",
    }
)
ITEM_BALLISTIC_METHOD_EXACT = frozenset(
    {
        "gun_dispersion",
        "gun_recoil",
        "gun_damage",
        "gun_range",
        "gun_noise",
        "gun_shot_spread_multiplier",
        "sight_dispersion",
        "effective_dps",
        "damage_adjusted_gun_damage",
        "min_cycle_recoil",
        "gun_skill",
        "gun_type",
        "gun_all_modes",
        "gun_get_mode",
        "gun_current_mode",
        "gun_get_mode_id",
        "gun_set_mode",
        "gun_cycle_mode",
        "firing_mode_blocked",
        "gun_base_weight",
        "get_gun_energy_drain",
        "get_gun_ups_drain",
        "get_gun_bionic_drain",
        "process_gun_cooling",
        "gun_current_mode_id",
    }
)
ITEM_ARMOR_METHOD_EXACT = frozenset(
    {
        "resist",
        "_resist",
        "_environmental_resist",
        "chip_resistance",
        "damage_adjusted_armor_resist",
        "damage_armor_durability",
        "damage_armor_transforms",
        "wind_resist",
        "get_warmth",
        "get_warmth_by_bodypart",
        "get_avg_coverage",
        "get_avg_encumber",
        "get_env_resist",
        "get_base_env_resist_w_filter",
        "armor_made_of",
        "get_thickness",
        "get_coverage",
        "get_encumber",
        "encumber",
    }
)

ITEM_TYPE_PREDICATE_RE = re.compile(
    r"\b(?:"
    r"is_gun|is_gunmod|is_armor|is_pet_armor|is_power_armor|"
    r"is_tool|is_comestible|is_food|is_medication|is_medical_tool|"
    r"is_container|is_food_container|is_watertight_container|"
    r"is_ammo_container|"
    r"is_magazine|is_ammo|is_book|is_bionic|is_artifact|is_relic|"
    r"is_corpse|is_software|is_seed|is_wheel|is_engine|is_battery|"
    r"is_melee|is_brewable|is_var_veh_part|is_bucket|is_holster|is_bag|"
    r"is_money|is_firearm|is_explosive|is_toolmod|is_armor_plate"
    r")\s*\("
)

COMPLEXITY_TOKEN_RE = re.compile(r"\b(?:if|for|while|case|catch)\b|\?|&&|\|\|")
CONTROL_KEYWORDS = frozenset(
    {
        "if",
        "else",
        "for",
        "while",
        "switch",
        "catch",
        "do",
        "try",
    }
)
TYPE_BLOCK_RE = re.compile(r"\b(?:class|struct|enum|union|namespace)\b")
FUNC_SIG_END_RE = re.compile(
    r"\)\s*(?:const\b|noexcept\b|override\b|final\b|volatile\b|&&?|->\s*[^;"
    r"{]+)*$"
)
FUNC_NAME_RE = re.compile(
    r"([~A-Za-z_][A-Za-z0-9_:]*(?:\s*operator\s*[^\s(]+)?)\s*\("
)
IF_START_RE = re.compile(r"\bif\s*\(")
ELSE_IF_RE = re.compile(r"^\s*else\s+if\s*\(")

CACHE_VERSION = 4
LEGACY_FRONTENDS_PREFIX = "src/legacy_frontends/"
SIM_PREFIX = "src/sim/"
SIM_PROMPT_PORT_PREFIX = "src/sim/prompts/"
SIM_VIEWPORT_PRESENTATION_HEADER = (
    "src/sim/session/viewport_presentation_port.h"
)
SIM_LEGACY_RUNTIME_BRIDGE_HEADER = "src/sim/session/legacy_runtime_bridge.h"
SIM_GAMEPLAY_BRIDGE_HEADER = "src/sim/prompts/gameplay_bridge_port.h"

# Platform-only services (e.g. Android JNI) explicitly allowed on bridge per
# R-Plan v2.2 WP4.H.
PLATFORM_SERVICE_EXEMPT_NAMES = frozenset(
    {
        "android_get_jni_env",
        "android_get_activity",
        "android_handle_extra_buttons",
    }
)

# Port registration/lifecycle infrastructure (not gameplay calls).
PORT_INFRA_EXEMPT_RE = re.compile(
    r"^(?:(?:un)?register_.*(?:port|bridge|driver)|"
    r"reset_(?:all_)?(?:prompt_)?ports?|"
    r"(?:[a-z0-9_]+_)?(?:prompt_port|presentation_port|runtime_bridge_port)|"
    r"set_scripted_prompt_driver|active_scripted_prompt_driver|"
    r"~?ScopedScriptedPromptDriver)$"
)

# Non-UI reverse helpers, opaque frontend-handle remote-control proxies, and
# curses/ImGui
# lifecycle / per-cell terrain draw bridges -> classified as U5 (target 0 per
# R-Plan v2.2 §0.0.2 & WP4.H).
U5_PROMPT_REVERSE_HELPER_NAMES = frozenset(
    {
        # Non-UI reverse logic helpers hiding on prompt/bridge ports
        "reserved_spell_invlets",
        "update_avatar_map_memory",
        "collect_trade_item_locations",
        "get_movement_action_from_delta",
        "get_delta_from_movement_action",
        "get_free_bionic_invlet",
        "inv_read_chapter_time",
        "cancel_aim_processing",
        "cycle_option_next_by_name",
        "navigate_gameplay_list",
        "autodrive_overlay_color_code",
        "query_vehicle_tile_decoration",
        "query_oter_colorized_symbol",
        "query_blended_omt_colorized_name",
        "format_item_stat_ratio",
        "recipes_from_category_by_id",
        # Opaque-handle TurnInputSessionId & frontend input-loop shell proxies
        "open_turn_input_session",
        "close_turn_input_session",
        "poll_turn_input_action",
        "set_turn_input_timeout",
        "reset_turn_input_timeout",
        "get_turn_input_category",
        "get_turn_input_desc",
        "display_turn_keybindings_menu",
        "get_turn_terrain_mouse_coord",
        "log_turn_unknown_command",
        "get_active_gamepad_stick_delta",
        "poll_default_mode_action",
        "display_keybindings_menu",
        # Opaque-handle DialogueSessionId proxies
        "open_dialogue_ui_session",
        "close_dialogue_ui_session",
        "run_dialogue_opt_into",
        "update_mp_dialogue_session",
        "query_mp_client_dialogue_prompt",
        "run_mp_dialogue_prompt_ui",
        # Opaque-handle ComputerTerminalSessionId & terminal window lifecycle
        # proxies
        "open_computer_terminal_session",
        "close_computer_terminal_session",
        "computer_terminal_session_dims",
        "refresh_computer_terminal_session",
        "ScopedComputerTerminalUi",
        "~ScopedComputerTerminalUi",
        "make_computer_terminal_ui",
        # Opaque-handle FrontendWindowsHandleId & main UI shell lifecycle
        # proxies
        "open_frontend_windows",
        "close_frontend_windows",
        "create_game_frontend_windows",
        "destroy_game_frontend_windows",
        "ScopedMainUiBridge",
        "~ScopedMainUiBridge",
        "make_main_ui_bridge",
        # Frontend input_event / live_view object-passing proxies on viewport
        # port
        "is_live_view_enabled",
        "default_mode_keys_bound_to_into",
        "input_event_first_input",
        "input_event_short_desc",
        "input_event_long_desc",
        # Curses / ImGui lifecycle, palette, and screen-check bridges
        "is_imgui_clear_pending",
        "init_curses_interface_bridge",
        "shutdown_curses_interface_bridge",
        "set_curses_cursor_visibility_bridge",
        "refresh_frontend_invalidated_bridge",
        "initialize_imgui_frontend_bridge",
        "has_curses_screen_bridge",
        "supports_256_colors_bridge",
        "init_curses_color_pairs_bridge",
        "set_imgui_alloced_pair_count_bridge",
        "reset_imgui_client_bridge",
        "prime_imgui_frame_bridge",
        # Low-level per-character / per-tile terrain rendering bridges
        "draw_scent_map_on_terrain",
        "draw_terrain_printz",
        "draw_terrain_putch",
        "draw_terrain_creature_2d",
        "draw_terrain_creature_3d",
        "draw_terrain_highlight_tile",
    }
)

# Pattern guard so renamed curses/ImGui bridges or opaque session-handle
# proxies still count as U5.
U5_FORBIDDEN_BRIDGE_RE = re.compile(
    r"^(?:.*_(?:curses|imgui)_.*_bridge|"
    r"(?:open|close|poll|set|reset|get|display|log|update|query|refresh)_"
    r"(?:turn_input|dialogue_ui|computer_terminal|frontend_windows).*|"
    r"draw_terrain_(?:printz|putch|creature_2d|creature_3d|highlight_tile)|"
    r"is_imgui_clear_pending)$"
)

# Blocking dialog on viewport presentation port -> classified as U4
# (interactive).
U4_VIEWPORT_BLOCKING_NAMES = frozenset(
    {
        "show_crash_error_dialog",
    }
)

# Passive high-level display/overlay/viewport notifications on
# gameplay_bridge_port.h -> V1.
V1_GAMEPLAY_BRIDGE_NAMES = frozenset(
    {
        "show_gameplay_progress_popup",
        "reset_gameplay_wait_popup",
        "show_gameplay_wait_overlay",
        "gameplay_terrain_window_dims",
        "has_gameplay_pixel_minimap",
        "refresh_gameplay_pixel_minimap",
    }
)

SCOPED_UI_GUARD_NAMES = frozenset(
    {
        "ScopedMainUiBridge",
        "~ScopedMainUiBridge",
        "ScopedComputerTerminalUi",
        "~ScopedComputerTerminalUi",
    }
)


def classify_sim_port_call(
    target_header: str,
    fn_name: str,
    lf_port_headers: frozenset[str],
    is_ctor_or_dtor: bool = False,
) -> str | None:
    """Classify a SIM call to a frontend-registered src/sim/** port (§4.9 #3).

    Returns:
      - "U4": interactive player-input prompt call
      - "U5": non-interactive reverse frontend logic, opaque UI handle, or
        curses/ImGui bridge (target 0; fail-closed)
      - "V1": passive presentation/display/animation/zoom/screenshot
        notification (record-only)
      - None: exempt platform service / port registration / value-type ctor
    """
    if not target_header:
        return None
    if target_header not in lf_port_headers and not target_header.startswith(
        SIM_PROMPT_PORT_PREFIX
    ):
        return None
    short_name = fn_name.rsplit("::", 1)[-1]
    if not short_name:
        return None
    if is_ctor_or_dtor and short_name not in SCOPED_UI_GUARD_NAMES:
        return None
    if (
        short_name in PLATFORM_SERVICE_EXEMPT_NAMES or
        PORT_INFRA_EXEMPT_RE.match(short_name)
    ):
        return None
    if (
        short_name in U5_PROMPT_REVERSE_HELPER_NAMES or
        U5_FORBIDDEN_BRIDGE_RE.match(short_name)
    ):
        return "U5"
    if target_header == SIM_VIEWPORT_PRESENTATION_HEADER:
        if short_name in U4_VIEWPORT_BLOCKING_NAMES:
            return "U4"
        return "V1"
    if target_header == SIM_GAMEPLAY_BRIDGE_HEADER:
        if short_name in V1_GAMEPLAY_BRIDGE_NAMES:
            return "V1"
        return "U4"
    if target_header == SIM_LEGACY_RUNTIME_BRIDGE_HEADER:
        return "U5"
    if target_header.startswith(SIM_PROMPT_PORT_PREFIX):
        return "U4"
    # Fail-closed default: any other frontend-registered src/sim/** port counts
    # as U5.
    return "U5"


def _is_port_impl_file(
    rel_posix: str, lf_port_headers: frozenset[str]
) -> bool:
    if rel_posix.startswith(SIM_PROMPT_PORT_PREFIX):
        return True
    if rel_posix in lf_port_headers:
        return True
    if (
        rel_posix.endswith(".cpp") and
        (rel_posix[:-4] + ".h") in lf_port_headers
    ):
        return True
    return False


@dataclass
class FunctionMetric:
    path: str
    name: str
    qualified_name: str
    start_line: int
    end_line: int
    body_lines: int
    cyclomatic_complexity: int
    heuristic: bool = False


@dataclass
class DispatchChain:
    path: str
    start_line: int
    end_line: int
    branches: int
    item_type_branches: int
    predicates: list[str] = field(default_factory=list)
    heuristic: bool = False


@dataclass
class ItemClassMetrics:
    method_count: int = 0
    ui_methods: list[str] = field(default_factory=list)
    ballistic_methods: list[str] = field(default_factory=list)
    armor_methods: list[str] = field(default_factory=list)
    heuristic: bool = False

    @property
    def forbidden_method_count(self) -> int:
        return (
            len(self.ui_methods) +
            len(self.ballistic_methods) +
            len(self.armor_methods)
        )


@dataclass
class MetricsResult:
    mode: str
    functions: list[FunctionMetric] = field(default_factory=list)
    dispatch_chains: list[DispatchChain] = field(default_factory=list)
    item_class: ItemClassMetrics = field(default_factory=ItemClassMetrics)
    diagnostics_count: int = 0
    files_scanned: int = 0
    u1_calls: list[dict[str, Any]] = field(default_factory=list)
    u4_calls: list[dict[str, Any]] = field(default_factory=list)
    u5_calls: list[dict[str, Any]] = field(default_factory=list)
    v1_calls: list[dict[str, Any]] = field(default_factory=list)
    lf_registered_sim_headers: list[str] = field(default_factory=list)


def is_sim_path(root: Path, path: Path) -> bool:
    """Return True if path belongs to SIM scope under root/src/."""
    ensure_no_obj_lua(path)
    try:
        rel = path.resolve().relative_to(root.resolve())
    except ValueError:
        return False
    if len(rel.parts) < 2 or rel.parts[0] != "src":
        return False
    if rel.parts[1] in SIM_SKIP_DIRS:
        return False
    if path.suffix not in SOURCE_SUFFIXES:
        return False
    if rel.as_posix() in SIM_ENTRY_FILES:
        return False
    return True


def iter_sim_files(root: Path) -> list[Path]:
    """Return sorted SIM scope .h and .cpp files under root/src/."""
    ensure_no_obj_lua(root)
    src_dir = root / "src"
    if not src_dir.is_dir():
        return []
    files: list[Path] = []
    for path in sorted(src_dir.rglob("*")):
        ensure_no_obj_lua(path)
        if not path.is_file() or path.suffix not in SOURCE_SUFFIXES:
            continue
        rel_parts = path.relative_to(src_dir).parts
        if rel_parts and rel_parts[0] in SIM_SKIP_DIRS:
            continue
        rel_posix = path.relative_to(root).as_posix()
        if rel_posix in SIM_ENTRY_FILES:
            continue
        files.append(path)
    return files


def classify_item_method(name: str) -> str | None:
    """Return 'ui', 'ballistic', or 'armor' if method belongs to forbidden T3
    categories."""
    if name in ITEM_UI_METHOD_EXACT or name.endswith("_info"):
        return "ui"
    if name in ITEM_BALLISTIC_METHOD_EXACT:
        return "ballistic"
    if name in ITEM_ARMOR_METHOD_EXACT:
        return "armor"
    return None


def _extract_balanced_parens(
    text: str, open_idx: int
) -> tuple[str, int] | None:
    """Extract substring inside balanced parentheses starting at text[open_idx]
    == '('."""
    if open_idx < 0 or open_idx >= len(text) or text[open_idx] != "(":
        return None
    depth = 0
    for idx in range(open_idx, len(text)):
        ch = text[idx]
        if ch == "(":
            depth += 1
        elif ch == ")":
            depth -= 1
            if depth == 0:
                return text[open_idx + 1: idx], idx + 1
    return None


def _find_statement_end(text: str, pos: int) -> int:
    """Advance past a C++ statement (either {...} block or ...;) starting at
    pos."""
    n = len(text)
    while pos < n and text[pos].isspace():
        pos += 1
    if pos >= n:
        return n
    if text[pos] == "{":
        depth = 0
        for idx in range(pos, n):
            if text[idx] == "{":
                depth += 1
            elif text[idx] == "}":
                depth -= 1
                if depth == 0:
                    return idx + 1
        return n
    paren_depth = 0
    brace_depth = 0
    for idx in range(pos, n):
        ch = text[idx]
        if ch == "(":
            paren_depth += 1
        elif ch == ")":
            if paren_depth > 0:
                paren_depth -= 1
        elif ch == "{":
            brace_depth += 1
        elif ch == "}":
            if brace_depth > 0:
                brace_depth -= 1
            elif paren_depth == 0:
                return idx
        elif ch == ";" and paren_depth == 0 and brace_depth == 0:
            return idx + 1
    return n


def _line_of_offset(text: str, offset: int) -> int:
    return text.count("\n", 0, offset) + 1


def find_dispatch_chains_in_code(
    stripped_code: str,
    rel_posix: str,
    heuristic: bool = True,
) -> list[DispatchChain]:
    """Find >=4-branch item-type if/else-if chains in comment/string-stripped
    code."""
    chains: list[DispatchChain] = []
    pos = 0
    n = len(stripped_code)
    consumed_until = 0
    while pos < n:
        match = IF_START_RE.search(stripped_code, pos)
        if not match:
            break
        if match.start() < consumed_until:
            pos = consumed_until
            continue
        prefix = stripped_code[max(0, match.start() - 16): match.start()]
        if re.search(r"\belse\s+$", prefix):
            pos = match.end()
            continue

        branch_preds: list[str] = []
        branch_count = 0
        item_branches = 0
        chain_start = match.start()
        cur_open = match.end() - 1
        chain_end = match.end()

        while True:
            paren_res = _extract_balanced_parens(stripped_code, cur_open)
            if paren_res is None:
                break
            cond_text, after_cond = paren_res
            branch_count += 1
            preds = ITEM_TYPE_PREDICATE_RE.findall(cond_text)
            if preds:
                item_branches += 1
                branch_preds.extend(preds)
            stmt_end = _find_statement_end(stripped_code, after_cond)
            chain_end = stmt_end
            else_match = ELSE_IF_RE.match(stripped_code[stmt_end:])
            if not else_match:
                break
            cur_open = stmt_end + else_match.end() - 1

        if branch_count >= 4 and item_branches >= 4:
            chains.append(
                DispatchChain(
                    path=rel_posix,
                    start_line=_line_of_offset(stripped_code, chain_start),
                    end_line=_line_of_offset(
                        stripped_code, max(chain_start, chain_end - 1)
                    ),
                    branches=branch_count,
                    item_type_branches=item_branches,
                    predicates=sorted(set(branch_preds)),
                    heuristic=heuristic,
                )
            )
            consumed_until = chain_end
            pos = chain_end
        else:
            pos = match.end()
    return chains


def _extract_sig_header(stripped_code: str, brace_pos: int) -> str | None:
    """Check whether '{' at brace_pos opens a function body, returning
    signature text."""
    start = max(0, brace_pos - 600)
    snippet = stripped_code[start:brace_pos]
    cut = max(snippet.rfind(";"), snippet.rfind("{"), snippet.rfind("}"))
    if cut != -1:
        snippet = snippet[cut + 1:]
    lines = [
        ln for ln in snippet.splitlines() if not ln.lstrip().startswith("#")
    ]
    sig = " ".join(ln.strip() for ln in lines if ln.strip())
    if not sig or TYPE_BLOCK_RE.search(sig):
        return None
    paren_depth = 0
    last_close = -1
    for i, ch in enumerate(sig):
        if ch == "(":
            paren_depth += 1
        elif ch == ")" and paren_depth > 0:
            paren_depth -= 1
            if paren_depth == 0:
                last_close = i
    if last_close == -1:
        return None
    tail = sig[last_close + 1:].strip()
    head = sig[: last_close + 1].strip()
    first_word_match = re.match(r"^([A-Za-z_][A-Za-z0-9_]*)\b", head)
    if first_word_match and first_word_match.group(1) in CONTROL_KEYWORDS:
        return None
    if "=" in head and "operator" not in head:
        return None
    if "[" in head and "operator" not in head:
        return None
    if tail and not tail.startswith(":") and not FUNC_SIG_END_RE.search(sig):
        return None
    return head


def measure_file_heuristic(
    path: Path,
    rel_posix: str,
) -> tuple[list[FunctionMetric], list[DispatchChain]]:
    """Measure functions and item-type dispatch chains using bracket-counting
    heuristic."""
    raw = path.read_text(encoding="utf-8", errors="replace")
    stripped = strip_comments_and_strings(raw)
    functions: list[FunctionMetric] = []

    n = len(stripped)
    brace_stack: list[tuple[int, str | None]] = []
    i = 0
    in_preproc = False
    line_no = 1
    while i < n:
        ch = stripped[i]
        if ch == "\n":
            in_preproc = False
            line_no += 1
            i += 1
            continue
        if ch == "#" and (i == 0 or stripped[i - 1] == "\n"):
            in_preproc = True
            i += 1
            continue
        if in_preproc:
            if ch == "\\" and i + 1 < n and stripped[i + 1] == "\n":
                line_no += 1
                i += 2
                continue
            i += 1
            continue
        if ch == "{":
            sig: str | None = None
            inside_fn = any(item[1] is not None for item in brace_stack)
            if not inside_fn:
                sig = _extract_sig_header(stripped, i)
            brace_stack.append((i, sig))
        elif ch == "}" and brace_stack:
            open_pos, sig = brace_stack.pop()
            if sig is not None:
                start_line = _line_of_offset(stripped, open_pos)
                end_line = line_no
                body_lines = max(1, end_line - start_line + 1)
                body_text = stripped[open_pos: i + 1]
                complexity = 1 + len(COMPLEXITY_TOKEN_RE.findall(body_text))
                name_match = FUNC_NAME_RE.findall(sig)
                qname = name_match[-1].strip() if name_match else "<anonymous>"
                short_name = qname.split("::")[-1]
                functions.append(
                    FunctionMetric(
                        path=rel_posix,
                        name=short_name,
                        qualified_name=qname,
                        start_line=start_line,
                        end_line=end_line,
                        body_lines=body_lines,
                        cyclomatic_complexity=complexity,
                        heuristic=True,
                    )
                )
        i += 1

    chains = find_dispatch_chains_in_code(stripped, rel_posix, heuristic=True)
    return functions, chains


def count_item_methods_heuristic(item_h: Path) -> ItemClassMetrics:
    """Fallback heuristic counter for class item method declarations in item.h.
    """
    if not item_h.is_file():
        return ItemClassMetrics(heuristic=True)
    raw = item_h.read_text(encoding="utf-8", errors="replace")
    stripped = strip_comments_and_strings(raw)
    m = re.search(r"\bclass\s+item\b[^{;]*\{", stripped)
    if not m:
        return ItemClassMetrics(heuristic=True)

    start = m.end() - 1
    depth = 0
    end = len(stripped)
    for idx in range(start, len(stripped)):
        if stripped[idx] == "{":
            depth += 1
        elif stripped[idx] == "}":
            depth -= 1
            if depth == 0:
                end = idx
                break
    body = stripped[start + 1: end]

    method_names: list[str] = []
    cur: list[str] = []
    bdepth = 0
    pdepth = 0
    idx = 0
    while idx < len(body):
        ch = body[idx]
        if ch == "(":
            pdepth += 1
            cur.append(ch)
        elif ch == ")":
            pdepth = max(0, pdepth - 1)
            cur.append(ch)
        elif ch == "{":
            if bdepth == 0 and pdepth == 0:
                stmt = "".join(cur).strip()
                cur.clear()
                if "(" in stmt and not TYPE_BLOCK_RE.search(stmt):
                    nm = FUNC_NAME_RE.findall(stmt)
                    if nm:
                        method_names.append(nm[-1].split("::")[-1])
            bdepth += 1
        elif ch == "}":
            bdepth = max(0, bdepth - 1)
            if bdepth == 0:
                cur.clear()
        elif ch == ";" and bdepth == 0 and pdepth == 0:
            stmt = "".join(cur).strip()
            cur.clear()
            if (
                "(" in stmt and
                not stmt.startswith(("friend ", "using ", "typedef ")) and
                not TYPE_BLOCK_RE.search(stmt)
            ):
                nm = FUNC_NAME_RE.findall(stmt)
                if nm:
                    method_names.append(nm[-1].split("::")[-1])
        elif bdepth == 0:
            cur.append(ch)
        idx += 1

    ui_methods: list[str] = []
    ballistic_methods: list[str] = []
    armor_methods: list[str] = []
    for name in method_names:
        cat = classify_item_method(name)
        if cat == "ui":
            ui_methods.append(name)
        elif cat == "ballistic":
            ballistic_methods.append(name)
        elif cat == "armor":
            armor_methods.append(name)

    return ItemClassMetrics(
        method_count=len(method_names),
        ui_methods=ui_methods,
        ballistic_methods=ballistic_methods,
        armor_methods=armor_methods,
        heuristic=True,
    )


def _clang_resource_dir() -> str | None:
    try:
        out = subprocess.check_output(
            ["clang", "-print-resource-dir"],
            stderr=subprocess.DEVNULL,
            text=True,
        ).strip()
        return out or None
    except (OSError, subprocess.CalledProcessError):
        return None


def _sanitize_compile_args(
    raw_args: list[str],
    source_file: str,
    resource_dir: str | None,
) -> list[str]:
    args: list[str] = []
    if resource_dir:
        args.extend(["-resource-dir", resource_dir])
    args.append("-Wno-unknown-warning-option")
    skip_next = False
    src_norm = os.path.normpath(source_file)
    for token in raw_args:
        if skip_next:
            skip_next = False
            continue
        if token == "-o":
            skip_next = True
            continue
        if token == "-c":
            continue
        if os.path.normpath(token) == src_norm:
            continue
        if token == "-Werror" or token.startswith("-Werror="):
            continue
        args.append(token)
    return args


def _pch_signature(args: list[str]) -> tuple[str, ...]:
    """Return subset of flags that must match for Clang PCH reuse."""
    sig: list[str] = []
    i = 0
    while i < len(args):
        tok = args[i]
        if tok.startswith(("-D", "-U", "-std=", "-I", "-isystem")):
            sig.append(tok)
            if tok in ("-D", "-U", "-I", "-isystem") and i + 1 < len(args):
                i += 1
                sig.append(args[i])
        elif tok in ("-fsigned-char", "-funsigned-char", "-mcx16"):
            sig.append(tok)
        i += 1
    return tuple(sorted(sig))


def _prepare_mega_pch(
    root: Path,
    cache_dir: Path,
    tu_items: list[tuple[str, list[str]]],
) -> tuple[Path | None, tuple[str, ...] | None]:
    """Build a reusable Clang PCH for the modal compile flag set when
    beneficial."""
    pch_header = root / "pch" / "main-pch.hpp"
    if len(tu_items) < 20 or not pch_header.is_file():
        return None, None
    sig_counts = Counter(_pch_signature(args) for _, args in tu_items)
    if not sig_counts:
        return None, None
    modal_sig, modal_count = sig_counts.most_common(1)[0]
    if modal_count < 10:
        return None, None
    sample_args = next(
        args for _, args in tu_items if _pch_signature(args) == modal_sig
    )

    extra_headers = [
        "pch/main-pch.hpp",
        "game.h",
        "map.h",
        "character.h",
        "item.h",
        "vehicle.h",
        "monster.h",
        "npc.h",
        "json.h",
        "output.h",
    ]
    existing_headers = [
        h
        for h in extra_headers
        if (root / h).is_file() or (root / "src" / h).is_file()
    ]
    if not existing_headers:
        return None, None

    mega_hpp = cache_dir / ".function_metrics_pch.hpp"
    mega_pch = cache_dir / ".function_metrics_pch.pch"
    content = "".join(f'#include "{h}"\n' for h in existing_headers)
    sig_hash = hashlib.sha256(
        (content + "\0" + "\0".join(modal_sig)).encode("utf-8")
    ).hexdigest()[:16]
    sig_marker = cache_dir / ".function_metrics_pch.sig"

    if (
        mega_pch.is_file() and
        sig_marker.is_file() and
        sig_marker.read_text(encoding="utf-8").strip() == sig_hash
    ):
        pch_mtime = mega_pch.stat().st_mtime_ns
        stale = False
        for h in existing_headers:
            cand = (root / h) if (root / h).is_file() else (root / "src" / h)
            if cand.stat().st_mtime_ns > pch_mtime:
                stale = True
                break
        if not stale:
            return mega_pch, modal_sig

    cache_dir.mkdir(parents=True, exist_ok=True)
    mega_hpp.write_text(content, encoding="utf-8")
    cmd = [
        "clang++",
        "-x",
        "c++-header",
        *sample_args,
        f"-I{root}",
        str(mega_hpp),
        "-o",
        str(mega_pch),
    ]
    try:
        subprocess.run(
            cmd,
            cwd=root,
            check=True,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )
        sig_marker.write_text(sig_hash + "\n", encoding="utf-8")
        return mega_pch, modal_sig
    except (OSError, subprocess.CalledProcessError):
        return None, None


def _qualified_name(cursor: Any) -> str:
    parts: list[str] = []
    cur = cursor
    while cur is not None and cur.kind.name != "TRANSLATION_UNIT":
        if cur.spelling:
            parts.append(cur.spelling)
        cur = cur.semantic_parent
    return "::".join(reversed(parts)) if parts else (cursor.spelling or "")


def _count_cyclomatic_complexity(compound_cursor: Any, ci: Any) -> int:
    branch_kinds = {
        ci.CursorKind.IF_STMT,
        ci.CursorKind.FOR_STMT,
        ci.CursorKind.CXX_FOR_RANGE_STMT,
        ci.CursorKind.WHILE_STMT,
        ci.CursorKind.DO_STMT,
        ci.CursorKind.CASE_STMT,
        ci.CursorKind.CONDITIONAL_OPERATOR,
        ci.CursorKind.CXX_CATCH_STMT,
    }
    land = getattr(getattr(ci, "BinaryOperator", None), "LAnd", None)
    lor = getattr(getattr(ci, "BinaryOperator", None), "LOr", None)
    complexity = 1
    stack = [compound_cursor]
    while stack:
        node = stack.pop()
        kind = node.kind
        if kind in branch_kinds:
            complexity += 1
        elif kind == ci.CursorKind.BINARY_OPERATOR:
            if land is not None and hasattr(node, "binary_operator"):
                if node.binary_operator in (land, lor):
                    complexity += 1
        stack.extend(node.get_children())
    return complexity


def _extract_item_class_from_tu(
    tu: Any,
    item_h_resolved: Path,
    ci: Any,
) -> ItemClassMetrics | None:
    target = str(item_h_resolved)
    method_kinds = {
        ci.CursorKind.CXX_METHOD,
        ci.CursorKind.CONSTRUCTOR,
        ci.CursorKind.DESTRUCTOR,
        ci.CursorKind.FUNCTION_TEMPLATE,
        ci.CursorKind.CONVERSION_FUNCTION,
    }
    for cursor in tu.cursor.get_children():
        if (
            cursor.kind == ci.CursorKind.CLASS_DECL and
            cursor.spelling == "item" and
            cursor.is_definition() and
            cursor.location.file is not None and
            os.path.normpath(cursor.location.file.name) == target
        ):
            methods = [
                ch for ch in cursor.get_children() if ch.kind in method_kinds
            ]
            ui_methods: list[str] = []
            ballistic_methods: list[str] = []
            armor_methods: list[str] = []
            for m in methods:
                cat = classify_item_method(m.spelling)
                if cat == "ui":
                    ui_methods.append(m.spelling)
                elif cat == "ballistic":
                    ballistic_methods.append(m.spelling)
                elif cat == "armor":
                    armor_methods.append(m.spelling)
            return ItemClassMetrics(
                method_count=len(methods),
                ui_methods=ui_methods,
                ballistic_methods=ballistic_methods,
                armor_methods=armor_methods,
                heuristic=False,
            )
    return None


def _extract_if_chains_from_subtree(
    root_cursor: Any,
    rel_posix: str,
    fname_norm: str,
    ci: Any,
    file_text_cache: dict[str, str],
) -> list[DispatchChain]:
    """Extract >=4-branch item-type IF_STMT chains inside a single SIM
    function/subtree."""
    chains: list[DispatchChain] = []
    visited_ifs: set[tuple[int, int]] = set()

    def get_stripped_lines(abs_file: str) -> list[str]:
        if abs_file not in file_text_cache:
            raw = Path(abs_file).read_text(encoding="utf-8", errors="replace")
            file_text_cache[abs_file] = strip_comments_and_strings(raw)
        return file_text_cache[abs_file].splitlines()

    def slice_cond_text(if_cursor: Any, abs_file: str) -> str:
        children = list(if_cursor.get_children())
        if len(children) < 2:
            return ""
        has_else = len(children) >= 3 and (
            children[-1].kind == ci.CursorKind.IF_STMT or
            len(children) == 4 or
            children[0].kind not in
            (ci.CursorKind.DECL_STMT, ci.CursorKind.NULL_STMT)
        )
        cond_cursor = (
            children[-3]
            if (has_else and len(children) >= 4)
            else (
                children[1]
                if (not has_else and len(children) >= 3)
                else children[0]
            )
        )
        sl = cond_cursor.extent.start.line
        sc = cond_cursor.extent.start.column
        el = cond_cursor.extent.end.line
        ec = cond_cursor.extent.end.column
        lines = get_stripped_lines(abs_file)
        if sl < 1 or el > len(lines):
            return ""
        if sl == el:
            return lines[sl - 1][max(0, sc - 1): max(0, ec - 1)]
        parts = [lines[sl - 1][max(0, sc - 1):]]
        for ln in range(sl + 1, el):
            parts.append(lines[ln - 1])
        parts.append(lines[el - 1][: max(0, ec - 1)])
        return "\n".join(parts)

    stack = [root_cursor]
    while stack:
        node = stack.pop()
        if node.kind == ci.CursorKind.IF_STMT:
            key = (node.extent.start.line, node.extent.start.column)
            if key not in visited_ifs:
                chain_nodes: list[Any] = []
                cur = node
                while cur is not None and cur.kind == ci.CursorKind.IF_STMT:
                    visited_ifs.add(
                        (cur.extent.start.line, cur.extent.start.column)
                    )
                    chain_nodes.append(cur)
                    ch = list(cur.get_children())
                    if len(ch) >= 3 and ch[-1].kind == ci.CursorKind.IF_STMT:
                        cur = ch[-1]
                    else:
                        cur = None
                if len(chain_nodes) >= 4:
                    preds: list[str] = []
                    item_branches = 0
                    for br in chain_nodes:
                        cond_txt = slice_cond_text(br, fname_norm)
                        found = ITEM_TYPE_PREDICATE_RE.findall(cond_txt)
                        if found:
                            item_branches += 1
                            preds.extend(found)
                    if item_branches >= 4:
                        chains.append(
                            DispatchChain(
                                path=rel_posix,
                                start_line=chain_nodes[0].extent.start.line,
                                end_line=chain_nodes[-1].extent.end.line,
                                branches=len(chain_nodes),
                                item_type_branches=item_branches,
                                predicates=sorted(set(preds)),
                                heuristic=False,
                            )
                        )
        stack.extend(node.get_children())
    return chains


_WORKER_INDEX: Any = None
_WORKER_LF_USRS: frozenset[str] = frozenset()
_WORKER_LF_PORT_HEADERS: frozenset[str] = frozenset()


def _init_sim_worker(
    lf_usrs: frozenset[str],
    lf_port_headers: frozenset[str] = frozenset(),
) -> None:
    global _WORKER_LF_USRS, _WORKER_LF_PORT_HEADERS
    _WORKER_LF_USRS = lf_usrs
    _WORKER_LF_PORT_HEADERS = lf_port_headers


def _make_rel_lookup(root: Path):
    resolved_root = root.resolve()
    root_prefix = str(resolved_root) + os.sep
    rel_cache: dict[str, str | None] = {}

    def lookup(loc_file: Any) -> tuple[str | None, str | None]:
        if loc_file is None:
            return None, None
        fname = os.path.normpath(loc_file.name)
        if fname not in rel_cache:
            if fname.startswith(root_prefix):
                rel_cache[fname] = fname[len(root_prefix):].replace(
                    os.sep, "/"
                )
            else:
                try:
                    rel_cache[fname] = (
                        Path(fname)
                        .resolve()
                        .relative_to(resolved_root)
                        .as_posix()
                    )
                except ValueError:
                    rel_cache[fname] = None
        return fname, rel_cache[fname]

    return lookup


def _collect_src_include_graph(
    root: Path,
) -> tuple[dict[str, list[str]], set[str], set[str]]:
    """Build directed #include graph across non-vendored src/ files and
    classify headers."""
    resolved_root = root.resolve()
    src_dir = resolved_root / "src"
    adj: dict[str, list[str]] = {}
    sim_headers: set[str] = set()
    lf_headers: set[str] = set()
    if not src_dir.is_dir():
        return adj, sim_headers, lf_headers

    all_headers: dict[str, str] = {}
    by_rel_src: dict[str, str] = {}
    by_dir_name: dict[tuple[str, str], str] = {}
    by_name: dict[str, list[str]] = {}
    file_paths: list[tuple[Path, str]] = []

    for path in sorted(src_dir.rglob("*")):
        ensure_no_obj_lua(path)
        if not path.is_file() or path.suffix not in SOURCE_SUFFIXES:
            continue
        rel_parts = path.relative_to(src_dir).parts
        if rel_parts and rel_parts[0] in {
            "third-party",
            "lua",
            "sol",
            "chkjson",
            "obj-lua",
        }:
            continue
        rel_posix = path.relative_to(resolved_root).as_posix()
        file_paths.append((path, rel_posix))
        if path.suffix == ".h":
            all_headers[rel_posix] = rel_posix
            rel_src = path.relative_to(src_dir).as_posix()
            by_rel_src[rel_src] = rel_posix
            parent_rel = Path(rel_posix).parent.as_posix()
            by_dir_name[(parent_rel, path.name)] = rel_posix
            by_name.setdefault(path.name, []).append(rel_posix)
            if rel_posix.startswith(LEGACY_FRONTENDS_PREFIX):
                lf_headers.add(rel_posix)
            elif is_sim_path(resolved_root, path):
                sim_headers.add(rel_posix)

    for path, rel_posix in file_paths:
        parent_rel = Path(rel_posix).parent.as_posix()
        targets: list[str] = []
        raw = path.read_text(encoding="utf-8", errors="replace")
        for line in raw.splitlines():
            m = INCLUDE_RE.match(line)
            if not m:
                continue
            inc = os.path.normpath(m.group("path")).replace(os.sep, "/")
            if inc.startswith("./"):
                inc = inc[2:]
            hit = (
                by_dir_name.get((parent_rel, Path(inc).name))
                if "/" not in inc
                else None
            )
            if hit is None:
                hit = by_rel_src.get(inc)
            if hit is None:
                cand = os.path.normpath(f"{parent_rel}/{inc}").replace(
                    os.sep, "/"
                )
                hit = all_headers.get(cand)
            if hit is None and "/" not in inc:
                cands = by_name.get(inc, [])
                if len(cands) == 1:
                    hit = cands[0]
            if hit is not None:
                targets.append(hit)
        adj[rel_posix] = targets
    return adj, sim_headers, lf_headers


def _assign_headers_to_tus(
    tu_rels: list[str],
    target_headers: set[str],
    adj: dict[str, list[str]],
) -> tuple[dict[str, tuple[str, ...]], list[str]]:
    """Assign each reachable header to at most one TU via BFS over #include
    edges."""
    claimed: set[str] = set()
    assigned_by_tu: dict[str, tuple[str, ...]] = {}
    for tu_rel in sorted(tu_rels):
        owned: list[str] = [tu_rel]
        seen: set[str] = {tu_rel}
        q: deque[str] = deque([tu_rel])
        while q:
            cur = q.popleft()
            for nxt in adj.get(cur, ()):
                if nxt in seen:
                    continue
                seen.add(nxt)
                if nxt in target_headers and nxt not in claimed:
                    claimed.add(nxt)
                    owned.append(nxt)
                q.append(nxt)
        assigned_by_tu[tu_rel] = tuple(owned)
    unclaimed = sorted(target_headers - claimed)
    return assigned_by_tu, unclaimed


def _collect_includes_meta(tu: Any) -> list[list[Any]]:
    includes: list[list[Any]] = []
    seen_inc: set[str] = set()
    for inc in tu.get_includes():
        inc_path = os.path.normpath(inc.include.name)
        if inc_path in seen_inc:
            continue
        seen_inc.add(inc_path)
        try:
            st = os.stat(inc_path)
            includes.append([inc_path, st.st_mtime_ns, st.st_size])
        except OSError:
            pass
    return includes


def _open_tu(
    file_str: str,
    args: list[str],
    pch_path_str: str,
    ci: Any,
) -> Any:
    global _WORKER_INDEX
    if _WORKER_INDEX is None:
        _WORKER_INDEX = ci.Index.create()
    parse_args = list(args)
    tu = None
    if pch_path_str:
        try:
            tu = _WORKER_INDEX.parse(
                file_str,
                args=[*parse_args, "-include-pch", pch_path_str],
                options=ci.TranslationUnit.PARSE_INCOMPLETE,
            )
        except ci.TranslationUnitLoadError:
            tu = None
    if tu is None:
        tu = _WORKER_INDEX.parse(
            file_str,
            args=parse_args,
            options=ci.TranslationUnit.PARSE_INCOMPLETE,
        )
    return tu


def _extract_calls_from_subtree(
    root_cursor: Any,
    assigned_set: frozenset[str],
    loc_rel: Any,
    ci: Any,
    fn_kinds: set[Any],
    method_or_ctor_kinds: set[Any],
    lf_usrs: frozenset[str],
    lf_port_headers: frozenset[str],
    enclosing_is_port_impl: bool,
    seen_calls: set[tuple[str, int, int, str]],
) -> tuple[
    list[dict[str, Any]],
    list[dict[str, Any]],
    list[dict[str, Any]],
    list[dict[str, Any]],
]:
    u1_hits: list[dict[str, Any]] = []
    u4_hits: list[dict[str, Any]] = []
    u5_hits: list[dict[str, Any]] = []
    v1_hits: list[dict[str, Any]] = []
    ctor_dtor_kinds = {ci.CursorKind.CONSTRUCTOR, ci.CursorKind.DESTRUCTOR}
    stack = [root_cursor]
    while stack:
        node = stack.pop()
        if node.kind == ci.CursorKind.CALL_EXPR:
            _, call_rel = loc_rel(node.location.file)
            if call_rel is not None and call_rel in assigned_set:
                ref = node.referenced
                if ref is not None and ref.kind in fn_kinds:
                    if not (
                        ref.kind in method_or_ctor_kinds and
                        ref.is_default_method()
                    ):
                        usr = ref.get_usr() or ""
                        _, ref_rel = loc_rel(ref.location.file)
                        defn = ref.get_definition()
                        def_rel = (
                            loc_rel(defn.location.file)[1]
                            if defn is not None
                            else None
                        )
                        is_u1 = (usr in lf_usrs) or (
                            def_rel is not None and
                            def_rel.startswith(LEGACY_FRONTENDS_PREFIX)
                        )
                        port_cat: str | None = None
                        target_hdr = ""
                        if (
                            not is_u1 and
                            not enclosing_is_port_impl and
                            not _is_port_impl_file(
                                call_rel, lf_port_headers
                            )
                        ):
                            if ref_rel is not None and (
                                ref_rel in lf_port_headers or
                                ref_rel.startswith(SIM_PROMPT_PORT_PREFIX)
                            ):
                                target_hdr = ref_rel
                            elif def_rel is not None and (
                                def_rel in lf_port_headers or
                                def_rel.startswith(SIM_PROMPT_PORT_PREFIX)
                            ):
                                target_hdr = def_rel
                            if target_hdr:
                                port_cat = classify_sim_port_call(
                                    target_hdr,
                                    ref.spelling or "",
                                    lf_port_headers,
                                    is_ctor_or_dtor=(
                                        ref.kind in ctor_dtor_kinds
                                    ),
                                )
                        if is_u1 or port_cat is not None:
                            line = int(node.location.line)
                            col = int(node.location.column)
                            callee = _qualified_name(ref) or ref.spelling or ""
                            ckey = (call_rel, line, col, usr or callee)
                            if ckey not in seen_calls:
                                seen_calls.add(ckey)
                                rec = {
                                    "path": call_rel,
                                    "line": line,
                                    "col": col,
                                    "callee": callee,
                                    "usr": usr,
                                    "target_file": target_hdr or
                                    def_rel or
                                    ref_rel or
                                    "",
                                }
                                if is_u1:
                                    u1_hits.append(rec)
                                elif port_cat == "U4":
                                    u4_hits.append(rec)
                                elif port_cat == "U5":
                                    u5_hits.append(rec)
                                elif port_cat == "V1":
                                    v1_hits.append(rec)
        stack.extend(node.get_children())
    return u1_hits, u4_hits, u5_hits, v1_hits


def _parse_lf_tu_worker(task: tuple[Any, ...]) -> dict[str, Any]:
    """Pass 1 worker: collect defined USRs and frontend-registered src/sim/**
    port headers."""
    import clang.cindex as ci

    root_str, file_str, rel_posix, args, pch_path_str, assigned_rels = task
    root = Path(root_str).resolve()
    loc_rel = _make_rel_lookup(root)
    tu = _open_tu(file_str, args, pch_path_str, ci)
    assigned_set = frozenset(assigned_rels)

    fn_kinds = {
        ci.CursorKind.FUNCTION_DECL,
        ci.CursorKind.CXX_METHOD,
        ci.CursorKind.CONSTRUCTOR,
        ci.CursorKind.DESTRUCTOR,
        ci.CursorKind.FUNCTION_TEMPLATE,
        ci.CursorKind.CONVERSION_FUNCTION,
    }
    method_or_ctor_kinds = {
        ci.CursorKind.CXX_METHOD,
        ci.CursorKind.CONSTRUCTOR,
        ci.CursorKind.DESTRUCTOR,
    }
    container_kinds = {
        ci.CursorKind.NAMESPACE,
        ci.CursorKind.CLASS_DECL,
        ci.CursorKind.STRUCT_DECL,
        ci.CursorKind.CLASS_TEMPLATE,
        ci.CursorKind.LINKAGE_SPEC,
    }

    defined_usrs: list[str] = []
    seen_usrs: set[str] = set()
    registered_sim_headers: set[str] = set()

    def scan_subtree_for_port_registrations(root_node: Any) -> None:
        sub_stack = list(root_node.get_children())
        while sub_stack:
            node = sub_stack.pop()
            _, nrel = loc_rel(node.location.file)
            if nrel is not None and not nrel.startswith(
                LEGACY_FRONTENDS_PREFIX
            ):
                continue
            if node.kind == ci.CursorKind.CXX_BASE_SPECIFIER:
                base_ref = node.referenced
                if base_ref is None:
                    base_ref = node.type.get_declaration()
                if base_ref is not None:
                    _, brel = loc_rel(base_ref.location.file)
                    if brel is not None and brel.startswith(SIM_PREFIX):
                        registered_sim_headers.add(brel)
            elif node.kind == ci.CursorKind.CALL_EXPR:
                ref = node.referenced
                if ref is not None and (ref.spelling or "").startswith(
                    ("register_", "set_")
                ):
                    _, rrel = loc_rel(ref.location.file)
                    defn = ref.get_definition()
                    drel = (
                        loc_rel(defn.location.file)[1]
                        if defn is not None
                        else None
                    )
                    for cand in (rrel, drel):
                        if cand is not None and cand.startswith(SIM_PREFIX):
                            registered_sim_headers.add(cand)
            sub_stack.extend(node.get_children())

    stack = list(tu.cursor.get_children())
    while stack:
        cursor = stack.pop()
        _, frel = loc_rel(cursor.location.file)
        if frel is None or (
            frel not in assigned_set and
            not frel.startswith(LEGACY_FRONTENDS_PREFIX)
        ):
            continue
        if cursor.kind == ci.CursorKind.CXX_BASE_SPECIFIER:
            base_ref = cursor.referenced
            if base_ref is None:
                base_ref = cursor.type.get_declaration()
            if base_ref is not None:
                _, brel = loc_rel(base_ref.location.file)
                if brel is not None and brel.startswith(SIM_PREFIX):
                    registered_sim_headers.add(brel)
            continue
        if cursor.kind in fn_kinds and cursor.is_definition():
            if not (
                cursor.kind in method_or_ctor_kinds and
                cursor.is_default_method()
            ):
                if frel in assigned_set:
                    usr = cursor.get_usr() or ""
                    if usr and usr not in seen_usrs:
                        seen_usrs.add(usr)
                        defined_usrs.append(usr)
                    scan_subtree_for_port_registrations(cursor)
            continue
        if cursor.kind in (ci.CursorKind.VAR_DECL, ci.CursorKind.FIELD_DECL):
            if frel in assigned_set:
                scan_subtree_for_port_registrations(cursor)
            continue
        if cursor.kind in container_kinds:
            stack.extend(cursor.get_children())

    src_st = os.stat(file_str)
    return {
        "rel_posix": rel_posix,
        "source_stat": [src_st.st_mtime_ns, src_st.st_size],
        "includes": _collect_includes_meta(tu),
        "defined_usrs": defined_usrs,
        "registered_sim_headers": sorted(registered_sim_headers),
    }


def _parse_tu_worker(task: tuple[Any, ...]) -> dict[str, Any]:
    """Worker entry point to parse one TU with libclang and extract AST +
    callgraph metrics."""
    import clang.cindex as ci

    (
        root_str,
        file_str,
        rel_posix,
        args,
        pch_path_str,
        item_h_str,
        assigned_rels,
    ) = task
    root = Path(root_str).resolve()
    loc_rel = _make_rel_lookup(root)
    tu = _open_tu(file_str, args, pch_path_str, ci)
    assigned_set = frozenset(assigned_rels)
    lf_usrs = _WORKER_LF_USRS
    lf_port_headers = _WORKER_LF_PORT_HEADERS

    diags = sum(1 for d in tu.diagnostics if d.severity >= 3)
    fn_kinds = {
        ci.CursorKind.FUNCTION_DECL,
        ci.CursorKind.CXX_METHOD,
        ci.CursorKind.CONSTRUCTOR,
        ci.CursorKind.DESTRUCTOR,
        ci.CursorKind.FUNCTION_TEMPLATE,
        ci.CursorKind.CONVERSION_FUNCTION,
    }
    method_or_ctor_kinds = {
        ci.CursorKind.CXX_METHOD,
        ci.CursorKind.CONSTRUCTOR,
        ci.CursorKind.DESTRUCTOR,
    }
    container_kinds = {
        ci.CursorKind.NAMESPACE,
        ci.CursorKind.CLASS_DECL,
        ci.CursorKind.STRUCT_DECL,
        ci.CursorKind.CLASS_TEMPLATE,
        ci.CursorKind.LINKAGE_SPEC,
    }

    functions: list[dict[str, Any]] = []
    chains: list[DispatchChain] = []
    u1_calls: list[dict[str, Any]] = []
    u4_calls: list[dict[str, Any]] = []
    u5_calls: list[dict[str, Any]] = []
    v1_calls: list[dict[str, Any]] = []
    seen_fn: set[tuple[str, int, int, str]] = set()
    seen_calls: set[tuple[str, int, int, str]] = set()
    file_text_cache: dict[str, str] = {}

    stack = list(tu.cursor.get_children())
    while stack:
        cursor = stack.pop()
        fname, frel = loc_rel(cursor.location.file)
        if fname is None or frel is None or frel not in assigned_set:
            continue
        if cursor.kind in fn_kinds and cursor.is_definition():
            compound = None
            for ch in cursor.get_children():
                if ch.kind == ci.CursorKind.COMPOUND_STMT:
                    compound = ch
                    break
            if compound is not None:
                sline = compound.extent.start.line
                eline = compound.extent.end.line
                body_lines = max(1, eline - sline + 1)
                qname = _qualified_name(cursor)
                fn_key = (frel, sline, eline, qname)
                if fn_key not in seen_fn:
                    seen_fn.add(fn_key)
                    cc = _count_cyclomatic_complexity(compound, ci)
                    functions.append(
                        {
                            "path": frel,
                            "name": cursor.spelling,
                            "qualified_name": qname,
                            "start_line": sline,
                            "end_line": eline,
                            "body_lines": body_lines,
                            "cyclomatic_complexity": cc,
                            "heuristic": False,
                        }
                    )
                    chains.extend(
                        _extract_if_chains_from_subtree(
                            compound,
                            frel,
                            fname,
                            ci,
                            file_text_cache,
                        )
                    )
            if not (
                cursor.kind in method_or_ctor_kinds and
                cursor.is_default_method()
            ):
                canon = cursor.canonical
                canon_rel = (
                    loc_rel(canon.location.file)[1]
                    if canon is not None
                    else None
                )
                enclosing_is_port_impl = bool(
                    canon_rel and canon_rel in lf_port_headers
                )
                c_u1, c_u4, c_u5, c_v1 = _extract_calls_from_subtree(
                    cursor,
                    assigned_set,
                    loc_rel,
                    ci,
                    fn_kinds,
                    method_or_ctor_kinds,
                    lf_usrs,
                    lf_port_headers,
                    enclosing_is_port_impl,
                    seen_calls,
                )
                u1_calls.extend(c_u1)
                u4_calls.extend(c_u4)
                u5_calls.extend(c_u5)
                v1_calls.extend(c_v1)
            continue
        if cursor.kind in (ci.CursorKind.VAR_DECL, ci.CursorKind.FIELD_DECL):
            c_u1, c_u4, c_u5, c_v1 = _extract_calls_from_subtree(
                cursor,
                assigned_set,
                loc_rel,
                ci,
                fn_kinds,
                method_or_ctor_kinds,
                lf_usrs,
                lf_port_headers,
                False,
                seen_calls,
            )
            u1_calls.extend(c_u1)
            u4_calls.extend(c_u4)
            u5_calls.extend(c_u5)
            v1_calls.extend(c_v1)
            continue
        if cursor.kind in container_kinds:
            stack.extend(cursor.get_children())

    item_class_dict: dict[str, Any] | None = None
    if item_h_str and os.path.normpath(file_str).endswith("item.cpp"):
        ic = _extract_item_class_from_tu(tu, Path(item_h_str), ci)
        if ic is not None:
            item_class_dict = asdict(ic)

    src_st = os.stat(file_str)
    return {
        "rel_posix": rel_posix,
        "source_stat": [src_st.st_mtime_ns, src_st.st_size],
        "includes": _collect_includes_meta(tu),
        "functions": functions,
        "dispatch_chains": [asdict(c) for c in chains],
        "u1_calls": u1_calls,
        "u4_calls": u4_calls,
        "u5_calls": u5_calls,
        "v1_calls": v1_calls,
        "item_class": item_class_dict,
        "diagnostics": diags,
    }


def _cache_entry_valid(
    entry: dict[str, Any],
    file_path: Path,
    args_hash: str,
    extra_sig: str = "",
) -> bool:
    if (
        entry.get("args_hash") != args_hash or
        entry.get("extra_sig", "") != extra_sig
    ):
        return False
    try:
        st = os.stat(file_path)
    except OSError:
        return False
    if [st.st_mtime_ns, st.st_size] != entry.get("source_stat"):
        return False
    for inc_path, mtime_ns, size in entry.get("includes", []):
        try:
            ist = os.stat(inc_path)
        except OSError:
            return False
        if ist.st_mtime_ns != mtime_ns or ist.st_size != size:
            return False
    return True


def _load_src_compile_commands_entries(
    root: Path,
    compile_commands: Path,
) -> tuple[list[tuple[str, str, list[str]]], list[tuple[str, str, list[str]]]]:
    data = json.loads(compile_commands.read_text(encoding="utf-8"))
    res_dir = _clang_resource_dir()
    seen: set[str] = set()
    lf_entries: list[tuple[str, str, list[str]]] = []
    sim_entries: list[tuple[str, str, list[str]]] = []
    root_resolved = root.resolve()

    for item in data:
        raw_file = item.get("file", "")
        directory = item.get("directory", str(compile_commands.parent))
        fpath = Path(raw_file)
        if not fpath.is_absolute():
            fpath = Path(directory) / fpath
        fpath = fpath.resolve()
        fstr = str(fpath)
        if fstr in seen or not fpath.is_file():
            continue
        try:
            rel_posix = fpath.relative_to(root_resolved).as_posix()
        except ValueError:
            continue
        is_lf = rel_posix.startswith(LEGACY_FRONTENDS_PREFIX)
        is_sim = is_sim_path(root_resolved, fpath)
        if not is_lf and not is_sim:
            continue
        seen.add(fstr)
        if "arguments" in item and isinstance(item["arguments"], list):
            raw_tokens = list(item["arguments"])[1:]
        else:
            raw_tokens = shlex.split(item.get("command", ""))[1:]
        args = _sanitize_compile_args(raw_tokens, raw_file, res_dir)
        entry = (fstr, rel_posix, args)
        if is_lf:
            lf_entries.append(entry)
        else:
            sim_entries.append(entry)
    return lf_entries, sim_entries


def _heuristic_ui_and_prompt_calls(
    root: Path,
    target_files: list[Path],
) -> tuple[
    list[dict[str, Any]],
    list[dict[str, Any]],
    list[dict[str, Any]],
    list[dict[str, Any]],
]:
    """Heuristic fallback for U1/U4/U5/V1 calls when compile_commands.json is
    absent."""
    decl_re = re.compile(
        r"\b(?:bool|void|char|int|long|unsigned|size_t|auto|action_id|"
        r"RgbaColor4|ScreenDims2D|TerminalDims2D|VehicleTileDecorationInfo|"
        r"TurnInputSessionId|DialogueSessionId|ComputerTerminalSessionId|"
        r"FrontendWindowsHandleId|"
        r"WORLD\s*\*|computer_terminal_window\s*\*|game_frontend_windows\s*\*|"
        r"(?:const\s+)?(?:std|ccb::protocol)::[A-Za-z0-9_:<>]+\s*(?:&|\*)?)\s+"
        r"([A-Za-z_][A-Za-z0-9_]*)\s*\("
    )
    port_headers: set[str] = set()
    prompts_dir = root / "src/sim/prompts"
    if prompts_dir.is_dir():
        for p in sorted(prompts_dir.rglob("*.h")):
            if p.is_file():
                port_headers.add(p.relative_to(root).as_posix())
    for extra_hdr in (
        SIM_VIEWPORT_PRESENTATION_HEADER,
        SIM_LEGACY_RUNTIME_BRIDGE_HEADER,
    ):
        if (root / extra_hdr).is_file():
            port_headers.add(extra_hdr)

    # Also detect any src/sim/**/*.h included by src/legacy_frontends/** with
    # register_ or inheritance.
    lf_dir = root / "src/legacy_frontends"
    if lf_dir.is_dir():
        sim_inc_re = re.compile(
            r'^\s*#\s*include\s*"(sim/[^"]+\.h)"', re.MULTILINE
        )
        for p in sorted(lf_dir.rglob("*")):
            if not p.is_file() or p.suffix not in SOURCE_SUFFIXES:
                continue
            txt = p.read_text(encoding="utf-8", errors="replace")
            for m in sim_inc_re.finditer(txt):
                cand = "src/" + m.group(1)
                if (root / cand).is_file():
                    port_headers.add(cand)

    lf_port_headers = frozenset(port_headers)
    fn_to_hdr: dict[str, str] = {}
    for hdr_rel in sorted(lf_port_headers):
        hp = root / hdr_rel
        if not hp.is_file():
            continue
        stripped = strip_comments_and_strings(
            hp.read_text(encoding="utf-8", errors="replace")
        )
        for m in decl_re.finditer(stripped):
            fn = m.group(1)
            if (
                classify_sim_port_call(hdr_rel, fn, lf_port_headers) is not
                None
            ):
                fn_to_hdr.setdefault(fn, hdr_rel)

    if not fn_to_hdr:
        return [], [], [], []

    port_re = re.compile(
        r"\b(" + "|".join(re.escape(n) for n in sorted(fn_to_hdr)) + r")\s*\("
    )
    u4_calls: list[dict[str, Any]] = []
    u5_calls: list[dict[str, Any]] = []
    v1_calls: list[dict[str, Any]] = []
    for path in target_files:
        try:
            rel = path.relative_to(root).as_posix()
        except ValueError:
            rel = path.as_posix()
        if _is_port_impl_file(rel, lf_port_headers):
            continue
        raw = path.read_text(encoding="utf-8", errors="replace")
        stripped = strip_comments_and_strings(raw)
        for idx, (raw_ln, code_ln) in enumerate(
            zip(raw.splitlines(), stripped.splitlines()), start=1
        ):
            if INCLUDE_RE.match(raw_ln):
                continue
            for m in port_re.finditer(code_ln):
                fn = m.group(1)
                hdr_rel = fn_to_hdr[fn]
                cat = classify_sim_port_call(hdr_rel, fn, lf_port_headers)
                if cat is None:
                    continue
                rec = {
                    "path": rel,
                    "line": idx,
                    "col": m.start() + 1,
                    "callee": fn,
                    "usr": "",
                    "target_file": hdr_rel,
                }
                if cat == "U4":
                    u4_calls.append(rec)
                elif cat == "U5":
                    u5_calls.append(rec)
                elif cat == "V1":
                    v1_calls.append(rec)
    return [], u4_calls, u5_calls, v1_calls


def measure_repository(
    root: Path,
    compile_commands: Path | None = None,
    files: list[Path] | None = None,
    use_cache: bool = True,
    workers: int | None = None,
) -> MetricsResult:
    """Measure function metrics and U1/U4/U5/V1 callgraphs across SIM scope."""
    resolved_root = root.resolve()
    ensure_no_obj_lua(resolved_root)

    if compile_commands is not None and compile_commands.is_file():
        try:
            import clang.cindex as _ci  # noqa: F401
        except ImportError:
            compile_commands = None

    if compile_commands is None or not compile_commands.is_file():
        target_files = (
            [p.resolve() for p in files]
            if files is not None
            else iter_sim_files(resolved_root)
        )
        all_funcs: list[FunctionMetric] = []
        all_chains: list[DispatchChain] = []
        for path in target_files:
            try:
                rel = path.relative_to(resolved_root).as_posix()
            except ValueError:
                rel = path.as_posix()
            fns, chs = measure_file_heuristic(path, rel)
            all_funcs.extend(fns)
            all_chains.extend(chs)
        u1_calls, u4_calls, u5_calls, v1_calls = (
            _heuristic_ui_and_prompt_calls(resolved_root, target_files)
        )
        item_metrics = count_item_methods_heuristic(
            resolved_root / "src" / "item.h"
        )
        all_funcs.sort(key=lambda f: (-f.body_lines, f.path, f.start_line))
        all_chains.sort(key=lambda c: (-c.branches, c.path, c.start_line))
        return MetricsResult(
            mode="heuristic",
            functions=all_funcs,
            dispatch_chains=all_chains,
            item_class=item_metrics,
            diagnostics_count=0,
            files_scanned=len(target_files),
            u1_calls=u1_calls,
            u4_calls=u4_calls,
            u5_calls=u5_calls,
            v1_calls=v1_calls,
        )

    lf_entries, sim_entries = _load_src_compile_commands_entries(
        resolved_root, compile_commands
    )
    adj, sim_headers, lf_headers = _collect_src_include_graph(resolved_root)
    lf_assigned_by_tu, _ = _assign_headers_to_tus(
        [rel for _, rel, _ in lf_entries], lf_headers, adj
    )
    sim_assigned_by_tu, unclaimed_sim_headers = _assign_headers_to_tus(
        [rel for _, rel, _ in sim_entries], sim_headers, adj
    )

    cache_path = compile_commands.parent / ".function_metrics_cache.json"
    cache_data: dict[str, Any] = {
        "version": CACHE_VERSION,
        "entries": {},
        "lf_entries": {},
    }
    if use_cache and cache_path.is_file():
        try:
            loaded = json.loads(cache_path.read_text(encoding="utf-8"))
            if loaded.get("version") == CACHE_VERSION and isinstance(
                loaded.get("entries"), dict
            ):
                cache_data = loaded
                cache_data.setdefault("lf_entries", {})
        except (OSError, json.JSONDecodeError):
            pass

    cache_dirty = False

    # Pass 1: collect all defined USRs and frontend-registered src/sim/** port
    # headers.
    cached_lf: dict[str, Any] = cache_data["lf_entries"]
    lf_pending: list[
        tuple[str, str, list[str], str, str, tuple[str, ...]]
    ] = []
    lf_results: list[dict[str, Any]] = []
    for fstr, rel_posix, args in lf_entries:
        assigned_rels = lf_assigned_by_tu.get(rel_posix, (rel_posix,))
        args_hash = hashlib.sha256(
            "\0".join(args).encode("utf-8")
        ).hexdigest()[:16]
        assigned_sig = hashlib.sha256(
            "\0".join(assigned_rels).encode("utf-8")
        ).hexdigest()[:16]
        centry = cached_lf.get(rel_posix) if use_cache else None
        if isinstance(centry, dict) and _cache_entry_valid(
            centry, Path(fstr), args_hash, assigned_sig
        ):
            lf_results.append(centry)
        else:
            lf_pending.append(
                (fstr, rel_posix, args, args_hash, assigned_sig, assigned_rels)
            )

    if lf_pending:
        pch_path, pch_sig = _prepare_mega_pch(
            resolved_root,
            compile_commands.parent,
            [(fstr, args) for fstr, _, args, _, _, _ in lf_pending],
        )
        lf_tasks = [
            (
                str(resolved_root),
                fstr,
                rel_posix,
                args,
                str(pch_path)
                if pch_path is not None and pch_sig == _pch_signature(args)
                else "",
                assigned_rels,
            )
            for fstr, rel_posix, args, _, _, assigned_rels in lf_pending
        ]
        n_workers = workers or min(2, os.cpu_count() or 2, len(lf_tasks))
        if n_workers <= 1 or len(lf_tasks) == 1:
            new_lf = [_parse_lf_tu_worker(t) for t in lf_tasks]
        else:
            ctx = mp.get_context("spawn")
            with ctx.Pool(processes=n_workers) as pool:
                new_lf = pool.map(_parse_lf_tu_worker, lf_tasks)
        for (_, rel_posix, _, args_hash, assigned_sig, _), res in zip(
            lf_pending, new_lf
        ):
            res["args_hash"] = args_hash
            res["extra_sig"] = assigned_sig
            cached_lf[rel_posix] = res
            lf_results.append(res)
        cache_dirty = True

    lf_usr_set: set[str] = set()
    lf_reg_sim_set: set[str] = set()
    for lres in lf_results:
        lf_usr_set.update(lres.get("defined_usrs", []))
        lf_reg_sim_set.update(lres.get("registered_sim_headers", []))
    lf_defined_usrs = frozenset(lf_usr_set)
    # Union AST-discovered frontend-registered src/sim/** headers with
    # src/sim/prompts/*.h floor.
    prompt_hdr_floor = {
        h for h in sim_headers if h.startswith(SIM_PROMPT_PORT_PREFIX)
    }
    lf_port_headers = frozenset(lf_reg_sim_set | prompt_hdr_floor)
    lf_usrs_hash = hashlib.sha256(
        (
            "\0".join(sorted(lf_defined_usrs)) +
            "\nPORTS\n" +
            "\0".join(sorted(lf_port_headers))
        ).encode("utf-8")
    ).hexdigest()[:16]

    # Select target SIM entries (full repo vs --files subset).
    req_rel_set: set[str] | None = None
    synthetic_sim_entries: list[
        tuple[str, str, list[str], tuple[str, ...]]
    ] = []
    if files is not None:
        req_rel_set = set()
        for p in files:
            rp = p.resolve()
            try:
                req_rel_set.add(rp.relative_to(resolved_root).as_posix())
            except ValueError:
                pass
        hdr_to_tu = {
            hdr: tu_rel
            for tu_rel, assigned in sim_assigned_by_tu.items()
            for hdr in assigned
            if hdr != tu_rel
        }
        chosen_tu_rels: set[str] = set()
        for req_rel in sorted(req_rel_set):
            if req_rel in sim_assigned_by_tu:
                chosen_tu_rels.add(req_rel)
            elif req_rel in hdr_to_tu:
                chosen_tu_rels.add(hdr_to_tu[req_rel])
            elif (resolved_root / req_rel).is_file():
                base_args = (
                    sim_entries[0][2]
                    if sim_entries
                    else ["-std=c++17", f"-I{resolved_root / 'src'}"]
                )
                synthetic_sim_entries.append(
                    (
                        str(resolved_root / req_rel),
                        req_rel,
                        ["-x", "c++-header", *base_args],
                        (req_rel,),
                    )
                )
        active_sim_entries = [e for e in sim_entries if e[1] in chosen_tu_rels]
    else:
        active_sim_entries = sim_entries
        if unclaimed_sim_headers:
            base_args = (
                sim_entries[0][2]
                if sim_entries
                else ["-std=c++17", f"-I{resolved_root / 'src'}"]
            )
            for uhdr in unclaimed_sim_headers:
                p = resolved_root / uhdr
                if p.is_file():
                    synthetic_sim_entries.append(
                        (
                            str(p),
                            uhdr,
                            ["-x", "c++-header", *base_args],
                            (uhdr,),
                        )
                    )

    # Pass 2: scan SIM entries + assigned SIM headers.
    cached_entries: dict[str, Any] = cache_data["entries"]
    pending: list[
        tuple[str, str, list[str], str, str, tuple[str, ...], bool]
    ] = []
    tu_results: list[dict[str, Any]] = []

    for fstr, rel_posix, args in active_sim_entries:
        full_assigned = sim_assigned_by_tu.get(rel_posix, (rel_posix,))
        assigned_sig = hashlib.sha256(
            ("\0".join(full_assigned) + "\0" + lf_usrs_hash).encode("utf-8")
        ).hexdigest()[:16]
        args_hash = hashlib.sha256(
            "\0".join(args).encode("utf-8")
        ).hexdigest()[:16]
        centry = cached_entries.get(rel_posix) if use_cache else None
        if isinstance(centry, dict) and _cache_entry_valid(
            centry, Path(fstr), args_hash, assigned_sig
        ):
            tu_results.append(centry)
        else:
            pending.append(
                (
                    fstr,
                    rel_posix,
                    args,
                    args_hash,
                    assigned_sig,
                    full_assigned,
                    True,
                )
            )

    for fstr, rel_posix, args, assigned_rels in synthetic_sim_entries:
        args_hash = hashlib.sha256(
            "\0".join(args).encode("utf-8")
        ).hexdigest()[:16]
        pending.append(
            (
                fstr,
                rel_posix,
                args,
                args_hash,
                lf_usrs_hash,
                assigned_rels,
                False,
            )
        )

    item_h = resolved_root / "src" / "item.h"
    item_h_str = str(item_h) if item_h.is_file() else ""

    if pending:
        pch_path, pch_sig = _prepare_mega_pch(
            resolved_root,
            compile_commands.parent,
            [
                (fstr, args)
                for fstr, _, args, _, _, _, can_cache in pending
                if can_cache
            ],
        )
        worker_tasks = [
            (
                str(resolved_root),
                fstr,
                rel_posix,
                args,
                str(pch_path)
                if pch_path is not None and pch_sig == _pch_signature(args)
                else "",
                item_h_str,
                assigned_rels,
            )
            for fstr, rel_posix, args, _, _, assigned_rels, _ in pending
        ]
        n_workers = workers or min(2, os.cpu_count() or 2, len(worker_tasks))
        if n_workers <= 1 or len(worker_tasks) == 1:
            _init_sim_worker(lf_defined_usrs, lf_port_headers)
            new_results = [_parse_tu_worker(t) for t in worker_tasks]
        else:
            ctx = mp.get_context("spawn")
            with ctx.Pool(
                processes=n_workers,
                initializer=_init_sim_worker,
                initargs=(lf_defined_usrs, lf_port_headers),
            ) as pool:
                new_results = pool.map(_parse_tu_worker, worker_tasks)
        for (_, rel_posix, _, args_hash, extra_sig, _, can_cache), res in zip(
            pending, new_results
        ):
            if can_cache:
                res["args_hash"] = args_hash
                res["extra_sig"] = extra_sig
                cached_entries[rel_posix] = res
                cache_dirty = True
            tu_results.append(res)

    if use_cache and cache_dirty:
        try:
            cache_path.write_text(
                json.dumps(cache_data),
                encoding="utf-8",
            )
        except OSError:
            pass

    fn_map: dict[tuple[str, int, int, str], FunctionMetric] = {}
    chain_map: dict[tuple[str, int, int], DispatchChain] = {}
    u1_map: dict[tuple[str, int, int, str], dict[str, Any]] = {}
    u4_map: dict[tuple[str, int, int, str], dict[str, Any]] = {}
    u5_map: dict[tuple[str, int, int, str], dict[str, Any]] = {}
    v1_map: dict[tuple[str, int, int, str], dict[str, Any]] = {}
    item_class: ItemClassMetrics | None = None
    total_diags = 0

    for res in tu_results:
        total_diags += int(res.get("diagnostics", 0))
        for fn in res.get("functions", []):
            if req_rel_set is not None and fn["path"] not in req_rel_set:
                continue
            key = (
                fn["path"],
                int(fn["start_line"]),
                int(fn["end_line"]),
                fn["qualified_name"],
            )
            if key not in fn_map:
                fn_map[key] = FunctionMetric(**fn)
        for ch in res.get("dispatch_chains", []):
            if req_rel_set is not None and ch["path"] not in req_rel_set:
                continue
            ckey = (ch["path"], int(ch["start_line"]), int(ch["end_line"]))
            if ckey not in chain_map:
                chain_map[ckey] = DispatchChain(**ch)
        for call in res.get("u1_calls", []):
            if req_rel_set is not None and call["path"] not in req_rel_set:
                continue
            ukey = (
                call["path"],
                int(call["line"]),
                int(call["col"]),
                call.get("usr") or call["callee"],
            )
            if ukey not in u1_map:
                u1_map[ukey] = call
        for call in res.get("u4_calls", []):
            if req_rel_set is not None and call["path"] not in req_rel_set:
                continue
            ukey = (
                call["path"],
                int(call["line"]),
                int(call["col"]),
                call.get("usr") or call["callee"],
            )
            if ukey not in u4_map:
                u4_map[ukey] = call
        for call in res.get("u5_calls", []):
            if req_rel_set is not None and call["path"] not in req_rel_set:
                continue
            ukey = (
                call["path"],
                int(call["line"]),
                int(call["col"]),
                call.get("usr") or call["callee"],
            )
            if ukey not in u5_map:
                u5_map[ukey] = call
        for call in res.get("v1_calls", []):
            if req_rel_set is not None and call["path"] not in req_rel_set:
                continue
            ukey = (
                call["path"],
                int(call["line"]),
                int(call["col"]),
                call.get("usr") or call["callee"],
            )
            if ukey not in v1_map:
                v1_map[ukey] = call
        if item_class is None and isinstance(res.get("item_class"), dict):
            item_class = ItemClassMetrics(**res["item_class"])

    if item_class is None:
        item_class = count_item_methods_heuristic(item_h)

    functions = sorted(
        fn_map.values(),
        key=lambda f: (-f.body_lines, f.path, f.start_line),
    )
    chains = sorted(
        chain_map.values(),
        key=lambda c: (-c.branches, c.path, c.start_line),
    )
    u1_calls = sorted(
        u1_map.values(), key=lambda c: (c["path"], c["line"], c["col"])
    )
    u4_calls = sorted(
        u4_map.values(), key=lambda c: (c["path"], c["line"], c["col"])
    )
    u5_calls = sorted(
        u5_map.values(), key=lambda c: (c["path"], c["line"], c["col"])
    )
    v1_calls = sorted(
        v1_map.values(), key=lambda c: (c["path"], c["line"], c["col"])
    )
    scanned_count = (
        len(req_rel_set)
        if req_rel_set is not None
        else len(active_sim_entries) + len(synthetic_sim_entries)
    )
    return MetricsResult(
        mode="libclang",
        functions=functions,
        dispatch_chains=chains,
        item_class=item_class,
        diagnostics_count=total_diags,
        files_scanned=scanned_count,
        u1_calls=u1_calls,
        u4_calls=u4_calls,
        u5_calls=u5_calls,
        v1_calls=v1_calls,
        lf_registered_sim_headers=sorted(lf_reg_sim_set),
    )


def result_to_dict(res: MetricsResult) -> dict[str, Any]:
    ge_300 = [f for f in res.functions if f.body_lines >= 300]
    ge_150 = [f for f in res.functions if f.body_lines >= 150]
    return {
        "mode": res.mode,
        "files_scanned": res.files_scanned,
        "diagnostics_count": res.diagnostics_count,
        "summary": {
            "total_functions": len(res.functions),
            "functions_ge_300": len(ge_300),
            "functions_ge_150": len(ge_150),
            "max_cyclomatic_complexity": max(
                (f.cyclomatic_complexity for f in res.functions), default=0
            ),
            "item_class_method_count": res.item_class.method_count,
            "item_class_forbidden_method"
            "s": res.item_class.forbidden_method_count,
            "item_type_dispatch_chains_ge_4": len(res.dispatch_chains),
            "u1_calls_count": len(res.u1_calls),
            "u4_calls_count": len(res.u4_calls),
            "u5_calls_count": len(res.u5_calls),
            "v1_calls_count": len(res.v1_calls),
        },
        "item_class": {
            "method_count": res.item_class.method_count,
            "ui_methods": res.item_class.ui_methods,
            "ballistic_methods": res.item_class.ballistic_methods,
            "armor_methods": res.item_class.armor_methods,
            "heuristic": res.item_class.heuristic,
        },
        "top_functions": [asdict(f) for f in res.functions[:20]],
        "dispatch_chains": [asdict(c) for c in res.dispatch_chains[:20]],
        "u1_calls": res.u1_calls[:50],
        "u4_calls": res.u4_calls[:50],
        "u5_calls": res.u5_calls[:50],
        "v1_calls": res.v1_calls[:50],
        "lf_registered_sim_headers": res.lf_registered_sim_headers,
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=REPO_ROOT)
    parser.add_argument("--compile-commands", type=Path, default=None)
    parser.add_argument("--files", nargs="*", type=Path, default=None)
    parser.add_argument("--no-cache", action="store_true")
    parser.add_argument("--workers", type=int, default=None)
    parser.add_argument("--json", action="store_true")
    args = parser.parse_args()

    res = measure_repository(
        args.root.resolve(),
        compile_commands=args.compile_commands.resolve()
        if args.compile_commands
        else None,
        files=[p.resolve() for p in args.files] if args.files else None,
        use_cache=not args.no_cache,
        workers=args.workers,
    )
    if args.json:
        print(json.dumps(result_to_dict(res), indent=2))
    else:
        d = result_to_dict(res)
        s = d["summary"]
        print(
            f"function_metrics mode={d['mode']} files={d['files_scanned']} "
            f"funcs={s['total_functions']} >=300={s['functions_ge_300']} "
            f">=150={s['functions_ge_150']} "
            f"max_cc={s['max_cyclomatic_complexity']} "
            f"item_methods={s['item_class_method_count']} "
            f"item_forbidden={s['item_class_forbidden_methods']} "
            f"dispatch_chains={s['item_type_dispatch_chains_ge_4']}"
        )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
