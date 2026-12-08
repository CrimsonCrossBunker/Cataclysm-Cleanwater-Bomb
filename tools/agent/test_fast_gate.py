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
            "TEST_CASE(\"clean\") { CHECK(true); }\n",
        )
        report = run_fast_gate(root, files=[cpp, test])
        self.assertTrue(report.passed, report.errors)

    def test_rejects_src_root_addition_and_line_caps(self) -> None:
        root = self.make_repo()
        bad_root = self.write(root, "src/new_monolith.cpp", "int x() { return 1; }\n")
        bad_test = self.write(root, "tests/big_test.cpp", "// x\n" * 601)
        bad_py = self.write(root, "tools/big_tool.py", "# x\n" * 801)
        report = run_fast_gate(root, files=[bad_root, bad_test, bad_py])
        self.assertFalse(report.passed)
        joined = "\n".join(report.errors)
        self.assertIn("src/ root is frozen", joined)
        self.assertIn("exceeds test cap 600", joined)
        self.assertIn("exceeds Python cap 800", joined)

    def test_rejects_oversized_function_deep_nesting_ui_static_and_wall(self) -> None:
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
            "                        query_yn(\"hi\");\n"
            "                    }\n"
            "                }\n"
            "            }\n"
            "        }\n"
            "    }\n"
            + ("    g_mutable_counter++;\n" * 120)
            + "}\n",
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


if __name__ == "__main__":
    unittest.main()
