from __future__ import annotations

from typing import Any

TOOLS_SPEC: list[dict[str, Any]] = [
    {
        "name": "ccb_launch",
        "description": "Launch a local CCB binary with --dev-bridge enabled "
        "and connect to it.",
        "inputSchema": {
            "type": "object",
            "properties": {
                "binary_path": {
                    "type": "string",
                    "description": "Path to cataclysm-tiles executable "
                    "(defaults to out/build/dev-fast/cataclysm-tiles or "
                    "./cataclysm-tiles).",
                },
                "userdir": {
                    "type": "string",
                    "description": "Isolated --userdir path (auto-created "
                    "temp dir if omitted).",
                },
                "world": {
                    "type": "string",
                    "description": "Optional world name to load immediately "
                    "via --world.",
                },
                "noverify": {
                    "type": "boolean",
                    "description": "Pass --noverify if true (default false).",
                    "default": False,
                },
                "extra_args": {
                    "type": "array",
                    "items": {"type": "string"},
                    "description": "Additional CLI args.",
                },
                "cols": {
                    "type": "integer",
                    "default": 120,
                    "description": "PTY terminal columns on POSIX.",
                },
                "rows": {
                    "type": "integer",
                    "default": 40,
                    "description": "PTY terminal rows on POSIX.",
                },
                "timeout_sec": {
                    "type": "number",
                    "default": 30.0,
                    "description": "Startup wait timeout in seconds.",
                },
            },
            "additionalProperties": False,
        },
    },
    {
        "name": "ccb_connect",
        "description": "Connect to an already-running CCB instance started "
        "with --dev-bridge.",
        "inputSchema": {
            "type": "object",
            "properties": {
                "info_path": {
                    "type": "string",
                    "description": "Path written by --dev-bridge-info.",
                },
                "host": {
                    "type": "string",
                    "description": "Loopback host if connecting without "
                    "info_path.",
                },
                "port": {
                    "type": "integer",
                    "description": "TCP port if connecting without info_path.",
                },
                "token": {
                    "type": "string",
                    "description": "Auth token if connecting without "
                    "info_path.",
                },
            },
            "additionalProperties": False,
        },
    },
    {
        "name": "ccb_stop",
        "description": "Stop the CCB process launched by ccb_launch and "
        "disconnect.",
        "inputSchema": {
            "type": "object",
            "properties": {},
            "additionalProperties": False,
        },
    },
    {
        "name": "ccb_status",
        "description": "Get live game mode, in_world flag, UI stack depth, "
        "loaded mods, turn, unread error count, and summary player stats.",
        "inputSchema": {
            "type": "object",
            "properties": {},
            "additionalProperties": False,
        },
    },
    {
        "name": "ccb_snapshot",
        "description": "Get bounded structured in-world JSON state (player "
        "stats/needs/traits/effects/inventory, nearby monsters/NPCs, "
        "messages, mods).",
        "inputSchema": {
            "type": "object",
            "properties": {
                "radius": {
                    "type": "integer",
                    "default": 8,
                    "minimum": 1,
                    "maximum": 30,
                },
                "message_limit": {
                    "type": "integer",
                    "default": 25,
                    "minimum": 0,
                    "maximum": 100,
                },
                "fields": {
                    "type": "array",
                    "items": {
                        "type": "string",
                        "enum": [
                            "player",
                            "monsters",
                            "npcs",
                            "messages",
                            "mods",
                        ],
                    },
                    "description": "Subset of snapshot sections to return.",
                },
            },
            "additionalProperties": False,
        },
    },
    {
        "name": "ccb_eval_lua",
        "description": "Execute a Lua snippet on the main thread inside an "
        "active Platform v1 Mod state (default mod_id='ccb') and return "
        "result/errors.",
        "inputSchema": {
            "type": "object",
            "properties": {
                "code": {
                    "type": "string",
                    "description": "Lua source snippet to execute.",
                },
                "mod_id": {
                    "type": "string",
                    "default": "ccb",
                    "description": "Target active Mod ID.",
                },
            },
            "required": ["code"],
            "additionalProperties": False,
        },
    },
    {
        "name": "ccb_reload_lua",
        "description": "Hot-reload active Lua Mod runtime scripts without "
        "restarting the game (reports requires_full_data_reload if "
        "static definitions changed).",
        "inputSchema": {
            "type": "object",
            "properties": {},
            "additionalProperties": False,
        },
    },
    {
        "name": "ccb_send_keys",
        "description": "Inject UI keys/text (e.g. ['f', 'ENTER', 'UP', "
        "'text:MyWorld']) and wait until the game settles at the next "
        "input prompt or timeout.",
        "inputSchema": {
            "type": "object",
            "properties": {
                "keys": {
                    "type": "array",
                    "items": {"type": "string"},
                    "description": "Ordered key tokens or 'text:<string>'.",
                },
                "wait_ms": {
                    "type": "integer",
                    "default": 5000,
                    "minimum": 0,
                    "maximum": 180000,
                },
            },
            "required": ["keys"],
            "additionalProperties": False,
        },
    },
    {
        "name": "ccb_drain_errors",
        "description": "Return and clear all debugmsg/Lua error diagnostics "
        "captured since the last drain.",
        "inputSchema": {
            "type": "object",
            "properties": {},
            "additionalProperties": False,
        },
    },
    {
        "name": "ccb_screen_text",
        "description": "Capture current visible virtual text-grid rows from "
        "the running game.",
        "inputSchema": {
            "type": "object",
            "properties": {},
            "additionalProperties": False,
        },
    },
    {
        "name": "ccb_screenshot",
        "description": (
            "Capture current rendered display buffer to a PNG file at path."
        ),
        "inputSchema": {
            "type": "object",
            "properties": {
                "path": {
                    "type": "string",
                    "description": "Destination PNG file path.",
                },
            },
            "required": ["path"],
            "additionalProperties": False,
        },
    },
    {
        "name": "ccb_debug_action",
        "description": "Run a safe in-world test setup helper: give_item, "
        "spawn_monster, spawn_npc, clear_monsters, teleport_rel, "
        "set_trait, heal_all, quicksave, quit_game.",
        "inputSchema": {
            "type": "object",
            "properties": {
                "action": {
                    "type": "string",
                    "enum": [
                        "give_item",
                        "spawn_monster",
                        "spawn_npc",
                        "clear_monsters",
                        "teleport_rel",
                        "set_trait",
                        "heal_all",
                        "quicksave",
                        "quit_game",
                    ],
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
        "description": "Inspect or control the session controller: status, "
        "list_actors, release_zeus, move_observer, possess_actor, "
        "restore_primary.",
        "inputSchema": {
            "type": "object",
            "properties": {
                "action": {
                    "type": "string",
                    "enum": [
                        "status",
                        "list_actors",
                        "release_zeus",
                        "move_observer",
                        "possess_actor",
                        "restore_primary",
                    ],
                },
                "actor_id": {"type": "integer"},
                "dx": {"type": "integer"},
                "dy": {"type": "integer"},
                "dz": {"type": "integer"},
                "x": {"type": "integer"},
                "y": {"type": "integer"},
                "z": {"type": "integer"},
                "radius": {"type": "integer", "minimum": 1, "maximum": 120},
                "view_radius": {
                    "type": "integer",
                    "minimum": 1,
                    "maximum": 120,
                },
            },
            "required": ["action"],
            "additionalProperties": False,
        },
    },
    {
        "name": "ccb_play_command",
        "description": "Dispatch a live gameplay command (move_rel, "
        "interact_tile, pickup_items, drop_item, wear_item, wield_item, "
        "use_item, melee_attack, fire_weapon, throw_item, craft_recipe, "
        "dialogue_reply) through the session command router.",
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
        "description": "Advance the headless game simulation by 1..100 turns "
        "without blocking on interactive UI input.",
        "inputSchema": {
            "type": "object",
            "properties": {
                "turns": {
                    "type": "integer",
                    "default": 1,
                    "minimum": 1,
                    "maximum": 100,
                },
                "process_activities": {"type": "boolean", "default": True},
            },
            "additionalProperties": False,
        },
    },
    {
        "name": "ccb_prompt_control",
        "description": "Inspect or control the headless UI prompt hook audit "
        "log, fallback policy, and scripted prompt response queue.",
        "inputSchema": {
            "type": "object",
            "properties": {
                "action": {
                    "type": "string",
                    "enum": [
                        "get_audit",
                        "clear_audit",
                        "set_policy",
                        "enqueue_response",
                    ],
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
        "description": "Inspect a tile, entity, or actor property snapshot "
        "via the live Zeus inspector.",
        "inputSchema": {
            "type": "object",
            "properties": {
                "kind": {
                    "type": "string",
                    "enum": ["tile", "entity", "actor"],
                },
                "entity_kind": {
                    "type": "string",
                    "enum": [
                        "monster",
                        "character",
                        "npc",
                        "item",
                        "item_stack",
                        "vehicle",
                        "terrain",
                        "furniture",
                        "field",
                        "trap",
                    ],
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
        "description": "Execute a Zeus GM sandbox command (spawn_entity, "
        "delete_entity, teleport_entity, set_terrain_brush, "
        "stamp_blueprint, export_blueprint, set_ai_order, edit_property, "
        "set_environment, undo_edit, redo_edit).",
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
                    "enum": [
                        "zeus_gm",
                        "dev_mcp",
                        "player",
                        "script_director",
                    ],
                    "default": "zeus_gm",
                },
                "kind": {"type": "string"},
                "target_kind": {
                    "type": "string",
                    "enum": ["tile", "entity", "actor"],
                },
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
                    "enum": [
                        "idle",
                        "move_to",
                        "patrol",
                        "guard_area",
                        "attack_target",
                    ],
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
        "description": "Capture a bounded live world view snapshot (tiles and "
        "dynamic entities) around the active controller view center.",
        "inputSchema": {
            "type": "object",
            "properties": {
                "radius": {
                    "type": "integer",
                    "default": 6,
                    "minimum": 1,
                    "maximum": 20,
                },
            },
            "additionalProperties": False,
        },
    },
]
