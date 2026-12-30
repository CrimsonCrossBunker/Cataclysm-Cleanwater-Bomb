--- Portal storm dungeon entities, shadow/reflection spawns, inner cabins, and String Dimension Exodii Dome trigger.

local ccb = require("ccb")
local hooks = require("ccb_hooks")
local helpers = require("logic.shared.world_portal_helpers")
local services = ccb.services

local function is_driving(actor)
    local s = helpers.char_snap(actor)
    return s ~= nil and s.movement ~= nil and s.movement.driving == true
end

local function can_planar_travel(actor)
    return hooks.query("dda:portal_storm.condition_flag_dimensional_anchor", { actor = actor }) and not is_driving(actor)
end

-- Reflections, shadows, and portal dungeon punishments/rewards/exit
local REFLECTIONS = {
    [0] = "mon_pale_reflection",
    [5] = "mon_twisted_reflection",
    [10] = "mon_dark_reflection",
    [15] = "mon_better_half",
}

hooks.define {
    id = "dda:portal_storm.dungeon_reflection_spawn",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local mon_id = REFLECTIONS[helpers.global_num("portal_dungeon_reflect_strength")]
        local pos = helpers.creature_pos(actor)
        local mg = mon_id and (helpers.safe_id("monster", mon_id) or helpers.safe_id("monster_group", mon_id))
        if pos and mg then
            local sr = services.spawns.population(mg, pos, { count = 1, min_radius = 8, max_radius = 12 })
            if sr.ok and sr.value and (sr.value.spawned or 0) > 0 then
                helpers.msg("Something your mind can't fully parse appears, despite the distance and obstacles you know where it is.  You can feel its presence as if it was a part of you.", "warning", actor)
            end
        end
        return true
    end,
}

hooks.define {
    id = "dda:portal_storm.dungeon_reflection_respawn",
    kind = "action",
    params = { actor = "creature?", target = "creature?", spell_level = "number?" },
    returns = "boolean",
    run = function(p)
        hooks.schedule(helpers.rand_int(30, 60), "dda:portal_storm.dungeon_reflection_spawn", { actor = helpers.resolve_actor(p) })
        return true
    end,
}

local function can_shadow_spawn(p)
    local actor = helpers.resolve_actor(p)
    return helpers.has_trait(actor, "TAINTED_SHADOW") and helpers.mons_nearby(actor, { "mon_tainted_shadow" }, 1000) < 1
end

hooks.define {
    id = "dda:portal_storm.shadow_spawn",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    when = can_shadow_spawn,
    run = function(p)
        if not can_shadow_spawn(p) then
            return false
        end
        local actor = helpers.resolve_actor(p)
        local pos = helpers.creature_pos(actor)
        local mg = helpers.safe_id("monster", "mon_tainted_shadow") or helpers.safe_id("monster_group", "mon_tainted_shadow")
        if pos and mg then
            local sr = services.spawns.population(mg, pos, { count = 1, min_radius = 2, max_radius = 3, friendly = true })
            if sr.ok and sr.value and (sr.value.spawned or 0) > 0 then
                helpers.msg("Your shadow is no longer attached to you.", "warning", actor)
            end
        end
        return true
    end,
}

-- Omit `when` because respawn rolls 8/10 RNG and strips TAINTED_SHADOW in else branch.
hooks.define {
    id = "dda:portal_storm.shadow_respawn",
    kind = "action",
    params = { actor = "creature?", target = "creature?", spell_level = "number?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.prob(8, 10) then
            hooks.schedule(helpers.rand_int(30, 60), "dda:portal_storm.shadow_spawn", { actor = actor })
            return true
        end
        helpers.lose_trait(actor, "TAINTED_SHADOW")
        return false
    end,
}

for _, spec in ipairs({
    { id = "dda:portal_storm.portal_dungeon_punishment_narrow_viewpoint", eff = "narrow_viewpoint" },
    { id = "dda:portal_storm.portal_dungeon_punishment_strengthened_inertia", eff = "strengthened_inertia" },
}) do
    hooks.define {
        id = spec.id,
        kind = "action",
        params = { actor = "creature?" },
        returns = "boolean",
        run = function(p)
            helpers.add_effect(helpers.resolve_actor(p), spec.eff, helpers.global_num("ps_effect_length"))
            return true
        end,
    }
end

local DUNGEON_PUNISHMENT_POOL = {
    { weight = 10, hook = "dda:portal_storm.portal_dungeon_punishment_strengthened_inertia" },
    { weight = 10, hook = "dda:portal_storm.portal_dungeon_punishment_narrow_viewpoint" },
}

hooks.define {
    id = "dda:portal_storm.portal_dungeon_punishment",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function(p)
        helpers.set_global("ps_effect_length", 10800)
        local picked = helpers.weighted_pick(DUNGEON_PUNISHMENT_POOL)
        if picked then
            hooks.call(picked.hook, { actor = helpers.resolve_actor(p) })
        end
        return true
    end,
}

for _, spec in ipairs({
    { id = "dda:portal_storm.portal_dungeon_reward_warped_viewpoint", eff = "warped_viewpoint" },
    { id = "dda:portal_storm.portal_dungeon_reward_weakened_gravity", eff = "weakened_gravity" },
    { id = "dda:portal_storm.portal_dungeon_reward_weakened_inertia", eff = "weakened_inertia" },
}) do
    hooks.define {
        id = spec.id,
        kind = "action",
        params = { actor = "creature?" },
        returns = "boolean",
        run = function(p)
            local dur = (helpers.global_num("portal_dungeon_level") + helpers.rand_float(-1, 1)) * 86400
            helpers.add_effect(helpers.resolve_actor(p), spec.eff, dur)
            return true
        end,
    }
end

local DUNGEON_REWARD_POOL = {
    { weight = 1, hook = "dda:portal_storm.portal_dungeon_reward_weakened_inertia" },
    { weight = 1, hook = "dda:portal_storm.portal_dungeon_reward_warped_viewpoint" },
    { weight = 1, hook = "dda:portal_storm.portal_dungeon_reward_weakened_gravity" },
}

hooks.define {
    id = "dda:portal_storm.portal_dungeon_reward",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.global_num("portal_dungeon_level") == 15 then
            local picked = helpers.weighted_pick(DUNGEON_REWARD_POOL)
            if picked then
                hooks.call(picked.hook, { actor = actor })
            end
            hooks.call("dda:portal_storm.portal_dependent_dungeon", { actor = actor })
        end
        return true
    end,
}

local function can_dungeon_exit()
    return helpers.global_num("portal_dungeon_level") ~= 0
end

hooks.define {
    id = "dda:portal_storm.dungeon_exit",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    when = can_dungeon_exit,
    run = function(p)
        if not can_dungeon_exit() then
            return false
        end
        local actor = helpers.resolve_actor(p)
        helpers.run_mapgen_update(helpers.get_global_tripoint("dungeon_loc"), { "portal_dungeon_cleanup" })
        helpers.teleport(actor, helpers.get_global_tripoint("original_loc"), { force = true })
        hooks.call("dda:portal_storm.portal_dungeon_reward", { actor = actor })
        helpers.set_global("portal_dungeon_level", 0)
        services.time.reschedule("portal_dungeon", services.time.duration_from_turns(0))
        return true
    end,
}

-- Inner Cabins dimension & progressive exit shifts
local function is_inner_cabins()
    return services.gameplay.environment.dimension() == "inner_cabins"
end

-- Omit `when` because exiting inner_cabins triggers cleanup message/trait removal in else branch.
hooks.define {
    id = "dda:portal_storm.inner_cabins_interstice_counter",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if is_inner_cabins() then
            hooks.schedule(helpers.rand_int(60, 120), "dda:portal_storm.inner_cabins_interstice_counter", { actor = actor })
            helpers.set_global("previous_interstice_counter", helpers.global_num("interstice_counter"))
            local z = helpers.creature_z(actor)
            if z <= -8 then
                if helpers.prob(1, 500) then
                    helpers.set_global("interstice_counter", helpers.global_num("interstice_counter") - 10)
                end
            elseif helpers.prob(1, 500) then
                helpers.set_global("interstice_counter", helpers.global_num("interstice_counter") + 1)
            end
            if helpers.global_num("interstice_counter") < 100 then
                helpers.set_global("interstice_counter", 100)
            end
            if z <= -8 then
                helpers.lose_trait(actor, "INTERSTICE_SHRINKING")
                helpers.grant_trait(actor, "INTERSTICE_GROWING")
                if helpers.prob(1, math.max(1, helpers.global_num("interstice_counter"))) then
                    services.messages.add(services.snippets.native_random("<inner_cabins_interstice_snippet>") or "", "info")
                    local cg = helpers.safe_id("mutation_category", "INTERSTICE")
                    if cg then
                        services.mutations.mutate_category(actor, cg, false, false)
                    end
                end
            else
                helpers.lose_trait(actor, "INTERSTICE_GROWING")
                helpers.grant_trait(actor, "INTERSTICE_SHRINKING")
            end
            return true
        end
        helpers.notice("A thought passes through your mind:  after all that, are you still you?", actor)
        helpers.lose_trait(actor, "INTERSTICE_GROWING")
        helpers.lose_trait(actor, "INTERSTICE_SHRINKING")
        return false
    end,
}

local INNER_CABIN_EXIT_STAGES = {
    { num = 1, next_hook = "dda:portal_storm.inner_cabins_update_exit_2", msg = "Something causes you to stop and reflect.  This place look exactly like you remember.  Yet, you don't recall ever being here.  Something has changed from how it was just a moment ago.  You feel it." },
    { num = 2, next_hook = "dda:portal_storm.inner_cabins_update_exit_3", msg = "Something causes you to stop and reflect.  The sky here is a perfect grey gradient.  It doesn't change, only deepens.  The world has transformed in some way." },
    { num = 3, next_hook = "dda:portal_storm.inner_cabins_update_exit_4", msg = "Something causes you to stop and reflect.  Something creaks in your mind's ear.  It sounds more like settling than aging." },
    { num = 4, next_hook = "dda:portal_storm.inner_cabins_update_exit_5", msg = "Something causes you to stop and reflect.  The air here smells clean.  Just… clean.  Something has changed." },
    { num = 5, next_hook = "dda:portal_storm.inner_cabins_update_exit_6", msg = "Something causes you to stop and reflect.  For a moment, you feel like you're supposed to think about something.  It passes.  Something is different." },
    { num = 6, next_hook = "dda:portal_storm.inner_cabins_update_exit_7", msg = "Something causes you to stop and reflect.  It's warmer today.  Emotionally." },
    { num = 7, next_hook = "dda:portal_storm.inner_cabins_update_exit_8", msg = "Something causes you to stop and reflect.  There's a faint sense of waiting.  Not yours.  Something in this place has changed." },
    { num = 8, next_hook = "dda:portal_storm.inner_cabins_update_exit_9", msg = "Something causes you to stop and reflect.  Lights soften a moment and stays there.  This place spites the dark, as if it has just transformed itself." },
    { num = 9, next_hook = "dda:portal_storm.inner_cabins_update_exit_10", msg = "Something causes you to stop and reflect.  You think about leaving, but the world doesn't suggest a direction.  Yet, something is different, today." },
    { num = 10, next_hook = "dda:portal_storm.inner_cabins_update_exit_11", msg = "Something causes you to stop and reflect.  You feel like you've been here longer than you have.  Have you?  Something has changed in this world." },
    { num = 11, next_hook = nil, msg = "Something causes you to stop and reflect.  This place seems exactly the same, today.  You almost wish it didn't." },
}

for _, st in ipairs(INNER_CABIN_EXIT_STAGES) do
    hooks.define {
        id = "dda:portal_storm.inner_cabins_update_exit_" .. st.num,
        kind = "action",
        params = { actor = "creature?" },
        returns = "boolean",
        when = is_inner_cabins,
        run = function(p)
            if not is_inner_cabins() then
                return false
            end
            local actor = helpers.resolve_actor(p)
            helpers.run_mapgen_update(helpers.creature_pos(actor), { "inner_cabins_void_exit_" .. st.num }, "inner_cabins_void_exit")
            if st.next_hook then
                hooks.schedule(helpers.rand_int(172800, 259200), st.next_hook, { actor = actor })
            end
            local text = helpers.expand_text(services.translate(st.msg), actor)
            ccb.presentation.notice(text)
            services.activities.offer_interruption(text)
            return true
        end,
    }
end

hooks.define {
    id = "dda:portal_storm.portal_inner_cabins",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    returns = "boolean",
    when = function(p) return can_planar_travel(helpers.resolve_actor(p)) end,
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if not can_planar_travel(actor) then
            return false
        end
        local dr = services.relocation.travel_to_dimension("inner_cabins", { npc_travel_radius = 0, npc_travel_filter = "none" })
        if dr and dr.ok and dr.value and dr.value.accepted then
            helpers.msg("Your surroundings warp and fold.", "good", actor)
        else
            helpers.msg("You experience brief vertigo, but nothing dangerous seems to happen.", "bad", actor)
        end
        local home = helpers.find_location(actor, {
            om_sel = "inner_cabins_cabin",
            om_opts = { special = helpers.safe_id("overmap_special", "inner_cabins_cabin"), create_special = true, z = 0 },
            wsel = { kind = "furniture", id = helpers.safe_id("furniture", "f_bed") },
            wopts = { target_max_radius = 20 },
        })
        if home then
            helpers.set_global("inner_cabins_home_loc", home)
            helpers.teleport(actor, home, { force = true })
        end
        ccb.presentation.notice(helpers.expand_text(
            services.translate("You dream you can fly over a vast plain of grass, mist in the air, clouds obscuring the sun.  You see \"home,\" whatever that means.  But there are other places.  Sad places.  And a dark place.\n\nAre you a traveler?  An explorer?  Do you find them?  Or do you enjoy your time here?  Do you just sleep it away?\n\nYou awake in bed."),
            actor
        ))
        hooks.schedule(helpers.rand_int(300, 7200), "dda:portal_storm.inner_cabins_update_exit_1", { actor = actor })
        helpers.set_global("interstice_counter", 600)
        helpers.set_global("previous_interstice_counter", 600)
        helpers.grant_trait(actor, "INTERSTICE_SHRINKING")
        hooks.schedule(helpers.rand_int(60, 120), "dda:portal_storm.inner_cabins_interstice_counter", { actor = actor })
        return true
    end,
}

-- String dimension Exodii dome discovery
local STRING_DOME_OMTS = {
    "string_dimension_dome_x1y1z-2", "string_dimension_dome_x2y0z-2", "string_dimension_dome_x2y0z-1",
    "string_dimension_dome_x2y0z0", "string_dimension_dome_x1y1z0", "string_dimension_dome_x1y2z0",
    "string_dimension_dome_x0y0z2", "string_dimension_dome_x1y0z2", "string_dimension_dome_x2y0z2",
    "string_dimension_dome_x0y1z2", "string_dimension_dome_x1y1z2", "string_dimension_dome_x2y1z2",
    "string_dimension_dome_x0y2z2", "string_dimension_dome_x1y2z2", "string_dimension_dome_x2y2z2",
    "string_dimension_dome_x0y0z1", "string_dimension_dome_x1y0z1", "string_dimension_dome_x2y0z1",
    "string_dimension_dome_x0y1z1", "string_dimension_dome_x1y1z1", "string_dimension_dome_x2y1z1",
    "string_dimension_dome_x0y2z1", "string_dimension_dome_x1y2z1", "string_dimension_dome_x2y2z1",
}

local function can_exodii_dome(p)
    local actor = helpers.resolve_actor(p)
    if services.gameplay.environment.dimension() ~= "string_dimension" or helpers.var_str(actor, "u_found_string_dimension_exodii") == "yes" then
        return false
    end
    for i = 1, #STRING_DOME_OMTS do
        if helpers.near_om_loc(actor, STRING_DOME_OMTS[i], 1) then
            return true
        end
    end
    return false
end

hooks.define {
    id = "dda:portal_storm.string_dimension_entered_exodii_dome",
    kind = "action",
    params = { actor = "creature?" },
    when = can_exodii_dome,
    run = function(p)
        if not can_exodii_dome(p) then
            return false
        end
        local actor = helpers.resolve_actor(p)
        helpers.set_var(actor, "u_found_string_dimension_exodii", "yes")
        if helpers.var_str(actor, "general_meeting_u_met_Rubik") == "yes" then
            helpers.notice("This scrap-metal dome reminds you of Rubik and the Exodii castle.  Maybe you should ask them about it?", actor)
        end
        return true
    end,
}

ccb.runtime.on("game:avatar_enters_omt", function(payload)
    local actor = (type(payload) == "table" and payload.character) or services.characters.avatar()
    if actor then
        hooks.call("dda:portal_storm.string_dimension_entered_exodii_dome", { actor = actor })
    end
end)
