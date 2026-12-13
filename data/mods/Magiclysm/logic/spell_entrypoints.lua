-- Magiclysm spell impact and stat runtime entrypoints dispatching into ccb_hooks.
local ccb = require("ccb")
local hooks = require("ccb_hooks")
local transition = require("ccb_hooks_transition")
local MH = require("logic.shared.magic_helpers")

local function bind_caster_impact(handler_id, hook_id)
    ccb.runtime.handler(handler_id, function(payload)
        local p = payload or {}
        hooks.call(hook_id, {
            actor = p.caster,
            target = p.target_creature,
            spell_level = p.level or 0,
        })
    end)
end

local function bind_target_impact(handler_id, hook_id)
    ccb.runtime.handler(handler_id, function(payload)
        local p = payload or {}
        hooks.call(hook_id, {
            actor = p.target_creature,
            caster = p.caster,
            target = p.caster,
            spell_level = p.level or 0,
        })
    end)
end

local function speaker(payload)
    return (payload and payload.has_speaker and payload.speaker) or nil
end

ccb.runtime.handler("spell_impact_migo_fleshwarper_mutate_random_mi_go_fleshwarper_mutate", function(payload)
    local p = payload or {}
    transition.call_eoc("EOC_random_mi_go_fleshwarper_mutate", {
        actor = p.caster,
        target = p.target_creature,
        spell_level = p.level or 0,
    }, { optional = true })
end)

ccb.runtime.handler("spell_impact_rust_monster_increase_aggression", function(payload)
    local p = payload or {}
    hooks.call("magiclysm:encounters_perks.rust_monster_increase_aggression", {
        actor = p.target_creature or p.caster,
        target = p.caster,
        spell_level = p.level or 0,
    })
end)

local CASTER_IMPACTS = {
    { "spell_impact_summon_undead_summon_zombie", "magiclysm:conjuration_items.summon_zombie" },
    { "spell_impact_summon_undead_swarm_summon_zombie_swarm", "magiclysm:conjuration_items.summon_zombie_swarm" },
    { "spell_impact_animist_spirit_walking", "magiclysm:earthshaper_druid.animist_spirit_walking" },
    { "spell_impact_animist_slow_food_rotting_spell", "magiclysm:earthshaper_druid.animist_slow_food_rotting_spell" },
    { "spell_impact_demonic_possession_demon_possession", "magiclysm:encounters_perks.demon_possession" },
    { "spell_impact_burning_trail_cleansing_flame_fire_foosteps", "magiclysm:arcane_schools.cleansing_flame_fire_foosteps" },
    { "spell_impact_dust_reborn_dust_reborn_initial", "magiclysm:encounters_perks.dust_reborn_initial" },
    { "spell_impact_soul_afterburner", "magiclysm:encounters_perks.soul_afterburner" },
    { "spell_impact_biomancer_giant_growth_giant_growth_mutation", "magiclysm:encounters_perks.giant_growth_mutation" },
    { "spell_impact_biomancer_slow_bleeding", "magiclysm:earthshaper_druid.biomancer_slow_bleeding" },
    { "spell_impact_biomancer_get_more_blood_bio_get_more_blood", "magiclysm:encounters_perks.bio_get_more_blood" },
    { "spell_impact_create_atomic_light_classless_create_orb_of_light", "magiclysm:encounters_perks.classless_create_orb_of_light" },
    { "spell_impact_classless_clean_clothing_and_self", "magiclysm:encounters_perks.classless_clean_clothing_and_self" },
    { "spell_impact_crystallize_mana_eoc_crystal_spawn", "magiclysm:arcane_schools.crystal_spawn" },
    { "spell_impact_eshaper_spawn_tools_earthshaper_utility_molding", "magiclysm:earthshaper_druid.earthshaper_utility_molding" },
    { "spell_impact_earthshaper_reveal_world_map_earthshaper_map", "magiclysm:earthshaper_druid.earthshaper_map" },
    { "spell_impact_earthshaper_danger_sense_earthshaper_dangersense", "magiclysm:earthshaper_druid.earthshaper_dangersense" },
    { "spell_impact_earthshaper_granite_aegis", "magiclysm:earthshaper_druid.earthshaper_granite_aegis" },
    { "spell_impact_earthshaper_sleep_in_earth", "magiclysm:earthshaper_druid.earthshaper_sleep_in_earth" },
    { "spell_impact_earthshaper_repair_metal_stone", "magiclysm:earthshaper_druid.earthshaper_repair_metal_stone" },
    { "spell_impact_earthshaper_diggable_teleport_earthshaper_earth_gate", "magiclysm:earthshaper_druid.earthshaper_earth_gate_teleport_check" },
    { "spell_impact_earthshaper_remove_corpses", "magiclysm:earthshaper_druid.earthshaper_remove_corpses" },
    { "spell_impact_forge_teleport", "magiclysm:conjuration_items.forge_teleport" },
    { "spell_impact_forge_return_teleport", "magiclysm:conjuration_items.forge_return_teleport" },
    { "spell_impact_mana_leech_unlock", "magiclysm:arcane_schools.mana_leech_unlock" },
    { "spell_impact_mag_open_beetle_ball_large_stag_beetle_selector", "magiclysm:conjuration_items.stag_beetle_selector" },
    { "spell_impact_kelvinist_heat_food_kelvinist_heat_food_spell", "magiclysm:arcane_schools.kelvinist_heat_food_spell" },
    { "spell_impact_magus_teleport_mark_magus_mark", "magiclysm:arcane_schools.magus_mark" },
    { "spell_impact_magus_word_of_recall_magus_recall", "magiclysm:arcane_schools.magus_recall" },
    { "spell_impact_magus_far_hand_pull", "magiclysm:arcane_schools.magus_far_hand_pull" },
    { "spell_impact_magus_diamond_imbuement", "magiclysm:arcane_schools.magus_diamond_imbuement" },
    { "spell_impact_mana_upgrade_efficiency_01_spell_grant_mana_add1", "magiclysm:arcane_schools.spell_grant_mana_add1" },
    { "spell_impact_mana_upgrade_efficiency_02_spell_grant_mana_add2", "magiclysm:arcane_schools.spell_grant_mana_add2" },
    { "spell_impact_mana_upgrade_regeneration_01_spell_grant_mana_regen1", "magiclysm:arcane_schools.spell_grant_mana_regen1" },
    { "spell_impact_mana_upgrade_regeneration_02_spell_grant_mana_regen2", "magiclysm:arcane_schools.spell_grant_mana_regen2" },
    { "spell_impact_mana_upgrade_sensitivity_01_spell_grant_mana_mult1", "magiclysm:arcane_schools.spell_grant_mana_mult1" },
    { "spell_impact_mana_upgrade_sensitivity_02_spell_grant_mana_mult2", "magiclysm:arcane_schools.spell_grant_mana_mult2" },
    { "spell_impact_stormshaper_cloak_frog_transform_gain_cloak_of_frog", "magiclysm:encounters_perks.gain_cloak_of_frog_mutations" },
    { "spell_impact_technomancer_conjure_ups_conjure_ups_initiate", "magiclysm:conjuration_items.conjure_ups_initiate" },
    { "spell_impact_technomancer_create_ups_connection_technomancer_power", "magiclysm:arcane_schools.technomancer_power_linkage" },
    { "spell_impact_druid_raven_form_fly_upward_druid_shifter_raven_form_ascend", "magiclysm:earthshaper_druid.druid_shifter_raven_form_ascend" },
    { "spell_impact_forge_lockdown", "magiclysm:conjuration_items.forge_lockdown" },
}

local TARGET_IMPACTS = {
    { "spell_impact_biomancer_baleful_polymorph_npcs", "magiclysm:earthshaper_druid.biomancer_baleful_polymorph_npcs" },
    { "spell_impact_ethereal_grasp_classless_ethereal_grasp", "magiclysm:encounters_perks.classless_ethereal_grasp" },
    { "spell_impact_feral_magus_push_nearby_enemies_back", "magiclysm:arcane_schools.feral_magus_push_nearby_enemies_back" },
    { "spell_impact_kelvinist_set_everyone_on_fire", "magiclysm:arcane_schools.kelvinist_set_everyone_on_fire" },
    { "spell_impact_magus_push_nearby_enemies_back", "magiclysm:arcane_schools.magus_push_nearby_enemies_back" },
    { "spell_impact_catoblepas_gaze_spell", "magiclysm:encounters_perks.catoblepas_gaze" },
    { "spell_impact_feral_dabble_spell_selector_spell_feral_dabble_spells", "magiclysm:arcane_schools.feral_dabble_spells_selector_spell" },
    { "spell_impact_will_o_wisp_draining_spell_magiclysm_will_o_the_wisp", "magiclysm:encounters_perks.will_o_the_wisp_draining_attack" },
    { "spell_impact_rust_monster_detect_metal_spell", "magiclysm:encounters_perks.rust_monster_detect_metal" },
}

for _, pair in ipairs(CASTER_IMPACTS) do
    bind_caster_impact(pair[1], pair[2])
end

for _, pair in ipairs(TARGET_IMPACTS) do
    bind_target_impact(pair[1], pair[2])
end

ccb.runtime.handler("spell_stat_burning_trail_base_casting_time_effect_burning_trail", function(payload)
    return MH.effect_intensity(speaker(payload), "effect_burning_trail") > -1 and 0 or 50
end)

ccb.runtime.handler("spell_stat_biomancer_baleful_polymorph_npcs_min_range", function(payload)
    return 1 + math.max((MH.spell_level(speaker(payload), "biomancer_baleful_polymorph") - 10) * 0.25, 0)
end)

ccb.runtime.handler("spell_stat_create_atomic_light_base_energy_cost_effect_classless_magic", function(payload)
    return MH.effect_intensity(speaker(payload), "effect_classless_magic_light") > -1 and 0 or 200
end)

ccb.runtime.handler("spell_stat_earthshaper_sleep_in_earth_base_energy_cost", function(payload)
    local u = speaker(payload)
    if MH.has_trait(u, "EARTHSHAPER_STONE_SLEEP") then
        return 0
    end
    return 800 * (1 / MH.jm_proficiency_modifier(u, "prof_magic_enhancement"))
end)

ccb.runtime.handler("spell_stat_earthshaper_sleep_in_earth_base_casting_time", function(payload)
    local u = speaker(payload)
    if MH.has_trait(u, "EARTHSHAPER_STONE_SLEEP") then
        return 0
    end
    return 6000 * (1 / MH.jm_proficiency_modifier(u, "prof_magic_enhancement"))
end)
