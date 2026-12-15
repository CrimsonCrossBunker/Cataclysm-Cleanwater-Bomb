-- Spell impact handlers bridging C++ spell impacts to native MindOverMatter ccb_hooks.

local ccb = require("ccb")
local hooks = require("ccb_hooks")
local services = ccb.services

local function resolve_target_pos(payload)
    local target = payload and payload.target or nil
    if target == nil then
        return nil
    end
    if type(target) == "userdata" then
        if target.origin == "abs" then
            return target
        end
        local ok, abs_pos = pcall(services.world.to_absolute, target)
        return ok and abs_pos or nil
    end
    if type(target) == "table" and target.x ~= nil and target.y ~= nil and target.z ~= nil then
        local space = target.coordinate_space
        if space == "abs_ms" or space == "abs" then
            return services.coords.tripoint_abs_ms(target.x, target.y, target.z)
        end
        local ok, abs_pos = pcall(
            services.world.to_absolute,
            services.coords.tripoint_bub_ms(target.x, target.y, target.z)
        )
        return ok and abs_pos or nil
    end
    return nil
end

-- Standard caster-first spells (self casts, targeted ground spells, or monster self/other anchor spells).
local CASTER_FIRST_IMPACTS = {
    { "spell_impact_teleporter_triffid_summon_allies", "mom:teleportation_powers.teleporter_triffid_summon_allies" },
    { "spell_impact_amalgamation_telekinetic_shielder_shield_other_spell", "mom:telekinesis.amalgamation_telekinetic_shielder_application" },
    { "spell_impact_pigeon_aura", "mom:psionic_learning.pigeon_aura" },
    { "spell_impact_mom_aea_astral_projection_clair_astral_projection_initiate", "mom:clairsentience.clair_astral_projection_initiate" },
    { "spell_impact_mom_aea_intensify_nearby_flames", "mom:psionic_learning.aea_intensify_nearby_flames" },
    { "spell_impact_mom_aea_distant_teleport_nether_effect_apply_teleport", "mom:teleportation_gateways.nether_effect_apply_teleport_misjump" },
    { "spell_impact_mom_aea_blood_purge", "mom:vitakinesis.mom_aea_blood_purge" },
    { "spell_impact_biokin_sealed_remove_climate_biokin_remove_climate_control", "mom:biokinesis.biokin_remove_climate_control" },
    { "spell_impact_biokin_sealed_remove_breathe_skin_biokin_remove_breathe", "mom:biokinesis.biokin_remove_breathe_skin" },
    { "spell_impact_biokin_metabolism_enhance_biokin_metabolism_enhance", "mom:biokinesis.biokin_metabolism_enhance_initiate" },
    { "spell_impact_biokin_vitaminosis", "mom:biokinesis.biokin_vitaminosis" },
    { "spell_impact_biokin_guided_evolution_biokin_guided_evolution_initiate", "mom:biokinesis.biokin_guided_evolution_initiate" },
    { "spell_impact_biokin_combat_dance_biokin_combat_dance_initiate", "mom:biokinesis.biokin_combat_dance_initiate" },
    { "spell_impact_biokin_perfected_motion_biokin_perfected_motion_initiate", "mom:biokinesis.biokin_perfected_motion_initiate" },
    { "spell_impact_biokin_physical_enhance_biokin_physical_enhance_initiate", "mom:biokinesis.biokin_physical_enhance_initiate" },
    { "spell_impact_biokin_overcome_pain_biokin_pain_initiate", "mom:biokinesis.biokin_pain_initiate" },
    { "spell_impact_biokin_breathe_skin_biokin_breathe_skin_initiate", "mom:biokinesis.biokin_breathe_skin_initiate" },
    { "spell_impact_biokin_change_appearance", "mom:biokinesis.biokin_change_appearance" },
    { "spell_impact_biokin_armor_skin_biokin_hardened_skin_initiate", "mom:biokinesis.biokin_hardened_skin_initiate" },
    { "spell_impact_biokin_adrenaline_biokin_adrenaline_trigger", "mom:biokinesis.biokin_adrenaline_trigger" },
    { "spell_impact_biokin_climate_control_biokin_climate_control_initiate", "mom:biokinesis.biokin_climate_control_initiate" },
    { "spell_impact_biokin_enhance_mobility_biokin_enhance_mobility_initiate", "mom:biokinesis.biokin_enhance_mobility_initiate" },
    { "spell_impact_biokin_hammerhand_biokin_hammerhand_initiate", "mom:biokinesis.biokin_hammerhand_initiate" },
    { "spell_impact_biokin_reflex_enhance_biokin_reflex_enhance_initiate", "mom:biokinesis.biokin_reflex_enhance_initiate" },
    { "spell_impact_clair_ranged_enhance_clair_ranged_enhance_initiate", "mom:clairsentience.clair_ranged_enhance_initiate" },
    { "spell_impact_clair_examine_item_clair_examine_item_initiate", "mom:clairsentience.clair_examine_item_initiate" },
    { "spell_impact_clair_sense_hostile_creatures_clair_sense_hostile", "mom:clairsentience.clair_sense_hostile_creatures_initiate" },
    { "spell_impact_clair_dodge_power_clair_dodge_power_initiate", "mom:clairsentience.clair_dodge_power_initiate" },
    { "spell_impact_clair_craft_bonus_clair_craft_bonus_initiate", "mom:clairsentience.clair_craft_bonus_initiate" },
    { "spell_impact_clair_clear_sight_clair_clear_sight_initiate", "mom:clairsentience.clair_clear_sight_initiate" },
    { "spell_impact_clair_astral_projection_return_clair_astral_projection", "mom:clairsentience.clair_astral_projection_deactivate" },
    { "spell_impact_clair_group_tactics_clair_group_tactics_initiate", "mom:clairsentience.clair_group_tactics_initiate" },
    { "spell_impact_clair_better_senses_clair_better_senses_initiate", "mom:clairsentience.clair_better_senses_initiate" },
    { "spell_impact_clair_speed_reading_clair_speed_reading_initiate", "mom:clairsentience.clair_speed_reading_initiate" },
    { "spell_impact_clair_danger_sense_clair_danger_sense_initiate", "mom:clairsentience.clair_danger_sense_initiate" },
    { "spell_impact_clair_night_vision_clair_night_eyes_initiate", "mom:clairsentience.clair_night_eyes_initiate" },
    { "spell_impact_clair_see_auras_clair_see_auras_initiate", "mom:clairsentience.clair_see_auras_initiate" },
    { "spell_impact_clair_sense_rads_clair_rad_sense", "mom:clairsentience.clair_rad_sense" },
    { "spell_impact_clair_sense_rads_self_clair_rad_sense_self_report", "mom:clairsentience.clair_rad_sense_self_report" },
    { "spell_impact_classless_specific_concentration_end_end_psi_powers", "mom:psionic_maintenance.end_psi_powers_specific" },
    { "spell_impact_electrokinetic_zap_enemies_electrokin_zap_enemies_initiate", "mom:electrokinesis.electrokin_zap_enemies_initiate" },
    { "spell_impact_electrokinetic_melee_attacks_electrokin_melee_attacks", "mom:electrokinesis.electrokin_melee_attacks_initiate" },
    { "spell_impact_electrokinetic_hacking_interface_electrokin_hacking", "mom:electrokinesis.electrokin_hacking_interface_initiate" },
    { "spell_impact_electrokinetic_personal_battery_electrokin_personal", "mom:electrokinesis.electrokin_personal_battery_initiate" },
    { "spell_impact_electrokinetic_reduce_pain_electrokin_reduce_pain_initiate", "mom:electrokinesis.electrokin_reduce_pain_initiate" },
    { "spell_impact_electrokinetic_pain_immune_electrokin_pain_immune_on", "mom:electrokinesis.electrokin_pain_immune_on" },
    { "spell_impact_electrokinetic_robot_interface_electrokin_robot_interface", "mom:electrokinesis.electrokin_robot_interface" },
    { "spell_impact_electrokinetic_lightning_aura_electrokin_lightning_aura", "mom:electrokinesis.electrokin_lightning_aura_initiate" },
    { "spell_impact_electrokinetic_see_electric_electrokin_see_electricity", "mom:electrokinesis.electrokin_see_electricity_initiate" },
    { "spell_impact_photokinetic_light_dodge_photokin_light_dodge_initiate", "mom:photokinesis.photokin_light_dodge_initiate" },
    { "spell_impact_photokinetic_camouflage_photokin_camouflage_initiate", "mom:photokinesis.photokin_camouflage_initiate" },
    { "spell_impact_photokinetic_rad_immunity_photokin_rad_immunity_initiate", "mom:photokinesis.photokin_rad_immunity_initiate" },
    { "spell_impact_photokinetic_hide_ugly_photokin_hide_ugly_initiate", "mom:photokinesis.photokin_hide_ugly_initiate" },
    { "spell_impact_photokinetic_radio_photokin_radio_initiate", "mom:photokinesis.photokin_radio_initiate" },
    { "spell_impact_photokinetic_sterilize_food_photokinetic_sterilize_foods", "mom:photokinesis.photokinetic_sterilize_foods" },
    { "spell_impact_photokinetic_invisibility_photokin_invisibility_initiate", "mom:photokinesis.photokin_invisibility_initiate" },
    { "spell_impact_photokinetic_blinding_glare_photokin_blinding_glare", "mom:photokinesis.photokin_blinding_glare_initiate" },
    { "spell_impact_photokinetic_light_army_photokin_light_army_initiate", "mom:photokinesis.photokin_light_army_initiate" },
    { "spell_impact_photokinetic_light_local_photokin_light_local_initiate", "mom:photokinesis.photokin_light_local_initiate" },
    { "spell_impact_photokinetic_create_light_photokin_create_light_switch", "mom:photokinesis.photokin_create_light_switch" },
    { "spell_impact_pyrokinetic_cauterize_pyrokin_cauterize_selector", "mom:pyrokinesis.pyrokin_cauterize_selector" },
    { "spell_impact_pyrokinetic_call_flames_pyrokin_call_flame_initiate", "mom:pyrokinesis.pyrokin_call_flame_initiate" },
    { "spell_impact_pyrokinetic_cloak_pyrokin_warmth_cloak_initiate", "mom:pyrokinesis.pyrokin_warmth_cloak_initiate" },
    { "spell_impact_pyrokinetic_lance_pyrokin_torch_weld_initiate", "mom:pyrokinesis.pyrokin_torch_weld_initiate" },
    { "spell_impact_pyrokinetic_thermogenesis_spell_pyrokin_thermogenesis", "mom:pyrokinesis.spell_pyrokin_thermogenesis_selector" },
    { "spell_impact_pyrokinetic_aura_pyrokin_blazing_aura_initiate", "mom:pyrokinesis.pyrokin_blazing_aura_initiate" },
    { "spell_impact_pyrokinetic_flame_immunity_pyrokin_flame_immunity_initiate", "mom:pyrokinesis.pyrokin_flame_immunity_initiate" },
    { "spell_impact_pyrokinetic_intensify_flames_pyrokin_intensify_flames", "mom:pyrokinesis.pyrokin_intensify_flames" },
    { "spell_impact_telekinetic_momentum_telekin_momentum_initiate", "mom:telekinesis.telekin_momentum_initiate" },
    { "spell_impact_telekinetic_water_walk_telekin_water_walking", "mom:telekinesis.telekin_water_walking" },
    { "spell_impact_telekinetic_lifting_field_telekin_lifting_field_initiate", "mom:telekinesis.telekin_lifting_field_initiate" },
    { "spell_impact_telekinetic_strength_telekin_strength_initiate", "mom:telekinesis.telekin_strength_initiate" },
    { "spell_impact_telekinetic_vehicle_lift_telekin_summon_jacking_tool", "mom:telekinesis.telekin_summon_jacking_tool_initiate" },
    { "spell_impact_telekinetic_shield_telekin_shield_initiate", "mom:telekinesis.telekin_shield_initiate" },
    { "spell_impact_telekinetic_levitation_telekin_levitation_initiate", "mom:telekinesis.telekin_levitation_initiate" },
    { "spell_impact_telekinetic_pull_telekinetic_far_hand_selector", "mom:telekinesis.telekinetic_far_hand_selector" },
    { "spell_impact_telepathic_network_telepath_network_ally_check", "mom:telepathy.telepath_network_ally_check" },
    { "spell_impact_telepathic_concentration_telepath_concentration_initiate", "mom:telepathy.telepath_concentration_initiate" },
    { "spell_impact_telepathic_shield_telepath_shield_initiate", "mom:telepathy.telepath_shield_initiate" },
    { "spell_impact_telepathic_mind_sense_telepath_sense_minds_initiate", "mom:telepathy.telepath_sense_minds_initiate" },
    { "spell_impact_teleport_phase_teleport_phase_initiate", "mom:teleportation_powers.teleport_phase_initiate" },
    { "spell_impact_teleport_item_apport", "mom:teleportation_powers.teleport_item_apport" },
    { "spell_impact_teleport_stride_teleport_stride_initiate", "mom:teleportation_powers.teleport_stride_initiate" },
    { "spell_impact_teleport_reactive_displacement_teleport_reactive", "mom:teleportation_powers.teleport_reactive_displacement_initiate" },
    { "spell_impact_teleport_collapse_teleport_spacial_vortex", "mom:teleportation_powers.teleport_spacial_vortex" },
    { "spell_impact_teleport_relocation_teleport_relocation_pre_check", "mom:teleportation_gateways.teleport_relocation_pre_check" },
    { "spell_impact_teleport_warped_strikes_teleport_warped_strikes_initiate", "mom:teleportation_powers.teleport_warped_strikes_initiate" },
    { "spell_impact_teleport_ephemeral_walk_teleport_ephemeral_walk_initiate", "mom:teleportation_powers.teleport_ephemeral_walk_initiate" },
    { "spell_impact_teleport_farstep_teleport_farstep_initiate", "mom:teleportation_powers.teleport_farstep_initiate" },
    { "spell_impact_teleport_loci_establishment_teleport_loci_establishment", "mom:teleportation_powers.teleport_loci_establishment_initiate" },
    { "spell_impact_teleport_loci_technique", "mom:teleportation_powers.teleport_loci_technique" },
    { "spell_impact_teleport_gateway_teleport_gateway_selector", "mom:teleportation_gateways.teleport_gateway_selector" },
    { "spell_impact_teleport_dilated_gateway_teleport_dilated_gateway_selector", "mom:teleportation_gateways.teleport_dilated_gateway_selector" },
    { "spell_impact_teleport_dilated_gateway_teleport_teleport_external", "mom:teleportation_powers.teleport_external_teleport" },
    { "spell_impact_teleport_warper_combat_teleport_warper_combat_initiate", "mom:teleportation_powers.teleport_warper_combat_initiate" },
    { "spell_impact_teleport_reality_tear_reality_tear_checker", "mom:nether_attunement.reality_tear_checker" },
    { "spell_impact_teleport_blink_teleport_blink_initiate", "mom:teleportation_powers.teleport_blink_initiate" },
    { "spell_impact_vita_concentrated_healing_vitakin_concentrated_healing", "mom:vitakinesis.vitakin_concentrated_healing_initiate" },
    { "spell_impact_vita_remove_poison_vitakin_dextoxification_check_1", "mom:vitakinesis.vitakin_dextoxification_check_1" },
    { "spell_impact_vita_sleeping_trance_vitakin_sleep", "mom:vitakinesis.vitakin_sleep" },
    { "spell_impact_vita_cure_disease_vitakin_cure_disease_initiate", "mom:vitakinesis.vitakin_cure_disease_initiate" },
    { "spell_impact_vita_stop_infection_vitakin_stop_infection_switch", "mom:vitakinesis.vitakin_stop_infection_switch" },
    { "spell_impact_vita_increased_hp_vitakin_increased_hp_initiate", "mom:vitakinesis.vitakin_increased_hp_initiate" },
    { "spell_impact_vita_healing_trance_vitakin_healing_trance", "mom:vitakinesis.vitakin_healing_trance" },
    { "spell_impact_vita_purge_rads_vitakin_rad_purge", "mom:vitakinesis.vitakin_rad_purge" },
    { "spell_impact_vita_no_need_for_sleep_vitakin_no_need_for_sleep_initiate", "mom:vitakinesis.vitakin_no_need_for_sleep_initiate" },
    { "spell_impact_vita_blood_purge_no_mutagens_vitakin_blood_purge", "mom:vitakinesis.vitakin_blood_purge" },
    { "spell_impact_vita_banish_illness_vitakin_banish_illness_selector", "mom:vitakinesis.vitakin_banish_illness_selector" },
    { "spell_impact_vita_super_heal_vitakin_super_heal_initiate", "mom:vitakinesis.vitakin_super_heal_initiate" },
    { "spell_impact_vita_return_from_death_vitakin_return_from_death_initiate", "mom:vitakinesis.vitakin_return_from_death_initiate" },
    { "spell_impact_vita_health_power_vitakin_health_power_initiate", "mom:vitakinesis.vitakin_health_power_initiate" },
    { "spell_impact_vita_slow_bleeding_vitakin_slow_bleeding_initiate", "mom:vitakinesis.vitakin_slow_bleeding_initiate" },
    { "spell_impact_vita_stop_bleeding_vitakin_stop_bleeding_eoc", "mom:vitakinesis.vitakin_stop_bleeding_eoc" },
}

-- Targeted impacts where hook actor = struck victim (with caster fallback when self-targeted).
local TARGET_OR_CASTER_IMPACTS = {
    { "spell_impact_null_break_concentration_spell", "mom:psionic_maintenance.null_break_concentration" },
    { "spell_impact_clairsentient_discern_weakness_monster_triffid_clear", "mom:nether_attunement.triffid_clear_discern_weakness" },
    { "spell_impact_electrokinetic_paralysis_monster_electrokin_monster", "mom:electrokinesis.electrokin_monster_paralysis" },
    { "spell_impact_hidebehind_apply_obscurity_power_monster_apply_obscurity", "mom:telepathy.monster_apply_obscurity" },
    { "spell_impact_silent_one_drain_monster_silent_one_draining_power", "mom:nether_attunement.silent_one_draining_power" },
    { "spell_impact_teleporter_breach_lab_devourer_teleport_summon_lab_devourer", "mom:teleportation_powers.teleport_summon_lab_devourer" },
    { "spell_impact_teleport_teleport_summon", "mom:teleportation_powers.teleport_summon" },
    { "spell_impact_clair_spot_weakness_clair_discern_weakness", "mom:clairsentience.clair_discern_weakness" },
    { "spell_impact_electrokinetic_speed_boost_electrokin_speed_boost_target", "mom:electrokinesis.electrokin_speed_boost_target_checker" },
    { "spell_impact_photokinetic_light_up_enemy_photokin_light_up_enemy_target", "mom:photokinesis.photokin_light_up_enemy_target" },
    { "spell_impact_telekinetic_push_telekinetic_force_shove_selector", "mom:telekinesis.telekinetic_force_shove_selector" },
    { "spell_impact_telekinetic_move_large_weight_telekinetic_move_large", "mom:telekinesis.telekinetic_move_large_weight_selector" },
    { "spell_impact_telepathic_morale_telepath_morale_initiate", "mom:telepathy.telepath_morale_initiate" },
    { "spell_impact_teleport_teleport_displacement_check", "mom:teleportation_powers.teleport_displacement_check" },
    { "spell_impact_teleport_banish_teleporter_oubliette_handling", "mom:teleportation_gateways.teleporter_oubliette_handling" },
    { "spell_impact_vita_degenerating_touch_vitakin_degenerating_touch", "mom:vitakinesis.vitakin_degenerating_touch" },
}

-- AoE / ground-capable targeted impacts where nil target_creature must stay nil.
local TARGET_STRICT_IMPACTS = {
    { "spell_impact_electrokinetic_power_draining_electronkinetic_monster", "mom:psionic_learning.electronkinetic_monster_power_draining" },
    { "spell_impact_silent_one_detect_psionic_activity", "mom:nether_attunement.silent_one_detect_psionic_activity" },
    { "spell_impact_silent_one_detect_psionic_activity_aggressive", "mom:nether_attunement.silent_one_detect_psionic_activity_aggressive" },
    { "spell_impact_eater_drain_monster", "mom:psionic_maintenance.eater_drain" },
    { "spell_impact_mom_aea_burst_of_force_aea_telekin_wave_targets", "mom:telekinesis.aea_telekin_wave_targets" },
    { "spell_impact_mom_aea_fear_aura", "mom:psionic_learning.aea_fear_aura" },
    { "spell_impact_electrokinetic_paralysis_electrokin_paralysis", "mom:electrokinesis.electrokin_paralysis" },
    { "spell_impact_mom_abjuration_stone_effects_mom_abjuration_stone_spell", "mom:nether_attunement.abjuration_stone_spell_effects" },
    { "spell_impact_photokinetic_light_army_remove_photokin_light_army", "mom:photokinesis.photokin_light_army_disappear_monsters" },
    { "spell_impact_telekinetic_wave_telekin_wave_targets", "mom:telekinesis.telekin_wave_targets" },
    { "spell_impact_telepathic_fear_telepath_primal_terror", "mom:telepathy.telepath_primal_terror" },
    { "spell_impact_telepathic_mesmerize_telepath_mesmerize", "mom:telepathy.telepath_mesmerize" },
}

for _, row in ipairs(CASTER_FIRST_IMPACTS) do
    local handler_id, hook_id = row[1], row[2]
    ccb.runtime.handler(handler_id, function(payload)
        hooks.call(hook_id, {
            actor = payload and payload.caster or nil,
            target = payload and payload.target_creature or nil,
            pos = resolve_target_pos(payload),
            spell_level = payload and payload.level or 0,
        })
    end)
end

for _, row in ipairs(TARGET_OR_CASTER_IMPACTS) do
    local handler_id, hook_id = row[1], row[2]
    ccb.runtime.handler(handler_id, function(payload)
        local caster = payload and payload.caster or nil
        local victim = payload and payload.target_creature or caster
        hooks.call(hook_id, {
            actor = victim,
            target = caster,
            pos = resolve_target_pos(payload),
            spell_level = payload and payload.level or 0,
        })
    end)
end

for _, row in ipairs(TARGET_STRICT_IMPACTS) do
    local handler_id, hook_id = row[1], row[2]
    ccb.runtime.handler(handler_id, function(payload)
        hooks.call(hook_id, {
            actor = payload and payload.target_creature or nil,
            target = payload and payload.caster or nil,
            pos = resolve_target_pos(payload),
            spell_level = payload and payload.level or 0,
        })
    end)
end

ccb.runtime.handler("spell_impact_vita_limb_restore_vitakin_restore_limb_selector", function(payload)
    hooks.call("limb_wip:prosthetic_limbs.vitakin_restore_limb_selector", {
        actor = payload and payload.caster or nil,
        target = payload and payload.target_creature or nil,
        spell_level = payload and payload.level or 0,
    }, { optional = true })
end)
