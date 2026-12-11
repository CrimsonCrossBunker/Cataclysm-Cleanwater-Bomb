#!/usr/bin/env python3
"""Unit tests for tools/dev_mcp/server.py using a loopback mock dev_bridge and
real MCP stdio."""

from __future__ import annotations

import json
from pathlib import Path
import socket
import subprocess
import sys
import tempfile
import threading
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parent))
import server as dev_mcp  # noqa: E402


class MockDevBridgeServer:
    def __init__(self, token: str = "test-secret-token") -> None:
        self.token = token
        self.sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        self.sock.bind(("127.0.0.1", 0))
        self.sock.listen(8)
        self.port = self.sock.getsockname()[1]
        self.stop_event = threading.Event()
        self.requests: list[dict[str, object]] = []
        self.thread = threading.Thread(target=self._serve, daemon=True)
        self.thread.start()

    def _serve(self) -> None:
        self.sock.settimeout(0.1)
        while not self.stop_event.is_set():
            try:
                conn, _ = self.sock.accept()
            except TimeoutError:
                continue
            except OSError:
                break
            with conn:
                data = b""
                while not data.endswith(b"\n"):
                    chunk = conn.recv(4096)
                    if not chunk:
                        break
                    data += chunk
                if not data:
                    continue
                req = json.loads(data.decode("utf-8"))
                self.requests.append(req)
                if req.get("token") != self.token:
                    resp = {
                        "jsonrpc": "2.0",
                        "id": req.get("id"),
                        "error": {"code": -32001, "message": "Unauthorized"},
                    }
                else:
                    method = req.get("method")
                    params = req.get("params") or {}
                    if method == "status":
                        res = {
                            "ok": True,
                            "in_world": True,
                            "turn": 42,
                            "ui_stack_depth": 1,
                            "mods": ["ccb"],
                        }
                    elif method == "eval_lua":
                        res = {
                            "ok": True,
                            "mod_id": params.get("mod_id", "ccb"),
                            "output": "123",
                            "error": "",
                        }
                    elif method == "send_keys":
                        res = {
                            "ok": True,
                            "settled": True,
                            "timed_out": False,
                            "keys_sent": len(params.get("keys", [])),
                        }
                    elif method == "drain_errors":
                        res = {
                            "ok": True,
                            "total_debugmsg_count": 0,
                            "count": 0,
                            "errors": [],
                        }
                    elif method == "controller":
                        action = params.get("action", "status")
                        res = {
                            "ok": True,
                            "action": action,
                            "mode": "zeus_observer"
                            if action in ("release_zeus", "move_observer")
                            else "attached_actor",
                            "attached_actor": -1
                            if action in ("release_zeus", "move_observer")
                            else 1,
                            "primary_actor": 1,
                            "observer_pos": {"x": 10, "y": 20, "z": 0},
                            "view_center": {"x": 10, "y": 20, "z": 0},
                            "view_radius": params.get("view_radius", 24),
                            "pending_prompts": [],
                        }
                    elif method == "play_command":
                        action = params.get("action", "")
                        if action == "dialogue_reply":
                            res = {
                                "ok": True,
                                "action": action,
                                "actor_id": params.get("actor_id", 1),
                                "status_code": "ok",
                                "message": "",
                                "prompt_id": 0,
                                "events": [],
                                "dialogue": {
                                    "session_id": 1
                                    if params.get("session_id", 0) == 0
                                    else params["session_id"],
                                    "speaker_name": "Chef",
                                    "body_text": "Hello!",
                                    "responses": [
                                        {
                                            "index": 0,
                                            "text": "Hi",
                                            "enabled": True,
                                        }
                                    ],
                                },
                            }
                        else:
                            res = {
                                "ok": True,
                                "action": action,
                                "actor_id": params.get("actor_id", 1),
                                "status_code": "ok",
                                "message": "",
                                "prompt_id": 0,
                                "events": [
                                    {
                                        "seq": 1,
                                        "kind": "entity_moved",
                                        "from_pos": {"x": 10, "y": 20, "z": 0},
                                        "to_pos": {"x": 11, "y": 20, "z": 0},
                                        "magnitude": 0,
                                        "tag": action,
                                        "text": "",
                                    }
                                ],
                            }
                    elif method == "step_turn":
                        turns = int(params.get("turns", 1))
                        res = {
                            "ok": True,
                            "turns_stepped": turns,
                            "turn_before": 42,
                            "turn_after": 42 + turns,
                            "game_over": False,
                        }
                    elif method == "prompt_control":
                        action = params.get("action", "")
                        res = {
                            "ok": True,
                            "action": action,
                            "policy": params.get("policy", "first_enabled"),
                            "pending_queue_size": 0,
                            "count": 0,
                            "entries": [],
                        }
                    elif method == "zeus_inspect":
                        kind = params.get("kind", "tile")
                        res = {
                            "ok": True,
                            "type_id": "t_grass"
                            if kind == "tile"
                            else "mon_zombie",
                            "display_name": "grass"
                            if kind == "tile"
                            else "zombie",
                            "fields": [
                                {
                                    "key": "terrain_id"
                                    if kind == "tile"
                                    else "hp",
                                    "label": "Terrain"
                                    if kind == "tile"
                                    else "HP",
                                    "category": "tile"
                                    if kind == "tile"
                                    else "stats",
                                    "type": "string"
                                    if kind == "tile"
                                    else "int",
                                    "value": "t_grass"
                                    if kind == "tile"
                                    else 80,
                                    "read_only": False,
                                }
                            ],
                        }
                    elif method == "zeus_command":
                        action = params.get("action", "")
                        spawned = (
                            [{"kind": "monster", "id": 77}]
                            if action == "spawn_entity"
                            else []
                        )
                        lua_src = (
                            "return { id = 'bp' }"
                            if action == "export_blueprint"
                            else ""
                        )
                        res = {
                            "ok": True,
                            "error": "",
                            "affected": 1,
                            "lua_source": lua_src,
                            "spawned": spawned,
                            "undo_depth": 1,
                            "redo_depth": 0,
                        }
                    elif method == "world_view":
                        res = {
                            "ok": True,
                            "turn": 42,
                            "origin": {"x": 10, "y": 20, "z": 0},
                            "radius": params.get("radius", 6),
                            "mode": "zeus_observer",
                            "active_actor": -1,
                            "tiles": [
                                {
                                    "pos": {"x": 10, "y": 20, "z": 0},
                                    "terrain_id": "t_grass",
                                    "furniture_id": "f_null",
                                    "field_id": "",
                                    "field_intensity": 0,
                                    "light_level": 100,
                                    "seen": True,
                                }
                            ],
                            "entities": [
                                {
                                    "kind": "character",
                                    "id": 1,
                                    "type_id": "player",
                                    "display_name": "Survivor",
                                    "pos": {"x": 10, "y": 20, "z": 0},
                                    "hp": 84,
                                    "hp_max": 84,
                                    "faction_id": "your_followers",
                                }
                            ],
                        }
                    else:
                        res = {"ok": True, "method": method}
                    resp = {
                        "jsonrpc": "2.0",
                        "id": req.get("id"),
                        "result": res,
                    }
                conn.sendall((json.dumps(resp) + "\n").encode("utf-8"))

    def close(self) -> None:
        self.stop_event.set()
        try:
            self.sock.close()
        except OSError:
            pass
        self.thread.join(timeout=2.0)


class DevMcpServerTests(unittest.TestCase):
    def test_auth_failure_rejected(self) -> None:
        mock = MockDevBridgeServer(token="right-token")
        try:
            mgr = dev_mcp.DevBridgeManager()
            with self.assertRaises(dev_mcp.BridgeRpcError):
                mgr.connect(
                    host="127.0.0.1", port=mock.port, token="wrong-token"
                )
        finally:
            mock.close()

    def test_mcp_stdio_roundtrip(self) -> None:
        mock = MockDevBridgeServer()
        try:
            with tempfile.TemporaryDirectory(prefix="ccb_dev_mcp_test_") as td:
                info_path = Path(td) / "bridge.json"
                info_path.write_text(
                    json.dumps(
                        {
                            "host": "127.0.0.1",
                            "port": mock.port,
                            "token": mock.token,
                            "pid": 999,
                        }
                    ),
                    encoding="utf-8",
                )
                server_py = Path(__file__).resolve().parent / "server.py"
                proc = subprocess.Popen(
                    [sys.executable, str(server_py)],
                    stdin=subprocess.PIPE,
                    stdout=subprocess.PIPE,
                    stderr=subprocess.PIPE,
                    text=True,
                )
                assert proc.stdin is not None and proc.stdout is not None

                def rpc(req: dict[str, object]) -> dict[str, object]:
                    proc.stdin.write(json.dumps(req) + "\n")
                    proc.stdin.flush()
                    line = proc.stdout.readline()
                    return json.loads(line)

                init = rpc(
                    {
                        "jsonrpc": "2.0",
                        "id": 1,
                        "method": "initialize",
                        "params": {"protocolVersion": "2024-11-05"},
                    }
                )
                self.assertEqual(
                    init["result"]["serverInfo"]["name"], "ccb-dev-mcp"
                )

                # Notification must produce no response.
                proc.stdin.write(
                    json.dumps(
                        {
                            "jsonrpc": "2.0",
                            "method": "notifications/initialized",
                        }
                    ) +
                    "\n"
                )
                proc.stdin.flush()

                listed = rpc(
                    {"jsonrpc": "2.0", "id": 2, "method": "tools/list"}
                )
                tools_by_name = {
                    t["name"]: t for t in listed["result"]["tools"]
                }
                names = set(tools_by_name.keys())
                self.assertIn("ccb_eval_lua", names)
                self.assertIn("ccb_send_keys", names)
                self.assertIn("ccb_controller", names)
                self.assertIn("ccb_play_command", names)
                self.assertIn("ccb_step_turn", names)
                self.assertIn("ccb_prompt_control", names)
                self.assertIn("ccb_zeus_inspect", names)
                self.assertIn("ccb_zeus_command", names)
                self.assertIn("ccb_world_view", names)
                self.assertEqual(len(names), 18)

                inspect_schema = tools_by_name["ccb_zeus_inspect"][
                    "inputSchema"
                ]
                self.assertEqual(inspect_schema["required"], ["kind"])
                self.assertEqual(
                    inspect_schema["properties"]["kind"]["enum"],
                    ["tile", "entity", "actor"],
                )
                self.assertFalse(inspect_schema["additionalProperties"])

                zeus_cmd_schema = tools_by_name["ccb_zeus_command"][
                    "inputSchema"
                ]
                self.assertEqual(zeus_cmd_schema["required"], ["action"])
                self.assertEqual(
                    len(zeus_cmd_schema["properties"]["action"]["enum"]), 11
                )
                self.assertEqual(
                    zeus_cmd_schema["properties"]["authority"]["enum"],
                    ["zeus_gm", "dev_mcp", "player", "script_director"],
                )
                self.assertFalse(zeus_cmd_schema["additionalProperties"])

                wv_schema = tools_by_name["ccb_world_view"]["inputSchema"]
                self.assertEqual(
                    wv_schema["properties"]["radius"]["minimum"], 1
                )
                self.assertEqual(
                    wv_schema["properties"]["radius"]["maximum"], 20
                )
                self.assertFalse(wv_schema["additionalProperties"])

                conn = rpc(
                    {
                        "jsonrpc": "2.0",
                        "id": 3,
                        "method": "tools/call",
                        "params": {
                            "name": "ccb_connect",
                            "arguments": {"info_path": str(info_path)},
                        },
                    }
                )
                self.assertFalse(conn["result"]["isError"])
                self.assertEqual(
                    conn["result"]["structuredContent"]["status"]["turn"], 42
                )

                ev = rpc(
                    {
                        "jsonrpc": "2.0",
                        "id": 4,
                        "method": "tools/call",
                        "params": {
                            "name": "ccb_eval_lua",
                            "arguments": {"code": "return 100+23"},
                        },
                    }
                )
                self.assertEqual(
                    ev["result"]["structuredContent"]["output"], "123"
                )

                sk = rpc(
                    {
                        "jsonrpc": "2.0",
                        "id": 5,
                        "method": "tools/call",
                        "params": {
                            "name": "ccb_send_keys",
                            "arguments": {"keys": ["a", "ENTER"]},
                        },
                    }
                )
                self.assertTrue(sk["result"]["structuredContent"]["settled"])
                self.assertEqual(
                    sk["result"]["structuredContent"]["keys_sent"], 2
                )

                ctrl = rpc(
                    {
                        "jsonrpc": "2.0",
                        "id": 6,
                        "method": "tools/call",
                        "params": {
                            "name": "ccb_controller",
                            "arguments": {
                                "action": "release_zeus",
                                "dx": 2,
                                "view_radius": 30,
                            },
                        },
                    }
                )
                self.assertFalse(ctrl["result"]["isError"])
                self.assertEqual(
                    ctrl["result"]["structuredContent"]["mode"],
                    "zeus_observer",
                )
                self.assertEqual(
                    ctrl["result"]["structuredContent"]["view_radius"], 30
                )

                play = rpc(
                    {
                        "jsonrpc": "2.0",
                        "id": 7,
                        "method": "tools/call",
                        "params": {
                            "name": "ccb_play_command",
                            "arguments": {
                                "action": "move_rel",
                                "dx": 1,
                                "dy": 0,
                            },
                        },
                    }
                )
                self.assertFalse(play["result"]["isError"])
                self.assertTrue(play["result"]["structuredContent"]["ok"])
                self.assertEqual(
                    play["result"]["structuredContent"]["events"][0]["kind"],
                    "entity_moved",
                )

                step = rpc(
                    {
                        "jsonrpc": "2.0",
                        "id": 8,
                        "method": "tools/call",
                        "params": {
                            "name": "ccb_step_turn",
                            "arguments": {"turns": 3},
                        },
                    }
                )
                self.assertFalse(step["result"]["isError"])
                self.assertEqual(
                    step["result"]["structuredContent"]["turns_stepped"], 3
                )
                self.assertEqual(
                    step["result"]["structuredContent"]["turn_after"], 45
                )

                prompt_ctrl = rpc(
                    {
                        "jsonrpc": "2.0",
                        "id": 9,
                        "method": "tools/call",
                        "params": {
                            "name": "ccb_prompt_control",
                            "arguments": {"action": "get_audit"},
                        },
                    }
                )
                self.assertFalse(prompt_ctrl["result"]["isError"])
                self.assertEqual(
                    prompt_ctrl["result"]["structuredContent"]["entries"], []
                )

                dlg = rpc(
                    {
                        "jsonrpc": "2.0",
                        "id": 10,
                        "method": "tools/call",
                        "params": {
                            "name": "ccb_play_command",
                            "arguments": {
                                "action": "dialogue_reply",
                                "session_id": 0,
                                "npc_id": 5,
                            },
                        },
                    }
                )
                self.assertFalse(dlg["result"]["isError"])
                self.assertEqual(
                    dlg["result"]["structuredContent"]["dialogue"][
                        "session_id"
                    ],
                    1,
                )

                z_insp = rpc(
                    {
                        "jsonrpc": "2.0",
                        "id": 11,
                        "method": "tools/call",
                        "params": {
                            "name": "ccb_zeus_inspect",
                            "arguments": {
                                "kind": "tile",
                                "x": 10,
                                "y": 20,
                                "z": 0,
                            },
                        },
                    }
                )
                self.assertFalse(z_insp["result"]["isError"])
                self.assertEqual(
                    z_insp["result"]["structuredContent"]["fields"][0][
                        "value"
                    ],
                    "t_grass",
                )

                z_cmd = rpc(
                    {
                        "jsonrpc": "2.0",
                        "id": 12,
                        "method": "tools/call",
                        "params": {
                            "name": "ccb_zeus_command",
                            "arguments": {
                                "action": "spawn_entity",
                                "kind": "monster",
                                "type_id": "mon_zombie",
                                "x": 12,
                                "y": 20,
                                "z": 0,
                            },
                        },
                    }
                )
                self.assertFalse(z_cmd["result"]["isError"])
                self.assertEqual(
                    z_cmd["result"]["structuredContent"]["spawned"][0]["id"],
                    77,
                )

                wv = rpc(
                    {
                        "jsonrpc": "2.0",
                        "id": 13,
                        "method": "tools/call",
                        "params": {
                            "name": "ccb_world_view",
                            "arguments": {"radius": 4},
                        },
                    }
                )
                self.assertFalse(wv["result"]["isError"])
                self.assertEqual(
                    wv["result"]["structuredContent"]["radius"], 4
                )
                self.assertTrue(wv["result"]["structuredContent"]["tiles"])
                self.assertTrue(wv["result"]["structuredContent"]["entities"])

                proc.stdin.close()
                rc = proc.wait(timeout=5.0)
                proc.stdout.close()
                proc.stderr.close()
                self.assertEqual(rc, 0)
        finally:
            mock.close()


if __name__ == "__main__":
    unittest.main()
