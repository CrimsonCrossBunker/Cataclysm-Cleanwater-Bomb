#!/usr/bin/env python3
"""Tests for tools/agent/apply_master_eoc_deltas.py."""

from __future__ import annotations

from contextlib import redirect_stdout
import io
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest


AGENT_DIR = Path(__file__).resolve().parent
REPO_ROOT = AGENT_DIR.parents[1]
if str(AGENT_DIR) not in sys.path:
    sys.path.insert(0, str(AGENT_DIR))

import apply_master_eoc_deltas as eoc_deltas  # noqa: E402


BANISHED_FIXTURE = (
    'local ccb = require("ccb")\n'
    "return function(E, H)\n"
    "    local EOC = E.run\n"
    '    EOC["EOC_BANISH_SELF"] = function(ctx)\n'
    '    H.eoc_cast_spell(H.u(ctx), "BEGONE_SHADOW", false, nil)\n'
    "    return true\n"
    "    end\n"
    "end\n"
)

DEFENSE_FIXTURE = (
    'local ccb = require("ccb")\n'
    "return function(E, H)\n"
    "    local EOC = E.run\n"
    "    local COND = E.cond\n"
    '    COND["DEFENSE_MODE_WAVE_SPECIAL_DECIDER"] = function(ctx)\n'
    '        return (((H.global_var_num("wave_number") == 30) '
    'or (H.global_var_num("wave_number") == 50))) == true\n'
    "    end\n"
    '    EOC["DEFENSE_MODE_WAVE_SPECIAL_DECIDER"] = function(ctx)\n'
    '    if (((H.global_var_num("wave_number") == 30) '
    'or (H.global_var_num("wave_number") == 50))) then\n'
    '        H.run_eoc("DEFENSE_MODE_WAVE_SPECIAL_MILITARY", '
    "ctx, nil, nil, nil)\n"
    '        H.run_eoc("DEFENSE_MODE_WAVE_SPECIAL_SHADOW", '
    "ctx, nil, nil, nil)\n"
    "        return true\n"
    "    end\n"
    "    return false\n"
    "    end\n"
    '    COND["DEFENSE_MODE_WAVE_SPECIAL_SHADOW"] = function(ctx)\n'
    '        return ((H.global_var_num("wave_number") == 50)) == true\n'
    "    end\n"
    '    EOC["DEFENSE_MODE_WAVE_SPECIAL_SHADOW"] = function(ctx)\n'
    '    if ((H.global_var_num("wave_number") == 50)) then\n'
    "        return true\n"
    "    end\n"
    "    return false\n"
    "    end\n"
    '    COND["DEFENSE_MODE_WAVE_SPAWN_DINOS"] = function(ctx)\n'
    '        return ((H.global_var_num("dinos_allowed") == 1)) == true\n'
    "    end\n"
    "end\n"
)

DIALOGUE_FIXTURE = (
    'ccb.runtime.handler("dlg_p_xedra_evolved_7ca7adc11f7e", function(ctx)\n'
    '    return (H.global_var_num("Boann_Quests_Completed") < 10)\n'
    "end)\n\n"
    'ccb.runtime.handler("dlg_p_xedra_evolved_04093a51dc35", function(ctx)\n'
    '    return (H.global_var_num("Boann_Quests_Completed") >= 10)\n'
    "end)\n\n"
    'ccb.runtime.handler("dlg_p_xedra_evolved_4df51e8438f5", function(ctx)\n'
    '    return (H.global_var_num("Boann_Quests_Accepted") == 10)\n'
    "end)\n\n"
    'ccb.runtime.handler("dlg_p_xedra_evolved_1f936a76f1ea", function(ctx)\n'
    '    return H.char_has_mission(H.u(ctx), '
    '"MISSION_GET_SHADOW_SINGULARITY_PIECE_FOR_BOANN")\n'
    "end)\n\n"
    'ccb.runtime.handler("dlg_a_xedra_evolved_f5ff0d9bcf33", function(ctx)\n'
    '    H.consume_item(H.u(ctx), "shadow_singularity_piece", 1, 0)\n'
    "end)\n"
)

XEDRA_H04_FIXTURE = (
    'local ccb = require("ccb")\n'
    "return function(E, H)\n"
    "    local EOC = E.run\n"
    "    local COND = E.cond\n"
    '    EOC["EOC_LIEUTENANT_SPAWN_SHADOW_NOW"] = function(ctx)\n'
    "    return true\n"
    "    end\n"
    '    COND["EOC_SHADOW_SPAWN_CONDITIONS_XE_EFFECTS"] = function(ctx)\n'
    "        return true\n"
    "    end\n"
    '    EOC["EOC_SHADOW_SPAWN_CONDITIONS_XE_EFFECTS"] = function(ctx)\n'
    "    return true\n"
    "    end\n"
    '    COND["EOC_LIEUTENANT_SHADOW_WITHDRAWS_FOR_NOW"] = function(ctx)\n'
    "        return false\n"
    "    end\n"
    '    EOC["EOC_LIEUTENANT_SHADOW_WITHDRAWS_FOR_NOW"] = function(ctx)\n'
    "    return false\n"
    "    end\n"
    '    EOC["EOC_ANATHEMA_WITHDRAWS_FOR_NOW"] = function(ctx)\n'
    '        H.run_eoc("EOC_KILL_SHADOW", ctx, nil, nil, nil)\n'
    "        return true\n"
    "    end\n"
    "end\n"
)

DDA_RUNTIME_FIXTURE = (
    'ccb.runtime.handler("eoc_ev:character_kills_monster", function(p)\n'
    "    local ctx = H.ctx_new(nil, nil, {})\n"
    '    H.run_eoc("EOC_SINGULARITY_RECLAIMER_CHECK_KILL_AMOUNT", ctx)\n'
    "end)\n"
    'ccb.runtime.on("game:character_kills_monster", '
    '"eoc_ev:character_kills_monster")\n'
    'ccb.runtime.handler("eoc_ev:game_start", function(p)\n'
    "    local ctx = H.ctx_new(nil, nil, {})\n"
    '    H.run_eoc("EOC_START_SCARLET_STORM", ctx)\n'
    '    H.run_eoc("EOC_SINGULARITY_RECLAIMER_SETUP", ctx)\n'
    "end)\n"
    'ccb.runtime.on("game:game_start", "eoc_ev:game_start")\n'
    'ccb.runtime.handler("eoc_glob:EOC_LIEUTENANT_ACTIVATE_SHADOW", '
    "function(_)\n"
    '    H.run_eoc("EOC_LIEUTENANT_ACTIVATE_SHADOW", ctx)\n'
    "end)\n"
    'ccb.runtime.handler("eoc_glob:_init_all", function(_)\n'
    '    if not ccb.state.world.get('
    '"eoc_glob_started:EOC_LIEUTENANT_ACTIVATE_SHADOW") then\n'
    '        ccb.state.world.set('
    '"eoc_glob_started:EOC_LIEUTENANT_ACTIVATE_SHADOW", true)\n'
    "    end\n"
    '    if not ccb.state.world.get("eoc_glob_started:OTHER") then\n'
    '        ccb.state.world.set("eoc_glob_started:OTHER", true)\n'
    "    end\n"
    "end)\n"
)

NATIVE_EFFECTS_FIXTURE = (
    "content.add(content.EffectType {\n"
    '    id = "absorbed_pupating",\n'
    "})\n\n"
    "content.add(content.EffectType {\n"
    '    id = "Shadow_Reveal",\n'
    '    rating = "bad",\n'
    "}\n"
    '    :enchantment("INLINE_ENCH_Shadow_Reveal_0"))\n\n'
    "content.add(content.EffectType {\n"
    '    id = "yrax_overcharged",\n'
    "})\n"
)

TERRAIN_FIXTURE = (
    'content.add(content.TerrainTransform { id = "keep_me" }\n'
    "    :terrain {\n"
    '        inputs = { "t_floor" },\n'
    "    })\n\n"
    "-- Yes this is a giant list of terrain.\n"
    'content.add(content.TerrainTransform { id = "ltnt_grass_drain" }\n'
    "    :terrain {\n"
    '        inputs = { "t_grass" },\n'
    "    })\n\n"
    'content.add(content.TerrainTransform { id = "ltnt_tree_drain" }\n'
    "    :terrain {\n"
    '        inputs = { "t_tree" },\n'
    "    })\n\n"
    'content.add(content.TerrainTransform { id = "ter_local" })\n'
)

SNIPPETS_FIXTURE = (
    "do\n"
    '    local category = ccb.content.SnippetCategory '
    '{ id = "Shadow_Warnings_Snippets_early" }\n'
    '    category:text("a")\n'
    "    ccb.content.add(category)\n"
    "end\n\n"
    "do\n"
    '    local category = ccb.content.SnippetCategory { id = "hint" }\n'
    '    category:text("b")\n'
    "    ccb.content.add(category)\n"
    "end\n"
)


def _run_quiet(argv: list[str]) -> int:
    with redirect_stdout(io.StringIO()):
        return eoc_deltas.main(argv)


def _populate_synthetic_repo(root: Path) -> None:
    files = {
        "data/json/monsters/singularities.data.lua": "-- dead\n",
        "data/mods/dda/eoc_handlers_09.lua": BANISHED_FIXTURE,
        "data/mods/dda/eoc_handlers_10.lua": (
            'return function(E, H)\n    local EOC = E.run\n'
            '    EOC["EOC_LIEUTENANT_SPAWN_SHADOW_NOW"] = function(ctx)\n'
            "    end\nend\n"
        ),
        "data/mods/dda/eoc_handlers_11.lua": (
            'return function(E, H)\n    local EOC = E.run\n'
            '    EOC["EOC_KILL_SHADOW"] = function(ctx)\n    end\nend\n'
        ),
        "data/mods/dda/eoc_runtime.lua": DDA_RUNTIME_FIXTURE,
        "data/mods/dda/eoc_spells.lua": (
            'ccb.runtime.handler("w16b_sp_imp_dda_dfa1f5d72601", '
            "function(p)\nend)\n"
        ),
        "data/mods/Defense_Mode/eoc_handlers_01.lua": DEFENSE_FIXTURE,
        "data/mods/MindOverMatter/eoc_handlers_04.lua": (
            "return function(E, H)\n    local COND = E.cond\n"
            '    COND["EOC_LIEUTENANT_SPAWN_SHADOW_PREP"] = function(ctx)\n'
            "    end\nend\n"
        ),
        "data/mods/No_Hope/eoc_handlers_01.lua": (
            "return function(E, H)\n    local COND = E.cond\n"
            '    COND["EOC_LIEUTENANT_SPAWN_SHADOW"] = function(ctx)\n'
            "    end\nend\n"
        ),
        "data/mods/No_Hope/eoc_runtime.lua": (
            'ccb.runtime.handler("eoc_glob:EOC_LIEUTENANT_SPAWN_SHADOW", '
            "function(_)\nend)\n"
        ),
        "data/mods/aftershock_exoplanet/eoc_handlers_03.lua": (
            "return function(E, H)\n    local COND = E.cond\n"
            '    COND["EOC_LIEUTENANT_SPAWN_SHADOW"] = function(ctx)\n'
            "    end\nend\n"
        ),
        "data/mods/aftershock_exoplanet/eoc_runtime.lua": (
            'ccb.runtime.handler("eoc_glob:EOC_LIEUTENANT_SPAWN_SHADOW", '
            "function(_)\nend)\n"
        ),
        "data/mods/innawood/eoc_handlers_01.lua": (
            "return function(E, H)\n    local COND = E.cond\n"
            '    COND["EOC_LIEUTENANT_ACTIVATE_SHADOW"] = function(ctx)\n'
            "    end\nend\n"
        ),
        "data/mods/innawood/eoc_runtime.lua": (
            'ccb.runtime.handler("eoc_glob:EOC_LIEUTENANT_ACTIVATE_SHADOW", '
            "function(_)\nend)\n"
        ),
        "data/mods/Xedra_Evolved/dialogue_handlers.lua": DIALOGUE_FIXTURE,
        "data/mods/Xedra_Evolved/eoc_handlers_01.lua": (
            "return function(E, H)\n    local COND = E.cond\n"
            '    COND["EOC_LIEUTENANT_SPAWN_SHADOW_MESSAGE"] = function(ctx)\n'
            "    end\nend\n"
        ),
        "data/mods/Xedra_Evolved/eoc_handlers_04.lua": XEDRA_H04_FIXTURE,
        "data/mods/Xedra_Evolved/eoc_runtime.lua": (
            'ccb.runtime.handler('
            '"eoc_glob:EOC_LIEUTENANT_SHADOW_WITHDRAWS_FOR_NOW", '
            "function(_)\nend)\n"
        ),
        "data/mods/dda/native_effects.lua": NATIVE_EFFECTS_FIXTURE,
        "data/mods/dda/effect_enchantments.lua": (
            'content.add(content.Enchantment '
            '{ id = "INLINE_ENCH_Shadow_Reveal_0" }\n'
            '    :value("LUMINATION", { add = 10 }))\n'
        ),
        "data/mods/dda/monster_attack_predicates.lua": (
            'ccb.runtime.handler('
            '"allow_lieutenant_shadow_ltnt_illuminate_you", '
            "function(a)\nend)\n"
        ),
        "data/mods/dda/terrain_transforms.lua": TERRAIN_FIXTURE,
        "data/mods/dda/monster_groups.lua": (
            'content.add(content.MonsterGroup '
            '{ id = "GROUP_AMALGAMATIONS_SPAWNED" }\n'
            '    :monster("mon_amalgamation_swarmer", 20, 1, 1, 1))\n'
        ),
        "data/mods/dda/snippets.lua": SNIPPETS_FIXTURE,
    }
    for rel, content in files.items():
        path = root / rel
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(content, encoding="utf-8")


class SyntheticDeltaTests(unittest.TestCase):
    """Unit tests covering individual transforms and CLI behavior."""

    def test_banishment_and_defense_mode(self) -> None:
        res_b = eoc_deltas.transform_dda_h09(BANISHED_FIXTURE)
        self.assertEqual(res_b.status, "pending")
        self.assertIsNotNone(res_b.new_text)
        self.assertIn('"SPELL_BANISH_SELF"', res_b.new_text)
        self.assertIn('EOC["EOC_BANISH_TARGET_MONSTER"]', res_b.new_text)
        self.assertEqual(
            eoc_deltas.transform_dda_h09(res_b.new_text).status, "applied"
        )

        res_d = eoc_deltas.transform_defense_mode(DEFENSE_FIXTURE)
        self.assertEqual(res_d.status, "pending")
        self.assertNotIn("wave_number\") == 50", res_d.new_text)
        self.assertNotIn("DEFENSE_MODE_WAVE_SPECIAL_SHADOW", res_d.new_text)
        self.assertIn("DEFENSE_MODE_WAVE_SPAWN_DINOS", res_d.new_text)
        self.assertEqual(
            eoc_deltas.transform_defense_mode(res_d.new_text).status,
            "applied",
        )

    def test_xedra_dialogue_and_anathema(self) -> None:
        res_dlg = eoc_deltas.transform_xedra_dialogue(DIALOGUE_FIXTURE)
        self.assertEqual(res_dlg.status, "pending")
        self.assertIn("< 9", res_dlg.new_text)
        self.assertIn(">= 9", res_dlg.new_text)
        self.assertIn("== 9", res_dlg.new_text)
        self.assertNotIn("1f936a76f1ea", res_dlg.new_text)
        self.assertNotIn("f5ff0d9bcf33", res_dlg.new_text)
        self.assertEqual(
            eoc_deltas.transform_xedra_dialogue(res_dlg.new_text).status,
            "applied",
        )

        res_xe4 = eoc_deltas.transform_xedra_h04(XEDRA_H04_FIXTURE)
        self.assertEqual(res_xe4.status, "pending")
        self.assertNotIn("EOC_LIEUTENANT_SPAWN_SHADOW_NOW", res_xe4.new_text)
        self.assertIn("EOC_BANISH_TARGET_MONSTER", res_xe4.new_text)
        self.assertIn("Vampire_Anathema", res_xe4.new_text)
        self.assertEqual(
            eoc_deltas.transform_xedra_h04(res_xe4.new_text).status, "applied"
        )

    def test_coupled_data_and_runtime_stripping(self) -> None:
        cleaned, rem = eoc_deltas.strip_content_add_blocks(
            NATIVE_EFFECTS_FIXTURE, frozenset({"Shadow_Reveal"})
        )
        self.assertEqual(rem, {"Shadow_Reveal"})
        self.assertNotIn("Shadow_Reveal", cleaned)
        self.assertIn("absorbed_pupating", cleaned)
        self.assertIn("yrax_overcharged", cleaned)

        ter_clean, ter_rem = eoc_deltas.strip_content_add_blocks(
            TERRAIN_FIXTURE,
            frozenset({"ltnt_grass_drain", "ltnt_tree_drain"}),
            "-- Yes this is a giant list of terrain.",
        )
        self.assertEqual(ter_rem, {"ltnt_grass_drain", "ltnt_tree_drain"})
        self.assertNotIn("giant list", ter_clean)
        self.assertIn("keep_me", ter_clean)
        self.assertIn("ter_local", ter_clean)

        rt_clean, rt_ev = eoc_deltas.strip_event_eoc_calls(
            DDA_RUNTIME_FIXTURE,
            frozenset({
                "EOC_SINGULARITY_RECLAIMER_CHECK_KILL_AMOUNT",
                "EOC_SINGULARITY_RECLAIMER_SETUP",
            }),
        )
        self.assertEqual(
            rt_ev,
            {
                "EOC_SINGULARITY_RECLAIMER_CHECK_KILL_AMOUNT",
                "EOC_SINGULARITY_RECLAIMER_SETUP",
            },
        )
        self.assertNotIn("eoc_ev:character_kills_monster", rt_clean)
        self.assertIn("EOC_START_SCARLET_STORM", rt_clean)

    def test_cli_workflow_and_missing_target_error(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            self.assertEqual(
                _run_quiet(["--check", "--target-root", td]), 2
            )
            _populate_synthetic_repo(root)
            self.assertEqual(
                _run_quiet(["--dry-run", "--target-root", td]), 0
            )
            self.assertTrue(
                (root / "data/json/monsters/singularities.data.lua").exists()
            )
            self.assertEqual(
                _run_quiet(["--check", "--target-root", td]), 1
            )
            self.assertEqual(
                _run_quiet(["--apply", "--target-root", td]), 0
            )
            self.assertFalse(
                (root / "data/json/monsters/singularities.data.lua").exists()
            )
            self.assertEqual(
                _run_quiet(["--check", "--target-root", td]), 0
            )
            self.assertEqual(
                _run_quiet(["--apply", "--target-root", td]), 0
            )


class RealRepoDeltaTests(unittest.TestCase):
    """Integration test against a temporary copy of real repository targets."""

    def test_real_repo_temp_apply_idempotency_and_luac(self) -> None:
        if not (REPO_ROOT / "data/mods/dda/eoc_handlers_09.lua").is_file():
            self.skipTest("repo data files not present")
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            for rel in eoc_deltas.OBSOLETE_FILES:
                src = REPO_ROOT / rel
                if src.exists():
                    (root / rel).parent.mkdir(parents=True, exist_ok=True)
                    shutil.copy2(src, root / rel)
            for rel, _ in eoc_deltas.build_transforms():
                src = REPO_ROOT / rel
                (root / rel).parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(src, root / rel)

            # BatchA deltas are already applied on the live repository copy, so
            # --check returns 0 and subsequent --apply remains idempotent.
            self.assertEqual(
                _run_quiet(["--check", "--target-root", td]), 0
            )
            self.assertEqual(
                _run_quiet(["--apply", "--target-root", td]), 0
            )
            self.assertEqual(
                _run_quiet(["--check", "--target-root", td]), 0
            )

            before = {
                p.relative_to(root): p.read_bytes()
                for p in root.rglob("*.lua")
            }
            self.assertEqual(
                _run_quiet(["--apply", "--target-root", td]), 0
            )
            after = {
                p.relative_to(root): p.read_bytes()
                for p in root.rglob("*.lua")
            }
            self.assertEqual(before, after)

            luac = shutil.which("luac5.4") or "/usr/bin/luac5.4"
            if Path(luac).is_file():
                lua_paths = [str(p) for p in sorted(root.rglob("*.lua"))]
                proc = subprocess.run(
                    [luac, "-p", *lua_paths],
                    cwd=td,
                    capture_output=True,
                    text=True,
                    check=False,
                )
                self.assertEqual(proc.returncode, 0, proc.stderr)


if __name__ == "__main__":
    unittest.main()
