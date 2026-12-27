#!/usr/bin/env python3
"""Synchronize MSVC libAL and libMZ vcxproj lists with 4-layer CMake layout."""

from __future__ import annotations

import argparse
from collections import Counter
from pathlib import Path
import re
import sys

try:
    from check_arch_boundaries import ensure_no_obj_lua
except ImportError:  # pragma: no cover
    from tools.agent.check_arch_boundaries import ensure_no_obj_lua


REPO_ROOT = Path(__file__).resolve().parents[2]
MSVC_DIR = REPO_ROOT / "msvc-full-features"
LIBAL_PATH = MSVC_DIR / "Cataclysm-libAL-vcpkg-static.vcxproj"
LIBMZ_PATH = MSVC_DIR / "Cataclysm-libMZ-vcpkg-static.vcxproj"

LIBAL_NON_DOMAIN_DIRS = ("core", "protocol", "sim", "activities")
LIBMZ_DOMAIN_SUBDIRS = frozenset({"vehicles", "worldgen"})
LIBMZ_LAYER_DIRS = ("scripting", "session", "legacy_frontends")

LIBAL_EXCLUDED_CPP = frozenset({"src/domains/systems/messages.cpp"})
LIBAL_EXCLUDED_HDR = frozenset({"src/domains/systems/messages.h"})
LIBMZ_EXCLUDED_CPP = frozenset(
    {
        "src/scripting/lua_platform/lua_platform_disabled.cpp",
        "src/session/headless_main.cpp",
        "src/session/server_main.cpp",
        "src/legacy_frontends/curses/ncurses_def.cpp",
        "src/legacy_frontends/curses/wincurse.cpp",
        "src/legacy_frontends/curses/platform_headless.cpp",
    }
)

RE_LIBAL_GROUP = re.compile(
    r"(?P<nl>\r?\n)  <ItemGroup>\s*\r?\n\s*<ClCompile Include="
    r"\"\.\.\\src\\[^\n]*cata_allocator_c\.c\"[\s\S]*?  </ItemGroup>",
    re.MULTILINE,
)
RE_LIBMZ_INCLUDES_GROUP = re.compile(
    r"  <ItemGroup>\s*\r?\n\s*<ClInclude Include=[\s\S]*?  </ItemGroup>"
    r"\s*\r?\n\s*<ItemGroup>\s*\r?\n\s*<ClCompile Include=[\s\S]*?"
    r"  </ItemGroup>",
    re.MULTILINE,
)
RE_LIBMZ_ITEMDEF = re.compile(
    r"(  <ItemDefinitionGroup>\s*\r?\n\s*<ClCompile>\s*\r?\n)",
    re.MULTILINE,
)
LEGACY_INC_LINE = (
    "      <AdditionalIncludeDirectories>"
    "$(MSBuildThisFileDirectory)..\\src\\legacy_frontends;"
    "%(AdditionalIncludeDirectories)</AdditionalIncludeDirectories>"
)
LUA_PLATFORM_PREFIX = "src/scripting/lua_platform/"
LUA_RELEASE_COND = "$(Configuration.StartsWith(Release))"
LUA_PLATFORM_RELEASE_LINES = (
    f'      <Optimization Condition="{LUA_RELEASE_COND}">'
    "MinSpace</Optimization>",
    f'      <ForcedIncludeFiles Condition="{LUA_RELEASE_COND}" />',
    f'      <PrecompiledHeader Condition="{LUA_RELEASE_COND}">'
    "NotUsing</PrecompiledHeader>",
)


def _walk_files(
    root: Path, subdirs: tuple[str, ...], suffixes: frozenset[str]
) -> list[str]:
    found: list[str] = []
    for sub in subdirs:
        base = root / "src" / sub
        if not base.exists():
            continue
        for p in base.rglob("*"):
            if "obj-lua" in p.parts:
                ensure_no_obj_lua(p)
            if p.is_file() and p.suffix in suffixes:
                rel = p.relative_to(root).as_posix()
                found.append(rel)
    return sorted(set(found))


def _partition_domain_subdirs(
    root: Path,
) -> tuple[tuple[str, ...], tuple[str, ...]]:
    domains_dir = root / "src" / "domains"
    if not domains_dir.is_dir():
        return (), ()
    libal_domains: list[str] = []
    libmz_domains: list[str] = []
    for child in sorted(domains_dir.iterdir()):
        if not child.is_dir():
            continue
        if "obj-lua" in child.parts:
            ensure_no_obj_lua(child)
        rel = f"domains/{child.name}"
        if child.name in LIBMZ_DOMAIN_SUBDIRS:
            libmz_domains.append(rel)
        else:
            libal_domains.append(rel)
    return tuple(libal_domains), tuple(libmz_domains)


def collect_msvc_inventory(root: Path) -> dict[str, list[str]]:
    """Collect balanced non-CURSES libAL and libMZ file lists."""
    libal_domains, libmz_domains = _partition_domain_subdirs(root)
    libal_dirs = (*LIBAL_NON_DOMAIN_DIRS, *libal_domains)
    libmz_dirs = (*libmz_domains, *LIBMZ_LAYER_DIRS)

    libal_cpp = [
        p
        for p in _walk_files(root, libal_dirs, frozenset({".cpp"}))
        if p not in LIBAL_EXCLUDED_CPP
    ]
    if (root / "src/version.cpp").is_file():
        libal_cpp.append("src/version.cpp")
    libal_cpp = sorted(set(libal_cpp))

    libal_lua_c = _walk_files(root, ("lua",), frozenset({".c"}))
    libal_c = (
        ["src/core/cata_allocator_c.c"]
        if (root / "src/core/cata_allocator_c.c").is_file()
        else []
    )

    libal_hdr = [
        p
        for p in _walk_files(
            root, (*libal_dirs, "lua", "sol"), frozenset({".h", ".hpp"})
        )
        if p not in LIBAL_EXCLUDED_HDR
    ]
    if (root / "src/item.h").is_file():
        libal_hdr.append("src/item.h")
    libal_hdr = sorted(set(libal_hdr))

    libmz_cpp = [
        p
        for p in _walk_files(root, libmz_dirs, frozenset({".cpp"}))
        if p not in LIBMZ_EXCLUDED_CPP
    ]
    libmz_hdr = _walk_files(root, libmz_dirs, frozenset({".h", ".hpp"}))

    return {
        "libal_c": libal_c,
        "libal_lua_c": libal_lua_c,
        "libal_cpp": libal_cpp,
        "libal_hdr": libal_hdr,
        "libmz_cpp": libmz_cpp,
        "libmz_hdr": libmz_hdr,
    }


def _win_rel(rel_posix: str) -> str:
    return "..\\" + rel_posix.replace("/", "\\")


def _flat_obj_name(rel_posix: str) -> str:
    inner = rel_posix[4:] if rel_posix.startswith("src/") else rel_posix
    return Path(inner).with_suffix("").as_posix().replace("/", "_") + ".obj"


def _duplicate_stems(sources: list[str]) -> frozenset[str]:
    counts = Counter(Path(src).stem.lower() for src in sources)
    return frozenset(stem for stem, count in counts.items() if count > 1)


def _obj_override_line(
    rel_posix: str, dup_stems: frozenset[str]
) -> str | None:
    if Path(rel_posix).stem.lower() not in dup_stems:
        return None
    obj_name = _flat_obj_name(rel_posix)
    return f"      <ObjectFileName>$(IntDir){obj_name}</ObjectFileName>"


def _render_libal_groups(inv: dict[str, list[str]], nl: str) -> str:
    dup_stems = _duplicate_stems(
        inv["libal_c"] + inv["libal_lua_c"] + inv["libal_cpp"]
    )
    lines: list[str] = ["  <ItemGroup>"]
    for hdr in inv["libal_hdr"]:
        lines.append(f'    <ClInclude Include="{_win_rel(hdr)}" />')
    lines.append("  </ItemGroup>")
    lines.append("  <ItemGroup>")
    for c_src in inv["libal_c"]:
        lines.append(f'    <ClCompile Include="{_win_rel(c_src)}">')
        lines.append("      <ForcedIncludeFiles />")
        lines.append("      <PrecompiledHeader>NotUsing</PrecompiledHeader>")
        obj_line = _obj_override_line(c_src, dup_stems)
        if obj_line is not None:
            lines.append(obj_line)
        lines.append("    </ClCompile>")
    for lua_c in inv["libal_lua_c"]:
        lines.append(f'    <ClCompile Include="{_win_rel(lua_c)}">')
        lines.append("      <ForcedIncludeFiles />")
        lines.append("      <PrecompiledHeader>NotUsing</PrecompiledHeader>")
        lines.append("      <WarningLevel>TurnOffAllWarnings</WarningLevel>")
        lines.append("      <CompileAs>CompileAsC</CompileAs>")
        lines.append(
            "      <PreprocessorDefinitions>LUA_BUILD_AS_DLL;"
            "%(PreprocessorDefinitions)</PreprocessorDefinitions>"
        )
        obj_line = _obj_override_line(lua_c, dup_stems)
        if obj_line is not None:
            lines.append(obj_line)
        lines.append("    </ClCompile>")
    for cpp in inv["libal_cpp"]:
        obj_line = _obj_override_line(cpp, dup_stems)
        if obj_line is None:
            lines.append(f'    <ClCompile Include="{_win_rel(cpp)}" />')
        else:
            lines.append(f'    <ClCompile Include="{_win_rel(cpp)}">')
            lines.append(obj_line)
            lines.append("    </ClCompile>")
    lines.append("  </ItemGroup>")
    return nl.join(lines)


def _render_libmz_groups(inv: dict[str, list[str]], nl: str) -> str:
    dup_stems = _duplicate_stems(inv["libmz_cpp"])
    lines: list[str] = ["  <ItemGroup>"]
    for hdr in inv["libmz_hdr"]:
        lines.append(f'    <ClInclude Include="{_win_rel(hdr)}" />')
    lines.append("  </ItemGroup>")
    lines.append("  <ItemGroup>")
    for cpp in inv["libmz_cpp"]:
        extra_lines: list[str] = []
        if cpp.startswith(LUA_PLATFORM_PREFIX):
            extra_lines.extend(LUA_PLATFORM_RELEASE_LINES)
        obj_line = _obj_override_line(cpp, dup_stems)
        if obj_line is not None:
            extra_lines.append(obj_line)
        if not extra_lines:
            lines.append(f'    <ClCompile Include="{_win_rel(cpp)}" />')
        else:
            lines.append(f'    <ClCompile Include="{_win_rel(cpp)}">')
            lines.extend(extra_lines)
            lines.append("    </ClCompile>")
    lines.append("  </ItemGroup>")
    return nl.join(lines)


def render_synced_vcxproj(root: Path) -> tuple[str, str]:
    """Return expected contents of (libAL, libMZ) vcxproj files."""
    ensure_no_obj_lua(root)
    inv = collect_msvc_inventory(root)

    al_bytes = LIBAL_PATH.read_bytes()
    al_bom = "\ufeff" if al_bytes.startswith(b"\xef\xbb\xbf") else ""
    al_raw = al_bytes.decode("utf-8-sig")
    al_nl = "\r\n" if "\r\n" in al_raw else "\n"
    al_group_pattern = re.compile(
        r"  <ItemGroup>(?:\s*\r?\n\s*<ClInclude Include=[\s\S]*?"
        r"</ItemGroup>\s*\r?\n\s*<ItemGroup>)?\s*\r?\n\s*<ClCompile "
        r"Include=\"\.\.\\src\\[^\n]*cata_allocator_c\.c\"[\s\S]*?"
        r"  </ItemGroup>",
        re.MULTILINE,
    )
    if not al_group_pattern.search(al_raw):
        raise RuntimeError(
            "Could not locate source ItemGroup in "
            "Cataclysm-libAL-vcpkg-static.vcxproj"
        )
    al_out = al_group_pattern.sub(
        lambda _: _render_libal_groups(inv, al_nl), al_raw, count=1
    )

    mz_bytes = LIBMZ_PATH.read_bytes()
    mz_bom = "\ufeff" if mz_bytes.startswith(b"\xef\xbb\xbf") else ""
    mz_raw = mz_bytes.decode("utf-8-sig")
    mz_nl = "\r\n" if "\r\n" in mz_raw else "\n"
    if "$(MSBuildThisFileDirectory)..\\src\\legacy_frontends" not in mz_raw:
        if not RE_LIBMZ_ITEMDEF.search(mz_raw):
            raise RuntimeError(
                "Could not locate ItemDefinitionGroup in "
                "Cataclysm-libMZ-vcpkg-static.vcxproj"
            )
        mz_raw = RE_LIBMZ_ITEMDEF.sub(
            lambda m: m.group(1) + LEGACY_INC_LINE + mz_nl, mz_raw, count=1
        )
    if not RE_LIBMZ_INCLUDES_GROUP.search(mz_raw):
        raise RuntimeError(
            "Could not locate source ItemGroup in "
            "Cataclysm-libMZ-vcpkg-static.vcxproj"
        )
    mz_out = RE_LIBMZ_INCLUDES_GROUP.sub(
        lambda _: _render_libmz_groups(inv, mz_nl), mz_raw, count=1
    )
    return al_bom + al_out, mz_bom + mz_out


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument(
        "--write", action="store_true", help="Write synced vcxproj files"
    )
    mode.add_argument(
        "--check",
        action="store_true",
        help="Verify vcxproj files are up to date",
    )
    args = parser.parse_args()

    al_expected, mz_expected = render_synced_vcxproj(REPO_ROOT)
    al_actual = LIBAL_PATH.read_bytes().decode("utf-8")
    mz_actual = LIBMZ_PATH.read_bytes().decode("utf-8")

    if args.write:
        LIBAL_PATH.write_bytes(al_expected.encode("utf-8"))
        LIBMZ_PATH.write_bytes(mz_expected.encode("utf-8"))
        print(
            "Synced Cataclysm-libAL-vcpkg-static.vcxproj and "
            "Cataclysm-libMZ-vcpkg-static.vcxproj"
        )
        return 0

    diffs: list[str] = []
    if al_actual != al_expected:
        diffs.append(str(LIBAL_PATH.relative_to(REPO_ROOT)))
    if mz_actual != mz_expected:
        diffs.append(str(LIBMZ_PATH.relative_to(REPO_ROOT)))
    if diffs:
        for path in diffs:
            print(f"OUT OF SYNC: {path}", file=sys.stderr)
        return 1
    print("MSVC libAL and libMZ vcxproj files match 4-layer CMake layout")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
