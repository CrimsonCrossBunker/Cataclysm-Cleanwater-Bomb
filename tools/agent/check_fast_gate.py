#!/usr/bin/env python3
"""Changed-file <3s fast pre-commit gate for CCB modular rules."""

from __future__ import annotations

import argparse
from dataclasses import dataclass, field
import json
from pathlib import Path
import re
import subprocess
import sys

try:
    from check_arch_boundaries import (
        BoundaryReport,
        LAYER_RANKS,
        LEGACY_RUNTIME_CALL_RE,
        RENDER3D_ALLOWED_CALLERS,
        INCLUDE_RE,
        _check_modular_file,
        _load_list_file,
        ensure_no_obj_lua,
        strip_comments_and_strings,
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
        BoundaryReport,
        LAYER_RANKS,
        LEGACY_RUNTIME_CALL_RE,
        RENDER3D_ALLOWED_CALLERS,
        INCLUDE_RE,
        _check_modular_file,
        _load_list_file,
        ensure_no_obj_lua,
        strip_comments_and_strings,
    )
    from tools.agent.check_ui_blocking import (
        GLOBAL_ENTRY_POINTS,
        LEGACY_CALL_RE as UI_LEGACY_CALL_RE,
        _iter_non_include_code_lines,
        scan_global_hook,
    )
    from tools.agent.function_metrics import measure_file_heuristic


REPO_ROOT = Path(__file__).resolve().parents[2]
VENDORED_SRC_DIRS = frozenset({"third-party", "lua", "sol", "chkjson", "obj-lua"})
NON_FRONTEND_LAYERS = frozenset(
    {"core", "protocol", "sim", "domains", "activities", "scripting", "session"}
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


@dataclass
class FastGateReport:
    checked_files: list[str] = field(default_factory=list)
    errors: list[str] = field(default_factory=list)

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
    return len(parts) >= 2 and parts[0] == "src" and parts[1] in VENDORED_SRC_DIRS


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


def _normalize_files(root: Path, files: list[str] | None, base: str | None) -> list[str]:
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


def _max_control_nesting(stripped_code: str, start_line: int, end_line: int) -> int:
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


def _check_line_caps(rel: str, line_count: int, errors: list[str]) -> None:
    suffix = Path(rel).suffix
    if rel.startswith("src/") and not _is_vendored_src(rel):
        if rel in FROZEN_SIZE_EXEMPT:
            return
        parts = Path(rel).parts
        if len(parts) >= 3 and suffix in CPP_SUFFIXES and line_count > MAX_CPP_LINES:
            errors.append(f"{rel}: {line_count} lines exceeds cap {MAX_CPP_LINES}")
        elif suffix in HEADER_SUFFIXES and line_count > MAX_HEADER_LINES:
            errors.append(f"{rel}: {line_count} lines exceeds cap {MAX_HEADER_LINES}")
    elif rel.startswith("tests/") and suffix in CPP_SUFFIXES:
        if line_count > MAX_TEST_CPP_LINES:
            errors.append(f"{rel}: {line_count} lines exceeds test cap {MAX_TEST_CPP_LINES}")
    elif rel.startswith("tools/") and suffix == ".py":
        if line_count > MAX_PYTHON_LINES:
            errors.append(f"{rel}: {line_count} lines exceeds Python cap {MAX_PYTHON_LINES}")


def _check_mutable_statics(rel: str, text: str, errors: list[str]) -> None:
    stripped = _strip_preproc(strip_comments_and_strings(text))
    for lineno, line in enumerate(stripped.splitlines(), start=1):
        if THREAD_LOCAL_RE.search(line):
            errors.append(f"{rel}:{lineno}: forbidden thread_local in '{rel}'")
    code_lines = stripped.splitlines()
    joined = stripped
    for match in STATIC_TOKEN_RE.finditer(joined):
        stmt_start = max(joined.rfind(";", 0, match.start()), joined.rfind("{", 0, match.start()), joined.rfind("}", 0, match.start())) + 1
        end_candidates = [pos for pos in (joined.find(";", match.end()), joined.find("{", match.end())) if pos != -1]
        stmt_end = min(end_candidates) if end_candidates else len(joined)
        stmt = " ".join(joined[stmt_start:stmt_end].split())
        if CONST_QUAL_RE.search(stmt):
            continue
        eq_pos = stmt.find("=")
        paren_pos = stmt.find("(")
        if paren_pos != -1 and (eq_pos == -1 or paren_pos < eq_pos):
            close_pos = stmt.rfind(")")
            if close_pos > paren_pos and FUNCTION_SUFFIX_RE.search(stmt[close_pos:]):
                if not re.search(r'\(\s*(?:"|[\d\'-])', stmt[paren_pos:close_pos + 1]):
                    continue
        lineno = joined.count("\n", 0, match.start()) + 1
        if lineno <= len(code_lines):
            errors.append(f"{rel}:{lineno}: mutable static declaration forbidden in '{rel}'")


def _check_src_file(
    root: Path,
    rel: str,
    text: str,
    l1_promoted: set[str],
    legacy_runtime_allowlist: set[str],
    has_legacy_allowlist: bool,
    errors: list[str],
) -> None:
    parts = Path(rel).parts
    suffix = Path(rel).suffix
    if len(parts) == 2 and suffix in ALL_CPP_SUFFIXES and rel not in SRC_ROOT_ALLOWED:
        errors.append(f"{rel}: src/ root is frozen; move into src/{{core,protocol,sim,domains,activities,scripting,session,legacy_frontends}}/")
    if _is_vendored_src(rel) or suffix not in ALL_CPP_SUFFIXES:
        return

    if rel not in FROZEN_SIZE_EXEMPT and suffix in (CPP_SUFFIXES | HEADER_SUFFIXES):
        functions, _ = measure_file_heuristic(root / rel, rel)
        stripped = _strip_preproc(strip_comments_and_strings(text))
        for fn in functions:
            if fn.body_lines > MAX_FUNCTION_LINES:
                errors.append(f"{rel}:{fn.start_line}: function '{fn.qualified_name}' is {fn.body_lines} lines (cap {MAX_FUNCTION_LINES})")
            depth = _max_control_nesting(stripped, fn.start_line, fn.end_line)
            if depth > MAX_CONTROL_NESTING:
                errors.append(f"{rel}:{fn.start_line}: function '{fn.qualified_name}' has control nesting {depth} (cap {MAX_CONTROL_NESTING})")

    layer = parts[1] if len(parts) >= 3 else ""
    if layer in LAYER_RANKS:
        promoted = (layer == "activities" and "activities" in l1_promoted) or (
            layer == "domains" and len(parts) >= 4 and parts[2] in l1_promoted
        )
        b_report = BoundaryReport()
        _check_modular_file(rel, layer, text, b_report, strict_target=True, is_promoted_l1=promoted)
        errors.extend(b_report.errors)

    for lineno, raw_line in enumerate(text.splitlines(), start=1):
        inc = INCLUDE_RE.match(raw_line)
        if inc and inc.group("path") in ("render3d.h", "legacy_frontends/render3d/render3d.h") and rel not in RENDER3D_ALLOWED_CALLERS:
            errors.append(f"{rel}:{lineno}: frozen header \"render3d.h\" included by non-legacy caller")

    if has_legacy_allowlist and rel not in legacy_runtime_allowlist:
        for lineno, code_line in enumerate(strip_comments_and_strings(text).splitlines(), start=1):
            if LEGACY_RUNTIME_CALL_RE.search(code_line):
                errors.append(f"{rel}:{lineno}: legacy_runtime() call outside legacy-runtime-allowlist.txt")

    if layer in NON_FRONTEND_LAYERS:
        for code_line in _iter_non_include_code_lines(text):
            if UI_LEGACY_CALL_RE.search(code_line):
                errors.append(f"{rel}: blocking UI call forbidden in non-frontend layer '{layer}'")
                break
        _check_mutable_statics(rel, text, errors)
    elif rel in GLOBAL_ENTRY_POINTS:
        hook = scan_global_hook(root, rel)
        if not hook.has_hook:
            errors.append(f"{rel}: missing ccb::core:: UI prompt hook")


def run_fast_gate(
    root: Path,
    files: list[str] | None = None,
    base: str | None = None,
) -> FastGateReport:
    resolved = root.resolve()
    ensure_no_obj_lua(resolved)
    targets = _normalize_files(resolved, files, base)
    report = FastGateReport(checked_files=targets)
    if not targets:
        return report

    l1_promoted = set(_load_list_file(resolved / "ai/refactor/l1-promoted-domains.txt"))
    allow_path = resolved / "ai/refactor/legacy-runtime-allowlist.txt"
    has_allow = allow_path.is_file()
    allowlist = set(_load_list_file(allow_path))

    for rel in targets:
        text = (resolved / rel).read_text(encoding="utf-8", errors="replace")
        _check_line_caps(rel, len(text.splitlines()), report.errors)
        if rel.startswith("src/"):
            _check_src_file(
                resolved, rel, text, l1_promoted, allowlist, has_allow, report.errors
            )
    return report


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=REPO_ROOT)
    parser.add_argument("--base", default=None, help="Git diff base ref (default: HEAD)")
    parser.add_argument("--files", nargs="*", default=None, help="Explicit relative paths to check")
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
                },
                indent=2,
            )
        )
    else:
        for error in report.errors:
            print(f"ERROR: {error}", file=sys.stderr)
        status = "passed" if report.passed else "FAILED"
        print(f"Fast gate {status} ({len(report.checked_files)} files, {len(report.errors)} errors)")
    return 0 if report.passed else 1


if __name__ == "__main__":
    raise SystemExit(main())
