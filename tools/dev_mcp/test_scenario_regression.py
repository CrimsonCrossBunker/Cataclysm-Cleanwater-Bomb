#!/usr/bin/env python3
"""Unit tests for tools/dev_mcp/scenario_regression.py using a mocked MCP
client."""

from __future__ import annotations

from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parent))
import scenario_regression as sr  # noqa: E402


class FakeMcpClient:
    """In-memory fake MCP client exercising scenario_regression end-to-end."""

    def __init__(self) -> None:
        self.calls: list[tuple[str, dict[str, object]]] = []
        self.in_world = False
        self.turn = 100
        self.pos = {"x": 60, "y": 60, "z": 0}
        self.wielded = ""
        self.inventory: list[dict[str, object]] = []
        self.vehicle_name: str | None = None
        self.tile_terrain = "t_grass"
        self.saved_snapshot: dict[str, object] | None = None
        self.undo_stack: list[str] = []
        self.debugmsg_count = 0

    def close(self) -> None:
        return None

    def rpc(
        self, method: str, params: dict[str, object] | None = None
    ) -> dict[str, object]:
        if method == "initialize":
            return {"protocolVersion": "2024-11-05"}
        if method == "tools/list":
            names = [
                "ccb_launch",
                "ccb_connect",
                "ccb_stop",
                "ccb_status",
                "ccb_snapshot",
                "ccb_eval_lua",
                "ccb_reload_lua",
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
            ]
            return {"tools": [{"name": n} for n in names]}
        raise AssertionError(f"Unexpected RPC method: {method}")

    def notify(
        self, method: str, params: dict[str, object] | None = None
    ) -> None:
        return None

    def _snapshot(self) -> dict[str, object]:
        return {
            "ok": True,
            "turn": self.turn,
            "world_name": "TestWorld",
            "player": {
                "name": "Survivor",
                "pos_bub": dict(self.pos),
                "pos_abs": dict(self.pos),
                "str": 8,
                "dex": 8,
                "int": 8,
                "per": 8,
                "hp_cur": 84,
                "hp_max": 84,
                "in_vehicle": False,
                "wielded": self.wielded,
                "traits": ["FASTHEALER"],
                "inventory": list(self.inventory),
            },
            "monsters": [],
            "npcs": [],
            "messages": [],
            "mods": ["ccb"],
        }

    def call_tool(
        self, name: str, arguments: dict[str, object] | None = None
    ) -> dict[str, object]:
        args = arguments or {}
        self.calls.append((name, dict(args)))

        if name == "ccb_launch":
            return {"ok": True, "info_path": "/tmp/fake_bridge.json"}
        if name == "ccb_connect":
            return {"ok": True}
        if name == "ccb_stop":
            self.in_world = False
            return {"ok": True}
        if name == "ccb_screen_text":
            return {"ok": True, "lines": ["MOTD"]}
        if name == "ccb_send_keys":
            keys = args.get("keys", [])
            if keys == ["n", "d"] or keys == ["l", "ENTER"]:
                self.in_world = True
            return {"ok": True, "settled": True}
        if name == "ccb_status":
            return {
                "ok": True,
                "in_world": self.in_world,
                "world_name": "TestWorld",
                "turn": self.turn,
            }
        if name == "ccb_prompt_control":
            return {"ok": True}
        if name == "ccb_snapshot":
            return self._snapshot()
        if name == "ccb_debug_action":
            action = args["action"]
            if action == "give_item":
                self.inventory.append(
                    {"id": args["item_id"], "charges": args.get("count", 1)}
                )
                return {"ok": True}
            if action == "spawn_monster":
                return {
                    "ok": True,
                    "pos_bub": {
                        "x": self.pos["x"] + 1,
                        "y": self.pos["y"],
                        "z": self.pos["z"],
                    },
                }
            if action == "clear_monsters":
                return {"ok": True, "removed": 1}
            if action == "spawn_npc":
                return {"ok": True, "actor_id": 42}
            if action == "quicksave":
                self.saved_snapshot = self._snapshot()
                return {"ok": True}
            if action == "quit_game":
                self.in_world = False
                return {"ok": True}
            return {"ok": True}
        if name == "ccb_play_command":
            action = args["action"]
            if action == "move_rel":
                self.pos["x"] += int(args.get("dx", 0))
                self.pos["y"] += int(args.get("dy", 0))
                self.pos["z"] += int(args.get("dz", 0))
                return {"ok": True, "events": [{"kind": "entity_moved"}]}
            if action == "wield_item":
                self.wielded = str(args["item_id"])
                return {"ok": True, "events": []}
            if action == "melee_attack":
                return {"ok": True, "events": [{"kind": "melee_strike"}]}
            if action == "craft_recipe":
                self.inventory.append(
                    {"id": "bandages_makeshift", "charges": 1}
                )
                return {"ok": True, "events": []}
            if action == "dialogue_reply":
                sid = int(args.get("session_id", 0))
                if sid == 0:
                    return {
                        "ok": True,
                        "dialogue": {
                            "session_id": 7,
                            "speaker_name": "Chef",
                            "body_text": "Hello",
                            "responses": [
                                {"index": 0, "text": "Talk", "enabled": True}
                            ],
                        },
                    }
                if args.get("response_index") == 0:
                    return {
                        "ok": True,
                        "dialogue": {
                            "session_id": 7,
                            "speaker_name": "Chef",
                            "body_text": "Bye",
                            "responses": [
                                {"index": 1, "text": "Leave", "enabled": True}
                            ],
                        },
                    }
                return {
                    "ok": True,
                    "dialogue": {"session_id": 0, "responses": []},
                }
            if action == "interact_tile":
                return {"ok": True, "events": []}
        if name == "ccb_step_turn":
            turns = int(args.get("turns", 1))
            before = self.turn
            self.turn += turns
            return {
                "ok": True,
                "turns_stepped": turns,
                "turn_before": before,
                "turn_after": self.turn,
            }
        if name == "ccb_eval_lua":
            code = str(args.get("code", ""))
            if "vehicles.spawn" in code:
                self.vehicle_name = "RegressionBike"
                return {"ok": True, "output": "RegressionBike"}
            if "vehicles.loaded" in code:
                return {"ok": True, "output": self.vehicle_name or ""}
            return {"ok": True, "output": ""}
        if name == "ccb_controller":
            action = args["action"]
            if action == "release_zeus":
                return {
                    "ok": True,
                    "mode": "zeus_observer",
                    "observer_pos": {"x": 62, "y": 60, "z": 0},
                }
            if action == "restore_primary":
                return {"ok": True, "mode": "attached_actor"}
            return {"ok": True}
        if name == "ccb_zeus_inspect":
            return {
                "ok": True,
                "fields": [{"key": "terrain_id", "value": self.tile_terrain}],
            }
        if name == "ccb_zeus_command":
            action = args["action"]
            if action == "set_terrain_brush":
                self.undo_stack.append(self.tile_terrain)
                self.tile_terrain = str(args["terrain_id"])
                return {"ok": True, "affected": 1}
            if action == "undo_edit":
                self.tile_terrain = self.undo_stack.pop()
                return {"ok": True}
        if name == "ccb_world_view":
            return {
                "ok": True,
                "origin": dict(self.pos),
                "tiles": [
                    {
                        "pos": {
                            "x": self.pos["x"] + 1,
                            "y": self.pos["y"],
                            "z": self.pos["z"],
                        },
                        "terrain_id": "t_grass",
                    }
                ],
            }
        if name == "ccb_drain_errors":
            return {
                "ok": True,
                "total_debugmsg_count": self.debugmsg_count,
                "count": self.debugmsg_count,
            }
        raise AssertionError(f"Unhandled tool call: {name} {args}")


class ScenarioRegressionTests(unittest.TestCase):
    def test_scenario_regression_flow_passes_against_mock(self) -> None:
        fake = FakeMcpClient()
        report = sr.run_scenario(
            Path("/nonexistent/cataclysm"),
            Path("/nonexistent/server.py"),
            seed=12345,
            client_factory=lambda _s, _r: fake,
        )
        self.assertEqual(report.seed, 12345)
        self.assertEqual(
            report.post_save_snapshot, report.post_reload_snapshot
        )
        self.assertEqual(report.zeus_tile_before, "t_grass")
        self.assertEqual(report.zeus_tile_edited, "t_floor")
        self.assertEqual(report.zeus_tile_undone, "t_grass")
        self.assertEqual(report.total_debugmsg_count, 0)

    def test_save_reload_mismatch_raises(self) -> None:
        before = {
            "turn": 10,
            "world_name": "W",
            "player": {"name": "A", "inventory": []},
        }
        after = {
            "turn": 11,
            "world_name": "W",
            "player": {"name": "A", "inventory": []},
        }
        with self.assertRaises(AssertionError):
            sr.assert_save_reload_equivalence(before, after)

    def test_nonzero_debugmsg_fails(self) -> None:
        fake = FakeMcpClient()
        fake.debugmsg_count = 1
        with self.assertRaises(AssertionError):
            sr.run_scenario(
                Path("/nonexistent/cataclysm"),
                Path("/nonexistent/server.py"),
                seed=12345,
                client_factory=lambda _s, _r: fake,
            )


if __name__ == "__main__":
    unittest.main()
