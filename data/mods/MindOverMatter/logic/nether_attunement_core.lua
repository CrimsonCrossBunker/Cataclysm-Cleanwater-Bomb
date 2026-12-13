-- Core Nether attunement queries, scaling, location/weather checks, and buildup hooks.

local ccb = require("ccb")
local hooks = require("ccb_hooks")
local helpers = require("logic.shared.helpers")
local psionics = require("logic.shared.psionics")
local services = ccb.services

local NETHER_WEATHER_IDS = {
    distant_portal_storm = true,
    portal_storm = true,
    close_portal_storm = true,
    scarlet_storm_2 = true,
    scarlet_storm_3 = true,
    scarlet_storm_4 = true,
    scarlet_storm_5 = true,
}

local NEAR_NETHER_LOCS = {
    { "unvitrified_farm_0", 2 }, { "unvitrified_farm_1", 2 },
    { "unvitrified_farm_neg_1", 2 }, { "unvitrified_farm_2", 2 },
    { "vitrified_farm_0", 2 }, { "vitrified_farm_1", 2 },
    { "vitrified_farm_neg_1", 2 }, { "vitrified_farm_2", 2 },
    { "microlab_portal_elevator_physics_glass", 2 },
    { "microlab_distorted_hallway", 2 }, { "microlab_distorted", 2 },
    { "microlab_distorted_edge", 2 },
    { "corpse_surface", 0 }, { "corpse_bowels_neck_right", 2 },
    { "corpse_bowels_neck_left", 2 }, { "corpse_bowels_neck_edge_center", 2 },
    { "corpse_bowels_rcorner", 2 }, { "corpse_bowels_lcorner", 2 },
    { "corpse_bowels_empty_edge", 2 }, { "corpse_bowels_mid", 2 },
    { "corpse_tentacle", 2 }, { "corpse_tentacle_entry", 2 },
    { "corpse_tentacle_surface_entry", 0 }, { "corpse_bowels_tentacle_edge", 2 },
    { "corpse_head", 2 }, { "corpse_brain", 2 }, { "corpse_under_brain", 2 },
    { "corpse_head_edge", 2 }, { "corpse_head_fin", 2 },
    { "corpse_head_lcorner", 2 }, { "corpse_head_rcorner", 2 },
    { "corpse_head_neck_l", 2 }, { "corpse_head_neck_r", 2 },
    { "corpse_head_neck_center", 2 }, { "corpse_head_neck_l_decap", 2 },
    { "corpse_head_neck_r_decap", 2 }, { "corpse_head_neck_center_decap", 2 },
    { "nether_crystal_field", 1 },
    { "psi_phavian_lab_blockB1", 2 }, { "psi_phavian_lab_blockD1", 2 },
    { "psi_phavian_lab_blockB3", 2 }, { "psi_phavian_lab_blockD3", 2 },
    { "psi_phavian_lab_block2B1", 2 }, { "psi_phavian_lab_block2D1", 2 },
    { "psi_phavian_lab_block2B3", 2 }, { "psi_phavian_lab_block2D3", 2 },
    { "psi_phavian_lab_block3B1", 2 }, { "psi_phavian_lab_block3D1", 2 },
    { "psi_phavian_lab_block3B3", 2 }, { "psi_phavian_lab_block3D3", 2 },
    { "psi_phavian_lab_block4B1", 2 }, { "psi_phavian_lab_block4D1", 2 },
    { "psi_phavian_lab_block4B3", 2 }, { "psi_phavian_lab_block4D3", 2 },
    { "psi_phavian_lab_block5B1", 2 }, { "psi_phavian_lab_block5D1", 2 },
    { "psi_phavian_lab_block5B3", 2 }, { "psi_phavian_lab_block5D3", 2 },
    { "LIXA_surface_1b_north", 2 }, { "LIXA_roof_1a_north", 2 },
    { "LIXA_stairshaft_1a_north", 2 }, { "LIXA_stairshaft_2a_north", 2 },
    { "LIXA_device_2_north", 2 }, { "LIXA_device_unfolded_noaccess_north", 2 },
    { "LIXA_entry_2_north", 2 }, { "LIXA_road_north", 2 },
    { "LIXA_road_guard_north", 2 },
}

local IN_NETHER_OM_LOCS = {
    { "nether_glass_deep", 2 },
    { "nether_glass", 2 },
    { "void_spider_lair", 2 },
    { "inner_cabins_depths", 2 },
}

local IN_NETHER_DIMENSIONS = {
    string_dimension = true,
    netherum_labyrinth = true,
    netherum_labyrinth2 = true,
}

local ALL_SCHOOL_SET = {}
for i = 1, #psionics.ALL_SCHOOL_TRAITS do
    ALL_SCHOOL_SET[psionics.ALL_SCHOOL_TRAITS[i]] = true
end

local MAIN_NINE_SCHOOLS = {
    "BIOKINETIC", "CLAIRSENTIENT", "ELECTROKINETIC", "PHOTOKINETIC",
    "PYROKINETIC", "TELEKINETIC", "TELEPATH", "TELEPORTER", "VITAKINETIC",
}

local STANDARD_SCALING_TIERS = {
    [0] = 0.75, [15] = 1, [35] = 1.04, [55] = 1.08, [75] = 1.13,
    [95] = 1.19, [115] = 1.26, [135] = 1.35, [155] = 1.45, [175] = 1.6,
    [195] = 1.8, [215] = 2.1, [235] = 3, [245] = 4,
}

local TORRENTIAL_SCALING_TIERS = {
    [0] = 1, [15] = 1.15, [35] = 1.3, [55] = 1.45, [75] = 1.6,
    [95] = 1.8, [115] = 2, [135] = 2.25, [155] = 2.6, [175] = 3,
    [195] = 3.5, [215] = 4, [235] = 4.8, [245] = 6.5,
}

local EXTENDED_SCALING_TIERS = {
    [0] = 0.6, [15] = 0.75, [35] = 0.82, [55] = 0.9, [75] = 0.97,
    [95] = 1.04, [115] = 1.1, [135] = 1.18, [155] = 1.26, [175] = 1.35,
    [195] = 1.45, [215] = 1.6, [235] = 1.8, [245] = 2,
}

hooks.define({
    id = "mom:nether_attunement.caught_in_nether_weather",
    kind = "query",
    params = {},
    run = function(_)
        local cur = services.weather.current()
        local w = cur and cur.weather and cur.weather.value or nil
        return w ~= nil and NETHER_WEATHER_IDS[w] == true
    end,
})

hooks.define({
    id = "mom:nether_attunement.near_nether_related_location",
    kind = "query",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        for i = 1, #NEAR_NETHER_LOCS do
            local entry = NEAR_NETHER_LOCS[i]
            if helpers.near_om_loc(actor, entry[1], entry[2]) then
                return true
            end
        end
        return false
    end,
})

hooks.define({
    id = "mom:nether_attunement.spellcasting_finish_trait_and_school_list",
    kind = "query",
    params = { actor = "creature?", school = "string?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local school = p and p.school or ""
        return helpers.has_any_trait(actor, psionics.ALL_SCHOOL_TRAITS) and ALL_SCHOOL_SET[school] == true
    end,
})

hooks.define({
    id = "mom:nether_attunement.you_are_in_nether_location",
    kind = "query",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        for i = 1, #IN_NETHER_OM_LOCS do
            local e = IN_NETHER_OM_LOCS[i]
            if helpers.near_om_loc(actor, e[1], e[2]) then
                return true
            end
        end
        if helpers.at_om_location(actor, "microlab_portal_elevator_nether_glass") then
            return true
        end
        if IN_NETHER_DIMENSIONS[services.gameplay.environment.dimension()] then
            return true
        end
        local snap = helpers.char_snap(actor)
        local z = (snap and snap.creature and snap.creature.position and snap.creature.position.z) or 0
        local outside = snap and snap.creature and snap.creature.outside == true
        if z == 6 and not outside and helpers.char_terrain_id(actor) == "t_floor_warped" then
            return true
        end
        return helpers.has_trait(actor, "DEFORMED_INTERSTICE")
    end,
})

hooks.define({
    id = "mom:portal_storm.condition_flag_portal_proof",
    kind = "query",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_worn_flag(actor, "PORTAL_PROOF") or helpers.has_flag(actor, "MAGICAL_MIND_PROTECTION") then
            return false
        end
        local max_school = -1
        for i = 1, #MAIN_NINE_SCHOOLS do
            local lvl = helpers.school_level(actor, MAIN_NINE_SCHOOLS[i])
            if lvl > max_school then
                max_school = lvl
            end
        end
        local threshold = (helpers.vitamin(actor, "vitamin_psionic_drain") / 10)
            + (max_school / 3)
            + (helpers.var_num(actor, "awakening_countup") / 3)
        local blocked = helpers.has_effect(actor, "effect_telepathic_psi_armor")
            and helpers.spell_level(actor, "telepathic_shield") >= threshold
        return not blocked
    end,
})

hooks.define({
    id = "mom:nether_attunement.biokin_guided_evolution_nether_attunement_backfire",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local scale = helpers.var_num(actor, "nether_attunement_power_scaling")
        if helpers.has_effect(actor, "effect_biokin_guided_evolution")
           and (100 * (math.max(scale - 1.05, 0) / 2.95)) > helpers.rand_int(0, 100) then
            helpers.add_effect(actor, "effect_biokin_guided_evolution_backfire", 1)
            return true
        end
        return false
    end,
})

local function define_ongoing_attunement_tick(hook_id, effect_id, spell_id)
    hooks.define({
        id = hook_id,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            local actor = helpers.resolve_actor(p)
            if helpers.has_effect(actor, effect_id) then
                helpers.adjust_vitamin(actor, "vitamin_psionic_drain", helpers.rand_int(0, 4), "+=")
                local lvl = helpers.spell_level(actor, spell_id)
                local delay = math.max(1, helpers.rand_int(120 + (lvl * 2), 300 + (lvl * 5)))
                hooks.schedule(delay, hook_id, { actor = actor }, actor and { scope = "character", actor = actor } or nil)
                return true
            end
            return false
        end,
    })
end

define_ongoing_attunement_tick("mom:nether_attunement.biokin_vitaminosis_ongoing_nether_attunement", "effect_biokin_vitaminosis", "biokin_vitaminosis")
define_ongoing_attunement_tick("mom:nether_attunement.vitakin_healing_trance_ongoing_nether_attunement", "effect_vitakin_healing_trance", "vita_healing_trance")

hooks.define({
    id = "mom:nether_attunement.abjuration_stone_effects",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        helpers.cast_spell(helpers.resolve_actor(p), "mom_abjuration_stone_effects", false, nil)
        return true
    end,
})

hooks.define({
    id = "mom:nether_attunement.abjuration_stone_spell_effects",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if actor then
            services.characters.die(actor, { remove_corpse = true, suppress_message = false })
        end
        return true
    end,
})

hooks.define({
    id = "mom:nether_attunement.cascade_stone_effects",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        helpers.add_effect(actor, "effect_mom_cascade_stone", 180 + helpers.rand_int(0, 3600))
        helpers.grant_trait(actor, "PSI_TORRENTIAL_CHANNELING_active")
        return true
    end,
})

hooks.define({
    id = "mom:nether_attunement.cascade_stone_power_boost",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_effect(actor, "effect_mom_cascade_stone") then
            helpers.set_spell_adj(actor, "cost", "", "", "", -0.9, "=")
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:nether_attunement.cascade_stone_wear_off",
    kind = "action",
    params = { actor = "creature?", effect = "string?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if (p and p.effect) == "effect_mom_cascade_stone" then
            helpers.lose_trait(actor, "PSI_TORRENTIAL_CHANNELING_active")
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:nether_attunement.cascade_stone_consequences",
    kind = "action",
    params = { actor = "creature?", school = "string?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if hooks.query("mom:nether_attunement.spellcasting_finish_trait_and_school_list", { actor = actor, school = p and p.school or "" })
           and helpers.has_effect(actor, "effect_mom_cascade_stone") then
            if helpers.rand_int(0, 1) >= 1 then
                helpers.set_char_health(actor, 1, "-=")
            end
            if helpers.rand_int(0, 8) >= 7 then
                local dmg = helpers.safe_id("damage_type", "biological")
                if actor and dmg then
                    services.creatures.damage(actor, dmg, 1, { armor_penetration = 999 })
                end
            end
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:nether_attunement.boost",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_effect(actor, "effect_nether_attunement_power_surge") then
            for i = 1, #MAIN_NINE_SCHOOLS do
                helpers.set_spell_adj(actor, "caster_level", MAIN_NINE_SCHOOLS[i], "", "", 3, "=")
            end
            return true
        end
        return false
    end,
})

local function run_feedback_burn(actor)
    helpers.msg("As you unleash your powers, you feel a burning sensation in your veins!", "bad", actor)
    if actor then
        services.characters.adjust(actor, { pain = math.floor(helpers.rand_int(0, 4) + 1) })
    end
end

hooks.define({
    id = "mom:nether_attunement.feedback_check",
    kind = "action",
    params = { actor = "creature?", school = "string?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if hooks.query("mom:nether_attunement.spellcasting_finish_trait_and_school_list", { actor = actor, school = p and p.school or "" })
           and helpers.has_effect(actor, "effect_nether_attunement_feedback")
           and helpers.prob(helpers.vitamin(actor, "vitamin_psionic_drain"), 250) then
            run_feedback_burn(actor)
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:nether_attunement.feedback_check_concentration",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_effect(actor, "effect_nether_attunement_feedback")
           and helpers.prob(helpers.vitamin(actor, "vitamin_psionic_drain"), 250) then
            helpers.msg("As you concentrate on your powers, you feel a burning sensation in your veins!", "bad", actor)
            if actor then
                services.characters.adjust(actor, { pain = math.floor(helpers.rand_int(0, 4) + 1) })
            end
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:nether_attunement.nether_conduit_value_decreaser",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local cur = helpers.var_num(actor, "nether_conduit_repeated_channeling_value")
        if cur > 0 then
            helpers.set_var(actor, "nether_conduit_repeated_channeling_value", cur - 1)
            return true
        end
        helpers.set_var(actor, "nether_conduit_repeated_channeling_value", 0)
        return false
    end,
})

hooks.define({
    id = "mom:nether_attunement.nether_conduit_value_increaser_2",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local cur = helpers.var_num(actor, "nether_conduit_repeated_channeling_value")
        if cur < 25 then
            helpers.set_var(actor, "nether_conduit_repeated_channeling_value", cur + helpers.rand_float(1, 2.4))
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:nether_attunement.nether_conduit_value_increaser",
    kind = "action",
    params = { actor = "creature?", school = "string?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if hooks.query("mom:nether_attunement.spellcasting_finish_trait_and_school_list", { actor = actor, school = p and p.school or "" }) then
            hooks.call("mom:nether_attunement.nether_conduit_value_increaser_2", { actor = actor })
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:nether_attunement.perk_burning_bright_attunement_maintained",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if not helpers.has_trait(actor, "perk_burning_bright") then
            if actor then
                services.variables.set(actor, "eoc_deact:EOC_PERK_BURNING_BRIGHT_ATTUNEMENT_MAINTAINED", 1)
            end
            return false
        end
        if helpers.vitamin(actor, "vitamin_maintained_powers") == 0 then
            helpers.adjust_vitamin(actor, "vitamin_psionic_drain", 1, "-=")
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:nether_attunement.perk_burning_bright_raise_attunement",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_trait(actor, "perk_burning_bright") then
            helpers.adjust_vitamin(actor, "vitamin_psionic_drain", helpers.rand_int(0, 6) + 4, "+=")
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:nether_attunement.perk_burning_bright_channeling_finish_raise_attunement",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_trait(actor, "perk_burning_bright") then
            hooks.call("mom:nether_attunement.perk_burning_bright_raise_attunement", { actor = actor })
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:nether_attunement.perk_in_the_zone_add_effect_trigger",
    kind = "action",
    params = { actor = "creature?", school = "string?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if hooks.query("mom:nether_attunement.spellcasting_finish_trait_and_school_list", { actor = actor, school = p and p.school or "" })
           and not helpers.has_effect(actor, "effect_perk_in_the_zone")
           and helpers.has_trait(actor, "perk_in_the_zone") then
            helpers.add_effect(actor, "effect_perk_in_the_zone", 5)
            helpers.add_effect(actor, "effect_perk_in_the_zone_rate_limiter", 0)
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:nether_attunement.perk_in_the_zone_remove_effect_trigger",
    kind = "action",
    params = { actor = "creature?", school = "string?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if hooks.query("mom:nether_attunement.spellcasting_finish_trait_and_school_list", { actor = actor, school = p and p.school or "" })
           and helpers.has_trait(actor, "perk_in_the_zone")
           and not helpers.has_effect(actor, "effect_perk_in_the_zone_rate_limiter")
           and helpers.has_effect(actor, "effect_perk_in_the_zone") then
            helpers.remove_effect(actor, "effect_perk_in_the_zone")
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:nether_attunement.psionics_set_nether_attunement_boost_2",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if not helpers.has_trait(actor, "PSI_TORRENTIAL_CHANNELING_active") then
            psionics.apply_nether_attunement_scaling_table(actor, STANDARD_SCALING_TIERS)
            return true
        end
        psionics.apply_nether_attunement_scaling_table(actor, TORRENTIAL_SCALING_TIERS)
        return false
    end,
})

hooks.define({
    id = "mom:nether_attunement.psionics_set_nether_attunement_boost",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if not helpers.has_effect(actor, "effect_noetic_resilience")
           and not helpers.has_trait(actor, "PSI_EXTENDED_CHANNELING_active") then
            hooks.call("mom:nether_attunement.psionics_set_nether_attunement_boost_2", { actor = actor })
            return true
        end
        if helpers.has_effect(actor, "effect_noetic_resilience") then
            helpers.set_var(actor, "nether_attunement_power_scaling", 1.05)
        else
            psionics.apply_nether_attunement_scaling_table(actor, EXTENDED_SCALING_TIERS)
        end
        return false
    end,
})

hooks.define({
    id = "mom:nether_attunement.psi_nether_attunement_periodic_adjustment",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_any_trait(actor, MAIN_NINE_SCHOOLS) and not helpers.has_effect(actor, "effect_noetic_resilience") then
            hooks.call("mom:nether_attunement.psionics_set_nether_attunement_boost_2", { actor = actor })
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:nether_attunement.psi_gain_nether_attunement_achievement_further_checks",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_any_trait(actor, psionics.ALL_SCHOOL_TRAITS)
           and helpers.has_effect(actor, "effect_disease_psionic_drain") then
            if helpers.has_effect(actor, "effect_disease_psionic_drain", nil, 4) then
                helpers.complete_achievement("mom_gain_rank_four_nether_attunement")
            end
            if helpers.has_effect(actor, "effect_disease_psionic_drain", nil, 8) then
                helpers.complete_achievement("mom_gain_rank_eight_nether_attunement")
            end
            if helpers.has_effect(actor, "effect_disease_psionic_drain", nil, 12) then
                helpers.complete_achievement("mom_gain_maximum_nether_attunement")
            end
            hooks.schedule(
                2,
                "mom:nether_attunement.psi_gain_nether_attunement_achievement_further_checks",
                { actor = actor },
                actor and { scope = "character", actor = actor } or nil
            )
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:nether_attunement.psi_gain_nether_attunement_achievement",
    kind = "action",
    params = { actor = "creature?", effect = "string?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if (p and p.effect) == "effect_disease_psionic_drain" and helpers.is_avatar(actor) then
            helpers.complete_achievement("mom_gain_any_nether_attunement")
            hooks.call("mom:nether_attunement.psi_gain_nether_attunement_achievement_further_checks", { actor = actor })
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:nether_attunement.psionics_gain_nether_attunement_torrential_maintenance",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_trait(actor, "PSI_TORRENTIAL_CHANNELING_active") then
            helpers.adjust_vitamin(actor, "vitamin_psionic_drain", helpers.rand_int(0, 6) + 1, "+=")
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:nether_attunement.psionics_gain_nether_attunement_torrential_active",
    kind = "action",
    params = { actor = "creature?", school = "string?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if hooks.query("mom:nether_attunement.spellcasting_finish_trait_and_school_list", { actor = actor, school = p and p.school or "" })
           and helpers.has_trait(actor, "PSI_TORRENTIAL_CHANNELING_active") then
            local conduit = helpers.var_num(actor, "nether_conduit_repeated_channeling_value")
            helpers.adjust_vitamin(actor, "vitamin_psionic_drain", helpers.rand_int(0, helpers.round_half_away(3 + (conduit / 5))), "+=")
            return true
        end
        return false
    end,
})
