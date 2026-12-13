local ccb = require("ccb")
local hooks = require("ccb_hooks")
local services = ccb.services

local function safe_id(kind, name)
    local ok, gid = pcall(services.types.id, kind, name)
    if not ok or not gid or not gid:is_valid() then
        return nil
    end
    return gid
end

local function format_context_msg(template_key, placeholder, value)
    local text = services.translate(template_key)
    local replacement = value ~= nil and tostring(value) or ""
    local out = {}
    local pos = 1
    while true do
        local start_idx, end_idx = text:find(placeholder, pos, true)
        if not start_idx then
            out[#out + 1] = text:sub(pos)
            break
        end
        out[#out + 1] = text:sub(pos, start_idx - 1)
        out[#out + 1] = replacement
        pos = end_idx + 1
    end
    return table.concat(out)
end

local function creature_pos(actor)
    if not actor then
        return nil
    end
    local snap = services.creatures.snapshot(actor)
    if snap.ok and snap.value and snap.value.position then
        return snap.value.position
    end
    return nil
end

local function scan_nearby_terrain(actor, max_radius, terrain_id, stop_on_first, on_match)
    local origin = creature_pos(actor)
    if not origin then
        return
    end
    local page = services.world.points_nearby(origin, { max_radius = max_radius })
    for _, entry in ipairs((page and page.items) or {}) do
        local pos = entry.position
        if pos and services.gameplay.environment.terrain_id(pos) == terrain_id then
            on_match(pos)
            if stop_on_first then
                break
            end
        end
    end
end

local function run_mapgen_update_at(pos, update_id)
    if not pos then
        return
    end
    local omt = pos:project_to("omt")
    local tile = services.overmap.tile_token(omt)
    if not (tile.ok and tile.value) then
        return
    end
    local update_gid = safe_id("update_mapgen", update_id)
    if not update_gid then
        return
    end
    local token_res = services.mapgen.update_token(update_gid)
    if token_res.ok and token_res.value then
        services.mapgen.run_update(tile.value, token_res.value)
    end
end

local function interact_airlock_control()
    local selected = services.targeting.choose_map_square(
        services.translate("Select point"), nil, false)
    if selected and services.gameplay.environment.terrain_id(selected) == "t_airlock_control" then
        run_mapgen_update_at(selected, "open_airlock")
    else
        services.messages.add(services.translate("ERROR"), "neutral")
    end
    return true
end

local function check_elevator_presence(actor)
    services.variables.set_global("elevator_present", 0)
    scan_nearby_terrain(actor, 10, "t_central_elevator", true, function(pos)
        hooks.call("hunvre:elevator.state_check", {
            actor = actor,
            elevator_controls_start = pos,
        })
    end)
end

hooks.define {
    id = "hunvre:elevator.interact_airlock",
    kind = "action",
    params = {
        actor = "creature?",
    },
    run = function()
        return interact_airlock_control()
    end,
}

hooks.define {
    id = "hunvre:elevator.decontamination",
    kind = "action",
    params = {
        actor = "creature?",
    },
    run = function()
        return interact_airlock_control()
    end,
}

hooks.define {
    id = "hunvre:elevator.state_check",
    kind = "action",
    params = {
        actor = "creature?",
        elevator_controls_start = "tripoint?",
    },
    run = function(p)
        services.variables.set_global("elevator_present", 1)
        services.messages.add(
            format_context_msg(
                "Works <context_val:elevator_controls_start>",
                "<context_val:elevator_controls_start>",
                p.elevator_controls_start
            ),
            "neutral"
        )
        return true
    end,
}

hooks.define {
    id = "hunvre:elevator.call_down_start",
    kind = "action",
    params = {
        actor = "creature?",
        elevator_platform_check = "tripoint?",
    },
    run = function(p)
        if p.elevator_platform_check then
            local transform_gid = safe_id("terrain_furniture_transform", "closed_elevator_to_open")
            if transform_gid then
                services.world.transform_radius(p.elevator_platform_check, 0, transform_gid)
            end
        end
        services.messages.add(
            format_context_msg(
                "Works <context_val:elevator_platform_check>",
                "<context_val:elevator_platform_check>",
                p.elevator_platform_check
            ),
            "neutral"
        )
        services.messages.add(services.translate("The elevator fails to arrive"), "bad")
        return true
    end,
}

hooks.define {
    id = "hunvre:elevator.controls",
    kind = "action",
    params = {
        actor = "creature?",
    },
    run = function(p)
        check_elevator_presence(p.actor)
        if p.actor then
            services.characters.open_topic(p.actor, "elevator_controls_start")
        end
        return true
    end,
}

hooks.define {
    id = "hunvre:elevator.controls_call",
    kind = "action",
    params = {
        actor = "creature?",
        target = "creature?",
    },
    run = function(p)
        scan_nearby_terrain(p.actor, 15, "t_central_elevator_closed", false, function(pos)
            hooks.call("hunvre:elevator.call_down_start", {
                actor = p.actor,
                elevator_platform_check = pos,
            })
        end)
        return true
    end,
}

ccb.runtime.handler("w16b_comp_elevator_controls", function(payload)
    check_elevator_presence(payload and payload.character or nil)
    return true
end)
