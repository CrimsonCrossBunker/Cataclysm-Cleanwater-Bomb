from __future__ import annotations

from pathlib import Path
import sys
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "agent"))

from check_arch_boundaries import (  # noqa: E402
    HARD_MAX_LINES,
    LEGACY_FRONTEND_HEADERS,
    RENDER3D_MAX_LINES,
    ROOT_MONOLITH_MAX_LINES,
    SCRIPTING_LEGACY_UI_ALLOWLIST,
    SOFT_TARGET_LINES,
    check_repository,
    find_mechanical_slice_files,
)


def write_fixture(base: Path, rel: str, content: str) -> None:
    target = base / rel
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_text(content, encoding="utf-8")


class ArchBoundariesTests(unittest.TestCase):
    def test_live_repository_passes(self) -> None:
        report = check_repository(ROOT)
        self.assertEqual(report.errors, [])

    def test_upward_and_forbidden_includes_fail(self) -> None:
        with tempfile.TemporaryDirectory(prefix="ccb_arch_inc_") as tmp:
            base = Path(tmp)
            write_fixture(
                base, "src/core/bad.h", '#include "protocol/handles.h"\n'
            )
            write_fixture(
                base,
                "src/sim/bad_ui.cpp",
                '#include "cata_imgui.h"\n#include <SDL3/SDL.h>\n',
            )
            report = check_repository(base)
            self.assertGreaterEqual(len(report.errors), 3)

    def test_forbidden_globals_and_ui_calls_in_sim_checked_outside_comments(
        self,
    ) -> None:
        with tempfile.TemporaryDirectory(prefix="ccb_arch_sym_") as tmp:
            base = Path(tmp)
            write_fixture(
                base,
                "src/sim/good.cpp",
                '// Never call g->u or get_map() or query_yn("x");\nconst '
                'char *s = "get_avatar()";\n',
            )
            ok_report = check_repository(base)
            self.assertEqual(ok_report.errors, [])

            write_fixture(
                base,
                "src/sim/bad.cpp",
                'void f() { auto &m = get_map(); if (query_yn("ok")) { g-'
                '>uquit = 0; } }\n',
            )
            bad_report = check_repository(base)
            joined = "\n".join(bad_report.errors)
            self.assertIn("get_map()", joined)
            self.assertIn("query_yn()", joined)
            self.assertIn("g->", joined)

    def test_line_limits_warn_instead_of_blocking(self) -> None:
        with tempfile.TemporaryDirectory(prefix="ccb_arch_len_") as tmp:
            base = Path(tmp)
            write_fixture(
                base, "src/sim/big_sim.cpp", "// line\n" * (HARD_MAX_LINES + 1)
            )
            write_fixture(
                base,
                "src/domains/crafting/soft.cpp",
                "// line\n" * (SOFT_TARGET_LINES + 1),
            )
            report = check_repository(base, strict_target=True)
            self.assertEqual(report.errors, [])
            warn_joined = "\n".join(report.warnings)
            self.assertIn("src/sim/big_sim.cpp", warn_joined)
            self.assertIn("exceeds soft cap", warn_joined)
            self.assertIn("src/domains/crafting/soft.cpp", warn_joined)
            self.assertIn("exceeds soft target", warn_joined)

    def test_activities_layer_warns_on_line_limit_and_allows_legacy_includes(
        self,
    ) -> None:
        with tempfile.TemporaryDirectory(prefix="ccb_arch_act_") as tmp:
            base = Path(tmp)
            write_fixture(
                base, "src/activities/ok.cpp", '#include "activity_actor.h"\n'
            )
            write_fixture(
                base,
                "src/legacy_frontends/big_legacy.cpp",
                "// line\n" * (HARD_MAX_LINES + 1),
            )
            ok_report = check_repository(base)
            self.assertEqual(ok_report.errors, [])

            write_fixture(
                base,
                "src/activities/big_activity.cpp",
                "// line\n" * (HARD_MAX_LINES + 1),
            )
            warn_report = check_repository(base, strict_target=True)
            self.assertEqual(warn_report.errors, [])
            self.assertTrue(
                any(
                    "src/activities/big_activity.cpp" in w and
                    "exceeds soft cap" in w
                    for w in warn_report.warnings
                )
            )

    def test_domains_layer_warns_on_line_limits_and_forbids_ui_render_headers(
        self,
    ) -> None:
        with tempfile.TemporaryDirectory(prefix="ccb_arch_dom_") as tmp:
            base = Path(tmp)
            # Modal fallback headers are allowed in domains/ (guarded by
            # check_ui_blocking.py).
            write_fixture(
                base,
                "src/domains/crafting/ok_domain.cpp",
                '#include "uilist.h"\n#include "popup.h"\n#include '
                '"output.h"\n',
            )
            ok_report = check_repository(base, strict_target=True)
            self.assertEqual(ok_report.errors, [])

            # Line caps emit non-blocking warnings even under --strict-target.
            write_fixture(
                base,
                "src/domains/crafting/soft_limit.cpp",
                "// line\n" * (SOFT_TARGET_LINES + 1),
            )
            write_fixture(
                base,
                "src/domains/crafting/over_cap.cpp",
                "// line\n" * (HARD_MAX_LINES + 1),
            )
            warn_report = check_repository(base, strict_target=True)
            self.assertEqual(warn_report.errors, [])
            self.assertTrue(
                any(
                    "src/domains/crafting/soft_limit.cpp" in w and
                    "exceeds soft target" in w
                    for w in warn_report.warnings
                )
            )
            self.assertTrue(
                any(
                    "src/domains/crafting/over_cap.cpp" in w and
                    "exceeds soft cap" in w
                    for w in warn_report.warnings
                )
            )

            # Forbidden UI/render headers still fail hard.
            write_fixture(
                base,
                "src/domains/render/bad_ui.cpp",
                '#include "sdltiles.h"\n'
                '#include "cata_tiles.h"\n'
                '#include "cata_imgui.h"\n'
                "#include <SDL3/SDL.h>\n",
            )
            bad_report = check_repository(base)
            joined = "\n".join(bad_report.errors)
            self.assertIn("sdltiles.h", joined)
            self.assertIn("cata_tiles.h", joined)
            self.assertIn("cata_imgui.h", joined)
            self.assertIn("SDL3/SDL.h", joined)

    def test_frozen_render3d_caller_fails(self) -> None:
        with tempfile.TemporaryDirectory(prefix="ccb_arch_3d_") as tmp:
            base = Path(tmp)
            write_fixture(
                base, "src/new_caller.cpp", '#include "render3d.h"\n'
            )
            report = check_repository(base)
            self.assertTrue(any("render3d.h" in err for err in report.errors))

    def test_session_and_lower_layers_forbid_legacy_frontend_headers(
        self,
    ) -> None:
        with tempfile.TemporaryDirectory(prefix="ccb_arch_sess_") as tmp:
            base = Path(tmp)
            write_fixture(
                base, "src/session/ok.cpp", '#include "protocol/handles.h"\n'
            )
            self.assertEqual(check_repository(base).errors, [])

            for header in sorted(LEGACY_FRONTEND_HEADERS):
                write_fixture(
                    base,
                    f"src/session/bad_{header.replace('/', '_')}.cpp",
                    f'#include "{header}"\n',
                )
            write_fixture(
                base, "src/session/bad_angle.cpp", "#include <popup.h>\n"
            )
            write_fixture(
                base, "src/core/bad_angle.h", "#include <sdltiles.h>\n"
            )
            write_fixture(
                base, "src/protocol/bad_ui.h", '#include "uilist.h"\n'
            )
            write_fixture(
                base, "src/sim/bad_craft.cpp", '#include "crafting_gui.h"\n'
            )

            report = check_repository(base)
            joined = "\n".join(report.errors)
            for header in LEGACY_FRONTEND_HEADERS:
                self.assertIn(header, joined)
            self.assertIn("src/session/bad_angle.cpp", joined)
            self.assertIn("src/core/bad_angle.h", joined)
            self.assertIn("src/protocol/bad_ui.h", joined)
            self.assertIn("src/sim/bad_craft.cpp", joined)

    def test_scripting_forbids_new_legacy_frontend_headers_outside_allowlist(
        self,
    ) -> None:
        with tempfile.TemporaryDirectory(prefix="ccb_arch_scr_") as tmp:
            base = Path(tmp)
            write_fixture(
                base, "src/scripting/clean_file.cpp", "void ok() {}\n"
            )
            for rel in sorted(SCRIPTING_LEGACY_UI_ALLOWLIST):
                write_fixture(
                    base,
                    rel,
                    '#include "crafting_gui.h"\n#include <inventory_ui.h>\n',
                )
            ok_report = check_repository(base)
            self.assertEqual(ok_report.errors, [])

            write_fixture(
                base,
                "src/scripting/new_file.cpp",
                '#include "popup.h"\n#include <sdltiles.h>\n',
            )
            bad_report = check_repository(base)
            joined = "\n".join(bad_report.errors)
            self.assertIn("src/scripting/new_file.cpp", joined)
            self.assertIn("SCRIPTING_LEGACY_UI_ALLOWLIST", joined)
            self.assertIn("popup.h", joined)
            self.assertIn("sdltiles.h", joined)

    def test_root_monolith_ban_enforced_except_frozen_render3d(self) -> None:
        with tempfile.TemporaryDirectory(prefix="ccb_arch_mono_") as tmp:
            base = Path(tmp)
            write_fixture(
                base, "src/ok_root.cpp", "// line\n" * ROOT_MONOLITH_MAX_LINES
            )
            write_fixture(
                base,
                "src/render3d.cpp",
                "// line\n" * (ROOT_MONOLITH_MAX_LINES + 500),
            )
            write_fixture(
                base,
                "src/legacy_frontends/quarantined.cpp",
                "// line\n" * (ROOT_MONOLITH_MAX_LINES + 2000),
            )
            self.assertEqual(check_repository(base).errors, [])

            write_fixture(
                base,
                "src/monolith.cpp",
                "// line\n" * (ROOT_MONOLITH_MAX_LINES + 1),
            )
            report = check_repository(base)
            self.assertTrue(
                any(
                    "src/monolith.cpp" in err and "root monolith limit" in err
                    for err in report.errors
                )
            )

            write_fixture(
                base,
                "src/render3d.cpp",
                "// line\n" * (RENDER3D_MAX_LINES + 1),
            )
            freeze_report = check_repository(base)
            self.assertTrue(
                any(
                    "src/render3d.cpp" in err and "freeze limit" in err
                    for err in freeze_report.errors
                )
            )

    def test_obj_lua_path_rejected(self) -> None:
        with tempfile.TemporaryDirectory(prefix="ccb_arch_obj_") as tmp:
            bad_root = Path(tmp) / "obj-lua"
            bad_root.mkdir()
            with self.assertRaisesRegex(ValueError, "obj-lua"):
                check_repository(bad_root)

    def test_promoted_l1_domain_enforces_strict_rules(self) -> None:
        with tempfile.TemporaryDirectory(prefix="ccb_arch_l1prom_") as tmp:
            base = Path(tmp)
            write_fixture(
                base,
                "ai/refactor/l1-promoted-domains.txt",
                "core\nprotocol\nsim\nclean_dom\n",
            )
            write_fixture(
                base,
                "src/domains/clean_dom/ok.cpp",
                '#include "sim/world/world_runtime.h"\nint ok_fn() { return 1;'
                ' }\n',
            )
            self.assertEqual(
                check_repository(base, strict_target=True).errors, []
            )

            write_fixture(
                base,
                "src/domains/clean_dom/bad.cpp",
                '#include "mp_gamestate.h"\n#include "lua_platform_hooks.h"\n'
                '#include "scripting/foo.h"\n#include "uilist.h"\n'
                "void bad() { get_map(); }\n",
            )
            report = check_repository(base, strict_target=True)
            joined = "\n".join(report.errors)
            self.assertIn("mp_gamestate.h", joined)
            self.assertIn("lua_platform_hooks.h", joined)
            self.assertIn("scripting/foo.h", joined)
            self.assertIn("uilist.h", joined)
            self.assertIn("get_map()", joined)

    def test_legacy_runtime_allowlist_and_sim_threading_ban(self) -> None:
        with tempfile.TemporaryDirectory(prefix="ccb_arch_rt_") as tmp:
            base = Path(tmp)
            write_fixture(
                base,
                "ai/refactor/legacy-runtime-allowlist.txt",
                "src/domains/game/game_helpers.cpp\n",
            )
            write_fixture(
                base,
                "src/domains/game/game_helpers.cpp",
                "void ok() { legacy_runtime(); }\n",
            )
            write_fixture(
                base,
                "src/domains/items/unlisted.cpp",
                "void bad() { legacy_runtime(); }\n",
            )
            write_fixture(
                base,
                "src/sim/threaded.cpp",
                '#include <thread>\n#include "thread_pool.h"\n'
                "void bad_thread() { std::thread t; std::mutex m; }\n",
            )
            report = check_repository(base)
            joined = "\n".join(report.errors)
            self.assertNotIn("src/domains/game/game_helpers.cpp", joined)
            self.assertIn("src/domains/items/unlisted.cpp", joined)
            self.assertIn("legacy-runtime-allowlist.txt", joined)
            self.assertIn("forbidden threading header 'thread'", joined)
            self.assertIn("forbidden threading header 'thread_pool.h'", joined)
            self.assertIn("std::thread", joined)
            self.assertIn("std::mutex", joined)

    def test_structural_anti_evasion_rules_and_prompts_ratchet(self) -> None:
        with tempfile.TemporaryDirectory(prefix="ccb_arch_anti_") as tmp:
            base = Path(tmp)
            write_fixture(
                base,
                "ai/refactor/ratchet.json",
                '{"schema_version": 2, "l1_sim_prompts_calls_max": 1}\n',
            )
            write_fixture(
                base,
                "src/domains/ok/valid.h",
                "enum class Color { Red };\n"
                "template<class T>\n"
                "struct Wrapper : public Base<T> { int v = 0; };\n"
                "static const std::shared_ptr<const Wrapper<int>> kEmpty{};\n",
            )
            write_fixture(
                base,
                "src/domains/bad/bad.h",
                'class Evil {\npublic:\n#include "evil_members.h"\n};\n',
            )
            write_fixture(
                base,
                "src/domains/bad/evasion.cpp",
                "struct S { int v; };\n"
                "static S *const ptr = new S();\n"
                "static std::unordered_map<std::thread::id, int> tids;\n"
                "void f() { ccb::sim::prompts::a(); ccb::sim::prompts::b(); "
                "}\n",
            )
            report = check_repository(base, strict_target=True)
            joined = "\n".join(report.errors)
            self.assertNotIn("valid.h", joined)
            self.assertIn(
                '#include "evil_members.h" inside class/struct body is '
                'forbidden',
                joined,
            )
            self.assertIn(
                "pseudo-const mutable static pointer/wrapper forbidden", joined
            )
            self.assertIn("std::thread::id lookup map forbidden", joined)
            self.assertIn(
                "L1 ccb::sim::prompts:: reference count 2 exceeds monotonic "
                "ratchet max 1",
                joined,
            )

    def test_repo_enforces_audited_static_and_thread_local_symbol_caps(
        self,
    ) -> None:
        with tempfile.TemporaryDirectory(prefix="ccb_arch_caps_") as tmp:
            base = Path(tmp)
            write_fixture(
                base,
                "src/domains/systems/hsv_color.cpp",
                "static int ok_cache = 1;\n",
            )
            write_fixture(
                base,
                "src/session/thread_pool.cpp",
                "thread_local int tl_ok = 1;\n",
            )
            write_fixture(
                base,
                "src/domains/systems/mod_manager.cpp",
                "static int migrated = 1;\nstatic int removed = 1;\n",
            )
            write_fixture(
                base,
                "src/sim/scripting/domain_script_types.h",
                "struct NativeObjectIdentity { inline static int next = 1; "
                "};\n",
            )
            self.assertEqual(
                check_repository(base, strict_target=True).errors, []
            )

            write_fixture(
                base,
                "src/domains/systems/mod_manager.cpp",
                "static int migrated = 1;\nstatic int removed = 1;\n"
                "static int unexpected = 1;\n",
            )
            write_fixture(
                base,
                "src/sim/scripting/domain_script_types.h",
                "struct NativeObjectIdentity { inline static int next = 1; "
                "inline static int extra = 2; };\n",
            )
            write_fixture(
                base,
                "src/domains/systems/hsv_color.cpp",
                "static int ok_cache = 1;\nstatic int extra_cache = 2;\n",
            )
            write_fixture(
                base,
                "src/session/thread_pool.cpp",
                "thread_local int tl_ok = 1;\nthread_local int tl_extra = 2;"
                "\n",
            )
            write_fixture(
                base,
                "src/domains/missions/mission_util.cpp",
                "static int leftover = 1;\n",
            )
            write_fixture(
                base,
                "src/domains/vehicles/vehicle_palette.cpp",
                "static int leftover_palette = 1;\n",
            )
            write_fixture(
                base,
                "src/scripting/lua_platform/loader/mod_lifecycle.cpp",
                "static int leaked = 1;\n",
            )
            write_fixture(
                base,
                "src/scripting/lua_platform/loader/static_fb_cache.cpp",
                "static int leaked_cache = 1;\n",
            )
            report = check_repository(base, strict_target=True)
            joined = "\n".join(report.errors)
            self.assertIn(
                "mutable static count 3 exceeds audited cap 2", joined
            )
            self.assertIn(
                "mutable static count 2 exceeds audited cap 1", joined
            )
            self.assertIn(
                "mutable static count 2 exceeds audited cap 1 in "
                "'src/sim/scripting/domain_script_types.h'",
                joined,
            )
            self.assertIn(
                "thread_local count 2 exceeds audited cap 1", joined
            )
            self.assertIn(
                "src/domains/missions/mission_util.cpp:1: mutable static "
                "declaration forbidden",
                joined,
            )
            self.assertIn(
                "src/domains/vehicles/vehicle_palette.cpp:1: mutable static "
                "declaration forbidden",
                joined,
            )
            self.assertIn(
                "src/scripting/lua_platform/loader/mod_lifecycle.cpp:1: "
                "mutable static declaration forbidden",
                joined,
            )
            self.assertIn(
                "src/scripting/lua_platform/loader/static_fb_cache.cpp:1: "
                "mutable static declaration forbidden",
                joined,
            )

    def test_repo_forbids_mechanical_slice_filenames(self) -> None:
        with tempfile.TemporaryDirectory(prefix="ccb_arch_slice_") as tmp:
            base = Path(tmp)
            write_fixture(
                base,
                "src/domains/game/clean_unit.cpp",
                "int ok() { return 1; }\n",
            )
            write_fixture(
                base,
                "src/third-party/vendor_split_01.cpp",
                "int v() { return 0; }\n",
            )
            self.assertEqual(check_repository(base).errors, [])

            write_fixture(
                base,
                "src/domains/game/foo_split_bar.cpp",
                "int a() { return 1; }\n",
            )
            write_fixture(
                base, "src/domains/game/foo_hdr_types.h", "struct S {};\n"
            )
            write_fixture(
                base,
                "src/domains/game/foo_a.cpp",
                "int b() { return 2; }\n",
            )
            write_fixture(
                base,
                "tests/foo_part2.cpp",
                'TEST_CASE("t") { CHECK(true); }\n',
            )
            report = check_repository(base)
            joined = "\n".join(report.errors)
            self.assertIn("foo_split_bar.cpp: mechanical slice-style", joined)
            self.assertIn("foo_hdr_types.h: mechanical slice-style", joined)
            self.assertIn("foo_a.cpp: mechanical slice-style", joined)
            self.assertIn("foo_part2.cpp: mechanical slice-style", joined)
            self.assertNotIn("vendor_split_01.cpp", joined)

    def test_slice_scan_prunes_vendored_and_obj_lua_without_descending(
        self,
    ) -> None:
        import os
        from unittest import mock

        with tempfile.TemporaryDirectory(prefix="ccb_arch_prune_") as tmp:
            base = Path(tmp)
            write_fixture(
                base,
                "src/obj-lua/cached_split_01.cpp",
                "int a() { return 0; }\n",
            )
            write_fixture(
                base,
                "src/domains/game/obj-lua/nested_split_02.cpp",
                "int b() { return 0; }\n",
            )
            write_fixture(
                base,
                "tests/obj-lua/test_part2.cpp",
                'TEST_CASE("t") { CHECK(true); }\n',
            )
            write_fixture(
                base,
                "src/third-party/vendor_split_03.cpp",
                "int c() { return 0; }\n",
            )
            write_fixture(
                base,
                "src/domains/game/clean_unit.cpp",
                "int ok() { return 1; }\n",
            )
            visited: list[Path] = []
            real_walk = os.walk

            def tracking_walk(top: Path):
                for cur, dirnames, filenames in real_walk(top):
                    visited.append(Path(cur))
                    yield cur, dirnames, filenames

            with mock.patch("check_arch_boundaries.os.walk", tracking_walk):
                self.assertEqual(find_mechanical_slice_files(base), [])
            for cur in visited:
                self.assertNotIn("obj-lua", cur.parts)
                self.assertNotIn("third-party", cur.parts)


if __name__ == "__main__":
    unittest.main()
