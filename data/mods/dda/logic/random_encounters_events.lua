--- Random encounter weather events, haunting, lifecycle bridges, scenarios, traveler, and recurring schedules for dda.

local ccb = require("ccb")
local hooks = require("ccb_hooks")
local helpers = require("logic.shared.world_portal_helpers")
local services = ccb.services

local function spawn_population(kind, id_str, pos, opts)
    if not pos then
        return false
    end
    local mg = (kind == "group") and helpers.safe_id("monster_group", id_str)
        or (helpers.safe_id("monster", id_str) or helpers.safe_id("monster_group", id_str))
    if not mg then
        return false
    end
    local sr = services.spawns.population(mg, pos, opts)
    return sr.ok and sr.value and (sr.value.spawned or 0) > 0
end

local function is_outside(actor)
    local s = helpers.char_snap(actor)
    return s ~= nil and s.creature ~= nil and s.creature.outside == true
end

local function in_weathers(set)
    return set[helpers.weather_id()] == true
end

-- Weather recurring actions (no `when` on RNG-gated weather triggers)
local WEATHER_FX = {
    {
        id = "dda:random_encounters.lightning",
        weathers = { lightning = true },
        prob_den = 600,
        msg = "A flash of lightning illuminates your surroundings!",
        sound = { kind = "audible", id = "thunder_near" },
        lightning = { dur = 1 },
    },
    {
        id = "dda:random_encounters.scarlet_gust_1",
        weathers = { scarlet_storm_1 = true, scarlet_storm_2 = true, scarlet_storm_3 = true, scarlet_storm_4 = true },
        prob_den = 300,
        msg = "Winds whisper in the distance.",
    },
    {
        id = "dda:random_encounters.scarlet_gust_2",
        weathers = { scarlet_storm_3 = true, scarlet_storm_4 = true },
        prob_den = 300,
        msg = "The wind moans through the fog.",
        wind = 30,
    },
    {
        id = "dda:random_encounters.scarlet_gust_3",
        weathers = { scarlet_storm_4 = true },
        prob_den = 300,
        msg = "You hear winds howl high in the sky!",
        wind = 50,
    },
    {
        id = "dda:random_encounters.scarlet_lightning",
        weathers = { scarlet_storm_4 = true, scarlet_storm_5 = true },
        prob_den = 200,
        msg = "A flash of lightning illuminates the scarlet sky!",
        sound = { kind = "audible", id = "thunder_near" },
        lightning = { dur_min = 1, dur_max = 12 },
    },
    {
        id = "dda:random_encounters.scarlet_thunder",
        weathers = { scarlet_storm_3 = true, scarlet_storm_4 = true, scarlet_storm_5 = true },
        prob_den = 100,
        msg = "You hear a distant rumble of thunder.",
        sound = { kind = "outdoors", id = "thunder_far" },
    },
    {
        id = "dda:random_encounters.thunder",
        weathers = { thunder = true, lightning = true },
        prob_den = 50,
        msg = "You hear a distant rumble of thunder.",
        sound = { kind = "outdoors", id = "thunder_far" },
    },
}

for _, spec in ipairs(WEATHER_FX) do
    hooks.define {
        id = spec.id,
        kind = "action",
        params = { actor = "creature?" },
        returns = "boolean",
        run = function(p)
            local actor = helpers.resolve_actor(p)
            if not (in_weathers(spec.weathers) and helpers.prob(1, spec.prob_den) and helpers.creature_z(actor) >= 0) then
                return false
            end
            helpers.notice(spec.msg, actor)
            if spec.wind then
                services.weather.set_windpower(spec.wind)
            end
            if spec.sound then
                if spec.sound.kind == "audible" then
                    services.sound.play_if_audible(spec.sound.id, "environment", 80)
                else
                    services.sound.play_from_outdoors(spec.sound.id, "environment", 80)
                end
            end
            if spec.lightning then
                services.weather.activate_lightning()
                local dur = spec.lightning.dur or helpers.rand_int(spec.lightning.dur_min, spec.lightning.dur_max)
                services.weather.override_light(100, services.time.duration_from_turns(dur), "")
            end
            return true
        end,
    }
end

local function can_snow(p)
    return helpers.weather_id() == "snowing" and is_outside(helpers.resolve_actor(p))
end

hooks.define {
    id = "dda:random_encounters.snow",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    when = can_snow,
    run = function(p)
        if not can_snow(p) then
            return false
        end
        local actor = helpers.resolve_actor(p)
        if actor then
            services.characters.add_wet(actor, 10)
        end
        return true
    end,
}

-- Haunting & Magic Cascade
-- Omit `when` because haunting else branch spawns soldiers and reschedules.
hooks.define {
    id = "dda:random_encounters.haunting",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.global_num("XEDRA_OFFICER_STATUS") == 1 or is_outside(actor) then
            helpers.set_global("XEDRA_OFFICER_STATUS", 0)
            helpers.msg("The sound of footsteps fade.  It's no longer tracking you.", "good", actor)
            return true
        end
        spawn_population("monster", "mon_XEDRA_soldier", helpers.creature_pos(actor), {
            count = helpers.rand_int(2, 3),
            min_radius = 4,
            max_radius = 10,
            lifespan = { minimum = services.time.duration_from_turns(60), maximum = services.time.duration_from_turns(120) },
        })
        local merc_loc = helpers.get_global_tripoint("MERC_LOC")
        if merc_loc then
            services.sound.emit(merc_loc, 50, "speech", services.snippets.native_random("<XEDRA_OFFICER>") or "", false)
        end
        hooks.schedule(helpers.rand_int(30, 50), "dda:random_encounters.haunting", { actor = actor })
        return false
    end,
}

hooks.define {
    id = "dda:random_encounters.haunting_spawn",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        for _ = 1, 10 do
            local loc = helpers.find_location(actor, { wopts = { min_radius = 25, max_radius = 45 } })
            if loc then
                helpers.set_global("MERC_LOC", loc)
            end
            if spawn_population("monster", "mon_XEDRA_officer", helpers.creature_pos(actor), { count = 1, min_radius = 1, max_radius = 2 }) then
                break
            end
        end
        local merc_loc = helpers.get_global_tripoint("MERC_LOC")
        helpers.transform_pos_radius(merc_loc, 20, "merc_darkness_transform")
        helpers.transform_pos_radius(merc_loc, 20, "merc_darkness_transform_walls")
        return true
    end,
}

hooks.define {
    id = "dda:random_encounters.haunting_stop",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function()
        helpers.set_global("XEDRA_OFFICER_STATUS", 1)
        return true
    end,
}

hooks.define {
    id = "dda:random_encounters.haunting_queue_stop",
    kind = "action",
    params = { actor = "creature?", target = "creature?", spell_level = "number?" },
    returns = "boolean",
    run = function(p)
        local ach = helpers.safe_id("achievement", "achievement_officer_kill")
        if ach then
            services.achievements.complete(ach)
        end
        hooks.schedule(1, "dda:random_encounters.haunting_stop", { actor = helpers.opt_actor(p) })
        return true
    end,
}

hooks.define {
    id = "dda:random_encounters.magic_cascade",
    kind = "action",
    params = { actor = "creature?", target = "creature?", spell_level = "number?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        helpers.creature_cast_spell(actor, "MAGIC_CASCADE")
        if not helpers.prob(1, 4) then
            hooks.schedule(1, "dda:random_encounters.magic_cascade", { actor = actor })
        end
        return true
    end,
}

-- Nether glass & zomborg discovery
-- Omit `when` because encounter rolls 1/250 RNG.
hooks.define {
    id = "dda:random_encounters.nether_glass_yrax_encounter",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if not (helpers.prob(1, 250) and helpers.at_om_location(actor, "nether_glass_deep")) then
            return false
        end
        helpers.set_var(actor, "general_yrax_u_met_apeirohedra", "yes")
        hooks.call("dda:portal_storm.capture_generic_nre_anomaly", { actor = actor })
        local pos = helpers.creature_pos(actor)
        if spawn_population("monster", "mon_yrax_apeirogon", pos, {
            count = 1, min_radius = 3, max_radius = 10,
            lifespan = { minimum = services.time.duration_from_turns(40), maximum = services.time.duration_from_turns(120) },
        }) then
            helpers.msg("The emptiness yields before an all-encompassing construct.", "warning", actor)
        end
        spawn_population("monster", "mon_yrax_trifacet", pos, {
            count = 15, min_radius = 3, max_radius = 20,
            lifespan = { minimum = services.time.duration_from_turns(40), maximum = services.time.duration_from_turns(120) },
        })
        hooks.call("mom:psionic_learning.fifth_sun_on_seeing_yrax_apeirohedron", { actor = actor }, { optional = true })
        return true
    end,
}

local function in_nether_glass(p)
    local actor = helpers.resolve_actor(p)
    return helpers.at_om_location(actor, "nether_glass")
        or helpers.at_om_location(actor, "nether_glass_deep")
        or helpers.at_om_location(actor, "microlab_portal_elevator_nether_glass")
end

hooks.define {
    id = "dda:random_encounters.nether_glass_event",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    when = in_nether_glass,
    run = function(p)
        if not in_nether_glass(p) then
            return false
        end
        local actor = helpers.resolve_actor(p)
        hooks.call("dda:portal_storm.nether_glass_no_map", { actor = actor })
        hooks.call("dda:portal_storm.nether_glass_lost_tp", { actor = actor })
        hooks.call("dda:random_encounters.nether_glass_yrax_encounter", { actor = actor })
        return true
    end,
}

local function can_discover_zomborg(p)
    local actor = helpers.resolve_actor(p)
    return helpers.mons_nearby(actor, { "mon_zomborg" }, 60) >= 1
        and not helpers.global_exists("dialogue_exodii_seen_zomborg")
end

hooks.define {
    id = "dda:random_encounters.discover_zomborg",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    when = can_discover_zomborg,
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.global_exists("dialogue_exodii_seen_zomborg") then
            helpers.set_var(actor, "eoc_deact:EOC_discover_zomborg", 1)
            return false
        end
        if not can_discover_zomborg(p) then
            return false
        end
        helpers.set_var(actor, "dialogue_exodii_seen_zomborg", "yes")
        return true
    end,
}

-- Lifecycle events (action hooks + native runtime event bridges)
local function is_underwater(p)
    local actor = helpers.opt_actor(p)
    return actor ~= nil and services.characters.is_underwater(actor).value == true
end

hooks.define {
    id = "dda:random_encounters.diving_into_water_check",
    kind = "action",
    params = { actor = "creature?" },
    when = is_underwater,
    run = function(p)
        if not is_underwater(p) then
            return false
        end
        local actor = helpers.opt_actor(p)
        if helpers.has_effect(actor, "spores") and helpers.prob(1, 10) then
            helpers.msg("You scrub your body extensively, and spores are finally gone.", "good", actor)
            helpers.remove_effect(actor, "spores")
        end
        if helpers.has_effect(actor, "boomered") then
            helpers.msg("You wash the bile from your face.", "good", actor)
            helpers.remove_effect(actor, "boomered")
        end
        if helpers.has_effect(actor, "corroding") then
            helpers.msg("You wash the acid from your body.", "good", actor)
            helpers.remove_effect(actor, "corroding")
        end
        return true
    end,
}

-- Omit `when` on death_switch because confirmation is an interactive prompt.
hooks.define {
    id = "dda:random_encounters.death_switch",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        if services.npcs.count_allies(true) >= 1 then
            local prompt = helpers.expand_text(services.translate("You have died.  Continue as one of your followers?"), helpers.opt_actor(p))
            if services.interaction.confirm(prompt) == true then
                services.npcs.open_control_menu()
                return true
            end
        end
        return false
    end,
}

local function can_prevent_debug_death(p)
    return helpers.has_trait(helpers.resolve_actor(p), "DEBUG_PREVENT_DEATH")
end

hooks.define {
    id = "dda:random_encounters.event_character_dies_test",
    kind = "action",
    params = { actor = "creature?" },
    when = can_prevent_debug_death,
    run = function(p)
        if not can_prevent_debug_death(p) then
            return false
        end
        local actor = helpers.resolve_actor(p)
        if actor then
            services.characters.prevent_death(actor)
        end
        return { prevent_death = true }
    end,
}

local function has_vitrifying(p)
    if type(p) == "table" and p.vitrified ~= nil then
        return p.vitrified == true
    end
    local actor = helpers.opt_actor(p)
    return actor ~= nil and helpers.has_effect(actor, "VITRIFYING")
end

hooks.define {
    id = "dda:random_encounters.vitrified_death",
    kind = "action",
    params = { actor = "creature?", vitrified = "boolean?" },
    when = has_vitrifying,
    run = function(p)
        if not has_vitrifying(p) then
            return false
        end
        services.messages.add(services.snippets.native_random("Vitrifaction_Final") or "", "good")
        return true
    end,
}

hooks.define {
    id = "dda:random_encounters.vitrified_succession",
    kind = "action",
    params = { actor = "creature?" },
    run = function()
        services.time.reschedule("vitrified_farm_escape_key", services.time.duration_from_turns(0))
        return true
    end,
}

-- Scenarios, traveler, and hallucinations
hooks.define {
    id = "dda:random_encounters.scenario_assassin_convict",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function() return true end,
}

for _, spec in ipairs({
    { id = "dda:random_encounters.scenario_surrounded_zombie", count = 5, min_r = 12 },
    { id = "dda:random_encounters.scenario_surrounded_zombie_heavy", count = 10, min_r = 14 },
}) do
    hooks.define {
        id = spec.id,
        kind = "action",
        params = { actor = "creature?" },
        returns = "boolean",
        run = function(p)
            spawn_population("group", "GROUP_ZOMBIE", helpers.creature_pos(helpers.resolve_actor(p)), {
                count = spec.count, min_radius = spec.min_r, max_radius = 30,
            })
            return true
        end,
    }
end

local function can_eldritch_ire(p)
    return helpers.has_trait(helpers.resolve_actor(p), "ELDRITCH_IRE")
end

hooks.define {
    id = "dda:random_encounters.scenario_eldritch_ire",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    when = can_eldritch_ire,
    run = function(p)
        if not can_eldritch_ire(p) then
            return false
        end
        local actor = helpers.resolve_actor(p)
        local pos = helpers.creature_pos(actor)
        if pos then
            services.hordes.broadcast_signal(pos, 8000)
        end
        helpers.notice("The air shudders with a foreboding presence.  They know where you are.", actor)
        return true
    end,
}

hooks.define {
    id = "dda:random_encounters.spawn_mansion_monsters",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function(p)
        local pos = helpers.creature_pos(helpers.resolve_actor(p))
        spawn_population("group", "GROUP_MANSION_ARMORED", pos, { count = 1, min_radius = 0, max_radius = 18, indoor_only = true })
        spawn_population("group", "GROUP_MANSION_START", pos, { count = 15, min_radius = 0, max_radius = 36, indoor_only = true })
        return true
    end,
}

hooks.define {
    id = "dda:random_encounters.spawn_mansion_monsters_near_player",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local pos = helpers.creature_pos(actor)
        if helpers.near_om_loc(actor, "mansion_boarded_t2d_start", 1) and helpers.rand_int(0, 2) == 0 then
            spawn_population("monster", "mon_zombie_resort_dancer", pos, { count = 1 + helpers.rand_int(0, 1), min_radius = 3, max_radius = 5 })
            ccb.presentation.notice(helpers.expand_text(services.translate("What was that sound?"), actor))
        end
        if helpers.near_om_loc(actor, "mansion_boarded_t2_start", 1) and helpers.rand_int(0, 1) == 0 then
            spawn_population("group", "GROUP_SCENARIO_PANICROOM", pos, { count = 1 + helpers.rand_int(0, 1), max_radius = 2 })
            ccb.presentation.notice(helpers.expand_text(services.translate("Is there someone else in here?"), actor))
        end
        spawn_population("group", "GROUP_MANSION_PURSUERS", pos, { count = 5, min_radius = 10, max_radius = 16, indoor_only = true })
        return true
    end,
}

hooks.define {
    id = "dda:random_encounters.scenario_mansion_pursuit",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local base = helpers.find_location(actor, { om_sel = "mansion_+4d", om_opts = { z = -1 }, wopts = { min_radius = 0, max_radius = 0 } })
        if base then
            local p1 = services.coords.tripoint_abs_ms((base.x or 0) + 11, (base.y or 0) + 11, base.z or 0)
            helpers.set_var(actor, "mansion_centre", p1)
            hooks.call("dda:random_encounters.banish_mansion_monsters", { actor = actor })
            hooks.call("dda:random_encounters.spawn_mansion_monsters", { actor = actor })
            hooks.call("dda:random_encounters.banish_mansion_monsters", { actor = actor })
            hooks.call("dda:random_encounters.spawn_mansion_monsters", { actor = actor })
            local p2 = services.coords.tripoint_abs_ms(p1.x, p1.y, p1.z + 1)
            helpers.set_var(actor, "mansion_centre", p2)
            hooks.call("dda:random_encounters.banish_mansion_monsters", { actor = actor })
            hooks.call("dda:random_encounters.spawn_mansion_monsters", { actor = actor })
        end
        local pos = helpers.creature_pos(actor)
        if pos then
            local mr = services.monsters.nearby(pos, 12, nil)
            for _, mon in ipairs((mr.ok and mr.value) or {}) do
                hooks.call("dda:random_encounters.banish_monsters_around_player", { actor = mon })
            end
        end
        hooks.call("dda:random_encounters.spawn_mansion_monsters_near_player", { actor = actor })
        return true
    end,
}

local TRAVELER_DIRS = {
    { weight = 1, hook = "dda:character_needs.going_north" },
    { weight = 1, hook = "dda:character_needs.going_south" },
    { weight = 1, hook = "dda:character_needs.going_east" },
    { weight = 1, hook = "dda:character_needs.going_west" },
}

local function can_traveler_dir(p)
    return helpers.var_str(helpers.resolve_actor(p), "dialogue_travel_direction_picked_direction") ~= "yes"
end

hooks.define {
    id = "dda:random_encounters.traveler_random_destination_direction",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    returns = "boolean",
    when = can_traveler_dir,
    run = function(p)
        if not can_traveler_dir(p) then
            return false
        end
        local actor = helpers.resolve_actor(p)
        local picked = helpers.weighted_pick(TRAVELER_DIRS)
        if picked then
            hooks.call(picked.hook, { actor = actor })
        end
        return true
    end,
}

hooks.define {
    id = "dda:random_encounters.crazy_cataclysm_benadryl",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function() return true end,
}

hooks.define {
    id = "dda:random_encounters.hear_false_sound",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function()
        services.messages.add(services.snippets.native_random("schizo_hear_sound") or "", "warning")
        return true
    end,
}

for _, spec in ipairs({
    { id = "dda:random_encounters.self_shout", vol = 20, kind = "activity", snip = "schizo_self_shout" },
    { id = "dda:random_encounters.self_talk", vol = 5, kind = "speech", snip = "schizo_self_talk" },
}) do
    hooks.define {
        id = spec.id,
        kind = "action",
        params = { actor = "creature?" },
        returns = "boolean",
        run = function(p)
            local pos = helpers.creature_pos(helpers.resolve_actor(p))
            if pos then
                services.sound.emit(pos, spec.vol, spec.kind, services.snippets.native_random(spec.snip) or "", false)
            end
            return true
        end,
    }
end

-- Lifecycle event bridges
ccb.runtime.on("game:avatar_moves", function(payload)
    local actor = type(payload) == "table" and payload.character or nil
    if actor then
        hooks.call("dda:random_encounters.diving_into_water_check", { actor = actor })
    end
end)

ccb.runtime.on("game:character_dies", function(payload)
    local actor = type(payload) == "table" and payload.character or nil
    if not actor then
        return
    end
    local res = hooks.call("dda:random_encounters.event_character_dies_test", { actor = actor })
    if type(res) == "table" and res.prevent_death then
        services.characters.prevent_death(actor)
    end
end)

ccb.runtime.on("game:game_avatar_new", function()
    hooks.call("dda:random_encounters.vitrified_succession", {})
end)

ccb.runtime.on("avatar_death", function(payload)
    local wbe = type(payload) == "table" and payload.whole_body_effects or nil
    local vitrified = type(wbe) == "table" and (wbe["VITRIFYING"] or 0) > 0 or false
    hooks.call("dda:random_encounters.vitrified_death", { vitrified = vitrified })
    hooks.call("dda:random_encounters.death_switch", {})
end)

-- Recurring schedules
helpers.register_char_recurring({
    {
        hook = "dda:random_encounters.discover_zomborg",
        interval = 8,
        deact_key = "eoc_deact:EOC_discover_zomborg",
        legacy_due_key = "__ccb_recurring_13382856656766010928",
    },
    {
        hook = "dda:random_encounters.nether_glass_event",
        interval = 10,
        deact_key = "eoc_deact:EOC_nether_glass_event",
        legacy_due_key = "__ccb_recurring_7804832094294503304",
    },
    {
        hook = "dda:random_encounters.scenario_eldritch_ire",
        interval = { 21600, 43200 },
        deact_key = "eoc_deact:EOC_scenario_eldritch_ire",
        legacy_due_key = "__ccb_recurring_4989903174137168258",
    },
})

helpers.register_world_recurring({
    { hook = "dda:random_encounters.lightning", interval = 1, start_key = "eoc_glob_started:lightning", deact_key = "eoc_deact:lightning", stop_when = function() return helpers.weather_id() ~= "lightning" end },
    { hook = "dda:random_encounters.scarlet_gust_1", interval = 6, start_key = "eoc_glob_started:scarlet_gust_1", deact_key = "eoc_deact:scarlet_gust_1", stop_when = function() return not in_weathers({ scarlet_storm_1 = true, scarlet_storm_2 = true, scarlet_storm_3 = true, scarlet_storm_4 = true }) end },
    { hook = "dda:random_encounters.scarlet_gust_2", interval = 12, start_key = "eoc_glob_started:scarlet_gust_2", deact_key = "eoc_deact:scarlet_gust_2", stop_when = function() return not in_weathers({ scarlet_storm_3 = true, scarlet_storm_4 = true }) end },
    { hook = "dda:random_encounters.scarlet_gust_3", interval = 18, start_key = "eoc_glob_started:scarlet_gust_3", deact_key = "eoc_deact:scarlet_gust_3", stop_when = function() return helpers.weather_id() ~= "scarlet_storm_4" end },
    { hook = "dda:random_encounters.scarlet_lightning", interval = 1, start_key = "eoc_glob_started:scarlet_lightning", deact_key = "eoc_deact:scarlet_lightning", stop_when = function() return not in_weathers({ scarlet_storm_4 = true, scarlet_storm_5 = true }) end },
    { hook = "dda:random_encounters.scarlet_thunder", interval = 1, start_key = "eoc_glob_started:scarlet_thunder", deact_key = "eoc_deact:scarlet_thunder", stop_when = function() return not in_weathers({ scarlet_storm_3 = true, scarlet_storm_4 = true, scarlet_storm_5 = true }) end },
    { hook = "dda:random_encounters.snow", interval = 6, start_key = "eoc_glob_started:snow", deact_key = "eoc_deact:snow", stop_when = function() return helpers.weather_id() ~= "snowing" end },
    { hook = "dda:random_encounters.thunder", interval = 1, start_key = "eoc_glob_started:thunder", deact_key = "eoc_deact:thunder", stop_when = function() return not in_weathers({ thunder = true, lightning = true }) end },
})
