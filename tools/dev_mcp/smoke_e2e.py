#!/usr/bin/env python3
"""Live 18-tool MCP stdio end-to-end smoke test against cataclysm-tiles."""

from __future__ import annotations

import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import time
from typing import Any


REPO_ROOT = Path(__file__).resolve().parents[2]
DEFAULT_SERVER = REPO_ROOT / "tools" / "dev_mcp" / "server.py"


def resolve_default_binary() -> Path:
    env_bin = os.environ.get("CCB_BINARY")
    if env_bin:
        return Path(env_bin)
    for candidate in (
        REPO_ROOT / "out/build/dev-fast/cataclysm-tiles",
        REPO_ROOT / "out/build/linux-tiles-sounds-x64/cataclysm-tiles",
        REPO_ROOT / "cataclysm-tiles",
    ):
        if candidate.is_file():
            return candidate
    return REPO_ROOT / "out/build/dev-fast/cataclysm-tiles"


class McpStdioClient:
    def __init__(self, server_path: Path, cwd: Path) -> None:
        self._proc = subprocess.Popen(
            [sys.executable, str(server_path)],
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
            cwd=str(cwd),
        )
        self._req_id = 0

    def close(self) -> None:
        if self._proc.poll() is None:
            self._proc.terminate()
            try:
                self._proc.wait(timeout=5)
            except subprocess.TimeoutExpired:
                self._proc.kill()

    def rpc(
        self, method: str, params: dict[str, Any] | None = None
    ) -> dict[str, Any]:
        assert self._proc.stdin is not None and self._proc.stdout is not None
        self._req_id += 1
        req_id = self._req_id
        msg: dict[str, Any] = {
            "jsonrpc": "2.0",
            "id": req_id,
            "method": method,
        }
        if params is not None:
            msg["params"] = params
        self._proc.stdin.write(json.dumps(msg) + "\n")
        self._proc.stdin.flush()
        while True:
            line = self._proc.stdout.readline()
            if not line:
                stderr = self._proc.stderr.read() if self._proc.stderr else ""
                raise RuntimeError(f"MCP server exited early. stderr={stderr}")
            line = line.strip()
            if not line:
                continue
            resp = json.loads(line)
            if resp.get("id") == req_id:
                if "error" in resp and resp["error"] is not None:
                    raise RuntimeError(
                        f"RPC error for {method}: {resp['error']}"
                    )
                return resp["result"]

    def notify(
        self, method: str, params: dict[str, Any] | None = None
    ) -> None:
        assert self._proc.stdin is not None
        msg: dict[str, Any] = {"jsonrpc": "2.0", "method": method}
        if params is not None:
            msg["params"] = params
        self._proc.stdin.write(json.dumps(msg) + "\n")
        self._proc.stdin.flush()

    def call_tool(
        self, name: str, arguments: dict[str, Any] | None = None
    ) -> dict[str, Any]:
        res = self.rpc(
            "tools/call", {"name": name, "arguments": arguments or {}}
        )
        payload = json.loads(res["content"][0]["text"])
        if res.get("isError", False):
            raise RuntimeError(f"Tool {name} returned error: {payload}")
        return payload


def run_smoke(binary: Path, server: Path, timeout_sec: float) -> None:
    if not binary.is_file():
        raise FileNotFoundError(f"CCB binary not found: {binary}")
    if not server.is_file():
        raise FileNotFoundError(f"MCP server not found: {server}")

    tmpdir = Path(tempfile.mkdtemp(prefix="ccb_dev_e2e_"))
    userdir = str(tmpdir / "user") + "/"
    os.makedirs(userdir, exist_ok=True)
    client = McpStdioClient(server, REPO_ROOT)

    try:
        client.rpc(
            "initialize",
            {
                "protocolVersion": "2024-11-05",
                "capabilities": {},
                "clientInfo": {"name": "ccb-smoke-e2e", "version": "1.0"},
            },
        )
        client.notify("notifications/initialized")

        tools_list = client.rpc("tools/list")
        tool_names = [t["name"] for t in tools_list["tools"]]
        required_tools = (
            "ccb_controller",
            "ccb_play_command",
            "ccb_step_turn",
            "ccb_prompt_control",
            "ccb_zeus_inspect",
            "ccb_zeus_command",
            "ccb_world_view",
        )
        if len(tool_names) != 18 or any(
            name not in tool_names for name in required_tools
        ):
            raise AssertionError(
                f"Expected 18 MCP tools including {(
                    ', '
                ).join(required_tools)}, got {tool_names}"
            )
        print(f"[1/18] tools/list ok: {len(tool_names)} tools")

        t0 = time.time()
        launch = client.call_tool(
            "ccb_launch",
            {
                "binary_path": str(binary),
                "userdir": userdir,
                "noverify": True,
                "extra_args": ["--seed", "12345"],
                "timeout_sec": timeout_sec,
            },
        )
        info_path = launch["info_path"]
        print(
            f"[2/18] ccb_launch ok in {time.time() - t0:.2f}s ({launch[(
                'host'
            )]}:{launch['port']})"
        )

        conn = client.call_tool("ccb_connect", {"info_path": info_path})
        if not conn.get("ok"):
            raise AssertionError(f"ccb_connect failed: {conn}")
        print("[3/18] ccb_connect ok")

        screen = client.call_tool("ccb_screen_text", {})
        non_empty = [line for line in screen["lines"] if line.strip()]
        print(f"[4/18] initial ccb_screen_text ok ({len(non_empty)} lines)")

        joined = "\n".join(non_empty)
        if (
            "Lua" in joined or
            "Enter" in joined or
            "Space" in joined or
            "MOTD" not in joined
        ):
            client.call_tool(
                "ccb_send_keys", {"keys": ["ENTER"], "wait_ms": 5000}
            )

        client.call_tool(
            "ccb_send_keys",
            {"keys": ["w", "ENTER", "f", "Y"], "wait_ms": 15000},
        )
        nav = client.call_tool(
            "ccb_send_keys", {"keys": ["n", "d"], "wait_ms": 120000}
        )
        st = client.call_tool("ccb_status", {})
        if not st.get("in_world"):
            raise AssertionError(
                f"Failed to enter world: status={st}, nav={nav}"
            )
        print(
            f"[5/18] entered world (settled={nav[(
                'settled'
            )]}, turn={st.get('turn')})"
        )

        snap1 = client.call_tool("ccb_snapshot", {"radius": 8})
        print(f"[6/18] ccb_snapshot ok (pos={snap1['player']['pos_bub']})")

        step = client.call_tool(
            "ccb_send_keys", {"keys": ["."], "wait_ms": 5000}
        )
        if not step.get("settled"):
            raise AssertionError(f"Turn advance did not settle: {step}")
        print("[7/18] advance turn ok")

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
            "ccb_debug_action",
            {
                "action": "give_item",
                "item_id": "water_clean",
                "count": 1,
                "in_container": True,
            },
        )["ok"]
        assert client.call_tool(
            "ccb_debug_action",
            {
                "action": "spawn_monster",
                "monster_id": "mon_zombie",
                "dx": 2,
                "dy": 0,
                "radius": 4,
            },
        )["ok"]
        snap2 = client.call_tool("ccb_snapshot", {"radius": 10})
        inv_ids = [it["id"] for it in snap2["player"]["inventory"]]
        assert any(m["id"] == "mon_zombie" for m in snap2["monsters"]), (
            f"Zombie missing: {snap2['monsters']}"
        )
        assert "crowbar" in inv_ids, (
            f"crowbar missing from inventory: {inv_ids}"
        )
        assert "water_clean" in inv_ids, (
            f"water_clean missing from inventory: {inv_ids}"
        )
        clear_res = client.call_tool(
            "ccb_debug_action", {"action": "clear_monsters", "radius": 20}
        )
        assert clear_res["ok"] and clear_res["removed"] >= 1
        assert client.call_tool(
            "ccb_debug_action",
            {"action": "teleport_rel", "dx": 1, "dy": 0, "dz": 0},
        )["ok"]
        assert client.call_tool(
            "ccb_debug_action",
            {"action": "set_trait", "trait_id": "FASTHEALER", "enabled": True},
        )["ok"]
        assert client.call_tool("ccb_debug_action", {"action": "heal_all"})[
            "ok"
        ]
        assert client.call_tool("ccb_debug_action", {"action": "quicksave"})[
            "ok"
        ]
        print("[8/18] all debug_action subcommands ok")

        lua_res = client.call_tool("ccb_eval_lua", {"code": "return 6 * 7"})
        if not lua_res.get("ok") or "42" not in lua_res.get("output", ""):
            raise AssertionError(f"Unexpected ccb_eval_lua result: {lua_res}")
        print("[9/18] ccb_eval_lua ok")

        rel_res = client.call_tool("ccb_reload_lua", {})
        if not rel_res.get("ok"):
            raise AssertionError(
                f"Unexpected ccb_reload_lua result: {rel_res}"
            )
        print("[10/18] ccb_reload_lua ok")

        ctrl0 = client.call_tool("ccb_controller", {"action": "status"})
        if (
            not ctrl0.get("ok") or
            ctrl0.get("mode") != "attached_actor" or
            ctrl0.get("primary_actor", -1) <= 0
        ):
            raise AssertionError(
                f"Unexpected initial controller status: {ctrl0}"
            )
        primary_id = ctrl0["primary_actor"]
        if (
            ctrl0.get("attached_actor") != primary_id or
            ctrl0.get("pending_prompts") != []
        ):
            raise AssertionError(
                f"Expected primary actor attached with no prompts: {ctrl0}"
            )

        zeus = client.call_tool(
            "ccb_controller",
            {
                "action": "release_zeus",
                "dx": 3,
                "dy": -2,
                "dz": 0,
                "view_radius": 32,
            },
        )
        if (
            zeus.get("mode") != "zeus_observer" or
            zeus.get("view_radius") != 32
        ):
            raise AssertionError(f"Unexpected release_zeus result: {zeus}")
        if (
            zeus["observer_pos"]["x"] != ctrl0["view_center"]["x"] + 3 or
            zeus["observer_pos"]["y"] != ctrl0["view_center"]["y"] - 2
        ):
            raise AssertionError(
                f"Unexpected observer_pos after release_zeus: {zeus}"
            )

        moved = client.call_tool(
            "ccb_controller",
            {
                "action": "move_observer",
                "dx": 4,
                "dy": 5,
                "dz": 0,
                "view_radius": 24,
            },
        )
        if (
            moved.get("mode") != "zeus_observer" or
            moved.get("view_radius") != 24
        ):
            raise AssertionError(f"Unexpected move_observer result: {moved}")
        if (
            moved["observer_pos"]["x"] != zeus["observer_pos"]["x"] + 4 or
            moved["observer_pos"]["y"] != zeus["observer_pos"]["y"] + 5
        ):
            raise AssertionError(
                f"Unexpected observer_pos after move_observer: {moved}"
            )

        npc_spawn = client.call_tool(
            "ccb_debug_action",
            {
                "action": "spawn_npc",
                "npc_id": "bandit",
                "dx": 2,
                "dy": 0,
                "radius": 6,
            },
        )
        npc_id = npc_spawn.get("actor_id", -1)
        if not npc_spawn.get("ok") or npc_id <= 0 or npc_id == primary_id:
            raise AssertionError(f"Unexpected spawn_npc result: {npc_spawn}")

        listed = client.call_tool(
            "ccb_controller", {"action": "list_actors", "radius": 24}
        )
        actors = listed.get("actors", [])
        if not any(
            a["handle"] == npc_id and not a["is_player_avatar"] and a["alive"]
            for a in actors
        ):
            raise AssertionError(
                f"Spawned NPC {npc_id} missing from list_actors: {actors}"
            )
        if not any(
            a["handle"] == primary_id and a["is_player_avatar"] for a in actors
        ):
            raise AssertionError(
                f"Primary avatar {primary_id} missing from list_actors: "
                f"{actors}"
            )

        possessed = client.call_tool(
            "ccb_controller", {"action": "possess_actor", "actor_id": npc_id}
        )
        if (
            possessed.get("mode") != "attached_actor" or
            possessed.get("attached_actor") != npc_id
        ):
            raise AssertionError(
                f"Unexpected possess_actor result: {possessed}"
            )

        restored = client.call_tool(
            "ccb_controller", {"action": "restore_primary"}
        )
        if (
            restored.get("mode") != "attached_actor" or
            restored.get("attached_actor") != primary_id
        ):
            raise AssertionError(
                f"Unexpected restore_primary result: {restored}"
            )
        print("[11/18] ccb_controller roundtrip ok")

        snap_before_play = client.call_tool("ccb_snapshot", {"radius": 8})
        abs_before_play = snap_before_play["player"]["pos_abs"]
        move_res = client.call_tool(
            "ccb_play_command",
            {"action": "move_rel", "dx": -1, "dy": 0, "dz": 0},
        )
        if not move_res.get("ok") or not move_res.get("events"):
            raise AssertionError(f"Unexpected move_rel result: {move_res}")
        if move_res["events"][0].get("kind") != "entity_moved":
            raise AssertionError(f"Expected entity_moved event: {move_res}")
        snap_after_move = client.call_tool("ccb_snapshot", {"radius": 8})
        abs_after_move = snap_after_move["player"]["pos_abs"]
        pos_after_move = snap_after_move["player"]["pos_bub"]
        if (
            abs_after_move["x"] != abs_before_play["x"] - 1 or
            abs_after_move["y"] != abs_before_play["y"] or
            abs_after_move["z"] != abs_before_play["z"]
        ):
            raise AssertionError(
                f"move_rel did not advance position: before={abs_before_play},"
                f" after={abs_after_move}"
            )

        drop_res = client.call_tool(
            "ccb_play_command",
            {"action": "drop_item", "item_id": "crowbar", "count": 1},
        )
        if not drop_res.get("ok"):
            raise AssertionError(f"Unexpected drop_item result: {drop_res}")
        snap_after_drop = client.call_tool("ccb_snapshot", {"radius": 8})
        if "crowbar" in [
            it["id"] for it in snap_after_drop["player"]["inventory"]
        ]:
            raise AssertionError(
                "crowbar still in inventory after drop_item: "
                f"{snap_after_drop['player']['inventory']}"
            )

        pick_res = client.call_tool(
            "ccb_play_command",
            {
                "action": "pickup_items",
                "item_id": "crowbar",
                "count": 1,
                "dx": 0,
                "dy": 0,
                "dz": 0,
            },
        )
        if not pick_res.get("ok"):
            raise AssertionError(f"Unexpected pickup_items result: {pick_res}")
        snap_after_pick = client.call_tool("ccb_snapshot", {"radius": 8})
        if "crowbar" not in [
            it["id"] for it in snap_after_pick["player"]["inventory"]
        ]:
            raise AssertionError(
                "crowbar missing from inventory after pickup_items: "
                f"{snap_after_pick['player']['inventory']}"
            )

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
        melee_res = client.call_tool(
            "ccb_play_command",
            {
                "action": "melee_attack",
                "dx": z_pos["x"] - pos_after_move["x"],
                "dy": z_pos["y"] - pos_after_move["y"],
                "dz": z_pos["z"] - pos_after_move["z"],
            },
        )
        if not melee_res.get("ok") or not melee_res.get("events"):
            raise AssertionError(
                f"Unexpected melee_attack result: {melee_res}"
            )
        if not any(
            ev.get("kind") == "melee_strike" for ev in melee_res["events"]
        ):
            raise AssertionError(f"Expected melee_strike event: {melee_res}")
        print("[12/18] ccb_play_command roundtrip ok")

        step_res = client.call_tool(
            "ccb_step_turn", {"turns": 3, "process_activities": True}
        )
        if (
            not step_res.get("ok") or
            step_res.get("turns_stepped") != 3 or
            step_res.get("turn_after", 0) <
            step_res.get("turn_before", 0) + 3 or
            step_res.get("game_over") is not False
        ):
            raise AssertionError(
                f"Unexpected ccb_step_turn result: {step_res}"
            )
        print(
            f"[13/18] ccb_step_turn ok ({step_res[(
                'turn_before'
            )]} -> {step_res['turn_after']})"
        )

        chef_spawn = client.call_tool(
            "ccb_debug_action",
            {
                "action": "spawn_npc",
                "npc_id": "survivor_chef",
                "dx": 1,
                "dy": 0,
                "radius": 4,
            },
        )
        chef_id = chef_spawn.get("actor_id", -1)
        if not chef_spawn.get("ok") or chef_id <= 0:
            raise AssertionError(
                f"Unexpected survivor_chef spawn_npc result: {chef_spawn}"
            )

        dlg0 = client.call_tool(
            "ccb_play_command",
            {"action": "dialogue_reply", "session_id": 0, "npc_id": chef_id},
        )
        dview0 = dlg0.get("dialogue", {})
        if (
            not dlg0.get("ok") or
            dview0.get("session_id", 0) <= 0 or
            not dview0.get("speaker_name") or
            not dview0.get("body_text") or
            not dview0.get("responses")
        ):
            raise AssertionError(f"Unexpected dialogue start result: {dlg0}")
        first_enabled = next(
            (r["index"] for r in dview0["responses"] if r.get("enabled")), None
        )
        if first_enabled is None:
            raise AssertionError(
                f"Expected at least one enabled dialogue response: {dview0}"
            )

        dlg1 = client.call_tool(
            "ccb_play_command",
            {
                "action": "dialogue_reply",
                "session_id": dview0["session_id"],
                "response_index": first_enabled,
            },
        )
        dview1 = dlg1.get("dialogue", {})
        if not dlg1.get("ok") or not dview1.get("body_text"):
            raise AssertionError(f"Unexpected dialogue advance result: {dlg1}")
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
                raise AssertionError(
                    f"Unexpected dialogue close result: {dlg_done}"
                )
        print(
            "[14/18] live headless NPC dialogue ok "
            f"(speaker={dview0['speaker_name']})"
        )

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
            raise AssertionError(
                f"Unexpected craft_recipe result: {craft_res}"
            )
        craft_step = client.call_tool(
            "ccb_step_turn", {"turns": 2, "process_activities": True}
        )
        if not craft_step.get("ok") or craft_step.get("turns_stepped") != 2:
            raise AssertionError(
                f"Unexpected post-craft step_turn result: {craft_step}"
            )
        print("[15/18] headless craft_recipe + step_turn ok")

        assert client.call_tool(
            "ccb_prompt_control", {"action": "clear_audit"}
        )["ok"]
        policy_res = client.call_tool(
            "ccb_prompt_control",
            {"action": "set_policy", "policy": "first_enabled"},
        )
        if (
            not policy_res.get("ok") or
            policy_res.get("policy") != "first_enabled"
        ):
            raise AssertionError(
                f"Unexpected prompt_control set_policy result: {policy_res}"
            )
        assert client.call_tool(
            "ccb_debug_action",
            {"action": "give_item", "item_id": "aspirin", "count": 1},
        )["ok"]
        use_res = client.call_tool(
            "ccb_play_command",
            {"action": "use_item", "item_id": "aspirin"},
        )
        if not use_res.get("ok"):
            raise AssertionError(f"Unexpected use_item result: {use_res}")
        audit = client.call_tool("ccb_prompt_control", {"action": "get_audit"})
        if (
            not audit.get("ok") or
            not isinstance(audit.get("entries"), list) or
            not isinstance(audit.get("count"), int)
        ):
            raise AssertionError(
                f"Unexpected prompt_control get_audit result: {audit}"
            )
        print(
            "[16/18] use_item + prompt_control audit ok "
            f"(entries={audit['count']})"
        )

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

        orig_snap = client.call_tool(
            "ccb_zeus_inspect",
            {
                "kind": "tile",
                "x": target_pos["x"],
                "y": target_pos["y"],
                "z": target_pos["z"],
            },
        )
        orig_fields = {
            f["key"]: f["value"] for f in orig_snap.get("fields", [])
        }
        orig_terrain = orig_fields.get("terrain_id")
        if not orig_snap.get("ok") or not orig_terrain:
            raise AssertionError(
                f"Unexpected initial zeus_inspect tile snapshot: {orig_snap}"
            )

        brush_terrain = "t_dirt" if orig_terrain == "t_floor" else "t_floor"
        brush_res = client.call_tool(
            "ccb_zeus_command",
            {
                "action": "set_terrain_brush",
                "min_x": target_pos["x"],
                "min_y": target_pos["y"],
                "min_z": target_pos["z"],
                "max_x": target_pos["x"] + 1,
                "max_y": target_pos["y"] + 1,
                "max_z": target_pos["z"],
                "terrain_id": brush_terrain,
            },
        )
        if not brush_res.get("ok") or brush_res.get("affected", 0) < 1:
            raise AssertionError(
                f"Unexpected set_terrain_brush result: {brush_res}"
            )

        after_brush = client.call_tool(
            "ccb_zeus_inspect",
            {
                "kind": "tile",
                "x": target_pos["x"],
                "y": target_pos["y"],
                "z": target_pos["z"],
            },
        )
        after_fields = {
            f["key"]: f["value"] for f in after_brush.get("fields", [])
        }
        if after_fields.get("terrain_id") != brush_terrain:
            raise AssertionError(
                f"Expected terrain_id=={brush_terrain}, got {after_brush}"
            )

        bp_export = client.call_tool(
            "ccb_zeus_command",
            {
                "action": "export_blueprint",
                "min_x": target_pos["x"],
                "min_y": target_pos["y"],
                "min_z": target_pos["z"],
                "max_x": target_pos["x"] + 1,
                "max_y": target_pos["y"] + 1,
                "max_z": target_pos["z"],
                "blueprint_id": "smoke_bp",
            },
        )
        lua_source = bp_export.get("lua_source", "")
        if not bp_export.get("ok") or not lua_source:
            raise AssertionError(
                f"Unexpected export_blueprint result: {bp_export}"
            )

        bp_stamp = client.call_tool(
            "ccb_zeus_command",
            {
                "action": "stamp_blueprint",
                "x": target_pos["x"],
                "y": target_pos["y"],
                "z": target_pos["z"],
                "rotation_steps": 1,
                "lua_source": lua_source,
            },
        )
        if not bp_stamp.get("ok"):
            raise AssertionError(
                f"Unexpected stamp_blueprint result: {bp_stamp}"
            )

        undo_res = client.call_tool(
            "ccb_zeus_command", {"action": "undo_edit", "steps": 2}
        )
        if not undo_res.get("ok"):
            raise AssertionError(f"Unexpected undo_edit result: {undo_res}")
        restored_tile = client.call_tool(
            "ccb_zeus_inspect",
            {
                "kind": "tile",
                "x": target_pos["x"],
                "y": target_pos["y"],
                "z": target_pos["z"],
            },
        )
        restored_fields = {
            f["key"]: f["value"] for f in restored_tile.get("fields", [])
        }
        if restored_fields.get("terrain_id") != orig_terrain:
            raise AssertionError(
                f"Expected restored terrain_id=={orig_terrain}, got "
                f"{restored_tile}"
            )

        spawn_res = client.call_tool(
            "ccb_zeus_command",
            {
                "action": "spawn_entity",
                "kind": "monster",
                "type_id": "mon_zombie",
                "x": target_pos["x"],
                "y": target_pos["y"],
                "z": target_pos["z"],
                "radius": 3,
            },
        )
        spawned_list = spawn_res.get("spawned", [])
        if not spawn_res.get("ok") or not spawned_list:
            raise AssertionError(
                f"Unexpected spawn_entity result: {spawn_res}"
            )

        spawned_mon = spawned_list[0]
        ai_res = client.call_tool(
            "ccb_zeus_command",
            {
                "action": "set_ai_order",
                "target_kind": "entity",
                "entity_kind": spawned_mon["kind"],
                "id": spawned_mon["id"],
                "order": "guard_area",
                "x": target_pos["x"],
                "y": target_pos["y"],
                "z": target_pos["z"],
                "radius": 4,
            },
        )
        if not ai_res.get("ok"):
            raise AssertionError(f"Unexpected set_ai_order result: {ai_res}")

        wv = client.call_tool("ccb_world_view", {"radius": 4})
        if not wv.get("ok") or not wv.get("tiles") or not wv.get("entities"):
            raise AssertionError(f"Unexpected ccb_world_view result: {wv}")

        restored_ctrl = client.call_tool(
            "ccb_controller", {"action": "restore_primary"}
        )
        if (
            not restored_ctrl.get("ok") or
            restored_ctrl.get("mode") != "attached_actor"
        ):
            raise AssertionError(
                f"Unexpected restore_primary result: {restored_ctrl}"
            )
        print(
            f"[17/18] live Zeus sandbox E2E ok (tiles={len(wv[(
                'tiles'
            )])}, entities={len(wv['entities'])})"
        )

        errs = client.call_tool("ccb_drain_errors", {})
        if (
            errs.get("total_debugmsg_count", -1) != 0 or
            errs.get("count", -1) != 0
        ):
            raise AssertionError(f"Unexpected debugmsg errors: {errs}")
        print("[18/18] ccb_drain_errors ok (0 errors)")

        stopped = client.call_tool("ccb_stop", {})
        if not stopped.get("ok"):
            raise AssertionError(f"ccb_stop failed: {stopped}")
        print("ALL LIVE MCP E2E CHECKS PASSED!")
    finally:
        try:
            client.call_tool("ccb_stop", {})
        except Exception:
            pass
        client.close()
        shutil.rmtree(tmpdir, ignore_errors=True)


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Run live 18-tool CCB MCP smoke test."
    )
    parser.add_argument(
        "--binary", type=Path, default=resolve_default_binary()
    )
    parser.add_argument("--server", type=Path, default=DEFAULT_SERVER)
    parser.add_argument("--timeout-sec", type=float, default=60.0)
    args = parser.parse_args()
    run_smoke(args.binary.resolve(), args.server.resolve(), args.timeout_sec)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
