#!/usr/bin/env python3
"""Fixed-seed CCB benchmark, vehicle drive, and determinism runner."""

from __future__ import annotations

import argparse
import json
from pathlib import Path
import subprocess
import sys
import time
from typing import Any

SCRIPT_DIR = Path(__file__).resolve().parent
if str(SCRIPT_DIR) not in sys.path:
    sys.path.insert(0, str(SCRIPT_DIR))

import common  # noqa: E402
import make_fixture  # noqa: E402


def run_scene_a_urban(
    worktree: Path,
    binary: Path,
    base_ud: Path,
    out_dir: Path,
    world_name: str,
    *,
    night: bool,
) -> dict[str, Any]:
    common.setup_sys_path(worktree)
    import analyze_frame_profile  # type: ignore

    name = "scene_a_night" if night else "scene_a_day"
    csv_path = out_dir / f"{name}.csv"
    ud = common.clone_fixture(
        base_ud, out_dir, f"ud_{name}", common.DEFAULT_DESKTOP_OPTIONS
    )
    bc = common.BenchClient(worktree, binary, profile_csv=csv_path)
    try:
        bc.launch_and_connect(
            ud, world=world_name, extra_args=["--world", world_name]
        )
        bc.enter_loaded_world()
        city_ms = common.find_city_or_road_anchor(bc.client)
        if city_ms is not None:
            bc.client.call_tool(
                "ccb_zeus_command",
                {
                    "action": "teleport_entity",
                    "target_kind": "actor",
                    "id": 1,
                    "dest_x": city_ms["x"],
                    "dest_y": city_ms["y"],
                    "dest_z": city_ms["z"],
                },
            )
        if night:
            bc.client.call_tool(
                "ccb_zeus_command",
                {
                    "action": "set_environment",
                    "turn_delta": 50400,
                    "weather_id": "clear",
                },
            )
        else:
            bc.client.call_tool(
                "ccb_zeus_command",
                {"action": "set_environment", "weather_id": "clear"},
            )
        bc.client.call_tool("ccb_debug_action", {"action": "heal_all"})
        info = common.walk_cardinal(bc.client, steps=300)
        end_st = bc.client.call_tool("ccb_status", {})
    finally:
        bc.close()
    rows = analyze_frame_profile.read_frame_csv(csv_path)
    dbg_log = ud / "config/debug.log"
    log_data = (
        analyze_frame_profile.parse_slow_turn_log(dbg_log)
        if dbg_log.is_file()
        else None
    )
    split = common.summarize_in_world_split(worktree, rows, top_n=10)
    return {
        "scene": name,
        "csv": str(csv_path),
        "info": info,
        "end_pos": end_st["player"]["pos_abs"],
        "summary": analyze_frame_profile.summarize_frames(rows, top_n=10),
        "in_world_summary": split["in_world_summary"],
        "cold_first_frame": split["cold_first_frame"],
        "steady_state_summary": split["steady_state_summary"],
        "log": log_data,
    }


def run_scene_b_idle(
    worktree: Path,
    binary: Path,
    base_ud: Path,
    out_dir: Path,
    world_name: str,
    *,
    rain: bool,
) -> dict[str, Any]:
    common.setup_sys_path(worktree)
    import analyze_frame_profile  # type: ignore

    name = "scene_b_idle_rain" if rain else "scene_b_idle_clear"
    csv_path = out_dir / f"{name}.csv"
    ud = common.clone_fixture(
        base_ud, out_dir, f"ud_{name}", common.DEFAULT_DESKTOP_OPTIONS
    )
    bc = common.BenchClient(worktree, binary, profile_csv=csv_path)
    idle_duration_s = 12.0
    try:
        bc.launch_and_connect(
            ud, world=world_name, extra_args=["--world", world_name]
        )
        bc.enter_loaded_world()
        bc.client.call_tool(
            "ccb_debug_action",
            {"action": "teleport_rel", "dx": 15, "dy": 0, "dz": 0},
        )
        bc.client.call_tool(
            "ccb_debug_action", {"action": "clear_monsters", "radius": 60}
        )
        bc.client.call_tool(
            "ccb_zeus_command",
            {
                "action": "set_environment",
                "weather_id": "rain" if rain else "clear",
            },
        )
        bc.client.call_tool("ccb_send_keys", {"keys": ["."], "wait_ms": 5000})
        time.sleep(2.0)
        t_idle_start = time.monotonic()
        time.sleep(idle_duration_s)
        t_setup_end = time.monotonic()
    finally:
        bc.close()
    rows = analyze_frame_profile.read_frame_csv(csv_path)
    idle_win_ms = int((t_setup_end - t_idle_start) * 1000)
    tail_rows = (
        [
            r
            for r in rows[:-1]
            if r.timestamp_ms >= rows[-2].timestamp_ms - idle_win_ms
        ]
        if len(rows) >= 2
        else []
    )
    dbg_log = ud / "config/debug.log"
    idle_fps = round(len(tail_rows) / max(0.1, t_setup_end - t_idle_start), 2)
    lfill_cnt = sum(1 for r in tail_rows if r.lightmap_filled_layers > 0)
    log_data = (
        analyze_frame_profile.parse_slow_turn_log(dbg_log)
        if dbg_log.is_file()
        else None
    )
    split = common.summarize_in_world_split(worktree, rows, top_n=10)
    return {
        "scene": name,
        "csv": str(csv_path),
        "idle_window_s": round(t_setup_end - t_idle_start, 2),
        "tail_idle_frames": len(tail_rows),
        "tail_idle_fps": idle_fps,
        "tail_idle_lightmap_fills": lfill_cnt,
        "summary": analyze_frame_profile.summarize_frames(rows, top_n=10),
        "in_world_summary": split["in_world_summary"],
        "cold_first_frame": split["cold_first_frame"],
        "steady_state_summary": split["steady_state_summary"],
        "log": log_data,
    }


def _clear_drive_corridor(
    client: Any,
    pos: dict[str, int],
    dx_ahead: int = 44,
    *,
    clear_spawn: bool = False,
) -> None:
    dx_min = -6 if clear_spawn else 6
    lua = f"""
local ccb = require("ccb")
local s = ccb.services
local m = s.map
local pav = s.types.id("terrain", "t_pavement")
local px, py, pz = {pos['x']}, {pos['y']}, {pos['z']}
for dx = -6, {dx_ahead} do
    for dy = -3, 3 do
        local x = px + dx
        local y = py + dy
        local p = s.coords.tripoint_abs_ms(x, y, pz)
        local tk = m.tile(p)
        if tk.ok and tk.value then
            local sn = m.snapshot(tk.value)
            if sn.ok and sn.value then
                local ch = {{ terrain = pav, furniture_clear = true }}
                m.edit(tk.value, sn.value.revision, ch)
            end
        end
    end
end
local loaded = s.vehicles.loaded({{
    center = s.coords.tripoint_abs_ms(px, py, pz),
    radius = {dx_ahead},
}})
if loaded.ok and loaded.value then
    local items = loaded.value.items or loaded.value
    for _, item in ipairs(items) do
        local h = item.handle
        if h then
            local ctrl = s.vehicles.is_player_controlling(h)
            if not (ctrl.ok and ctrl.value == true) then
                local vp = (item.vehicle and item.vehicle.position)
                    or item.position
                if vp then
                    local dx = vp.x - px
                    local dy = vp.y - py
                    if dx >= {dx_min} and dx <= {dx_ahead}
                        and dy >= -6 and dy <= 6 then
                        s.vehicles.destroy(h)
                    end
                end
            end
        end
    end
end
return "ok"
"""
    client.call_tool("ccb_eval_lua", {"code": lua})


def _parse_sim_thread_summary(dbg_log: Path) -> dict[str, float] | None:
    if not dbg_log.is_file():
        return None
    text = dbg_log.read_text(encoding="utf-8", errors="replace")
    last_line = None
    for line in text.splitlines():
        if "sim_thread_summary:" in line:
            last_line = line
    if not last_line:
        return None
    after = last_line.split("sim_thread_summary:", 1)[1].strip()
    parsed: dict[str, float] = {}
    for tok in after.split():
        if "=" in tok:
            k, v = tok.split("=", 1)
            try:
                parsed[k] = float(v)
            except ValueError:
                pass
    return parsed or None


def run_scene_c_real_drive(
    worktree: Path,
    binary: Path,
    base_ud: Path,
    out_dir: Path,
    world_name: str,
    *,
    target_distance: int = 600,
    min_distance_dx: int = 500,
) -> dict[str, Any]:
    """Drive powered subtile humvee east >=500 tiles across boundaries."""
    common.setup_sys_path(worktree)
    import analyze_frame_profile  # type: ignore

    name = "scene_c_real_drive"
    csv_path = out_dir / f"{name}.csv"
    ud = common.clone_fixture(
        base_ud, out_dir, f"ud_{name}", common.DEFAULT_DESKTOP_OPTIONS
    )
    bc = common.BenchClient(worktree, binary, profile_csv=csv_path)
    turns_start = 0
    turns_end = 0
    controlling_checks = 0
    quicksaves = 0
    max_velocity = 0
    try:
        bc.launch_and_connect(
            ud, world=world_name, extra_args=["--world", world_name]
        )
        bc.enter_loaded_world()
        # Move outside starter shelter onto open ground, then clear lane.
        bc.client.call_tool(
            "ccb_debug_action",
            {"action": "teleport_rel", "dx": 20, "dy": 0, "dz": 0},
        )
        bc.client.call_tool(
            "ccb_debug_action", {"action": "clear_monsters", "radius": 60}
        )
        bc.client.call_tool("ccb_debug_action", {"action": "heal_all"})
        start_pos = bc.client.call_tool(
            "ccb_snapshot", {"radius": 1}
        )["player"]["pos_abs"]
        _clear_drive_corridor(
            bc.client, start_pos, dx_ahead=64, clear_spawn=True
        )

        # Spawn intact fully-fueled subtile humvee facing east (rot=0).
        setup_lua = f"""
local ccb = require("ccb")
local s = ccb.services
local tx = {start_pos['x']} + 5
local target = s.coords.tripoint_abs_ms(tx, {start_pos['y']}, {start_pos['z']})
local res = s.vehicles.spawn(
    s.types.id("vehicle_prototype", "humvee"),
    target,
    {{ status = 0, fuel_percent = 100, rotation_degrees = 0 }}
)
if not res.ok then
    local msg = res.error and res.error.message or ""
    return "SPAWN_ERR:" .. tostring(msg)
end
local veh = res.value.handle
local parts = s.vehicles.parts(veh, {{ offset = 0, limit = 150 }})
local ctrl_pos = nil
if parts.ok and parts.value and parts.value.items then
    for _, pt in ipairs(parts.value.items) do
        local pid = tostring(pt.id)
        if pid == "controls" or string.find(pid, "controls") then
            ctrl_pos = pt.position
            break
        end
    end
end
if not ctrl_pos then return "NO_CTRL" end
return string.format("OK:%d,%d,%d", ctrl_pos.x, ctrl_pos.y, ctrl_pos.z)
"""
        setup_res = bc.client.call_tool("ccb_eval_lua", {"code": setup_lua})
        out = setup_res.get("output", "").strip().strip('"')
        if not out.startswith("OK:"):
            raise RuntimeError(f"Failed spawning humvee: {out}")
        cx, cy, cz = (int(v) for v in out[3:].split(","))

        # Board driver's seat via north door (left door y=-9, seat at y=-5).
        # Stepping DOWN opens left door and boards driver's seat at (cx, cy).
        boarded = False
        for approach_dx, approach_dy, step_key in (
            (0, -2, "DOWN"),
            (0, 2, "UP"),
            (-2, 0, "RIGHT"),
        ):
            bc.client.call_tool(
                "ccb_zeus_command",
                {
                    "action": "teleport_entity",
                    "target_kind": "actor",
                    "id": 1,
                    "dest_x": cx + approach_dx,
                    "dest_y": cy + approach_dy,
                    "dest_z": cz,
                },
            )
            for _ in range(4):
                bc.client.call_tool(
                    "ccb_send_keys", {"keys": [step_key], "wait_ms": 5000}
                )
                st_b = bc.client.call_tool("ccb_status", {})
                if st_b.get("ui_stack_depth", 1) > 1:
                    bc.client.call_tool(
                        "ccb_send_keys",
                        {"keys": ["y", "ENTER", "ESCAPE"], "wait_ms": 3000},
                    )
                    st_b = bc.client.call_tool("ccb_status", {})
                pl = st_b.get("player", {})
                pabs = pl.get("pos_abs", {})
                if (
                    pl.get("in_vehicle") and
                    pabs.get("x") == cx and
                    pabs.get("y") == cy
                ):
                    boarded = True
                    break
            if boarded:
                break
        if not boarded:
            st_fail = bc.client.call_tool("ccb_status", {})
            raise RuntimeError(
                f"C_real_drive failed to board humvee controls at "
                f"({cx},{cy},{cz}): status={st_fail}"
            )

        # Grab controls ('^' takes control directly on unlocked humvee).
        bc.client.call_tool("ccb_send_keys", {"keys": ["^"], "wait_ms": 5000})
        st = bc.client.call_tool("ccb_status", {})
        if st.get("ui_stack_depth", 1) > 1:
            bc.client.call_tool(
                "ccb_send_keys",
                {"keys": ["y", "ENTER", "ESCAPE"], "wait_ms": 5000},
            )

        def _check_and_set_cruise(pos_xy: dict[str, int]) -> tuple[bool, int]:
            cruise_lua = f"""
local ccb = require("ccb")
local s = ccb.services
local px, py = {pos_xy['x']}, {pos_xy['y']}
local loaded = s.vehicles.loaded({{ radius = 16 }})
if not loaded.ok or not loaded.value then return "NO_LOADED" end
local items = loaded.value.items or loaded.value
local best_h = nil
local best_d = 999999
local ctrl_h = nil
for _, item in ipairs(items) do
    local h = item.handle
    if h then
        local c = s.vehicles.is_player_controlling(h)
        if c.ok and c.value == true then
            ctrl_h = h
            break
        end
        local vp = (item.vehicle and item.vehicle.position) or item.position
        if vp then
            local d = math.abs(vp.x - px) + math.abs(vp.y - py)
            if d < best_d then
                best_d = d
                best_h = h
            end
        end
    end
end
local h = ctrl_h or best_h
if not h then return "NO_VEH" end
s.vehicles.set_cruise_velocity(h, 4500)
local ctrl = s.vehicles.is_player_controlling(h)
local info = s.vehicles.get(h)
local vel = 0
if info.ok and info.value then
    local st = info.value.state or info.value
    local mot = info.value.motion or st
    vel = tonumber((mot and mot.velocity) or (st and st.velocity) or 0) or 0
end
return string.format("%s,%d", tostring(ctrl.ok and ctrl.value), vel)
"""
            res = bc.client.call_tool("ccb_eval_lua", {"code": cruise_lua})
            out_s = res.get("output", "").strip().strip('"')
            if not res.get("ok") or not out_s:
                raise RuntimeError(f"C_real_drive cruise_lua error: {res}")
            parts_o = out_s.split(",")
            is_c = parts_o[0] == "true"
            vel_tok = parts_o[1] if len(parts_o) > 1 else ""
            v = int(vel_tok) if vel_tok.lstrip("-").isdigit() else 0
            return is_c, v

        cur_pos = bc.client.call_tool(
            "ccb_snapshot", {"radius": 1}
        )["player"]["pos_abs"]
        init_ctrl, _ = _check_and_set_cruise(cur_pos)
        if not init_ctrl:
            raise RuntimeError(
                f"C_real_drive player did not take vehicle control at "
                f"{cur_pos}"
            )
        # Accelerate forward ('UP' raises cruise/throttle on east humvee).
        bc.client.call_tool(
            "ccb_send_keys",
            {"keys": ["UP", "UP", ".", "."], "wait_ms": 10000},
        )

        turns_start = bc.client.call_tool("ccb_status", {})["turn"]
        cur_pos = bc.client.call_tool(
            "ccb_snapshot", {"radius": 1}
        )["player"]["pos_abs"]
        for leg in range(180):
            dist = cur_pos["x"] - start_pos["x"]
            if dist >= target_distance:
                break
            _clear_drive_corridor(bc.client, cur_pos, dx_ahead=64)
            is_ctrl, cur_vel = _check_and_set_cruise(cur_pos)
            max_velocity = max(max_velocity, cur_vel)
            if is_ctrl:
                controlling_checks += 1
            else:
                bc.client.call_tool(
                    "ccb_send_keys", {"keys": ["^"], "wait_ms": 3000}
                )
                st_m = bc.client.call_tool("ccb_status", {})
                if st_m.get("ui_stack_depth", 1) > 1:
                    bc.client.call_tool(
                        "ccb_send_keys",
                        {"keys": ["y", "ENTER", "ESCAPE"], "wait_ms": 3000},
                    )
                _check_and_set_cruise(cur_pos)
            drive_keys = (
                ["UP", ".", "."] if cur_vel < 2000 else [".", ".", "."]
            )
            bc.client.call_tool(
                "ccb_send_keys", {"keys": drive_keys, "wait_ms": 15000}
            )
            st = bc.client.call_tool("ccb_status", {})
            if st.get("ui_stack_depth", 1) > 1:
                bc.client.call_tool(
                    "ccb_send_keys",
                    {"keys": ["ESCAPE", "n", "ESCAPE"], "wait_ms": 5000},
                )
            if leg % 15 == 14:
                bc.client.call_tool(
                    "ccb_debug_action", {"action": "quicksave"}
                )
                quicksaves += 1
            cur_pos = bc.client.call_tool(
                "ccb_snapshot", {"radius": 1}
            )["player"]["pos_abs"]
        if quicksaves == 0:
            bc.client.call_tool("ccb_debug_action", {"action": "quicksave"})
            quicksaves += 1
            bc.client.call_tool(
                "ccb_send_keys", {"keys": [".", "."], "wait_ms": 5000}
            )
            bc.client.call_tool("ccb_debug_action", {"action": "quicksave"})
            quicksaves += 1
        turns_end = bc.client.call_tool("ccb_status", {})["turn"]
        end_pos = cur_pos
    finally:
        bc.close()
    dist_dx = end_pos["x"] - start_pos["x"]
    assert dist_dx >= min_distance_dx, (
        f"C_real_drive failed minimum drive distance: "
        f"distance_dx={dist_dx} < {min_distance_dx} "
        f"(controlling_checks={controlling_checks}, "
        f"max_velocity={max_velocity})"
    )
    rows = analyze_frame_profile.read_frame_csv(csv_path)
    dbg_log = ud / "config/debug.log"
    log_data = (
        analyze_frame_profile.parse_slow_turn_log(dbg_log)
        if dbg_log.is_file()
        else None
    )
    split = common.summarize_in_world_split(worktree, rows, top_n=10)
    return {
        "scene": name,
        "csv": str(csv_path),
        "distance_dx": dist_dx,
        "turns_elapsed": turns_end - turns_start,
        "controlling_checks": controlling_checks,
        "max_velocity": max_velocity,
        "quicksaves": quicksaves,
        "sim_thread_summary": _parse_sim_thread_summary(dbg_log),
        "summary": analyze_frame_profile.summarize_frames(rows, top_n=10),
        "in_world_summary": split["in_world_summary"],
        "cold_first_frame": split["cold_first_frame"],
        "steady_state_summary": split["steady_state_summary"],
        "log": log_data,
    }


def run_scene_c2_boundary_teleport(
    worktree: Path,
    binary: Path,
    base_ud: Path,
    out_dir: Path,
    world_name: str,
) -> dict[str, Any]:
    """Legacy boundary-crossing jump+walk benchmark for A/B comparability."""
    common.setup_sys_path(worktree)
    import analyze_frame_profile  # type: ignore

    name = "scene_c2_boundary_teleport"
    csv_path = out_dir / f"{name}.csv"
    ud = common.clone_fixture(
        base_ud, out_dir, f"ud_{name}", common.DEFAULT_DESKTOP_OPTIONS
    )
    bc = common.BenchClient(worktree, binary, profile_csv=csv_path)
    try:
        bc.launch_and_connect(
            ud, world=world_name, extra_args=["--world", world_name]
        )
        bc.enter_loaded_world()
        start_pos = bc.client.call_tool(
            "ccb_snapshot", {"radius": 1}
        )["player"]["pos_abs"]
        spawn_lua = f"""
local ccb = require("ccb")
local s = ccb.services
local x, y, z = {start_pos['x']}, {start_pos['y']}, {start_pos['z']}
local target = s.coords.tripoint_abs_ms(x, y, z)
local proto = s.types.id("vehicle_prototype", "bicycle")
local opts = {{ status = 0, rotation_degrees = 0 }}
local res = s.vehicles.spawn(proto, target, opts)
return tostring(res.ok)
"""
        bc.client.call_tool("ccb_eval_lua", {"code": spawn_lua})
        for leg in range(60):
            jump_dx = 36 if leg % 3 == 0 else 12
            bc.client.call_tool(
                "ccb_debug_action",
                {"action": "teleport_rel", "dx": jump_dx, "dy": 0, "dz": 0},
            )
            bc.client.call_tool(
                "ccb_send_keys",
                {
                    "keys": ["RIGHT", "RIGHT", "RIGHT", "RIGHT"],
                    "wait_ms": 15000,
                },
            )
            st = bc.client.call_tool("ccb_status", {})
            if st.get("ui_stack_depth", 1) > 1:
                bc.client.call_tool(
                    "ccb_send_keys",
                    {"keys": ["ESCAPE", "n", "ESCAPE"], "wait_ms": 5000},
                )
            if leg % 20 == 19:
                bc.client.call_tool(
                    "ccb_debug_action", {"action": "quicksave"}
                )
        end_pos = bc.client.call_tool(
            "ccb_snapshot", {"radius": 1}
        )["player"]["pos_abs"]
    finally:
        bc.close()
    rows = analyze_frame_profile.read_frame_csv(csv_path)
    dbg_log = ud / "config/debug.log"
    log_data = (
        analyze_frame_profile.parse_slow_turn_log(dbg_log)
        if dbg_log.is_file()
        else None
    )
    split = common.summarize_in_world_split(worktree, rows, top_n=10)
    return {
        "scene": name,
        "csv": str(csv_path),
        "distance_dx": end_pos["x"] - start_pos["x"],
        "summary": analyze_frame_profile.summarize_frames(rows, top_n=10),
        "in_world_summary": split["in_world_summary"],
        "cold_first_frame": split["cold_first_frame"],
        "steady_state_summary": split["steady_state_summary"],
        "log": log_data,
    }


def run_scene_d_overmap(
    worktree: Path,
    binary: Path,
    base_ud: Path,
    out_dir: Path,
    world_name: str,
) -> dict[str, Any]:
    common.setup_sys_path(worktree)
    import analyze_frame_profile  # type: ignore

    name = "scene_d_overmap"
    csv_path = out_dir / f"{name}.csv"
    ud = common.clone_fixture(
        base_ud, out_dir, f"ud_{name}", common.DEFAULT_DESKTOP_OPTIONS
    )
    bc = common.BenchClient(worktree, binary, profile_csv=csv_path)
    try:
        bc.launch_and_connect(
            ud, world=world_name, extra_args=["--world", world_name]
        )
        bc.enter_loaded_world()
        bc.client.call_tool("ccb_send_keys", {"keys": ["m"], "wait_ms": 10000})
        pan_keys = (
            (["RIGHT"] * 12) +
            (["DOWN"] * 12) +
            (["LEFT"] * 12) +
            (["UP"] * 12)
        )
        for i in range(0, len(pan_keys), 12):
            end = i + 12
            bc.client.call_tool(
                "ccb_send_keys",
                {"keys": pan_keys[i:end], "wait_ms": 10000},
            )
        bc.client.call_tool(
            "ccb_send_keys",
            {
                "keys": ["z", "z", "RIGHT", "RIGHT", "Z", "Z", "ESCAPE"],
                "wait_ms": 10000,
            },
        )
    finally:
        bc.close()
    rows = analyze_frame_profile.read_frame_csv(csv_path)
    dbg_log = ud / "config/debug.log"
    log_data = (
        analyze_frame_profile.parse_slow_turn_log(dbg_log)
        if dbg_log.is_file()
        else None
    )
    split = common.summarize_in_world_split(worktree, rows, top_n=10)
    return {
        "scene": name,
        "csv": str(csv_path),
        "summary": analyze_frame_profile.summarize_frames(rows, top_n=10),
        "in_world_summary": split["in_world_summary"],
        "cold_first_frame": split["cold_first_frame"],
        "steady_state_summary": split["steady_state_summary"],
        "log": log_data,
    }


def run_scene_e_autosave_stress(
    worktree: Path,
    binary: Path,
    base_ud: Path,
    out_dir: Path,
    world_name: str,
) -> dict[str, Any]:
    common.setup_sys_path(worktree)
    import analyze_frame_profile  # type: ignore

    name = "scene_e_autosave_stress"
    csv_path = out_dir / f"{name}.csv"
    opts = {
        **common.DEFAULT_DESKTOP_OPTIONS,
        "AUTOSAVE": "true",
        "AUTOSAVE_TURNS": "10",
        "AUTOSAVE_MINUTES": "0",
    }
    ud = common.clone_fixture(base_ud, out_dir, f"ud_{name}", opts)
    bc = common.BenchClient(worktree, binary, profile_csv=csv_path)
    try:
        bc.launch_and_connect(
            ud, world=world_name, extra_args=["--world", world_name]
        )
        bc.enter_loaded_world()
        bc.client.call_tool(
            "ccb_debug_action", {"action": "clear_monsters", "radius": 60}
        )
        t0 = bc.client.call_tool("ccb_status", {})["turn"]
        for _ in range(10):
            bc.client.call_tool(
                "ccb_debug_action",
                {"action": "teleport_rel", "dx": 14, "dy": 0, "dz": 0},
            )
            bc.client.call_tool(
                "ccb_send_keys", {"keys": ["."] * 10, "wait_ms": 15000}
            )
            st = bc.client.call_tool("ccb_status", {})
            if st.get("ui_stack_depth", 1) > 1:
                bc.client.call_tool(
                    "ccb_send_keys",
                    {"keys": ["ESCAPE", "n", "ESCAPE"], "wait_ms": 5000},
                )
        t1 = bc.client.call_tool("ccb_status", {})["turn"]
    finally:
        bc.close()
    rows = analyze_frame_profile.read_frame_csv(csv_path)
    split = common.summarize_in_world_split(worktree, rows, top_n=10)
    dbg_log = ud / "config/debug.log"
    dbg_text = (
        dbg_log.read_text(encoding="utf-8", errors="replace")
        if dbg_log.is_file()
        else ""
    )
    autosave_errs = [
        ln
        for ln in dbg_text.splitlines()
        if "async" in ln.lower() and (
            "error" in ln.lower() or "fail" in ln.lower()
        )
    ]
    save_dir = ud / "save" / world_name
    saved_files = sorted(p.name for p in save_dir.rglob("*") if p.is_file())
    log_data = (
        analyze_frame_profile.parse_slow_turn_log(dbg_log)
        if dbg_log.is_file()
        else None
    )
    return {
        "scene": name,
        "csv": str(csv_path),
        "turns_elapsed": t1 - t0,
        "saved_files_count": len(saved_files),
        "has_player_sav_zzip": any(
            n.endswith(".sav.zzip") for n in saved_files
        ),
        "autosave_error_lines": autosave_errs,
        "summary": analyze_frame_profile.summarize_frames(rows, top_n=10),
        "in_world_summary": split["in_world_summary"],
        "cold_first_frame": split["cold_first_frame"],
        "steady_state_summary": split["steady_state_summary"],
        "log": log_data,
    }


def run_scene_f_dense_npc_wait(
    worktree: Path,
    binary: Path,
    base_ud: Path,
    out_dir: Path,
    world_name: str,
) -> dict[str, Any]:
    """Benchmark 45 NPCs around player waiting inside a walled enclosure."""
    common.setup_sys_path(worktree)
    import analyze_frame_profile  # type: ignore

    name = "scene_f_dense_npc_wait"
    csv_path = out_dir / f"{name}.csv"
    ud = common.clone_fixture(
        base_ud, out_dir, f"ud_{name}", common.DEFAULT_DESKTOP_OPTIONS
    )
    bc = common.BenchClient(worktree, binary, profile_csv=csv_path)
    turns_start = 0
    turns_end = 0
    spawned_count = 0
    try:
        bc.launch_and_connect(
            ud, world=world_name, extra_args=["--world", world_name]
        )
        bc.enter_loaded_world()
        bc.client.call_tool(
            "ccb_debug_action",
            {"action": "teleport_rel", "dx": 24, "dy": 0, "dz": 0},
        )
        bc.client.call_tool(
            "ccb_debug_action", {"action": "clear_monsters", "radius": 60}
        )
        bc.client.call_tool("ccb_debug_action", {"action": "heal_all"})
        pos = bc.client.call_tool(
            "ccb_snapshot", {"radius": 1}
        )["player"]["pos_abs"]
        spawn_lua = f"""
local ccb = require("ccb")
local s = ccb.services
local m = s.map
local flr = s.types.id("terrain", "t_floor")
local wall = s.types.id("terrain", "t_concrete_wall")
local cx, cy, cz = {pos['x']}, {pos['y']}, {pos['z']}
for dx = -12, 12 do
    for dy = -12, 12 do
        local p = s.coords.tripoint_abs_ms(cx + dx, cy + dy, cz)
        local tk = m.tile(p)
        if tk.ok and tk.value then
            local sn = m.snapshot(tk.value)
            if sn.ok and sn.value then
                local on_edge = (dx == -12 or dx == 12 or dy == -12 or dy == 12 or (dx == 2 and dy >= -3 and dy <= 3))
                local ter = on_edge and wall or flr
                m.edit(tk.value, sn.value.revision, {{ terrain = ter, furniture_clear = true }})
            end
        end
    end
end
local spawned = 0
local tpl = s.types.id("npc_template", "guard")
for dy = -5, 5 do
    for dx = -6, 6 do
        if spawned >= 45 then break end
        if not (dx == 0 and dy == 0) and not (dx == 2 and dy >= -3 and dy <= 3) then
            local p = s.coords.tripoint_abs_ms(cx + dx, cy + dy, cz)
            local r = s.spawns.npc(tpl, p, {{ min_radius = 0, max_radius = 0 }})
            if r.ok then spawned = spawned + 1 end
        end
    end
    if spawned >= 45 then break end
end
return tostring(spawned)
"""
        sp_res = bc.client.call_tool("ccb_eval_lua", {"code": spawn_lua})
        out_str = sp_res.get("output", "").strip().strip('"')
        spawned_count = int(out_str) if out_str.isdigit() else 0
        turns_start = bc.client.call_tool("ccb_status", {})["turn"]
        for _ in range(10):
            bc.client.call_tool(
                "ccb_send_keys", {"keys": ["."] * 20, "wait_ms": 20000}
            )
            st = bc.client.call_tool("ccb_status", {})
            if st.get("ui_stack_depth", 1) > 1:
                bc.client.call_tool(
                    "ccb_send_keys",
                    {"keys": ["ESCAPE", "n", "ESCAPE"], "wait_ms": 5000},
                )
        turns_end = bc.client.call_tool("ccb_status", {})["turn"]
    finally:
        bc.close()
    rows = analyze_frame_profile.read_frame_csv(csv_path)
    dbg_log = ud / "config/debug.log"
    log_data = (
        analyze_frame_profile.parse_slow_turn_log(dbg_log)
        if dbg_log.is_file()
        else None
    )
    split = common.summarize_in_world_split(worktree, rows, top_n=10)
    return {
        "scene": name,
        "csv": str(csv_path),
        "spawned_npcs": spawned_count,
        "turns_elapsed": turns_end - turns_start,
        "sim_thread_summary": _parse_sim_thread_summary(dbg_log),
        "summary": analyze_frame_profile.summarize_frames(rows, top_n=10),
        "in_world_summary": split["in_world_summary"],
        "cold_first_frame": split["cold_first_frame"],
        "steady_state_summary": split["steady_state_summary"],
        "log": log_data,
    }


def run_determinism(
    worktree: Path,
    binary: Path,
    dense_ud: Path,
    out_dir: Path,
    world_name: str,
    *,
    seed: int = common.DEFAULT_SEED,
) -> dict[str, Any]:
    common.setup_sys_path(worktree)
    import replay_ab  # type: ignore

    replay_file = out_dir / "det_workers.replay"
    if replay_file.exists():
        replay_file.unlink()
    rec_ud = common.clone_fixture(
        dense_ud, out_dir, "ud_det_rec", common.DEFAULT_DESKTOP_OPTIONS
    )
    bc = common.BenchClient(worktree, binary, profile_csv=None)
    try:
        bc.launch_and_connect(
            rec_ud,
            world=world_name,
            extra_args=[
                "--seed",
                str(seed),
                "--world",
                world_name,
                "--replay-record",
                str(replay_file),
            ],
        )
        bc.enter_loaded_world()
        keys = ["RIGHT", "RIGHT", ".", "DOWN", ".", "LEFT", "UP", "."] * 10
        for i in range(0, len(keys), 10):
            end = i + 10
            bc.client.call_tool(
                "ccb_send_keys",
                {"keys": keys[i:end], "wait_ms": 15000},
            )
    finally:
        bc.close(graceful_quit=False)

    configs = {
        "serial_0": {
            "VISION_PREPARATION_WORKERS": "0",
            "RENDER_PREPARATION_WORKERS": "0",
            "AI_REACHABILITY_WORKERS": "0",
            "MULTITHREADING_ENABLED": "false",
            "THREAD_POOL_WORKERS": "0",
        },
        "workers_4": {
            "VISION_PREPARATION_WORKERS": "4",
            "RENDER_PREPARATION_WORKERS": "4",
            "AI_REACHABILITY_WORKERS": "2",
            "MULTITHREADING_ENABLED": "false",
            "THREAD_POOL_WORKERS": "0",
        },
    }
    runs: dict[str, Any] = {}
    for cfg_name, opts in configs.items():
        ud = common.clone_fixture(
            dense_ud, out_dir, f"ud_det_{cfg_name}", opts
        )
        rep = out_dir / f"det_{cfg_name}.json"
        if rep.exists():
            rep.unlink()
        cmd = [
            str(binary),
            "--basepath",
            "",
            "--noverify",
            "--userdir",
            str(ud) + "/",
            "--world",
            world_name,
            "--replay-play",
            str(replay_file),
            "--replay-report",
            str(rep),
        ]
        t0 = time.perf_counter()
        proc = subprocess.run(
            cmd,
            cwd=worktree,
            env=common.make_env(profile_csv=out_dir / f"det_{cfg_name}.csv"),
            capture_output=True,
            text=True,
            timeout=120,
        )
        wall_s = time.perf_counter() - t0
        if proc.returncode != 0:
            raise RuntimeError(
                f"Replay {cfg_name} failed rc={proc.returncode}: {proc.stderr}"
            )
        rep_json = json.loads(rep.read_text(encoding="utf-8"))
        skip_det = ("turn_wall_ns", "completion_wall_ns")
        det_view = {k: v for k, v in rep_json.items() if k not in skip_det}
        saves = replay_ab.player_saves(replay_ab.tree_manifest(ud / "save"))
        canon_hashes = {
            rel: common.canonical_player_sav_hash(ud / "save" / rel)
            for rel in sorted(saves.keys())
        }
        runs[cfg_name] = {
            "wall_s": round(wall_s, 3),
            "turns": len(rep_json.get("turn_positions", [])),
            "deterministic_fields": det_view,
            "raw_sav_zzip_hashes": {
                k: v["sha256"] for k, v in saves.items()
            },
            "canonical_player_json_sha256": canon_hashes,
        }
    base = runs["serial_0"]
    w4 = runs["workers_4"]
    return {
        "serial_0": {
            k: v for k, v in base.items() if k != "deterministic_fields"
        },
        "workers_4": {
            k: v for k, v in w4.items() if k != "deterministic_fields"
        },
        "report_match_serial": (
            w4["deterministic_fields"] == base["deterministic_fields"]
        ),
        "canonical_player_json_match_serial": (
            w4["canonical_player_json_sha256"] ==
            base["canonical_player_json_sha256"]
        ),
        "raw_sav_zzip_sha256_match_serial": (
            w4["raw_sav_zzip_hashes"] == base["raw_sav_zzip_hashes"]
        ),
    }


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--worktree", type=Path, default=common.REPO_ROOT)
    parser.add_argument("--binary", type=Path, default=None)
    parser.add_argument("--out-dir", type=Path, required=True)
    parser.add_argument("--fixture", type=Path, default=None)
    parser.add_argument("--dense-fixture", type=Path, default=None)
    parser.add_argument("--world", type=str, default=None)
    parser.add_argument("--seed", type=int, default=common.DEFAULT_SEED)
    parser.add_argument("--out-json", type=Path, default=None)
    parser.add_argument(
        "--scenes",
        nargs="+",
        default=[
            "A_day",
            "A_night",
            "B_idle_clear",
            "B_idle_rain",
            "C_real_drive",
            "C2_boundary_teleport",
            "D_overmap",
            "E_autosave_stress",
            "determinism",
        ],
    )
    args = parser.parse_args(argv)

    worktree = args.worktree.resolve()
    binary = (
        args.binary.resolve()
        if args.binary
        else common.default_binary(worktree)
    )
    out_dir = args.out_dir.resolve()
    out_dir.mkdir(parents=True, exist_ok=True)

    if args.fixture:
        base_ud = args.fixture.resolve()
        meta_path = base_ud / "fixture_meta.json"
        if args.world:
            world_name = args.world
        elif meta_path.is_file():
            meta = json.loads(meta_path.read_text(encoding="utf-8"))
            world_name = str(meta["world_name"])
        else:
            world_name = common.DEFAULT_WORLD_NAME
    else:
        base_ud, world_name = make_fixture.create_base_fixture(
            worktree,
            binary,
            out_dir / f"fixture_seed{args.seed}",
            seed=args.seed,
        )

    dense_ud: Path | None = None
    if "determinism" in args.scenes:
        if args.dense_fixture:
            dense_ud = args.dense_fixture.resolve()
        else:
            dense_ud = make_fixture.create_dense_city_fixture(
                worktree,
                binary,
                base_ud,
                out_dir / "fixture_dense_city",
                world_name,
            )

    scenes: dict[str, Any] = {}
    det: dict[str, Any] | None = None
    wanted = set(args.scenes)

    if "A_day" in wanted:
        print("[bench] A_day...", flush=True)
        scenes["A_day"] = run_scene_a_urban(
            worktree, binary, base_ud, out_dir, world_name, night=False
        )
    if "A_night" in wanted:
        print("[bench] A_night...", flush=True)
        scenes["A_night"] = run_scene_a_urban(
            worktree, binary, base_ud, out_dir, world_name, night=True
        )
    if "B_idle_clear" in wanted:
        print("[bench] B_idle_clear...", flush=True)
        scenes["B_idle_clear"] = run_scene_b_idle(
            worktree, binary, base_ud, out_dir, world_name, rain=False
        )
    if "B_idle_rain" in wanted:
        print("[bench] B_idle_rain...", flush=True)
        scenes["B_idle_rain"] = run_scene_b_idle(
            worktree, binary, base_ud, out_dir, world_name, rain=True
        )
    if "C_real_drive" in wanted:
        print("[bench] C_real_drive...", flush=True)
        scenes["C_real_drive"] = run_scene_c_real_drive(
            worktree, binary, base_ud, out_dir, world_name
        )
    if "C2_boundary_teleport" in wanted:
        print("[bench] C2_boundary_teleport...", flush=True)
        scenes["C2_boundary_teleport"] = run_scene_c2_boundary_teleport(
            worktree, binary, base_ud, out_dir, world_name
        )
    if "D_overmap" in wanted:
        print("[bench] D_overmap...", flush=True)
        scenes["D_overmap"] = run_scene_d_overmap(
            worktree, binary, base_ud, out_dir, world_name
        )
    if "E_autosave_stress" in wanted:
        print("[bench] E_autosave_stress...", flush=True)
        scenes["E_autosave_stress"] = run_scene_e_autosave_stress(
            worktree, binary, base_ud, out_dir, world_name
        )
    if "F_dense_npc_wait" in wanted:
        print("[bench] F_dense_npc_wait...", flush=True)
        scenes["F_dense_npc_wait"] = run_scene_f_dense_npc_wait(
            worktree, binary, base_ud, out_dir, world_name
        )
    if "determinism" in wanted and dense_ud is not None:
        print("[bench] determinism...", flush=True)
        det = run_determinism(
            worktree, binary, dense_ud, out_dir, world_name, seed=args.seed
        )

    results = {
        "binary": str(binary),
        "world_name": world_name,
        "seed": args.seed,
        "desktop_defaults": common.DEFAULT_DESKTOP_OPTIONS,
        "determinism": det,
        "scenes": scenes,
    }
    out_json = (
        args.out_json.resolve()
        if args.out_json
        else (out_dir / "bench_results.json")
    )
    out_json.write_text(json.dumps(results, indent=2), encoding="utf-8")
    print(f"Wrote {out_json}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
