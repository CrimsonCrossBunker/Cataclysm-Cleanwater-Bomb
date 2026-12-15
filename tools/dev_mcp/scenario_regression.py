#!/usr/bin/env python3
"""Fixed-seed headless MCP scenario regression suite against cataclysm-tiles.
"""

from __future__ import annotations

import argparse
from dataclasses import dataclass
import json
import os
from pathlib import Path
import shutil
import sys
import tempfile
from typing import Any, Callable

SCRIPT_DIR = Path(__file__).resolve().parent
if str(SCRIPT_DIR) not in sys.path:
    sys.path.insert(0, str(SCRIPT_DIR))

from smoke_e2e import (  # noqa: E402
    DEFAULT_SERVER,
    McpStdioClient,
    resolve_default_binary,
)


REPO_ROOT = SCRIPT_DIR.parents[1]


@dataclass(frozen=True)
class ScenarioReport:
    """Summary of a completed scenario regression run."""

    seed: int
    world_name: str
    initial_snapshot: dict[str, Any]
    post_save_snapshot: dict[str, Any]
    post_reload_snapshot: dict[str, Any]
    zeus_tile_before: str
    zeus_tile_edited: str
    zeus_tile_undone: str
    total_debugmsg_count: int


def normalize_snapshot_for_determinism(
    snapshot: dict[str, Any],
) -> dict[str, Any]:
    """Extract deterministic gameplay fields from a ccb_snapshot payload."""
    player = snapshot.get("player", {})
    inventory = sorted(
        (str(it.get("id", "")), int(it.get("charges", 1)))
        for it in player.get("inventory", [])
    )
    return {
        "turn": int(snapshot.get("turn", 0)),
        "world_name": str(snapshot.get("world_name", "")),
        "player_name": str(player.get("name", "")),
        "pos_abs": dict(player.get("pos_abs", {})),
        "str": int(player.get("str", 0)),
        "dex": int(player.get("dex", 0)),
        "int": int(player.get("int", 0)),
        "per": int(player.get("per", 0)),
        "hp_cur": int(player.get("hp_cur", 0)),
        "hp_max": int(player.get("hp_max", 0)),
        "in_vehicle": bool(player.get("in_vehicle", False)),
        "wielded": str(player.get("wielded", "")),
        "traits": sorted(str(t) for t in player.get("traits", [])),
        "inventory": inventory,
    }


def assert_save_reload_equivalence(
    before: dict[str, Any], after: dict[str, Any]
) -> None:
    """Assert key deterministic fields survive save -> stop -> reload."""
    norm_before = normalize_snapshot_for_determinism(before)
    norm_after = normalize_snapshot_for_determinism(after)
    if norm_before != norm_after:
        raise AssertionError(
            "Save/reload snapshot mismatch:\n"
            f"before={json.dumps(norm_before, sort_keys=True)}\n"
            f"after={json.dumps(norm_after, sort_keys=True)}"
        )


def _enter_new_world(client: Any) -> dict[str, Any]:
    screen = client.call_tool("ccb_screen_text", {})
    non_empty = [line for line in screen.get("lines", []) if line.strip()]
    joined = "\n".join(non_empty)
    if (
        "Lua" in joined or
        "Enter" in joined or
        "Space" in joined or
        "MOTD" not in joined
    ):
        client.call_tool(
            "ccb_send_keys", {"keys": ["ENTER"], "wait_ms": 90000}
        )

    client.call_tool(
        "ccb_send_keys", {"keys": ["w", "ENTER", "f", "Y"], "wait_ms": 15000}
    )
    nav = client.call_tool(
        "ccb_send_keys", {"keys": ["n", "d"], "wait_ms": 120000}
    )
    st = client.call_tool("ccb_status", {})
    if not st.get("in_world"):
        raise AssertionError(
            f"Failed to enter new world: status={st}, nav={nav}"
        )
    return st


def _reenter_saved_world(client: Any) -> dict[str, Any]:
    st = client.call_tool("ccb_status", {})
    if st.get("in_world"):
        return st
    screen = client.call_tool("ccb_screen_text", {})
    joined = "\n".join(
        line for line in screen.get("lines", []) if line.strip()
    )
    if (
        "Lua" in joined or
        "Enter" in joined or
        "Space" in joined or
        "MOTD" not in joined
    ):
        client.call_tool(
            "ccb_send_keys", {"keys": ["ENTER"], "wait_ms": 90000}
        )
    st = client.call_tool("ccb_status", {})
    if not st.get("in_world"):
        client.call_tool(
            "ccb_send_keys", {"keys": ["l", "ENTER"], "wait_ms": 90000}
        )
        st = client.call_tool("ccb_status", {})
    if not st.get("in_world"):
        client.call_tool(
            "ccb_send_keys", {"keys": ["ENTER"], "wait_ms": 90000}
        )
        st = client.call_tool("ccb_status", {})
    if not st.get("in_world"):
        raise AssertionError(
            f"Failed to reload saved world: status={st}, screen={screen}"
        )
    return st


def _candidate_passable_offsets(client: Any) -> list[tuple[int, int]]:
    wv = client.call_tool("ccb_world_view", {"radius": 2})
    origin = wv["origin"]
    blocked_terms = (
        "wall",
        "tree",
        "water",
        "pit",
        "void",
        "door",
        "window",
        "fence",
        "curtain",
        "bars",
        "rock",
        "shrub",
    )
    by_coord = {
        (t["pos"]["x"], t["pos"]["y"], t["pos"]["z"]): t
        for t in wv.get("tiles", [])
    }
    occupied = {
        (e["pos"]["x"], e["pos"]["y"], e["pos"]["z"])
        for e in wv.get("entities", [])
        if "pos" in e
    }
    directions = (
        (1, 0),
        (-1, 0),
        (0, 1),
        (0, -1),
        (1, 1),
        (-1, 1),
        (1, -1),
        (-1, -1),
    )
    preferred: list[tuple[int, int]] = []
    for dx, dy in directions:
        coord = (origin["x"] + dx, origin["y"] + dy, origin["z"])
        tile = by_coord.get(coord)
        if not tile or coord in occupied:
            continue
        ter = str(tile.get("terrain_id", ""))
        furn = str(tile.get("furniture_id", ""))
        if (
            ter and
            not any(bad in ter for bad in blocked_terms) and
            furn in ("", "f_null")
        ):
            preferred.append((dx, dy))
    for d in directions:
        if d not in preferred:
            preferred.append(d)
    return preferred


def _tile_terrain(client: Any, pos: dict[str, int]) -> str:
    insp = client.call_tool(
        "ccb_zeus_inspect",
        {"kind": "tile", "x": pos["x"], "y": pos["y"], "z": pos["z"]},
    )
    fields = {f["key"]: f["value"] for f in insp.get("fields", [])}
    terrain = fields.get("terrain_id")
    if not insp.get("ok") or not isinstance(terrain, str) or not terrain:
        raise AssertionError(f"Unexpected zeus_inspect tile response: {insp}")
    return terrain


def _assert_zero_errors(client: Any, stage: str) -> int:
    errs = client.call_tool("ccb_drain_errors", {})
    total = int(errs.get("total_debugmsg_count", -1))
    count = int(errs.get("count", -1))
    if total != 0 or count != 0:
        raise AssertionError(f"Errors detected after {stage}: {errs}")
    return total


def run_scenario(
    binary: Path,
    server: Path,
    *,
    seed: int = 12345,
    timeout_sec: float = 60.0,
    client_factory: Callable[[Path, Path], Any] | None = None,
) -> ScenarioReport:
    """Execute the full deterministic scenario regression through the MCP
    server."""
    tmpdir = Path(tempfile.mkdtemp(prefix="ccb_scenario_reg_"))
    userdir = str(tmpdir / "user") + "/"
    os.makedirs(userdir, exist_ok=True)
    factory = client_factory or (lambda srv, root: McpStdioClient(srv, root))
    client = factory(server, REPO_ROOT)

    try:
        client.rpc(
            "initialize",
            {
                "protocolVersion": "2024-11-05",
                "capabilities": {},
                "clientInfo": {
                    "name": "ccb-scenario-regression",
                    "version": "1.0",
                },
            },
        )
        client.notify("notifications/initialized")

        tools_list = client.rpc("tools/list")
        tool_names = {t["name"] for t in tools_list.get("tools", [])}
        required = {
            "ccb_launch",
            "ccb_connect",
            "ccb_stop",
            "ccb_status",
            "ccb_snapshot",
            "ccb_eval_lua",
            "ccb_send_keys",
            "ccb_drain_errors",
            "ccb_screen_text",
            "ccb_debug_action",
            "ccb_controller",
            "ccb_play_command",
            "ccb_step_turn",
            "ccb_prompt_control",
            "ccb_zeus_inspect",
            "ccb_zeus_command",
            "ccb_world_view",
        }
        missing = sorted(required - tool_names)
        if missing:
            raise AssertionError(f"Missing required MCP tools: {missing}")

        # 1. World init with fixed seed
        launch = client.call_tool(
            "ccb_launch",
            {
                "binary_path": str(binary),
                "userdir": userdir,
                "noverify": True,
                "extra_args": ["--seed", str(seed)],
                "timeout_sec": timeout_sec,
            },
        )
        conn = client.call_tool(
            "ccb_connect", {"info_path": launch["info_path"]}
        )
        if not conn.get("ok"):
            raise AssertionError(f"ccb_connect failed: {conn}")

        st = _enter_new_world(client)
        world_name = str(st.get("world_name", ""))
        assert client.call_tool(
            "ccb_prompt_control",
            {"action": "set_policy", "policy": "first_enabled"},
        )["ok"]
        snap_init = client.call_tool("ccb_snapshot", {"radius": 8})
        print(
            f"[1/8] world init ok (world={world_name!r}, turn={snap_init[(
                'turn'
            )]})"
        )

        # 2. Move
        pos_before_move = snap_init["player"]["pos_abs"]
        dx = dy = 0
        move_res: dict[str, Any] | None = None
        last_move_err: Exception | None = None
        for cand_dx, cand_dy in _candidate_passable_offsets(client):
            try:
                move_res = client.call_tool(
                    "ccb_play_command",
                    {
                        "action": "move_rel",
                        "dx": cand_dx,
                        "dy": cand_dy,
                        "dz": 0,
                    },
                )
                dx, dy = cand_dx, cand_dy
                break
            except RuntimeError as exc:
                last_move_err = exc
        if move_res is None:
            raise AssertionError(
                f"All candidate move_rel offsets failed: {last_move_err}"
            )
        if not move_res.get("ok") or not any(
            ev.get("kind") == "entity_moved"
            for ev in move_res.get("events", [])
        ):
            raise AssertionError(f"move_rel failed: {move_res}")
        snap_after_move = client.call_tool("ccb_snapshot", {"radius": 8})
        pos_after_move = snap_after_move["player"]["pos_abs"]
        if (
            pos_after_move["x"] != pos_before_move["x"] + dx or
            pos_after_move["y"] != pos_before_move["y"] + dy
        ):
            raise AssertionError(
                f"Position mismatch after move: before={pos_before_move}, "
                f"after={pos_after_move}"
            )
        print(f"[2/8] move ok ({pos_before_move} -> {pos_after_move})")

        # 3. Combat (weapon equip + melee strike + cleanup)
        assert client.call_tool(
            "ccb_debug_action",
            {
                "action": "give_item",
                "item_id": "duffelbag",
                "count": 1,
                "wear": True,
            },
        )["ok"]
        assert client.call_tool(
            "ccb_debug_action",
            {"action": "give_item", "item_id": "crowbar", "count": 1},
        )["ok"]
        assert client.call_tool(
            "ccb_play_command", {"action": "wield_item", "item_id": "crowbar"}
        )["ok"]
        z_spawn = client.call_tool(
            "ccb_debug_action",
            {
                "action": "spawn_monster",
                "monster_id": "mon_zombie",
                "dx": 1,
                "dy": 0,
                "radius": 1,
            },
        )
        z_pos = z_spawn["pos_bub"]
        p_bub = snap_after_move["player"]["pos_bub"]
        melee_res = client.call_tool(
            "ccb_play_command",
            {
                "action": "melee_attack",
                "dx": z_pos["x"] - p_bub["x"],
                "dy": z_pos["y"] - p_bub["y"],
                "dz": z_pos["z"] - p_bub["z"],
            },
        )
        if not melee_res.get("ok") or not any(
            ev.get("kind") == "melee_strike"
            for ev in melee_res.get("events", [])
        ):
            raise AssertionError(f"melee_attack failed: {melee_res}")
        assert client.call_tool(
            "ccb_debug_action", {"action": "clear_monsters", "radius": 20}
        )["ok"]
        print("[3/8] combat ok")

        # 4. Craft
        assert client.call_tool(
            "ccb_debug_action",
            {"action": "give_item", "item_id": "sheet_cotton", "count": 1},
        )["ok"]
        craft_res = client.call_tool(
            "ccb_play_command",
            {
                "action": "craft_recipe",
                "recipe_id": "bandages_makeshift",
                "batch": 1,
            },
        )
        if not craft_res.get("ok"):
            raise AssertionError(f"craft_recipe failed: {craft_res}")
        turn_start: int | None = None
        turn_end: int | None = None
        craft_done = False
        assert client.call_tool(
            "ccb_prompt_control", {"action": "set_policy", "policy": "cancel"}
        )["ok"]
        try:
            for _ in range(6):
                step_res = client.call_tool(
                    "ccb_step_turn", {"turns": 10, "process_activities": True}
                )
                if (
                    not step_res.get("ok") or
                    step_res.get("turns_stepped", 0) < 1
                ):
                    raise AssertionError(
                        f"step_turn after craft failed: {step_res}"
                    )
                if turn_start is None:
                    turn_start = int(step_res["turn_before"])
                turn_end = int(step_res["turn_after"])
                snap_craft = client.call_tool("ccb_snapshot", {"radius": 2})
                p_craft = snap_craft.get("player", {})
                inv_ids = {
                    str(it.get("id", ""))
                    for it in p_craft.get("inventory", [])
                }
                if (
                    str(p_craft.get("wielded", "")) != "craft" and
                    "bandages_makeshift" in inv_ids
                ):
                    craft_done = True
                    break
        finally:
            assert client.call_tool(
                "ccb_prompt_control",
                {"action": "set_policy", "policy": "first_enabled"},
            )["ok"]
        if not craft_done:
            raise AssertionError(
                "bandages_makeshift craft did not finish within 60 turns"
            )
        print(f"[4/8] craft ok (turns={turn_start}->{turn_end})")

        # 5. Dialogue
        chef = client.call_tool(
            "ccb_debug_action",
            {
                "action": "spawn_npc",
                "npc_id": "survivor_chef",
                "dx": 1,
                "dy": 0,
                "radius": 4,
            },
        )
        chef_id = chef["actor_id"]
        dlg0 = client.call_tool(
            "ccb_play_command",
            {"action": "dialogue_reply", "session_id": 0, "npc_id": chef_id},
        )
        dview0 = dlg0.get("dialogue", {})
        first_enabled = next(
            (
                r["index"]
                for r in dview0.get("responses", [])
                if r.get("enabled")
            ),
            None,
        )
        if (
            not dlg0.get("ok") or
            dview0.get("session_id", 0) <= 0 or
            first_enabled is None
        ):
            raise AssertionError(f"dialogue start failed: {dlg0}")
        dlg1 = client.call_tool(
            "ccb_play_command",
            {
                "action": "dialogue_reply",
                "session_id": dview0["session_id"],
                "response_index": first_enabled,
            },
        )
        dview1 = dlg1.get("dialogue", {})
        if not dlg1.get("ok"):
            raise AssertionError(f"dialogue advance failed: {dlg1}")
        if dview1.get("session_id", 0) > 0 and dview1.get("responses"):
            close_idx = dview1["responses"][-1]["index"]
            dlg_done = client.call_tool(
                "ccb_play_command",
                {
                    "action": "dialogue_reply",
                    "session_id": dview1["session_id"],
                    "response_index": close_idx,
                },
            )
            if (
                not dlg_done.get("ok") or
                dlg_done.get("dialogue", {}).get("session_id") != 0
            ):
                raise AssertionError(f"dialogue close failed: {dlg_done}")
        print("[5/8] dialogue ok")

        # 6. Vehicle interaction (spawn, inspect, rename, move onto vehicle,
        # interact)
        vx, vy = _candidate_passable_offsets(client)[0]
        p_veh = client.call_tool("ccb_snapshot", {"radius": 1})["player"][
            "pos_abs"
        ]
        veh_lua = f"""
local ccb = require("ccb")
local s = ccb.services
local proto = s.types.id("vehicle_prototype", "bicycle")
local owner = s.types.id("faction", "your_followers")
local candidates = {{
    {{ {vx}, {vy} }},
    {{ {vx * 2}, {vy * 2} }},
    {{ 1, 0 }}, {{ -1, 0 }}, {{ 0, 1 }}, {{ 0, -1 }},
    {{ 2, 0 }}, {{ -2, 0 }}, {{ 0, 2 }}, {{ 0, -2 }},
    {{ 3, 0 }}, {{ -3, 0 }}, {{ 0, 3 }}, {{ 0, -3 }},
}}
local rots = {{ 90, 0 }}
local res, chosen_dx, chosen_dy
for _, off in ipairs(candidates) do
    for _, rot in ipairs(rots) do
        local target = s.coords.tripoint_abs_ms({p_veh[(
            "x"
        )]} + off[1], {p_veh["y"]} + off[2], {p_veh["z"]})
        local attempt = s.vehicles.spawn(
            proto,
            target,
            {{ status = 0, rotation_degrees = rot, owner = owner }}
        )
        if attempt.ok then
            res = attempt
            chosen_dx = off[1]
            chosen_dy = off[2]
            break
        end
    end
    if res then break end
end
if not res then error("Failed to spawn bicycle at any nearby offset") end
local ren = s.vehicles.rename(res.value.handle, "RegressionBike")
if not ren.ok then error(ren.error.message) end
local got = s.vehicles.get(res.value.handle)
if not got.ok then error(got.error.message) end
return got.value.name .. "|" .. chosen_dx .. "|" .. chosen_dy
"""
        veh_eval = client.call_tool("ccb_eval_lua", {"code": veh_lua})
        veh_out = veh_eval.get("output", "")
        if not veh_eval.get("ok") or "RegressionBike" not in veh_out:
            raise AssertionError(f"Vehicle spawn/rename failed: {veh_eval}")
        if "|" in veh_out:
            _vname, sdx, sdy = veh_out.strip().strip('"').split("|", 2)
            rem_x, rem_y = int(sdx.strip()), int(sdy.strip())
        else:
            rem_x, rem_y = vx, vy

        while rem_x != 0 or rem_y != 0:
            step_dx = (1 if rem_x > 0 else -1) if rem_x != 0 else 0
            step_dy = (1 if rem_y > 0 else -1) if rem_y != 0 else 0
            veh_move = client.call_tool(
                "ccb_play_command",
                {"action": "move_rel", "dx": step_dx, "dy": step_dy, "dz": 0},
            )
            if not veh_move.get("ok"):
                raise AssertionError(f"Moving onto vehicle failed: {veh_move}")
            rem_x -= step_dx
            rem_y -= step_dy
        veh_interact = client.call_tool(
            "ccb_play_command",
            {"action": "interact_tile", "dx": 0, "dy": 0, "dz": 0},
        )
        if not veh_interact.get("ok"):
            raise AssertionError(
                f"Vehicle tile interaction failed: {veh_interact}"
            )

        loaded_check_lua = (
            'local ccb = require("ccb")\n'
            "local loaded = ccb.services.vehicles.loaded({ radius = 4 })\n"
            "if not loaded.ok or #loaded.value.items < 1 then error('missing "
            "vehicle') end\n"
            "local names = {}\n"
            "for _, entry in ipairs(loaded.value.items) do names[#names + 1] "
            "= tostring(entry.name) end\n"
            "return table.concat(names, ',')"
        )
        veh_loaded_eval = client.call_tool(
            "ccb_eval_lua", {"code": loaded_check_lua}
        )
        if not veh_loaded_eval.get(
            "ok"
        ) or "RegressionBike" not in veh_loaded_eval.get("output", ""):
            raise AssertionError(
                f"Vehicle loaded verification failed: {veh_loaded_eval}"
            )
        print("[6/8] vehicle interaction ok")

        # 7. Save & reload check
        snap_before_save = client.call_tool("ccb_snapshot", {"radius": 8})
        assert client.call_tool("ccb_debug_action", {"action": "quicksave"})[
            "ok"
        ]
        assert client.call_tool("ccb_debug_action", {"action": "quit_game"})[
            "ok"
        ]
        assert client.call_tool("ccb_stop", {})["ok"]

        relaunch = client.call_tool(
            "ccb_launch",
            {
                "binary_path": str(binary),
                "userdir": userdir,
                "world": world_name,
                "noverify": True,
                "extra_args": ["--seed", str(seed)],
                "timeout_sec": timeout_sec,
            },
        )
        reconn = client.call_tool(
            "ccb_connect", {"info_path": relaunch["info_path"]}
        )
        if not reconn.get("ok"):
            raise AssertionError(f"Reconnect after reload failed: {reconn}")
        _reenter_saved_world(client)
        snap_after_reload = client.call_tool("ccb_snapshot", {"radius": 8})
        assert_save_reload_equivalence(snap_before_save, snap_after_reload)

        veh_after_reload = client.call_tool(
            "ccb_eval_lua", {"code": loaded_check_lua}
        )
        if not veh_after_reload.get(
            "ok"
        ) or "RegressionBike" not in veh_after_reload.get("output", ""):
            raise AssertionError(
                f"Vehicle missing after save/reload: {veh_after_reload}"
            )
        print("[7/8] save/reload check ok")

        # 8. Zeus edit & undo + deterministic verification
        zeus_rel = client.call_tool(
            "ccb_controller",
            {
                "action": "release_zeus",
                "dx": 2,
                "dy": 0,
                "dz": 0,
                "view_radius": 24,
            },
        )
        if zeus_rel.get("mode") != "zeus_observer":
            raise AssertionError(f"Unexpected release_zeus result: {zeus_rel}")
        target_pos = zeus_rel["observer_pos"]

        orig_terrain = _tile_terrain(client, target_pos)
        edited_terrain = "t_dirt" if orig_terrain == "t_floor" else "t_floor"
        brush_res = client.call_tool(
            "ccb_zeus_command",
            {
                "action": "set_terrain_brush",
                "min_x": target_pos["x"],
                "min_y": target_pos["y"],
                "min_z": target_pos["z"],
                "max_x": target_pos["x"],
                "max_y": target_pos["y"],
                "max_z": target_pos["z"],
                "terrain_id": edited_terrain,
            },
        )
        if not brush_res.get("ok") or brush_res.get("affected", 0) < 1:
            raise AssertionError(f"set_terrain_brush failed: {brush_res}")
        observed_edited = _tile_terrain(client, target_pos)
        if observed_edited != edited_terrain:
            raise AssertionError(
                f"Expected {edited_terrain}, got {observed_edited}"
            )

        undo_res = client.call_tool(
            "ccb_zeus_command", {"action": "undo_edit", "steps": 1}
        )
        if not undo_res.get("ok"):
            raise AssertionError(f"undo_edit failed: {undo_res}")
        undone_terrain = _tile_terrain(client, target_pos)
        if undone_terrain != orig_terrain:
            raise AssertionError(
                f"Expected restored {orig_terrain}, got {undone_terrain}"
            )

        wv = client.call_tool("ccb_world_view", {"radius": 4})
        if not wv.get("ok") or not wv.get("tiles"):
            raise AssertionError(f"ccb_world_view failed: {wv}")
        restored = client.call_tool(
            "ccb_controller", {"action": "restore_primary"}
        )
        if not restored.get("ok") or restored.get("mode") != "attached_actor":
            raise AssertionError(f"restore_primary failed: {restored}")
        print(
            f"[8/8] Zeus edit & undo ok ({orig_terrain} -> {observed_edited} -"
            f"> {undone_terrain})"
        )

        total_errors = _assert_zero_errors(client, "scenario_regression")
        assert client.call_tool("ccb_stop", {})["ok"]
        print("SCENARIO REGRESSION PASSED (0 errors / 0 debugmsg)")

        return ScenarioReport(
            seed=seed,
            world_name=world_name,
            initial_snapshot=normalize_snapshot_for_determinism(snap_init),
            post_save_snapshot=normalize_snapshot_for_determinism(
                snap_before_save
            ),
            post_reload_snapshot=normalize_snapshot_for_determinism(
                snap_after_reload
            ),
            zeus_tile_before=orig_terrain,
            zeus_tile_edited=observed_edited,
            zeus_tile_undone=undone_terrain,
            total_debugmsg_count=total_errors,
        )
    finally:
        try:
            client.call_tool("ccb_stop", {})
        except Exception:
            pass
        client.close()
        shutil.rmtree(tmpdir, ignore_errors=True)


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(
        description="Run fixed-seed CCB MCP scenario regression."
    )
    parser.add_argument(
        "--binary", type=Path, default=resolve_default_binary()
    )
    parser.add_argument("--server", type=Path, default=DEFAULT_SERVER)
    parser.add_argument("--seed", type=int, default=12345)
    parser.add_argument("--timeout-sec", type=float, default=60.0)
    parser.add_argument("--verify-determinism", action="store_true")
    args = parser.parse_args(argv)

    first = run_scenario(
        args.binary.resolve(),
        args.server.resolve(),
        seed=args.seed,
        timeout_sec=args.timeout_sec,
    )
    if args.verify_determinism:
        second = run_scenario(
            args.binary.resolve(),
            args.server.resolve(),
            seed=args.seed,
            timeout_sec=args.timeout_sec,
        )
        if first.post_reload_snapshot != second.post_reload_snapshot:
            raise AssertionError(
                "Cross-run deterministic snapshot mismatch:\n"
                "run1="
                f"{json.dumps(first.post_reload_snapshot, sort_keys=True)}\n"
                "run2="
                f"{json.dumps(second.post_reload_snapshot, sort_keys=True)}"
            )
        print("CROSS-RUN DETERMINISM CHECK PASSED!")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
