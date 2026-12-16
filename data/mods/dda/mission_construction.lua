local ccb = require("ccb")
local hooks = require("ccb_hooks")
local services = ccb.services
local variables = services.variables

local function checked(result)
    if not result.ok then error(result.error.message) end
    return result.value
end

local function set_progress(key, value)
    checked(variables.set_global(key, value, { include_before = false }))
end

local function advance(key)
    local current = checked(variables.get_global_number(key, { strict = true })).value or 0
    set_progress(key, current + 1)
end

local function update_at(character, target, updates)
    for _, name in ipairs(updates) do
        local update = services.mapgen.update_token(services.types.id("update_mapgen", name))
        if update.ok then
            local tile = checked(services.overmap.tile_token(target))
            checked(services.mapgen.run_update(tile, update.value, { mission_source = character }))
        end
    end
end

local function construction(name, hours, key, updates, initial)
    local start_hook = "dda:mission_construction.start_godco_" .. name
    local finish_hook = "dda:mission_construction.finish_godco_" .. name
    hooks.define {
        id = start_hook,
        kind = "action",
        params = { actor = "character", giver = "character?" },
        run = function(p)
            local position = checked(services.creatures.snapshot(p.giver or p.actor)).position
            local target = services.world.find_location(position, nil).position
            if initial then set_progress(key, initial) end
            hooks.schedule(hours * 3600, finish_hook, { actor = p.actor, target = target })
        end,
    }
    hooks.define {
        id = finish_hook,
        kind = "action",
        params = { actor = "character", target = "tripoint?" },
        run = function(p)
            -- Old queued construction with an unset location used the zero map square.
            local position = p.target or services.coords.tripoint_abs_ms(0, 0, 0)
            update_at(p.actor, position:project_to("omt"), updates)
            set_progress(key, 2)
        end,
    }
    ccb.runtime.handler("start_godco_" .. name, function(context)
        hooks.call(start_hook, { actor = context.character, giver = context.giver })
    end)
end

construction("coop", 7 * 24, "darryl_building_coop", { "darryl_place_coop" }, 1)
construction("garden", 72, "kostas_building_garden", { "place_herb_garden" })
construction("wall", 432, "wall_in_progress", {
    "place_right_corner_wall", "place_gate_wall", "place_left_corner_wall",
    "place_straight_up_wall_right", "place_straight_up_wall_left", "place_right_corner_wall_bottom",
    "place_straight_bottom_wall", "place_left_corner_wall_bottom",
})
construction("warehouse", 336, "godco_warehouse_in_progress", { "place_food_warehouse" })

hooks.define {
    id = "dda:mission_construction.finish_isherwood_wall",
    kind = "action",
    params = { actor = "character?" },
    run = function()
        set_progress("isherwood_wall_status", 1)
    end,
}

hooks.define {
    id = "dda:mission_construction.start_isherwood_wall",
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        hooks.schedule(24 * 3600, "dda:mission_construction.finish_isherwood_wall", { actor = p.actor })
        advance("isherwood_wall_status")
    end,
}

ccb.runtime.handler("start_isherwood_wall", function(context)
    hooks.call("dda:mission_construction.start_isherwood_wall", { actor = context.character })
end)

hooks.define {
    id = "dda:mission_construction.start_isherwood_truck",
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        hooks.schedule(100, "dda:mission_construction.collect_isherwood_truck", { actor = p.actor })
    end,
}

ccb.runtime.handler("start_isherwood_truck", function(context)
    hooks.call("dda:mission_construction.start_isherwood_truck", { actor = context.character })
end)

hooks.define {
    id = "dda:mission_construction.collect_isherwood_truck",
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        local origin = checked(services.creatures.snapshot(p.actor)).position:project_to("omt")
        local location = "trailhead_shack_z0"
        if services.overmap.matches_location_near(origin, location, 2) then
            hooks.call("dda:mission_construction.start_isherwood_truck", { actor = p.actor })
            return
        end
        update_at(p.actor, services.overmap.find_target(origin, location), { "LUKE_REMOVE_TRUCK" })
        advance("isherwood_luke_truck_status")
    end,
}

hooks.define {
    id = "dda:mission_construction.schedule_robofac_hq_ancilla_autodoc",
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        hooks.schedule(14 * 24 * 3600, "dda:mission_construction.place_robofac_hq_ancilla_autodoc", { actor = p.actor })
    end,
}

ccb.runtime.handler("schedule_robofac_hq_ancilla_autodoc", function(context)
    hooks.call("dda:mission_construction.schedule_robofac_hq_ancilla_autodoc", { actor = context.character })
end)

hooks.define {
    id = "dda:mission_construction.place_robofac_hq_ancilla_autodoc",
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        local placed = checked(variables.get_global_number("ancilla_autodoc_placed", { strict = true })).value or 0
        if placed == 1 then return end
        local character = p.actor
        local origin = checked(services.creatures.snapshot(character)).position:project_to("omt")
        local target = services.overmap.find_target(origin, "robofachq_subcc_a1")
        update_at(character, target, { "robofachq_ancilla_bar_autodoc" })
        checked(variables.set_global("ancilla_autodoc_loc", target:project_to("ms"), { include_before = false }))
        set_progress("ancilla_autodoc_placed", 1)
        hooks.schedule(7 * 24 * 3600, "dda:mission_construction.place_robofac_hq_ancilla_bionic_garage", { actor = character })
    end,
}

hooks.define {
    id = "dda:mission_construction.place_robofac_hq_ancilla_bionic_garage",
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        local character = p.actor
        if services.gameplay.environment.dimension() ~= "default" then
            hooks.schedule(2 * 24 * 3600, "dda:mission_construction.place_robofac_hq_ancilla_bionic_garage", { actor = character })
            return
        end
        -- Preserves native EOC_ROBOFAC_HQ_FORCE_PLACE_ANCILLA_BIONIC_GARAGE guard on ancilla_autodoc_placed.
        local placed = checked(variables.get_global_number("ancilla_autodoc_placed", { strict = true })).value or 0
        if placed == 1 then return end
        local origin = checked(services.creatures.snapshot(character)).position:project_to("omt")
        local target = services.overmap.find_target(origin, "robofachq_surface_car_entrance")
        update_at(character, target, { "robofachq_ancilla_bionic_garage" })
        checked(variables.set_global("ancilla_bionic_garage_loc", target:project_to("ms"), { include_before = false }))
        set_progress("ancilla_bionic_garage_placed", 1)
        local completed = checked(variables.get_number(character, "hub01_completed_missions", { strict = true })).value or 0
        if completed < 1 and services.mutations.has_id_text(character, "EXODII_CYBERFRAME_GENERIC").value then
            local entrance = services.overmap.find_target(origin, "robofachq_surface_entrance")
            update_at(character, entrance, { "remove_robofac_intercom" })
            set_progress("hub01_intercom_locked", 1)
            for _, faction_id in ipairs({ "robofac", "robofac_auxiliaries_chop_shop", "robofac_auxiliaries" }) do
                checked(services.factions.set_reputation(services.types.id("faction", faction_id),
                    { likes = -100, respects = -100, trusts = -100 }))
            end
        end
    end,
}
