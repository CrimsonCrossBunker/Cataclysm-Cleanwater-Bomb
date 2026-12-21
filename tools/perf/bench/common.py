#!/usr/bin/env python3
"""Shared helpers for reproducible CCB frame-profile benchmarks."""

from __future__ import annotations

import ctypes
import hashlib
import json
import os
from pathlib import Path
import shutil
import struct
import sys
import time
from typing import Any

REPO_ROOT = Path(__file__).resolve().parents[3]
DEFAULT_WORLD_NAME = "Longtown"
DEFAULT_SEED = 1337

DEFAULT_DESKTOP_OPTIONS: dict[str, str] = {
    "FRAME_RATE_LIMIT": "auto",
    "SMOOTH_CAMERA": "true",
    "VISION_PREPARATION_WORKERS": "4",
    "RENDER_PREPARATION_WORKERS": "4",
    "AI_REACHABILITY_WORKERS": "2",
    "MULTITHREADING_ENABLED": "false",
    "THREAD_POOL_WORKERS": "0",
}


def setup_sys_path(worktree: Path) -> None:
    for rel in ("tools/dev_mcp", "tools", "tools/perf"):
        p = str(worktree / rel)
        if p not in sys.path:
            sys.path.insert(0, p)


def default_binary(worktree: Path, preset: str = "dev-fast") -> Path:
    return worktree / "out" / "build" / preset / "cataclysm-tiles"


def make_env(
    profile_csv: Path | None = None, slow_ms: float = 20.0
) -> dict[str, str]:
    env = dict(os.environ)
    env["SDL_VIDEODRIVER"] = "offscreen"
    env["SDL_AUDIODRIVER"] = "dummy"
    env["CCB_SLOW_TURN_MS"] = str(slow_ms)
    if profile_csv is not None:
        env["CCB_FRAME_PROFILE"] = str(profile_csv)
    else:
        env.pop("CCB_FRAME_PROFILE", None)
    return env


class BenchClient:
    """Managed MCP dev_bridge session for a single benchmark run."""

    def __init__(
        self,
        worktree: Path,
        binary: Path,
        profile_csv: Path | None = None,
        *,
        slow_ms: float = 20.0,
        client_name: str = "ccb-perf-bench",
    ) -> None:
        setup_sys_path(worktree)
        from smoke_e2e import McpStdioClient  # type: ignore

        self.worktree = worktree
        self.binary = binary
        self._old_env = dict(os.environ)
        if profile_csv is not None:
            os.environ["CCB_FRAME_PROFILE"] = str(profile_csv)
        else:
            os.environ.pop("CCB_FRAME_PROFILE", None)
        os.environ["SDL_VIDEODRIVER"] = "offscreen"
        os.environ["SDL_AUDIODRIVER"] = "dummy"
        os.environ["CCB_SLOW_TURN_MS"] = str(slow_ms)
        self.client = McpStdioClient(
            worktree / "tools/dev_mcp/server.py", worktree
        )
        self.client.rpc(
            "initialize",
            {
                "protocolVersion": "2024-11-05",
                "capabilities": {},
                "clientInfo": {"name": client_name, "version": "1.0"},
            },
        )
        self.client.notify("notifications/initialized")

    def launch_and_connect(
        self,
        userdir: Path,
        *,
        world: str | None = None,
        extra_args: list[str] | None = None,
        timeout_sec: float = 45.0,
    ) -> dict[str, Any]:
        (userdir / "config").mkdir(parents=True, exist_ok=True)
        launch = self.client.call_tool(
            "ccb_launch",
            {
                "binary_path": str(self.binary),
                "userdir": str(userdir) + "/",
                "world": world,
                "noverify": True,
                "extra_args": extra_args or [],
                "timeout_sec": timeout_sec,
            },
        )
        conn = self.client.call_tool(
            "ccb_connect", {"info_path": launch["info_path"]}
        )
        if not conn.get("ok"):
            raise RuntimeError(f"ccb_connect failed: {conn}")
        return launch

    def enter_loaded_world(self) -> dict[str, Any]:
        for _ in range(30):
            st = self.client.call_tool("ccb_status", {})
            if st.get("in_world"):
                return st
            time.sleep(0.1)
        scr = self.client.call_tool("ccb_screen_text", {})
        joined = "\n".join(scr.get("lines", []))
        if "MOTD" not in joined:
            self.client.call_tool(
                "ccb_send_keys", {"keys": ["ENTER"], "wait_ms": 10000}
            )
        st = self.client.call_tool("ccb_status", {})
        if not st.get("in_world"):
            self.client.call_tool(
                "ccb_send_keys", {"keys": ["l", "ENTER"], "wait_ms": 30000}
            )
            st = self.client.call_tool("ccb_status", {})
        if not st.get("in_world"):
            self.client.call_tool(
                "ccb_send_keys", {"keys": ["ENTER"], "wait_ms": 30000}
            )
            st = self.client.call_tool("ccb_status", {})
        if not st.get("in_world"):
            raise RuntimeError(f"Could not enter saved world: {st}")
        return st

    def close(self, *, graceful_quit: bool = True) -> None:
        if graceful_quit:
            try:
                st = self.client.call_tool("ccb_status", {})
                if st.get("in_world"):
                    self.client.call_tool(
                        "ccb_debug_action", {"action": "quit_game"}
                    )
                    self.client.call_tool(
                        "ccb_send_keys", {"keys": ["SPACE"], "wait_ms": 1500}
                    )
            except Exception:
                pass
            try:
                self.client.call_tool(
                    "ccb_send_keys", {"keys": ["q", "y"], "wait_ms": 1500}
                )
            except Exception:
                pass
            time.sleep(0.3)
        try:
            self.client.call_tool("ccb_stop", {})
        except Exception:
            pass
        try:
            self.client.close()
        finally:
            os.environ.clear()
            os.environ.update(self._old_env)


def patch_options(userdir: Path, updates: dict[str, str]) -> None:
    opts_path = userdir / "config/options.json"
    data = json.loads(opts_path.read_text(encoding="utf-8"))
    found = set()
    for entry in data:
        name = entry.get("name")
        if name in updates:
            entry["value"] = updates[name]
            found.add(name)
    missing = set(updates.keys()) - found
    if missing:
        raise KeyError(f"Missing options in {opts_path}: {sorted(missing)}")
    opts_path.write_text(json.dumps(data, indent=2), encoding="utf-8")


def clone_fixture(
    src: Path,
    out_dir: Path,
    name: str,
    opt_updates: dict[str, str] | None = None,
) -> Path:
    dest = out_dir / name
    if dest.exists():
        shutil.rmtree(dest)
    shutil.copytree(src, dest)
    dbg = dest / "config/debug.log"
    if dbg.exists():
        dbg.unlink()
    if opt_updates:
        patch_options(dest, opt_updates)
    return dest


def summarize_in_world(
    worktree: Path, rows: list[Any], top_n: int = 10
) -> dict[str, Any]:
    setup_sys_path(worktree)
    import analyze_frame_profile  # type: ignore

    start_idx = analyze_frame_profile.find_in_world_start_idx(rows)
    return analyze_frame_profile.summarize_frames(
        rows[start_idx:], top_n=top_n
    )


def summarize_in_world_split(
    worktree: Path, rows: list[Any], top_n: int = 10
) -> dict[str, Any]:
    setup_sys_path(worktree)
    import analyze_frame_profile  # type: ignore

    return analyze_frame_profile.split_cold_and_steady_state(
        rows, top_n=top_n
    )


def find_city_or_road_anchor(client: Any) -> dict[str, int] | None:
    snap = client.call_tool("ccb_snapshot", {"radius": 1})
    pos = snap["player"]["pos_abs"]
    lua = f"""
local ccb = require("ccb")
local c = ccb.services.coords
local ms_pt = c.tripoint_abs_ms({pos['x']}, {pos['y']}, {pos['z']})
local p = c.project_to(ms_pt, "abs_omt")
local city = ccb.services.overmap.closest_city(p, false)
if not city.ok or not city.value or not city.value.position then
    return "NONE"
end
local pos = city.value.position
local ms = c.project_combine(pos, c.tripoint_omt_ms(12, 12, 0))
return string.format("%d,%d,%d", ms.x, ms.y, ms.z)
"""
    res = client.call_tool("ccb_eval_lua", {"code": lua})
    out = res.get("output", "").strip().strip('"')
    if not res.get("ok") or out == "NONE" or "," not in out:
        return None
    x, y, z = (int(v) for v in out.split(","))
    return {"x": x, "y": y, "z": z}


def walk_cardinal(client: Any, steps: int = 300) -> dict[str, Any]:
    key_map = {
        (1, 0): "RIGHT",
        (0, 1): "DOWN",
        (-1, 0): "LEFT",
        (0, -1): "UP",
    }
    order = [(1, 0), (0, 1), (-1, 0), (0, -1)]
    cur_dir_idx = 0
    steps_done = 0
    turns_start = client.call_tool("ccb_status", {})["turn"]
    while steps_done < steps:
        chunk = min(15, steps - steps_done)
        before = client.call_tool(
            "ccb_snapshot", {"radius": 1}
        )["player"]["pos_abs"]
        dx, dy = order[cur_dir_idx]
        client.call_tool(
            "ccb_send_keys",
            {"keys": [key_map[(dx, dy)]] * chunk, "wait_ms": 20000},
        )
        st = client.call_tool("ccb_status", {})
        if st.get("ui_stack_depth", 1) > 1:
            client.call_tool(
                "ccb_send_keys",
                {"keys": ["ESCAPE", "n", "ESCAPE"], "wait_ms": 5000},
            )
        after = client.call_tool(
            "ccb_snapshot", {"radius": 1}
        )["player"]["pos_abs"]
        steps_done += chunk
        if after == before:
            cur_dir_idx = (cur_dir_idx + 1) % len(order)
            ndx, ndy = order[cur_dir_idx]
            client.call_tool(
                "ccb_debug_action",
                {
                    "action": "teleport_rel",
                    "dx": ndx * 2,
                    "dy": ndy * 2,
                    "dz": 0,
                },
            )
            client.call_tool("ccb_debug_action", {"action": "heal_all"})
    turns_end = client.call_tool("ccb_status", {})["turn"]
    return {"steps_requested": steps, "turns_elapsed": turns_end - turns_start}


def canonical_player_sav_hash(sav_zzip: Path) -> str:
    zstd = ctypes.CDLL("libzstd.so.1")
    zstd.ZSTD_decompress.restype = ctypes.c_size_t
    zstd.ZSTD_decompress.argtypes = [
        ctypes.c_void_p,
        ctypes.c_size_t,
        ctypes.c_void_p,
        ctypes.c_size_t,
    ]
    zstd.ZSTD_getFrameContentSize.restype = ctypes.c_uint64
    zstd.ZSTD_getFrameContentSize.argtypes = [
        ctypes.c_void_p,
        ctypes.c_size_t,
    ]
    zstd.ZSTD_findFrameCompressedSize.restype = ctypes.c_size_t
    zstd.ZSTD_findFrameCompressedSize.argtypes = [
        ctypes.c_void_p,
        ctypes.c_size_t,
    ]

    data = sav_zzip.read_bytes()
    pos = 0
    while pos + 4 <= len(data):
        (magic,) = struct.unpack_from("<I", data, pos)
        if (magic & 0xFFFFFFF0) == 0x184D2A50:
            (fsize,) = struct.unpack_from("<I", data, pos + 4)
            pos += 8 + fsize
        elif magic == 0xFD2FB528:
            csize = zstd.ZSTD_findFrameCompressedSize(
                data[pos:], len(data) - pos
            )
            dsize = zstd.ZSTD_getFrameContentSize(data[pos:], csize)
            buf = ctypes.create_string_buffer(
                dsize if dsize < 10_000_000 else 2_000_000
            )
            res = zstd.ZSTD_decompress(buf, len(buf), data[pos:], csize)
            txt = buf.raw[:res].decode("utf-8", errors="replace")
            idx = txt.find("{")
            hdr = txt[:idx]
            obj = json.loads(txt[idx:])
            canon = hdr + json.dumps(
                obj, sort_keys=True, separators=(",", ":")
            )
            return hashlib.sha256(canon.encode("utf-8")).hexdigest()
        else:
            break
    raise RuntimeError(f"No zstd frame found in {sav_zzip}")
