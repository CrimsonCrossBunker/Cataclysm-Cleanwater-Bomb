#!/usr/bin/env python3
"""Live 11-tool MCP stdio end-to-end smoke test against ./cataclysm."""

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
    for name in ("cataclysm", "cataclysm-tiles"):
        candidate = REPO_ROOT / name
        if candidate.is_file():
            return candidate
    return REPO_ROOT / "cataclysm"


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

    def rpc(self, method: str, params: dict[str, Any] | None = None) -> dict[str, Any]:
        assert self._proc.stdin is not None and self._proc.stdout is not None
        self._req_id += 1
        req_id = self._req_id
        msg: dict[str, Any] = {"jsonrpc": "2.0", "id": req_id, "method": method}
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
                    raise RuntimeError(f"RPC error for {method}: {resp['error']}")
                return resp["result"]

    def notify(self, method: str, params: dict[str, Any] | None = None) -> None:
        assert self._proc.stdin is not None
        msg: dict[str, Any] = {"jsonrpc": "2.0", "method": method}
        if params is not None:
            msg["params"] = params
        self._proc.stdin.write(json.dumps(msg) + "\n")
        self._proc.stdin.flush()

    def call_tool(self, name: str, arguments: dict[str, Any] | None = None) -> dict[str, Any]:
        res = self.rpc("tools/call", {"name": name, "arguments": arguments or {}})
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
        if len(tool_names) != 11:
            raise AssertionError(f"Expected 11 MCP tools, got {tool_names}")
        print(f"[1/11] tools/list ok: {len(tool_names)} tools")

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
        print(f"[2/11] ccb_launch ok in {time.time() - t0:.2f}s ({launch['host']}:{launch['port']})")

        conn = client.call_tool("ccb_connect", {"info_path": info_path})
        if not conn.get("ok"):
            raise AssertionError(f"ccb_connect failed: {conn}")
        print("[3/11] ccb_connect ok")

        screen = client.call_tool("ccb_screen_text", {})
        non_empty = [line for line in screen["lines"] if line.strip()]
        print(f"[4/11] initial ccb_screen_text ok ({len(non_empty)} lines)")

        joined = "\n".join(non_empty)
        if "Lua" in joined or "Enter" in joined or "Space" in joined or "MOTD" not in joined:
            client.call_tool("ccb_send_keys", {"keys": ["ENTER"], "wait_ms": 5000})

        client.call_tool("ccb_send_keys", {"keys": ["w", "ENTER", "f", "Y"], "wait_ms": 15000})
        nav = client.call_tool("ccb_send_keys", {"keys": ["n", "d"], "wait_ms": 45000})
        st = client.call_tool("ccb_status", {})
        if not st.get("in_world"):
            raise AssertionError(f"Failed to enter world: status={st}, nav={nav}")
        print(f"[5/11] entered world (settled={nav['settled']}, turn={st.get('turn')})")

        snap1 = client.call_tool("ccb_snapshot", {"radius": 8})
        print(f"[6/11] ccb_snapshot ok (pos={snap1['player']['pos_bub']})")

        step = client.call_tool("ccb_send_keys", {"keys": ["."], "wait_ms": 5000})
        if not step.get("settled"):
            raise AssertionError(f"Turn advance did not settle: {step}")
        print("[7/11] advance turn ok")

        assert client.call_tool("ccb_debug_action", {"action": "give_item", "item_id": "crowbar", "count": 1})["ok"]
        assert client.call_tool(
            "ccb_debug_action",
            {"action": "give_item", "item_id": "water_clean", "count": 1, "in_container": True},
        )["ok"]
        assert client.call_tool(
            "ccb_debug_action",
            {"action": "spawn_monster", "monster_id": "mon_zombie", "dx": 2, "dy": 0, "radius": 4},
        )["ok"]
        snap2 = client.call_tool("ccb_snapshot", {"radius": 10})
        inv_ids = [it["id"] for it in snap2["player"]["inventory"]]
        assert any(m["id"] == "mon_zombie" for m in snap2["monsters"]), f"Zombie missing: {snap2['monsters']}"
        assert "crowbar" in inv_ids, f"crowbar missing from inventory: {inv_ids}"
        assert "water_clean" in inv_ids, f"water_clean missing from inventory: {inv_ids}"
        clear_res = client.call_tool("ccb_debug_action", {"action": "clear_monsters", "radius": 20})
        assert clear_res["ok"] and clear_res["removed"] >= 1
        assert client.call_tool("ccb_debug_action", {"action": "teleport_rel", "dx": 1, "dy": 0, "dz": 0})["ok"]
        assert client.call_tool("ccb_debug_action", {"action": "set_trait", "trait_id": "FASTHEALER", "enabled": True})["ok"]
        assert client.call_tool("ccb_debug_action", {"action": "heal_all"})["ok"]
        assert client.call_tool("ccb_debug_action", {"action": "quicksave"})["ok"]
        print("[8/11] all 8 debug_action subcommands ok")

        lua_res = client.call_tool("ccb_eval_lua", {"code": "return 6 * 7"})
        if not lua_res.get("ok") or "42" not in lua_res.get("output", ""):
            raise AssertionError(f"Unexpected ccb_eval_lua result: {lua_res}")
        print("[9/11] ccb_eval_lua ok")

        rel_res = client.call_tool("ccb_reload_lua", {})
        if not rel_res.get("ok"):
            raise AssertionError(f"Unexpected ccb_reload_lua result: {rel_res}")
        print("[10/11] ccb_reload_lua ok")

        errs = client.call_tool("ccb_drain_errors", {})
        if errs.get("total_debugmsg_count", -1) != 0 or errs.get("count", -1) != 0:
            raise AssertionError(f"Unexpected debugmsg errors: {errs}")
        print("[11/11] ccb_drain_errors ok (0 errors)")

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
    parser = argparse.ArgumentParser(description="Run live 11-tool CCB MCP smoke test.")
    parser.add_argument("--binary", type=Path, default=resolve_default_binary())
    parser.add_argument("--server", type=Path, default=DEFAULT_SERVER)
    parser.add_argument("--timeout-sec", type=float, default=30.0)
    args = parser.parse_args()
    run_smoke(args.binary.resolve(), args.server.resolve(), args.timeout_sec)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
