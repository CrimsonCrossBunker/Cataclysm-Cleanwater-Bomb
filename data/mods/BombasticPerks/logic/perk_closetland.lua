--- Closetland pocket-dimension travel, paths, and sleep hazard hooks.
local ccb = require("ccb")
local hooks = require("ccb_hooks")
local helpers = require("logic.shared.helpers")
local services = ccb.services

local CLOSET_DIM = "dimension_perk_closetland"
local SKYISLAND_ALLOWED_DIMS = {
    default = true,
    highlands = true,
}

local PATH_SLOTS = {
    {
        index = "1",
        hotkey = "1",
        dest_var = "perk_closetland_paths_destination_1",
        dim_var = "perk_closetland_paths_destination_dimension_1",
        name_var = "perk_closetland_paths_destination_name_1",
        mem_hook = "bombastic_perks:perk_progression.closet_storage_different_paths_of_closetland_selector_01",
        mem_can = "bombastic_perks:perk_progression.closet_storage_different_paths_of_closetland_selector_01.can",
        mem_label = "Remember Closetland Path: <u_val:perk_closetland_paths_destination_name_1>",
        travel_hook = "bombastic_perks:perk_progression.closet_storage_different_paths_of_closetland_travel_selector_01",
        travel_can = "bombastic_perks:perk_progression.closet_storage_different_paths_of_closetland_travel_selector_01.can",
        travel_label = "Travel Closetland Path: <u_val:perk_closetland_paths_destination_name_1>",
    },
    {
        index = "2",
        hotkey = "2",
        dest_var = "perk_closetland_paths_destination_2",
        dim_var = "perk_closetland_paths_destination_dimension_2",
        name_var = "perk_closetland_paths_destination_name_2",
        mem_hook = "bombastic_perks:perk_progression.closet_storage_different_paths_of_closetland_selector_02",
        mem_can = "bombastic_perks:perk_progression.closet_storage_different_paths_of_closetland_selector_02.can",
        mem_label = "Remember Closetland Path: <u_val:perk_closetland_paths_destination_name_2>",
        travel_hook = "bombastic_perks:perk_progression.closet_storage_different_paths_of_closetland_travel_selector_02",
        travel_can = "bombastic_perks:perk_progression.closet_storage_different_paths_of_closetland_travel_selector_02.can",
        travel_label = "Travel Closetland Path: <u_val:perk_closetland_paths_destination_name_2>",
    },
    {
        index = "3",
        hotkey = "3",
        dest_var = "perk_closetland_paths_destination_3",
        dim_var = "perk_closetland_paths_destination_dimension_3",
        name_var = "perk_closetland_paths_destination_name_3",
        mem_hook = "bombastic_perks:perk_progression.closet_storage_different_paths_of_closetland_selector_03",
        mem_can = "bombastic_perks:perk_progression.closet_storage_different_paths_of_closetland_selector_03.can",
        mem_label = "Remember Closetland Path: <u_val:perk_closetland_paths_destination_name_3>",
        travel_hook = "bombastic_perks:perk_progression.closet_storage_different_paths_of_closetland_travel_selector_03",
        travel_can = "bombastic_perks:perk_progression.closet_storage_different_paths_of_closetland_travel_selector_03.can",
        travel_label = "Travel Closetland Path: <u_val:perk_closetland_paths_destination_name_3>",
    },
}

local function increment_var(actor, key)
    helpers.set_actor_var(actor, key, helpers.var_num(actor, key) + 1)
    return true
end

local function check_closet_enclosure(actor, wall_hook, furn_hook, door_hook)
    helpers.set_actor_var(actor, "closetland_perk_nearby_walls", 0)
    helpers.set_actor_var(actor, "closetland_perk_nearby_furniture", 0)
    helpers.set_actor_var(actor, "closetland_perk_nearby_doors", 0)

    local snap = helpers.char_snap(actor)
    local pos = snap and snap.creature and snap.creature.position
    if pos then
        local pg = services.world.points_nearby(pos, { max_radius = 1 })
        local door_found = false
        for _, pt in ipairs((pg and pg.items) or {}) do
            local p = pt.position
            local env = services.gameplay.environment
            if env.terrain_has_flag(p, "WALL") then
                hooks.call(wall_hook, { actor = actor })
            end
            local furn_id = env.furniture_id(p)
            if env.furniture_has_flag(p, "BLOCKSDOOR") or furn_id == "f_safe_l" or furn_id == "f_safe_c" then
                hooks.call(furn_hook, { actor = actor })
            end
            if not door_found and (env.terrain_has_flag(p, "DOOR") or env.terrain_has_flag(p, "LOCKED")) then
                hooks.call(door_hook, { actor = actor })
                door_found = true
            end
        end

        local outside = snap.creature.outside == true
        local here_furn = services.gameplay.environment.furniture_id(pos)
        local here_ter = services.gameplay.environment.terrain_id(pos)
        if outside or here_furn == "f_toilet" or here_ter == "t_stairs_up" or here_ter == "t_stairs_down" then
            helpers.set_actor_var(actor, "closetland_perk_nearby_walls", 0)
        end
    end

    local walls = helpers.var_num(actor, "closetland_perk_nearby_walls")
    local furn = helpers.var_num(actor, "closetland_perk_nearby_furniture")
    local doors = helpers.var_num(actor, "closetland_perk_nearby_doors")
    return walls >= 5 and (walls + furn) == 7 and doors == 1
end

local function schedule_closet_deactivate(actor)
    hooks.schedule(1, "bombastic_perks:perk_combat.closet_storage_travel_to_closetland_deactivate_future", { actor = actor }, {
        scope = "character",
        actor = actor,
    })
end

local function travel_to_saved_path(actor, slot)
    if not helpers.var_exists(actor, slot.dest_var) then
        return false
    end
    helpers.add_effect(actor, "blind", 0)
    services.relocation.travel_to_dimension(helpers.var_str(actor, slot.dim_var, ""), nil)
    helpers.teleport_to_var(actor, slot.dest_var)
    helpers.remove_effect(actor, "blind")
    helpers.remove_effect(actor, "effect_perk_closetland_sleepiness")
    schedule_closet_deactivate(actor)
    return true
end

local function memorize_path_slot(actor, slot)
    local res = services.interaction.input_text(helpers.expand_text("Input a destination name:", actor), {
        default = helpers.expand_text("", actor),
    })
    if res and res.accepted then
        helpers.set_actor_var(actor, slot.name_var, res.value)
    end
    helpers.store_location(actor, slot.dest_var)
    helpers.set_actor_var(actor, slot.dim_var, services.gameplay.environment.dimension())
    return true
end

local function run_path_menu(actor, is_travel)
    local choices = {}
    local targets = {}
    local action_desc = is_travel and "Travel this Closetpath." or "Remember this Closetpath."
    for i, slot in ipairs(PATH_SLOTS) do
        local can_hook = is_travel and slot.travel_can or slot.mem_can
        if hooks.query(can_hook, { actor = actor }) then
            local raw_label = is_travel and slot.travel_label or slot.mem_label
            local choice_id = tostring(i)
            table.insert(choices, {
                id = choice_id,
                label = helpers.expand_text(raw_label, actor),
                description = helpers.expand_text(action_desc, actor),
                hotkey = slot.hotkey,
            })
            targets[choice_id] = is_travel and slot.travel_hook or slot.mem_hook
        end
    end
    if #choices > 0 then
        local res = services.interaction.choose(choices, {
            title = helpers.expand_text("Select an option", actor),
            allow_cancel = true,
        })
        if res and res.accepted and res.id and targets[res.id] then
            hooks.call(targets[res.id], { actor = actor })
        end
    end
    return true
end

local function allowed_closetland_departure(last_dim)
    local sky_dim = helpers.global_str("sky_island_target_region_settings", "")
    return SKYISLAND_ALLOWED_DIMS[last_dim]
        or last_dim == sky_dim
        or SKYISLAND_ALLOWED_DIMS[sky_dim]
        or false
end

local COUNTER_CHECK_SPECS = {
    { "bombastic_perks:perk_progression.closet_storage_different_paths_of_closetland_door_check", "closetland_perk_nearby_doors" },
    { "bombastic_perks:perk_progression.closet_storage_different_paths_of_closetland_furniture_check", "closetland_perk_nearby_furniture" },
    { "bombastic_perks:perk_progression.closet_storage_different_paths_of_closetland_wall_check", "closetland_perk_nearby_walls" },
    { "bombastic_perks:perk_progression.closet_storage_travel_to_closetland_door_check", "closetland_perk_nearby_doors" },
    { "bombastic_perks:perk_progression.closet_storage_travel_to_closetland_furniture_check", "closetland_perk_nearby_furniture" },
    { "bombastic_perks:perk_progression.closet_storage_travel_to_closetland_wall_check", "closetland_perk_nearby_walls" },
}

for _, spec in ipairs(COUNTER_CHECK_SPECS) do
    local hook_id, var_key = spec[1], spec[2]
    hooks.define {
        id = hook_id,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            return increment_var(helpers.resolve_actor(p.actor), var_key)
        end,
    }
end

for _, slot in ipairs(PATH_SLOTS) do
    hooks.define {
        id = slot.mem_can,
        kind = "query",
        params = { actor = "creature?" },
        run = function()
            return true
        end,
    }
    hooks.define {
        id = slot.mem_hook,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            return memorize_path_slot(helpers.resolve_actor(p.actor), slot)
        end,
    }
    hooks.define {
        id = slot.travel_can,
        kind = "query",
        params = { actor = "creature?" },
        run = function(p)
            return helpers.var_exists(helpers.resolve_actor(p.actor), slot.dest_var)
        end,
    }
    local function can_travel_slot(p)
        return helpers.var_exists(helpers.resolve_actor(p.actor), slot.dest_var)
    end
    hooks.define {
        id = slot.travel_hook,
        kind = "action",
        params = { actor = "creature?" },
        when = can_travel_slot,
        run = function(p)
            if not can_travel_slot(p) then
                return false
            end
            return travel_to_saved_path(helpers.resolve_actor(p.actor), slot)
        end,
    }
end

hooks.define {
    id = "bombastic_perks:perk_combat.closet_storage_different_paths_of_closetland_memorize",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        return run_path_menu(helpers.resolve_actor(p.actor), false)
    end,
}

hooks.define {
    id = "bombastic_perks:perk_combat.closet_storage_different_paths_of_closetland_travel",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        return run_path_menu(helpers.resolve_actor(p.actor), true)
    end,
}

hooks.define {
    id = "bombastic_perks:perk_combat.closet_storage_different_paths_of_closetland",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p.actor)
        local current_dim = services.gameplay.environment.dimension()
        if current_dim ~= CLOSET_DIM then
            local enclosed = check_closet_enclosure(
                actor,
                "bombastic_perks:perk_progression.closet_storage_different_paths_of_closetland_wall_check",
                "bombastic_perks:perk_progression.closet_storage_different_paths_of_closetland_furniture_check",
                "bombastic_perks:perk_progression.closet_storage_different_paths_of_closetland_door_check"
            )
            if enclosed then
                if current_dim == "default" then
                    hooks.call("bombastic_perks:perk_combat.closet_storage_different_paths_of_closetland_memorize", { actor = actor })
                else
                    helpers.msg("You can't memorize this closet, for some reason.", "neutral", actor)
                end
            else
                helpers.msg("You're not in a closet, and there's no path here to remember.", "neutral", actor)
            end
            return true
        end
        hooks.call("bombastic_perks:perk_combat.closet_storage_different_paths_of_closetland_travel", { actor = actor })
        return false
    end,
}

local function in_closet_dim()
    return services.gameplay.environment.dimension() == CLOSET_DIM
end

hooks.define {
    id = "bombastic_perks:perk_combat.closet_storage_sleep_deprivation_cost_in_closetland",
    kind = "action",
    params = { actor = "creature?" },
    when = in_closet_dim,
    run = function(p)
        if not in_closet_dim() then
            return false
        end
        local actor = helpers.resolve_actor(p.actor)
        if services.random.native_probability(1, 8) then
            helpers.adjust_need(actor, "sleep_deprivation", 1)
        end
        if (helpers.get_need_value(actor, "sleep_deprivation") >= 1000 or helpers.char_need(actor, "sleepiness") > 250)
            and services.random.native_probability(1, 450) then
            helpers.msg("You let out another yawn.  Did the shadows get darker for just a moment?", "mixed", actor)
        end
        return true
    end,
}

hooks.define {
    id = "bombastic_perks:perk_combat.closet_storage_travel_back_from_closetland",
    kind = "action",
    params = { actor = "creature?" },
    when = in_closet_dim,
    run = function(p)
        if not in_closet_dim() then
            return false
        end
        local actor = helpers.resolve_actor(p.actor)
        helpers.add_effect(actor, "blind", 0)
        local arrival = helpers.var_tripoint(actor, "closetland_arrival_point")
        local tr = helpers.safe_id("terrain_furniture_transform", "perk_closetland_regenerate_light_if_broken")
        if arrival and tr then
            services.world.transform_radius(arrival, 0, tr)
        end
        services.relocation.travel_to_dimension(helpers.global_str("closetland_last_dimension", ""), nil)
        helpers.teleport_to_var(actor, "closetland_departure_point")
        helpers.remove_effect(actor, "blind")
        helpers.remove_effect(actor, "effect_perk_closetland_sleepiness")
        return true
    end,
}

hooks.define {
    id = "bombastic_perks:perk_combat.closet_storage_travel_to_closetland_deactivate_future",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        helpers.deactivate_mutation(helpers.resolve_actor(p.actor), "perk_secret_closet_storage")
        return true
    end,
}

hooks.define {
    id = "bombastic_perks:perk_combat.closet_storage_travel_to_closetland_initial_arrival",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p.actor)
        helpers.store_location(actor, "closetland_arrival_point", "t_closetland_floor_olight", { target_min_radius = 0, target_max_radius = 24 }, 0)
        helpers.teleport_to_var(actor, "closetland_arrival_point")
        helpers.remove_effect(actor, "blind")
        return true
    end,
}

hooks.define {
    id = "bombastic_perks:perk_combat.closet_storage_travel_to_closetland_sleepiness_cost",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        helpers.adjust_need(helpers.resolve_actor(p.actor), "sleepiness", 20)
        return true
    end,
}

hooks.define {
    id = "bombastic_perks:perk_combat.closet_storage_travel_to_closetland",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p.actor)
        if helpers.has_effect(actor, "effect_bombastic_escaped_closetland") then
            helpers.msg("After what just happened, going back there would be a terrible idea.  You'd better wait a bit for whatever that was to lose your trail.", "mixed", actor)
            schedule_closet_deactivate(actor)
            return false
        end
        local last_dim = services.gameplay.environment.dimension()
        helpers.set_global_var("closetland_last_dimension", last_dim)
        local enclosed = check_closet_enclosure(
            actor,
            "bombastic_perks:perk_progression.closet_storage_travel_to_closetland_wall_check",
            "bombastic_perks:perk_progression.closet_storage_travel_to_closetland_furniture_check",
            "bombastic_perks:perk_progression.closet_storage_travel_to_closetland_door_check"
        )
        if not enclosed then
            helpers.msg("You can only find the path to Closetland if enclosed in a closet.", "neutral", actor)
            schedule_closet_deactivate(actor)
            return true
        end
        if not allowed_closetland_departure(last_dim) then
            helpers.msg("Try as you might, you can't seem to find the way to the secret realm.", "neutral", actor)
            schedule_closet_deactivate(actor)
            return true
        end
        helpers.store_location(actor, "closetland_departure_point")
        helpers.add_effect(actor, "blind", 0)
        helpers.add_effect(actor, "effect_perk_closetland_temp_levitation", 0)
        services.relocation.travel_to_dimension(CLOSET_DIM, { npc_travel_radius = 0 })
        helpers.add_effect(actor, "effect_perk_closetland_sleepiness", -1)
        if not helpers.var_exists(actor, "closetland_arrival_point") then
            hooks.call("bombastic_perks:perk_combat.closet_storage_travel_to_closetland_initial_arrival", { actor = actor })
        else
            helpers.teleport_to_var(actor, "closetland_arrival_point")
            helpers.remove_effect(actor, "blind")
        end
        if services.gameplay.mods.is_loaded("skyisland") and not helpers.var_exists(actor, "closetland_has_been_told_about_skyisland_risk") then
            helpers.notice("The walls of the closet seem to vibrate to your heartbeat, you feel certain that failing a raid will cause the walls here to briefly vanish, ejecting everything here into nothingness.", actor)
            helpers.set_actor_var(actor, "closetland_has_been_told_about_skyisland_risk", helpers.global_num("true"))
        end
        return true
    end,
}

local function can_fall_asleep_fatal(p)
    local actor = helpers.resolve_actor(p.actor)
    local has_armor = helpers.has_trait(actor, "perk_dream_armor")
    local warned = helpers.var_str(actor, "bombastic_closetland_dream_armor_warning", "") == "yes"
    return in_closet_dim()
        and p.effect == "sleep"
        and ((has_armor and warned) or not has_armor)
end

local function can_fall_asleep_dream_armor(p)
    local actor = helpers.resolve_actor(p.actor)
    return in_closet_dim()
        and p.effect == "sleep"
        and helpers.has_trait(actor, "perk_dream_armor")
        and helpers.var_str(actor, "bombastic_closetland_dream_armor_warning", "") ~= "yes"
end

hooks.define {
    id = "bombastic_perks:perk_combat.perk_closetland_fall_asleep_in_closetland",
    kind = "action",
    params = { actor = "creature?", effect = "string?" },
    when = can_fall_asleep_fatal,
    run = function(p)
        if not can_fall_asleep_fatal(p) then
            return false
        end
        local actor = helpers.resolve_actor(p.actor)
        helpers.notice("You fall asleep and are almost immediately plagued by fitful dreams of being chased through seemingly-endless corridors by a shadowy form with two pale burning eyes, giving you just enough time to rest before resuming the chase.  But at some point, you realize that it's *not* a dream, and you cannot wake up, and you cannot find a way out.\n\nYou never find a way out.", actor)
        if actor then
            services.characters.die(actor)
        end
        return true
    end,
}

hooks.define {
    id = "bombastic_perks:perk_combat.perk_closetland_fall_asleep_in_closetland_but_has_dream_armor",
    kind = "action",
    params = { actor = "creature?", effect = "string?" },
    when = can_fall_asleep_dream_armor,
    run = function(p)
        if not can_fall_asleep_dream_armor(p) then
            return false
        end
        local actor = helpers.resolve_actor(p.actor)
        helpers.notice("You fall asleep for only a moment before being jerked awake.  The room is engulfed in shadows, barely anything visible beyond the tip of your nose, but you feel a palpable sense of menace.  You scramble to your feet and, just as the shadows in the corner begin to grow even darker, frantically take the path away and out of Closetland.", actor)
        if actor then
            services.activities.cancel(actor)
        end
        helpers.add_effect(actor, "effect_bombastic_escaped_closetland", 86400)
        helpers.set_actor_var(actor, "bombastic_closetland_dream_armor_warning", "yes")
        helpers.deactivate_mutation(actor, "perk_secret_closet_storage")
        return true
    end,
}
