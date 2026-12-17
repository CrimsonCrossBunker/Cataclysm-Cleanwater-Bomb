#!/usr/bin/env python3
"""Unit tests for the changed-file <3s fast pre-commit gate."""

from __future__ import annotations

import shutil
import tempfile
import unittest
from pathlib import Path

try:
    from check_fast_gate import find_mechanical_slice_files, run_fast_gate
except ImportError:  # pragma: no cover
    from tools.agent.check_fast_gate import (
        find_mechanical_slice_files,
        run_fast_gate,
    )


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
        self.assertEqual(joined.count("slice-style filename"), 4, joined)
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
            2,
            joined,
        )
        self.assertEqual(
            joined.count(
                "legacy EOC pattern forbidden on added/modified Lua line"
            ),
            1,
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

    def test_allows_json_for_explicit_ordered_lua_modinfo(self) -> None:
        root = self.make_repo()
        modinfo = self.write(
            root,
            "data/mods/hybrid/modinfo.json",
            '[{"type":"MOD_INFO","id":"hybrid",'
            '"ordered_data_files":true,"lua_entry":"lua/main.lua"}]\n',
        )
        self.write(root, "data/mods/hybrid/lua/main.lua", "return {}\n")
        gameplay = self.write(
            root, "data/mods/hybrid/items.json", '[{"type":"ITEM"}]\n'
        )
        report = run_fast_gate(
            root,
            files=[modinfo, gameplay],
            added_files={modinfo, gameplay},
        )
        self.assertTrue(report.passed, report.errors)

        invalid_modinfos = (
            '[{"type":"MOD_INFO","id":"hybrid",'
            '"ordered_data_files":false,"lua_entry":"lua/main.lua"}]\n',
            '[{"type":"MOD_INFO","id":"hybrid",'
            '"ordered_data_files":true,"lua_entry":"  "}]\n',
            '[{"type":"MOD_INFO","id":"hybrid",'
            '"ordered_data_files":true,"lua_entry":"lua/missing.lua"}]\n',
            '[{"type":"MOD_INFO","id":"hybrid",'
            '"ordered_data_files":true,"lua_entry":"lua/main.lua"},'
            '{"type":"MOD_INFO","id":"duplicate"}]\n',
        )
        for invalid_modinfo in invalid_modinfos:
            self.write(root, "data/mods/hybrid/modinfo.json", invalid_modinfo)
            report = run_fast_gate(
                root,
                files=[gameplay],
                added_files={gameplay},
            )
            self.assertFalse(report.passed, invalid_modinfo)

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
        self.assertNotIn(
            "src/domains/vehicles/vehicle_palette.cpp",
            AUDITED_PROCESS_STATIC_ALLOWLIST,
        )
        self.assertNotIn(
            "src/scripting/lua_platform/loader/static_fb_cache.cpp",
            AUDITED_PROCESS_STATIC_ALLOWLIST,
        )
        self.assertEqual(
            AUDITED_PROCESS_STATIC_ALLOWLIST.get("src/domains/game/init.cpp"),
            1,
        )
        self.assertEqual(
            AUDITED_PROCESS_STATIC_ALLOWLIST.get(
                "src/domains/systems/mod_manager.cpp"
            ),
            2,
        )
        self.assertEqual(
            AUDITED_PROCESS_STATIC_ALLOWLIST.get(
                "src/sim/scripting/domain_script_types.h"
            ),
            1,
        )

        root = self.make_repo()
        hsv_ok = self.write(
            root,
            "src/domains/systems/hsv_color.cpp",
            "static int table_a = 1;\n",
        )
        init_ok = self.write(
            root,
            "src/domains/game/init.cpp",
            "static int loader_host = 1;\n",
        )
        pool_ok = self.write(
            root,
            "src/session/thread_pool.cpp",
            "thread_local int tl_a = 1;\n",
        )
        ok_report = run_fast_gate(root, files=[hsv_ok, init_ok, pool_ok])
        self.assertTrue(ok_report.passed, ok_report.errors)

        self.write(
            root,
            "src/domains/systems/hsv_color.cpp",
            "static int table_a = 1;\nstatic int table_b = 2;\n",
        )
        self.write(
            root,
            "src/domains/game/init.cpp",
            "static int loader_host = 1;\nstatic int leaked_reg = 2;\n",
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
        palette_bad = self.write(
            root,
            "src/domains/vehicles/vehicle_palette.cpp",
            "static int leaked_palette = 1;\n",
        )
        fb_cache_bad = self.write(
            root,
            "src/scripting/lua_platform/loader/static_fb_cache.cpp",
            "static int leaked_cache = 1;\n",
        )
        bad_report = run_fast_gate(
            root,
            files=[
                hsv_ok,
                init_ok,
                pool_ok,
                mission_bad,
                lifecycle_bad,
                palette_bad,
                fb_cache_bad,
            ],
        )
        self.assertFalse(bad_report.passed)
        joined = "\n".join(bad_report.errors)
        self.assertIn("mutable static count 2 exceeds audited cap 1", joined)
        self.assertIn(
            "exceeds audited cap 1 in 'src/domains/game/init.cpp'", joined
        )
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
        self.assertIn(
            "src/domains/vehicles/vehicle_palette.cpp:1: mutable static "
            "declaration forbidden",
            joined,
        )
        self.assertIn(
            "src/scripting/lua_platform/loader/static_fb_cache.cpp:1: "
            "mutable static declaration forbidden",
            joined,
        )

    def test_rejects_all_legacy_eoc_patterns_including_relocations(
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
            "local function f(ctx) return H.run_eoc('EOC_OLD', ctx) end\n",
        )
        subprocess.run(["git", "add", "-A"], cwd=root, check=True)
        subprocess.run(
            ["git", "commit", "-q", "-m", "base"], cwd=root, check=True
        )

        (root / old_lua).unlink()
        self.write(
            root,
            "data/mods/dda/eoc_portal.lua",
            "local function f(ctx) return H.run_eoc('EOC_OLD', ctx) end\n"
            "local function g(ctx) return H.test_eoc('EOC_T', ctx) end\n"
            "local function h(ctx) return H.schedule_eoc(1, 'eoc:X') end\n"
            "E.run['A'] = function() end\n"
            "E.cond['B'] = function() return true end\n"
            "COND['C'] = function() return true end\n"
            "EOC['D'] = function(ctx) ctx.vars.x = 1 end\n"
            'local function s(ctx) H.set_var("context", nil, ctx, "k", 1) '
            "end\n"
            "local function s2(ctx) H.set_var('context', nil, ctx, 'k', 2) "
            "end\n"
            'local eg = "eoc_glob:TICK"\n',
        )
        report = run_fast_gate(root, files=None, base="HEAD")
        self.assertFalse(report.passed)
        self.assertEqual(len(report.errors), 10, report.errors)

        # Comments and non-legacy keys (eoc_glob_started:, eoc_deact:)
        # must pass.
        self.write(
            root,
            "data/mods/dda/eoc_portal.lua",
            "-- H.run_eoc('EOC_OLD')\n"
            "local hooks = require('ccb_hooks')\n"
            "hooks.every {\n"
            "    id = 'dda:portal_storm.tick',\n"
            "    scope = 'world',\n"
            "    interval = 10,\n"
            "    start_key = 'eoc_glob_started:PORTAL_TICK',\n"
            "    deact_key = 'eoc_deact:PORTAL_TICK',\n"
            "}\n",
        )
        clean_report = run_fast_gate(root, files=None, base="HEAD")
        self.assertTrue(clean_report.passed, clean_report.errors)

    def test_validates_hook_ids_prefixes_params_migrations_and_ratchet(
        self,
    ) -> None:
        import json

        root = self.make_repo()
        self.write(
            root,
            "ai/refactor/ratchet.json",
            json.dumps(
                {
                    "schema_version": 2,
                    "lua_eoc_ratchet": {
                        "mods": {"dda": 0},
                        "lua_helpers": {
                            "data/lua/ccb_runtime_helpers.lua": 0,
                        },
                    },
                }
            ),
        )
        self.write(
            root,
            "data/mods/dda/mod.lua",
            'local ccb = require("ccb")\n'
            'return ccb.ModDefinition { id = "ccb" }\n',
        )
        valid_dda = self.write(
            root,
            "data/mods/dda/logic/portal.lua",
            "local hooks = require('ccb_hooks')\n"
            "hooks.define {\n"
            "    id = 'dda:portal_storm.worsen',\n"
            "    kind = 'action',\n"
            "    params = { actor = 'creature' },\n"
            "    run = function(p) return true end,\n"
            "}\n"
            "hooks.override('xedra:fae.stare', "
            "{ run = function(p) return true end })\n"
            "hooks.wrap('mom:psi.focus', "
            "function(next, p) return next(p) end)\n"
            "hooks.on('isolation_protocol:core.ready', function() end)\n"
            "hooks.emit('desert_region:sand.blow', { level = 1 })\n"
            "hooks.call('perk_melee:strike.hit', { actor = nil })\n"
            "hooks.query('xedrawood:fae.can_sing', { actor = nil })\n"
            "hooks.schedule(5, 'dda:portal_storm.worsen', { level = 2 })\n",
        )
        valid_mig = self.write(
            root,
            "data/mods/dda/migrations/task_handlers.lua",
            "local ccb = require('ccb')\n"
            "local task_migrations = require('std.task_migrations')\n"
            "ccb.runtime.migrate_task_handler('ccb', 'eoc:OLD', "
            "function(old)\n"
            "    return { handler_id = '__ccb_hook_task', "
            "payload_version = 1,\n"
            "             payload = { hook_id = 'dda:portal_storm.worsen', "
            "args = old } }\n"
            "end)\n"
            "task_migrations.migrate_world_every('ccb', 'eoc_glob:TICK', "
            "'dda:portal_storm.worsen')\n"
            "task_migrations.retire_tasks("
            "{ { 'no_hope', 'eoc:SHADOW_OLD' } })\n",
        )
        valid_std_mig = self.write(
            root,
            "data/lua/std/task_migrations.lua",
            "local ccb = require('ccb')\n"
            "local M = {}\n"
            "function M.install_default_migrations()\n"
            "    ccb.runtime.migrate_task_handler('ccb', "
            "'eoc:EOC_RESET_DREAM_COUNTER', function() return {} end)\n"
            "end\n"
            "return M\n",
        )
        ok_report = run_fast_gate(
            root,
            files=[valid_dda, valid_mig, valid_std_mig],
            added_files=set(),
        )
        self.assertTrue(ok_report.passed, ok_report.errors)

        bad_hooks = self.write(
            root,
            "data/mods/dda/logic/bad_hooks.lua",
            "local hk = require('ccb_hooks')\n"
            "hk.define { id = 'dda:missing_params.act', "
            "run = function() end }\n"
            "hk.define { id = 'ccb:bad_alias.act', params = {} }\n"
            "hk.define { id = 'xedra:wrong_owner.act', params = {} }\n"
            "hk.call('BadUpper:dom.act', {})\n"
            "hk.query('dda:no_dot', {})\n"
            "hk.schedule(10, 'mindovermatter:not_normalized.act', {})\n"
            "hk.every { id = 'unknown_mod:tick.loop', interval = 10 }\n",
        )
        bad_mig = self.write(
            root,
            "data/mods/Magiclysm/migrations/task_handlers.lua",
            "local hooks = require('ccb_hooks')\n"
            "local transition = require('ccb_hooks_transition')\n"
            "hooks.define { id = 'magiclysm:bad.hook', params = {} }\n"
            "ccb.tasks.after(1, 'tick', {}, 1, 'world')\n"
            "H.run_eoc('EOC_BAD')\n"
            "some_gameplay_fn()\n",
        )
        bad_ratchet_mod = self.write(
            root,
            "data/mods/dda/legacy_existing.lua",
            "local function x() return H.run_eoc('E1') end\n",
        )
        bad_helper = self.write(
            root,
            "data/lua/ccb_runtime_helpers.lua",
            "local function a() return ccb.runtime.call_eoc('EOC_A', {}) "
            "end\n",
        )
        bad_bridge = self.write(
            root,
            "data/lua/ccb_hooks_transition.lua",
            "local function call_old(ctx) return H.run_eoc('EOC_A', ctx) "
            "end\n",
        )
        bad_std_mig = self.write(
            root,
            "data/lua/std/task_migrations.lua",
            "local function f() return ccb.runtime.call_eoc('EOC_X', {}) "
            "end\n",
        )
        bad_report = run_fast_gate(
            root,
            files=[
                bad_hooks,
                bad_mig,
                bad_ratchet_mod,
                bad_helper,
                bad_bridge,
                bad_std_mig,
            ],
            added_files=set(),
        )
        self.assertFalse(bad_report.passed)
        joined = "\n".join(bad_report.errors)
        self.assertIn("requires a non-nil 'params' table", joined)
        self.assertIn("unknown/unnormalized hook prefix 'ccb'", joined)
        self.assertIn("must use owning mod prefix 'dda:'", joined)
        self.assertIn("invalid hook ID 'BadUpper:dom.act'", joined)
        self.assertIn("invalid hook ID 'dda:no_dot'", joined)
        self.assertIn(
            "unknown/unnormalized hook prefix 'mindovermatter'", joined
        )
        self.assertIn("unknown/unnormalized hook prefix 'unknown_mod'", joined)
        self.assertIn(
            "obsolete 'ccb_hooks_transition' forbidden; "
            "use 'std.task_migrations'",
            joined,
        )
        self.assertIn(
            "hooks.define forbidden in migrations/task_handlers.lua", joined
        )
        self.assertIn(
            "'ccb.tasks.after' forbidden in migrations/task_handlers.lua",
            joined,
        )
        self.assertIn(
            "legacy EOC logic forbidden inside migrations/task_handlers.lua",
            joined,
        )
        self.assertIn(
            "only allows migrate_task_handler/retirement rules, "
            "got 'some_gameplay_fn'",
            joined,
        )
        self.assertIn(
            "data/mods/dda: legacy EOC count 1 exceeds ratchet max 0", joined
        )
        self.assertIn(
            "data/lua/ccb_runtime_helpers.lua: legacy EOC count 1 exceeds "
            "ratchet max 0",
            joined,
        )
        self.assertIn(
            "data/lua/ccb_hooks_transition.lua: obsolete transition bridge "
            "file is forbidden",
            joined,
        )
        self.assertIn(
            "data/lua/std/task_migrations.lua:1: legacy EOC / transition "
            "call forbidden",
            joined,
        )

    def test_rejects_retired_math_function_and_content_eoc_definitions(
        self,
    ) -> None:
        root = self.make_repo()
        bad_math = self.write(
            root,
            "data/mods/dda/bad_math.lua",
            "-- content.MathFunction in comment is ignored\n"
            "local ccb = require('ccb')\n"
            "ccb.content.MathFunction("
            "{ id = 'm', arguments = 1, expression = '1' })\n"
            "local direct = MathFunction\n"
            "ccb.content.edit_math_function('m')\n",
        )
        bad_eoc = self.write(
            root,
            "data/mods/dda/bad_eoc.lua",
            "-- type = 'effect_on_condition' in comment is ignored\n"
            "local content = require('ccb').content\n"
            "content.define {\n"
            "    { type = 'effect_on_condition', id = 'EOC_BAD' },\n"
            "}\n"
            "content.define_effect_on_condition({ id = 'EOC_DEF' })\n"
            "content.effect_on_condition({ id = 'EOC_CALL' })\n",
        )
        ok_lua = self.write(
            root,
            "data/mods/dda/ok_stage5.lua",
            "local content = require('ccb').content\n"
            "local function handler_ok(ctx) return ctx.experience or 0 end\n"
            "content.MagicType({ id = 'arcane' }):progression('h1', 'h2')\n",
        )
        bad_report = run_fast_gate(
            root, files=[bad_math, bad_eoc], added_files=set()
        )
        self.assertFalse(bad_report.passed)
        joined = "\n".join(bad_report.errors)
        self.assertEqual(
            joined.count("retired MathFunction API is forbidden in Lua"),
            3,
            joined,
        )
        self.assertEqual(
            joined.count(
                "content effect_on_condition definition is forbidden in Lua"
            ),
            3,
            joined,
        )
        ok_report = run_fast_gate(root, files=[ok_lua], added_files=set())
        self.assertTrue(ok_report.passed, ok_report.errors)

    def test_enforces_zero_slice_filenames_unconditionally_and_repo_wide(
        self,
    ) -> None:
        root = self.make_repo()
        clean_cpp = self.write(
            root,
            "src/domains/game/clean_module.cpp",
            "int ok() { return 1; }\n",
        )
        vendored_slice = self.write(
            root,
            "src/third-party/vendor_split_01.cpp",
            "int v() { return 0; }\n",
        )
        ok_report = run_fast_gate(
            root, files=[clean_cpp, vendored_slice], added_files=set()
        )
        self.assertTrue(ok_report.passed, ok_report.errors)

        existing_src = self.write(
            root,
            "src/domains/game/legacy_split_helper.cpp",
            "int a() { return 1; }\n",
        )
        existing_test = self.write(
            root,
            "tests/legacy_part2.cpp",
            'TEST_CASE("x") { CHECK(true); }\n',
        )
        # Existing (non-added) slice files are rejected unconditionally.
        mod_report = run_fast_gate(
            root, files=[existing_src, existing_test], added_files=set()
        )
        self.assertFalse(mod_report.passed)
        mod_joined = "\n".join(mod_report.errors)
        self.assertIn(
            "legacy_split_helper.cpp: slice-style filename", mod_joined
        )
        self.assertIn("legacy_part2.cpp: slice-style filename", mod_joined)
        self.assertNotIn("vendor_split_01.cpp", mod_joined)

        # Whole-repo invariant catches untouched slice files even when only a
        # clean file (or empty list) is passed.
        repo_report = run_fast_gate(root, files=[clean_cpp], added_files=set())
        self.assertFalse(repo_report.passed)
        repo_joined = "\n".join(repo_report.errors)
        self.assertIn(
            "legacy_split_helper.cpp: slice-style filename", repo_joined
        )
        self.assertIn("legacy_part2.cpp: slice-style filename", repo_joined)

        empty_report = run_fast_gate(root, files=[], added_files=set())
        self.assertFalse(empty_report.passed)
        self.assertEqual(len(empty_report.errors), 2, empty_report.errors)

        # Live repository permanently holds zero mechanical slice files.
        self.assertEqual(find_mechanical_slice_files(REPO_ROOT), [])


if __name__ == "__main__":
    unittest.main()
