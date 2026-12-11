#!/usr/bin/env python3
"""Ratcheting UI blocking audit gate for CCB core gameplay and modal hooks."""

from __future__ import annotations

import argparse
from dataclasses import dataclass, field
import json
from pathlib import Path
import re
import sys

try:
    from check_arch_boundaries import (
        ensure_no_obj_lua,
        strip_comments_and_strings,
    )
except ImportError:  # pragma: no cover
    from tools.agent.check_arch_boundaries import (
        ensure_no_obj_lua,
        strip_comments_and_strings,
    )


REPO_ROOT = Path(__file__).resolve().parents[2]
DEFAULT_BUDGET_REL = Path("ai/ui-blocking-budget.json")

GLOBAL_ENTRY_POINTS: tuple[str, ...] = (
    "src/legacy_frontends/output_modals.cpp",
    "src/legacy_frontends/menus/popup.cpp",
    "src/legacy_frontends/menus/uilist.cpp",
    "src/legacy_frontends/menus/string_input_popup.cpp",
    "src/legacy_frontends/menus/input_popup.cpp",
)

ROOT_CORE_FILES: tuple[str, ...] = (
    "src/do_turn.cpp",
    "src/melee.cpp",
    "src/ranged.cpp",
    "src/crafting.cpp",
    "src/npctalk.cpp",
    "src/npctalk_funcs.cpp",
    "src/player_activity.cpp",
    "src/iuse.cpp",
    "src/iuse_actor.cpp",
    "src/character.cpp",
    "src/avatar.cpp",
    "src/pickup.cpp",
    "src/map.cpp",
    "src/vehicle.cpp",
    "src/game.cpp",
    "src/handle_action.cpp",
    "src/item_contents.cpp",
    "src/iexamine.cpp",
    "src/faction_camp.cpp",
    "src/basecamp.cpp",
    "src/mission_companion.cpp",
    "src/construction.cpp",
    "src/clzones.cpp",
    "src/magic.cpp",
    "src/bionics.cpp",
    "src/monexamine.cpp",
    "src/avatar_action.cpp",
    "src/auto_pickup.cpp",
    "src/computer_session.cpp",
    "src/mp_gamestate.cpp",
    "src/mp_inventory_activity.cpp",
    "src/session/multiplayer/mp_inventory_activity.cpp",
    "src/scripting/lua_platform/lua_platform_interaction.cpp",
    "src/scripting/lua_platform/lua_platform_runtime_dialogue.cpp",
)

INCLUDE_LINE_RE = re.compile(r"^\s*#\s*include\b")

GLOBAL_HOOK_RE = re.compile(
    r"\bccb::core::(?:"
    r"has_active_ui_prompt_hook"
    r"|try_headless_[A-Za-z0-9_]+"
    r"|dispatch_ui_prompt"
    r")\b"
)

# Combined alternation so constructor declarations like
# `number_input_popup<int> popup(...)` or `string_input_popup_imgui popup(...)`
# count once rather than also matching `popup(`.
LEGACY_CALL_RE = re.compile(
    r"\b(?:string_input_popup_imgui|string_input_popup|number_input_popup)"
    r"(?:\s*<[^>\n]+>)?\s+popup\s*\("
    r"|\bquery_yn\s*\("
    r"|\bquery_ynq\s*\("
    r"|\bquery_int\s*\("
    r"|\builist\b"
    r"|\bpopup\s*\("
    r"|\bquery_popup\b"
    r"|\bstring_input_popup_imgui\b"
    r"|\bstring_input_popup\b"
    r"|\bnumber_input_popup\b"
    r"|\bget_input_event\s*\("
)

HEADLESS_GUARD_RE = re.compile(
    r"\btry_headless_[A-Za-z0-9_]+\s*\("
    r"|\bhas_active_ui_prompt_hook\s*\("
    r"|\bdispatch_ui_prompt\s*\("
)


@dataclass
class FileScanResult:
    path: str
    legacy_calls: int
    headless_guards: int


@dataclass
class GlobalHookStatus:
    path: str
    exists: bool
    has_hook: bool


@dataclass
class AuditReport:
    root: Path
    global_hooks: list[GlobalHookStatus] = field(default_factory=list)
    files: list[FileScanResult] = field(default_factory=list)
    budget_files: dict[str, dict[str, int]] = field(default_factory=dict)
    require_global_hooks: bool = True
    zero_tolerance: bool = False
    errors: list[str] = field(default_factory=list)

    @property
    def total_legacy_calls(self) -> int:
        return sum(item.legacy_calls for item in self.files)

    @property
    def total_headless_guards(self) -> int:
        return sum(item.headless_guards for item in self.files)

    @property
    def global_hooks_present(self) -> int:
        return sum(1 for item in self.global_hooks if item.has_hook)

    @property
    def passed(self) -> bool:
        return not self.errors


def _iter_non_include_code_lines(text: str) -> list[str]:
    stripped = strip_comments_and_strings(text)
    raw_lines = text.splitlines()
    code_lines = stripped.splitlines()
    kept: list[str] = []
    for raw_line, code_line in zip(raw_lines, code_lines):
        if INCLUDE_LINE_RE.match(raw_line):
            continue
        if "ui_prompt_hook.h" in raw_line:
            continue
        kept.append(code_line)
    return kept


def scan_global_hook(root: Path, rel_posix: str) -> GlobalHookStatus:
    path = root / rel_posix
    ensure_no_obj_lua(path)
    if not path.is_file():
        return GlobalHookStatus(path=rel_posix, exists=False, has_hook=False)
    text = path.read_text(encoding="utf-8", errors="replace")
    code = "\n".join(_iter_non_include_code_lines(text))
    return GlobalHookStatus(
        path=rel_posix,
        exists=True,
        has_hook=bool(GLOBAL_HOOK_RE.search(code)),
    )


def scan_core_file(root: Path, rel_posix: str) -> FileScanResult:
    path = root / rel_posix
    ensure_no_obj_lua(path)
    text = path.read_text(encoding="utf-8", errors="replace")
    legacy_calls = 0
    headless_guards = 0
    for code_line in _iter_non_include_code_lines(text):
        legacy_calls += len(LEGACY_CALL_RE.findall(code_line))
        headless_guards += len(HEADLESS_GUARD_RE.findall(code_line))
    return FileScanResult(
        path=rel_posix,
        legacy_calls=legacy_calls,
        headless_guards=headless_guards,
    )


def list_core_files(root: Path) -> list[str]:
    ensure_no_obj_lua(root)
    rel_paths: list[str] = [
        rel for rel in ROOT_CORE_FILES if (root / rel).is_file()
    ]
    domains_dir = root / "src" / "domains"
    if domains_dir.is_dir():
        for path in sorted(domains_dir.rglob("*.cpp")):
            ensure_no_obj_lua(path)
            if path.is_file():
                rel_paths.append(path.relative_to(root).as_posix())
    activities_dir = root / "src" / "activities"
    if activities_dir.is_dir():
        for path in sorted(activities_dir.glob("*.cpp")):
            ensure_no_obj_lua(path)
            if path.is_file():
                rel_paths.append(path.relative_to(root).as_posix())
    return rel_paths


def scan_repository(root: Path) -> AuditReport:
    ensure_no_obj_lua(root)
    report = AuditReport(root=root)
    for rel in GLOBAL_ENTRY_POINTS:
        report.global_hooks.append(scan_global_hook(root, rel))
    for rel in list_core_files(root):
        report.files.append(scan_core_file(root, rel))
    return report


def build_budget_payload(
    report: AuditReport, zero_tolerance: bool = False
) -> dict[str, object]:
    files_map = {
        item.path: {
            "max_legacy_calls": item.legacy_calls,
            "min_headless_guards": item.headless_guards,
        }
        for item in sorted(report.files, key=lambda entry: entry.path)
    }
    return {
        "schema_version": 1,
        "require_global_hooks": True,
        "zero_tolerance": zero_tolerance,
        "global_entry_points": list(GLOBAL_ENTRY_POINTS),
        "totals": {
            "legacy_calls": report.total_legacy_calls,
            "headless_guards": report.total_headless_guards,
        },
        "files": files_map,
    }


def write_budget(
    root: Path,
    budget_path: Path | None = None,
    zero_tolerance: bool = False,
) -> Path:
    resolved_root = root.resolve()
    ensure_no_obj_lua(resolved_root)
    target = (
        budget_path
        if budget_path is not None
        else resolved_root / DEFAULT_BUDGET_REL
    )
    ensure_no_obj_lua(target)
    report = scan_repository(resolved_root)
    payload = build_budget_payload(report, zero_tolerance=zero_tolerance)
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_text(
        json.dumps(payload, indent=2) + "\n",
        encoding="utf-8",
    )
    return target


def check_repository(
    root: Path, budget_path: Path | None = None
) -> AuditReport:
    resolved_root = root.resolve()
    ensure_no_obj_lua(resolved_root)
    report = scan_repository(resolved_root)

    target = (
        budget_path
        if budget_path is not None
        else resolved_root / DEFAULT_BUDGET_REL
    )
    ensure_no_obj_lua(target)
    if not target.is_file():
        report.errors.append(f"Missing budget file: {target}")
        return report

    budget = json.loads(target.read_text(encoding="utf-8"))
    require_hooks = bool(budget.get("require_global_hooks", True))
    zero_tolerance = bool(budget.get("zero_tolerance", False))
    report.require_global_hooks = require_hooks
    report.zero_tolerance = zero_tolerance

    if require_hooks:
        for hook in report.global_hooks:
            if not hook.exists:
                report.errors.append(
                    f"{hook.path}: missing global modal entry point file"
                )
            elif not hook.has_hook:
                report.errors.append(
                    f"{hook.path}: missing ccb::core:: UI prompt hook"
                )

    raw_files = budget.get("files", {})
    if not isinstance(raw_files, dict):
        report.errors.append("Invalid budget JSON: 'files' must be an object")
        return report

    report.budget_files = raw_files
    scanned_by_path = {item.path: item for item in report.files}

    for item in report.files:
        entry = raw_files.get(item.path)
        if entry is None:
            if zero_tolerance:
                if item.legacy_calls > 0 or item.headless_guards > 0:
                    report.errors.append(
                        f"{item.path}: unbudgeted file violates "
                        "zero_tolerance "
                        f"(legacy_calls={item.legacy_calls}, "
                        f"headless_guards={item.headless_guards})"
                    )
            elif item.path.startswith(("src/domains/", "src/activities/")):
                if item.legacy_calls > item.headless_guards:
                    report.errors.append(
                        f"{item.path}: unbudgeted file has "
                        f"{item.legacy_calls} legacy_calls > "
                        f"{item.headless_guards} headless_guards"
                    )
            elif item.legacy_calls > 0:
                report.errors.append(
                    f"{item.path}: unbudgeted file has "
                    f"{item.legacy_calls} legacy_calls (budget 0)"
                )
            continue
        max_legacy = int(entry.get("max_legacy_calls", 0))
        min_guards = int(entry.get("min_headless_guards", 0))
        if item.legacy_calls > max_legacy:
            report.errors.append(
                f"{item.path}: legacy_calls {item.legacy_calls} "
                f"exceeds budget {max_legacy}"
            )
        if item.headless_guards < min_guards:
            report.errors.append(
                f"{item.path}: headless_guards {item.headless_guards} "
                f"below minimum {min_guards}"
            )
        if zero_tolerance:
            if max_legacy > 0 or min_guards > 0:
                report.errors.append(
                    f"{item.path}: zero_tolerance budget must be 0/0 "
                    f"(got {max_legacy}/{min_guards})"
                )
            if item.legacy_calls > 0 and item.legacy_calls <= max_legacy:
                report.errors.append(
                    f"{item.path}: legacy_calls {item.legacy_calls} "
                    f"violates zero_tolerance limit 0"
                )
            if item.headless_guards > 0:
                report.errors.append(
                    f"{item.path}: headless_guards {item.headless_guards} "
                    f"not permitted in zero_tolerance mode"
                )

    for rel in sorted(raw_files):
        if rel not in scanned_by_path:
            report.errors.append(
                f"{rel}: budgeted file missing from repository"
            )

    return report


def _file_audit_status(
    item: FileScanResult,
    budget_files: dict[str, dict[str, int]],
    zero_tolerance: bool = False,
) -> tuple[str, str]:
    entry = budget_files.get(item.path)
    if entry is None:
        budget_str = "- / -"
        if zero_tolerance:
            if item.legacy_calls > 0 or item.headless_guards > 0:
                return budget_str, "FAIL (unbudgeted)"
            return budget_str, "OK (unbudgeted)"
        if item.path.startswith(("src/domains/", "src/activities/")):
            if item.legacy_calls > item.headless_guards:
                return budget_str, "FAIL (unbudgeted)"
            return budget_str, "OK (unbudgeted)"
        if item.legacy_calls > 0:
            return budget_str, "FAIL (unbudgeted)"
        return budget_str, "OK (unbudgeted)"
    max_legacy = int(entry.get("max_legacy_calls", 0))
    min_guards = int(entry.get("min_headless_guards", 0))
    budget_str = f"{max_legacy} / {min_guards}"
    failures: list[str] = []
    if item.legacy_calls > max_legacy:
        failures.append("legacy")
    if item.headless_guards < min_guards:
        failures.append("guards")
    if zero_tolerance and (
        max_legacy > 0 or
        min_guards > 0 or
        item.legacy_calls > 0 or
        item.headless_guards > 0
    ):
        if "legacy" not in failures and "guards" not in failures:
            failures.append("zero_tolerance")
    if failures:
        return budget_str, f"FAIL ({','.join(failures)})"
    return budget_str, "OK"


def format_summary_table(report: AuditReport) -> str:
    col_file = "File"
    col_legacy = "Legacy Calls"
    col_guards = "Headless Guards"
    col_budget = "Budget (Max Legacy / Min Guards)"
    col_status = "Status"

    scanned_paths = {item.path for item in report.files}
    missing_budgeted = [
        rel for rel in sorted(report.budget_files) if rel not in scanned_paths
    ]
    all_paths = [item.path for item in report.files] + missing_budgeted
    file_width = max(
        len(col_file),
        42,
        max((len(path) for path in all_paths), default=0),
    )

    rows: list[tuple[str, str, str, str, str]] = []
    for item in report.files:
        budget_str, status = _file_audit_status(
            item, report.budget_files, zero_tolerance=report.zero_tolerance
        )
        rows.append(
            (
                item.path,
                str(item.legacy_calls),
                str(item.headless_guards),
                budget_str,
                status,
            )
        )
    for rel in missing_budgeted:
        entry = report.budget_files[rel]
        max_legacy = int(entry.get("max_legacy_calls", 0))
        min_guards = int(entry.get("min_headless_guards", 0))
        rows.append((rel, "-", "-", f"{max_legacy} / {min_guards}", "MISSING"))

    status_width = max(
        len(col_status),
        max((len(row[4]) for row in rows), default=0),
    )
    header = (
        f"{col_file:<{file_width}} | "
        f"{col_legacy:>{len(col_legacy)}} | "
        f"{col_guards:>{len(col_guards)}} | "
        f"{col_budget:<{len(col_budget)}} | "
        f"{col_status:<{status_width}}"
    )
    separator = (
        f"{'-' * file_width}-+-"
        f"{'-' * len(col_legacy)}-+-"
        f"{'-' * len(col_guards)}-+-"
        f"{'-' * len(col_budget)}-+-{'-' * status_width}"
    )

    lines: list[str] = [header, separator]
    for path, legacy, guards, budget_str, status in rows:
        lines.append(
            f"{path:<{file_width}} | "
            f"{legacy:>{len(col_legacy)}} | "
            f"{guards:>{len(col_guards)}} | "
            f"{budget_str:<{len(col_budget)}} | "
            f"{status:<{status_width}}"
        )

    lines.append(separator)
    lines.append(
        f"Totals: files={len(report.files)}, "
        f"legacy_calls={report.total_legacy_calls}, "
        f"headless_guards={report.total_headless_guards}"
    )
    lines.append(
        f"Global Modal Hooks: {report.global_hooks_present}/"
        f"{len(GLOBAL_ENTRY_POINTS)}"
    )
    for hook in report.global_hooks:
        if not hook.exists:
            hook_status = "MISSING_FILE"
        elif hook.has_hook:
            hook_status = "OK"
        else:
            hook_status = "MISSING_HOOK"
        lines.append(f"  [{hook_status:12s}] {hook.path}")
    return "\n".join(lines)


def report_to_json(report: AuditReport) -> str:
    payload = {
        "ok": report.passed,
        "require_global_hooks": report.require_global_hooks,
        "zero_tolerance": report.zero_tolerance,
        "global_hooks": {
            "present": report.global_hooks_present,
            "total": len(GLOBAL_ENTRY_POINTS),
            "entries": [
                {
                    "path": hook.path,
                    "exists": hook.exists,
                    "has_hook": hook.has_hook,
                }
                for hook in report.global_hooks
            ],
        },
        "totals": {
            "total_legacy_calls": report.total_legacy_calls,
            "total_headless_guards": report.total_headless_guards,
        },
        "files": [
            {
                "path": item.path,
                "legacy_calls": item.legacy_calls,
                "headless_guards": item.headless_guards,
                "max_legacy_calls": (
                    report.budget_files[item.path]["max_legacy_calls"]
                    if item.path in report.budget_files
                    else None
                ),
                "min_headless_guards": (
                    report.budget_files[item.path]["min_headless_guards"]
                    if item.path in report.budget_files
                    else None
                ),
            }
            for item in report.files
        ],
        "errors": report.errors,
    }
    return json.dumps(payload, indent=2)


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Ratcheting audit gate for UI blocking calls."
    )
    parser.add_argument("--root", type=Path, default=REPO_ROOT)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument(
        "--check",
        action="store_true",
        help="Validate repository against ai/ui-blocking-budget.json.",
    )
    mode.add_argument(
        "--write-budget",
        action="store_true",
        help="Scan --root and write ai/ui-blocking-budget.json.",
    )
    parser.add_argument(
        "--json",
        action="store_true",
        help="Emit machine-readable JSON output.",
    )
    parser.add_argument(
        "--zero-tolerance",
        action="store_true",
        help="With --write-budget, emit zero_tolerance: true.",
    )
    args = parser.parse_args()

    resolved_root = args.root.resolve()
    if args.write_budget:
        written = write_budget(
            resolved_root, zero_tolerance=bool(args.zero_tolerance)
        )
        report = scan_repository(resolved_root)
        payload = build_budget_payload(
            report, zero_tolerance=bool(args.zero_tolerance)
        )
        report.zero_tolerance = bool(args.zero_tolerance)
        raw_files = payload["files"]
        if isinstance(raw_files, dict):
            report.budget_files = raw_files
        if args.json:
            print(report_to_json(report))
        else:
            print(format_summary_table(report))
            print(f"Wrote UI blocking budget to {written}")
        return 0

    report = check_repository(resolved_root)
    if args.json:
        print(report_to_json(report))
    else:
        print(format_summary_table(report))
    for err in report.errors:
        print(f"ERROR: {err}", file=sys.stderr)
    if report.errors:
        if not args.json:
            print(
                f"UI blocking audit FAILED ({len(report.errors)} errors)",
                file=sys.stderr,
            )
        return 1
    if not args.json:
        print("UI blocking audit passed (0 errors)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
