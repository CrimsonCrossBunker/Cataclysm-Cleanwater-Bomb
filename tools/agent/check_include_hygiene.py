#!/usr/bin/env python3
"""Conditional-compilation-safe include hygiene wrapper around
clang-include-cleaner."""

from __future__ import annotations

import argparse
from concurrent.futures import ThreadPoolExecutor, as_completed
from fnmatch import fnmatch
import json
from pathlib import Path
import re
import subprocess
import sys
from typing import Any
import yaml


REPO_ROOT = Path(__file__).resolve().parents[2]
DEFAULT_MANIFEST = REPO_ROOT / "ai/refactor/include-cleaner-protected.yml"
DEFAULT_COMPILE_DB = REPO_ROOT / "build/compile-db/compile_commands.json"

REQUIRED_PROTECTED_MACROS = frozenset(
    {
        "TILES",
        "SDL_SOUND",
        "_WIN32",
        "__ANDROID__",
        "LOCALIZE",
    }
)

INCLUDE_LINE_RE = re.compile(
    r'^\s*#\s*include\s*(?P<quote>["<])(?P<path>[^">]+)[">]'
)
HEADER_GUARD_RE = re.compile(r"^\s*#\s*ifndef\s+CATA_[A-Z0-9_]+_H\b")
PP_IF_RE = re.compile(r"^\s*#\s*(?:if|ifdef|ifndef)\b")
PP_ELIF_ELSE_RE = re.compile(r"^\s*#\s*(?:elif|else)\b")
PP_ENDIF_RE = re.compile(r"^\s*#\s*endif\b")
CLEANER_REMOVE_RE = re.compile(
    r'^-\s+(?P<inc>(?:"[^"]+"|<[^>]+>))\s+@Line:(?P<line>\d+)\s*$'
)


def load_manifest(path: Path) -> dict[str, Any]:
    if not path.is_file():
        raise FileNotFoundError(f"Missing include hygiene manifest: {path}")
    data = yaml.safe_load(path.read_text(encoding="utf-8"))
    if not isinstance(data, dict):
        raise ValueError(f"Malformed manifest YAML: {path}")
    return data


def verify_manifest(path: Path) -> list[str]:
    """Return human-readable validation errors for
    include-cleaner-protected.yml."""
    errors: list[str] = []
    try:
        data = load_manifest(path)
    except Exception as exc:
        return [str(exc)]

    macros = {str(m) for m in (data.get("protected_macros") or [])}
    missing = sorted(REQUIRED_PROTECTED_MACROS - macros)
    if missing:
        errors.append(
            f"Missing required protected_macros: {', '.join(missing)}"
        )
    if not data.get("preserve_conditional_blocks"):
        errors.append("preserve_conditional_blocks must be true")
    if not data.get("protected_headers"):
        errors.append("protected_headers must not be empty")
    for pat in data.get("protected_header_regexes") or []:
        try:
            re.compile(str(pat))
        except re.error as exc:
            errors.append(
                f"Invalid protected_header_regexes pattern {pat!r}: {exc}"
            )
    return errors


def find_conditional_include_lines(lines: list[str]) -> set[int]:
    """Return 1-based line numbers of #include directives inside conditionals.

    Ignores a header's single outermost `#ifndef CATA_*_H` include guard so
    normal top-level header includes remain analyzable unless wrapped in nested
    or platform-conditional `#if`/`#ifdef`/`#elif`/`#else` directives.
    """
    conditional_lines: set[int] = set()
    guard_depth: int | None = None
    pp_stack: list[
        bool
    ] = []  # True for outer header guard frame, False for real #if

    for lineno, line in enumerate(lines, start=1):
        if PP_IF_RE.match(line):
            is_outer_guard = (
                guard_depth is None and
                not pp_stack and
                bool(HEADER_GUARD_RE.match(line))
            )
            if is_outer_guard:
                guard_depth = 1
            pp_stack.append(is_outer_guard)
            continue
        if PP_ENDIF_RE.match(line):
            if pp_stack:
                pp_stack.pop()
            continue
        if PP_ELIF_ELSE_RE.match(line):
            # Inside #else/#elif of any block (even guard) treat conservatively
            # as conditional
            if pp_stack:
                pp_stack[-1] = False
            continue
        if INCLUDE_LINE_RE.match(line):
            if any(not is_guard for is_guard in pp_stack):
                conditional_lines.add(lineno)
    return conditional_lines


def is_protected_header(header_spec: str, manifest: dict[str, Any]) -> bool:
    """Check whether an include string (`"foo.h"` or `<foo.h>`) or basename is
    protected."""
    stripped = header_spec.strip()
    if (stripped.startswith('"') and stripped.endswith('"')) or (
        stripped.startswith("<") and stripped.endswith(">")
    ):
        stripped = stripped[1:-1]
    base = Path(stripped).name
    protected = {str(h) for h in (manifest.get("protected_headers") or [])}
    if stripped in protected or base in protected:
        return True
    for raw_re in manifest.get("protected_header_regexes") or []:
        if re.search(str(raw_re), stripped):
            return True
    return False


def is_protected_file(rel_posix: str, manifest: dict[str, Any]) -> bool:
    for pat in manifest.get("protected_file_patterns") or []:
        if fnmatch(rel_posix, str(pat)):
            return True
    return False


def parse_cleaner_removals(output: str) -> list[tuple[int, str]]:
    """Parse `(1-based lineno, raw_include_token)` entries from
    clang-include-cleaner output."""
    removals: list[tuple[int, str]] = []
    for raw_line in output.splitlines():
        m = CLEANER_REMOVE_RE.match(raw_line.strip())
        if m:
            removals.append((int(m.group("line")), m.group("inc")))
    return removals


def filter_safe_removals(
    src_path: Path,
    rel_posix: str,
    raw_removals: list[tuple[int, str]],
    manifest: dict[str, Any],
) -> list[tuple[int, str]]:
    if is_protected_file(rel_posix, manifest):
        return []
    lines = src_path.read_text(encoding="utf-8", errors="ignore").splitlines()
    cond_lines = (
        find_conditional_include_lines(lines)
        if manifest.get("preserve_conditional_blocks", True)
        else set()
    )
    safe: list[tuple[int, str]] = []
    for lineno, inc_tok in raw_removals:
        if lineno in cond_lines:
            continue
        if is_protected_header(inc_tok, manifest):
            continue
        if 1 <= lineno <= len(lines) and INCLUDE_LINE_RE.match(
            lines[lineno - 1]
        ):
            safe.append((lineno, inc_tok))
    return safe


def analyze_file_with_cleaner(
    src_path: Path,
    rel_posix: str,
    compile_db_dir: Path,
    manifest: dict[str, Any],
    only_headers: str | None = None,
) -> tuple[str, list[tuple[int, str]], str | None]:
    cmd = [
        "clang-include-cleaner",
        "-p",
        str(compile_db_dir),
        "--extra-arg=-Wno-error=unknown-warning-option",
        "--extra-arg=-Wno-unknown-warning-option",
        "--disable-insert",
        "--print=changes",
    ]
    if only_headers:
        cmd.append(f"--only-headers={only_headers}")
    cmd.append(str(src_path))
    res = subprocess.run(cmd, capture_output=True, text=True)
    if res.returncode != 0 and not res.stdout.strip():
        return rel_posix, [], res.stderr.strip() or f"exit {res.returncode}"
    raw_removals = parse_cleaner_removals(res.stdout)
    safe = filter_safe_removals(src_path, rel_posix, raw_removals, manifest)
    return rel_posix, safe, None


def apply_removals(
    src_path: Path, safe_removals: list[tuple[int, str]]
) -> int:
    if not safe_removals:
        return 0
    drop_lines = {lineno for lineno, _ in safe_removals}
    orig_text = src_path.read_text(encoding="utf-8")
    lines = orig_text.splitlines()
    new_lines = [
        ln for idx, ln in enumerate(lines, start=1) if idx not in drop_lines
    ]
    trailing = "\n" if orig_text.endswith("\n") else ""
    src_path.write_text("\n".join(new_lines) + trailing, encoding="utf-8")
    return len(drop_lines)


def collect_target_files(
    root: Path,
    compile_db_path: Path,
    manifest: dict[str, Any],
    dirs: list[str] | None,
    files: list[str] | None,
    only_headers: str | None,
) -> list[tuple[Path, str]]:
    compile_entries = json.loads(compile_db_path.read_text(encoding="utf-8"))
    db_files = {
        (
            Path(e["file"])
            if Path(e["file"]).is_absolute()
            else (Path(e["directory"]) / e["file"])
        ).resolve()
        for e in compile_entries
    }
    candidates: list[Path] = []
    if files:
        candidates.extend((root / f).resolve() for f in files)
    elif dirs:
        for d in dirs:
            dpath = (root / d).resolve()
            if dpath.is_dir():
                candidates.extend(sorted(dpath.rglob("*.cpp")))
                candidates.extend(sorted(dpath.rglob("*.cc")))
    else:
        candidates.extend(sorted(p for p in db_files if p.is_file()))

    hdr_re = re.compile(only_headers) if only_headers else None
    seen: set[Path] = set()
    targets: list[tuple[Path, str]] = []
    for cand in candidates:
        cand = cand.resolve()
        if cand in seen or not cand.is_file() or cand not in db_files:
            continue
        seen.add(cand)
        try:
            rel_posix = cand.relative_to(root).as_posix()
        except ValueError:
            continue
        if is_protected_file(rel_posix, manifest):
            continue
        if hdr_re is not None:
            txt = cand.read_text(encoding="utf-8", errors="ignore")
            inc_hits = [
                m.group("path")
                for ln in txt.splitlines()
                if (m := INCLUDE_LINE_RE.match(ln))
            ]
            if not any(hdr_re.search(h) for h in inc_hits):
                continue
        targets.append((cand, rel_posix))
    return targets


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=REPO_ROOT)
    parser.add_argument("--manifest", type=Path, default=None)
    parser.add_argument("--compile-commands", type=Path, default=None)
    parser.add_argument("--dirs", nargs="+", default=None)
    parser.add_argument("--files", nargs="+", default=None)
    parser.add_argument("--only-headers", default=None)
    parser.add_argument("--workers", type=int, default=4)
    parser.add_argument("--manifest-only", action="store_true")
    parser.add_argument("--check", action="store_true")
    parser.add_argument("--apply", action="store_true")
    parser.add_argument("--json", action="store_true")
    args = parser.parse_args()

    root = args.root.resolve()
    manifest_path = (args.manifest or (root / DEFAULT_MANIFEST)).resolve()
    errors = verify_manifest(manifest_path)
    if errors:
        for err in errors:
            print(f"Manifest error: {err}", file=sys.stderr)
        return 1
    if args.manifest_only:
        print(
            "Include hygiene manifest valid "
            f"({manifest_path.relative_to(root)})"
        )
        return 0

    manifest = load_manifest(manifest_path)
    cc_path = (args.compile_commands or (root / DEFAULT_COMPILE_DB)).resolve()
    if not cc_path.is_file():
        print(f"Missing compile_commands.json: {cc_path}", file=sys.stderr)
        return 1
    compile_db_dir = cc_path.parent
    targets = collect_target_files(
        root, cc_path, manifest, args.dirs, args.files, args.only_headers
    )

    findings: dict[str, list[tuple[int, str]]] = {}
    tool_errors: list[tuple[str, str]] = []
    with ThreadPoolExecutor(max_workers=max(1, args.workers)) as pool:
        futs = [
            pool.submit(
                analyze_file_with_cleaner,
                p,
                rel,
                compile_db_dir,
                manifest,
                args.only_headers,
            )
            for p, rel in targets
        ]
        for fut in as_completed(futs):
            rel, safe, err = fut.result()
            if err:
                tool_errors.append((rel, err))
            if safe:
                findings[rel] = safe

    total_removed = 0
    if args.apply:
        for rel in sorted(findings):
            total_removed += apply_removals(root / rel, findings[rel])

    if args.json:
        print(
            json.dumps(
                {
                    "targets": len(targets),
                    "files_with_findings": len(findings),
                    "total_findings": sum(len(v) for v in findings.values()),
                    "total_removed": total_removed,
                    "tool_errors": tool_errors,
                    "findings": {
                        k: [{"line": ln, "include": inc} for ln, inc in v]
                        for k, v in sorted(findings.items())
                    },
                },
                indent=2,
            )
        )
    else:
        print(
            f"Scanned {len(targets)} files: {len(findings)} with safe "
            "removable includes "
            f"({sum(len(v) for v in findings.values())} includes)"
        )
        for rel in sorted(findings):
            incs = ", ".join(f"{inc}@L{ln}" for ln, inc in findings[rel])
            print(f"  {rel}: {incs}")
        if args.apply:
            print(f"Applied removals: {total_removed}")
        for rel, err in tool_errors[:10]:
            print(f"  WARN {rel}: {err}", file=sys.stderr)

    if args.check and findings:
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
