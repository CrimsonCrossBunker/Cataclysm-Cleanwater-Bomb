local ccb = require("ccb")
local hooks = require("ccb_hooks")
local content = ccb.content
local services = ccb.services
local variables = services.variables
local recorder = require("nre_recorder")

local function checked(result)
    if not result.ok then error(result.error.message) end
    return result.value
end

local function number(actor, key)
    return checked(variables.get_number(actor, key)).value or 0
end

local function set_number(actor, key, value)
    checked(variables.set(actor, key, value, { include_before = false }))
end

local function rotate_omt_offset(x, y, rotation)
    local r = (rotation or 0) % 4
    if r == 1 then
        return 23 - y, x
    elseif r == 2 then
        return 23 - x, 23 - y
    elseif r == 3 then
        return y, 23 - x
    end
    return x, y
end

local function locate_lixa_omt(origin_omt, terrain_type, z)
    local match_type = services.enums.value("OtMatchType", "type")
    local target = services.overmap.find_target(
        origin_omt,
        { terrain = terrain_type, match = match_type },
        { z = z, min_distance = 0, fallback_to_origin = false }
    )
    if not target then
        return nil, 0
    end
    local token = checked(services.overmap.tile_token(target))
    local snap = checked(services.overmap.snapshot(token))
    return target, snap.rotation or 0
end

local function set_lixa_global(key, pos)
    checked(variables.set_global(key, pos, { include_before = false }))
end

local function compute_lixa_tp_points(origin_omt)
    local coords = services.coords
    local a_omt, a_rot = locate_lixa_omt(origin_omt, "LIXA_device_unfolded_A", -8)
    if a_omt then
        local base = a_omt:project_to("ms")
        set_lixa_global("LIXA_unfold_A", coords.tripoint_abs_ms(base.x, base.y, -8))
        for k = 1, 16 do
            local ox, oy = rotate_omt_offset(5 + k, 1, a_rot)
            set_lixa_global("LIXA_forward_tp_" .. k, coords.tripoint_abs_ms(base.x + ox, base.y + oy, -8))
        end
    end

    local b_omt, b_rot = locate_lixa_omt(origin_omt, "LIXA_device_unfolded_B", -8)
    if b_omt then
        local base = b_omt:project_to("ms")
        set_lixa_global("LIXA_unfold_B", coords.tripoint_abs_ms(base.x, base.y, -8))
        for k = 1, 16 do
            local ox, oy = rotate_omt_offset(5 + k, 22, b_rot)
            set_lixa_global("LIXA_back_tp_" .. k, coords.tripoint_abs_ms(base.x + ox, base.y + oy, -8))
        end
    end

    local c3_omt, c3_rot = locate_lixa_omt(origin_omt, "LIXA_device_3", -4)
    if c3_omt then
        local base = c3_omt:project_to("ms")
        set_lixa_global("LIXA_chamber_3", coords.tripoint_abs_ms(base.x, base.y, -4))
        local ox, oy = rotate_omt_offset(9, 13, c3_rot)
        set_lixa_global("LIXA_return_tp", coords.tripoint_abs_ms(base.x + ox, base.y + oy, -4))
    end
end

local function is_valid_lixa_point(pos)
    return pos ~= nil and not (pos.x == 0 and pos.y == 0 and pos.z == 0)
end

local function point(key, actor)
    local res = checked(variables.get_global_tripoint(key))
    if is_valid_lixa_point(res.value) then
        return res.value
    end
    if actor ~= nil then
        local snap = checked(services.creatures.snapshot(actor))
        compute_lixa_tp_points(snap.position:project_to("omt"))
        res = checked(variables.get_global_tripoint(key))
    end
    return is_valid_lixa_point(res.value) and res.value or nil
end

local function update_map(key, update_id)
    local pos = point(key)
    if pos == nil then
        return
    end
    local target = checked(services.overmap.tile_token(pos:project_to("omt")))
    local update = checked(services.mapgen.update_token(services.types.id("update_mapgen", update_id)))
    checked(services.mapgen.run_update(target, update))
end

local function teleport(actor, key)
    local dest = point(key, actor)
    if dest == nil then
        return { accepted = false, handle = actor }
    end
    return checked(services.relocation.teleport_creature(actor, dest, { force = true }))
end

hooks.define {
    id = "dda:lixa_hallway.unfold_hallway",
    kind = "action",
    params = { actor = "character", stage = "integer" },
    run = function(p)
        local stage = p.stage
        set_number(p.actor, "LIXA_unfold_level", math.min(stage + 1, 6))
        if stage > 0 then
            update_map("LIXA_unfold_A", "spawn_LIXA_" .. stage .. "a")
            update_map("LIXA_unfold_B", "spawn_LIXA_" .. stage .. "b")
        end
    end,
}

local function is_character(actor)
    return actor.subtype == "avatar" or actor.subtype == "npc" or actor.subtype == "character"
end

hooks.define {
    id = "dda:lixa_hallway.unfold",
    kind = "action",
    params = { actor = "creature" },
    run = function(p)
        local actor = p.actor
        local level = number(actor, "LIXA_unfold_level")
        if level >= 0 then
            local stage = math.floor(math.min(level, 6))
            if stage > 0 then
                update_map("LIXA_unfold_A", "cleanup_LIXA")
                update_map("LIXA_unfold_B", "cleanup_LIXA")
            end
            -- Only Characters have a local queue for the delayed map updates.
            if is_character(actor) then
                hooks.schedule(2, "dda:lixa_hallway.unfold_hallway", { actor = actor, stage = stage })
            end
        end
    end,
}

hooks.define {
    id = "dda:lixa_hallway.hallway_teleport",
    kind = "action",
    params = { actor = "creature", direction = "integer", index = "integer" },
    run = function(p)
        local actor = p.actor
        local direction = p.direction
        local index = p.index
        local key = direction == 1 and "back" or "forward"
        set_number(actor, "LIXA_tp_" .. key, index)
        local moved = teleport(actor, "LIXA_" .. key .. "_tp_" .. index)
        actor = moved.handle
        if moved.accepted and is_character(actor) then
            local message = ccb.services.translate("You walk for a long while.")
            checked(services.characters.add_msg_if_player(actor, "%s", message))
        end

        if number(actor, "LIXA_hallway_direction") == direction then
            hooks.call("dda:lixa_hallway.unfold", { actor = actor })
        end
        set_number(actor, "LIXA_hallway_direction", direction)
    end,
}

local function register_hallway_trap(direction, name, description, index)
    local key = direction == 1 and "back" or "forward"
    local suffix = key .. "_" .. index
    local handler = "lixa_" .. suffix
    local spell = "spell_LIXA_" .. suffix

    ccb.runtime.handler(handler, function(impact)
        hooks.call("dda:lixa_hallway.hallway_teleport", {
            actor = impact.target_creature,
            direction = direction,
            index = index,
        })
    end)

    content.add(content.Spell {
        id = spell,
        name = name,
        description = description,
        valid_targets = { "self", "hostile", "ally" },
        max_level = 1,
        flags = { "SILENT", "NO_EXPLOSION_SFX" },
        base_casting_time = 1,
        shape = "blast",
        min_range = 0,
        min_aoe = 1,
        max_aoe = 1,
    }:lua_impact(handler))

    content.add(content.Trap {
        id = "tr_LIXA_" .. suffix,
        name = "",
        color = "green",
        symbol = "#",
        visibility = 99,
        always_invisible = true,
        avoidance = 99,
        difficulty = 99,
        trap_radius = 0,
        action = "spell",
        spell = spell,
    }:flag("UNDODGEABLE"):flag("UNCONSUMED"))
end

for index = 1, 16 do
    register_hallway_trap(1, "LIXA Back Teleport", "Teleports the victim backwards.", index)
    register_hallway_trap(2, "LIXA Forward Teleport", "Teleports the victim forwards.", index)
end

local unfolded = services.types.id("effect", "LIXA_unfolded_eff")
local anti_shape = services.types.id("mutation", "anti_shape")
local finale = services.types.id("achievement", "achievement_LIXA_finale")
local escape_key = "LIXA_escape_key"
local coordinates = services.coords

hooks.define {
    id = "dda:lixa_hallway.final_death",
    kind = "action",
    params = { intensity = "number?" },
    run = function(p)
        if not p.intensity or p.intensity < -1 then return end

        local category = "You don't die.  Death is something that happens in the plane of time, and now that you are part of this place, you will never see that plane again.  You will very quickly come to wish you had died instead."
        local message = services.snippets.native_random(category)
        if message then
            services.messages.add(checked(services.text.expand_for(message, nil, nil, nil, nil, true)), "bad")
        end
    end,
}

ccb.runtime.handler("lixa_final_death", function(payload)
    hooks.call("dda:lixa_hallway.final_death", {
        intensity = payload.whole_body_effects and payload.whole_body_effects.LIXA_unfolded_eff or nil,
    })
end)
ccb.runtime.on("avatar_death", "lixa_final_death")

local corridor_locations = {
    { "LIXA_unfold_A", "LIXA_device_unfolded_A", -8 },
    { "LIXA_unfold_B", "LIXA_device_unfolded_B", -8 },
    { "LIXA_chamber_1", "LIXA_device_1", -4 },
    { "LIXA_chamber_2", "LIXA_device_2", -4 },
    { "LIXA_chamber_3", "LIXA_device_3", -4 },
    { "LIXA_workfloor_NW", "LIXA_workfloor_1a", -3 },
    { "LIXA_workfloor_NE", "LIXA_workfloor_2a", -3 },
    { "LIXA_workfloor_SW", "LIXA_workfloor_1b", -3 },
    { "LIXA_workfloor_SE", "LIXA_workfloor_2b", -3 },
    { "LIXA_surface_NW", "LIXA_surface_1a", 0 },
    { "LIXA_surface_NE", "LIXA_surface_1b", 0 },
    { "LIXA_surface_SW", "LIXA_surface_2a", 0 },
    { "LIXA_surface_SE", "LIXA_surface_2b", 0 },
}

local function remember_corridor_locations(actor, trap_pos)
    local origin = trap_pos and trap_pos:project_to("omt")
        or checked(services.creatures.snapshot(actor)).position:project_to("omt")
    compute_lixa_tp_points(origin)
    for _, location in ipairs(corridor_locations) do
        local target = locate_lixa_omt(origin, location[2], location[3])
        if target then
            local base = target:project_to("ms")
            local position = coordinates.tripoint_abs_ms(base.x, base.y, location[3])
            set_lixa_global(location[1], position)
        end
    end
end

local function show_notice(message)
    ccb.presentation.notice(message)
    services.activities.offer_interruption("")
    services.messages.add(message, "neutral")
end

hooks.define {
    id = "dda:lixa_hallway.enter_corridor",
    kind = "action",
    params = { actor = "creature", position = "tripoint", index = "integer" },
    run = function(p)
        local actor = p.actor
        local index = p.index
        remember_corridor_locations(actor, p.position)
        local moved = teleport(actor, "LIXA_forward_tp_" .. index)
        if not moved.accepted then
            return true
        end
        actor = moved.handle
        set_number(actor, "LIXA_entry", index)
        local place = checked(variables.get_global_string("place_name"))
        local name = place.exists and place.value or ccb.services.translate("Infinite Corridor")
        checked(services.world.override_place_name(name, services.time.duration(1, "day"), escape_key))
        local applied = services.effects.add(actor, unfolded, services.time.duration(1, "turn"), {
            permanent = true, intensity = 1,
        })
        if not applied.ok and applied.error.code ~= "rejected" then error(applied.error.message) end
        if actor.subtype == "avatar" then
            show_notice(ccb.services.translate("You step into a space that unfolds around you, becoming endless and completely flat.  Every side of every surface is on display.  You look down at your hands; you can see the front, the back, the insides and outsides of every vein and bone, all in the same place on one surface.  You can't imagine what has happened to your eyes to let you understand what you are seeing.  Or your brain."))
        end
        set_number(actor, "LIXA_unfold_level", 0)
        set_number(actor, "LIXA_hallway_direction", 2)
        if is_character(actor) then recorder.capture(actor) end

        -- The native trap action consumes its original tile after running the trigger.
        services.world.remove_trap(p.position)
        return false
    end,
}

for index = 1, 16 do
    local handler = "lixa_enter_corridor_" .. index
    ccb.runtime.handler(handler, function(payload)
        if not payload.creature then return true end
        local origin = payload.position
        return hooks.call("dda:lixa_hallway.enter_corridor", {
            actor = payload.creature,
            position = coordinates.tripoint_abs_ms(origin.x, origin.y, origin.z),
            index = index,
        })
    end)
    content.add(content.Trap {
        id = "tr_LIXA_unfold_entry_" .. index,
        name = "",
        color = "green",
        symbol = "#",
        visibility = 99,
        always_invisible = true,
        avoidance = 99,
        difficulty = 99,
        trap_radius = 0,
        action = "none",
    }:flag("UNDODGEABLE"):on_trigger(handler))
end

hooks.define {
    id = "dda:lixa_hallway.leave_goodbye_cards",
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        local actor = p.actor
        if number(actor, "LIXA_entry") ~= 0 then
            update_map("LIXA_chamber_3", "LIXA_goodbye_cards")
            set_number(actor, "LIXA_unfold_level", 0)
            set_number(actor, "LIXA_tp_forward", 0)
            set_number(actor, "LIXA_tp_back", 0)
            set_number(actor, "LIXA_entry", 0)
        end
    end,
}

local shutdown_locations = {
    "LIXA_chamber_1", "LIXA_chamber_2", "LIXA_chamber_3",
    "LIXA_workfloor_NW", "LIXA_workfloor_NE", "LIXA_workfloor_SW", "LIXA_workfloor_SE",
    "LIXA_surface_NW", "LIXA_surface_NE", "LIXA_surface_SW", "LIXA_surface_SE",
}

hooks.define {
    id = "dda:lixa_hallway.unfold_return",
    kind = "action",
    params = { actor = "creature" },
    run = function(p)
        local actor = p.actor
        if is_character(actor) then
            hooks.schedule(1, "dda:lixa_hallway.leave_goodbye_cards", { actor = actor })
        end
        checked(services.world.reschedule_events(escape_key, services.time.duration(0, "turn")))
        checked(services.effects.remove(actor, unfolded))
        if is_character(actor) then checked(services.mutations.replace(actor, anti_shape)) end
        for _, location in ipairs(shutdown_locations) do
            update_map(location, "turn_off_LIXA")
        end
        if actor.subtype == "avatar" then
            show_notice(ccb.services.translate("There is a soft sound, like a champagne cork popping in an empty concert hall.  The world is almost as it was again, aside from a brief strange feeling.  The LIXA device still hums quietly as it finishes powering down."))
        end
        teleport(actor, "LIXA_return_tp")
        checked(services.achievements.complete(finale))
    end,
}

ccb.runtime.handler("lixa_unfold_return", function(impact)
    hooks.call("dda:lixa_hallway.unfold_return", { actor = impact.target_creature })
end)

content.add(content.Spell {
    id = "mon_LIXA_vector_death",
    name = "Unfold Collapse",
    description = "Ends the fight.",
    valid_targets = { "hostile" },
    max_level = 1,
    flags = { "SILENT", "NO_HANDS", "NO_LEGS" },
    base_casting_time = 1,
    min_range = 60,
    max_range = 60,
    min_aoe = 60,
    max_aoe = 60,
    shape = "blast",
}:lua_impact("lixa_unfold_return"))
