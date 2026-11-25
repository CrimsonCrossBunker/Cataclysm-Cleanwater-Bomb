from __future__ import annotations

import json
from pathlib import Path
import sys
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "agent"))

import function_metrics  # noqa: E402


def write_file(base: Path, rel: str, content: str) -> Path:
    target = base / rel
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_text(content, encoding="utf-8")
    return target


class FunctionMetricsTests(unittest.TestCase):
    def test_heuristic_measures_function_length_and_cyclomatic_complexity(self) -> None:
        with tempfile.TemporaryDirectory(prefix="ccb_fm_heur_") as tmp:
            base = Path(tmp)
            body_lines = "\n".join(f"    x += {i};" for i in range(10))
            src = write_file(
                base,
                "src/sample.cpp",
                "// if (false) { while (true) {} }\n"
                "int compute( int x ) {\n"
                "    if( x > 0 && x < 10 ) {\n"
                "        for( int i = 0; i < x; ++i ) {\n"
                "            x = ( i == 2 || i == 3 ) ? x + 1 : x;\n"
                "        }\n"
                "    }\n"
                f"{body_lines}\n"
                "    return x;\n"
                "}\n",
            )
            res = function_metrics.measure_repository(base, files=[src])
            self.assertEqual(res.mode, "heuristic")
            self.assertEqual(len(res.functions), 1)
            fn = res.functions[0]
            self.assertEqual(fn.name, "compute")
            self.assertTrue(fn.heuristic)
            self.assertGreaterEqual(fn.body_lines, 18)
            self.assertEqual(fn.cyclomatic_complexity, 6)

    def test_heuristic_item_class_methods_and_dispatch_chains(self) -> None:
        with tempfile.TemporaryDirectory(prefix="ccb_fm_t3_") as tmp:
            base = Path(tmp)
            write_file(
                base,
                "src/item.h",
                "class item {\n"
                "  public:\n"
                "    item();\n"
                "    bool is_gun() const;\n"
                "    void gun_info(int x) const;\n"
                "    int gun_recoil(int p) const;\n"
                "    float resist(int d) const;\n"
                "};\n",
            )
            write_file(
                base,
                "src/dispatch.cpp",
                "int classify( const item &it ) {\n"
                "    if( it.is_gun() ) {\n"
                "        return 1;\n"
                "    } else if( it.is_armor() ) {\n"
                "        return 2;\n"
                "    } else if( it.is_tool() ) {\n"
                "        return 3;\n"
                "    } else if( it.is_comestible() ) {\n"
                "        return 4;\n"
                "    }\n"
                "    return 0;\n"
                "}\n"
                "int short_chain( const item &it ) {\n"
                "    if( it.is_gun() ) {\n"
                "        return 1;\n"
                "    } else if( it.is_armor() ) {\n"
                "        return 2;\n"
                "    } else if( it.is_tool() ) {\n"
                "        return 3;\n"
                "    }\n"
                "    return 0;\n"
                "}\n",
            )
            res = function_metrics.measure_repository(base)
            self.assertEqual(res.mode, "heuristic")
            self.assertEqual(res.item_class.method_count, 5)
            self.assertEqual(res.item_class.ui_methods, ["gun_info"])
            self.assertEqual(res.item_class.ballistic_methods, ["gun_recoil"])
            self.assertEqual(res.item_class.armor_methods, ["resist"])
            self.assertEqual(res.item_class.forbidden_method_count, 3)
            self.assertEqual(len(res.dispatch_chains), 1)
            self.assertEqual(res.dispatch_chains[0].branches, 4)

    def test_libclang_measures_ast_functions_item_methods_and_chains(self) -> None:
        try:
            import clang.cindex as _ci  # noqa: F401
        except ImportError:
            self.skipTest("clang.cindex is not installed")

        with tempfile.TemporaryDirectory(prefix="ccb_fm_clang_") as tmp:
            base = Path(tmp)
            write_file(
                base,
                "src/item.h",
                "class item {\n"
                "  public:\n"
                "    item() = default;\n"
                "    bool is_gun() const { return false; }\n"
                "    bool is_armor() const { return false; }\n"
                "    bool is_tool() const { return false; }\n"
                "    bool is_comestible() const { return false; }\n"
                "    void basic_info() const {}\n"
                "    int gun_dispersion() const { return 0; }\n"
                "    float resist() const { return 0.0f; }\n"
                "};\n",
            )
            item_cpp = write_file(
                base,
                "src/item.cpp",
                '#include "item.h"\n'
                "int score_item( const item &it ) {\n"
                "    int total = 0;\n"
                "    if( it.is_gun() ) {\n"
                "        total += 1;\n"
                "    } else if( it.is_armor() ) {\n"
                "        total += 2;\n"
                "    } else if( it.is_tool() ) {\n"
                "        total += 3;\n"
                "    } else if( it.is_comestible() ) {\n"
                "        total += 4;\n"
                "    }\n"
                "    if( total > 0 && ( total < 10 || total == 42 ) ) {\n"
                "        return total;\n"
                "    }\n"
                "    return 0;\n"
                "}\n",
            )
            cdb_path = base / "build" / "compile_commands.json"
            cdb_path.parent.mkdir(parents=True, exist_ok=True)
            cdb_path.write_text(
                json.dumps(
                    [
                        {
                            "directory": str(base),
                            "command": f"clang++ -std=c++17 -I{base / 'src'} -c {item_cpp}",
                            "file": str(item_cpp),
                        }
                    ]
                ),
                encoding="utf-8",
            )
            res = function_metrics.measure_repository(
                base,
                compile_commands=cdb_path,
                use_cache=False,
                workers=1,
            )
            self.assertEqual(res.mode, "libclang")
            self.assertEqual(res.diagnostics_count, 0)
            score_fn = next(f for f in res.functions if f.name == "score_item")
            self.assertFalse(score_fn.heuristic)
            self.assertEqual(score_fn.body_lines, 16)
            self.assertEqual(score_fn.cyclomatic_complexity, 8)
            self.assertEqual(res.item_class.method_count, 8)
            self.assertEqual(res.item_class.ui_methods, ["basic_info"])
            self.assertEqual(res.item_class.ballistic_methods, ["gun_dispersion"])
            self.assertEqual(res.item_class.armor_methods, ["resist"])
            self.assertEqual(len(res.dispatch_chains), 1)
            self.assertEqual(res.dispatch_chains[0].branches, 4)

    def test_obj_lua_path_rejected(self) -> None:
        with tempfile.TemporaryDirectory(prefix="ccb_fm_obj_") as tmp:
            bad = Path(tmp) / "obj-lua"
            bad.mkdir()
            with self.assertRaisesRegex(ValueError, "obj-lua"):
                function_metrics.measure_repository(bad)


if __name__ == "__main__":
    unittest.main()
