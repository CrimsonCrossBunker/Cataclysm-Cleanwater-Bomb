#!/usr/bin/env python3
"""Changed-file <3s fast pre-commit gate for CCB modular rules."""

from __future__ import annotations

import argparse
from collections import Counter
from dataclasses import dataclass, field
import json
from pathlib import Path
import re
import subprocess
import sys

try:
    from check_arch_boundaries import (
        AUDITED_PROCESS_STATIC_ALLOWLIST,
        AUDITED_THREAD_LOCAL_FILES,
        BoundaryReport,
        LAYER_RANKS,
        LEGACY_RUNTIME_CALL_RE,
        NON_FRONTEND_LAYERS,
        RENDER3D_ALLOWED_CALLERS,
        INCLUDE_RE,
        _check_modular_file,
        _load_list_file,
        check_mutable_statics_caps,
        ensure_no_obj_lua,
        find_class_body_includes,
        find_pseudo_const_statics,
        find_thread_id_map_evasions,
        strip_comments_and_strings,
        strip_preproc_directives,
    )
    from check_ui_blocking import (
        GLOBAL_ENTRY_POINTS,
        LEGACY_CALL_RE as UI_LEGACY_CALL_RE,
        _iter_non_include_code_lines,
        scan_global_hook,
    )
    from function_metrics import measure_file_heuristic
except ImportError:  # pragma: no cover
    from tools.agent.check_arch_boundaries import (
        AUDITED_PROCESS_STATIC_ALLOWLIST,
        AUDITED_THREAD_LOCAL_FILES,
        BoundaryReport,
        LAYER_RANKS,
        LEGACY_RUNTIME_CALL_RE,
        NON_FRONTEND_LAYERS,
        RENDER3D_ALLOWED_CALLERS,
        INCLUDE_RE,
        _check_modular_file,
        _load_list_file,
        check_mutable_statics_caps,
        ensure_no_obj_lua,
        find_class_body_includes,
        find_pseudo_const_statics,
        find_thread_id_map_evasions,
        strip_comments_and_strings,
        strip_preproc_directives,
    )
    from tools.agent.check_ui_blocking import (
        GLOBAL_ENTRY_POINTS,
        LEGACY_CALL_RE as UI_LEGACY_CALL_RE,
        _iter_non_include_code_lines,
        scan_global_hook,
    )
    from tools.agent.function_metrics import measure_file_heuristic

__all__ = [
    "AUDITED_PROCESS_STATIC_ALLOWLIST",
    "AUDITED_THREAD_LOCAL_FILES",
    "FastGateReport",
    "run_fast_gate",
]


REPO_ROOT = Path(__file__).resolve().parents[2]
VENDORED_SRC_DIRS = frozenset(
    {"third-party", "lua", "sol", "chkjson", "obj-lua"}
)
SRC_ROOT_ALLOWED = frozenset(
    {
        "src/main.cpp",
        "src/version.cpp",
        "src/item.h",
        "src/lang_stats.inc",
        "src/version.h",
        "src/prefix.h",
    }
)
FROZEN_SIZE_EXEMPT = frozenset({"src/legacy_frontends/render3d/render3d.cpp"})

CPP_SUFFIXES = frozenset({".cpp", ".cc"})
HEADER_SUFFIXES = frozenset({".h", ".hpp"})
ALL_CPP_SUFFIXES = CPP_SUFFIXES | HEADER_SUFFIXES | frozenset({".c"})

MAX_CPP_LINES = 800
MAX_HEADER_LINES = 600
MAX_TEST_CPP_LINES = 600
MAX_PYTHON_LINES = 800
MAX_LUA_LINES = 2000
MAX_FUNCTION_LINES = 120
MAX_CONTROL_NESTING = 4

CONTROL_HEAD_RE = re.compile(
    r"(?:^|[;{}])\s*(?:else\s+if|if|else|for|while|switch|try|catch|do)\b"
)
THREAD_LOCAL_RE = re.compile(r"\bthread_local\b")
STATIC_TOKEN_RE = re.compile(r"\bstatic\b")
CONST_QUAL_RE = re.compile(r"\b(?:const|constexpr)\b")
FUNCTION_SUFFIX_RE = re.compile(
    r"\)\s*(?:const|noexcept|override|final|mutable|->|[;:{=]|$)"
)
SLICE_FILENAME_RE = re.compile(
    r"(?:(?:_split_|_hdr_)[^/]*|_part\d+|_\d\d|_[ab])\.(?:h|hpp|c|cc|cpp)$"
)
LUA_RUN_EOC_RE = re.compile(r"\bH\.run_eoc\s*\(")
LUA_MACHINE_HASH_RE = re.compile(r"\b[a-z][a-z0-9_]*_[0-9a-f]{12}\b")
LUA_EOC_EVASION_RE = re.compile(
    r"\bH\.run_eoc\s*\(|\b[a-z][a-z0-9_]*_[0-9a-f]{12}\b"
)
LUA_SLICE_FILENAME_RE = re.compile(
    r"(?:^eoc_handlers_\d+\.lua$|_wave\d+.*\.lua$)"
)
DATA_JSON_ALLOWED_NAMES = frozenset(
    {
        "modinfo.json",
        "tileset.json",
        "tile_config.json",
        "soundset.json",
        "fontdata.json",
    }
)


@dataclass
class FastGateReport:
    checked_files: list[str] = field(default_factory=list)
    errors: list[str] = field(default_factory=list)
    warnings: list[str] = field(default_factory=list)

    @property
    def passed(self) -> bool:
        return not self.errors


def _is_forbidden_cache(rel_posix: str) -> bool:
    parts = Path(rel_posix).parts
    return "obj-lua" in parts or (
        len(parts) >= 2 and parts[0] == "tests" and parts[1] == "obj-lua"
    )


def _is_vendored_src(rel_posix: str) -> bool:
    parts = Path(rel_posix).parts
    return (
        len(parts) >= 2 and parts[0] == "src" and parts[1] in VENDORED_SRC_DIRS
    )


def discover_changed_files(root: Path, base: str | None = None) -> list[str]:
    diff_cmd = ["git", "diff", "--name-only", "--diff-filter=ACMR"]
    if base:
        diff_cmd.append(base)
    else:
        diff_cmd.append("HEAD")
    tracked = subprocess.run(
        [*diff_cmd, "--"],
        cwd=root,
        check=True,
        stdout=subprocess.PIPE,
        text=True,
    ).stdout.splitlines()
    untracked = subprocess.run(
        ["git", "ls-files", "--others", "--exclude-standard"],
        cwd=root,
        check=True,
        stdout=subprocess.PIPE,
        text=True,
    ).stdout.splitlines()
    combined = sorted(
        {
            item.strip().replace("\\", "/")
            for item in [*tracked, *untracked]
            if item.strip()
        }
    )
    return [
        path
        for path in combined
        if not _is_forbidden_cache(path) and (root / path).is_file()
    ]


def _normalize_files(
    root: Path, files: list[str] | None, base: str | None
) -> list[str]:
    if files is None:
        return discover_changed_files(root, base=base)
    normalized: list[str] = []
    for raw in files:
        rel = raw.strip().replace("\\", "/").lstrip("./")
        if not rel:
            continue
        if _is_forbidden_cache(rel):
            ensure_no_obj_lua(root / rel)
        if (root / rel).is_file():
            normalized.append(rel)
    return sorted(set(normalized))


def _strip_preproc(stripped: str) -> str:
    out: list[str] = []
    skip_cont = False
    for line in stripped.splitlines():
        lstrip = line.lstrip()
        if skip_cont or lstrip.startswith("#"):
            skip_cont = line.rstrip().endswith("\\")
            out.append("")
        else:
            out.append(line)
    return "\n".join(out)


def _max_control_nesting(
    stripped_code: str, start_line: int, end_line: int
) -> int:
    lines = stripped_code.splitlines()
    body = "\n".join(lines[max(0, start_line - 1): min(len(lines), end_line)])
    open_idx = body.find("{")
    if open_idx < 0:
        return 0
    control_depth = 0
    max_depth = 0
    stack: list[bool] = []
    stmt_start = open_idx + 1
    for i in range(open_idx, len(body)):
        ch = body[i]
        if ch == "{":
            if not stack:
                stack.append(False)
                stmt_start = i + 1
                continue
            head = body[stmt_start:i]
            is_ctrl = bool(CONTROL_HEAD_RE.search(head))
            stack.append(is_ctrl)
            if is_ctrl:
                control_depth += 1
                max_depth = max(max_depth, control_depth)
            stmt_start = i + 1
        elif ch == "}":
            if stack and stack.pop():
                control_depth -= 1
            stmt_start = i + 1
        elif ch == ";":
            stmt_start = i + 1
    return max_depth


def discover_added_and_untracked_files(
    root: Path, base: str | None = None
) -> tuple[set[str], set[str]]:
    diff_ref = base if base else "HEAD"
    tracked_added = subprocess.run(
        [
            "git",
            "diff",
            "--no-renames",
            "--name-only",
            "--diff-filter=A",
            diff_ref,
            "--",
        ],
        cwd=root,
        check=True,
        stdout=subprocess.PIPE,
        text=True,
    ).stdout.splitlines()
    untracked = subprocess.run(
        ["git", "ls-files", "--others", "--exclude-standard"],
        cwd=root,
        check=True,
        stdout=subprocess.PIPE,
        text=True,
    ).stdout.splitlines()
    added_set = {
        item.strip().replace("\\", "/")
        for item in [*tracked_added, *untracked]
        if item.strip()
    }
    untracked_set = {
        item.strip().replace("\\", "/") for item in untracked if item.strip()
    }
    return (
        {p for p in added_set if not _is_forbidden_cache(p)},
        {p for p in untracked_set if not _is_forbidden_cache(p)},
    )


def _iter_added_diff_lines(
    root: Path, rel: str, text: str, base: str | None, check_full_file: bool
) -> list[tuple[int, str]]:
    if check_full_file or not (root / ".git").exists():
        return list(enumerate(text.splitlines(), start=1))
    diff_ref = base if base else "HEAD"
    proc = subprocess.run(
        [
            "git",
            "--no-optional-locks",
            "diff",
            "--no-renames",
            "-U0",
            diff_ref,
            "--",
            rel,
        ],
        cwd=root,
        check=False,
        stdout=subprocess.PIPE,
        text=True,
    )
    if proc.returncode != 0:
        return list(enumerate(text.splitlines(), start=1))
    added: list[tuple[int, str]] = []
    cur_line = 0
    for raw in proc.stdout.splitlines():
        if raw.startswith("@@ "):
            m = re.search(r"\+(\d+)(?:,\d+)?\s+@@", raw)
            if m:
                cur_line = int(m.group(1))
        elif raw.startswith("+++") or raw.startswith("---"):
            continue
        elif raw.startswith("+"):
            added.append((cur_line, raw[1:]))
            cur_line += 1
    return added


def _extract_run_eoc_calls(line: str) -> tuple[int, list[str]]:
    raw_hits = list(LUA_RUN_EOC_RE.finditer(line))
    calls: list[str] = []
    for match in raw_hits:
        depth = 0
        end_pos = -1
        for pos in range(match.end() - 1, len(line)):
            if line[pos] == "(":
                depth += 1
            elif line[pos] == ")":
                depth -= 1
                if depth == 0:
                    end_pos = pos + 1
                    break
        if end_pos != -1:
            calls.append(" ".join(line[match.start(): end_pos].split()))
    return len(raw_hits), calls


def _collect_removed_lua_run_eoc_calls(
    root: Path, base: str | None
) -> Counter[str]:
    removed: Counter[str] = Counter()
    if not (root / ".git").exists():
        return removed
    diff_ref = base if base else "HEAD"
    proc = subprocess.run(
        [
            "git",
            "--no-optional-locks",
            "diff",
            "--no-renames",
            "-U0",
            diff_ref,
            "--",
            "data/",
        ],
        cwd=root,
        check=False,
        stdout=subprocess.PIPE,
        text=True,
    )
    if proc.returncode != 0:
        return removed
    in_lua = False
    for raw in proc.stdout.splitlines():
        if raw.startswith("--- "):
            src_path = raw[4:].strip()
            in_lua = src_path != "/dev/null" and src_path.endswith(".lua")
        elif raw.startswith("+++ ") or raw.startswith("@@ "):
            continue
        elif in_lua and raw.startswith("-"):
            line = raw[1:]
            if line.lstrip().startswith("--"):
                continue
            _, calls = _extract_run_eoc_calls(line)
            for call in calls:
                removed[call] += 1
    return removed


def _check_line_caps(rel: str, line_count: int, warnings: list[str]) -> None:
    suffix = Path(rel).suffix
    if rel.startswith("src/") and not _is_vendored_src(rel):
        if rel in FROZEN_SIZE_EXEMPT:
            return
        parts = Path(rel).parts
        if (
            len(parts) >= 3 and
            suffix in CPP_SUFFIXES and
            line_count > MAX_CPP_LINES
        ):
            warnings.append(
                f"{rel}: {line_count} lines exceeds cap {MAX_CPP_LINES}"
            )
        elif suffix in HEADER_SUFFIXES and line_count > MAX_HEADER_LINES:
            warnings.append(
                f"{rel}: {line_count} lines exceeds cap {MAX_HEADER_LINES}"
            )
    elif rel.startswith("tests/") and suffix in CPP_SUFFIXES:
        if line_count > MAX_TEST_CPP_LINES:
            warnings.append(
                f"{rel}: {line_count} lines exceeds test cap "
                f"{MAX_TEST_CPP_LINES}"
            )
    elif rel.startswith("tools/") and suffix == ".py":
        if line_count > MAX_PYTHON_LINES:
            warnings.append(
                f"{rel}: {line_count} lines exceeds Python cap "
                f"{MAX_PYTHON_LINES}"
            )
    elif rel.startswith("data/") and suffix == ".lua":
        if line_count > MAX_LUA_LINES:
            warnings.append(
                f"{rel}: {line_count} lines exceeds Lua cap {MAX_LUA_LINES}"
            )


def _check_mutable_statics(rel: str, text: str, errors: list[str]) -> None:
    check_mutable_statics_caps(
        rel,
        text,
        errors,
        enforce_unlisted_statics=True,
        check_pseudo_const=True,
    )


def _check_src_file(
    root: Path,
    rel: str,
    text: str,
    l1_promoted: set[str],
    legacy_runtime_allowlist: set[str],
    has_legacy_allowlist: bool,
    errors: list[str],
    warnings: list[str],
) -> None:
    parts = Path(rel).parts
    suffix = Path(rel).suffix
    if (
        len(parts) == 2 and
        suffix in ALL_CPP_SUFFIXES and
        rel not in SRC_ROOT_ALLOWED
    ):
        errors.append(
            f"{rel}: src/ root is frozen; move into src/{{core,protocol,sim,"
            "domains,activities,scripting,session,legacy_frontends}/"
        )
    if _is_vendored_src(rel) or suffix not in ALL_CPP_SUFFIXES:
        return

    errors.extend(find_class_body_includes(rel, text))
    errors.extend(find_thread_id_map_evasions(rel, text))

    if rel not in FROZEN_SIZE_EXEMPT and suffix in (
        CPP_SUFFIXES | HEADER_SUFFIXES
    ):
        functions, _ = measure_file_heuristic(root / rel, rel)
        stripped = strip_preproc_directives(strip_comments_and_strings(text))
        for fn in functions:
            if fn.body_lines > MAX_FUNCTION_LINES:
                errors.append(
                    f"{rel}:{fn.start_line}: function '{fn.qualified_name}' "
                    f"is {fn.body_lines} lines (cap {MAX_FUNCTION_LINES})"
                )
            depth = _max_control_nesting(stripped, fn.start_line, fn.end_line)
            if depth > MAX_CONTROL_NESTING:
                errors.append(
                    f"{rel}:{fn.start_line}: function '{fn.qualified_name}' "
                    f"has control nesting {depth} (cap {MAX_CONTROL_NESTING})"
                )

    layer = parts[1] if len(parts) >= 3 else ""
    if layer in LAYER_RANKS:
        promoted = (layer == "activities" and "activities" in l1_promoted) or (
            layer == "domains" and len(parts) >= 4 and parts[2] in l1_promoted
        )
        b_report = BoundaryReport()
        _check_modular_file(
            rel,
            layer,
            text,
            b_report,
            strict_target=True,
            is_promoted_l1=promoted,
        )
        errors.extend(b_report.errors)
        warnings.extend(b_report.warnings)

    for lineno, raw_line in enumerate(text.splitlines(), start=1):
        inc = INCLUDE_RE.match(raw_line)
        if (
            inc and
            inc.group("path") in
            ("render3d.h", "legacy_frontends/render3d/render3d.h") and
            rel not in RENDER3D_ALLOWED_CALLERS
        ):
            errors.append(
                f'{rel}:{lineno}: frozen header "render3d.h" included by non-'
                'legacy caller'
            )

    if has_legacy_allowlist and rel not in legacy_runtime_allowlist:
        for lineno, code_line in enumerate(
            strip_comments_and_strings(text).splitlines(), start=1
        ):
            if LEGACY_RUNTIME_CALL_RE.search(code_line):
                errors.append(
                    f"{rel}:{lineno}: legacy_runtime() call outside legacy-"
                    "runtime-allowlist.txt"
                )

    if layer in NON_FRONTEND_LAYERS:
        for code_line in _iter_non_include_code_lines(text):
            if UI_LEGACY_CALL_RE.search(code_line):
                errors.append(
                    f"{rel}: blocking UI call forbidden in non-frontend layer "
                    f"'{layer}'"
                )
                break
        _check_mutable_statics(rel, text, errors)
    else:
        errors.extend(find_pseudo_const_statics(rel, text))
        if rel in GLOBAL_ENTRY_POINTS:
            hook = scan_global_hook(root, rel)
            if not hook.has_hook:
                errors.append(f"{rel}: missing ccb::core:: UI prompt hook")


def run_fast_gate(
    root: Path,
    files: list[str] | None = None,
    base: str | None = None,
    added_files: set[str] | None = None,
) -> FastGateReport:
    resolved = root.resolve()
    ensure_no_obj_lua(resolved)
    targets = _normalize_files(resolved, files, base)
    report = FastGateReport(checked_files=targets)
    if not targets:
        return report

    if files is None or ((resolved / ".git").exists() and added_files is None):
        added_set, untracked_set = discover_added_and_untracked_files(
            resolved, base=base
        )
    else:
        added_set = (
            set(added_files) if added_files is not None else set(targets)
        )
        untracked_set = set(added_set)

    l1_promoted = set(
        _load_list_file(resolved / "ai/refactor/l1-promoted-domains.txt")
    )
    allow_path = resolved / "ai/refactor/legacy-runtime-allowlist.txt"
    has_allow = allow_path.is_file()
    allowlist = set(_load_list_file(allow_path))
    removed_run_eoc = (
        _collect_removed_lua_run_eoc_calls(resolved, base)
        if files is None
        else Counter()
    )

    for rel in targets:
        text = (resolved / rel).read_text(encoding="utf-8", errors="replace")
        _check_line_caps(rel, len(text.splitlines()), report.warnings)
        if rel in added_set and (
            rel.startswith("src/") or rel.startswith("tests/")
        ):
            if SLICE_FILENAME_RE.search(rel):
                report.errors.append(
                    f"{rel}: new slice-style filename (_split_/_hdr_/_partN/"
                    "_NN/_a|_b) is forbidden"
                )
        if rel in added_set and (
            rel.startswith("data/json/") or rel.startswith("data/mods/")
        ):
            p_rel = Path(rel)
            if (
                p_rel.suffix == ".json" and
                "TEST_DATA" not in p_rel.parts and
                p_rel.name not in DATA_JSON_ALLOWED_NAMES
            ):
                report.errors.append(
                    f"{rel}: adding new gameplay .json under data/json or "
                    "data/mods is forbidden (use Lua Platform v1)"
                )
        if (
            rel in added_set and
            rel.startswith("data/") and
            LUA_SLICE_FILENAME_RE.search(Path(rel).name)
        ):
            report.errors.append(
                f"{rel}: new numbered EOC slice / migration wave Lua filename "
                "is forbidden"
            )
        if rel.startswith("data/") and Path(rel).suffix == ".lua":
            for lineno, line in _iter_added_diff_lines(
                resolved, rel, text, base, rel in untracked_set
            ):
                if line.lstrip().startswith("--"):
                    continue
                if LUA_MACHINE_HASH_RE.search(line):
                    report.errors.append(
                        f"{rel}:{lineno}: new EOC handler / machine-hashed "
                        "identifier pattern forbidden in Lua"
                    )
                    continue
                raw_hits, calls = _extract_run_eoc_calls(line)
                if raw_hits == 0:
                    continue
                if len(calls) != raw_hits:
                    report.errors.append(
                        f"{rel}:{lineno}: new EOC handler / machine-hashed "
                        "identifier pattern forbidden in Lua"
                    )
                    continue
                for call in calls:
                    if removed_run_eoc[call] > 0:
                        removed_run_eoc[call] -= 1
                    else:
                        report.errors.append(
                            f"{rel}:{lineno}: new EOC handler / machine-"
                            "hashed identifier pattern forbidden in Lua"
                        )
                        break
        if rel.startswith("src/"):
            _check_src_file(
                resolved,
                rel,
                text,
                l1_promoted,
                allowlist,
                has_allow,
                report.errors,
                report.warnings,
            )
    return report


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=REPO_ROOT)
    parser.add_argument(
        "--base", default=None, help="Git diff base ref (default: HEAD)"
    )
    parser.add_argument(
        "--files",
        nargs="*",
        default=None,
        help="Explicit relative paths to check",
    )
    parser.add_argument("--json", action="store_true", help="Emit JSON output")
    return parser.parse_args()


def main() -> int:
    args = parse_args()
    report = run_fast_gate(args.root, files=args.files, base=args.base)
    if args.json:
        print(
            json.dumps(
                {
                    "passed": report.passed,
                    "checked_files": report.checked_files,
                    "errors": report.errors,
                    "warnings": report.warnings,
                },
                indent=2,
            )
        )
    else:
        for warning in report.warnings:
            print(f"WARNING: {warning}", file=sys.stderr)
        for error in report.errors:
            print(f"ERROR: {error}", file=sys.stderr)
        status = "passed" if report.passed else "FAILED"
        print(
            f"Fast gate {status} ({len(report.checked_files)} files, "
            f"{len(report.errors)} errors, {len(report.warnings)} warnings)"
        )
    return 0 if report.passed else 1


if __name__ == "__main__":
    raise SystemExit(main())
