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

    def test_libclang_u1_and_u4_callgraph_including_headers(self) -> None:
        try:
            import clang.cindex as _ci  # noqa: F401
        except ImportError:
            self.skipTest("clang.cindex is not installed")

        with tempfile.TemporaryDirectory(prefix="ccb_fm_callgraph_") as tmp:
            base = Path(tmp)
            write_file(
                base,
                "src/legacy_frontends/prompts.h",
                "struct ui_pod { int x = 0; };\n"
                "bool sneaky_ui_wrapper( int v );\n",
            )
            prompts_cpp = write_file(
                base,
                "src/legacy_frontends/prompts.cpp",
                '#include "legacy_frontends/prompts.h"\n'
                "bool sneaky_ui_wrapper( int v ) { return v > 0; }\n",
            )
            write_file(
                base,
                "src/sim/prompts/port.h",
                "int ask_port_choice();\n"
                "inline int prompt_internal_call() { return ask_port_choice(); }\n",
            )
            foo_h = write_file(
                base,
                "src/domains/foo.h",
                '#include "legacy_frontends/prompts.h"\n'
                "inline bool header_ui_helper( int v ) { return sneaky_ui_wrapper( v ); }\n",
            )
            bar_cpp = write_file(
                base,
                "src/domains/bar.cpp",
                '#include "domains/foo.h"\n'
                '#include "sim/prompts/port.h"\n'
                "int ok_sim_helper() { return 0; }\n"
                "int run_flow() {\n"
                "    ui_pod cfg;\n"
                "    (void)cfg;\n"
                "    bool a = sneaky_ui_wrapper( 2 );\n"
                "    bool b = header_ui_helper( 3 );\n"
                "    int c = ask_port_choice();\n"
                "    return ok_sim_helper() + ( a && b ? c : 0 );\n"
                "}\n",
            )
            cdb_path = base / "build" / "compile_commands.json"
            cdb_path.parent.mkdir(parents=True, exist_ok=True)
            cdb_path.write_text(
                json.dumps([
                    {
                        "directory": str(base),
                        "command": f"clang++ -std=c++17 -I{base / 'src'} -c {prompts_cpp}",
                        "file": str(prompts_cpp),
                    },
                    {
                        "directory": str(base),
                        "command": f"clang++ -std=c++17 -I{base / 'src'} -c {bar_cpp}",
                        "file": str(bar_cpp),
                    },
                ]),
                encoding="utf-8",
            )
            res = function_metrics.measure_repository(
                base,
                compile_commands=cdb_path,
                use_cache=True,
                workers=1,
            )
            self.assertEqual(res.mode, "libclang")
            self.assertEqual(res.diagnostics_count, 0)
            u1_pairs = {(c["path"], c["callee"]) for c in res.u1_calls}
            self.assertIn(("src/domains/foo.h", "sneaky_ui_wrapper"), u1_pairs)
            self.assertIn(("src/domains/bar.cpp", "sneaky_ui_wrapper"), u1_pairs)
            self.assertEqual(len(res.u1_calls), 2)
            # Negative: POD ui_pod ctor and SIM helper ok_sim_helper must not appear.
            self.assertFalse(any("ui_pod" in c["callee"] for c in res.u1_calls))
            self.assertFalse(any("ok_sim_helper" in c["callee"] for c in res.u1_calls))

            # U4 catches ask_port_choice from bar.cpp, ignores calls inside src/sim/prompts/.
            u4_paths = [(c["path"], c["callee"]) for c in res.u4_calls]
            self.assertEqual(u4_paths, [("src/domains/bar.cpp", "ask_port_choice")])

            # --files fast subset on foo.h uses warm cache / targeted TU.
            res_hdr = function_metrics.measure_repository(
                base,
                compile_commands=cdb_path,
                files=[foo_h],
                use_cache=True,
                workers=1,
            )
            self.assertEqual(
                [(c["path"], c["callee"]) for c in res_hdr.u1_calls],
                [("src/domains/foo.h", "sneaky_ui_wrapper")],
            )

    def test_libclang_nature_based_u4_u5_v1_port_discovery(self) -> None:
        try:
            import clang.cindex as _ci  # noqa: F401
        except ImportError:
            self.skipTest("clang.cindex is not installed")

        with tempfile.TemporaryDirectory(prefix="ccb_fm_v22_ports_") as tmp:
            base = Path(tmp)
            # 1) Sneaky frontend-registered port placed outside src/sim/prompts/ -> fail-closed U5.
            write_file(
                base,
                "src/sim/custom_dir/sneaky_port.h",
                "class ISneakyPort { public: virtual ~ISneakyPort() = default; virtual int do_work() = 0; };\n"
                "void register_sneaky_port( ISneakyPort *p );\n"
                "int sneaky_do_work();\n",
            )
            sneaky_cpp = write_file(
                base,
                "src/sim/custom_dir/sneaky_port.cpp",
                '#include "sim/custom_dir/sneaky_port.h"\n'
                "static ISneakyPort *g_p = nullptr;\n"
                "void register_sneaky_port( ISneakyPort *p ) { g_p = p; }\n"
                "int sneaky_do_work() { return g_p ? g_p->do_work() : 0; }\n",
            )
            # 2) Passive viewport presentation port -> V1 (except show_crash_error_dialog -> U4).
            write_file(
                base,
                "src/sim/session/viewport_presentation_port.h",
                "class IViewportPresentationPort { public: virtual ~IViewportPresentationPort() = default; virtual void refresh_display() = 0; };\n"
                "void register_viewport_presentation_port( IViewportPresentationPort *p );\n"
                "void refresh_display();\n"
                "bool show_crash_error_dialog();\n",
            )
            vp_cpp = write_file(
                base,
                "src/sim/session/viewport_presentation_port.cpp",
                '#include "sim/session/viewport_presentation_port.h"\n'
                "static IViewportPresentationPort *g_vp = nullptr;\n"
                "void register_viewport_presentation_port( IViewportPresentationPort *p ) { g_vp = p; }\n"
                "void refresh_display() { if( g_vp ) { g_vp->refresh_display(); } }\n"
                "bool show_crash_error_dialog() { return false; }\n",
            )
            # 3) Prompt port with interactive prompt (U4) + non-UI reverse helper (U5).
            write_file(
                base,
                "src/sim/prompts/inventory_prompt_port.h",
                "bool ask_inventory_yn();\n"
                "int reserved_spell_invlets();\n",
            )
            # 4) Legacy frontend inherits & registers both ports.
            lf_impl = write_file(
                base,
                "src/legacy_frontends/impl.cpp",
                '#include "sim/custom_dir/sneaky_port.h"\n'
                '#include "sim/session/viewport_presentation_port.h"\n'
                "class LegacySneaky final : public ISneakyPort { int do_work() override { return 1; } };\n"
                "class LegacyVp final : public IViewportPresentationPort { void refresh_display() override {} };\n"
                "void wire_ports() {\n"
                "    static LegacySneaky s;\n"
                "    static LegacyVp v;\n"
                "    register_sneaky_port( &s );\n"
                "    register_viewport_presentation_port( &v );\n"
                "}\n",
            )
            # 5) SIM caller calls all of them.
            sim_caller = write_file(
                base,
                "src/domains/game_rule.cpp",
                '#include "sim/custom_dir/sneaky_port.h"\n'
                '#include "sim/session/viewport_presentation_port.h"\n'
                '#include "sim/prompts/inventory_prompt_port.h"\n'
                "int run_rule() {\n"
                "    refresh_display();\n"
                "    int a = sneaky_do_work();\n"
                "    int b = reserved_spell_invlets();\n"
                "    bool c = ask_inventory_yn();\n"
                "    bool d = show_crash_error_dialog();\n"
                "    return a + b + ( c && d ? 1 : 0 );\n"
                "}\n",
            )
            cdb_path = base / "build" / "compile_commands.json"
            cdb_path.parent.mkdir(parents=True, exist_ok=True)
            cdb_path.write_text(
                json.dumps([
                    {
                        "directory": str(base),
                        "command": f"clang++ -std=c++17 -I{base / 'src'} -c {src_p}",
                        "file": str(src_p),
                    }
                    for src_p in (lf_impl, sneaky_cpp, vp_cpp, sim_caller)
                ]),
                encoding="utf-8",
            )
            res = function_metrics.measure_repository(
                base,
                compile_commands=cdb_path,
                use_cache=False,
                workers=1,
            )
            self.assertEqual(res.mode, "libclang")
            self.assertIn("src/sim/custom_dir/sneaky_port.h", res.lf_registered_sim_headers)
            self.assertIn("src/sim/session/viewport_presentation_port.h", res.lf_registered_sim_headers)
            # Internal dispatch files (sneaky_port.cpp / viewport_presentation_port.cpp) must not self-count.
            self.assertEqual(
                sorted((c["path"], c["callee"]) for c in res.u4_calls),
                [
                    ("src/domains/game_rule.cpp", "ask_inventory_yn"),
                    ("src/domains/game_rule.cpp", "show_crash_error_dialog"),
                ],
            )
            self.assertEqual(
                sorted((c["path"], c["callee"]) for c in res.u5_calls),
                [
                    ("src/domains/game_rule.cpp", "reserved_spell_invlets"),
                    ("src/domains/game_rule.cpp", "sneaky_do_work"),
                ],
            )
            self.assertEqual(
                sorted((c["path"], c["callee"]) for c in res.v1_calls),
                [("src/domains/game_rule.cpp", "refresh_display")],
            )

    def test_obj_lua_path_rejected(self) -> None:
        with tempfile.TemporaryDirectory(prefix="ccb_fm_obj_") as tmp:
            bad = Path(tmp) / "obj-lua"
            bad.mkdir()
            with self.assertRaisesRegex(ValueError, "obj-lua"):
                function_metrics.measure_repository(bad)


if __name__ == "__main__":
    unittest.main()
