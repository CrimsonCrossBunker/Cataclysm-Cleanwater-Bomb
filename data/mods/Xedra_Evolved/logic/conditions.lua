local ccb = require("ccb")
local hooks = require("ccb_hooks")
local weather_glamour = require("logic.shared.weather_glamour")
local core = require("logic.shared.core")
local services = ccb.services

local ARVORE_FOREST_EXACT = {
    "forest", "forest_thick",
    "arvore_genius_loci_NW", "arvore_genius_loci_NE",
    "arvore_genius_loci_SW", "arvore_genius_loci_SE",
}

local GREAT_TREE_NEAR = {
    "great_tree_z0_nw", "great_tree_z0_se", "great_tree_z1_nw", "great_tree_z1_se",
    "great_tree_z2_nw", "great_tree_z2_se", "great_tree_z3_06", "great_tree_z3_11",
    "great_tree_z4_06", "great_tree_z4_11", "great_tree_z5_06", "great_tree_z5_11",
    "great_tree_z6_nw", "great_tree_z6_se", "great_tree_z6_n2", "great_tree_z7_nw",
    "great_tree_z7_se", "great_tree_crown_06", "great_tree_crown_11",
    "great_tree_crown_top_01", "great_tree_crown_top_04",
    "great_tree_roots", "great_tree_roots_se", "great_tree_roots_nw",
}

local IERDE_EXCLUDED_TERRAIN = {
    t_vitrified_sand = true, t_pit_corpsed = true, t_fungus = true,
    t_glassed_sand = true, t_rubber_mulch = true, t_swater_surf = true, t_woodchips = true,
}

local WATER_TERRAIN = {
    t_water_dp = true, t_water_sh = true, t_swater_dp = true, t_swater_dp_underground = true,
    t_water_dp_underground = true, t_water_hot = true, t_water_murky = true,
    t_water_sh_underground = true, t_swater_sh_underground = true, t_swater_sh = true,
    t_water_moving_dp = true, t_water_moving_dp_underground = true, t_water_sh_murky_underground = true,
}

local VAST_WATER_OM_NEAR = {
    "generic_river_bank", "generic_river", "river_center", "river",
    "river_c_not_ne", "river_c_not_nw", "river_c_not_se", "river_c_not_sw",
    "lake_shore", "lake_surface", "ocean", "ocean_shore", "ocean_surface",
    "ocean_bed", "ocean_water_cube",
}

local UNDINE_EXACT_WATER_OM = {
    "fishing_pond_0_0", "fishing_pond_1_0", "fishing_pond_0_1", "fishing_pond_1_1",
    "forest_water", "undine_genius_loci_NW", "undine_genius_loci_NE",
    "undine_genius_loci_SW", "undine_genius_loci_SE",
}

local HOLY_PLACE_OM = {
    "church_1", "church_2ndfloor_1", "church_3rdfloor_1", "church_roof_1",
    "rural_church_parking", "rural_church", "rural_church_basement",
    "rural_church_steeple", "rural_church_steeple_roof",
    "cathedral_7_NW", "cathedral_7_NE", "cathedral_6_NW", "cathedral_6_NE",
    "cathedral_5_NW", "cathedral_5_NE", "cathedral_4_NW", "cathedral_4_NE",
    "cathedral_3_NW", "cathedral_3_NE", "cathedral_3_SW", "cathedral_3_SE",
    "cathedral_2_NW", "cathedral_2_NE", "cathedral_2_SW", "cathedral_2_SE",
    "cathedral_1_NW", "cathedral_1_NE", "cathedral_1_SW", "cathedral_1_SE",
    "cathedral_b_NW", "cathedral_b_NE", "cathedral_b_SW", "cathedral_b_SE",
    "synagogue", "synagogue_roof", "synagogue_upper_roof",
}

local BURN_PARTS = { "arm_l", "arm_r", "leg_l", "leg_r", "torso", "head" }

local MIGRATED_SPELLS = {
    "summon_battery_gun", "summon_ray_gun", "summon_death_ray", "summon_mace_magic",
    "summon_bio_launcher", "summon_bio_warhead", "summon_rip_ticket", "summon_helmet_inventor",
    "summon_ion_gun", "spark_of_inspiration", "research_dreamdross", "forge_dreamdross",
}

local function any_om_at(actor, list)
    for _, loc in ipairs(list) do
        if core.at_om_location(actor, loc) then
            return true
        end
    end
    return false
end

local function any_om_near(actor, list, radius)
    for _, loc in ipairs(list) do
        if core.near_om_loc(actor, loc, radius) then
            return true
        end
    end
    return false
end

local function remove_burn_effect(actor, eff_id, clear_msg)
    local has_any = false
    for _, bp in ipairs(BURN_PARTS) do
        if core.effect_intensity(actor, eff_id, bp) >= 1 then
            has_any = true
            break
        end
    end
    if not has_any then
        return false
    end
    for _, bp in ipairs(BURN_PARTS) do
        core.remove_effect(actor, eff_id, bp)
    end
    core.msg(clear_msg, "good", actor)
    return true
end

hooks.define({
    id = "xedra:conditions.decrease_berserker",
    kind = "action",
    params = { actor = "creature?" },
    run = function(_)
        core.set_global("BERSERKER", math.max(0, core.global_num("BERSERKER") - 1))
        return true
    end,
})

hooks.define({
    id = "xedra:paraclesians.check_arvore_in_the_forest",
    kind = "query",
    params = { actor = "creature?" },
    run = function(p)
        return core.var_num(core.resolve_actor(p), "arvore_is_in_forest") == 1
    end,
})

hooks.define({
    id = "xedra:paraclesians.check_arvore_in_the_wild",
    kind = "query",
    params = { actor = "creature?" },
    run = function(p)
        return core.var_num(core.resolve_actor(p), "arvore_is_in_wilderness") == 1
    end,
})

hooks.define({
    id = "xedra:paraclesians.check_arvore_is_in_forest_on_omt_enter_2",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if any_om_at(actor, ARVORE_FOREST_EXACT) or any_om_near(actor, GREAT_TREE_NEAR, 2) then
            core.set_var(actor, "arvore_is_in_forest", 1)
            return true
        end
        core.set_var(actor, "arvore_is_in_forest", 0)
        return false
    end,
})

hooks.define({
    id = "xedra:paraclesians.check_arvore_is_in_forest_on_omt_enter",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.has_any_trait(actor, { "ARVORE", "FALSE_ARVORE_HATRED", "FAE_ENMITY", "BLOODTHORNE_DRUID_SYMBIOTIC_PLANT" }) then
            hooks.call("xedra:paraclesians.check_arvore_is_in_forest_on_omt_enter_2", { actor = actor })
            return true
        end
        return false
    end,
})

hooks.define({
    id = "xedra:paraclesians.check_arvore_on_natural_terrain",
    kind = "query",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        local tid = core.char_terrain_id(actor)
        return core.char_terrain_has_flag(actor, "SHRUB")
            or core.char_terrain_has_flag(actor, "DIGGABLE")
            or core.char_terrain_has_flag(actor, "YOUNG")
            or tid == "t_barkfloor" or tid == "t_barkfloor_noroof"
    end,
})

hooks.define({
    id = "xedra:conditions.homullus_in_civilization_checker_condition",
    kind = "query",
    params = { actor = "creature?" },
    run = function(p)
        return core.var_num(core.resolve_actor(p), "homullus_is_in_civilization") == 1
    end,
})

hooks.define({
    id = "xedra:conditions.check_homullus_in_civilization_on_omt_enter_2",
    kind = "action",
    params = { actor = "creature?", check_loc = "tripoint?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        local check_loc = type(p) == "table" and p.check_loc or nil
        local ok = hooks.query("xedra:paraclesians.homullus_near_faction", { actor = actor })
            or core.near_om_loc(actor, "FACTION_CAMP_ANY", 2)
            or (check_loc ~= nil and services.overmap.is_in_city(check_loc) == true)
        if ok then
            core.set_var(actor, "homullus_is_in_civilization", 1)
            return true
        end
        core.set_var(actor, "homullus_is_in_civilization", 0)
        return false
    end,
})

hooks.define({
    id = "xedra:conditions.check_homullus_in_civilization_on_omt_enter",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.has_trait_bool(actor, "HOMULLUS") then
            hooks.call("xedra:conditions.check_homullus_in_civilization_on_omt_enter_2", {
                actor = actor,
                check_loc = core.find_location(actor),
            })
            return true
        end
        return false
    end,
})

hooks.define({
    id = "xedra:conditions.check_homullus_near_faction_on_omt_enter",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.has_trait_bool(actor, "HOMULLUS")
            and hooks.query("xedra:paraclesians.homullus_near_faction", { actor = actor })
        then
            core.set_var(actor, "homullus_is_near_faction", 1)
            return true
        end
        core.set_var(actor, "homullus_is_near_faction", 0)
        return false
    end,
})

hooks.define({
    id = "xedra:conditions.check_ierde_on_natural_earth_or_underground",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.creature_z(actor) <= -1 then
            return true
        end
        local tid = core.char_terrain_id(actor)
        if (core.char_terrain_has_flag(actor, "DIGGABLE") or tid == "t_rock_floor" or tid == "t_rock_floor_no_roof")
            and not (tid and IERDE_EXCLUDED_TERRAIN[tid])
        then
            return true
        end
        return false
    end,
})

hooks.define({
    id = "xedra:paraclesians.check_undine_in_water",
    kind = "query",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if actor and services.characters.is_underwater(actor).value == true then
            return true
        end
        local tid = core.char_terrain_id(actor)
        return tid ~= nil and WATER_TERRAIN[tid] == true
    end,
})

hooks.define({
    id = "xedra:paraclesians.check_undine_near_water_on_omt_enter_2",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if any_om_near(actor, VAST_WATER_OM_NEAR, 1)
            or core.near_om_loc(actor, "pond_field", 1)
            or any_om_at(actor, UNDINE_EXACT_WATER_OM)
        then
            core.set_var(actor, "undine_is_connected_to_waters", 1)
            return true
        end
        core.set_var(actor, "undine_is_connected_to_waters", 0)
        return false
    end,
})

hooks.define({
    id = "xedra:paraclesians.check_undine_near_water_on_omt_enter",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.has_trait_bool(actor, "UNDINE") then
            hooks.call("xedra:paraclesians.check_undine_near_water_on_omt_enter_2", { actor = actor })
            return true
        end
        return false
    end,
})

hooks.define({
    id = "xedra:conditions.sky_island_on_the_island",
    kind = "action",
    params = { actor = "creature?" },
    run = function(_)
        return false
    end,
})

hooks.define({
    id = "xedra:conditions.sunrise_morale_overrides",
    kind = "query",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not core.has_any_trait(actor, { "VAMPIRE", "LILIN_TRAITS", "DHAMPIR_WEAKNESS_SUN_SENSITIVITY", "CHANGELING_COURT_WINTER" }) then
            core.msg("You are ineligible for sunrises.", "debug", actor)
            return true
        end
        return false
    end,
})

hooks.define({
    id = "xedra:conditions.sunset_morale_overrides",
    kind = "query",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not core.has_any_trait(actor, { "VAMPIRE", "LILIN_TRAITS" }) then
            core.msg("You are ineligible for sunrises.", "debug", actor)
            return true
        end
        return false
    end,
})

hooks.define({
    id = "xedra:conditions.gracken_convert_rads_to_calories",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not core.has_trait_bool(actor, "RADIOTROPHIC") then
            return core.deact_char(actor, "eoc_deact:EOC_GRACKEN_CONVERT_RADS_TO_CALORIES")
        end
        local rad = core.char_val_extra(actor, "rad")
        if rad >= 100 then
            core.adjust_calories(actor, 3, "+=", false)
            core.set_char_val_extra(actor, "rad", 1, "-=")
        end
        local rad2 = core.char_val_extra(actor, "rad")
        if rad2 < 100 and rad2 > 0 then
            core.adjust_calories(actor, 2, "+=", false)
            core.set_char_val_extra(actor, "rad", 1, "-=")
        end
        return true
    end,
})

hooks.define({
    id = "xedra:conditions.holy_burn_check_remove",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        return remove_burn_effect(
            core.resolve_actor(p),
            "effect_holy_place_burn",
            "You are now far enough from the holy place.  You no longer feel like you're burning up."
        )
    end,
})

hooks.define({
    id = "xedra:conditions.holy_burn_check_2",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if any_om_near(actor, HOLY_PLACE_OM, 1) then
            for _, bp in ipairs(BURN_PARTS) do
                core.add_effect(actor, "effect_holy_place_burn", 100, bp)
            end
            core.msg("You are too close to a holy place!  You must flee its proximity immediately or you will die!", "bad", actor)
            return true
        end
        hooks.call("xedra:conditions.holy_burn_check_remove", { actor = actor })
        return false
    end,
})

hooks.define({
    id = "xedra:conditions.holy_burn_check",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.has_trait_bool(actor, "VAMPIRE_WEAKNESS_HOLY_BURN") then
            hooks.call("xedra:conditions.holy_burn_check_2", { actor = actor })
            return true
        end
        return false
    end,
})

hooks.define({
    id = "xedra:conditions.vast_water_check_remove",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        return remove_burn_effect(
            core.resolve_actor(p),
            "effect_vast_water_burn",
            "You are now far enough from the vast water.  You no longer feel like you're melting."
        )
    end,
})

hooks.define({
    id = "xedra:conditions.vast_water_burn_check_2",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if any_om_near(actor, VAST_WATER_OM_NEAR, 1) then
            for _, bp in ipairs(BURN_PARTS) do
                core.add_effect(actor, "effect_vast_water_burn", 100, bp)
            end
            core.msg("You are too close to a vast body of water!  You must flee its proximity immediately or you will die!", "bad", actor)
            return true
        end
        hooks.call("xedra:conditions.vast_water_check_remove", { actor = actor })
        return false
    end,
})

hooks.define({
    id = "xedra:conditions.vast_water_burn_check",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.has_trait_bool(actor, "VAMPIRE_WEAKNESS_VAST_WATER_BURN") then
            hooks.call("xedra:conditions.vast_water_burn_check_2", { actor = actor })
            return true
        end
        return false
    end,
})

hooks.define({
    id = "xedra:conditions.hunter_doctor_give_cure",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        core.spawn_item(core.resolve_actor(p), "blood_treatment", 3, false, false, "bottle_plastic")
        return true
    end,
})

hooks.define({
    id = "xedra:conditions.mentor_vanish",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.has_trait_bool(actor, "MENTOR_PEACE") then
            if actor then
                services.characters.die(actor, { remove_corpse = true, suppress_message = true })
            end
            core.msg("%1$s vanishes in a fine mist.", "neutral", actor)
            return true
        end
        core.msg("You're not a mentor, so you're not supposed to see this.  Please open a GitHub bug report.", "popup", actor)
        return false
    end,
})

hooks.define({
    id = "xedra:conditions.migrate_spell",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        for _, spell_id in ipairs(MIGRATED_SPELLS) do
            local sg = core.safe_id("spell", spell_id)
            if actor and sg then
                services.spells.set_level(actor, sg, -1)
            end
        end
        return true
    end,
})
