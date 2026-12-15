from __future__ import annotations

import contextlib
import io
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest
from unittest import mock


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
    write_file(
        base,
        "src/core/ok.cpp",
        '#include "core/ok.h"\nint ok_fn() { return 1; }\n',
    )
    write_file(
        base, "src/player_control.h", "class player_control_registry {};\n"
    )
    write_file(
        base,
        "src/sim/move_sys.cpp",
        "struct MovementSystem { static void execute() {} };\n"
        "void MovementSystem::execute() {}\n",
    )
    write_file(
        base,
        "src/CMakeLists.txt",
        "add_library(ccb_sim STATIC sim/move_sys.cpp domains/d.cpp activities/"
        "a.cpp)\n"
        "add_executable(ccb_headless main.cpp)\n",
    )
    write_file(base, "src/domains/d/d.cpp", "int d_fn() { return 0; }\n")
    write_file(base, "src/activities/a.cpp", "int a_fn() { return 0; }\n")
    write_file(
        base,
        "src/item.h",
        "class item {\n  public:\n    int id() const;\n};\n",
    )
    write_file(
        base,
        "ai/refactor/l1-promoted-domains.txt",
        "core\nprotocol\nsim\nd\nactivities\n",
    )
    write_file(
        base,
        "ai/refactor/exemptions.yml",
        "schema_version: 1\nexemptions: []\n",
    )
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
        json.dumps(
            {"lua_luals": {"class_count": 1387, "function_count": 1804}}
        ),
    )
    write_file(
        base,
        "ai/ui-blocking-budget.json",
        json.dumps(
            {"schema_version": 1, "require_global_hooks": False, "files": {}}
        ),
    )


class RefactorCompletionRegexTests(unittest.TestCase):
    def test_g1_patterns_positive_and_negative(self) -> None:
        pos = (
            "g->u; get_map(); reality_bubble(); get_avatar(); "
            "get_player_character(); get_player_view(); overmap_buffer;"
        )
        neg = (
            "cfg->u; my_get_map(); other_reality_bubble(); get_avatar_id(); "
            "get_player_character_x(); get_player_view_y(); overmap_buffers;"
        )
        for name, pat in crc.G1_PATTERNS.items():
            self.assertTrue(pat.search(pos), f"G1 {name} failed positive")
            self.assertIsNone(pat.search(neg), f"G1 {name} matched negative")

    def test_g2_patterns_positive_and_negative(self) -> None:
        pos = " ".join(
            f"{fn}();"
            for fn in (
                "get_creature_tracker",
                "get_talker_for",
                "get_event_bus",
                "get_weather",
                "get_timed_events",
                "get_globals",
                "get_item_wakeups",
                "get_stats",
                "get_achievements",
                "get_scent",
                "get_memorial",
                "get_scenario",
            )
        )
        neg = " ".join(
            f"my_{fn}();"
            for fn in (
                "get_creature_tracker",
                "get_talker_for",
                "get_event_bus",
                "get_weather",
                "get_timed_events",
                "get_globals",
                "get_item_wakeups",
                "get_stats",
                "get_achievements",
                "get_scent",
                "get_memorial",
                "get_scenario",
            )
        )
        for name, pat in crc.G2_PATTERNS.items():
            self.assertTrue(pat.search(pos), f"G2 {name} failed positive")
            self.assertIsNone(pat.search(neg), f"G2 {name} matched negative")

    def test_g3_include_positive_and_negative(self) -> None:
        self.assertIsNotNone(crc.G3_INCLUDE_RE.search('#include "game.h"\n'))
        self.assertIsNotNone(
            crc.G3_INCLUDE_RE.search('#include "legacy_frontends/avatar.h"\n')
        )
        self.assertIsNone(
            crc.G3_INCLUDE_RE.search('#include "game_constants.h"\n')
        )
        self.assertIsNone(
            crc.G3_INCLUDE_RE.search('#include "avatar_fwd.h"\n')
        )

    def test_g4_patterns_positive_and_negative(self) -> None:
        pos = (
            "calendar::turn; MAPBUFFER; world_generator; active_world; "
            "zone_manager::get_manager(); mission::find(1); get_options(); "
            'add_msg("hi"); Messages::size(); rng(1, 2); one_in(3);'
        )
        neg = (
            "calendar::turn_zero; MAPBUFFER_TEST; world_generator_v2; "
            "active_world_id; "
            "zone_manager::get_manager_ptr(); mission::create(); "
            "get_options_map(); "
            "add_msg_if_player(); MyMessages::size(); rt.rng(1, 2); obj-"
            ">one_in(3);"
        )
        for name, pat in crc.G4_PATTERNS.items():
            self.assertTrue(pat.search(pos), f"G4 {name} failed positive")
            self.assertIsNone(pat.search(neg), f"G4 {name} matched negative")

    def test_u1_u2_t1_t2_d1_d2_d3_patterns(self) -> None:
        # U1
        self.assertEqual(
            len(crc.U1_RE.findall('query_yn("a"); uilist m; popup("x");')), 3
        )
        self.assertEqual(
            len(
                crc.U1_RE.findall(
                    'my_query_yn("a"); uilist_helper m; my_popup("x");'
                )
            ),
            0,
        )
        # U2
        self.assertEqual(
            len(
                crc.U2_RE.findall(
                    "try_headless_confirm_yn(); has_active_ui_prompt_hook();"
                )
            ),
            2,
        )
        self.assertEqual(
            len(crc.U2_RE.findall("not_try_headless(); ui_prompt_hook_v2();")),
            0,
        )
        # T1
        self.assertEqual(
            len(crc.T1_RE.findall("is_avatar(); as_avatar();")), 2
        )
        self.assertEqual(
            len(crc.T1_RE.findall("is_avatar_like(); as_avatar_id();")), 0
        )
        # T2
        self.assertEqual(
            len(crc.T2_RE.findall("is_npc(); dynamic_cast<npc*>(p);")), 2
        )
        self.assertEqual(
            len(crc.T2_RE.findall("is_npc_ally(); static_cast<npc*>(p);")), 0
        )
        # D1
        self.assertEqual(
            len(crc.D1_RE.findall("activity_handlers::finish_eat();")), 1
        )
        self.assertEqual(
            len(crc.D1_RE.findall("activity_handlers_v2::finish_eat();")), 0
        )
        # D2
        self.assertEqual(
            len(
                crc.D2_RE.findall(
                    "queued_eocs q; effect_on_conditions::process_reactivate()"
                    ";"
                )
            ),
            2,
        )
        self.assertEqual(
            len(crc.D2_RE.findall("effect_on_conditions::get_all();")), 0
        )
        # D3
        self.assertIsNotNone(
            crc.D3_MP_DYNAMIC_CAST_RE.search(
                "dynamic_cast<const bash_activity_actor*>(a)"
            )
        )
        self.assertIsNone(
            crc.D3_MP_DYNAMIC_CAST_RE.search(
                "static_cast<const bash_activity_actor*>(a)"
            )
        )
        self.assertIsNotNone(
            crc.D3_MP_YOU_SUB_RE.search('out.replace(p, n, "You");')
        )
        self.assertIsNone(
            crc.D3_MP_YOU_SUB_RE.search('out.replace(p, n, "Actor");')
        )
        self.assertIsNotNone(
            crc.D3_IS_REMOTE_PLAYER_RE.search("if (is_remote_player(who))")
        )
        self.assertIsNone(
            crc.D3_IS_REMOTE_PLAYER_RE.search(
                "if (is_remote_player_ready(who))"
            )
        )
        # U3
        self.assertIsNotNone(
            crc.U3_CATACURSES_RE.search("catacurses::window w;")
        )
        self.assertIsNone(
            crc.U3_CATACURSES_RE.search("my_catacurses::window w;")
        )
        # D4 & D5
        self.assertIsNotNone(
            crc.D4_MOVE_LOGIC_RE.search("int c = move_cost(p);")
        )
        self.assertIsNone(
            crc.D4_MOVE_LOGIC_RE.search("int c = decide_goal(p);")
        )
        self.assertIsNotNone(
            crc.D5_SESSION_CTRL_RE.search("ccb::sim::session_controller sc;")
        )
        self.assertIsNone(
            crc.D5_SESSION_CTRL_RE.search("player_control_registry pcr;")
        )
        self.assertIsNotNone(
            crc.D5_ENTITY_HANDLE_RE.search("entity_handle h;")
        )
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
                '// g->u get_map() query_yn("x") is_avatar() '
                'activity_handlers::x\n'
                'const char *s = "calendar::turn MAPBUFFER add_msg()";\n',
            )
            # third-party and obj-lua exclusions (obj-lua is skipped/rejected
            # if root).
            write_file(
                base, "src/third-party/vendor.cpp", "g->u; get_map();\n"
            )
            snap = crc.collect_metrics(base, workers=1, run_slow_meta=False)
            rep = crc.evaluate_report(snap, {}, mode="final", phase=7)
            self.assertTrue(rep["passed"], msg=rep)

    def test_wp_ratchet_detects_regression_and_reports_top_offenders(
        self,
    ) -> None:
        with tempfile.TemporaryDirectory(prefix="ccb_crc_reg_") as tmp:
            base = Path(tmp)
            make_clean_repo(base)
            snap0 = crc.collect_metrics(base, workers=1, run_slow_meta=False)
            ratchet = {"schema_version": 1, "baseline": snap0, "last": snap0}

            # Introduce G1 + D1 regressions.
            write_file(
                base,
                "src/sim/bad.cpp",
                "void bad() { g->uquit = 0; get_map(); "
                "activity_handlers::old_fn(); }\n",
            )
            snap1 = crc.collect_metrics(base, workers=1, run_slow_meta=False)
            rep = crc.evaluate_report(snap1, ratchet, mode="wp")
            self.assertFalse(rep["passed"])
            g1_eval = next(e for e in rep["evaluations"] if e["id"] == "G1")
            self.assertFalse(g1_eval["passed"])
            self.assertEqual(g1_eval["current"], 2)
            self.assertEqual(
                g1_eval["offenders"][0]["file"], "src/sim/bad.cpp"
            )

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
            # Big root header > 800 lines fails S3 unless exempted (like
            # json.h).
            write_file(base, "src/big.h", "// line\n" * 805)
            snap = crc.collect_metrics(base, workers=1, run_slow_meta=False)
            self.assertEqual(snap["metrics"]["S3"], 1)
            rep_fail = crc.evaluate_report(snap, {}, mode="final", phase=7)
            self.assertFalse(rep_fail["passed"])

            write_file(
                base,
                "ai/refactor/exemptions.yml",
                "schema_version: 1\nexemptions:\n  - path: src/big.h\n    "
                "reason: template\n",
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


class RefactorCompletionV21RuleTests(unittest.TestCase):
    def test_u1_libclang_callgraph_positive_negative_and_dedup(self) -> None:
        try:
            import clang.cindex as _ci  # noqa: F401
        except ImportError:
            self.skipTest("clang.cindex is not installed")

        with tempfile.TemporaryDirectory(prefix="ccb_crc_u1_") as tmp:
            base = Path(tmp)
            make_clean_repo(base)
            write_file(
                base,
                "src/legacy_frontends/menus/ui.h",
                "bool query_yn( const char *msg );\n"
                "bool stealth_modal_prompt( int id );\n",
            )
            ui_cpp = write_file(
                base,
                "src/legacy_frontends/menus/ui.cpp",
                '#include "legacy_frontends/menus/ui.h"\n'
                "bool query_yn( const char *msg ) { return msg != nullptr; }\n"
                "bool stealth_modal_prompt( int id ) { return id > 0; }\n",
            )
            sim_cpp = write_file(
                base,
                "src/domains/d/caller.cpp",
                '#include "legacy_frontends/menus/ui.h"\n'
                "bool ok_pure_sim( int x ) { return x == 0; }\n"
                "bool run() {\n"
                '    bool a = query_yn( "hi" );\n'
                "    bool b = stealth_modal_prompt( 1 );\n"
                "    return a && b && ok_pure_sim( 1 );\n"
                "}\n",
            )
            cdb = write_file(
                base,
                "build/compile_commands.json",
                json.dumps(
                    [
                        {
                            "directory": str(base),
                            "command": f"clang++ -std=c++17 -I{base / (
                                'src'
                            )} -c {ui_cpp}",
                            "file": str(ui_cpp),
                        },
                        {
                            "directory": str(base),
                            "command": f"clang++ -std=c++17 -I{base / (
                                'src'
                            )} -c {sim_cpp}",
                            "file": str(sim_cpp),
                        },
                    ]
                ),
            )
            snap = crc.collect_metrics(
                base, compile_commands=cdb, workers=1, run_slow_meta=False
            )
            # Hit both query_yn (deduped to 1) + stealth_modal_prompt (1); miss
            # ok_pure_sim.
            self.assertEqual(snap["metrics"]["U1"], 2)
            self.assertEqual(snap["details"]["U1_legacy_regex"], 1)
            self.assertEqual(snap["details"]["U1_libclang_calls"], 2)
            # Also verify U3 flags the legacy_frontends/menus/ui.h include
            # (positive hit).
            self.assertEqual(snap["metrics"]["U3"], 1)
            rep_p4 = crc.evaluate_report(snap, {}, mode="phase", phase=4)
            self.assertFalse(rep_p4["passed"])

            # Negative: rewrite caller.cpp without legacy_frontends include or
            # calls.
            write_file(
                base,
                "src/domains/d/caller.cpp",
                "bool ok_pure_sim( int x ) { return x == 0; }\n"
                "bool run() { return ok_pure_sim( 1 ); }\n",
            )
            snap_ok = crc.collect_metrics(
                base, compile_commands=cdb, workers=1, run_slow_meta=False
            )
            self.assertEqual(snap_ok["metrics"]["U1"], 0)
            self.assertEqual(snap_ok["metrics"]["U3"], 0)

    def test_u2_and_u3_v21_positive_and_negative(self) -> None:
        with tempfile.TemporaryDirectory(prefix="ccb_crc_u2u3_") as tmp:
            base = Path(tmp)
            make_clean_repo(base)
            write_file(
                base,
                "src/domains/d/headless_user.cpp",
                '#include "legacy_frontends/any_new_header.h"\n'
                '#include "output.h"\n'
                "void f() {\n"
                "    bool is_headless = is_gameplay_prompt_headless();\n"
                "    if( is_headless ) {\n"
                '        confirm_yn_or_headless( "q" );\n'
                "        try_choose_headless_crafting_menu();\n"
                "    }\n"
                "}\n",
            )
            # Negative file containing monster id mon_headless_dog_thing and
            # neutral include.
            write_file(
                base,
                "src/domains/d/clean_mon.cpp",
                '#include "domains/d/ok.h"\n'
                'const char *m() { return "ok"; }\n'
                "bool spawn_mon_headless_dog_thing() {\n"
                "    int x = mon_headless_dog_thing( 1 );\n"
                "    bool normal = normal_prompt_choice();\n"
                "    return x > 0 && normal;\n"
                "}\n",
            )
            snap = crc.collect_metrics(base, workers=1, run_slow_meta=False)
            # U2 matches: is_headless (x2), is_gameplay_prompt_headless(),
            # confirm_yn_or_headless, try_choose_headless_crafting_menu = 5
            self.assertEqual(snap["metrics"]["U2"], 5)
            # U3 matches legacy_frontends/any_new_header.h only (output.h &
            # domains/d/ok.h do not match).
            self.assertEqual(snap["metrics"]["U3"], 1)
            u2_files = {r["file"]: r["count"] for r in snap["offenders"]["U2"]}
            self.assertNotIn("src/domains/d/clean_mon.cpp", u2_files)

    def test_u4_and_mp_reachable_positive_and_negative(self) -> None:
        with tempfile.TemporaryDirectory(prefix="ccb_crc_u4_") as tmp:
            base = Path(tmp)
            make_clean_repo(base)
            write_file(
                base,
                "src/sim/prompts/combat_prompt.h",
                "bool confirm_strike( int v );\n"
                "inline bool self_call( int v ) { return confirm_strike( v ); "
                "}\n",
            )
            write_file(
                base,
                "src/domains/combat/hit.cpp",
                '#include "sim/prompts/combat_prompt.h"\n'
                "bool do_hit() { return confirm_strike( 1 ); }\n",
            )
            write_file(
                base,
                "src/domains/worldgen/gen.cpp",
                '#include "sim/prompts/combat_prompt.h"\n'
                "bool do_gen() { return confirm_strike( 2 ); }\n",
            )
            snap = crc.collect_metrics(base, workers=1, run_slow_meta=False)
            # Both combat/hit.cpp and worldgen/gen.cpp hit U4 (2); prompts/
            # self-call misses.
            self.assertEqual(snap["metrics"]["U4"], 2)
            # Only combat/hit.cpp is MP-reachable (1).
            self.assertEqual(snap["details"]["U4_mp_reachable"], 1)
            rep_p5 = crc.evaluate_report(snap, {}, mode="phase", phase=5)
            self.assertFalse(rep_p5["passed"])
            self.assertTrue(
                any("U4_mp_reachable" in m for m in rep_p5["extra_failures"])
            )

            # Negative: remove MP-reachable U4 call while keeping worldgen cold
            # prompt.
            write_file(
                base,
                "src/domains/combat/hit.cpp",
                "bool do_hit_choice( bool ok ) { return ok; }\n",
            )
            snap2 = crc.collect_metrics(base, workers=1, run_slow_meta=False)
            self.assertEqual(snap2["metrics"]["U4"], 1)
            self.assertEqual(snap2["details"]["U4_mp_reachable"], 0)
            ratchet_u4 = {
                "schema_version": 2,
                "baseline": snap,
                "v2_1_wp4h_baseline": {
                    "metrics": snap["metrics"],
                    "details": {"u4_post_inversion_baseline": 4},
                },
                "last": snap,
            }
            rep_ok = crc.evaluate_report(
                snap2, ratchet_u4, mode="phase", phase=5
            )
            self.assertTrue(rep_ok["passed"], msg=rep_ok)

    def test_t1_and_t2_v21_predicates_positive_negative_and_phase4(
        self,
    ) -> None:
        with tempfile.TemporaryDirectory(prefix="ccb_crc_t1t2_") as tmp:
            base = Path(tmp)
            make_clean_repo(base)
            # ActorCapabilities struct file itself should not self-count
            # requires_prompts/ActorArchetype.
            write_file(
                base,
                "src/sim/actors/actor_capabilities.h",
                "enum class ActorArchetype { character = 0, monster };\n"
                "struct ActorCapabilities {\n"
                "    ActorArchetype archetype = ActorArchetype::character;\n"
                "    bool requires_prompts = false;\n"
                "    bool controllable_by_player = false;\n"
                "    bool can_swim = false;\n"
                "    bool is_monster_archetype() const { return archetype == "
                "ActorArchetype::monster; }\n"
                "};\n",
            )
            write_file(
                base,
                "src/domains/d/actors.cpp",
                '#include "sim/actors/actor_capabilities.h"\n'
                "void check_actor() {\n"
                "    if( who.capabilities().requires_prompts ) {}\n"
                "    if( who.capabilities().controllable_by_player ) {}\n"
                "    if( is_player_controlled( who ) ) {}\n"
                "    if( is_primary_player( who ) ) {}\n"
                "    if( who.is_monster_archetype() ) {}\n"
                "    if( who.is_character_archetype() ) {}\n"
                "    if( who.is_ai_controlled() ) {}\n"
                "    if( who.archetype == ActorArchetype::monster ) {}\n"
                "    // Negative: true capability + static_cast\n"
                "    if( who.capabilities().can_swim ) {}\n"
                "    auto *x = static_cast<npc*>( ptr );\n"
                "}\n",
            )
            snap = crc.collect_metrics(base, workers=1, run_slow_meta=False)
            self.assertEqual(snap["metrics"]["T1"], 4)
            self.assertEqual(snap["details"]["T1_legacy"], 0)
            self.assertEqual(snap["metrics"]["T2"], 4)
            self.assertEqual(snap["details"]["T2_legacy"], 0)

            # With WP4.H baseline recording T1=4 and T1_legacy=0, Phase 4 T1
            # check passes if T2<=40%.
            ratchet_p4 = {
                "schema_version": 2,
                "baseline": {"metrics": {**snap["metrics"], "T2": 100}},
                "v2_1_wp4h_baseline": {"metrics": snap["metrics"]},
                "last": snap,
            }
            rep_p4 = crc.evaluate_report(
                snap, ratchet_p4, mode="phase", phase=4
            )
            self.assertTrue(rep_p4["passed"], msg=rep_p4)

            # Adding is_avatar() must fail Phase 4 extra_failures even if T1 <=
            # wp4h_baseline.
            write_file(
                base,
                "src/domains/d/actors.cpp",
                "void check_actor() { if( who.is_avatar() ) {} }\n",
            )
            snap_leg = crc.collect_metrics(
                base, workers=1, run_slow_meta=False
            )
            self.assertEqual(snap_leg["details"]["T1_legacy"], 1)
            rep_p4_fail = crc.evaluate_report(
                snap_leg, ratchet_p4, mode="phase", phase=4
            )
            self.assertFalse(rep_p4_fail["passed"])
            self.assertTrue(
                any("is_avatar" in m for m in rep_p4_fail["extra_failures"])
            )

    def test_k1_positive_negative_and_wiring_gate(self) -> None:
        with tempfile.TemporaryDirectory(prefix="ccb_crc_k1_") as tmp:
            base = Path(tmp)
            make_clean_repo(base)
            # Uses inside src/sim/ and src/protocol/ plus forward decls must
            # NOT count.
            write_file(
                base,
                "src/sim/world/dispatcher.h",
                "class WorldRuntime; class CommandDispatcher; class "
                "ChoiceSpec; class MessageSink;\n",
            )
            write_file(
                base,
                "src/protocol/cmd.h",
                "struct ChoiceSpec {};\n",
            )
            # Present MP host & dev_bridge WITHOUT CommandDispatcher wiring ->
            # fails Phase 5 / Final.
            write_file(
                base,
                "src/domains/multiplayer/mp_gamestate_host_actions.cpp",
                "class CommandDispatcher;\nvoid handle_action() {}\n",
            )
            write_file(
                base,
                "src/dev_bridge.cpp",
                "class WorldRuntime;\nvoid exec_tool() {}\n",
            )
            snap_unwired = crc.collect_metrics(
                base, workers=1, run_slow_meta=False
            )
            self.assertEqual(snap_unwired["metrics"]["K1"], 0)
            self.assertFalse(
                snap_unwired["details"]["mp_host_uses_command_dispatcher"]
            )
            self.assertFalse(
                snap_unwired["details"]["mcp_uses_command_dispatcher"]
            )
            rep_fail = crc.evaluate_report(
                snap_unwired, {}, mode="phase", phase=5
            )
            self.assertFalse(rep_fail["passed"])
            self.assertTrue(
                any(
                    "CommandDispatcher wiring" in m
                    for m in rep_fail["extra_failures"]
                )
            )

            # Wire CommandDispatcher & friends outside src/sim/ and
            # src/protocol/.
            write_file(
                base,
                "src/domains/multiplayer/mp_gamestate_host_actions.cpp",
                "void handle_action( WorldRuntime &rt, CommandDispatcher "
                "&disp, MessageSink &sink ) {\n"
                "    ChoiceSpec spec;\n"
                "    (void)rt; (void)disp; (void)sink; (void)spec;\n"
                "}\n",
            )
            write_file(
                base,
                "src/dev_bridge.cpp",
                "void exec_tool( CommandDispatcher &disp ) { disp.dispatch(); "
                "}\n",
            )
            snap_wired = crc.collect_metrics(
                base, workers=1, run_slow_meta=False
            )
            self.assertEqual(snap_wired["metrics"]["K1"], 5)
            self.assertTrue(
                snap_wired["details"]["mp_host_uses_command_dispatcher"]
            )
            self.assertTrue(
                snap_wired["details"]["mcp_uses_command_dispatcher"]
            )
            rep_ok = crc.evaluate_report(
                snap_wired,
                {"baseline": snap_wired, "last": snap_wired},
                mode="phase",
                phase=5,
            )
            self.assertTrue(rep_ok["passed"], msg=rep_ok)

            # Dropping K1 must fail --wp ratchet.
            write_file(base, "src/dev_bridge.cpp", "void exec_tool() {}\n")
            snap_drop = crc.collect_metrics(
                base, workers=1, run_slow_meta=False
            )
            rep_drop = crc.evaluate_report(
                snap_drop,
                {"baseline": snap_wired, "last": snap_wired},
                mode="wp",
            )
            self.assertFalse(rep_drop["passed"])

    def test_b0_link_wall_integration_positive_negative_and_files_mode(
        self,
    ) -> None:
        cxx = shutil.which("clang++") or shutil.which("g++")
        if cxx is None:
            self.skipTest("No C++ compiler available for B0 object test")

        with tempfile.TemporaryDirectory(prefix="ccb_crc_b0_") as tmp:
            base = Path(tmp)
            make_clean_repo(base)
            ui_src = write_file(
                base,
                "src/legacy_frontends/ui.cpp",
                "int ui_sym() { return 7; }\n",
            )
            sim_src = write_file(
                base,
                "src/domains/d/d.cpp",
                "int ui_sym();\nint call_ui() { return ui_sym(); }\n",
            )
            obj_dir = base / "build/obj-dev"
            (obj_dir / "legacy_frontends").mkdir(parents=True, exist_ok=True)
            (obj_dir / "domains/d").mkdir(parents=True, exist_ok=True)
            subprocess.check_call(
                [
                    cxx,
                    "-c",
                    str(ui_src),
                    "-o",
                    str(obj_dir / "legacy_frontends/ui.o"),
                ]
            )
            subprocess.check_call(
                [cxx, "-c", str(sim_src), "-o", str(obj_dir / "domains/d/d.o")]
            )

            snap = crc.collect_metrics(
                base, workers=1, run_slow_meta=False, obj_dir=obj_dir
            )
            self.assertTrue(snap["details"]["B0_available"])
            self.assertEqual(snap["metrics"]["B0"], 1)
            rep_fin_fail = crc.evaluate_report(snap, {}, mode="final", phase=7)
            self.assertFalse(rep_fin_fail["passed"])

            # Negative: SIM symbol defined in SIM satisfies archive without UI
            # link.
            write_file(
                base,
                "src/domains/d/d.cpp",
                "int sim_ok_sym() { return 1; }\n"
                "int call_sim() { return sim_ok_sym(); }\n",
            )
            subprocess.check_call(
                [cxx, "-c", str(sim_src), "-o", str(obj_dir / "domains/d/d.o")]
            )
            snap_ok = crc.collect_metrics(
                base, workers=1, run_slow_meta=False, obj_dir=obj_dir
            )
            self.assertEqual(snap_ok["metrics"]["B0"], 0)
            rep_fin_ok = crc.evaluate_report(
                snap_ok, {}, mode="final", phase=7
            )
            self.assertTrue(rep_fin_ok["passed"], msg=rep_fin_ok)

            # --files CLI refuses --update-ratchet (rc=2) and runs cleanly
            # without it (rc=0).
            err_buf = io.StringIO()
            with contextlib.redirect_stderr(err_buf):
                rc_bad = crc.main(
                    [
                        "--root",
                        str(base),
                        "--files",
                        "src/domains/d/d.cpp",
                        "--update-ratchet",
                        "--workers",
                        "1",
                    ]
                )
            self.assertEqual(rc_bad, 2)
            out_buf = io.StringIO()
            with contextlib.redirect_stdout(out_buf):
                rc_good = crc.main(
                    [
                        "--root",
                        str(base),
                        "--files",
                        "src/domains/d/d.cpp",
                        "--workers",
                        "1",
                        "--json",
                    ]
                )
            self.assertEqual(rc_good, 0)


class RefactorCompletionV22ScoringRuleTests(unittest.TestCase):
    def test_u4_cutover_rule_before_and_after_baseline_lock(self) -> None:
        with tempfile.TemporaryDirectory(prefix="ccb_crc_u4cut_") as tmp:
            base = Path(tmp)
            make_clean_repo(base)
            snap0 = crc.collect_metrics(base, workers=1, run_slow_meta=False)
            snap0["metrics"]["U1"] = 100
            snap0["metrics"]["U2"] = 50
            snap0["metrics"]["U4"] = 10

            ratchet = {
                "schema_version": 2,
                "baseline": snap0,
                "v2_1_wp4h_baseline": {
                    "metrics": dict(snap0["metrics"]),
                    "details": {},
                },
                "last": snap0,
            }

            # Cutover period (no u4_post_inversion_baseline yet): dU4=+5 <=
            # d(U1+U2)=6 -> PASS.
            snap_ok = json.loads(json.dumps(snap0))
            snap_ok["metrics"]["U1"] = 96
            snap_ok["metrics"]["U2"] = 48
            snap_ok["metrics"]["U4"] = 15
            rep_ok = crc.evaluate_report(snap_ok, ratchet, mode="wp")
            self.assertTrue(rep_ok["passed"], msg=rep_ok)

            # Cutover period: dU4=+5 > d(U1+U2)=4 -> FAIL.
            snap_bad = json.loads(json.dumps(snap0))
            snap_bad["metrics"]["U1"] = 98
            snap_bad["metrics"]["U2"] = 48
            snap_bad["metrics"]["U4"] = 15
            rep_bad = crc.evaluate_report(snap_bad, ratchet, mode="wp")
            self.assertFalse(rep_bad["passed"])
            u4_ev = next(e for e in rep_bad["evaluations"] if e["id"] == "U4")
            self.assertFalse(u4_ev["passed"])

            # After u4_post_inversion_baseline is recorded: any U4 rise FAILS
            # even if U1+U2 drops by 10.
            ratchet_locked = json.loads(json.dumps(ratchet))
            ratchet_locked["v2_1_wp4h_baseline"]["details"][
                "u4_post_inversion_baseline"
            ] = 10
            snap_locked = json.loads(json.dumps(snap0))
            snap_locked["metrics"]["U1"] = 90
            snap_locked["metrics"]["U4"] = 11
            rep_locked = crc.evaluate_report(
                snap_locked, ratchet_locked, mode="wp"
            )
            self.assertFalse(rep_locked["passed"])
            u4_ev_locked = next(
                e for e in rep_locked["evaluations"] if e["id"] == "U4"
            )
            self.assertFalse(u4_ev_locked["passed"])

    def test_u5_fails_when_nonzero_and_v1_is_record_only(self) -> None:
        with tempfile.TemporaryDirectory(prefix="ccb_crc_u5v1_") as tmp:
            base = Path(tmp)
            make_clean_repo(base)
            snap = crc.collect_metrics(base, workers=1, run_slow_meta=False)
            ratchet = {"schema_version": 2, "baseline": snap, "last": snap}

            # V1 rise never fails --wp, --phase 4, or --final.
            snap_v1 = json.loads(json.dumps(snap))
            snap_v1["metrics"]["V1"] = 42
            self.assertTrue(
                crc.evaluate_report(snap_v1, ratchet, mode="wp")["passed"]
            )
            self.assertTrue(
                crc.evaluate_report(snap_v1, ratchet, mode="phase", phase=4)[
                    "passed"
                ]
            )
            self.assertTrue(
                crc.evaluate_report(snap_v1, ratchet, mode="final", phase=7)[
                    "passed"
                ]
            )

            # U5 > 0 fails --wp, --phase 4, and --final.
            snap_u5 = json.loads(json.dumps(snap))
            snap_u5["metrics"]["U5"] = 1
            self.assertFalse(
                crc.evaluate_report(snap_u5, ratchet, mode="wp")["passed"]
            )
            self.assertFalse(
                crc.evaluate_report(snap_u5, ratchet, mode="phase", phase=4)[
                    "passed"
                ]
            )
            self.assertFalse(
                crc.evaluate_report(snap_u5, ratchet, mode="final", phase=7)[
                    "passed"
                ]
            )

    def test_transferred_debt_condition_ledger_and_phase_boundaries(
        self,
    ) -> None:
        with tempfile.TemporaryDirectory(prefix="ccb_crc_xfer_") as tmp:
            base = Path(tmp)
            make_clean_repo(base)
            subprocess.check_call(["git", "init", "-q"], cwd=base)
            subprocess.check_call(
                ["git", "config", "user.email", "t@example.com"], cwd=base
            )
            subprocess.check_call(
                ["git", "config", "user.name", "Test"], cwd=base
            )
            lf_body = (
                "\n".join(
                    f"int lf_line_{i}() {{ return g->v + {i}; }}"
                    for i in range(10)
                ) +
                "\n"
            )
            write_file(base, "src/legacy_frontends/logic.cpp", lf_body)
            subprocess.check_call(["git", "add", "."], cwd=base)
            subprocess.check_call(
                ["git", "commit", "-q", "-m", "[R4.H-A2] init"], cwd=base
            )

            snap0 = crc.collect_metrics(base, workers=1, run_slow_meta=False)
            ratchet_path = base / "ai/refactor/ratchet.json"
            ratchet_obj = {
                "schema_version": 2,
                "baseline": snap0,
                "v2_1_wp4h_baseline": {
                    "metrics": dict(snap0["metrics"]),
                    "details": {},
                },
                "last": snap0,
                "transferred_debt": {"totals": {}, "entries": []},
            }
            ratchet_path.write_text(json.dumps(ratchet_obj), encoding="utf-8")

            # Move 10 lines into an unpromoted SIM domain, delete only 5 lines
            # in LF (50% < 80%) -> DENIED.
            write_file(base, "src/domains/worldgen/moved.cpp", lf_body)
            write_file(
                base,
                "src/legacy_frontends/logic.cpp",
                "\n".join(lf_body.splitlines()[:5]) + "\n",
            )
            xfer_low = crc.compute_frontend_to_sim_line_transfer(base, "HEAD")
            self.assertFalse(xfer_low["eligible"])
            snap1 = crc.collect_metrics(base, workers=1, run_slow_meta=False)
            self.assertEqual(snap1["metrics"]["G1"], 10)
            rep_no_flag = crc.evaluate_report(snap1, ratchet_obj, mode="wp")
            self.assertFalse(rep_no_flag["passed"])
            rep_low = crc.evaluate_report(
                snap1, ratchet_obj, mode="wp", allow_transferred_debt=xfer_low
            )
            self.assertFalse(rep_low["passed"])
            self.assertTrue(
                any(
                    "transferred_debt denied" in m
                    for m in rep_low["extra_failures"]
                )
            )

            # Delete 8 lines in LF (80% >= 80%) -> ELIGIBLE, passes --wp and
            # records ledger on --update-ratchet.
            write_file(
                base,
                "src/legacy_frontends/logic.cpp",
                "\n".join(lf_body.splitlines()[:2]) + "\n",
            )
            xfer_ok = crc.compute_frontend_to_sim_line_transfer(base, "HEAD")
            self.assertTrue(xfer_ok["eligible"])
            buf = io.StringIO()
            with contextlib.redirect_stdout(buf):
                rc = crc.main(
                    [
                        "--root",
                        str(base),
                        "--wp",
                        "--allow-transferred-debt",
                        "HEAD",
                        "--update-ratchet",
                        "--workers",
                        "1",
                        "--skip-slow-meta",
                        "--json",
                    ]
                )
            self.assertEqual(rc, 0, msg=buf.getvalue())
            saved = json.loads(ratchet_path.read_text(encoding="utf-8"))
            self.assertEqual(saved["transferred_debt"]["totals"].get("G1"), 10)
            self.assertEqual(len(saved["transferred_debt"]["entries"]), 1)

            # Phase 6 MUST still fail G1=10 (transferred debt must be paid down
            # in Phase 6).
            rep_p6 = crc.evaluate_report(snap1, saved, mode="phase", phase=6)
            self.assertFalse(rep_p6["passed"])
            # Phase 4 allows T1 up to v2_1 baseline +
            # transferred_debt.totals["T1"].
            saved_t1 = json.loads(json.dumps(saved))
            saved_t1["transferred_debt"]["totals"]["T1"] = 3
            snap_t1 = json.loads(json.dumps(snap0))
            snap_t1["metrics"]["T1"] = snap0["metrics"]["T1"] + 3
            rep_p4_t1 = crc.evaluate_report(
                snap_t1, saved_t1, mode="phase", phase=4
            )
            t1_ev = next(
                e for e in rep_p4_t1["evaluations"] if e["id"] == "T1"
            )
            self.assertTrue(t1_ev["passed"])

    def test_u2_port_and_scripted_driver_probes_positive_and_negative(
        self,
    ) -> None:
        with tempfile.TemporaryDirectory(prefix="ccb_crc_u2probe_") as tmp:
            base = Path(tmp)
            make_clean_repo(base)
            # Positive: SIM file probing port pointers or
            # active_scripted_prompt_driver() or
            # has_interactive_prompt_ports().
            write_file(
                base,
                "src/domains/d/probe_sim.cpp",
                "bool check() {\n"
                "    if( ccb::sim::prompts::gameplay_prompt_port() == nullptr "
                "||\n"
                "        ccb::sim::prompts::active_scripted_prompt_driver() "
                "!= nullptr ) {\n"
                "        return true;\n"
                "    }\n"
                "    if( ccb::sim::session::viewport_presentation_port() == "
                "nullptr ) { return true; }\n"
                "    if( ccb::sim::prompts::gameplay_bridge_port() == nullptr "
                ") { return true; }\n"
                "    return ccb::sim::prompts::has_interactive_prompt_ports();"
                "\n"
                "}\n",
            )
            # Negative 1: internal dispatch files under src/sim/prompts/ and
            # src/sim/session/ are exempt.
            write_file(
                base,
                "src/sim/prompts/gameplay_prompt_dispatch.cpp",
                "bool dispatch() {\n"
                "    return gameplay_prompt_port() != nullptr && "
                "active_scripted_prompt_driver() == nullptr;\n"
                "}\n",
            )
            write_file(
                base,
                "src/sim/session/viewport_presentation_port.cpp",
                "bool vp_ok() { return viewport_presentation_port() != "
                "nullptr; }\n",
            )
            # Negative 2: legacy_frontends and unrelated SIM identifiers do not
            # count.
            write_file(
                base,
                "src/legacy_frontends/ui_probe.cpp",
                "bool ui_ok() { return gameplay_prompt_port() != nullptr; }\n",
            )
            write_file(
                base,
                "src/domains/d/clean_port.cpp",
                "int teleport_port() { return 1; }\n"
                "int report_status() { return teleport_port(); }\n",
            )
            snap = crc.collect_metrics(base, workers=1, run_slow_meta=False)
            self.assertEqual(snap["metrics"]["U2"], 5)
            self.assertEqual(snap["details"]["U2_port_probes"], 5)
            u2_files = {r["file"]: r["count"] for r in snap["offenders"]["U2"]}
            self.assertEqual(u2_files, {"src/domains/d/probe_sim.cpp": 5})


if __name__ == "__main__":
    unittest.main()
