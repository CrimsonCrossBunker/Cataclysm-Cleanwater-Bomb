#!/usr/bin/env python3
"""Zero-dependency MCP stdio server for the CCB local AI Dev Bridge."""

from __future__ import annotations

import argparse
import atexit
from collections import deque
import json
import os
from pathlib import Path
import shutil
import signal
import socket
import subprocess
import sys
import tempfile
import threading
import time
from typing import Any

if os.name != "nt":
    import fcntl
    import pty
    import struct
    import termios

REPO_ROOT = Path(__file__).resolve().parents[2]
MCP_PROTOCOL_VERSION = "2024-11-05"

TOOLS_SPEC: list[dict[str, Any]] = [
    {
        "name": "ccb_launch",
        "description": "Launch a local CCB binary with --dev-bridge enabled and connect to it.",
        "inputSchema": {
            "type": "object",
            "properties": {
                "binary_path": {"type": "string", "description": "Path to cataclysm executable (defaults to repo ./cataclysm or ./cataclysm-tiles)."},
                "userdir": {"type": "string", "description": "Isolated --userdir path (auto-created temp dir if omitted)."},
                "world": {"type": "string", "description": "Optional world name to load immediately via --world."},
                "noverify": {"type": "boolean", "description": "Pass --noverify if true (default false).", "default": False},
                "extra_args": {"type": "array", "items": {"type": "string"}, "description": "Additional CLI args."},
                "cols": {"type": "integer", "default": 120, "description": "PTY terminal columns on POSIX."},
                "rows": {"type": "integer", "default": 40, "description": "PTY terminal rows on POSIX."},
                "timeout_sec": {"type": "number", "default": 30.0, "description": "Startup wait timeout in seconds."},
            },
            "additionalProperties": False,
        },
    },
    {
        "name": "ccb_connect",
        "description": "Connect to an already-running CCB instance started with --dev-bridge.",
        "inputSchema": {
            "type": "object",
            "properties": {
                "info_path": {"type": "string", "description": "Path written by --dev-bridge-info."},
                "host": {"type": "string", "description": "Loopback host if connecting without info_path."},
                "port": {"type": "integer", "description": "TCP port if connecting without info_path."},
                "token": {"type": "string", "description": "Auth token if connecting without info_path."},
            },
            "additionalProperties": False,
        },
    },
    {
        "name": "ccb_stop",
        "description": "Stop the CCB process launched by ccb_launch and disconnect.",
        "inputSchema": {
            "type": "object",
            "properties": {},
            "additionalProperties": False,
        },
    },
    {
        "name": "ccb_status",
        "description": "Get live game mode, in_world flag, UI stack depth, loaded mods, turn, unread error count, and summary player stats.",
        "inputSchema": {
            "type": "object",
            "properties": {},
            "additionalProperties": False,
        },
    },
    {
        "name": "ccb_snapshot",
        "description": "Get bounded structured in-world JSON state (player stats/needs/traits/effects/inventory, nearby monsters/NPCs, messages, mods).",
        "inputSchema": {
            "type": "object",
            "properties": {
                "radius": {"type": "integer", "default": 8, "minimum": 1, "maximum": 30},
                "message_limit": {"type": "integer", "default": 25, "minimum": 0, "maximum": 100},
                "fields": {
                    "type": "array",
                    "items": {"type": "string", "enum": ["player", "monsters", "npcs", "messages", "mods"]},
                    "description": "Subset of snapshot sections to return.",
                },
            },
            "additionalProperties": False,
        },
    },
    {
        "name": "ccb_eval_lua",
        "description": "Execute a Lua snippet on the main thread inside an active Platform v1 Mod state (default mod_id='ccb') and return result/errors.",
        "inputSchema": {
            "type": "object",
            "properties": {
                "code": {"type": "string", "description": "Lua source snippet to execute."},
                "mod_id": {"type": "string", "default": "ccb", "description": "Target active Mod ID."},
            },
            "required": ["code"],
            "additionalProperties": False,
        },
    },
    {
        "name": "ccb_reload_lua",
        "description": "Hot-reload active Lua Mod runtime scripts without restarting the game (reports requires_full_data_reload if static definitions changed).",
        "inputSchema": {
            "type": "object",
            "properties": {},
            "additionalProperties": False,
        },
    },
    {
        "name": "ccb_send_keys",
        "description": "Inject UI keys/text (e.g. ['f', 'ENTER', 'UP', 'text:MyWorld']) and wait until the game settles at the next input prompt or timeout.",
        "inputSchema": {
            "type": "object",
            "properties": {
                "keys": {"type": "array", "items": {"type": "string"}, "description": "Ordered key tokens or 'text:<string>'."},
                "wait_ms": {"type": "integer", "default": 5000, "minimum": 0, "maximum": 180000},
            },
            "required": ["keys"],
            "additionalProperties": False,
        },
    },
    {
        "name": "ccb_drain_errors",
        "description": "Return and clear all debugmsg/Lua error diagnostics captured since the last drain.",
        "inputSchema": {
            "type": "object",
            "properties": {},
            "additionalProperties": False,
        },
    },
    {
        "name": "ccb_screen_text",
        "description": "Capture current visible curses/ImTui terminal text rows from the running game.",
        "inputSchema": {
            "type": "object",
            "properties": {},
            "additionalProperties": False,
        },
    },
    {
        "name": "ccb_debug_action",
        "description": "Run a safe in-world test setup helper: give_item, spawn_monster, spawn_npc, clear_monsters, teleport_rel, set_trait, heal_all, quicksave, quit_game.",
        "inputSchema": {
            "type": "object",
            "properties": {
                "action": {
                    "type": "string",
                    "enum": ["give_item", "spawn_monster", "spawn_npc", "clear_monsters", "teleport_rel", "set_trait", "heal_all", "quicksave", "quit_game"],
                },
                "item_id": {"type": "string"},
                "count": {"type": "integer"},
                "charges": {"type": "integer"},
                "in_container": {"type": "boolean"},
                "wear": {"type": "boolean"},
                "monster_id": {"type": "string"},
                "npc_id": {"type": "string"},
                "dx": {"type": "integer"},
                "dy": {"type": "integer"},
                "dz": {"type": "integer"},
                "radius": {"type": "integer"},
                "trait_id": {"type": "string"},
                "enabled": {"type": "boolean"},
            },
            "required": ["action"],
            "additionalProperties": False,
        },
    },
    {
        "name": "ccb_controller",
        "description": "Inspect or control the session controller: status, list_actors, release_zeus, move_observer, possess_actor, restore_primary.",
        "inputSchema": {
            "type": "object",
            "properties": {
                "action": {
                    "type": "string",
                    "enum": ["status", "list_actors", "release_zeus", "move_observer", "possess_actor", "restore_primary"],
                },
                "actor_id": {"type": "integer"},
                "dx": {"type": "integer"},
                "dy": {"type": "integer"},
                "dz": {"type": "integer"},
                "x": {"type": "integer"},
                "y": {"type": "integer"},
                "z": {"type": "integer"},
                "radius": {"type": "integer", "minimum": 1, "maximum": 120},
                "view_radius": {"type": "integer", "minimum": 1, "maximum": 120},
            },
            "required": ["action"],
            "additionalProperties": False,
        },
    },
    {
        "name": "ccb_play_command",
        "description": "Dispatch a live gameplay command (move_rel, interact_tile, pickup_items, drop_item, wear_item, wield_item, use_item, melee_attack, fire_weapon, throw_item, craft_recipe, dialogue_reply) through the session command router.",
        "inputSchema": {
            "type": "object",
            "properties": {
                "action": {
                    "type": "string",
                    "enum": [
                        "move_rel",
                        "interact_tile",
                        "pickup_items",
                        "drop_item",
                        "wear_item",
                        "wield_item",
                        "use_item",
                        "melee_attack",
                        "fire_weapon",
                        "throw_item",
                        "craft_recipe",
                        "dialogue_reply",
                    ],
                },
                "actor_id": {"type": "integer"},
                "dx": {"type": "integer"},
                "dy": {"type": "integer"},
                "dz": {"type": "integer"},
                "x": {"type": "integer"},
                "y": {"type": "integer"},
                "z": {"type": "integer"},
                "item_id": {"type": "string"},
                "count": {"type": "integer", "minimum": 1},
                "wear": {"type": "boolean"},
                "technique_id": {"type": "string"},
                "burst": {"type": "integer", "minimum": 1},
                "recipe_id": {"type": "string"},
                "batch": {"type": "integer", "minimum": 1},
                "session_id": {"type": "integer", "minimum": 0},
                "response_index": {"type": "integer", "minimum": 0},
                "npc_id": {"type": "integer"},
            },
            "required": ["action"],
            "additionalProperties": False,
        },
    },
    {
        "name": "ccb_step_turn",
        "description": "Advance the headless game simulation by 1..100 turns without blocking on interactive UI input.",
        "inputSchema": {
            "type": "object",
            "properties": {
                "turns": {"type": "integer", "default": 1, "minimum": 1, "maximum": 100},
                "process_activities": {"type": "boolean", "default": True},
            },
            "additionalProperties": False,
        },
    },
    {
        "name": "ccb_prompt_control",
        "description": "Inspect or control the headless UI prompt hook audit log, fallback policy, and scripted prompt response queue.",
        "inputSchema": {
            "type": "object",
            "properties": {
                "action": {
                    "type": "string",
                    "enum": ["get_audit", "clear_audit", "set_policy", "enqueue_response"],
                },
                "policy": {
                    "type": "string",
                    "enum": ["cancel", "accept_default", "first_enabled"],
                },
                "accepted": {"type": "boolean"},
                "cancelled": {"type": "boolean"},
                "selected_retval": {"type": "integer"},
                "selected_id": {"type": "string"},
                "text_value": {"type": "string"},
                "number_value": {"type": "number"},
            },
            "required": ["action"],
            "additionalProperties": False,
        },
    },
    {
        "name": "ccb_zeus_inspect",
        "description": "Inspect a tile, entity, or actor property snapshot via the live Zeus inspector.",
        "inputSchema": {
            "type": "object",
            "properties": {
                "kind": {"type": "string", "enum": ["tile", "entity", "actor"]},
                "entity_kind": {
                    "type": "string",
                    "enum": ["monster", "character", "npc", "item", "item_stack", "vehicle", "terrain", "furniture", "field", "trap"],
                },
                "id": {"type": "integer", "minimum": 0},
                "x": {"type": "integer"},
                "y": {"type": "integer"},
                "z": {"type": "integer"},
                "dx": {"type": "integer"},
                "dy": {"type": "integer"},
                "dz": {"type": "integer"},
            },
            "required": ["kind"],
            "additionalProperties": False,
        },
    },
    {
        "name": "ccb_zeus_command",
        "description": "Execute a Zeus GM sandbox command (spawn_entity, delete_entity, teleport_entity, set_terrain_brush, stamp_blueprint, export_blueprint, set_ai_order, edit_property, set_environment, undo_edit, redo_edit).",
        "inputSchema": {
            "type": "object",
            "properties": {
                "action": {
                    "type": "string",
                    "enum": [
                        "spawn_entity",
                        "delete_entity",
                        "teleport_entity",
                        "set_terrain_brush",
                        "stamp_blueprint",
                        "export_blueprint",
                        "set_ai_order",
                        "edit_property",
                        "set_environment",
                        "undo_edit",
                        "redo_edit",
                    ],
                },
                "authority": {
                    "type": "string",
                    "enum": ["zeus_gm", "dev_mcp", "player", "script_director"],
                    "default": "zeus_gm",
                },
                "kind": {"type": "string"},
                "target_kind": {"type": "string", "enum": ["tile", "entity", "actor"]},
                "entity_kind": {"type": "string"},
                "id": {"type": "integer", "minimum": 0},
                "actor_id": {"type": "integer"},
                "target": {"type": "object"},
                "type_id": {"type": "string"},
                "faction_id": {"type": "string"},
                "count": {"type": "integer", "minimum": 1},
                "radius": {"type": "integer", "minimum": 0},
                "x": {"type": "integer"},
                "y": {"type": "integer"},
                "z": {"type": "integer"},
                "dx": {"type": "integer"},
                "dy": {"type": "integer"},
                "dz": {"type": "integer"},
                "position": {"type": "object"},
                "destination": {"type": "object"},
                "dest_x": {"type": "integer"},
                "dest_y": {"type": "integer"},
                "dest_z": {"type": "integer"},
                "min_corner": {"type": "object"},
                "max_corner": {"type": "object"},
                "min_x": {"type": "integer"},
                "min_y": {"type": "integer"},
                "min_z": {"type": "integer"},
                "max_x": {"type": "integer"},
                "max_y": {"type": "integer"},
                "max_z": {"type": "integer"},
                "origin": {"type": "object"},
                "terrain_id": {"type": "string"},
                "furniture_id": {"type": "string"},
                "rotation_steps": {"type": "integer"},
                "lua_source": {"type": "string"},
                "blueprint_id": {"type": "string"},
                "order": {
                    "type": "string",
                    "enum": ["idle", "move_to", "patrol", "guard_area", "attack_target"],
                },
                "key": {"type": "string"},
                "value_repr": {"type": "string"},
                "turn_delta": {"type": "integer"},
                "weather_id": {"type": "string"},
                "steps": {"type": "integer", "minimum": 1},
            },
            "required": ["action"],
            "additionalProperties": False,
        },
    },
    {
        "name": "ccb_world_view",
        "description": "Capture a bounded live world view snapshot (tiles and dynamic entities) around the active controller view center.",
        "inputSchema": {
            "type": "object",
            "properties": {
                "radius": {"type": "integer", "default": 6, "minimum": 1, "maximum": 20},
            },
            "additionalProperties": False,
        },
    },
]


class BridgeRpcError(RuntimeError):
    """Raised when the C++ dev_bridge returns an error or disconnects."""


class DevBridgeManager:
    def __init__(self) -> None:
        self.host: str | None = None
        self.port: int | None = None
        self.token: str | None = None
        self.info_path: Path | None = None
        self.owns_info_path: bool = False
        self.temp_root: Path | None = None
        self.proc: subprocess.Popen[bytes] | None = None
        self.pty_master_fd: int | None = None
        self.pty_drain_thread: threading.Thread | None = None
        self.pty_log_tail: deque[str] = deque(maxlen=80)
        self._rpc_id = 0
        self._lock = threading.Lock()

    def _find_binary(self, binary_path: str | None) -> Path:
        if binary_path:
            p = Path(binary_path).expanduser()
            if not p.is_file():
                raise FileNotFoundError(f"Binary not found: {p}")
            return p
        env_bin = os.environ.get("CCB_BINARY")
        if env_bin:
            p = Path(env_bin).expanduser()
            if not p.is_file():
                raise FileNotFoundError(f"CCB_BINARY not found: {p}")
            return p
        for candidate in (REPO_ROOT / "cataclysm", REPO_ROOT / "cataclysm-tiles"):
            if candidate.is_file():
                return candidate
        raise FileNotFoundError(
            f"Could not find ./cataclysm or ./cataclysm-tiles in {REPO_ROOT}; pass binary_path or set CCB_BINARY"
        )

    def _rpc(self, method: str, params: dict[str, Any] | None = None, timeout: float = 90.0) -> dict[str, Any]:
        with self._lock:
            if not self.host or not self.port or not self.token:
                raise BridgeRpcError("Not connected to any running CCB dev_bridge. Call ccb_launch or ccb_connect first.")
            self._rpc_id += 1
            req_id = self._rpc_id
            payload = json.dumps(
                {
                    "jsonrpc": "2.0",
                    "id": req_id,
                    "token": self.token,
                    "method": method,
                    "params": params or {},
                },
                separators=(",", ":"),
            ).encode("utf-8") + b"\n"
            host, port = self.host, self.port

        with socket.create_connection((host, port), timeout=timeout) as sock:
            sock.settimeout(timeout)
            sock.sendall(payload)
            chunks: list[bytes] = []
            while True:
                data = sock.recv(65536)
                if not data:
                    break
                nl = data.find(b"\n")
                if nl != -1:
                    chunks.append(data[:nl])
                    break
                chunks.append(data)
        raw = b"".join(chunks).decode("utf-8", errors="replace").strip()
        if not raw:
            raise BridgeRpcError(f"Empty RPC reply for {method}")
        resp = json.loads(raw)
        if "error" in resp and resp["error"] is not None:
            err = resp["error"]
            raise BridgeRpcError(f"dev_bridge error ({err.get('code')}): {err.get('message')}")
        return resp.get("result", {})

    def _start_pty_drain(self, master_fd: int) -> None:
        def _drain() -> None:
            buf = b""
            while True:
                try:
                    data = os.read(master_fd, 4096)
                except OSError:
                    break
                if not data:
                    break
                buf += data
                while b"\n" in buf:
                    line, buf = buf.split(b"\n", 1)
                    self.pty_log_tail.append(line.decode("utf-8", errors="replace")[-240:])

        self.pty_drain_thread = threading.Thread(target=_drain, daemon=True)
        self.pty_drain_thread.start()

    def connect(
        self,
        info_path: str | None = None,
        host: str | None = None,
        port: int | None = None,
        token: str | None = None,
    ) -> dict[str, Any]:
        if info_path:
            p = Path(info_path).expanduser()
            data = json.loads(p.read_text(encoding="utf-8"))
            self.host = str(data["host"])
            self.port = int(data["port"])
            self.token = str(data["token"])
            self.info_path = p
            self.owns_info_path = False
        elif host and port and token:
            self.host = host
            self.port = int(port)
            self.token = token
            self.info_path = None
            self.owns_info_path = False
        else:
            raise ValueError("Provide either info_path or (host, port, token)")

        status = self._rpc("status")
        return {
            "ok": True,
            "host": self.host,
            "port": self.port,
            "status": status,
        }

    def launch(
        self,
        binary_path: str | None = None,
        userdir: str | None = None,
        world: str | None = None,
        noverify: bool = False,
        extra_args: list[str] | None = None,
        cols: int = 120,
        rows: int = 40,
        timeout_sec: float = 30.0,
    ) -> dict[str, Any]:
        if self.proc is not None and self.proc.poll() is None:
            self.stop()

        exe = self._find_binary(binary_path)
        self.temp_root = Path(tempfile.mkdtemp(prefix="ccb_dev_mcp_"))
        info_file = self.temp_root / "bridge_info.json"
        if userdir:
            ud = Path(userdir).expanduser()
            ud.mkdir(parents=True, exist_ok=True)
        else:
            ud = self.temp_root / "userdir"
            ud.mkdir(parents=True, exist_ok=True)

        ud_arg = str(ud)
        if not ud_arg.endswith(os.sep):
            ud_arg += os.sep

        cmd = [
            str(exe),
            "--userdir",
            ud_arg,
            "--dev-bridge",
            "127.0.0.1:0",
            "--dev-bridge-info",
            str(info_file),
        ]
        if noverify:
            cmd.append("--noverify")
        if world:
            cmd.extend(["--world", world])
        if extra_args:
            cmd.extend(extra_args)

        self.pty_log_tail.clear()
        if os.name != "nt":
            master_fd, slave_fd = pty.openpty()
            fcntl.ioctl(slave_fd, termios.TIOCSWINSZ, struct.pack("HHHH", int(rows), int(cols), 0, 0))
            env = dict(os.environ)
            env.setdefault("TERM", "xterm-256color")
            env.setdefault("LANG", "C.UTF-8")
            env.setdefault("LC_ALL", "C.UTF-8")
            env.setdefault("ESCDELAY", "25")

            def _preexec() -> None:
                os.setsid()
                fcntl.ioctl(slave_fd, termios.TIOCSCTTY, 0)

            self.proc = subprocess.Popen(
                cmd,
                cwd=exe.parent,
                stdin=slave_fd,
                stdout=slave_fd,
                stderr=slave_fd,
                env=env,
                preexec_fn=_preexec,
                close_fds=True,
            )
            os.close(slave_fd)
            self.pty_master_fd = master_fd
            self._start_pty_drain(master_fd)
        else:
            self.proc = subprocess.Popen(cmd, cwd=exe.parent)

        self.info_path = info_file
        self.owns_info_path = True

        deadline = time.monotonic() + float(timeout_sec)
        last_err = ""
        while time.monotonic() < deadline:
            if self.proc.poll() is not None:
                tail = "\n".join(self.pty_log_tail)
                rc = self.proc.returncode
                self.stop()
                raise BridgeRpcError(f"Game exited early (rc={rc}). Output tail:\n{tail}")
            if info_file.is_file():
                try:
                    info = json.loads(info_file.read_text(encoding="utf-8"))
                    self.host = str(info["host"])
                    self.port = int(info["port"])
                    self.token = str(info["token"])
                    pong = self._rpc("ping", timeout=2.0)
                    return {
                        "ok": True,
                        "host": self.host,
                        "port": self.port,
                        "pid": pong.get("pid", self.proc.pid),
                        "version": pong.get("version"),
                        "info_path": str(info_file),
                        "userdir": str(ud),
                    }
                except Exception as exc:
                    last_err = str(exc)
            time.sleep(0.1)

        tail = "\n".join(self.pty_log_tail)
        self.stop()
        raise BridgeRpcError(f"Timed out waiting for dev_bridge ({last_err}). Output tail:\n{tail}")

    def stop(self) -> dict[str, Any]:
        rc: int | None = None
        if self.proc is not None:
            if self.proc.poll() is None:
                try:
                    if os.name != "nt":
                        os.killpg(os.getpgid(self.proc.pid), signal.SIGTERM)
                    else:
                        self.proc.terminate()
                    rc = self.proc.wait(timeout=5.0)
                except Exception:
                    try:
                        if os.name != "nt":
                            os.killpg(os.getpgid(self.proc.pid), signal.SIGKILL)
                        else:
                            self.proc.kill()
                        rc = self.proc.wait(timeout=3.0)
                    except Exception:
                        pass
            else:
                rc = self.proc.returncode
            self.proc = None

        if self.pty_master_fd is not None:
            try:
                os.close(self.pty_master_fd)
            except OSError:
                pass
            self.pty_master_fd = None

        if self.owns_info_path and self.info_path is not None:
            self.info_path.unlink(missing_ok=True)
        if self.temp_root is not None:
            shutil.rmtree(self.temp_root, ignore_errors=True)
            self.temp_root = None

        self.host = None
        self.port = None
        self.token = None
        self.info_path = None
        self.owns_info_path = False
        return {"ok": True, "exit_code": rc}

    def call_tool(self, name: str, arguments: dict[str, Any]) -> dict[str, Any]:
        if name == "ccb_launch":
            return self.launch(**arguments)
        if name == "ccb_connect":
            return self.connect(**arguments)
        if name == "ccb_stop":
            return self.stop()
        if name == "ccb_status":
            return self._rpc("status")
        if name == "ccb_snapshot":
            return self._rpc("snapshot", arguments)
        if name == "ccb_eval_lua":
            return self._rpc("eval_lua", arguments)
        if name == "ccb_reload_lua":
            return self._rpc("reload_lua", arguments)
        if name == "ccb_send_keys":
            wait_ms = int(arguments.get("wait_ms", 5000))
            return self._rpc("send_keys", arguments, timeout=max(30.0, wait_ms / 1000.0 + 15.0))
        if name == "ccb_drain_errors":
            return self._rpc("drain_errors")
        if name == "ccb_screen_text":
            return self._rpc("screen_text")
        if name == "ccb_debug_action":
            return self._rpc("debug_action", arguments)
        if name == "ccb_controller":
            return self._rpc("controller", arguments)
        if name == "ccb_play_command":
            return self._rpc("play_command", arguments)
        if name == "ccb_step_turn":
            return self._rpc("step_turn", arguments)
        if name == "ccb_prompt_control":
            return self._rpc("prompt_control", arguments)
        if name == "ccb_zeus_inspect":
            return self._rpc("zeus_inspect", arguments)
        if name == "ccb_zeus_command":
            return self._rpc("zeus_command", arguments)
        if name == "ccb_world_view":
            return self._rpc("world_view", arguments)
        raise KeyError(f"Unknown tool: {name}")


def handle_mcp_request(manager: DevBridgeManager, msg: dict[str, Any]) -> dict[str, Any] | None:
    msg_id = msg.get("id")
    method = msg.get("method")
    params = msg.get("params") or {}

    if method is None:
        return None
    if msg_id is None:
        # JSON-RPC notifications (e.g. notifications/initialized) must not receive replies.
        return None

    def ok_reply(result: dict[str, Any]) -> dict[str, Any]:
        return {"jsonrpc": "2.0", "id": msg_id, "result": result}

    def err_reply(code: int, message: str) -> dict[str, Any]:
        return {"jsonrpc": "2.0", "id": msg_id, "error": {"code": code, "message": message}}

    if method == "initialize":
        client_ver = params.get("protocolVersion") or MCP_PROTOCOL_VERSION
        return ok_reply(
            {
                "protocolVersion": client_ver,
                "capabilities": {"tools": {"listChanged": False}},
                "serverInfo": {"name": "ccb-dev-mcp", "version": "0.1.0"},
            }
        )
    if method == "ping":
        return ok_reply({})
    if method == "tools/list":
        return ok_reply({"tools": TOOLS_SPEC})
    if method == "tools/call":
        tool_name = params.get("name", "")
        arguments = params.get("arguments") or {}
        if not isinstance(arguments, dict):
            return err_reply(-32602, "tools/call arguments must be an object")
        try:
            res = manager.call_tool(tool_name, arguments)
            return ok_reply(
                {
                    "content": [{"type": "text", "text": json.dumps(res, ensure_ascii=False, indent=2)}],
                    "structuredContent": res,
                    "isError": False,
                }
            )
        except KeyError as exc:
            return err_reply(-32602, str(exc))
        except Exception as exc:
            err_payload = {"ok": False, "error": str(exc)}
            return ok_reply(
                {
                    "content": [{"type": "text", "text": json.dumps(err_payload, ensure_ascii=False, indent=2)}],
                    "structuredContent": err_payload,
                    "isError": True,
                }
            )
    return err_reply(-32601, f"Unsupported MCP method: {method}")


def run_stdio_server(manager: DevBridgeManager) -> int:
    while True:
        line = sys.stdin.readline()
        if not line:
            break
        raw = line.strip()
        if not raw:
            continue
        try:
            msg = json.loads(raw)
        except json.JSONDecodeError as exc:
            resp = {"jsonrpc": "2.0", "id": None, "error": {"code": -32700, "message": f"Parse error: {exc}"}}
            sys.stdout.write(json.dumps(resp, ensure_ascii=False) + "\n")
            sys.stdout.flush()
            continue
        reply = handle_mcp_request(manager, msg)
        if reply is not None:
            sys.stdout.write(json.dumps(reply, ensure_ascii=False) + "\n")
            sys.stdout.flush()
    return 0


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="CCB local AI Dev Bridge MCP server")
    parser.add_argument("--call", help="Invoke a single tool directly from the CLI and exit.")
    parser.add_argument("--args", default="{}", help="JSON arguments for --call.")
    parser.add_argument("--info", help="Bridge info file path for CLI --call invocations.")
    args = parser.parse_args(argv)

    manager = DevBridgeManager()
    atexit.register(manager.stop)

    if args.call:
        if args.info:
            manager.connect(info_path=args.info)
        res = manager.call_tool(args.call, json.loads(args.args))
        print(json.dumps(res, ensure_ascii=False, indent=2))
        return 0

    return run_stdio_server(manager)


if __name__ == "__main__":
    raise SystemExit(main())
