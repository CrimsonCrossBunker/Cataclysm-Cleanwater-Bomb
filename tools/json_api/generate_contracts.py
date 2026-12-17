#!/usr/bin/env python3
"""Generate deterministic, source-backed JSON object-type contract inventory.

Only tracked files returned by ``git ls-files`` are considered.  The extractor
records unknown details instead of inferring required fields or semantics from
data frequency.
"""

from __future__ import annotations

import argparse
import collections
import hashlib
import json
import re
import subprocess
import sys
from functools import lru_cache
from pathlib import Path
from typing import Iterable


REPOSITORY_ROOT = Path(__file__).resolve().parents[2]
DEFAULT_OUTPUT_DIRECTORY = REPOSITORY_ROOT / "data/reference/json"
OUTPUT_NAMES = {
    "json_object_types": "ccb_json_object_types.json",
}
CONTRACT_ROOTS = ("data/core", "data/json", "data/mods", "data/sound")


def git_tracked_files(root: Path, *pathspecs: str) -> list[str]:
    """Return tracked paths without walking the checkout."""
    completed = subprocess.run(
        ["git", "ls-files", "-z", "--", *pathspecs],
        cwd=root,
        check=True,
        capture_output=True,
    )
    return sorted(
        item.decode("utf-8") for item in completed.stdout.split(b"\0") if item
    )


@lru_cache(maxsize=None)
def tracked_symlinks(root: Path) -> frozenset[str]:
    completed = subprocess.run(
        [
            "git",
            "ls-files",
            "--stage",
            "-z",
            "--",
            *CONTRACT_ROOTS,
            "doc/JSON",
        ],
        cwd=root,
        capture_output=True,
        check=False,
    )
    return frozenset(
        record.split(b"\t", 1)[1].decode("utf-8")
        for record in completed.stdout.split(b"\0")
        if record.startswith(b"120000 ")
    )


def read_text(root: Path, relative_path: str) -> str:
    path = root / relative_path
    text = path.read_text(encoding="utf-8")
    # core.symlinks=false checks links out as files containing their target.
    if not path.is_symlink() and relative_path in tracked_symlinks(root):
        return (path.parent / text).read_text(encoding="utf-8")
    return text


def line_number(text: str, offset: int) -> int:
    return text.count("\n", 0, offset) + 1


def mask_comments(text: str) -> str:
    """Replace C++ comments with spaces while retaining offsets and strings."""
    result = list(text)
    quote: str | None = None
    escaped = False
    index = 0
    while index < len(text):
        char = text[index]
        following = text[index + 1] if index + 1 < len(text) else ""
        if quote is not None:
            if escaped:
                escaped = False
            elif char == "\\":
                escaped = True
            elif char == quote:
                quote = None
            index += 1
            continue
        if char in {'"', "'"}:
            quote = char
            index += 1
            continue
        if char == "/" and following == "/":
            end = text.find("\n", index)
            if end < 0:
                end = len(text)
            for position in range(index, end):
                result[position] = " "
            index = end
            continue
        if char == "/" and following == "*":
            end = text.find("*/", index + 2)
            if end < 0:
                raise RuntimeError("unterminated C++ block comment")
            for position in range(index, end + 2):
                if result[position] != "\n":
                    result[position] = " "
            index = end + 2
            continue
        index += 1
    return "".join(result)


def find_matching(text: str, opening: int, left: str, right: str) -> int:
    """Find a balanced delimiter while ignoring strings and comments."""
    masked = mask_comments(text)
    depth = 0
    quote: str | None = None
    escaped = False
    for index in range(opening, len(masked)):
        char = masked[index]
        if quote is not None:
            if escaped:
                escaped = False
            elif char == "\\":
                escaped = True
            elif char == quote:
                quote = None
            continue
        if char in {'"', "'"}:
            quote = char
        elif char == left:
            depth += 1
        elif char == right:
            depth -= 1
            if depth == 0:
                return index
    raise RuntimeError(f"unbalanced {left}{right} delimiters")


def split_first_argument(call: str) -> tuple[str, str]:
    depth = 0
    quote: str | None = None
    escaped = False
    for index, char in enumerate(call):
        if quote is not None:
            if escaped:
                escaped = False
            elif char == "\\":
                escaped = True
            elif char == quote:
                quote = None
            continue
        if char in {'"', "'"}:
            quote = char
        elif char in "([{<":
            depth += 1
        elif char in ")]}>" and depth:
            depth -= 1
        elif char == "," and depth == 0:
            return call[:index].strip(), call[index + 1:].strip()
    raise RuntimeError("registration call has no handler argument")


def preprocessor_contexts(text: str) -> dict[int, list[str]]:
    contexts: dict[int, list[str]] = {}
    stack: list[str] = []
    for number, line in enumerate(text.splitlines(), 1):
        directive = re.match(
            r"#\s*(if|ifdef|ifndef|elif|else|endif)\b(.*)", line.strip()
        )
        if directive:
            kind = directive.group(1)
            expression = directive.group(2).strip()
            if kind in {"if", "ifdef", "ifndef"}:
                stack.append(f"{kind} {expression}".strip())
            elif kind == "elif":
                if not stack:
                    raise RuntimeError(f"orphan #elif at line {number}")
                stack[-1] = f"elif {expression}"
            elif kind == "else":
                if not stack:
                    raise RuntimeError(f"orphan #else at line {number}")
                stack[-1] = f"else ({stack[-1]})"
            elif kind == "endif":
                if not stack:
                    raise RuntimeError(f"orphan #endif at line {number}")
                stack.pop()
        contexts[number] = list(stack)
    if stack:
        raise RuntimeError("unterminated preprocessor conditional")
    return contexts


def handler_metadata(expression: str) -> tuple[str, str | None]:
    normalized = re.sub(r"\s+", " ", expression).strip()
    direct = re.match(r"&\s*([A-Za-z_][A-Za-z0-9_:]*)", normalized)
    if direct:
        return "direct_function", direct.group(1)
    if normalized.startswith("["):
        called = re.findall(r"\b([A-Za-z_][A-Za-z0-9_:]*)\s*\(", normalized)
        ignored = {"if", "for", "while", "switch"}
        return "lambda", next(
            (item for item in called if item not in ignored), None
        )
    callable_match = re.match(r"([A-Za-z_][A-Za-z0-9_:]*)", normalized)
    return "callable", callable_match.group(1) if callable_match else None


def parse_json_registrations(contents: str) -> list[dict[str, object]]:
    init_pattern = re.compile(
        r"\bvoid\s+(DynamicDataLoader::initialize(?:_[A-Za-z0-9_]+)?)"
        r"\s*\(\s*\)"
    )
    matches = list(init_pattern.finditer(contents))
    if not matches:
        raise RuntimeError("DynamicDataLoader::initialize was not found")
    contexts = preprocessor_contexts(contents)
    registrations: list[dict[str, object]] = []
    for fn_match in matches:
        symbol_name = fn_match.group(1)
        body_open = contents.find("{", fn_match.end())
        if body_open < 0:
            raise RuntimeError(f"{symbol_name} body was not found")
        body_close = find_matching(contents, body_open, "{", "}")
        section = contents[body_open + 1: body_close]
        masked = mask_comments(section)
        for match in re.finditer(r"\badd\s*\(", masked):
            absolute = body_open + 1 + match.start()
            open_paren = contents.find("(", absolute)
            close_paren = find_matching(contents, open_paren, "(", ")")
            first, handler_expression = split_first_argument(
                contents[open_paren + 1: close_paren]
            )
            literal = re.fullmatch(r'"([^"\\]*(?:\\.[^"\\]*)*)"', first)
            if literal is None:
                raise RuntimeError(
                    "non-literal DynamicDataLoader registration at "
                    f"line {line_number(contents, absolute)}"
                )
            kind, symbol = handler_metadata(handler_expression)
            source_line = line_number(contents, absolute)
            normalized_handler = re.sub(
                r"\s+", " ", handler_expression
            ).strip()
            registrations.append(
                {
                    "registration_order": len(registrations),
                    "type": json.loads(first),
                    "handler_kind": kind,
                    "handler_symbol": symbol,
                    "handler_expression": normalized_handler,
                    "compile_context": contexts[source_line],
                    "source": {
                        "path": "src/domains/game/init.cpp",
                        "line": source_line,
                        "symbol": symbol_name,
                    },
                }
            )
    if not registrations:
        raise RuntimeError("no DynamicDataLoader registrations were found")
    return registrations


def tracked_json_scan(root: Path) -> dict[str, object]:
    paths = [
        path
        for path in git_tracked_files(root, *CONTRACT_ROOTS)
        if path.endswith(".json")
    ]
    type_counts: collections.Counter[str] = collections.Counter()
    type_examples: dict[str, dict[str, str]] = {}
    missing_type = 0
    top_level_objects = 0
    for path in paths:
        try:
            payload = json.loads(read_text(root, path))
        except (OSError, UnicodeError, json.JSONDecodeError) as error:
            raise RuntimeError(
                f"tracked JSON cannot be parsed: {path}: {error}"
            ) from error
        top_level = payload if isinstance(payload, list) else [payload]
        for index, item in enumerate(top_level):
            if not isinstance(item, dict):
                continue
            top_level_objects += 1
            pointer = f"/{index}" if isinstance(payload, list) else ""
            object_type = item.get("type")
            if isinstance(object_type, str):
                type_counts[object_type] += 1
                type_examples.setdefault(
                    object_type, {"path": path, "pointer": pointer}
                )
            else:
                missing_type += 1
    return {
        "tracked_json_files": len(paths),
        "top_level_objects": top_level_objects,
        "top_level_objects_without_string_type": missing_type,
        "type_counts": type_counts,
        "type_examples": type_examples,
        "paths": paths,
    }


def empty_documentation_block() -> dict[str, object]:
    """External CCB-Docs carries prose reference pages; keep schema block
    explicit."""
    return {
        "status": "not_found",
        "evidence": [],
        "confidence": "lexical_only",
    }


def source_fingerprint(root: Path, paths: Iterable[str]) -> str:
    digest = hashlib.sha256()
    for path in sorted(set(paths)):
        digest.update(path.encode("utf-8"))
        digest.update(b"\0")
        digest.update(read_text(root, path).encode("utf-8"))
        digest.update(b"\0")
    return f"sha256:{digest.hexdigest()}"


def build_contracts(
    root: Path = REPOSITORY_ROOT,
) -> dict[str, dict[str, object]]:
    init_cpp = read_text(root, "src/domains/game/init.cpp")
    registrations = parse_json_registrations(init_cpp)
    grouped: dict[str, list[dict[str, object]]] = collections.defaultdict(list)
    for registration in registrations:
        grouped[str(registration["type"])].append(registration)

    scan = tracked_json_scan(root)
    observed_types = set(scan["type_counts"])
    registered_types = set(grouped)
    unknown_observed = sorted(observed_types - registered_types)
    if unknown_observed:
        raise RuntimeError(
            "top-level DynamicDataLoader types are not registered: " +
            ", ".join(unknown_observed)
        )

    json_entries: list[dict[str, object]] = []
    for object_type in sorted(registered_types):
        type_registrations = grouped[object_type]
        evidence = scan["type_examples"].get(object_type)
        field_contract: dict[str, object] = {
            "status": "unclassified",
            "required_fields": [],
            "optional_fields": [],
            "inheritance": "unknown",
            "copy_from": "unknown",
            "validation": "unknown",
            "note": (
                "No field contract is inferred from instance frequency. Only "
                "mandatory()/optional() or validator-backed evidence may "
                "classify it."
            ),
        }
        json_entries.append(
            {
                "type": object_type,
                "registrations": type_registrations,
                "compile_conditional_variants": len(type_registrations) > 1,
                "instance_evidence": {
                    "occurrences": scan["type_counts"][object_type],
                    "examples": [evidence] if evidence else [],
                    "contract_roots": list(CONTRACT_ROOTS),
                },
                "schema": {
                    "status": "none",
                    "paths": [],
                    "note": (
                        "No general validator-backed Schema exists for this "
                        "object type."
                    ),
                },
                "documentation": empty_documentation_block(),
                "field_contract": field_contract,
                "contract_status": "partial",
            }
        )

    fingerprint = source_fingerprint(
        root, ["src/domains/game/init.cpp", *scan["paths"]]
    )
    json_payload = {
        "$schema": "../../../tools/json_api/contract-inventory.schema.json",
        "schema_version": 1,
        "inventory_kind": "json_object_types",
        "source": {
            "project": "Cataclysm-Cleanwater-Bomb",
            "source_fingerprint": fingerprint,
            "contract_roots": list(CONTRACT_ROOTS),
            "discovery": "git ls-files",
            "registrations": "src/domains/game/init.cpp#DynamicDataLoader::ini"
            "tialize",
        },
        "summary": {
            "registration_calls": len(registrations),
            "registered_types": len(registered_types),
            "observed_types": len(observed_types),
            "registered_and_observed": len(registered_types & observed_types),
            "registered_not_observed": sorted(
                registered_types - observed_types
            ),
            "observed_not_registered": unknown_observed,
            "tracked_json_files": scan["tracked_json_files"],
            "top_level_objects": scan["top_level_objects"],
            "top_level_objects_without_string_type": scan[
                "top_level_objects_without_string_type"
            ],
            "schema_complete_types": 0,
        },
        "policy": {
            "requiredness": "explicit mandatory() or Schema evidence only",
            "data_frequency": "evidence of use only; never requiredness",
            "unknown_fields": "retained as unclassified",
        },
        "entries": json_entries,
    }
    payloads = {"json_object_types": json_payload}
    validate_contracts(payloads, root)
    return payloads


def resolve_json_pointer(value: object, pointer: str) -> object:
    """Resolve an RFC 6901 pointer and fail closed on malformed evidence."""
    if pointer == "":
        return value
    if not pointer.startswith("/"):
        raise RuntimeError(f"invalid JSON Pointer: {pointer!r}")
    current = value
    for raw_token in pointer[1:].split("/"):
        token = raw_token.replace("~1", "/").replace("~0", "~")
        if isinstance(current, list):
            try:
                current = current[int(token)]
            except (ValueError, IndexError) as error:
                raise RuntimeError(
                    f"unresolved JSON Pointer: {pointer!r}"
                ) from error
        elif isinstance(current, dict) and token in current:
            current = current[token]
        else:
            raise RuntimeError(f"unresolved JSON Pointer: {pointer!r}")
    return current


def validate_source_reference(
    evidence: object,
    token: str,
    tracked_sources: set[str],
    source_cache: dict[str, str],
    root: Path,
) -> None:
    if not isinstance(evidence, dict):
        raise RuntimeError(f"invalid source evidence: {evidence!r}")
    path = evidence.get("path")
    line = evidence.get("line")
    symbol = evidence.get("symbol")
    valid = (
        isinstance(path, str) and
        isinstance(line, int) and
        isinstance(symbol, str) and
        path in tracked_sources
    )
    if not valid:
        raise RuntimeError(f"invalid source evidence: {evidence!r}")
    if path not in source_cache:
        source_cache[path] = read_text(root, path)
    contents = source_cache[path]
    lines = contents.splitlines()
    if line < 1 or line > len(lines):
        raise RuntimeError(f"source evidence line is stale: {path}:{line}")
    if symbol not in contents:
        raise RuntimeError(f"source evidence symbol is stale: {path}#{symbol}")
    if token not in lines[line - 1]:
        raise RuntimeError(
            f"source evidence token is stale: {path}:{line}: {token}"
        )


def validate_data_reference(
    evidence: object,
    key: str,
    tracked_data: set[str],
    data_cache: dict[str, object],
    root: Path,
) -> None:
    if not isinstance(evidence, dict):
        raise RuntimeError(f"invalid data evidence: {evidence!r}")
    path = evidence.get("path")
    pointer = evidence.get("pointer")
    valid = (
        isinstance(path, str) and
        isinstance(pointer, str) and
        path in tracked_data
    )
    if not valid:
        raise RuntimeError(f"invalid data evidence: {evidence!r}")
    if path not in data_cache:
        data_cache[path] = json.loads(read_text(root, path))
    value = resolve_json_pointer(data_cache[path], pointer)
    if not isinstance(value, dict) or value.get("type") != key:
        raise RuntimeError(
            f"JSON type example does not resolve to {key}: {path}#{pointer}"
        )


def validate_documentation_reference(
    documentation: object,
    key: str,
) -> None:
    if not isinstance(documentation, dict):
        raise RuntimeError(f"invalid documentation evidence for {key}")
    status = documentation.get("status")
    evidence = documentation.get("evidence")
    if status != "not_found" or not isinstance(evidence, list) or evidence:
        raise RuntimeError(
            f"unexpected documentation evidence for {key}: {documentation!r}"
        )


def validate_summary(payload: dict[str, object]) -> None:
    entries = payload["entries"]
    summary = payload["summary"]
    if not isinstance(entries, list) or not isinstance(summary, dict):
        raise RuntimeError("invalid inventory structure: json_object_types")
    registration_count = sum(len(entry["registrations"]) for entry in entries)
    observed = [
        entry
        for entry in entries
        if entry["instance_evidence"]["occurrences"] > 0
    ]
    expected = {
        "registration_calls": registration_count,
        "registered_types": len(entries),
        "observed_types": len(observed),
        "registered_and_observed": len(observed),
        "registered_not_observed": sorted(
            entry["type"]
            for entry in entries
            if entry["instance_evidence"]["occurrences"] == 0
        ),
        "observed_not_registered": [],
        "schema_complete_types": sum(
            entry["schema"]["status"] == "complete" for entry in entries
        ),
    }
    for key, value in expected.items():
        if summary.get(key) != value:
            raise RuntimeError(f"stale json_object_types summary field: {key}")


def validate_contracts(
    payloads: dict[str, dict[str, object]], root: Path = REPOSITORY_ROOT
) -> None:
    if set(payloads) != set(OUTPUT_NAMES):
        raise RuntimeError("contract payload set is incomplete")
    tracked_sources = set(git_tracked_files(root, "src"))
    tracked_data = {
        path
        for path in git_tracked_files(root, *CONTRACT_ROOTS)
        if path.endswith(".json")
    }
    source_cache: dict[str, str] = {}
    data_cache: dict[str, object] = {}
    payload = payloads["json_object_types"]
    if (
        payload.get("schema_version") != 1 or
        payload.get("inventory_kind") != "json_object_types"
    ):
        raise RuntimeError("invalid inventory header: json_object_types")
    entries = payload.get("entries")
    if not isinstance(entries, list) or not entries:
        raise RuntimeError("inventory has no entries: json_object_types")
    keys = [entry.get("type") for entry in entries if isinstance(entry, dict)]
    if (
        len(keys) != len(entries) or
        keys != sorted(keys) or
        len(keys) != len(set(keys))
    ):
        raise RuntimeError(
            "inventory keys are invalid or non-deterministic: "
            "json_object_types"
        )
    validate_summary(payload)
    for entry in entries:
        key = str(entry["type"])
        fields = entry["field_contract"].get("fields", [])
        if entry["field_contract"]["status"] not in {
            "unclassified",
            "partial",
            "complete",
        }:
            raise RuntimeError(f"invalid field status for {key}")
        field_names = [field.get("name") for field in fields]
        if field_names != sorted(field_names) or len(field_names) != len(
            set(field_names)
        ):
            raise RuntimeError(
                f"field evidence is invalid or unsorted for {key}"
            )
        for field in fields:
            required = field.get("required")
            requiredness = field.get("requiredness_evidence")
            if required != (requiredness == "mandatory"):
                raise RuntimeError(
                    f"field requiredness evidence conflicts for "
                    f"{key}.{field.get('name')}"
                )
        for evidence in [item["source"] for item in entry["registrations"]]:
            validate_source_reference(
                evidence, key, tracked_sources, source_cache, root
            )
        for field in fields:
            validate_source_reference(
                field["source"],
                str(field["name"]),
                tracked_sources,
                source_cache,
                root,
            )
        for evidence in entry["instance_evidence"]["examples"]:
            validate_data_reference(
                evidence, key, tracked_data, data_cache, root
            )
        validate_documentation_reference(entry["documentation"], key)


def serialize(payload: dict[str, object]) -> str:
    return json.dumps(payload, ensure_ascii=False, indent=2) + "\n"


def write_or_check(
    payloads: dict[str, dict[str, object]], output_directory: Path, check: bool
) -> list[str]:
    stale: list[str] = []
    for kind, filename in OUTPUT_NAMES.items():
        path = output_directory / filename
        if check:
            try:
                current = json.loads(path.read_text(encoding="utf-8"))
            except (OSError, UnicodeError, json.JSONDecodeError):
                current = None
            if current != payloads[kind]:
                stale.append(path.as_posix())
        else:
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(serialize(payloads[kind]), encoding="utf-8")
    return stale


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--check", action="store_true", help="fail if outputs are stale"
    )
    parser.add_argument(
        "--output-directory",
        type=Path,
        default=DEFAULT_OUTPUT_DIRECTORY,
        help="directory for the generated contract inventory",
    )
    arguments = parser.parse_args()
    try:
        payloads = build_contracts()
        stale = write_or_check(
            payloads, arguments.output_directory, arguments.check
        )
    except (OSError, RuntimeError, subprocess.CalledProcessError) as error:
        print(f"JSON contract generation failed: {error}", file=sys.stderr)
        return 1
    if stale:
        print(
            "stale generated JSON contract inventory:",
            file=sys.stderr,
        )
        for path in stale:
            print(f"  {path}", file=sys.stderr)
        return 1
    for kind, payload in payloads.items():
        print(f"{kind}: {len(payload['entries'])} entries")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
