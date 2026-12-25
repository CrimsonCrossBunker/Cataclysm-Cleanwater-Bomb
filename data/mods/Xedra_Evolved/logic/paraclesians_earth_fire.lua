local ccb = require("ccb")
local hooks = require("ccb_hooks")
local core = require("logic.shared.core")
local formulas = require("logic.shared.formulas")

local services = ccb.services

local LIVING_EARTH_ALLOW = { t_rock_floor = true, t_railroad_rubble = true, t_dirt_underground = true }
local LIVING_EARTH_BLOCK = {
    t_grass_alien = true, t_vitrified_sand = true, t_pit_corpsed = true, t_fungus = true,
    t_glassed_sand = true, t_rubber_mulch = true, t_swater_surf = true, t_woodchips = true,
}

local FACTION_LOCS = {
    { "evac_center_13", 3 }, { "evac_center_18", 6 }, { "isolated_road_field_0", 2 },
    { "horse_farm_isherwood_9", 3 }, { "farm_isherwood_2", 3 }, { "dairy_farm_isherwood_SW", 3 },
    { "lumbermill_0_0_ocu", 1 }, { "ranch_camp_41", 6 }, { "godco_5", 3 },
    { "smallscrapyard_ocu", 1 }, { "robofachq_surface_entrance", 4 },
}

local function on_living_earth(actor)
    if not actor then
        return false
    end
    local tr = core.char_terrain_id(actor)
    return (core.char_terrain_has_flag(actor, "DIGGABLE") or LIVING_EARTH_ALLOW[tr] == true)
        and not LIVING_EARTH_BLOCK[tr]
end

local function in_deep_tunnel(actor)
    return actor ~= nil and LIVING_EARTH_ALLOW[core.char_terrain_id(actor)] == true and core.creature_z(actor) <= -2
end

local function can_entrap_stone(actor)
    if not actor then
        return false
    end
    local tr = core.char_terrain_id(actor)
    return core.char_terrain_has_flag(actor, "DIGGABLE") or LIVING_EARTH_ALLOW[tr] == true
end

local function homullus_near_any_faction(actor)
    if not actor then
        return false
    end
    for _, loc in ipairs(FACTION_LOCS) do
        if core.near_om_loc(actor, loc[1], loc[2]) then
            return true
        end
    end
    return false
end

local function homullus_in_civ(actor)
    return hooks.query("xedra:conditions.homullus_in_civilization_checker_condition", { actor = actor }) == true
end

local function can_all_roads_translocate(actor)
    local cs = actor and core.creature_snap(actor) or nil
    return cs ~= nil and cs.outside == true and core.at_om_location(actor, "road") and core.char_terrain_has_flag(actor, "ROAD")
end

local function has_doll_anger_mien(actor)
    return actor ~= nil
        and core.has_trait_bool(actor, "HOMULLUS_DOLL_FORM_ANGER_RELATIONS")
        and core.has_trait_bool(actor, "HOMULLUS_DOLL_FORM_TRAITS")
end

local function can_invisible_to_humans(actor)
    if not actor then
        return false
    end
    return core.is_npc(actor)
        or core.has_species(actor, "FERAL")
        or (not core.has_species(actor, "ZOMBIE") and core.has_species(actor, "HUMAN"))
end

local function is_salamander_in_fire_field(actor)
    return core.char_in_field(actor, "fd_hot_air1") or core.char_in_field(actor, "fd_hot_air2")
        or core.char_in_field(actor, "fd_hot_air3") or core.char_in_field(actor, "fd_hot_air4")
        or core.char_in_field(actor, "fd_fire")
end

local function can_salamander_fire_check(actor)
    return actor ~= nil and not (core.has_effect(actor, "sleep") and core.var_num(actor, "salamander_near_fire") == 0)
end

-- Table-driven conditional spells, simple guarded hooks, water recipes, and reveal maps

for _, spec in ipairs({
    {
        id = "xedra:paraclesians.ierde_goblin_fruit",
        cond = on_living_earth,
        ok = function(a) core.spawn_item(a, "spell_spawned_goblin_fruit_ierde", 1, true, false, nil) end,
        msg = "You must be on living earth or stone to call forth a goblin fruit.", kind = "bad",
    },
    {
        id = "xedra:paraclesians.ierde_iron_armor_spell",
        cond = on_living_earth,
        ok = function(a) core.cast_spell(a, "ierde_iron_armor_spell_real", false, { hit_self = true }) end,
        msg = "You must be on living earth or stone to infuse yourself with iron.", kind = "bad",
    },
    {
        id = "xedra:paraclesians.ierde_tunnel_attunement_check",
        cond = in_deep_tunnel,
        ok = function(a) core.cast_spell(a, "ierde_tunnel_translocation_attune_real", false, { targeted = true }) end,
        msg = "You must be deep underground on and on the living earth  to cast this spell.", kind = "mixed",
    },
    {
        id = "xedra:paraclesians.ierde_tunnel_translocate_check",
        cond = in_deep_tunnel,
        ok = function(a) core.cast_spell(a, "paraclesian_translocate", false) end,
        msg = "You must be standing deep underground and on the living earth to translocate.", kind = "mixed",
    },
    {
        id = "xedra:paraclesians.homullus_all_roads_attunement_check",
        cond = function(a)
            return hooks.query("xedra:paraclesians.homullus_near_faction", { actor = a }) == true
                or core.chars_nearby(a, 50, "any") >= 15
        end,
        ok = function(a) core.cast_spell(a, "homullus_civilization_translocate_attune_real", false, { targeted = true }) end,
        msg = "You must be within one of the remaining bastions of civilization to cast this spell.", kind = "mixed",
    },
    {
        id = "xedra:paraclesians.homullus_all_roads_translocate_check",
        cond = can_all_roads_translocate,
        ok = function(a) core.cast_spell(a, "paraclesian_translocate", false) end,
        msg = "You must be standing on a road to cast this spell.", kind = "mixed",
    },
    {
        id = "xedra:paraclesians.homullus_goblin_fruit",
        cond = homullus_in_civ,
        ok = function(a) core.spawn_item(a, "spell_spawned_goblin_fruit_homullus", 1, true, false, nil) end,
        msg = "You must be in the remnants of civilization to call forth a goblin fruit.", kind = "bad",
    },
}) do
    hooks.define({
        id = spec.id,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            local actor = core.resolve_actor(p)
            if not actor then
                return false
            end
            if spec.cond(actor) then
                spec.ok(actor)
                return true
            end
            core.msg(spec.msg, spec.kind, actor)
            return false
        end,
    })
end

for _, row in ipairs({
    {
        id = "xedra:paraclesians.ierde_body_of_adamant_limb_healer",
        params = { actor = "creature?" },
        guard = function(a) return core.has_trait_bool(a, "IERDE_NO_BROKEN_BONES") end,
        fn = function(a)
            for _, bp in ipairs({ "arm_r", "arm_l", "leg_r", "leg_l" }) do
                if core.char_hp(a, bp, false) == 0 then
                    core.set_char_hp(a, bp, 1, "+=")
                end
            end
            return true
        end,
    },
    {
        id = "xedra:paraclesians.ierde_detect_nearby_monsters_check",
        params = { actor = "creature?" },
        guard = function(a)
            if not core.has_effect(a, "effect_ierde_sense_nearby_monsters") then
                return false
            end
            local tr = core.char_terrain_id(a)
            return core.creature_z(a) >= 1
                or (not core.char_terrain_has_flag(a, "DIGGABLE") and tr ~= "t_rock_floor" and tr ~= "t_rock_floor_no_roof")
                or LIVING_EARTH_BLOCK[tr] == true
        end,
        fn = function(a) core.deactivate_trait(a, "IERDE_DETECT_NEARBY_MONSTERS_EARTH"); return true end,
    },
    {
        id = "xedra:paraclesians.ierde_earthen_shield_reducer",
        params = { actor = "creature?" },
        fn = function(a)
            local lvl = core.var_num(a, "earthen_shield_protection_level")
            if lvl >= 1 then
                core.set_var(a, "earthen_shield_protection_level", lvl - 1)
                return true
            end
            core.remove_effect(a, "effect_ierde_earthen_shield")
            return false
        end,
    },
    {
        id = "xedra:paraclesians.ierde_sleep_in_earth_remover",
        params = { actor = "creature?" },
        guard = function(a) return core.creature_z(a) ~= -9 and core.has_trait_bool(a, "IERDE_STONE_SLEEP") end,
        fn = function(a) core.lose_trait(a, "IERDE_STONE_SLEEP"); return true end,
    },
    {
        id = "xedra:paraclesians.salamander_near_fire_check",
        params = { actor = "creature?" },
        guard = can_salamander_fire_check,
        fn = function(a) hooks.call("xedra:paraclesians.salamander_near_fire_check_2", { actor = a }); return true end,
    },
    {
        id = "xedra:paraclesians.salamander_near_fire_check_crafting",
        params = { actor = "creature?", activity = "string?" },
        guard = function(a, p)
            return (p.activity == "ACT_MULTIPLE_CRAFT" or p.activity == "ACT_CRAFT") and core.has_trait_bool(a, "SALAMANDER")
        end,
        fn = function(a) hooks.call("xedra:paraclesians.salamander_near_fire_check", { actor = a }); return true end,
    },
    {
        id = "xedra:paraclesians.salamander_near_fire_check_recurring",
        params = { actor = "creature?" },
        deact_key = "eoc_deact:EOC_SALAMANDER_NEAR_FIRE_CHECK_RECURRING",
        guard = function(a) return core.has_trait_bool(a, "SALAMANDER") end,
        fn = function(a) hooks.call("xedra:paraclesians.salamander_near_fire_check", { actor = a }); return true end,
    },
    {
        id = "xedra:paraclesians.homullus_cut_off_further_homullus_mutations_2",
        params = { actor = "creature?" },
        deact_key = "eoc_deact:EOC_HOMULLUS_CUT_OFF_FURTHER_HOMULLUS_MUTATIONS_2",
        guard = function(a) return core.has_trait_bool(a, "HOMULLUS_NO_DOLL_MUTATIONS") end,
        fn = function(a) core.adjust_vitamin(a, "mutagen_dollkin", 0, "="); return true end,
    },
    {
        id = "xedra:paraclesians.homullus_doll_form_anger_relations_lose",
        params = { actor = "creature?" },
        guard = has_doll_anger_mien,
        fn = function(a)
            core.lose_trait(a, "HOMULLUS_DOLL_FORM_ANGER_RELATIONS")
            core.grant_trait(a, "HOMULLUS_DOLL_FORM_ANGER_RELATIONS_ATTACKER")
            core.schedule(core.rand_int(180, 360), "xedra:paraclesians.homullus_doll_form_anger_relations_regain", { actor = a })
            return true
        end,
    },
    {
        id = "xedra:paraclesians.homullus_doll_form_anger_relations_regain",
        params = { actor = "creature?" },
        fn = function(a)
            if core.has_trait_bool(a, "HOMULLUS_DOLL_FORM_ANGER_RELATIONS_ATTACKER") and core.has_trait_bool(a, "HOMULLUS_DOLL_FORM_TRAITS") then
                core.lose_trait(a, "HOMULLUS_DOLL_FORM_ANGER_RELATIONS_ATTACKER")
                core.grant_trait(a, "HOMULLUS_DOLL_FORM_ANGER_RELATIONS")
                return true
            end
            core.lose_trait(a, "HOMULLUS_DOLL_FORM_ANGER_RELATIONS_ATTACKER")
            return false
        end,
    },
    {
        id = "xedra:paraclesians.homullus_doll_form_movement_counter_zero_checker_2",
        params = { actor = "creature?" },
        guard = function(a)
            return core.var_num(a, "doll_form_movement") == 0 and core.has_trait_bool(a, "HOMULLUS_DOLL_FORM_ANGER_RELATIONS_ATTACKER")
        end,
        fn = function(a) hooks.call("xedra:paraclesians.homullus_doll_form_anger_relations_regain", { actor = a }); return true end,
    },
    {
        id = "xedra:paraclesians.homullus_doll_form_movement_counter_zero_checker",
        params = { actor = "creature?" },
        deact_key = "eoc_deact:EOC_HOMULLUS_DOLL_FORM_MOVEMENT_COUNTER_ZERO_CHECKER",
        guard = function(a) return core.has_trait_bool(a, "HOMULLUS_DOLL_FORM_TRAITS") end,
        fn = function(a) hooks.call("xedra:paraclesians.homullus_doll_form_movement_counter_zero_checker_2", { actor = a }); return true end,
    },
    {
        id = "xedra:paraclesians.homullus_doll_form_movement_increasing",
        params = { actor = "creature?" },
        guard = function(a) return core.has_trait_bool(a, "HOMULLUS_DOLL_FORM_TRAITS") and core.var_num(a, "doll_form_movement") <= 1000 end,
        fn = function(a)
            core.set_var(a, "doll_form_movement", core.var_num(a, "doll_form_movement") + services.random.native_int(0, 10) + 2)
            return true
        end,
    },
    {
        id = "xedra:paraclesians.homullus_doll_form_movement_resetter",
        params = { actor = "creature?" },
        guard = function(a) return core.mons_nearby(a, {}, 45, nil) == 0 end,
        fn = function(a)
            core.set_var(a, "doll_form_movement", 0)
            hooks.call("xedra:paraclesians.homullus_doll_form_anger_relations_regain", { actor = a })
            return true
        end,
    },
    {
        id = "xedra:paraclesians.homullus_doll_form_movement_set_to_zero",
        params = { actor = "creature?" },
        guard = function(a) return core.has_trait_bool(a, "HOMULLUS_DOLL_FORM_TRAITS") end,
        fn = function(a) hooks.call("xedra:paraclesians.homullus_doll_form_movement_resetter", { actor = a }); return true end,
    },
    {
        id = "xedra:paraclesians.homullus_gain_bionic_power_in_cities",
        params = { actor = "creature?" },
        deact_key = "eoc_deact:EOC_HOMULLUS_GAIN_BIONIC_POWER_IN_CITIES",
        guard = function(a) return core.has_any_trait(a, { "HOMULLUS_GAIN_BIONIC_POWER", "HOMULLUS_GAIN_BIONIC_POWER_AND_MANA" }) end,
        fn = function(a)
            core.set_bionic_power(a, 1000000 + (1000000 * core.has_trait(a, "THRESH_HOMULLUS")), "+=")
            return true
        end,
    },
    {
        id = "xedra:paraclesians.homullus_invisible_to_humans",
        params = { actor = "creature?" },
        guard = can_invisible_to_humans,
        fn = function(a)
            local dur = (6000 + (core.spell_level(a, "homullus_invisible_to_humans_spell") * 3000))
                * formulas.scaling_factor(core.stat(a, "intelligence"))
            core.add_effect(a, "telepathic_ignorance", dur)
            return true
        end,
    },
    {
        id = "xedra:paraclesians.homullus_running_give_stamina",
        params = { actor = "creature?", movement_mode = "string?" },
        guard = function(a, p) return core.has_trait_bool(a, "HOMULLUS_THE_HUNTER2") and p.movement_mode == "run" end,
        fn = function(a) core.set_char_val_extra(a, "stamina", services.random.native_float(40, 65), "+="); return true end,
    },
    {
        id = "xedra:paraclesians.homullus_migrate_to_mimimized_mutations",
        params = { actor = "creature?" },
        guard = function(a)
            return core.has_trait_bool(a, "HOMULLUS")
                and not core.has_trait_bool(a, "HOMULLUS_MINIMIZED_MUTATIONS")
                and not core.has_trait_bool(a, "HOMULLUS_EXPANDED_MUTATIONS")
        end,
        fn = function(a) core.grant_trait(a, "HOMULLUS_MINIMIZED_MUTATIONS"); return true end,
    },
}) do
    hooks.define({
        id = row.id,
        kind = "action",
        params = row.params,
        when = (not row.deact_key) and row.guard and function(p)
            local a = core.resolve_actor(p)
            return a ~= nil and row.guard(a, p)
        end or nil,
        run = function(p)
            local a = core.resolve_actor(p)
            if not a or (row.guard and not row.guard(a, p)) then
                return row.deact_key and core.deact_char(a, row.deact_key) or false
            end
            return row.fn(a, p)
        end,
    })
end

for _, spec in ipairs({
    {
        hook = "xedra:paraclesians.salamander_water_to_booze",
        trait = "SALAMANDER_WATER_TO_BOOZE",
        recipe = "mixed_alcohol_strong_from_water",
        msg = "From the fiery depths of your spirit, knowledge of how to turn various other water into strong alcohol fills your mind.",
    },
    {
        hook = "xedra:paraclesians.salamander_water_to_fuel",
        trait = "SALAMANDER_WATER_TO_FUEL",
        recipe = "lamp_oil_from_water",
        msg = "From the fiery depths of your spirit, knowledge of how to turn various other water into lamp oil fills your mind.",
    },
}) do
    hooks.define({
        id = spec.hook,
        kind = "action",
        params = { actor = "creature?", trait = "string?" },
        when = function(p) return p.trait == spec.trait end,
        run = function(p)
            local actor = core.resolve_actor(p)
            if actor and p.trait == spec.trait then
                core.learn_recipe(actor, spec.recipe)
                core.msg(spec.msg, "good", actor)
                return true
            end
            return false
        end,
    })
end

for _, hook_id in ipairs({
    "xedra:paraclesians.homullus_ranged_character_cancel_mien",
    "xedra:paraclesians.melee_character_cancel_toggles",
    "xedra:paraclesians.melee_monster_cancel_toggles",
    "xedra:paraclesians.ranged_monster_cancel_toggles",
}) do
    hooks.define({
        id = hook_id,
        kind = "action",
        params = { actor = "creature?" },
        when = function(p) return has_doll_anger_mien(core.resolve_actor(p)) end,
        run = function(p)
            local actor = core.resolve_actor(p)
            if has_doll_anger_mien(actor) then
                hooks.call("xedra:paraclesians.homullus_doll_form_anger_relations_lose", { actor = actor })
                return true
            end
            return false
        end,
    })
end

-- Ierde spells, reveal map 01..06, and reshape the earth

hooks.define({
    id = "xedra:paraclesians.ierde_earthen_shield_spell",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not actor then
            return false
        end
        if on_living_earth(actor) then
            local sl = core.spell_level(actor, "ierde_earthen_shield_spell")
            local dur = ((sl * 15) + 300) * formulas.scaling_factor(core.stat(actor, "strength"))
            core.add_effect(actor, "effect_ierde_earthen_shield", dur)
            core.set_var(actor, "earthen_shield_protection_level", (sl * services.random.native_float(0.5, 1.5)) + 4)
            return true
        end
        core.msg("You must be on living earth or stone to create the earthen shield.", "bad", actor)
        return false
    end,
})

hooks.define({
    id = "xedra:paraclesians.ierde_entrap_target_in_stone",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    when = function(p) return can_entrap_stone(core.resolve_actor(p)) end,
    run = function(p)
        local victim = core.resolve_actor(p)
        if not can_entrap_stone(victim) then
            return false
        end
        core.cast_spell(victim, "ierde_trap_target_local_terrain_bash", false)
        local pos = core.creature_pos(victim)
        core.transform_pos_radius(pos, 1, "ter_ierde_entrap_target_in_stone")
        core.transform_pos_radius(pos, 0, "ter_ierde_entrap_target_in_stone_ground_zero")
        return true
    end,
})

hooks.define({
    id = "xedra:paraclesians.ierde_no_sleep_meditate",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not actor then
            return false
        end
        local snap = core.char_snap(actor)
        local sleepiness = (snap and snap.needs and snap.needs.sleepiness) or 0
        if (sleepiness + core.char_val_extra(actor, "sleep_deprivation")) >= 0 then
            core.assign_activity(actor, "ACT_IERDE_NO_SLEEP_MEDITATE", 30600)
            return true
        end
        core.msg("You're feeling refreshed and have no need to begin a vigil.", "mixed", actor)
        return false
    end,
})

local REVEAL_MAP_BY_LEVEL = { [0] = "01", [3] = "02", [6] = "03", [9] = "04", [12] = "05", [15] = "06" }

for i = 1, 6 do
    local suf = string.format("%02d", i)
    local item_id = "item_ierde_reveal_earth_map_" .. suf
    local act_hook = "xedra:paraclesians.ierde_reveal_map_item_" .. suf .. "_activate"
    hooks.define({
        id = "xedra:paraclesians.ierde_reveal_map_item_" .. suf,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            local actor = core.resolve_actor(p)
            if not actor then
                return false
            end
            core.run_inv_items(actor, "random", nil, { { id = item_id } }, function(it)
                hooks.call(act_hook, { actor = actor, item = it })
            end)
            return true
        end,
    })
    hooks.define({
        id = act_hook,
        kind = "action",
        params = { actor = "creature?", item = "item?" },
        run = function(p)
            core.activate_item_action(core.resolve_target(p), core.resolve_actor(p), "reveal_map")
            return true
        end,
    })
end

hooks.define({
    id = "xedra:paraclesians.ierde_reveal_map",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not actor then
            return false
        end
        if not on_living_earth(actor) then
            core.msg("Without a direct connection to the living earth, the spell fails.", "neutral", actor)
            return false
        end
        local suf = REVEAL_MAP_BY_LEVEL[core.spell_level(actor, "ierde_reveal_earth_map_spell")]
        if suf then
            local item_id = "item_ierde_reveal_earth_map_" .. suf
            core.spawn_item(actor, item_id, 1, false, false, nil)
            hooks.call("xedra:paraclesians.ierde_reveal_map_item_" .. suf, { actor = actor })
            core.remove_item(actor, item_id)
        end
        return true
    end,
})

local RESHAPE_SPECS = {
    { "xedra:paraclesians.reshape_earth_make_wall", "ierde_reshape_the_earth_walls", 1, label = "Create or Destroy Wall", desc = "Turn a dirt or stone floor into a wall or vice versa." },
    { "xedra:paraclesians.reshape_earth_make_pit", "ierde_reshape_the_earth_pits", 2, label = "Create Pit", desc = "Create a pit." },
    { "xedra:paraclesians.reshape_earth_raise_earth", "ierde_reshape_the_earth_raise", 3, label = "Earthen Stairs Up", desc = "Reshape the dirt or stone into a set of stairs going up." },
    { "xedra:paraclesians.reshape_earth_lower_earth", "ierde_reshape_the_earth_lower", 4, label = "Earthen Stairs Down", desc = "Reshape the dirt or stone into a set of stairs going down." },
    { "xedra:paraclesians.reshape_earth_smooth_stone", "ierde_reshape_the_earth_smooth_stone", 5, label = "Smooth Stone", desc = "Polish and smooth a stone wall into a mirror-like finish." },
    { "xedra:paraclesians.reshape_earth_churn_earth", "ierde_reshape_the_earth_churn_earth", 6, label = "Churn Earth for Planting", desc = "Create furrows in the earth suitable for planting crops" },
    { "xedra:paraclesians.reshape_earth_dirt_to_stone", "ierde_reshape_the_earth_to_stone", 7, label = "Turn Earth to Stone", desc = "Turn dirt and earth into solid rock." },
    { "xedra:paraclesians.reshape_earth_stone_to_dirt", "ierde_reshape_the_stone_to_dirt", 8, label = "Turn Stone to Earth", desc = "Turn solid rock into loose soil or dirt." },
}

local RESHAPE_MENU = {}
for _, spec in ipairs(RESHAPE_SPECS) do
    local hook_id, spell_id, idx, label, desc = spec[1], spec[2], spec[3], spec.label, spec.desc
    local query_id = hook_id .. ".can"
    hooks.define({
        id = query_id,
        kind = "query",
        params = { actor = "creature?" },
        run = function(p) return core.resolve_actor(p) ~= nil end,
    })
    hooks.define({
        id = hook_id,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            local actor = core.resolve_actor(p)
            if not actor then
                return false
            end
            core.cast_spell(actor, spell_id, false, { targeted = true })
            return true
        end,
    })
    RESHAPE_MENU[#RESHAPE_MENU + 1] = {
        index = idx, label = label, description = desc, hotkey = tostring(idx),
        show_disabled = true, query_id = query_id, action_id = hook_id,
    }
end
RESHAPE_MENU[#RESHAPE_MENU + 1] = {
    index = 9, label = "Do nothing", description = "Do nothing.", hotkey = "9",
    show_disabled = true, action_id = nil,
}

hooks.define({
    id = "xedra:paraclesians.reshape_the_earth_selector",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if actor then
            core.run_choice_menu("Select an option", RESHAPE_MENU, actor, nil, nil, { allow_cancel = false })
        end
        return true
    end,
})

-- Salamander fire flight, fire proximity, rebirth in flames

hooks.define({
    id = "xedra:paraclesians.salamander_fire_fly",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not actor then
            return false
        end
        local bonus = (core.spell_count(actor, "SALAMANDER") * 1.6) + (core.skill(actor, "gramarye") * 2.4)
        core.add_effect(actor, "effect_salamander_levitation", 12 + (bonus * services.random.native_float(2, 4)))
        core.add_effect(actor, "effect_salamander_featherfall", 15 + (bonus * 4))
        core.cast_spell(actor, "salamander_fire_fly_real", false, { targeted = true })
        return true
    end,
})

hooks.define({
    id = "xedra:paraclesians.salamander_near_fire_check_3",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not actor then
            return false
        end
        local fire_pos = core.find_location(actor, nil, nil, {
            kind = "field", id = core.safe_id("field", "fd_fire"),
        }, { target_max_radius = 5 })
        core.set_var(actor, "salamander_near_fire", (fire_pos and core.pos_in_field(fire_pos, "fd_fire")) and 1 or 0)
        return true
    end,
})

hooks.define({
    id = "xedra:paraclesians.salamander_near_fire_check_2",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not actor then
            return false
        end
        if is_salamander_in_fire_field(actor) then
            core.set_var(actor, "salamander_near_fire", 1)
            return true
        end
        hooks.call("xedra:paraclesians.salamander_near_fire_check_3", { actor = actor })
        return false
    end,
})

local function run_salamander_rebirth(actor)
    core.notice("As your body takes its final wound, your fae spirit drinks in the heat of the flames and your flesh is renewed.", actor)
    hooks.call("xedra:changeling_folk.perennial_rebirth_heal", { actor = actor })
    services.characters.prevent_death(actor)
    core.adjust_calories(actor, 40000, "+=", false)
end

hooks.define({
    id = "xedra:paraclesians.salamander_reborn_in_flames_cooldown",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if actor and core.has_trait_bool(actor, "SALAMANDER_PREVENT_DEATH")
            and core.char_in_field(actor, "fd_fire")
            and core.has_effect(actor, "effect_salamander_prevented_death")
            and services.random.native_probability(1, 7)
        then
            run_salamander_rebirth(actor)
            return { prevent_death = true }
        end
        return { prevent_death = false }
    end,
})

hooks.define({
    id = "xedra:paraclesians.salamander_reborn_in_flames",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not actor then
            return { prevent_death = false }
        end
        if core.has_trait_bool(actor, "SALAMANDER_PREVENT_DEATH")
            and core.char_in_field(actor, "fd_fire")
            and not core.has_effect(actor, "effect_salamander_prevented_death")
        then
            run_salamander_rebirth(actor)
            core.add_effect(actor, "effect_salamander_prevented_death", 1209600)
            return { prevent_death = true }
        end
        local cd = hooks.call("xedra:paraclesians.salamander_reborn_in_flames_cooldown", { actor = actor })
        return { prevent_death = type(cd) == "table" and cd.prevent_death == true }
    end,
})

-- Homullus faction query, death door, doll movement break, dreamwalker, self-deception

hooks.define({
    id = "xedra:paraclesians.homullus_near_faction",
    kind = "query",
    params = { actor = "creature?" },
    run = function(p) return homullus_near_any_faction(core.resolve_actor(p)) end,
})

hooks.define({
    id = "xedra:paraclesians.homullus_death_door_kill_target",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local target = core.resolve_target(p)
        if not target then
            return false
        end
        core.creature_cast_spell(target, "xedra_self_banish")
        return true
    end,
})

hooks.define({
    id = "xedra:paraclesians.homullus_death_door_rebirth",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not actor or not core.has_trait_bool(actor, "DEATH_IS_BUT_A_DOOR")
            or core.has_effect(actor, "effect_homullus_prevented_death")
        then
            return { prevent_death = false }
        end
        local feral_id = core.safe_id("species", "FERAL")
        local loc = feral_id and core.find_location(actor, nil, nil, { kind = "species", id = feral_id }, {
            target_min_radius = 0, target_max_radius = 30,
        }) or nil
        if not loc then
            loc = core.find_location(actor, nil, nil, { kind = "npc" }, { target_min_radius = 0, target_max_radius = 30 })
        end
        if not loc then
            return { prevent_death = false }
        end
        local at_res = services.creatures.at(loc)
        local victim = at_res and at_res.ok and at_res.value or nil
        if victim then
            hooks.call("xedra:paraclesians.homullus_death_door_kill_target", { actor = actor, target = victim })
        end
        core.adjust_vitamin(actor, "blood", 0, "=")
        services.characters.prevent_death(actor)
        core.set_char_hp(actor, "ALL", 999, "=")
        core.adjust_vitamin(actor, "redcells", 0, "=")
        core.set_pain(actor, 0, "=")
        core.set_char_val_extra(actor, "rad", 0, "=")
        core.clear_fatal_debuffs(actor, false)
        core.add_effect(actor, "effect_homullus_prevented_death", math.max(20160, 1209600 - (15120 * core.sum_traits_cat(actor, "HOMULLUS", "ALL"))))
        core.teleport_actor(actor, loc, { force_safe = true })
        return { prevent_death = true }
    end,
})

hooks.define({
    id = "xedra:paraclesians.homullus_doll_form_movement_break_checker",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        local move = actor and core.var_num(actor, "doll_form_movement") or 0
        if actor and core.has_trait_bool(actor, "HOMULLUS_DOLL_FORM_TRAITS") and move > 0
            and services.random.native_probability(move, 1000)
        then
            core.msg("As you take another step, you notice hostile eyes turn toward you.  They don't see you as just a doll now.", "bad", actor)
            hooks.call("xedra:paraclesians.homullus_doll_form_anger_relations_lose", { actor = actor })
            return true
        end
        return false
    end,
})

hooks.define({
    id = "xedra:paraclesians.homullus_dreamwalker_gain_dreamdross",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not actor then
            return false
        end
        local eligible = core.has_trait_bool(actor, "HOMULLUS_DREAMWALKER")
            or core.has_trait_bool(actor, "CHANGELING_NOBLE_DREAMWALKER")
        local num = 1 + core.has_trait(actor, "THRESH_HOMULLUS") + core.has_trait(actor, "THRESH_FAIR_FOLK_NOBLE")
        if eligible and core.chars_nearby(actor, 30, "any") > 0 and services.random.native_probability(num, 10) then
            core.msg("As you awaken from the remnants of another's dreams, you find scraps of dreamdross next to you.", "neutral", actor)
            core.spawn_item(actor, "scrap_dreamdross", services.random.native_float(1, 4), false, false, nil)
            return true
        end
        return false
    end,
})

hooks.define({
    id = "xedra:paraclesians.homullus_self_deception",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not actor then
            return false
        end
        local lvl = core.spell_level(actor, "homullus_self_deception_spell")
        local scale = formulas.scaling_factor(core.stat(actor, "perception"))
        local bonus = math.floor((5 + lvl) * scale)
        local dur = math.floor((3600 + (lvl * 900)) * scale)
        core.remove_morale(actor, "morale_homullus_self_deception")
        core.add_morale(actor, "morale_homullus_self_deception", bonus, 40, dur, math.floor(dur / 2))
        return true
    end,
})
