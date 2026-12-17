#!/usr/bin/env python3
"""Validate layered src/ architecture boundaries, globals, and file sizes."""

from __future__ import annotations

import argparse
from dataclasses import dataclass, field
import json
import os
from pathlib import Path
import re
import sys

try:
    from check_arch_boundaries_scan import (  # noqa: F401
        CPP_TOKEN_RE,  # noqa: F401
        FUNCTION_SUFFIX_RE,
        INCLUDE_RE,
        SMART_PTR_CONST_RE,  # noqa: F401
        STATIC_TOKEN_RE,
        THREAD_ID_MAP_RE,  # noqa: F401
        THREAD_TOKEN_MAP_RE,  # noqa: F401
        find_class_body_includes,
        find_pseudo_const_statics,
        find_thread_id_map_evasions,
        is_pseudo_const_mutable_pointer_static,
        strip_comments_and_strings,
        strip_preproc_directives,
    )
except ImportError:  # pragma: no cover
    from tools.agent.check_arch_boundaries_scan import (  # noqa: F401
        CPP_TOKEN_RE,  # noqa: F401
        FUNCTION_SUFFIX_RE,
        INCLUDE_RE,
        SMART_PTR_CONST_RE,  # noqa: F401
        STATIC_TOKEN_RE,
        THREAD_ID_MAP_RE,  # noqa: F401
        THREAD_TOKEN_MAP_RE,  # noqa: F401
        find_class_body_includes,
        find_pseudo_const_statics,
        find_thread_id_map_evasions,
        is_pseudo_const_mutable_pointer_static,
        strip_comments_and_strings,
        strip_preproc_directives,
    )


REPO_ROOT = Path(__file__).resolve().parents[2]

LAYER_RANKS: dict[str, int] = {
    "core": 0,
    "protocol": 1,
    "sim": 2,
    "domains": 3,
    "activities": 3,
    "scripting": 4,
    "session": 4,
    "legacy_frontends": 5,
}

SOFT_TARGET_LINES = 800
HARD_MAX_LINES = 1000
ROOT_MONOLITH_MAX_LINES = 3000
RENDER3D_MAX_LINES = 5580

RENDER3D_ALLOWED_CALLERS = frozenset(
    {
        "src/legacy_frontends/input/input_context.cpp",
        "src/legacy_frontends/cata_tiles.cpp",
        "src/legacy_frontends/menus/surroundings_menu.cpp",
        "src/legacy_frontends/render3d/render3d.cpp",
        "src/legacy_frontends/sdltiles.cpp",
    }
)

LEGACY_FRONTEND_HEADERS = frozenset(
    {
        "sdltiles.h",
        "cata_tiles.h",
        "cursesdef.h",
        "cursesport.h",
        "cata_imgui.h",
        "imtui/imtui.h",
        "ui_manager.h",
        "uilist.h",
        "popup.h",
        "inventory_ui.h",
        "crafting_gui.h",
        "render3d.h",
    }
)

# Frozen pre-existing legacy UI header inclusions in src/scripting/ (emptied in
# WP3.7a).
SCRIPTING_LEGACY_UI_ALLOWLIST: frozenset[str] = frozenset()

SIM_ALLOWED_LEGACY_HEADERS: frozenset[str] = frozenset()

FORBIDDEN_SYSTEM_HEADERS = (
    "SDL",
    "SDL3/",
    "curses.h",
    "ncurses",
    "imgui/",
    "imtui/",
    "X11/",
    "vulkan/",
    "d3d",
)

FORBIDDEN_SIM_LEGACY_HEADERS = frozenset(
    {
        "game.h",
        "avatar.h",
        "cata_imgui.h",
        "sdltiles.h",
        "cata_tiles.h",
        "cursesdef.h",
        "cursesport.h",
        "output.h",
        "popup.h",
        "uilist.h",
        "ui_manager.h",
        "input.h",
        "render3d.h",
        "mp_gamestate.h",
    }
)

FORBIDDEN_DOMAINS_UI_HEADERS = frozenset(
    {
        "sdltiles.h",
        "cata_tiles.h",
        "render3d.h",
        "cata_imgui.h",
        "cursesdef.h",
        "cursesport.h",
    }
)

FORBIDDEN_SIM_SYMBOL_PATTERNS: tuple[tuple[str, re.Pattern[str]], ...] = (
    ("g->", re.compile(r"(?<![A-Za-z0-9_])g\s*->")),
    ("get_map()", re.compile(r"\bget_map\s*\(")),
    ("get_avatar()", re.compile(r"\bget_avatar\s*\(")),
    ("get_player_character()", re.compile(r"\bget_player_character\s*\(")),
    ("query_yn()", re.compile(r"\bquery_yn\s*\(")),
    ("uilist", re.compile(r"\builist\b")),
    ("popup()", re.compile(r"\bpopup\s*\(")),
    ("get_input_event()", re.compile(r"\bget_input_event\s*\(")),
)

FORBIDDEN_SIM_THREADING_HEADERS = frozenset(
    {
        "thread",
        "mutex",
        "shared_mutex",
        "thread_pool.h",
    }
)

FORBIDDEN_SIM_THREADING_PATTERNS: tuple[tuple[str, re.Pattern[str]], ...] = (
    ("std::thread", re.compile(r"\bstd::thread\b")),
    ("std::jthread", re.compile(r"\bstd::jthread\b")),
    ("std::async", re.compile(r"\bstd::async\b")),
    ("std::mutex", re.compile(r"\bstd::mutex\b")),
    ("std::shared_mutex", re.compile(r"\bstd::shared_mutex\b")),
)

LEGACY_RUNTIME_CALL_RE = re.compile(r"\blegacy_runtime\s*\(")
SIM_PROMPTS_CALL_RE = re.compile(r"\bccb::sim::prompts::")

SOURCE_SUFFIXES = frozenset({".h", ".hpp", ".c", ".cc", ".cpp"})
VENDORED_SRC_DIRS = frozenset(
    {"third-party", "lua", "sol", "chkjson", "obj-lua"}
)
SLICE_FILENAME_RE = re.compile(
    r"(?:(?:_split_|_hdr_)[^/]*|_part\d+|_\d\d|_[ab])\.(?:h|hpp|c|cc|cpp)$"
)
NON_FRONTEND_LAYERS = frozenset(
    {
        "core",
        "protocol",
        "sim",
        "domains",
        "activities",
        "scripting",
        "session",
    }
)
THREAD_LOCAL_RE = re.compile(r"\bthread_local\b")
CONST_QUAL_RE = re.compile(r"\b(?:const|constexpr)\b")
AUDITED_THREAD_LOCAL_FILES: dict[str, int] = {
    "src/domains/items/item_gun_tool_ammo.cpp": 1,
    "src/domains/systems/debug_messages.cpp": 1,
    "src/domains/systems/rng.cpp": 3,
    "src/domains/worldgen/north_america.cpp": 1,
    "src/scripting/lua_platform/loader/flex_writer.cpp": 1,
    "src/scripting/lua_platform/loader/static_fb_cache.cpp": 1,
    "src/scripting/lua_platform/rt_services/mapgen_register.cpp": 1,
    "src/session/thread_pool.cpp": 1,
}
# src/domains/missions/mission_util.cpp, vehicle_palette.cpp, and
# static_fb_cache.cpp were cleared to 0 and retired.
AUDITED_PROCESS_STATIC_ALLOWLIST: dict[str, int] = {
    "src/domains/game/init.cpp": 1,
    "src/domains/systems/debug_capture.cpp": 1,
    "src/domains/systems/debug_messages.cpp": 1,
    "src/domains/systems/hsv_color.cpp": 1,
    # Mod migration maps and native object identities require process lifetime.
    "src/domains/systems/mod_manager.cpp": 2,
    "src/sim/scripting/domain_script_types.h": 1,
    "src/scripting/lua_platform/handle/handle_identity.cpp": 1,
    "src/scripting/lua_platform/rt_hooks/hook_dispatch.cpp": 1,
    "src/session/thread_pool_game.cpp": 2,
    "src/sim/prompts/prompt_port_registry.cpp": 1,
}
RETIRED_ZERO_STATIC_FILES: frozenset[str] = frozenset(
    {
        "src/domains/missions/mission_util.cpp",
        "src/domains/vehicles/vehicle_palette.cpp",
        "src/scripting/lua_platform/loader/mod_lifecycle.cpp",
        "src/scripting/lua_platform/loader/static_fb_cache.cpp",
    }
)


@dataclass
class BoundaryReport:
    errors: list[str] = field(default_factory=list)
    warnings: list[str] = field(default_factory=list)


def ensure_no_obj_lua(path: Path) -> None:
    if "obj-lua" in path.parts:
        raise ValueError(
            f"obj-lua is forbidden in architecture boundary checks: {path}"
        )


def find_mechanical_slice_files(root: Path) -> list[str]:
    """Return all non-vendored src/ and tests/ files matching
    SLICE_FILENAME_RE without descending into vendored or obj-lua dirs."""
    ensure_no_obj_lua(root)
    matches: list[str] = []
    src_dir = root / "src"
    if src_dir.is_dir():
        for cur, dirnames, filenames in os.walk(src_dir):
            cur_path = Path(cur)
            if cur_path == src_dir:
                dirnames[:] = sorted(
                    d for d in dirnames if d not in VENDORED_SRC_DIRS
                )
            else:
                dirnames[:] = sorted(d for d in dirnames if d != "obj-lua")
            for fname in sorted(filenames):
                rel_posix = (cur_path / fname).relative_to(root).as_posix()
                if SLICE_FILENAME_RE.search(rel_posix):
                    matches.append(rel_posix)
    tests_dir = root / "tests"
    if tests_dir.is_dir():
        for cur, dirnames, filenames in os.walk(tests_dir):
            cur_path = Path(cur)
            dirnames[:] = sorted(d for d in dirnames if d != "obj-lua")
            for fname in sorted(filenames):
                rel_posix = (cur_path / fname).relative_to(root).as_posix()
                if SLICE_FILENAME_RE.search(rel_posix):
                    matches.append(rel_posix)
    return matches


def check_mutable_statics_caps(
    rel: str,
    text: str,
    errors: list[str],
    *,
    enforce_unlisted_statics: bool = True,
    check_pseudo_const: bool = True,
) -> None:
    """Enforce per-file mutable static and thread_local symbol caps in
    non-frontend layers."""
    stripped = strip_preproc_directives(strip_comments_and_strings(text))
    code_lines = stripped.splitlines()
    tl_lines = [
        lineno
        for lineno, line in enumerate(code_lines, start=1)
        if THREAD_LOCAL_RE.search(line)
    ]
    tl_cap = AUDITED_THREAD_LOCAL_FILES.get(rel, 0)
    if len(tl_lines) > tl_cap:
        if tl_cap == 0:
            for lineno in tl_lines:
                errors.append(
                    f"{rel}:{lineno}: forbidden thread_local in '{rel}'"
                )
        else:
            errors.append(
                f"{rel}:{tl_lines[-1]}: thread_local count {len(tl_lines)} "
                f"exceeds audited cap {tl_cap} in '{rel}'"
            )

    mutable_static_lines: list[int] = []
    for match in STATIC_TOKEN_RE.finditer(stripped):
        stmt_start = (
            max(
                stripped.rfind(";", 0, match.start()),
                stripped.rfind("{", 0, match.start()),
                stripped.rfind("}", 0, match.start()),
            ) +
            1
        )
        end_candidates = [
            pos
            for pos in (
                stripped.find(";", match.end()),
                stripped.find("{", match.end()),
            )
            if pos != -1
        ]
        stmt_end = min(end_candidates) if end_candidates else len(stripped)
        stmt = " ".join(stripped[stmt_start:stmt_end].split())
        lineno = stripped.count("\n", 0, match.start()) + 1
        if is_pseudo_const_mutable_pointer_static(stmt):
            if check_pseudo_const:
                errors.append(
                    f"{rel}:{lineno}: pseudo-const mutable static pointer/"
                    f"wrapper forbidden in '{rel}'"
                )
            continue
        if CONST_QUAL_RE.search(stmt):
            continue
        eq_pos = stmt.find("=")
        paren_pos = stmt.find("(")
        if paren_pos != -1 and (eq_pos == -1 or paren_pos < eq_pos):
            close_pos = stmt.rfind(")")
            if close_pos > paren_pos and FUNCTION_SUFFIX_RE.search(
                stmt[close_pos:]
            ):
                if not re.search(
                    r'\(\s*(?:"|[\d\'-])', stmt[paren_pos: close_pos + 1]
                ):
                    continue
        if lineno <= len(code_lines):
            mutable_static_lines.append(lineno)

    if rel in AUDITED_PROCESS_STATIC_ALLOWLIST:
        ps_cap = AUDITED_PROCESS_STATIC_ALLOWLIST[rel]
        if len(mutable_static_lines) > ps_cap:
            errors.append(
                f"{rel}:{mutable_static_lines[-1]}: mutable static count "
                f"{len(mutable_static_lines)} "
                f"exceeds audited cap {ps_cap} in '{rel}'"
            )
    elif enforce_unlisted_statics or rel in RETIRED_ZERO_STATIC_FILES:
        for lineno in mutable_static_lines:
            errors.append(
                f"{rel}:{lineno}: mutable static declaration forbidden in "
                f"'{rel}'"
            )


def _is_forbidden_system_header(inc_path: str) -> bool:
    for prefix in FORBIDDEN_SYSTEM_HEADERS:
        if prefix.endswith("/") or prefix.endswith(".h"):
            if inc_path.startswith(prefix) or inc_path == prefix:
                return True
        elif inc_path.startswith(prefix):
            return True
    return False


def _is_forbidden_threading_header(inc_path: str) -> bool:
    return (
        inc_path in FORBIDDEN_SIM_THREADING_HEADERS or
        Path(inc_path).name in FORBIDDEN_SIM_THREADING_HEADERS
    )


def _load_list_file(path: Path) -> list[str]:
    if not path.is_file():
        return []
    entries: list[str] = []
    for raw in path.read_text(encoding="utf-8", errors="replace").splitlines():
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        entries.append(line)
    return entries


def _is_legacy_frontend_header(inc_path: str) -> bool:
    return (
        inc_path in LEGACY_FRONTEND_HEADERS or
        Path(inc_path).name in LEGACY_FRONTEND_HEADERS or
        inc_path.endswith("/imtui/imtui.h")
    )


def _check_modular_file(
    rel_posix: str,
    layer: str,
    text: str,
    report: BoundaryReport,
    strict_target: bool,
    is_promoted_l1: bool = False,
) -> None:
    lines = text.splitlines()
    line_count = len(lines)
    current_rank = LAYER_RANKS[layer]

    if layer != "legacy_frontends":
        if line_count > HARD_MAX_LINES:
            report.warnings.append(
                f"{rel_posix}: {line_count} lines exceeds soft cap "
                f"{HARD_MAX_LINES}"
            )
        elif line_count > SOFT_TARGET_LINES:
            report.warnings.append(
                f"{rel_posix}: {line_count} lines exceeds soft target "
                f"{SOFT_TARGET_LINES}"
            )

    strict_l1 = current_rank <= LAYER_RANKS["sim"] or is_promoted_l1

    for lineno, raw_line in enumerate(lines, start=1):
        match = INCLUDE_RE.match(raw_line)
        if not match:
            continue
        quote = match.group("quote")
        inc = match.group("path")
        inc_name = Path(inc).name

        if strict_l1 and _is_forbidden_threading_header(inc):
            report.errors.append(
                f"{rel_posix}:{lineno}: forbidden threading header '{inc}' in "
                f"L0/L1 '{layer}'"
            )
            continue

        if (strict_l1 or layer == "domains") and _is_forbidden_system_header(
            inc
        ):
            report.errors.append(
                f"{rel_posix}:{lineno}: forbidden UI/render system header "
                f"<{inc}> in layer '{layer}'"
            )
            continue

        if (
            layer in ("core", "protocol", "sim", "session") or is_promoted_l1
        ) and _is_legacy_frontend_header(inc):
            report.errors.append(
                f"{rel_posix}:{lineno}: layer '{layer}' must not include "
                f"legacy frontend header \"{inc}\""
            )
            continue

        if is_promoted_l1 and (
            inc_name.startswith("mp_") or
            inc_name.startswith("lua_platform") or
            inc_name in
            ("game.h", "avatar.h", "output.h", "input.h", "output_ui.h")
        ):
            report.errors.append(
                f"{rel_posix}:{lineno}: promoted L1 '{layer}' must not "
                f"include upward/legacy header \"{inc}\""
            )
            continue

        if layer == "scripting" and _is_legacy_frontend_header(inc):
            if rel_posix not in SCRIPTING_LEGACY_UI_ALLOWLIST:
                report.errors.append(
                    f"{rel_posix}:{lineno}: layer 'scripting' must not add "
                    f"legacy frontend header \"{inc}\" "
                    f"(not in frozen SCRIPTING_LEGACY_UI_ALLOWLIST)"
                )
            continue

        if layer == "domains" and (
            inc in FORBIDDEN_DOMAINS_UI_HEADERS or
            inc_name in FORBIDDEN_DOMAINS_UI_HEADERS
        ):
            report.errors.append(
                f"{rel_posix}:{lineno}: layer 'domains' must not include UI/"
                f"render header \"{inc}\""
            )
            continue

        if quote == "<":
            continue

        top_seg = inc.split("/", 1)[0]
        if is_promoted_l1 and top_seg in (
            "scripting",
            "session",
            "legacy_frontends",
        ):
            report.errors.append(
                f"{rel_posix}:{lineno}: promoted L1 upward layer include "
                f"'{inc}'"
            )
            continue
        if top_seg in LAYER_RANKS:
            target_rank = LAYER_RANKS[top_seg]
            if target_rank > current_rank:
                report.errors.append(
                    f"{rel_posix}:{lineno}: upward layer include '{inc}' "
                    f"({layer} rank {current_rank} -> {top_seg} rank "
                    f"{target_rank})"
                )
            continue

        if layer in ("core", "protocol"):
            report.errors.append(
                f"{rel_posix}:{lineno}: layer '{layer}' must not include "
                f"legacy header \"{inc}\""
            )
        elif layer == "sim":
            if (
                inc in FORBIDDEN_SIM_LEGACY_HEADERS or
                inc not in SIM_ALLOWED_LEGACY_HEADERS
            ):
                report.errors.append(
                    f"{rel_posix}:{lineno}: layer 'sim' must not include "
                    f"legacy header \"{inc}\""
                )

    if strict_l1:
        stripped = strip_comments_and_strings(text)
        for lineno, code_line in enumerate(stripped.splitlines(), start=1):
            for label, pat in FORBIDDEN_SIM_SYMBOL_PATTERNS:
                if pat.search(code_line):
                    report.errors.append(
                        f"{rel_posix}:{lineno}: forbidden global/UI symbol "
                        f"'{label}' in layer '{layer}'"
                    )
            for label, pat in FORBIDDEN_SIM_THREADING_PATTERNS:
                if pat.search(code_line):
                    report.errors.append(
                        f"{rel_posix}:{lineno}: forbidden threading symbol "
                        f"'{label}' in L0/L1 '{layer}'"
                    )


def _iter_src_files(base: Path) -> list[Path]:
    if not base.is_dir():
        return []
    files: list[Path] = []
    for path in sorted(base.rglob("*")):
        ensure_no_obj_lua(path)
        if path.is_file() and path.suffix in SOURCE_SUFFIXES:
            files.append(path)
    return files


def check_repository(
    root: Path, strict_target: bool = False
) -> BoundaryReport:
    ensure_no_obj_lua(root)
    report = BoundaryReport()
    src_dir = root / "src"
    if not src_dir.is_dir():
        report.errors.append(f"Missing src/ directory under {root}")
        return report

    l1_promoted = set(
        _load_list_file(root / "ai/refactor/l1-promoted-domains.txt")
    )
    legacy_runtime_allowlist_path = (
        root / "ai/refactor/legacy-runtime-allowlist.txt"
    )
    has_legacy_runtime_allowlist = legacy_runtime_allowlist_path.is_file()
    legacy_runtime_allowlist = set(
        _load_list_file(legacy_runtime_allowlist_path)
    )

    l1_sim_prompts_calls = 0
    for layer in LAYER_RANKS:
        layer_dir = src_dir / layer
        for path in _iter_src_files(layer_dir):
            rel_path = path.relative_to(root)
            rel = rel_path.as_posix()
            parts = path.relative_to(src_dir).parts
            promoted_l1 = (
                layer == "activities" and "activities" in l1_promoted
            ) or (
                layer == "domains" and
                len(parts) >= 2 and
                parts[1] in l1_promoted
            )
            text = path.read_text(encoding="utf-8", errors="replace")
            if layer in ("sim", "domains", "activities"):
                l1_sim_prompts_calls += len(
                    SIM_PROMPTS_CALL_RE.findall(
                        strip_comments_and_strings(text)
                    )
                )
            _check_modular_file(
                rel,
                layer,
                text,
                report,
                strict_target,
                is_promoted_l1=promoted_l1,
            )

    for render3d_cpp in (
        src_dir / "render3d.cpp",
        src_dir / "legacy_frontends" / "render3d" / "render3d.cpp",
    ):
        if render3d_cpp.is_file():
            count = len(
                render3d_cpp.read_text(
                    encoding="utf-8", errors="replace"
                ).splitlines()
            )
            if count > RENDER3D_MAX_LINES:
                rel_r3d = render3d_cpp.relative_to(root).as_posix()
                report.errors.append(
                    f"{rel_r3d}: {count} lines exceeds freeze limit "
                    f"{RENDER3D_MAX_LINES}"
                )

    for path in sorted(src_dir.glob("*.cpp")):
        ensure_no_obj_lua(path)
        if not path.is_file() or path.name == "render3d.cpp":
            continue
        count = len(
            path.read_text(encoding="utf-8", errors="replace").splitlines()
        )
        if count > ROOT_MONOLITH_MAX_LINES:
            report.errors.append(
                f"src/{path.name}: {count} lines exceeds root monolith limit "
                f"{ROOT_MONOLITH_MAX_LINES}; "
                f"split into modular src/ layers or quarantine legacy UI"
            )

    skip_dirs = {"third-party", "lua", "sol", "chkjson", "obj-lua"}
    for path in sorted(src_dir.rglob("*")):
        ensure_no_obj_lua(path)
        if not path.is_file() or path.suffix not in SOURCE_SUFFIXES:
            continue
        rel_parts = path.relative_to(src_dir).parts
        if rel_parts and rel_parts[0] in skip_dirs:
            continue
        rel_posix = path.relative_to(root).as_posix()
        text = path.read_text(encoding="utf-8", errors="replace")
        report.errors.extend(find_class_body_includes(rel_posix, text))
        report.errors.extend(find_pseudo_const_statics(rel_posix, text))
        report.errors.extend(find_thread_id_map_evasions(rel_posix, text))
        if rel_parts and rel_parts[0] in NON_FRONTEND_LAYERS:
            check_mutable_statics_caps(
                rel_posix,
                text,
                report.errors,
                enforce_unlisted_statics=False,
                check_pseudo_const=False,
            )
        stripped_all = (
            strip_comments_and_strings(text)
            if has_legacy_runtime_allowlist
            else ""
        )
        for lineno, raw_line in enumerate(text.splitlines(), start=1):
            m = INCLUDE_RE.match(raw_line)
            if (
                m and
                m.group("path") in
                ("render3d.h", "legacy_frontends/render3d/render3d.h") and
                rel_posix not in RENDER3D_ALLOWED_CALLERS
            ):
                report.errors.append(
                    f'{rel_posix}:{lineno}: frozen header "render3d.h" '
                    'included by non-legacy caller'
                )
        if (
            has_legacy_runtime_allowlist and
            rel_posix not in legacy_runtime_allowlist
        ):
            for lineno, code_line in enumerate(
                stripped_all.splitlines(), start=1
            ):
                if LEGACY_RUNTIME_CALL_RE.search(code_line):
                    report.errors.append(
                        f"{rel_posix}:{lineno}: legacy_runtime() call outside "
                        "legacy-runtime-allowlist.txt"
                    )

    ratchet_path = root / "ai/refactor/ratchet.json"
    if ratchet_path.is_file():
        try:
            ratchet_data = json.loads(ratchet_path.read_text(encoding="utf-8"))
        except (OSError, json.JSONDecodeError) as exc:
            report.errors.append(
                f"ai/refactor/ratchet.json: failed to parse ratchet: {exc}"
            )
        else:
            max_prompts = ratchet_data.get("l1_sim_prompts_calls_max")
            if (
                isinstance(max_prompts, int) and
                l1_sim_prompts_calls > max_prompts
            ):
                report.errors.append(
                    "L1 ccb::sim::prompts:: reference count "
                    f"{l1_sim_prompts_calls} exceeds monotonic ratchet max "
                    f"{max_prompts}"
                )

    for rel_slice in find_mechanical_slice_files(root):
        report.errors.append(
            f"{rel_slice}: mechanical slice-style filename "
            "(_split_/_hdr_/_partN/_NN/_a|_b) is forbidden"
        )

    return report


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Validate CCB layered architecture boundaries."
    )
    parser.add_argument("--root", type=Path, default=REPO_ROOT)
    parser.add_argument(
        "--check",
        action="store_true",
        help="Run non-mutating check (default).",
    )
    parser.add_argument(
        "--strict-target",
        action="store_true",
        help="Kept for CLI compatibility (line limits are warnings; "
        "structural rules always error).",
    )
    args = parser.parse_args()

    report = check_repository(
        args.root.resolve(), strict_target=args.strict_target
    )
    for warn in report.warnings:
        print(f"WARNING: {warn}", file=sys.stderr)
    for err in report.errors:
        print(f"ERROR: {err}", file=sys.stderr)
    if report.errors:
        print(
            f"Architecture boundary check FAILED ({len(report.errors)} "
            "errors)",
            file=sys.stderr,
        )
        return 1
    print(
        "Architecture boundary check passed (0 errors, "
        f"{len(report.warnings)} warnings)"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
