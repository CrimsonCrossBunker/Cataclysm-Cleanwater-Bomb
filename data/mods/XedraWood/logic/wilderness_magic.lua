local ccb = require("ccb")
local hooks = require("ccb_hooks")

local services = ccb.services

local FOREST_WILDS_OM_LOCATIONS = {
    "forest",
    "forest_thick",
    "great_tree_z0_nw",
    "great_tree_z0_ne",
    "great_tree_z0_sw",
    "great_tree_z0_se",
}

local function avatar_or_nil()
    if services.characters and services.characters.avatar then
        local ok, av = pcall(services.characters.avatar)
        if ok then
            return av
        end
    end
    return nil
end

local function resolve_actor(p)
    return (p and p.actor) or avatar_or_nil()
end

local function valid_id(kind, name)
    local ok, gid = pcall(services.types.id, kind, name)
    if not ok or not gid or not gid:is_valid() then
        return nil
    end
    return gid
end

local function creature_pos(actor)
    if not actor then
        return nil
    end
    local r = services.creatures.snapshot(actor)
    return (r.ok and r.value and r.value.position) or nil
end

local function is_outside(actor)
    if not actor then
        return false
    end
    local r = services.creatures.snapshot(actor)
    return r.ok and r.value and r.value.outside == true
end

local function current_weather_id()
    local cur = services.weather.current()
    return cur and cur.weather and cur.weather.value or nil
end

local function has_effect(actor, eff_name)
    if not actor then
        return false
    end
    local eg = valid_id("effect", eff_name)
    if not eg then
        return false
    end
    local r = services.effects.has(actor, eg)
    return r.ok and r.value == true
end

local function remove_effect(actor, eff_name)
    if not actor then
        return
    end
    local eg = valid_id("effect", eff_name)
    if eg then
        services.effects.remove(actor, eg)
    end
end

local function add_effect(actor, eff_name, turns)
    if not actor then
        return
    end
    local eg = valid_id("effect", eff_name)
    if eg then
        services.effects.add(actor, eg, services.time.duration_from_turns(math.floor(turns)))
    end
end

local function has_trait(actor, trait_name)
    if not actor then
        return false
    end
    local r = services.mutations.has_id_text(actor, trait_name)
    return r.ok and r.value == true
end

local function at_om_location(actor, loc_id)
    if type(loc_id) ~= "string" or loc_id == "" then
        return false
    end
    local pos = creature_pos(actor)
    if not pos then
        return false
    end
    return services.overmap.matches_location(pos:project_to("omt"), loc_id)
end

local function at_any_om_location(actor, loc_ids)
    local pos = creature_pos(actor)
    if not pos then
        return false
    end
    local omt = pos:project_to("omt")
    for i = 1, #loc_ids do
        local loc_id = loc_ids[i]
        if type(loc_id) == "string" and loc_id ~= "" and services.overmap.matches_location(omt, loc_id) then
            return true
        end
    end
    return false
end

local function near_om_location(actor, loc_id, radius)
    if type(loc_id) ~= "string" or loc_id == "" then
        return false
    end
    local pos = creature_pos(actor)
    if not pos then
        return false
    end
    return services.overmap.matches_location_near(pos:project_to("omt"), loc_id, radius)
end

local function global_num(key)
    local r = services.variables.get_global_number(key)
    if not r.ok or not r.value or not r.value.exists or r.value.value == nil then
        return 0
    end
    return r.value.value
end

local function global_str(key)
    local r = services.variables.get_global_string(key)
    if not r.ok or not r.value or not r.value.exists or r.value.value == nil then
        return ""
    end
    return r.value.value
end

local function global_tripoint(key)
    local r = services.variables.get_global_tripoint(key)
    if r.ok and r.value and r.value.exists then
        return r.value.value
    end
    return nil
end

local function time_since_actor_var(actor, key)
    if not actor then
        return -1
    end
    local r = services.variables.get_number(actor, key)
    if not r.ok or not r.value or not r.value.exists or r.value.value == nil then
        return -1
    end
    return services.turn() - r.value.value
end

local function moon_phase()
    local cal = services.time.calendar()
    local sl = (cal and cal.season_length and cal.season_length.turns) or 7862400
    local moon_dur = (sl / 7862400.0) * (29.530588 * 86400)
    if moon_dur <= 0 then
        return 0
    end
    local tz = (cal and cal.turn_zero and cal.turn_zero.turn) or 0
    local now = services.turn()
    local num_middays = math.floor((now - tz + 43200) / 86400)
    local nearest_mid = num_middays * 86400
    local phase_change = nearest_mid / moon_dur
    return math.floor(phase_change * 8 + 0.5) % 8
end

local function wielded_has_flag(actor, flag_name)
    local fg = valid_id("json_flag", flag_name)
    if not actor or not fg then
        return false
    end
    local r = services.inventory.wielded_matches(actor, fg)
    return r.ok and r.value == true
end

local function spawn_population(monster_id, pos, opts)
    if not pos then
        return
    end
    local mg = valid_id("monster", monster_id) or valid_id("monster_group", monster_id)
    if mg then
        services.spawns.population(mg, pos, opts)
    end
end

local function run_mapgen_update(pos, update_id, om_target)
    if not pos or not update_id or update_id == "" then
        return
    end
    local omt = pos:project_to("omt")
    if om_target and om_target ~= "" then
        omt = services.overmap.find_target(omt, om_target)
    end
    if not omt then
        return
    end
    local tile = services.overmap.tile_token(omt)
    if not (tile.ok and tile.value) then
        return
    end
    local ug = valid_id("update_mapgen", update_id)
    if not ug then
        return
    end
    local ur = services.mapgen.update_token(ug)
    if ur.ok and ur.value then
        services.mapgen.run_update(tile.value, ur.value)
    end
end

local function can_remove_traverse_wilds(actor)
    return has_effect(actor, "effect_forest_traverse_the_wilds")
        and not at_any_om_location(actor, FOREST_WILDS_OM_LOCATIONS)
end

local function can_remove_traverse_wilds_indoors(actor)
    return has_effect(actor, "effect_forest_traverse_the_wilds") and not is_outside(actor)
end

local function can_spawn_swamp_ghost_light_base(actor)
    return services.gameplay.environment.is_night()
        and not has_effect(actor, "sleep")
        and is_outside(actor)
        and (at_om_location(actor, "forest_water") or near_om_location(actor, "river_center", 1))
end

local function can_spawn_road_ghosts_base(actor)
    if not (is_outside(actor) and at_om_location(actor, "ancient_road")) then
        return false
    end
    if not services.gameplay.environment.is_night() or moon_phase() == 4 then
        return false
    end
    local weather = current_weather_id()
    if weather == "clear" or weather == "sunny" then
        return false
    end
    local sr = services.characters.snapshot(actor)
    local vision = (sr.ok and sr.value and sr.value.senses and sr.value.senses.fine_detail_vision_modifier) or 0
    return vision >= 4
end

local function can_chirurgeons_attack(actor)
    return services.gameplay.environment.is_night()
        and (at_om_location(actor, "forest") or at_om_location(actor, "forest_thick"))
end

local function can_start_randenc_base(actor, p)
    if type(p.map_update) ~= "string"
        or type(p.omt) ~= "string"
        or type(p.map_removal) ~= "string"
        or type(p.chance) ~= "number"
        or type(p.days_till_spawn) ~= "number"
    then
        return false
    end
    if not near_om_location(actor, p.omt, 30) then
        return false
    end
    local days = services.time.calendar().now.turns_since_cataclysm / 86400
    if days < p.days_till_spawn then
        return false
    end
    if time_since_actor_var(actor, "timer_XedraWood_RandEnc") < 86400 then
        return false
    end
    return p.condition_ok == true
end

local function can_remove_randenc(actor)
    if global_num("XedraWood_RandEnc") ~= 1 then
        return false
    end
    local omt = global_str("XedraWood_random_encounter_omt")
    if omt == "" then
        return false
    end
    return time_since_actor_var(actor, "timer_XedraWood_RandEnc") > 7200
        and not near_om_location(actor, omt, 2)
end

hooks.define {
    id = "xedrawood:wilderness_magic.forest_traverse_the_wilds_remover",
    kind = "action",
    params = { actor = "creature?" },
    when = function(p)
        return can_remove_traverse_wilds(resolve_actor(p))
    end,
    run = function(p)
        local actor = resolve_actor(p)
        if not can_remove_traverse_wilds(actor) then
            return false
        end
        remove_effect(actor, "effect_forest_traverse_the_wilds")
        services.messages.add(services.translate("As you exit the forest, your spell fades."), "bad")
        return true
    end,
}

hooks.define {
    id = "xedrawood:wilderness_magic.forest_traverse_the_wilds_remover_indoors",
    kind = "action",
    params = { actor = "creature?" },
    when = function(p)
        return can_remove_traverse_wilds_indoors(resolve_actor(p))
    end,
    run = function(p)
        local actor = resolve_actor(p)
        if not can_remove_traverse_wilds_indoors(actor) then
            return false
        end
        remove_effect(actor, "effect_forest_traverse_the_wilds")
        services.messages.add(services.translate("As you step indoors, your spell fades."), "bad")
        return true
    end,
}

hooks.define {
    id = "xedrawood:wilderness_magic.mountain_six_off",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = resolve_actor(p)
        local item_id = valid_id("item", "item_mountain_tattoo_six")
        if actor and item_id then
            services.inventory.remove_type(actor, item_id)
        end
        return true
    end,
}

hooks.define {
    id = "xedrawood:wilderness_magic.mountain_six_on",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = resolve_actor(p)
        local item_id = valid_id("item", "item_mountain_tattoo_six")
        if actor and item_id then
            services.inventory.receive_item(actor, item_id, 1, { force_equip = true })
        end
        return true
    end,
}

hooks.define {
    id = "xedrawood:wilderness_magic.mountain_two_off",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = resolve_actor(p)
        if actor then
            services.variables.set(actor, "mountain_tattoo_two_active", 0)
        end
        return true
    end,
}

hooks.define {
    id = "xedrawood:wilderness_magic.mountain_two_on",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = resolve_actor(p)
        if actor then
            services.variables.set(actor, "mountain_tattoo_two_active", 1)
        end
        return true
    end,
}

hooks.define {
    id = "xedrawood:wilderness_magic.profession_pattern_tattoo_mountain",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = resolve_actor(p)
        if actor then
            services.variables.set(actor, "mountain_tattoo_count", 4)
        end
        return true
    end,
}

hooks.define {
    id = "xedrawood:wilderness_magic.swamp_travel_ghost_light_spawn",
    kind = "action",
    params = { actor = "creature?" },
    when = function(p)
        return can_spawn_swamp_ghost_light_base(resolve_actor(p))
    end,
    run = function(p)
        local actor = resolve_actor(p)
        if not can_spawn_swamp_ghost_light_base(actor) then
            return false
        end
        if not services.random.native_probability(1, 12) then
            return false
        end
        spawn_population("mon_ghost_light", creature_pos(actor), {
            count = math.floor(services.random.native_int(2, 4)),
            min_radius = 20,
            max_radius = 50,
        })
        services.messages.add(services.translate("You see flickering lights in the distance."), "neutral")
        return true
    end,
}

hooks.define {
    id = "xedrawood:wilderness_magic.hollow_ones_reset_relations",
    kind = "action",
    params = { actor = "creature?" },
    run = function()
        local fg = valid_id("faction", "hollow_ones_faction")
        if fg then
            services.factions.set_reputation(fg, { likes = 1 })
        end
        return true
    end,
}

hooks.define {
    id = "xedrawood:wilderness_magic.lizardfolk_have_no_hair_global_npcs",
    kind = "action",
    params = { actor = "creature?" },
    when = function(p)
        return has_trait(resolve_actor(p), "LIZARDFOLK_BUILD")
    end,
    run = function(p)
        local actor = resolve_actor(p)
        if not has_trait(actor, "LIZARDFOLK_BUILD") then
            return false
        end
        local mut_id = valid_id("mutation", "LIZARDFOLK_NO_HAIR")
        if mut_id then
            services.mutations.mutate_towards(actor, mut_id, nil, false)
        end
        return true
    end,
}

hooks.define {
    id = "xedrawood:wilderness_magic.sorcery_xp_gain",
    kind = "action",
    params = {
        actor = "creature?",
        school = "string?",
        difficulty = "number?",
        success = "boolean|number?",
    },
    when = function(p)
        return has_trait(resolve_actor(p), "FOREST_MAGIC") and p.school == "FOREST_MAGIC"
    end,
    run = function(p)
        local actor = resolve_actor(p)
        if not (has_trait(actor, "FOREST_MAGIC") and p.school == "FOREST_MAGIC") then
            return false
        end
        local succeeded = (p.success == true or p.success == 1)
        local mult = succeeded and 20 or 100
        local difficulty = tonumber(p.difficulty) or 0
        local speed = services.gameplay.options.get_number("SKILL_TRAINING_SPEED") or 0
        local skill_id = valid_id("skill", "deduction")
        if actor and skill_id then
            local sr = services.skills.get(actor, skill_id)
            local cur_exp = (sr.ok and sr.value and sr.value.practical_exercise_raw) or 0
            services.skills.set(actor, skill_id, {
                exercise_raw = math.floor(cur_exp + mult * difficulty * speed),
            })
        end
        return true
    end,
}

hooks.define {
    id = "xedrawood:wilderness_magic.the_wise_no_staff_harder_sorcery",
    kind = "action",
    params = { actor = "creature?" },
    when = function(p)
        return not wielded_has_flag(resolve_actor(p), "WISE_SORCERY_AID")
    end,
    run = function(p)
        local actor = resolve_actor(p)
        if not actor or wielded_has_flag(actor, "WISE_SORCERY_AID") then
            return false
        end
        local school_id = valid_id("mutation", "FOREST_MAGIC")
        if school_id then
            services.spells.adjust_casting(actor, "cost", 0.5, { school = school_id })
            services.spells.adjust_casting(actor, "casting_time", 1, { school = school_id })
        end
        return true
    end,
}

hooks.define {
    id = "xedrawood:wilderness_magic.very_rare_ghosts_spawn_on_roads",
    kind = "action",
    params = { actor = "creature?" },
    when = function(p)
        return can_spawn_road_ghosts_base(resolve_actor(p))
    end,
    run = function(p)
        local actor = resolve_actor(p)
        if not can_spawn_road_ghosts_base(actor) then
            return false
        end
        if not services.random.native_probability(1, 2500) then
            return false
        end
        services.messages.add(
            services.translate("As your footsteps thud on the ancient road, you suddenly hear the sound of other footsteps behind you."),
            "bad"
        )
        spawn_population("mon_ghostly_warrior", creature_pos(actor), {
            count = math.floor(services.random.native_int(2, 4)),
            min_radius = math.floor(services.random.native_int(5, 7)),
            max_radius = math.floor(services.random.native_int(8, 15)),
        })
        return true
    end,
}

hooks.define {
    id = "xedrawood:wilderness_magic.weariness_cost",
    kind = "action",
    params = {
        actor = "creature?",
        school = "string?",
        spell = "string?",
        difficulty = "number?",
        success = "boolean|number?",
    },
    when = function(p)
        return has_trait(resolve_actor(p), "FOREST_MAGIC") and p.school == "FOREST_MAGIC"
    end,
    run = function(p)
        local actor = resolve_actor(p)
        if not (has_trait(actor, "FOREST_MAGIC") and p.school == "FOREST_MAGIC") then
            return false
        end
        local difficulty = tonumber(p.difficulty) or 0
        local spell_lvl = -1
        if actor and type(p.spell) == "string" and p.spell ~= "" then
            local lr = services.spells.effective_level(actor, p.spell)
            if lr.ok and lr.value ~= nil then
                spell_lvl = lr.value
            end
        end
        local cost = (12 * (difficulty * 0.4)) * math.max((30 - spell_lvl) / 30, 0.5)
        services.variables.set(actor, "spell_weariness_cost", cost)
        local succeeded = (p.success == true or p.success == 1)
        local applied = succeeded and cost or (cost / 5)
        local kcal = math.floor(applied + 0.5)
        services.needs.modify_calories(actor, -kcal, false)
        services.needs.modify_calories(actor, kcal, true)
        return true
    end,
}

hooks.define {
    id = "xedrawood:wilderness_magic.xw_chirurgeons_attack",
    kind = "action",
    params = { actor = "creature?" },
    when = function(p)
        return can_chirurgeons_attack(resolve_actor(p))
    end,
    run = function(p)
        local actor = resolve_actor(p)
        if not can_chirurgeons_attack(actor) then
            return false
        end
        local pos = creature_pos(actor)
        if not pos then
            return true
        end
        local mr = services.monsters.count_nearby(pos, nil, { radius = 30, attitude = "both" })
        local cr = services.characters.count_nearby(pos, actor, { radius = 20, attitude = "allies" })
        if ((mr.ok and mr.value) or 0) ~= 0 or ((cr.ok and cr.value) or 0) ~= 0 then
            return true
        end
        local chance = at_om_location(actor, "forest") and 250000 or (at_om_location(actor, "forest_thick") and 75000 or nil)
        if chance and services.random.native_probability(1, chance) then
            ccb.presentation.notice(services.translate("Shadows suddenly move around you under the boughs of the trees."))
            spawn_population("mon_xw_chirurgeon", pos, {
                count = math.floor(services.random.native_int(0, 2) + 3),
                min_radius = 8,
                max_radius = 20,
                outdoor_only = true,
                lifespan = {
                    minimum = services.time.duration_from_turns(600),
                    maximum = services.time.duration_from_turns(900),
                },
            })
        end
        return true
    end,
}

hooks.define {
    id = "xedrawood:wilderness_magic.xw_killed_by_chirurgeons_awaken",
    kind = "action",
    params = { actor = "creature?", effect = "string?" },
    when = function(p)
        return has_effect(resolve_actor(p), "effect_mon_xw_chirurgeon_sleeper") and p.effect == "sleep"
    end,
    run = function(p)
        local actor = resolve_actor(p)
        if not (has_effect(actor, "effect_mon_xw_chirurgeon_sleeper") and p.effect == "sleep") then
            return false
        end
        ccb.presentation.notice(services.translate(
            "Time passes before you wake up.  You don't know how much.  When you finally do awaken, you're in an unfamiliar part of the forest, and something about you is different."
        ))
        remove_effect(actor, "effect_mon_xw_chirurgeon_sleeper")
        return true
    end,
}

hooks.define {
    id = "xedrawood:wilderness_magic.xw_killed_by_chirurgeons_mutate",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = resolve_actor(p)
        local category_name = services.snippets.native_expand("<random_category>") or ""
        local msg = services.translate("Mutation category is <context_val:dart_mutation_category>.")
            :gsub("<context_val:dart_mutation_category>", category_name)
        services.messages.add(msg, "debug")
        local cat_id = valid_id("mutation_category", category_name)
        if actor and cat_id then
            services.mutations.mutate_category(actor, cat_id, false, true)
        end
        return true
    end,
}

hooks.define {
    id = "xedrawood:wilderness_magic.xw_killed_by_chirurgeons",
    kind = "action",
    params = { actor = "creature?" },
    when = function(p)
        return has_effect(resolve_actor(p), "effect_mon_xw_chirurgeon_tracker")
    end,
    run = function(p)
        local actor = resolve_actor(p)
        if not has_effect(actor, "effect_mon_xw_chirurgeon_tracker") then
            return { prevent_death = false }
        end
        services.characters.prevent_death(actor)
        ccb.presentation.notice(services.translate(
            "You collapse to the ground as darkness creeps in across your vision and the pain grows more and more distant.  The last thing you see are the cloaked forms closing in around you and reaching for you with their clawed hands."
        ))
        for _, vit_name in ipairs({ "redcells", "blood" }) do
            local vg = valid_id("vitamin", vit_name)
            if vg then
                services.needs.set_vitamin(actor, vg, 0)
            end
        end
        local snap = services.characters.snapshot(actor)
        local cur_pain = (snap.ok and snap.value and snap.value.creature and snap.value.creature.pain) or 0
        services.characters.adjust(actor, { pain = math.floor(-cur_pain) })
        for _, eff_name in ipairs({ "bleed", "dazed", "stunned" }) do
            remove_effect(actor, eff_name)
        end
        services.characters.set_hp_group(actor, "ALL_MINOR", 999)
        for _, bp_name in ipairs({ "torso", "head", "arm_l", "arm_r", "leg_l", "leg_r" }) do
            local bp_id = valid_id("body_part", bp_name)
            if bp_id then
                local hr = services.characters.hp(actor, bp_id)
                local cur_hp = (hr.ok and hr.value) or 0
                services.characters.set_hp(actor, bp_id, math.max(cur_hp, 15), true)
            end
        end
        local pos = creature_pos(actor)
        local teleport_pos = nil
        if pos then
            local tgt = services.overmap.find_target(
                pos:project_to("omt"),
                { terrain = "forest_thick" },
                { z = 0, search_range = 250, min_distance = 45, random = true }
            )
            if tgt then
                teleport_pos = tgt:project_to("ms")
            end
        end
        add_effect(actor, "effect_mon_xw_chirurgeon_sleeper", 28800)
        local iterations = services.random.native_int(0, 3) + 1
        local iter_msg = services.translate("You will gain <context_val:chirurgeons_iterations> mutations.")
            :gsub("<context_val:chirurgeons_iterations>", tostring(iterations))
        services.messages.add(iter_msg, "debug")
        if teleport_pos then
            services.relocation.teleport_character(actor, teleport_pos)
        end
        for _ = 1, iterations do
            hooks.call("xedrawood:wilderness_magic.xw_killed_by_chirurgeons_mutate", { actor = actor })
        end
        local nr = services.needs.get(actor)
        local cur_sleepiness = (nr.ok and nr.value and nr.value.sleepiness) or 0
        services.needs.set(actor, { sleepiness = math.floor(cur_sleepiness + 250 + 0.5) })
        add_effect(actor, "sleep", 21600)
        return { prevent_death = true }
    end,
}

hooks.define {
    id = "xedrawood:wilderness_magic.randenc",
    kind = "action",
    params = {
        actor = "creature?",
        omt = "string?",
        map_update = "string?",
        map_removal = "string?",
        chance = "number?",
        days_till_spawn = "number?",
        condition_ok = "boolean?",
    },
    when = function(p)
        return can_start_randenc_base(resolve_actor(p), p)
    end,
    run = function(p)
        local actor = resolve_actor(p)
        if can_start_randenc_base(actor, p) and services.random.native_probability(1, p.chance) then
            services.messages.add(services.translate("XedraWood random encounter has met its conditions."), "debug")
            local pos = creature_pos(actor)
            if pos then
                local tgt = services.overmap.find_target(
                    pos:project_to("omt"),
                    { terrain = p.omt },
                    { search_range = 30, min_distance = 3, random = true }
                )
                if tgt then
                    services.variables.set_global("XedraWood_randenc_loc", tgt:project_to("ms"))
                end
            end
            run_mapgen_update(global_tripoint("XedraWood_randenc_loc"), p.map_update, p.omt)
            services.variables.set(actor, "timer_XedraWood_RandEnc", services.turn())
            services.variables.set_global("XedraWood_RandEnc", 1)
            services.variables.set_global("XedraWood_random_encounter_omt", p.omt)
            services.variables.set_global("XedraWood_random_encounter_map_remove", p.map_removal)
            return true
        end
        services.messages.add(services.translate("XedraWood random encounter has not met its conditions."), "debug")
        return false
    end,
}

hooks.define {
    id = "xedrawood:wilderness_magic.randenc_remove",
    kind = "action",
    params = { actor = "creature?" },
    when = function(p)
        return can_remove_randenc(resolve_actor(p))
    end,
    run = function(p)
        local actor = resolve_actor(p)
        if not can_remove_randenc(actor) then
            return false
        end
        run_mapgen_update(
            global_tripoint("XedraWood_randenc_loc"),
            global_str("XedraWood_random_encounter_map_remove"),
            global_str("XedraWood_random_encounter_omt")
        )
        services.variables.set_global("XedraWood_RandEnc", 0)
        return true
    end,
}

hooks.define {
    id = "xedrawood:wilderness_magic.lizardfolk_hunting_party_swamp_randenc",
    kind = "action",
    params = { actor = "creature?" },
    when = function()
        return global_num("XedraWood_RandEnc") ~= 1
    end,
    run = function(p)
        if global_num("XedraWood_RandEnc") == 1 then
            return false
        end
        services.messages.add(services.translate("lizardfolk encounter has triggered!"), "debug")
        hooks.call("xedrawood:wilderness_magic.randenc", {
            actor = resolve_actor(p),
            omt = "forest_water",
            map_update = "nest_RandEnc_lizardfolk_hunting_party_add",
            map_removal = "nest_RandEnc_lizardfolk_hunting_party_remove",
            chance = 1,
            days_till_spawn = 0,
            condition_ok = (services.time_snapshot().season_id ~= "winter"),
        })
        return true
    end,
}

hooks.every {
    id = "xedrawood:wilderness_magic.lizardfolk_have_no_hair_global_npcs",
    scope = "world",
    interval = 60,
    start_key = "eoc_glob_started:EOC_XEDRAWOOD_LIZARDFOLK_HAVE_NO_HAIR_GLOBAL_NPCS",
    deact_key = "eoc_deact:EOC_XEDRAWOOD_LIZARDFOLK_HAVE_NO_HAIR_GLOBAL_NPCS",
}

hooks.every {
    id = "xedrawood:wilderness_magic.hollow_ones_reset_relations",
    scope = "world",
    interval = function()
        return services.random.native_int(86400, 172800)
    end,
    start_key = "eoc_glob_started:EOC_XEDRAWOOD_HOLLOW_ONES_RESET_RELATIONS",
    deact_key = "eoc_deact:EOC_XEDRAWOOD_HOLLOW_ONES_RESET_RELATIONS",
}

hooks.every {
    id = "xedrawood:wilderness_magic.swamp_travel_ghost_light_spawn",
    scope = "world",
    interval = function()
        return services.random.native_int(900, 10800)
    end,
    start_key = "eoc_glob_started:EOC_SWAMP_TRAVEL_GHOST_LIGHT_SPAWN",
    deact_key = "eoc_deact:EOC_SWAMP_TRAVEL_GHOST_LIGHT_SPAWN",
}

hooks.every {
    id = "xedrawood:wilderness_magic.randenc_remove",
    scope = "world",
    interval = 200,
    start_key = "eoc_glob_started:EOC_XedraWood_RandEnc_remove",
    deact_key = "eoc_deact:EOC_XedraWood_RandEnc_remove",
}

hooks.every {
    id = "xedrawood:wilderness_magic.lizardfolk_hunting_party_swamp_randenc",
    scope = "world",
    interval = 21600,
    start_key = "eoc_glob_started:EOC_XEDRAWOOD_LIZARDFOLK_HUNTING_PARTY_SWAMP_RANDENC",
    deact_key = "eoc_deact:EOC_XEDRAWOOD_LIZARDFOLK_HUNTING_PARTY_SWAMP_RANDENC",
}

local function event_actor(payload)
    local actors = (payload and payload.actors) or {}
    return actors.speaker
        or actors.avatar_id
        or actors.character
        or actors.attacker
        or actors.killer
        or actors.npc
        or avatar_or_nil()
end

ccb.runtime.handler("xedrawood_avatar_enters_omt", function(payload)
    local actor = event_actor(payload)
    hooks.call("xedrawood:wilderness_magic.xw_chirurgeons_attack", { actor = actor })
    hooks.call("xedrawood:wilderness_magic.very_rare_ghosts_spawn_on_roads", { actor = actor })
    hooks.call("xedrawood:wilderness_magic.forest_traverse_the_wilds_remover", { actor = actor })
end)
ccb.runtime.on("game:avatar_enters_omt", "xedrawood_avatar_enters_omt")

ccb.runtime.handler("xedrawood_avatar_moves", function(payload)
    hooks.call("xedrawood:wilderness_magic.forest_traverse_the_wilds_remover_indoors", {
        actor = event_actor(payload),
    })
end)
ccb.runtime.on("game:avatar_moves", "xedrawood_avatar_moves")

ccb.runtime.handler("xedrawood_character_loses_effect", function(payload)
    local data = (payload and payload.data) or {}
    hooks.call("xedrawood:wilderness_magic.xw_killed_by_chirurgeons_awaken", {
        actor = event_actor(payload),
        effect = data.effect,
    })
end)
ccb.runtime.on("game:character_loses_effect", "xedrawood_character_loses_effect")

ccb.runtime.handler("xedrawood_opens_spellbook", function(payload)
    hooks.call("xedrawood:wilderness_magic.the_wise_no_staff_harder_sorcery", {
        actor = event_actor(payload),
    })
end)
ccb.runtime.on("game:opens_spellbook", "xedrawood_opens_spellbook")

ccb.runtime.handler("xedrawood_spellcasting_finish", function(payload)
    local actor = event_actor(payload)
    local data = (payload and payload.data) or {}
    hooks.call("xedrawood:wilderness_magic.sorcery_xp_gain", {
        actor = actor,
        school = data.school,
        difficulty = data.difficulty,
        success = data.success,
    })
    hooks.call("xedrawood:wilderness_magic.weariness_cost", {
        actor = actor,
        school = data.school,
        spell = data.spell,
        difficulty = data.difficulty,
        success = data.success,
    })
end)
ccb.runtime.on("game:spellcasting_finish", "xedrawood_spellcasting_finish")

ccb.runtime.handler("xedrawood_on_avatar_fatal", function(payload)
    local actor = (payload and payload.character) or avatar_or_nil()
    local res = hooks.call("xedrawood:wilderness_magic.xw_killed_by_chirurgeons", { actor = actor })
    if type(res) == "table" and res.prevent_death == true then
        return false
    end
    return true
end)
ccb.runtime.hook("on_avatar_fatal", "xedrawood_on_avatar_fatal")

ccb.runtime.handler("w16b_xedrawood_on_bionic_activated", function(payload)
    local bid = payload and payload.bionic and payload.bionic.value
    if not bid then
        return
    end
    local ch = payload.character
    if bid == "mountain_tattoo_two" then
        hooks.call("xedrawood:wilderness_magic.mountain_two_on", { actor = ch })
    elseif bid == "mountain_tattoo_six" then
        hooks.call("xedrawood:wilderness_magic.mountain_six_on", { actor = ch })
    end
end)
ccb.runtime.hook("on_bionic_activated", "w16b_xedrawood_on_bionic_activated")

ccb.runtime.handler("w16b_xedrawood_on_bionic_deactivated", function(payload)
    local bid = payload and payload.bionic and payload.bionic.value
    if not bid then
        return
    end
    local ch = payload.character
    if bid == "mountain_tattoo_two" then
        hooks.call("xedrawood:wilderness_magic.mountain_two_off", { actor = ch })
    elseif bid == "mountain_tattoo_six" then
        hooks.call("xedrawood:wilderness_magic.mountain_six_off", { actor = ch })
    end
end)
ccb.runtime.hook("on_bionic_deactivated", "w16b_xedrawood_on_bionic_deactivated")

ccb.runtime.handler("prof_profession_pattern_tattoo_mountain", function(payload)
    hooks.call("xedrawood:wilderness_magic.profession_pattern_tattoo_mountain", {
        actor = payload and payload.character or nil,
    })
end)
