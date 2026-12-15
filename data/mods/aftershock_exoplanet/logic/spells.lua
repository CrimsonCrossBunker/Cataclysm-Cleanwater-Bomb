--- Spell stat and spell impact handlers for Aftershock: Exoplanet.
local ccb = require("ccb")
local hooks = require("ccb_hooks")
local H = require("logic.shared.helpers")

local function stat_speaker(payload)
    return (payload and payload.has_speaker) and payload.speaker or nil
end

local function stat_intel(actor)
    return H.char_stat(actor, "intelligence")
end

local function scaling_factor(intel)
    return (intel + 10) / 20
end

local function int_to_level(actor, mult)
    return (stat_intel(actor) * 1.5) * mult
end

ccb.runtime.handler("spell_stat_shared_max_level", function(payload)
    return int_to_level(stat_speaker(payload), 1)
end)

local DURATION_SPECS = {
    {
        spell = "afs_electrokinetic_see_electric",
        min_h = "spell_stat_afs_electrokinetic_see_electric_min_duration",
        max_h = "spell_stat_afs_electrokinetic_see_electric_max_duration",
        min_slope = 15000, min_base = 90000,
        max_slope = 30000, max_base = 180000,
    },
    {
        spell = "afs_electrokinetic_hacking_interface",
        min_h = "spell_stat_afs_electrokinetic_hacking_interface_min_duration",
        max_h = "spell_stat_afs_electrokinetic_hacking_interface_max_duration",
        min_slope = 4500, min_base = 60000,
        max_slope = 9000, max_base = 180000,
    },
    {
        spell = "afs_precog_danger_sense",
        min_h = "spell_stat_afs_precog_danger_sense_min_duration",
        max_h = "spell_stat_afs_precog_danger_sense_max_duration",
        min_slope = 30300, min_base = 117400,
        max_slope = 100200, max_base = 223200,
    },
    {
        spell = "afs_precog_ranged_enhance",
        min_h = "spell_stat_afs_precog_ranged_enhance_min_duration",
        max_h = "spell_stat_afs_precog_ranged_enhance_max_duration",
        min_slope = 800, min_base = 21000,
        max_slope = 2500, max_base = 64000,
    },
    {
        spell = "afs_precog_craft_bonus",
        min_h = "spell_stat_afs_precog_craft_bonus_min_duration",
        max_h = "spell_stat_afs_precog_craft_bonus_max_duration",
        min_slope = 25000, min_base = 121500,
        max_slope = 60000, max_base = 270000,
    },
    {
        spell = "afs_precog_dodge_bonus",
        min_h = "spell_stat_afs_precog_dodge_bonus_min_duration",
        max_h = "spell_stat_afs_precog_dodge_bonus_max_duration",
        min_slope = 900, min_base = 12000,
        max_slope = 1700, max_base = 45000,
    },
    {
        spell = "afs_precog_melee_enhance",
        min_h = "spell_stat_afs_precog_melee_enhance_min_duration",
        max_h = "spell_stat_afs_precog_melee_enhance_max_duration",
        min_slope = 900, min_base = 24000,
        max_slope = 2800, max_base = 69000,
    },
    {
        spell = "afs_telekinetic_momentum",
        min_h = "spell_stat_afs_telekinetic_momentum_min_duration",
        max_h = "spell_stat_afs_telekinetic_momentum_max_duration",
        min_slope = 1000, min_base = 9000,
        max_slope = 2000, max_base = 60000,
    },
    {
        spell = "afs_telepathic_shield",
        min_h = "spell_stat_afs_telepathic_shield_min_duration",
        max_h = "spell_stat_afs_telepathic_shield_max_duration",
        min_slope = 1500, min_base = 18000,
        max_slope = 3600, max_base = 72000,
    },
    {
        spell = "afs_telepathic_mind_sense",
        min_h = "spell_stat_afs_telepathic_mind_sense_min_duration",
        max_h = "spell_stat_afs_telepathic_mind_sense_max_duration",
        min_slope = 2600, min_base = 9000,
        max_slope = 13100, max_base = 60000,
    },
    {
        spell = "afs_telepathic_suggestion",
        min_h = "spell_stat_afs_telepathic_suggestion_min_duration",
        max_h = "spell_stat_afs_telepathic_suggestion_max_duration",
        min_slope = 38100, min_base = 98100,
        max_slope = 89900, max_base = 252000,
    },
}

for _, spec in ipairs(DURATION_SPECS) do
    ccb.runtime.handler(spec.min_h, function(payload)
        local actor = stat_speaker(payload)
        return ((H.spell_level(actor, spec.spell) * spec.min_slope) + spec.min_base) * scaling_factor(stat_intel(actor))
    end)
    ccb.runtime.handler(spec.max_h, function(payload)
        local actor = stat_speaker(payload)
        return ((H.spell_level(actor, spec.spell) * spec.max_slope) + spec.max_base) * scaling_factor(stat_intel(actor))
    end)
end

local COST_TIME_SPECS = {
    {
        spell = "afs_electrokinetic_see_electric",
        effect = "effect_electrokin_see_electricity", threshold = -1,
        energy_h = "spell_stat_afs_electrokinetic_see_electric_base_energy_cost_effect",
        e_base = 2000, e_slope = 75, e_min = 750,
        time_h = "spell_stat_afs_electrokinetic_see_electric_base_casting_time_effect",
        t_base = 150, t_slope = 6, t_min = 80,
    },
    {
        spell = "afs_electrokinetic_hacking_interface",
        effect = "effect_electrokin_hacking_interface", threshold = 0,
        energy_h = "spell_stat_afs_electrokinetic_hacking_interface_base_energy_cost_effect",
        e_base = 6500, e_slope = 150, e_min = 3500,
        time_h = "spell_stat_afs_electrokinetic_hacking_interface_base_casting_time",
        t_base = 350, t_slope = 9, t_min = 150,
    },
    {
        spell = "afs_electrokinetic_personal_battery",
        effect = "effect_afs_electrokin_personal_battery", threshold = 0,
        energy_h = "spell_stat_afs_electrokinetic_personal_battery_base_energy_cost_effect",
        e_base = 6500, e_slope = 150, e_min = 3500,
        time_h = "spell_stat_afs_electrokinetic_personal_battery_base_casting_time_effect",
        t_base = 350, t_slope = 9, t_min = 150,
    },
    {
        spell = "afs_precog_danger_sense",
        extra_spell = "clair_danger_sense_knack",
        effect = "effect_afs_precog_premonition", threshold = -1,
        energy_h = "spell_stat_afs_precog_danger_sense_base_energy_cost_effect_afs_precog",
        e_base = 2250, e_slope = 85, e_min = 850,
        time_h = "spell_stat_afs_precog_danger_sense_base_casting_time_effect_afs_precog",
        t_base = 85, t_slope = 7, t_min = 25,
    },
    {
        spell = "afs_precog_ranged_enhance",
        effect = "effect_afs_precog_ranged_enhance", threshold = -1,
        energy_h = "spell_stat_afs_precog_ranged_enhance_base_energy_cost_effect_afs_precog",
        e_base = 4500, e_slope = 135, e_min = 2250,
        time_h = "spell_stat_afs_precog_ranged_enhance_base_casting_time_effect_afs",
        t_base = 200, t_slope = 6, t_min = 125,
    },
    {
        spell = "afs_precog_craft_bonus",
        effect = "effect_afs_precog_craft_bonus", threshold = -1,
        energy_h = "spell_stat_afs_precog_craft_bonus_base_energy_cost_effect_afs_precog",
        e_base = 6500, e_slope = 145, e_min = 3250,
        time_h = "spell_stat_afs_precog_craft_bonus_base_casting_time_effect_afs_precog",
        t_base = 500, t_slope = 3, t_min = 300,
    },
    {
        spell = "afs_precog_dodge_bonus",
        effect = "effect_afs_precog_dodge_bonus", threshold = -1,
        energy_h = "spell_stat_afs_precog_dodge_bonus_base_energy_cost_effect_afs_precog",
        e_base = 5500, e_slope = 145, e_min = 2750,
        time_h = "spell_stat_afs_precog_dodge_bonus_base_casting_time_effect_afs_precog",
        t_base = 150, t_slope = 9, t_min = 70,
    },
    {
        spell = "afs_precog_melee_enhance",
        effect = "effect_afs_precog_melee_enhance", threshold = -1,
        energy_h = "spell_stat_afs_precog_melee_enhance_base_energy_cost_effect_afs_precog",
        e_base = 3500, e_slope = 135, e_min = 1750,
        time_h = "spell_stat_afs_precog_melee_enhance_base_casting_time_effect_afs_precog",
        t_base = 200, t_slope = 6, t_min = 125,
    },
    {
        spell = "afs_telekinetic_momentum",
        effect = "effect_afs_telekinetic_momentum", threshold = -1,
        energy_h = "spell_stat_afs_telekinetic_momentum_base_energy_cost_effect_afs",
        e_base = 3500, e_slope = 125, e_min = 1750,
        time_h = "spell_stat_afs_telekinetic_momentum_base_casting_time_effect_afs",
        t_base = 300, t_slope = 7.5, t_min = 125,
    },
    {
        spell = "afs_telepathic_shield",
        effect = "effect_afs_telepathic_psi_armor", threshold = -1,
        energy_h = "spell_stat_afs_telepathic_shield_base_energy_cost_effect_afs_telepathic",
        e_base = 2500, e_slope = 125, e_min = 500,
        time_h = "spell_stat_afs_telepathic_shield_base_casting_time_effect_afs",
        t_base = 100, t_slope = 6.5, t_min = 10,
    },
    {
        spell = "afs_telepathic_mind_sense",
        effect = "effect_afs_telepath_sense_minds", threshold = -1,
        energy_h = "spell_stat_afs_telepathic_mind_sense_base_energy_cost_effect_afs",
        e_base = 3500, e_slope = 115, e_min = 1500,
        time_h = "spell_stat_afs_telepathic_mind_sense_base_casting_time_effect_afs",
        t_const = 500,
    },
    {
        spell = "afs_telepathic_suggestion",
        effect = "effect_afs_telepathic_suggestion", threshold = -1,
        energy_h = "spell_stat_afs_telepathic_suggestion_base_energy_cost_effect_afs",
        e_base = 5000, e_slope = 125, e_min = 2000,
        time_h = "spell_stat_afs_telepathic_suggestion_base_casting_time_effect_afs",
        t_base = 300, t_slope = 9.5, t_min = 150,
    },
}

for _, spec in ipairs(COST_TIME_SPECS) do
    ccb.runtime.handler(spec.energy_h, function(payload)
        local actor = stat_speaker(payload)
        if H.effect_intensity(actor, spec.effect) > spec.threshold then
            return 0
        end
        local lv = H.spell_level(actor, spec.spell)
        if spec.extra_spell then
            lv = lv + H.spell_level(actor, spec.extra_spell)
        end
        return math.max(spec.e_base - (lv * spec.e_slope), spec.e_min)
    end)
    ccb.runtime.handler(spec.time_h, function(payload)
        local actor = stat_speaker(payload)
        if H.effect_intensity(actor, spec.effect) > spec.threshold then
            return 10
        end
        if spec.t_const then
            return spec.t_const
        end
        return math.max(spec.t_base - (H.spell_level(actor, spec.spell) * spec.t_slope), spec.t_min)
    end)
end

ccb.runtime.handler("spell_stat_afs_telekinetic_wave_min_aoe", function(payload)
    local actor = stat_speaker(payload)
    return math.min(((H.spell_level(actor, "afs_telekinetic_wave") * 0.2) + 1) * scaling_factor(stat_intel(actor)), 4)
end)

ccb.runtime.handler("spell_stat_afs_telekinetic_force_shove_min_range", function(payload)
    local actor = stat_speaker(payload)
    return math.min(((H.spell_level(actor, "afs_telekinetic_move_creature") * 0.9) + 2) * scaling_factor(stat_intel(actor)), 40)
end)

local CASTER_FIRST_IMPACTS = {
    spell_impact_afs_cryosuit_ui_spell_afs_cryosuit_ui_eoc = "aftershock_exoplanet:exoplanet_environment.afs_cryosuit_ui_eoc",
    spell_impact_shock_mine_control = "aftershock_exoplanet:cybernetics_hacking.shock_mine_control",
    spell_impact_afs_classless_toggleable_concentration_end_afs_end_psi = "aftershock_exoplanet:esper_psionics.afs_end_psi_powers_maintained",
    spell_impact_afs_electrokinetic_see_electric_afs_electrokin_see = "aftershock_exoplanet:esper_psionics.afs_electrokin_see_electricity_initiate",
    spell_impact_afs_electrokinetic_hacking_interface_afs_electrokin = "aftershock_exoplanet:esper_psionics.afs_electrokin_hacking_interface_initiate",
    spell_impact_afs_electrokinetic_personal_battery_afs_electrokin = "aftershock_exoplanet:esper_psionics.afs_electrokin_personal_battery_initiate",
    spell_impact_afs_precog_danger_sense_afs_precog_danger_sense_initiate = "aftershock_exoplanet:esper_psionics.afs_precog_danger_sense_initiate",
    spell_impact_afs_precog_ranged_enhance_afs_precog_ranged_enhance = "aftershock_exoplanet:esper_psionics.afs_precog_ranged_enhance_initiate",
    spell_impact_afs_precog_craft_bonus_afs_precog_craft_bonus_initiate = "aftershock_exoplanet:esper_psionics.afs_precog_craft_bonus_initiate",
    spell_impact_afs_precog_dodge_bonus_afs_precog_dodge_bonus_initiate = "aftershock_exoplanet:esper_psionics.afs_precog_dodge_bonus_initiate",
    spell_impact_afs_precog_melee_enhance_afs_precog_melee_enhance_initiate = "aftershock_exoplanet:esper_psionics.afs_precog_melee_enhance_initiate",
    spell_impact_afs_telekinetic_momentum_afs_telekin_momentum_initiate = "aftershock_exoplanet:esper_psionics.afs_telekin_momentum_initiate",
    spell_impact_afs_telekinetic_move_item_afs_telekinetic_far_hand_selector = "aftershock_exoplanet:esper_psionics.afs_telekinetic_far_hand_selector",
    spell_impact_afs_telekinetic_move_creature_afs_telekinetic_force_shove = "aftershock_exoplanet:esper_psionics.afs_telekinetic_force_shove_selector",
    spell_impact_afs_telepathic_shield_afs_telepath_shield_initiate = "aftershock_exoplanet:esper_psionics.afs_telepath_shield_initiate",
    spell_impact_afs_telepathic_mind_sense_afs_telepath_sense_minds_initiate = "aftershock_exoplanet:esper_psionics.afs_telepath_sense_minds_initiate",
    spell_impact_afs_telepathic_suggestion_afs_telepath_suggestion_initiate = "aftershock_exoplanet:esper_psionics.afs_telepath_suggestion_initiate",
    spell_impact_afs_motion_sensor_spell_afs_motion_sensor_eoc = "aftershock_exoplanet:cybernetics_hacking.afs_motion_sensor_eoc",
}

-- Targeted impacts where hook actor = struck victim and target = caster.
local TARGET_FIRST_IMPACTS = {
    spell_impact_afs_telekinetic_wave_afs_telekin_wave_targets = "aftershock_exoplanet:esper_psionics.afs_telekin_wave_targets",
    spell_impact_afs_telekinetic_force_shove_away_target_afs_telekinetic = "aftershock_exoplanet:esper_psionics.afs_telekinetic_force_shove_push_checker",
    spell_impact_afs_telekinetic_force_shove_toward_target_afs_telekinetic = "aftershock_exoplanet:esper_psionics.afs_telekinetic_force_shove_pull_checker",
}

for handler_id, hook_id in pairs(CASTER_FIRST_IMPACTS) do
    ccb.runtime.handler(handler_id, function(payload)
        hooks.call(hook_id, {
            actor = payload and payload.caster or nil,
            target = payload and payload.target_creature or nil,
            spell_level = payload and payload.level or 0,
        })
    end)
end

for handler_id, hook_id in pairs(TARGET_FIRST_IMPACTS) do
    ccb.runtime.handler(handler_id, function(payload)
        hooks.call(hook_id, {
            actor = payload and payload.target_creature or nil,
            target = payload and payload.caster or nil,
            spell_level = payload and payload.level or 0,
        })
    end)
end
