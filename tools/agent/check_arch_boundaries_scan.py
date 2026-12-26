#!/usr/bin/env python3
"""Lexical and structural C++ source scanners for architecture gates."""

from __future__ import annotations

import re


INCLUDE_RE = re.compile(
    r'^\s*#\s*include\s*(?P<quote>["<])(?P<path>[^">]+)[">]'
)
CPP_TOKEN_RE = re.compile(
    r"[A-Za-z_][A-Za-z0-9_]*|[{}();=,<>]|->|<<|>>|<=|>=|\S"
)
STATIC_TOKEN_RE = re.compile(r"\bstatic\b")
FUNCTION_SUFFIX_RE = re.compile(
    r"\)\s*(?:const|noexcept|override|final|mutable|->|[;:{=]|$)"
)
THREAD_ID_MAP_RE = re.compile(
    r"\b(?:std::)?(?:unordered_|flat_)?map\s*<\s*(?:std::)?thread::id\b"
)
THREAD_TOKEN_MAP_RE = re.compile(
    r"(?:\[|\.(?:find|at|erase|emplace|insert|contains)\s*\()\s*(?:ccb::sim::)"
    r"?current_thread_token\s*\("
)
SMART_PTR_CONST_RE = re.compile(
    r"\bstatic\s+(?:const|constexpr)\s+(?:std::)?(?:unique_ptr|shared_ptr|"
    r"shared_ptr_fast)\s*<(.+)>"
)


def static_statement_prefix(source: str, token_start: int) -> str:
    """Read a static declaration through braced default arguments.

    A brace outside a default argument still ends the prefix: it may begin
    a function body or a mutable object's direct initializer.
    """
    start = max(source.rfind(ch, 0, token_start) for ch in ";{}") + 1
    parens = 0
    braces = 0
    has_default = False
    end = len(source)
    for pos in range(token_start, len(source)):
        ch = source[pos]
        if braces:
            braces += (ch == "{") - (ch == "}")
            continue
        if ch == "(":
            parens += 1
        elif ch == ")":
            parens -= 1
            if parens == 0:
                has_default = False
        elif ch == "=" and parens > 0:
            has_default = True
        elif ch == "{" and parens > 0 and has_default:
            braces = 1
        elif ch in ";{":
            end = pos
            break
    return " ".join(source[start:end].split())


def strip_comments_and_strings(source: str) -> str:
    """Replace C/C++ comments and string/char literals with spaces, preserving
    newlines."""
    out: list[str] = []
    i = 0
    n = len(source)
    state = "code"
    while i < n:
        ch = source[i]
        nxt = source[i + 1] if i + 1 < n else ""
        if state == "code":
            if ch == "/" and nxt == "/":
                state = "line_comment"
                out.append("  ")
                i += 2
                continue
            if ch == "/" and nxt == "*":
                state = "block_comment"
                out.append("  ")
                i += 2
                continue
            if ch == '"':
                state = "string"
                out.append(" ")
                i += 1
                continue
            if ch == "'":
                state = "char"
                out.append(" ")
                i += 1
                continue
            out.append(ch)
            i += 1
        elif state == "line_comment":
            if ch == "\n":
                state = "code"
                out.append("\n")
            else:
                out.append(" ")
            i += 1
        elif state == "block_comment":
            if ch == "*" and nxt == "/":
                state = "code"
                out.append("  ")
                i += 2
            else:
                out.append("\n" if ch == "\n" else " ")
                i += 1
        elif state == "string":
            if ch == "\\" and i + 1 < n:
                out.append(" ")
                out.append("\n" if nxt == "\n" else " ")
                i += 2
            elif ch == '"':
                state = "code"
                out.append(" ")
                i += 1
            else:
                out.append("\n" if ch == "\n" else " ")
                i += 1
        elif state == "char":
            if ch == "\\" and i + 1 < n:
                out.append("  ")
                i += 2
            elif ch == "'":
                state = "code"
                out.append(" ")
                i += 1
            else:
                out.append("\n" if ch == "\n" else " ")
                i += 1
    return "".join(out)


def strip_preproc_directives(stripped: str) -> str:
    """Blank preprocessor lines (and line continuations) while preserving line
    numbers."""
    out: list[str] = []
    skip_cont = False
    for line in stripped.splitlines():
        if skip_cont or line.lstrip().startswith("#"):
            skip_cont = line.rstrip().endswith("\\")
            out.append("")
        else:
            out.append(line)
    return "\n".join(out)


def _strip_angles_and_parens(expr: str) -> str:
    out: list[str] = []
    adepth = 0
    pdepth = 0
    i = 0
    n = len(expr)
    while i < n:
        ch = expr[i]
        if ch == "-" and i + 1 < n and expr[i + 1] == ">":
            if adepth == 0 and pdepth == 0:
                out.append("->")
            i += 2
            continue
        if ch == "<":
            adepth += 1
        elif ch == ">" and adepth > 0:
            adepth -= 1
        elif ch == "(" and adepth == 0:
            pdepth += 1
        elif ch == ")" and adepth == 0 and pdepth > 0:
            pdepth -= 1
        elif adepth == 0 and pdepth == 0:
            out.append(ch)
        i += 1
    return "".join(out)


def is_pseudo_const_mutable_pointer_static(stmt: str) -> bool:
    """Detect pseudo-const statics like `static T *const p = new T()` or
    `static const unique_ptr<T>`."""
    eq_pos = stmt.find("=")
    lhs = stmt[:eq_pos].strip() if eq_pos != -1 else stmt.strip()
    rhs = stmt[eq_pos + 1:].strip() if eq_pos != -1 else ""
    paren_pos = lhs.find("(")
    if paren_pos != -1:
        close_pos = lhs.rfind(")")
        if close_pos > paren_pos and FUNCTION_SUFFIX_RE.search(
            lhs[close_pos:]
        ):
            inner_paren = lhs[paren_pos: close_pos + 1]
            if not re.search(r"\bnew\b", inner_paren) and not re.search(
                r'\(\s*(?:"|[\d\'-])', inner_paren
            ):
                return False
    lhs_flat = _strip_angles_and_parens(lhs)
    if "*" in lhs_flat:
        before_star, after_star = lhs_flat.rsplit("*", 1)
        if re.search(r"\bconst\b", after_star) and not re.search(
            r"\b(?:const|constexpr)\b", before_star
        ):
            return True
        if (
            rhs and
            re.search(r"\bnew\b", rhs) and
            not re.search(r"\b(?:const|constexpr)\b", before_star)
        ):
            return True
    m_smart = SMART_PTR_CONST_RE.search(lhs)
    if m_smart and not re.match(r"^\s*const\b", m_smart.group(1)):
        return True
    return False


def find_pseudo_const_statics(rel_posix: str, text: str) -> list[str]:
    """Return errors for pseudo-const mutable-pointee static declarations."""
    stripped = strip_preproc_directives(strip_comments_and_strings(text))
    errors: list[str] = []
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
        if is_pseudo_const_mutable_pointer_static(stmt):
            lineno = stripped.count("\n", 0, match.start()) + 1
            errors.append(
                f"{rel_posix}:{lineno}: pseudo-const mutable static pointer/"
                f"wrapper forbidden ('{stmt[:80]}')"
            )
    return errors


def find_thread_id_map_evasions(rel_posix: str, text: str) -> list[str]:
    """Return errors for global/static thread-ID or thread-token lookup tables
    mimicking thread_local."""
    stripped = strip_preproc_directives(strip_comments_and_strings(text))
    errors: list[str] = []
    for lineno, line in enumerate(stripped.splitlines(), start=1):
        if THREAD_ID_MAP_RE.search(line):
            errors.append(
                f"{rel_posix}:{lineno}: std::thread::id lookup map forbidden "
                "(use explicit parameter or audited thread_local)"
            )
        elif THREAD_TOKEN_MAP_RE.search(line):
            errors.append(
                f"{rel_posix}:{lineno}: current_thread_token() lookup map "
                "forbidden (use explicit parameter or audited thread_local)"
            )
    return errors


def find_class_body_includes(rel_posix: str, text: str) -> list[str]:
    """Return errors for #include directives placed inside class or struct
    definition braces."""
    stripped = strip_comments_and_strings(text)
    raw_lines = text.splitlines()
    stripped_lines = stripped.splitlines()
    errors: list[str] = []
    brace_stack: list[str] = []
    pending_type_body = False
    template_angle = 0
    saw_template = False
    prev_tok = ""
    alignas_parens = 0
    paren_depth = 0
    for lineno, (raw, code) in enumerate(
        zip(raw_lines, stripped_lines), start=1
    ):
        if "type" in brace_stack:
            inc = INCLUDE_RE.match(raw)
            if inc:
                inc_path = inc.group("path")
                errors.append(
                    f'{rel_posix}:{lineno}: #include "{inc_path}" inside '
                    "class/struct body is forbidden"
                )
        for tok in CPP_TOKEN_RE.findall(code):
            if saw_template:
                saw_template = False
                if tok == "<":
                    template_angle = 1
                    prev_tok = tok
                    continue
            if template_angle > 0:
                if tok == "<":
                    template_angle += 1
                elif tok == ">":
                    template_angle -= 1
                prev_tok = tok
                continue
            if tok == "template":
                saw_template = True
            elif (
                tok in ("class", "struct") and
                paren_depth == 0 and
                prev_tok not in ("enum", "typename", "friend")
            ):
                pending_type_body = True
            elif tok == "{":
                if pending_type_body and paren_depth == 0:
                    brace_stack.append("type")
                    pending_type_body = False
                else:
                    brace_stack.append("other")
            elif tok == "}":
                if brace_stack:
                    brace_stack.pop()
                pending_type_body = False
            elif tok == "(":
                if pending_type_body and prev_tok in (
                    "alignas",
                    "__attribute__",
                    "__attribute",
                    "decltype",
                ):
                    alignas_parens += 1
                elif alignas_parens == 0:
                    pending_type_body = False
                paren_depth += 1
            elif tok == ")":
                if alignas_parens > 0:
                    alignas_parens -= 1
                paren_depth = max(0, paren_depth - 1)
            elif tok in (";", "=", ",") and paren_depth == 0:
                pending_type_body = False
            prev_tok = tok
    return errors
