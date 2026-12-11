#!/usr/bin/env python3
"""Unit tests for the changed-file <3s fast pre-commit gate."""

from __future__ import annotations

import shutil
import tempfile
import unittest
from pathlib import Path

try:
    from check_fast_gate import run_fast_gate
except ImportError:  # pragma: no cover
    from tools.agent.check_fast_gate import run_fast_gate


REPO_ROOT = Path(__file__).resolve().parents[2]


class FastGateTest(unittest.TestCase):
    def make_repo(self) -> Path:
        root = Path(tempfile.mkdtemp())
        self.addCleanup(shutil.rmtree, root)
        (root / "ai/refactor").mkdir(parents=True)
        (root / "ai/refactor/l1-promoted-domains.txt").write_text(
            "game\n", encoding="utf-8"
        )
        (root / "ai/refactor/legacy-runtime-allowlist.txt").write_text(
            "", encoding="utf-8"
        )
        return root

    def write(self, root: Path, rel: str, content: str) -> str:
        target = root / rel
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_text(content, encoding="utf-8")
        return rel

    def test_clean_modular_files_pass(self) -> None:
        root = self.make_repo()
        cpp = self.write(
            root,
            "src/domains/game/clean_unit.cpp",
            "static const int kLimit = 4;\n"
            "static int helper( int v ) {\n"
            "    if( v > 0 ) {\n"
            "        return v + kLimit;\n"
            "    }\n"
            "    return 0;\n"
            "}\n",
        )
        test = self.write(
            root,
            "tests/clean_unit_test.cpp",
            'TEST_CASE("clean") { CHECK(true); }\n',
        )
        report = run_fast_gate(root, files=[cpp, test])
        self.assertTrue(report.passed, report.errors)

    def test_rejects_src_root_addition_and_warns_on_line_caps(self) -> None:
        root = self.make_repo()
        bad_root = self.write(
            root, "src/new_monolith.cpp", "int x() { return 1; }\n"
        )
        big_test = self.write(root, "tests/big_test.cpp", "// x\n" * 601)
        big_py = self.write(root, "tools/big_tool.py", "# x\n" * 801)
        big_lua = self.write(root, "data/lua/mods/huge.lua", "-- x\n" * 2001)
        report = run_fast_gate(
            root, files=[bad_root, big_test, big_py, big_lua]
        )
        self.assertFalse(report.passed)
        err_joined = "\n".join(report.errors)
        warn_joined = "\n".join(report.warnings)
        self.assertIn("src/ root is frozen", err_joined)
        self.assertNotIn("exceeds test cap", err_joined)
        self.assertNotIn("exceeds Python cap", err_joined)
        self.assertIn("exceeds test cap 600", warn_joined)
        self.assertIn("exceeds Python cap 800", warn_joined)
        self.assertIn("exceeds Lua cap 2000", warn_joined)

        warn_only = run_fast_gate(root, files=[big_test, big_py, big_lua])
        self.assertTrue(warn_only.passed, warn_only.errors)
        self.assertEqual(len(warn_only.warnings), 3)

    def test_rejects_oversized_function_deep_nesting_ui_static_and_wall(
        self,
    ) -> None:
        root = self.make_repo()
        deep = self.write(
            root,
            "src/domains/game/bad_unit.cpp",
            '#include "uilist.h"\n'
            "static int g_mutable_counter = 0;\n"
            "void bad_fn() {\n"
            "    if( true ) {\n"
            "        if( true ) {\n"
            "            if( true ) {\n"
            "                if( true ) {\n"
            "                    if( true ) {\n"
            '                        query_yn("hi");\n'
            "                    }\n"
            "                }\n"
            "            }\n"
            "        }\n"
            "    }\n" + ("    g_mutable_counter++;\n" * 120) + "}\n",
        )
        report = run_fast_gate(root, files=[deep])
        self.assertFalse(report.passed)
        joined = "\n".join(report.errors)
        self.assertIn("cap 120", joined)
        self.assertIn("control nesting 5", joined)
        self.assertIn("blocking UI call forbidden", joined)
        self.assertIn("mutable static", joined)
        self.assertIn("must not include legacy frontend header", joined)

    def test_rejects_obj_lua(self) -> None:
        root = self.make_repo()
        self.write(root, "obj-lua/bad.cpp", "int x = 0;\n")
        with self.assertRaisesRegex(ValueError, "obj-lua"):
            run_fast_gate(root, files=["obj-lua/bad.cpp"])

    def test_rejects_pseudo_const_class_body_include_thread_map_slice_and_eoc(
        self,
    ) -> None:
        root = self.make_repo()
        pseudo_cpp = self.write(
            root,
            "src/domains/game/pseudo_static.cpp",
            "struct Foo { int x = 0; };\n"
            "static Foo *const p = new Foo();\n"
            "static const std::unique_ptr<Foo> u = std::make_unique<Foo>();\n"
            "#include <unordered_map>\n"
            "static const int ok = 1;\n",
        )
        tmap_cpp = self.write(
            root,
            "src/domains/game/tmap.cpp",
            "std::unordered_map<std::thread::id, int> by_tid;\n"
            "int lookup() { return by_tid[ccb::sim::current_thread_token()]; "
            "}\n",
        )
        cls_hdr = self.write(
            root,
            "src/domains/game/cls.h",
            'class Bad {\npublic:\n#include "bad_members.h"\n};\n',
        )
        slice_cpp = self.write(
            root,
            "src/domains/game/foo_split_01.cpp",
            "int ok() { return 1; }\n",
        )
        slice_hdr = self.write(
            root, "src/domains/game/foo_hdr_types.h", "struct HdrSlice {};\n"
        )
        slice_split = self.write(
            root,
            "src/domains/game/foo_split_types.cpp",
            "int s() { return 1; }\n",
        )
        slice_part = self.write(
            root, "tests/bar_part2.cpp", 'TEST_CASE("a") { CHECK(true); }\n'
        )
        bad_json = self.write(root, "data/json/new_item.json", "[]\n")
        bad_lua = self.write(
            root,
            "data/lua/mods/eoc_evasion.lua",
            "local function f() return H.run_eoc('EOC_X') end\n"
            "local function dlg_p_dda_0123456789ab() return true end\n"
            "local function w16b_act_abcdef012345() return true end\n"
            "local ascii_art = '__000111111234'\n",
        )
        slice_lua_eoc = self.write(
            root, "data/mods/dda/eoc_handlers_12.lua", "return {}\n"
        )
        slice_lua_wave = self.write(
            root, "data/mods/dda/dialogue_wave3_port.lua", "return {}\n"
        )
        report = run_fast_gate(
            root,
            files=[
                pseudo_cpp,
                tmap_cpp,
                cls_hdr,
                slice_cpp,
                slice_hdr,
                slice_split,
                slice_part,
                bad_json,
                bad_lua,
                slice_lua_eoc,
                slice_lua_wave,
            ],
        )
        self.assertFalse(report.passed)
        joined = "\n".join(report.errors)
        self.assertEqual(
            joined.count(
                "pseudo-const mutable static pointer/wrapper forbidden"
            ),
            2,
            joined,
        )
        self.assertIn("std::thread::id lookup map forbidden", joined)
        self.assertIn("current_thread_token() lookup map forbidden", joined)
        self.assertIn("inside class/struct body is forbidden", joined)
        self.assertEqual(joined.count("new slice-style filename"), 4, joined)
        self.assertIn(
            "adding new gameplay .json under data/json or data/mods is "
            "forbidden",
            joined,
        )
        self.assertEqual(
            joined.count(
                "new EOC handler / machine-hashed identifier pattern "
                "forbidden in Lua"
            ),
            3,
            joined,
        )
        self.assertNotIn("__000111111234", joined)
        self.assertEqual(
            joined.count(
                "new numbered EOC slice / migration wave Lua filename is "
                "forbidden"
            ),
            2,
            joined,
        )

    def test_enforces_per_file_static_and_tl_caps_and_retired_mission_util(
        self,
    ) -> None:
        from check_fast_gate import (
            AUDITED_PROCESS_STATIC_ALLOWLIST,
            AUDITED_THREAD_LOCAL_FILES,
        )

        self.assertIsInstance(AUDITED_PROCESS_STATIC_ALLOWLIST, dict)
        self.assertIsInstance(AUDITED_THREAD_LOCAL_FILES, dict)
        self.assertNotIn(
            "src/domains/missions/mission_util.cpp",
            AUDITED_PROCESS_STATIC_ALLOWLIST,
        )

        root = self.make_repo()
        hsv_ok = self.write(
            root,
            "src/domains/systems/hsv_color.cpp",
            "static int table_a = 1;\n",
        )
        pool_ok = self.write(
            root,
            "src/session/thread_pool.cpp",
            "thread_local int tl_a = 1;\n",
        )
        ok_report = run_fast_gate(root, files=[hsv_ok, pool_ok])
        self.assertTrue(ok_report.passed, ok_report.errors)

        self.write(
            root,
            "src/domains/systems/hsv_color.cpp",
            "static int table_a = 1;\nstatic int table_b = 2;\n",
        )
        self.write(
            root,
            "src/session/thread_pool.cpp",
            "thread_local int tl_a = 1;\nthread_local int tl_b = 2;\n",
        )
        mission_bad = self.write(
            root,
            "src/domains/missions/mission_util.cpp",
            "static int sneaked = 1;\n",
        )
        lifecycle_bad = self.write(
            root,
            "src/scripting/lua_platform/loader/mod_lifecycle.cpp",
            "static int leaked = 1;\n",
        )
        bad_report = run_fast_gate(
            root, files=[hsv_ok, pool_ok, mission_bad, lifecycle_bad]
        )
        self.assertFalse(bad_report.passed)
        joined = "\n".join(bad_report.errors)
        self.assertIn("mutable static count 2 exceeds audited cap 1", joined)
        self.assertIn("thread_local count 2 exceeds audited cap 1", joined)
        self.assertIn(
            "src/domains/missions/mission_util.cpp:1: mutable static "
            "declaration forbidden",
            joined,
        )
        self.assertIn(
            "src/scripting/lua_platform/loader/mod_lifecycle.cpp:1: mutable "
            "static declaration forbidden",
            joined,
        )

    def test_run_eoc_allows_1_for_1_relocation_only_and_always_rejects_hashes(
        self,
    ) -> None:
        import subprocess

        root = self.make_repo()
        subprocess.run(["git", "init", "-q"], cwd=root, check=True)
        subprocess.run(
            ["git", "config", "user.email", "t@example.com"],
            cwd=root,
            check=True,
        )
        subprocess.run(
            ["git", "config", "user.name", "Test"], cwd=root, check=True
        )
        old_lua = self.write(
            root,
            "data/mods/dda/eoc_handlers_1.lua",
            "local function f(ctx) return H.run_eoc('EOC_OLD', ctx) end\n"
            "local function dlg_p_dda_0123456789ab() return true end\n",
        )
        subprocess.run(["git", "add", "-A"], cwd=root, check=True)
        subprocess.run(
            ["git", "commit", "-q", "-m", "base"], cwd=root, check=True
        )

        # Verbatim 1-for-1 relocation of H.run_eoc('EOC_OLD', ctx) passes.
        (root / old_lua).unlink()
        self.write(
            root,
            "data/mods/dda/eoc_portal.lua",
            "local function f(ctx) return H.run_eoc('EOC_OLD', ctx) end\n",
        )
        ok_report = run_fast_gate(root, files=None, base="HEAD")
        self.assertTrue(ok_report.passed, ok_report.errors)

        # Duplicating the relocated call (2 added vs 1 removed) or adding a new
        # target fails.
        self.write(
            root,
            "data/mods/dda/eoc_portal.lua",
            "local function f(ctx) return H.run_eoc('EOC_OLD', ctx) end\n"
            "local function g(ctx) return H.run_eoc('EOC_OLD', ctx) end\n"
            "local function h(ctx) return H.run_eoc('EOC_NEW', ctx) end\n",
        )
        dup_report = run_fast_gate(root, files=None, base="HEAD")
        self.assertFalse(dup_report.passed)
        self.assertEqual(len(dup_report.errors), 2, dup_report.errors)

        # Relocating a 12-hex hash STILL fails unconditionally.
        self.write(
            root,
            "data/mods/dda/eoc_portal.lua",
            "local function dlg_p_dda_0123456789ab() return true end\n",
        )
        hash_report = run_fast_gate(root, files=None, base="HEAD")
        self.assertFalse(hash_report.passed)
        self.assertIn(
            "new EOC handler / machine-hashed identifier pattern forbidden",
            "\n".join(hash_report.errors),
        )


if __name__ == "__main__":
    unittest.main()
