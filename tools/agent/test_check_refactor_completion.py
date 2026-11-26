from __future__ import annotations

import json
from pathlib import Path
import sys
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "agent"))

import check_refactor_completion as crc  # noqa: E402


def write_file(base: Path, rel: str, content: str) -> Path:
    target = base / rel
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_text(content, encoding="utf-8")
    return target


def make_clean_repo(base: Path) -> None:
    write_file(base, "src/core/ok.h", "#pragma once\nint ok_fn();\n")
    write_file(base, "src/core/ok.cpp", '#include "core/ok.h"\nint ok_fn() { return 1; }\n')
    write_file(base, "src/player_control.h", "class player_control_registry {};\n")
    write_file(
        base,
        "src/sim/move_sys.cpp",
        "struct MovementSystem { static void execute() {} };\n"
        "void MovementSystem::execute() {}\n",
    )
    write_file(
        base,
        "src/CMakeLists.txt",
        "add_library(ccb_sim STATIC sim/move_sys.cpp domains/d.cpp activities/a.cpp)\n"
        "add_executable(ccb_headless main.cpp)\n",
    )
    write_file(base, "src/domains/d/d.cpp", "int d_fn() { return 0; }\n")
    write_file(base, "src/activities/a.cpp", "int a_fn() { return 0; }\n")
    write_file(base, "src/item.h", "class item {\n  public:\n    int id() const;\n};\n")
    write_file(
        base,
        "ai/refactor/l1-promoted-domains.txt",
        "core\nprotocol\nsim\nd\nactivities\n",
    )
    write_file(base, "ai/refactor/exemptions.yml", "schema_version: 1\nexemptions: []\n")
    write_file(
        base,
        "ai/refactor/include-cleaner-protected.yml",
        "schema_version: 1\npreserve_conditional_blocks: true\n"
        "protected_macros: [TILES, SDL_SOUND, _WIN32, __ANDROID__, LOCALIZE]\n"
        "protected_headers: [debug.h]\n",
    )
    write_file(base, "tools/agent/check_include_hygiene.py", "# stub\n")
    write_file(
        base,
        "data/lua/reference/ccb_platform_api_v1.json",
        json.dumps({"lua_luals": {"class_count": 1387, "function_count": 1804}}),
    )
    write_file(
        base,
        "ai/ui-blocking-budget.json",
        json.dumps({"schema_version": 1, "require_global_hooks": False, "files": {}}),
    )


class RefactorCompletionRegexTests(unittest.TestCase):
    def test_g1_patterns_positive_and_negative(self) -> None:
        pos = "g->u; get_map(); reality_bubble(); get_avatar(); get_player_character(); get_player_view(); overmap_buffer;"
        neg = "cfg->u; my_get_map(); other_reality_bubble(); get_avatar_id(); get_player_character_x(); get_player_view_y(); overmap_buffers;"
        for name, pat in crc.G1_PATTERNS.items():
            self.assertTrue(pat.search(pos), f"G1 {name} failed positive")
            self.assertIsNone(pat.search(neg), f"G1 {name} matched negative")

    def test_g2_patterns_positive_and_negative(self) -> None:
        pos = " ".join(
            f"{fn}();"
            for fn in (
                "get_creature_tracker", "get_talker_for", "get_event_bus",
                "get_weather", "get_timed_events", "get_globals",
                "get_item_wakeups", "get_stats", "get_achievements",
                "get_scent", "get_memorial", "get_scenario",
            )
        )
        neg = " ".join(
            f"my_{fn}();"
            for fn in (
                "get_creature_tracker", "get_talker_for", "get_event_bus",
                "get_weather", "get_timed_events", "get_globals",
                "get_item_wakeups", "get_stats", "get_achievements",
                "get_scent", "get_memorial", "get_scenario",
            )
        )
        for name, pat in crc.G2_PATTERNS.items():
            self.assertTrue(pat.search(pos), f"G2 {name} failed positive")
            self.assertIsNone(pat.search(neg), f"G2 {name} matched negative")

    def test_g3_include_positive_and_negative(self) -> None:
        self.assertIsNotNone(crc.G3_INCLUDE_RE.search('#include "game.h"\n'))
        self.assertIsNotNone(crc.G3_INCLUDE_RE.search('#include "legacy_frontends/avatar.h"\n'))
        self.assertIsNone(crc.G3_INCLUDE_RE.search('#include "game_constants.h"\n'))
        self.assertIsNone(crc.G3_INCLUDE_RE.search('#include "avatar_fwd.h"\n'))

    def test_g4_patterns_positive_and_negative(self) -> None:
        pos = (
            "calendar::turn; MAPBUFFER; world_generator; active_world; "
            "zone_manager::get_manager(); mission::find(1); get_options(); "
            "add_msg(\"hi\"); Messages::size(); rng(1, 2); one_in(3);"
        )
        neg = (
            "calendar::turn_zero; MAPBUFFER_TEST; world_generator_v2; active_world_id; "
            "zone_manager::get_manager_ptr(); mission::create(); get_options_map(); "
            "add_msg_if_player(); MyMessages::size(); rt.rng(1, 2); obj->one_in(3);"
        )
        for name, pat in crc.G4_PATTERNS.items():
            self.assertTrue(pat.search(pos), f"G4 {name} failed positive")
            self.assertIsNone(pat.search(neg), f"G4 {name} matched negative")

    def test_u1_u2_t1_t2_d1_d2_d3_patterns(self) -> None:
        # U1
        self.assertEqual(len(crc.U1_RE.findall('query_yn("a"); uilist m; popup("x");')), 3)
        self.assertEqual(len(crc.U1_RE.findall('my_query_yn("a"); uilist_helper m; my_popup("x");')), 0)
        # U2
        self.assertEqual(len(crc.U2_RE.findall("try_headless_confirm_yn(); has_active_ui_prompt_hook();")), 2)
        self.assertEqual(len(crc.U2_RE.findall("not_try_headless(); ui_prompt_hook_v2();")), 0)
        # T1
        self.assertEqual(len(crc.T1_RE.findall("is_avatar(); as_avatar();")), 2)
        self.assertEqual(len(crc.T1_RE.findall("is_avatar_like(); as_avatar_id();")), 0)
        # T2
        self.assertEqual(len(crc.T2_RE.findall("is_npc(); dynamic_cast<npc*>(p);")), 2)
        self.assertEqual(len(crc.T2_RE.findall("is_npc_ally(); static_cast<npc*>(p);")), 0)
        # D1
        self.assertEqual(len(crc.D1_RE.findall("activity_handlers::finish_eat();")), 1)
        self.assertEqual(len(crc.D1_RE.findall("activity_handlers_v2::finish_eat();")), 0)
        # D2
        self.assertEqual(len(crc.D2_RE.findall("queued_eocs q; effect_on_conditions::process_reactivate();")), 2)
        self.assertEqual(len(crc.D2_RE.findall("effect_on_conditions::get_all();")), 0)
        # D3
        self.assertIsNotNone(crc.D3_MP_DYNAMIC_CAST_RE.search("dynamic_cast<const bash_activity_actor*>(a)"))
        self.assertIsNone(crc.D3_MP_DYNAMIC_CAST_RE.search("static_cast<const bash_activity_actor*>(a)"))
        self.assertIsNotNone(crc.D3_MP_YOU_SUB_RE.search('out.replace(p, n, "You");'))
        self.assertIsNone(crc.D3_MP_YOU_SUB_RE.search('out.replace(p, n, "Actor");'))
        self.assertIsNotNone(crc.D3_IS_REMOTE_PLAYER_RE.search("if (is_remote_player(who))"))
        self.assertIsNone(crc.D3_IS_REMOTE_PLAYER_RE.search("if (is_remote_player_ready(who))"))
        # U3
        self.assertIsNotNone(crc.U3_CATACURSES_RE.search("catacurses::window w;"))
        self.assertIsNone(crc.U3_CATACURSES_RE.search("my_catacurses::window w;"))
        # D4 & D5
        self.assertIsNotNone(crc.D4_MOVE_LOGIC_RE.search("int c = move_cost(p);"))
        self.assertIsNone(crc.D4_MOVE_LOGIC_RE.search("int c = decide_goal(p);"))
        self.assertIsNotNone(crc.D5_SESSION_CTRL_RE.search("ccb::sim::session_controller sc;"))
        self.assertIsNone(crc.D5_SESSION_CTRL_RE.search("player_control_registry pcr;"))
        self.assertIsNotNone(crc.D5_ENTITY_HANDLE_RE.search("entity_handle h;"))
        self.assertIsNone(crc.D5_ENTITY_HANDLE_RE.search("character_id h;"))


class RefactorCompletionIntegrationTests(unittest.TestCase):
    def test_clean_repo_passes_final_and_comments_are_ignored(self) -> None:
        with tempfile.TemporaryDirectory(prefix="ccb_crc_clean_") as tmp:
            base = Path(tmp)
            make_clean_repo(base)
            # Comments/strings containing forbidden tokens must NOT trigger.
            write_file(
                base,
                "src/sim/commented.cpp",
                '// g->u get_map() query_yn("x") is_avatar() activity_handlers::x\n'
                'const char *s = "calendar::turn MAPBUFFER add_msg()";\n',
            )
            # third-party and obj-lua exclusions (obj-lua is skipped/rejected if root).
            write_file(base, "src/third-party/vendor.cpp", "g->u; get_map();\n")
            snap = crc.collect_metrics(base, workers=1, run_slow_meta=False)
            rep = crc.evaluate_report(snap, {}, mode="final", phase=7)
            self.assertTrue(rep["passed"], msg=rep)

    def test_wp_ratchet_detects_regression_and_reports_top_offenders(self) -> None:
        with tempfile.TemporaryDirectory(prefix="ccb_crc_reg_") as tmp:
            base = Path(tmp)
            make_clean_repo(base)
            snap0 = crc.collect_metrics(base, workers=1, run_slow_meta=False)
            ratchet = {"schema_version": 1, "baseline": snap0, "last": snap0}

            # Introduce G1 + D1 regressions.
            write_file(
                base,
                "src/sim/bad.cpp",
                "void bad() { g->uquit = 0; get_map(); activity_handlers::old_fn(); }\n",
            )
            snap1 = crc.collect_metrics(base, workers=1, run_slow_meta=False)
            rep = crc.evaluate_report(snap1, ratchet, mode="wp")
            self.assertFalse(rep["passed"])
            g1_eval = next(e for e in rep["evaluations"] if e["id"] == "G1")
            self.assertFalse(g1_eval["passed"])
            self.assertEqual(g1_eval["current"], 2)
            self.assertEqual(g1_eval["offenders"][0]["file"], "src/sim/bad.cpp")

    def test_obj_lua_rejected(self) -> None:
        with tempfile.TemporaryDirectory(prefix="ccb_crc_obj_") as tmp:
            bad = Path(tmp) / "obj-lua"
            bad.mkdir()
            with self.assertRaisesRegex(ValueError, "obj-lua"):
                crc.collect_metrics(bad, workers=1, run_slow_meta=False)

    def test_s3_exemptions_and_phase_gates(self) -> None:
        with tempfile.TemporaryDirectory(prefix="ccb_crc_ph_") as tmp:
            base = Path(tmp)
            make_clean_repo(base)
            # Big root header > 800 lines fails S3 unless exempted (like json.h).
            write_file(base, "src/big.h", "// line\n" * 805)
            snap = crc.collect_metrics(base, workers=1, run_slow_meta=False)
            self.assertEqual(snap["metrics"]["S3"], 1)
            rep_fail = crc.evaluate_report(snap, {}, mode="final", phase=7)
            self.assertFalse(rep_fail["passed"])

            write_file(
                base,
                "ai/refactor/exemptions.yml",
                "schema_version: 1\nexemptions:\n  - path: src/big.h\n    reason: template\n",
            )
            snap_ex = crc.collect_metrics(base, workers=1, run_slow_meta=False)
            self.assertEqual(snap_ex["metrics"]["S3"], 0)
            rep_ok = crc.evaluate_report(snap_ex, {}, mode="final", phase=7)
            self.assertTrue(rep_ok["passed"], msg=rep_ok)

            # Phase 5 fails if domains/ includes lua_platform_hooks.h
            write_file(
                base,
                "src/domains/d/hook_user.cpp",
                '#include "lua_platform_hooks.h"\nint h() { return 0; }\n',
            )
            snap_p5 = crc.collect_metrics(base, workers=1, run_slow_meta=False)
            rep_p5 = crc.evaluate_report(snap_p5, {}, mode="phase", phase=5)
            self.assertFalse(rep_p5["passed"])
            self.assertTrue(
                any("lua_platform" in msg for msg in rep_p5["extra_failures"])
            )

    def test_cli_update_ratchet_and_json_output(self) -> None:
        import contextlib
        import io
        from unittest import mock

        with tempfile.TemporaryDirectory(prefix="ccb_crc_cli_") as tmp:
            base = Path(tmp)
            make_clean_repo(base)
            ratchet_path = base / "ai/refactor/ratchet.json"
            buf = io.StringIO()
            with mock.patch.object(
                sys,
                "argv",
                [
                    "check_refactor_completion.py",
                    "--root",
                    str(base),
                    "--phase",
                    "0",
                    "--update-ratchet",
                    "--workers",
                    "1",
                    "--skip-slow-meta",
                    "--json",
                ],
            ):
                with contextlib.redirect_stdout(buf):
                    rc = crc.main()
            self.assertEqual(rc, 0)
            parsed = json.loads(buf.getvalue())
            self.assertTrue(parsed["passed"])
            self.assertTrue(ratchet_path.is_file())
            saved = json.loads(ratchet_path.read_text(encoding="utf-8"))
            self.assertIn("baseline", saved)
            self.assertIn("last", saved)
            self.assertIn("phase_thresholds", saved)


if __name__ == "__main__":
    unittest.main()
