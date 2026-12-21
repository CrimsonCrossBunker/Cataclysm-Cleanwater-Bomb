#!/usr/bin/env python3
"""Generate reproducible fixed-seed benchmark fixtures."""

from __future__ import annotations

import argparse
import json
from pathlib import Path
import shutil
import sys

SCRIPT_DIR = Path(__file__).resolve().parent
if str(SCRIPT_DIR) not in sys.path:
    sys.path.insert(0, str(SCRIPT_DIR))

import common  # noqa: E402


def create_base_fixture(
    worktree: Path,
    binary: Path,
    fixture_dir: Path,
    *,
    seed: int = common.DEFAULT_SEED,
    force: bool = False,
) -> tuple[Path, str]:
    meta_path = fixture_dir / "fixture_meta.json"
    if not force and fixture_dir.is_dir() and meta_path.is_file():
        meta = json.loads(meta_path.read_text(encoding="utf-8"))
        return fixture_dir, str(meta["world_name"])

    if fixture_dir.exists():
        shutil.rmtree(fixture_dir)
    (fixture_dir / "config").mkdir(parents=True, exist_ok=True)

    bc = common.BenchClient(
        worktree, binary, profile_csv=None, client_name="ccb-make-fixture"
    )
    try:
        bc.launch_and_connect(fixture_dir, extra_args=["--seed", str(seed)])
        scr = bc.client.call_tool("ccb_screen_text", {})
        if "MOTD" not in "\n".join(scr.get("lines", [])):
            bc.client.call_tool(
                "ccb_send_keys", {"keys": ["ENTER"], "wait_ms": 10000}
            )
        bc.client.call_tool(
            "ccb_send_keys",
            {"keys": ["w", "ENTER", "f", "Y"], "wait_ms": 15000},
        )
        bc.client.call_tool(
            "ccb_send_keys", {"keys": ["n", "d"], "wait_ms": 90000}
        )
        st = bc.client.call_tool("ccb_status", {})
        if not st.get("in_world"):
            raise RuntimeError(f"Failed entering seed {seed} world: {st}")
        world_name = str(st["world_name"])
        bc.client.call_tool(
            "ccb_zeus_command",
            {"action": "set_environment", "weather_id": "clear"},
        )
        bc.client.call_tool("ccb_debug_action", {"action": "quicksave"})
    finally:
        bc.close()

    meta_path.write_text(
        json.dumps({"world_name": world_name, "seed": seed}, indent=2),
        encoding="utf-8",
    )
    return fixture_dir, world_name


def create_dense_city_fixture(
    worktree: Path,
    binary: Path,
    base_fixture: Path,
    dense_dir: Path,
    world_name: str,
    *,
    monster_count: int = 64,
    force: bool = False,
) -> Path:
    if not force and dense_dir.is_dir():
        if (dense_dir / "save" / world_name).is_dir():
            return dense_dir
    if dense_dir.exists():
        shutil.rmtree(dense_dir)
    shutil.copytree(base_fixture, dense_dir)
    dbg = dense_dir / "config/debug.log"
    if dbg.exists():
        dbg.unlink()

    bc = common.BenchClient(
        worktree,
        binary,
        profile_csv=None,
        client_name="ccb-make-dense-fixture",
    )
    try:
        bc.launch_and_connect(
            dense_dir, world=world_name, extra_args=["--world", world_name]
        )
        bc.enter_loaded_world()
        anchor = common.find_city_or_road_anchor(bc.client)
        if anchor is not None:
            bc.client.call_tool(
                "ccb_zeus_command",
                {
                    "action": "teleport_entity",
                    "target_kind": "actor",
                    "id": 1,
                    "dest_x": anchor["x"],
                    "dest_y": anchor["y"],
                    "dest_z": anchor["z"],
                },
            )
        pos = bc.client.call_tool(
            "ccb_snapshot", {"radius": 1}
        )["player"]["pos_abs"]
        spawn_lua = f"""
local ccb = require("ccb")
local s = ccb.services
local spawned = 0
for i = 0, {monster_count - 1} do
    local dx = ((i % 8) - 4) * 3
    local dy = (math.floor(i / 8) - 4) * 3
    if dx == 0 and dy == 0 then dx = 6 end
    local x = {pos['x']} + dx
    local y = {pos['y']} + dy
    local p = s.coords.tripoint_abs_ms(x, y, {pos['z']})
    local r = s.creatures.spawn_monster(s.types.id("mtype", "mon_zombie"), p)
    if r.ok then spawned = spawned + 1 end
end
return tostring(spawned)
"""
        bc.client.call_tool("ccb_eval_lua", {"code": spawn_lua})
        bc.client.call_tool("ccb_debug_action", {"action": "heal_all"})
        bc.client.call_tool("ccb_debug_action", {"action": "quicksave"})
    finally:
        bc.close()
    return dense_dir


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--worktree", type=Path, default=common.REPO_ROOT)
    parser.add_argument("--binary", type=Path, default=None)
    parser.add_argument("--out-dir", type=Path, required=True)
    parser.add_argument("--seed", type=int, default=common.DEFAULT_SEED)
    parser.add_argument("--with-dense", action="store_true")
    parser.add_argument("--force", action="store_true")
    args = parser.parse_args(argv)

    worktree = args.worktree.resolve()
    binary = (
        args.binary.resolve()
        if args.binary
        else common.default_binary(worktree)
    )
    out_dir = args.out_dir.resolve()
    out_dir.mkdir(parents=True, exist_ok=True)

    base_dir, world_name = create_base_fixture(
        worktree,
        binary,
        out_dir / f"fixture_seed{args.seed}",
        seed=args.seed,
        force=args.force,
    )
    print(f"Base fixture ready: {base_dir} (world={world_name})")
    if args.with_dense:
        dense_dir = create_dense_city_fixture(
            worktree,
            binary,
            base_dir,
            out_dir / "fixture_dense_city",
            world_name,
            force=args.force,
        )
        print(f"Dense fixture ready: {dense_dir}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
