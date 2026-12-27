#!/usr/bin/env python3
"""Unit and contract tests for sync_msvc_vcxproj.py and MSVC 4-layer project
layout."""

from __future__ import annotations

from collections import Counter
from pathlib import Path
import sys
import unittest
import xml.etree.ElementTree as ET


REPO_ROOT = Path(__file__).resolve().parents[2]
MSVC_DIR = REPO_ROOT / "msvc-full-features"
sys.path.insert(0, str(REPO_ROOT / "tools" / "agent"))

import sync_msvc_vcxproj  # noqa: E402


MSBUILD_NS = {"msb": "http://schemas.microsoft.com/developer/msbuild/2003"}
FORBIDDEN_RETIRED_TOKENS = (
    "imtui",
    "pdcurses",
    "USE_PDCURSES",
    "ncurses_def.cpp",
    "wincurse.cpp",
    "platform_headless.cpp",
    "lua_platform_disabled.cpp",
    "headless_main.cpp",
    "server_main.cpp",
)


def _extract_items(vcxproj_path: Path, tag: str) -> list[str]:
    tree = ET.parse(vcxproj_path)
    items: list[str] = []
    for elem in tree.findall(f".//msb:{tag}", MSBUILD_NS):
        inc = elem.attrib.get("Include")
        if inc:
            items.append(inc)
    return items


class SyncMsvcVcxprojTest(unittest.TestCase):
    def test_libal_and_libmz_are_synced(self):
        al_exp, mz_exp = sync_msvc_vcxproj.render_synced_vcxproj(REPO_ROOT)
        self.assertEqual(
            (MSVC_DIR / "Cataclysm-libAL-vcpkg-static.vcxproj")
            .read_bytes()
            .decode("utf-8"),
            al_exp,
        )
        self.assertEqual(
            (MSVC_DIR / "Cataclysm-libMZ-vcpkg-static.vcxproj")
            .read_bytes()
            .decode("utf-8"),
            mz_exp,
        )

    def test_all_referenced_sources_and_headers_exist(self):
        projects = (
            MSVC_DIR / "Cataclysm-libAL-vcpkg-static.vcxproj",
            MSVC_DIR / "Cataclysm-libMZ-vcpkg-static.vcxproj",
            MSVC_DIR / "Cataclysm-vcpkg-static.vcxproj",
            MSVC_DIR / "ImGui-lib-vcpkg-static.vcxproj",
            MSVC_DIR / "JsonFormatter-lib-vcpkg-static.vcxproj",
        )
        for proj in projects:
            for tag in ("ClCompile", "ClInclude"):
                for inc in _extract_items(proj, tag):
                    if "*" in inc:
                        continue
                    target = (MSVC_DIR / inc.replace("\\", "/")).resolve()
                    self.assertTrue(
                        target.exists(), f"{proj.name}: missing {inc}"
                    )

    def test_no_duplicate_cpp_across_libal_libmz_and_exe(self):
        al_cpp = set(
            _extract_items(
                MSVC_DIR / "Cataclysm-libAL-vcpkg-static.vcxproj", "ClCompile"
            )
        )
        mz_cpp = set(
            _extract_items(
                MSVC_DIR / "Cataclysm-libMZ-vcpkg-static.vcxproj", "ClCompile"
            )
        )
        exe_cpp = set(
            _extract_items(
                MSVC_DIR / "Cataclysm-vcpkg-static.vcxproj", "ClCompile"
            )
        )
        self.assertEqual(al_cpp & mz_cpp, set())
        self.assertEqual(al_cpp & exe_cpp, set())
        self.assertEqual(mz_cpp & exe_cpp, set())

    def test_retired_curses_and_imtui_stripped(self):
        for fname in (
            "Cataclysm-common.props",
            "ImGui-lib-vcpkg-static.vcxproj",
            "Cataclysm-libAL-vcpkg-static.vcxproj",
            "Cataclysm-libMZ-vcpkg-static.vcxproj",
            "Cataclysm-vcpkg-static.vcxproj",
            "Cataclysm-test-vcpkg-static.vcxproj",
            "JsonFormatter-lib-vcpkg-static.vcxproj",
        ):
            text = (MSVC_DIR / fname).read_text(encoding="utf-8")
            for tok in FORBIDDEN_RETIRED_TOKENS:
                self.assertNotIn(
                    tok, text, f"{fname} still references retired {tok}"
                )

    def test_no_duplicate_obj_names_and_balanced_split(self):
        counts: dict[str, int] = {}
        for fname in (
            "Cataclysm-libAL-vcpkg-static.vcxproj",
            "Cataclysm-libMZ-vcpkg-static.vcxproj",
        ):
            tree = ET.parse(MSVC_DIR / fname)
            obj_names: list[str] = []
            for elem in tree.findall(".//msb:ClCompile", MSBUILD_NS):
                inc = elem.attrib.get("Include")
                if not inc:
                    continue
                obj_node = elem.find("msb:ObjectFileName", MSBUILD_NS)
                if obj_node is not None and obj_node.text:
                    obj_name = obj_node.text.strip().lower()
                else:
                    stem = Path(inc.replace("\\", "/")).stem.lower()
                    obj_name = f"$(intdir){stem}.obj"
                obj_names.append(obj_name)
            dups = {k: v for k, v in Counter(obj_names).items() if v > 1}
            self.assertEqual(dups, {}, f"{fname} has duplicate obj names")
            counts[fname] = len(obj_names)
        total = sum(counts.values())
        self.assertGreater(total, 0)
        for fname, count in counts.items():
            share = count / total
            self.assertGreaterEqual(
                share, 0.35, f"{fname} share too small: {share:.2%}"
            )
            self.assertLessEqual(
                share, 0.65, f"{fname} share too large: {share:.2%}"
            )

    def test_lua_platform_sources_use_release_minspace_without_pch(self):
        mz_path = MSVC_DIR / "Cataclysm-libMZ-vcpkg-static.vcxproj"
        tree = ET.parse(mz_path)
        cond = "$(Configuration.StartsWith(Release))"
        lua_prefix = "..\\src\\scripting\\lua_platform\\"
        lua_items = 0
        for elem in tree.findall(".//msb:ItemGroup/msb:ClCompile", MSBUILD_NS):
            inc = elem.attrib.get("Include", "")
            if not inc:
                continue
            opt = elem.find("msb:Optimization", MSBUILD_NS)
            forced = elem.find("msb:ForcedIncludeFiles", MSBUILD_NS)
            pch = elem.find("msb:PrecompiledHeader", MSBUILD_NS)
            if inc.startswith(lua_prefix):
                lua_items += 1
                self.assertIsNotNone(opt, inc)
                self.assertEqual(opt.text, "MinSpace")
                self.assertEqual(opt.attrib.get("Condition"), cond)
                self.assertIsNotNone(forced, inc)
                self.assertIsNone(forced.text)
                self.assertEqual(forced.attrib.get("Condition"), cond)
                self.assertIsNotNone(pch, inc)
                self.assertEqual(pch.text, "NotUsing")
                self.assertEqual(pch.attrib.get("Condition"), cond)
            else:
                self.assertIsNone(opt, inc)
        self.assertGreater(lua_items, 0)


if __name__ == "__main__":
    unittest.main()
