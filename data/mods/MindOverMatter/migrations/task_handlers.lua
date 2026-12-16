--- Persistent scheduled task migrations for MindOverMatter legacy EOC timers.
local task_migrations = require("std.task_migrations")

local function with_every_tick(args)
    local out = {}
    for k, v in pairs(args) do
        out[k] = v
    end
    out.__ccb_every_tick = true
    return out
end

local function preserve_crystal(args)
    local nested = type(args.data) == "table" and args.data.crystal or nil
    local out = {}
    for k, v in pairs(args) do
        out[k] = v
    end
    if out.crystal == nil and nested ~= nil then
        out.crystal = nested
    end
    return out
end

local function preserve_spell(args)
    local nested = type(args.data) == "table" and args.data.spell or nil
    local out = {}
    for k, v in pairs(args) do
        out[k] = v
    end
    if out.spell == nil and nested ~= nil then
        out.spell = nested
    end
    return out
end

local SCHEDULED_TASKS = {
    { "eoc:DEFENSE_MODE_WAVE_CONTROL_ACTUAL", "mom:psionic_learning.defense_mode_wave_control_actual" },
    { "eoc:EOC_BANDIT_ASSASSIN_1_ACTUAL_FAR", "mom:psionic_learning.bandit_assassin_1_actual_far" },
    { "eoc:EOC_BANDIT_ASSASSIN_2_ACTUAL_FAR", "mom:psionic_learning.bandit_assassin_2_actual_far" },
    { "eoc:EOC_BANDIT_ASSASSIN_3_ACTUAL_FAR", "mom:psionic_learning.bandit_assassin_3_actual_far" },
    { "eoc:EOC_BIOKIN_BREATH_SKIN_DRAIN", "mom:biokinesis.biokin_breath_skin_drain" },
    { "eoc:EOC_BIOKIN_CLIMATE_CONTROL_DRAIN", "mom:biokinesis.biokin_climate_control_drain" },
    { "eoc:EOC_BIOKIN_COMBAT_DANCE_DRAIN", "mom:biokinesis.biokin_combat_dance_drain" },
    { "eoc:EOC_BIOKIN_ENHANCE_MOBILITY_DRAIN", "mom:biokinesis.biokin_enhance_mobility_drain" },
    { "eoc:EOC_BIOKIN_GUIDED_EVOLUTION_DRAIN", "mom:biokinesis.biokin_guided_evolution_drain" },
    { "eoc:EOC_BIOKIN_HAMMERHAND_DRAIN", "mom:biokinesis.biokin_hammerhand_drain" },
    { "eoc:EOC_BIOKIN_HARDENED_SKIN_DRAIN", "mom:biokinesis.biokin_hardened_skin_drain" },
    { "eoc:EOC_BIOKIN_METABOLISM_ENHANCE_DRAIN", "mom:biokinesis.biokin_metabolism_enhance_drain" },
    { "eoc:EOC_BIOKIN_OVERCOME_PAIN_DRAIN", "mom:biokinesis.biokin_overcome_pain_drain" },
    { "eoc:EOC_BIOKIN_PERFECTED_MOTION_DRAIN", "mom:biokinesis.biokin_perfected_motion_drain" },
    { "eoc:EOC_BIOKIN_PHYSICAL_ENHANCE_DRAIN", "mom:biokinesis.biokin_physical_enhance_drain" },
    { "eoc:EOC_BIOKIN_REFLEX_ENHANCE_DRAIN", "mom:biokinesis.biokin_reflex_enhance_drain" },
    { "eoc:EOC_BIOKIN_VITAMINOSIS_CALCIUM", "mom:biokinesis.biokin_vitaminosis_calcium" },
    { "eoc:EOC_BIOKIN_VITAMINOSIS_EXPERIENCE", "mom:biokinesis.biokin_vitaminosis_experience" },
    { "eoc:EOC_BIOKIN_VITAMINOSIS_IRON", "mom:biokinesis.biokin_vitaminosis_iron" },
    { "eoc:EOC_BIOKIN_VITAMINOSIS_ONGOING_NETHER_ATTUNEMENT", "mom:nether_attunement.biokin_vitaminosis_ongoing_nether_attunement" },
    { "eoc:EOC_BIOKIN_VITAMINOSIS_VITC", "mom:biokinesis.biokin_vitaminosis_vitc" },
    { "eoc:EOC_CHECK_NEAR_NETHER_CRYSTAL_FOLLOWUP_2", "mom:matrix_awakening.check_near_nether_crystal_followup_2" },
    { "eoc:EOC_CLAIR_BETTER_SENSES_DRAIN", "mom:clairsentience.clair_better_senses_drain" },
    { "eoc:EOC_CLAIR_CLEAR_SIGHT_DRAIN", "mom:clairsentience.clair_clear_sight_drain" },
    { "eoc:EOC_CLAIR_CRAFT_BONUS_DRAIN", "mom:clairsentience.clair_craft_bonus_drain" },
    { "eoc:EOC_CLAIR_DANGER_SENSE_DRAIN", "mom:clairsentience.clair_danger_sense_drain" },
    { "eoc:EOC_CLAIR_DODGE_POWER_DRAIN", "mom:clairsentience.clair_dodge_power_drain" },
    { "eoc:EOC_CLAIR_GROUP_TACTICS_DRAIN", "mom:clairsentience.clair_group_tactics_drain" },
    { "eoc:EOC_CLAIR_NIGHT_EYES_DRAIN", "mom:clairsentience.clair_night_eyes_drain" },
    { "eoc:EOC_CLAIR_RANGED_ENHANCE_DRAIN", "mom:clairsentience.clair_ranged_enhance_drain" },
    { "eoc:EOC_CLAIR_SEE_AURAS_DRAIN", "mom:clairsentience.clair_see_auras_drain" },
    { "eoc:EOC_CLAIR_SENSE_HOSTILE_CREATURES_DRAIN", "mom:clairsentience.clair_sense_hostile_creatures_drain" },
    { "eoc:EOC_CLAIR_SPEED_READING_DRAIN", "mom:clairsentience.clair_speed_reading_drain" },
    { "eoc:EOC_DEFENSE_MODE_BANDIT_ATTACK_ACTUAL", "mom:psionic_learning.defense_mode_bandit_attack_actual" },
    { "eoc:EOC_DEFENSE_MODE_RANDOM_NPC_ROBBER_ACTUAL", "mom:psionic_learning.defense_mode_random_npc_robber_actual" },
    { "eoc:EOC_ELECTROKIN_HACKING_INTERFACE_DRAIN", "mom:electrokinesis.electrokin_hacking_interface_drain" },
    { "eoc:EOC_ELECTROKIN_LIGHTNING_AURA_DRAIN", "mom:electrokinesis.electrokin_lightning_aura_drain" },
    { "eoc:EOC_ELECTROKIN_LIGHTNING_AURA_EFFECTS", "mom:electrokinesis.electrokin_lightning_aura_effects" },
    { "eoc:EOC_ELECTROKIN_MELEE_ATTACKS_DRAIN", "mom:electrokinesis.electrokin_melee_attacks_drain" },
    { "eoc:EOC_ELECTROKIN_PAIN_IMMUNE_OFF", "mom:electrokinesis.electrokin_pain_immune_off" },
    { "eoc:EOC_ELECTROKIN_PERSONAL_BATTERY_DRAIN", "mom:electrokinesis.electrokin_personal_battery_drain" },
    { "eoc:EOC_ELECTROKIN_PERSONAL_BATTERY_EFFECT_BEGIN", "mom:electrokinesis.electrokin_personal_battery_effect_begin" },
    { "eoc:EOC_ELECTROKIN_REDUCE_PAIN_DRAIN", "mom:electrokinesis.electrokin_reduce_pain_drain" },
    { "eoc:EOC_ELECTROKIN_SEE_ELECTRICITY_DRAIN", "mom:electrokinesis.electrokin_see_electricity_drain" },
    { "eoc:EOC_ELECTROKIN_SPEED_BOOST_DRAIN", "mom:electrokinesis.electrokin_speed_boost_drain" },
    { "eoc:EOC_ELECTROKIN_ZAP_ENEMIES_DRAIN", "mom:electrokinesis.electrokin_zap_enemies_drain" },
    { "eoc:EOC_ELECTRO_OVERLOAD_ZAP", "mom:electrokinesis.electro_overload_zap" },
    { "eoc:EOC_MINDOVERMATTER_PRE_COLD_TO_COLD", "mom:psionic_learning.mindovermatter_pre_cold_to_cold" },
    { "eoc:EOC_MINDOVERMATTER_PRE_CONJUNCTIVITIS_BACTERIAL_TO_CONJUNCTIVITIS_BACTERIAL", "mom:psionic_learning.mindovermatter_pre_conjunctivitis_bacterial_to_conjunctivitis_bacterial" },
    { "eoc:EOC_MINDOVERMATTER_PRE_CONJUNCTIVITIS_VIRAL_TO_CONJUNCTIVITIS_VIRAL", "mom:psionic_learning.mindovermatter_pre_conjunctivitis_viral_to_conjunctivitis_viral" },
    { "eoc:EOC_MINDOVERMATTER_PRE_FLU_TO_FLU", "mom:psionic_learning.mindovermatter_pre_flu_to_flu" },
    { "eoc:EOC_MOM_DIMENSIONAL_ANCHOR_WILL_CANCEL_POWERS_ESCALATING_CHECKER", "mom:psionic_learning.mom_dimensional_anchor_will_cancel_powers_escalating_checker" },
    { "eoc:EOC_MOM_SI_POST_TELEPORT_FOLLOWUP", "mom:teleportation_powers.si_post_teleport_followup" },
    { "eoc:EOC_MOM_SI_PRE_TELEPORT_POST_TELEPORT_FOLLOWUP", "mom:teleportation_powers.si_pre_teleport_post_teleport_followup" },
    { "eoc:EOC_NETHER_EFFECT_CHECK_TELEPORT_MISJUMP_APPLY_HOUNDS", "mom:teleportation_gateways.nether_effect_check_teleport_misjump_apply_hounds" },
    { "eoc:EOC_NETHER_EFFECT_ELECTROKINETIC_POWER_DRAIN", "mom:electrokinesis.nether_effect_electrokinetic_power_drain" },
    { "eoc:EOC_OLD_GUARD_ASSASSIN_ACTUAL_FAR", "mom:psionic_learning.old_guard_assassin_actual_far" },
    { "eoc:EOC_PHOTOKIN_BLINDING_GLARE_DRAIN", "mom:photokinesis.photokin_blinding_glare_drain" },
    { "eoc:EOC_PHOTOKIN_CAMOUFLAGE_DRAIN", "mom:photokinesis.photokin_camouflage_drain" },
    { "eoc:EOC_PHOTOKIN_HIDE_UGLY_DRAIN", "mom:photokinesis.photokin_hide_ugly_drain" },
    { "eoc:EOC_PHOTOKIN_INVISIBILITY_DRAIN", "mom:photokinesis.photokin_invisibility_drain" },
    { "eoc:EOC_PHOTOKIN_LIGHT_ARMY_CONTINUING_CHECK", "mom:photokinesis.photokin_light_army_continuing_check" },
    { "eoc:EOC_PHOTOKIN_LIGHT_ARMY_DRAIN", "mom:photokinesis.photokin_light_army_drain" },
    { "eoc:EOC_PHOTOKIN_LIGHT_DODGE_DRAIN", "mom:photokinesis.photokin_light_dodge_drain" },
    { "eoc:EOC_PHOTOKIN_LIGHT_LOCAL_DRAIN", "mom:photokinesis.photokin_light_local_drain" },
    { "eoc:EOC_PHOTOKIN_RADIATION_STERILIZATION_COST", "mom:photokinesis.photokin_radiation_sterilization_cost" },
    { "eoc:EOC_PHOTOKIN_RADIO_DRAIN", "mom:photokinesis.photokin_radio_drain" },
    { "eoc:EOC_PHOTOKIN_RAD_IMMUNITY_DRAIN", "mom:photokinesis.photokin_rad_immunity_drain" },
    { "eoc:EOC_PSI_GAIN_NETHER_ATTUNEMENT_ACHIEVEMENT_FURTHER_CHECKS", "mom:nether_attunement.psi_gain_nether_attunement_achievement_further_checks" },
    { "eoc:EOC_PSI_TRANSPORTER_REMOTE_TELEPORT_BEEP", "mom:teleportation_gateways.psi_transporter_remote_teleport_beep" },
    { "eoc:EOC_PSI_TRANSPORTER_REMOTE_TELEPORT_TRANSPORT", "mom:teleportation_gateways.psi_transporter_remote_teleport_transport" },
    { "eoc:EOC_PYROKIN_BLAZING_AURA_DRAIN", "mom:pyrokinesis.pyrokin_blazing_aura_drain" },
    { "eoc:EOC_PYROKIN_CALL_FLAME_DRAIN", "mom:pyrokinesis.pyrokin_call_flame_drain" },
    { "eoc:EOC_PYROKIN_CAUTERIZE_HEAD_INFECTION_CHECK", "mom:pyrokinesis.pyrokin_cauterize_head_infection_check" },
    { "eoc:EOC_PYROKIN_CAUTERIZE_LEFT_ARM_INFECTION_CHECK", "mom:pyrokinesis.pyrokin_cauterize_left_arm_infection_check" },
    { "eoc:EOC_PYROKIN_CAUTERIZE_LEFT_LEG_INFECTION_CHECK", "mom:pyrokinesis.pyrokin_cauterize_left_leg_infection_check" },
    { "eoc:EOC_PYROKIN_CAUTERIZE_RIGHT_ARM_INFECTION_CHECK", "mom:pyrokinesis.pyrokin_cauterize_right_arm_infection_check" },
    { "eoc:EOC_PYROKIN_CAUTERIZE_RIGHT_LEG_INFECTION_CHECK", "mom:pyrokinesis.pyrokin_cauterize_right_leg_infection_check" },
    { "eoc:EOC_PYROKIN_CAUTERIZE_TORSO_INFECTION_CHECK", "mom:pyrokinesis.pyrokin_cauterize_torso_infection_check" },
    { "eoc:EOC_PYROKIN_FLAME_IMMUNITY_DRAIN", "mom:pyrokinesis.pyrokin_flame_immunity_drain" },
    { "eoc:EOC_PYROKIN_TORCH_WELD_DRAIN", "mom:pyrokinesis.pyrokin_torch_weld_drain" },
    { "eoc:EOC_PYROKIN_WARMTH_CLOAK_DRAIN", "mom:pyrokinesis.pyrokin_warmth_cloak_drain" },
    { "eoc:EOC_REMOVE_REFUGEE_CENTER_TRAITOR_BANISHED", "mom:psionic_learning.remove_refugee_center_traitor_banished" },
    { "eoc:EOC_TELEKIN_LEVITATION_DRAIN", "mom:telekinesis.telekin_levitation_drain" },
    { "eoc:EOC_TELEKIN_LIFTING_FIELD_DRAIN", "mom:telekinesis.telekin_lifting_field_drain" },
    { "eoc:EOC_TELEKIN_MOMENTUM_DRAIN", "mom:telekinesis.telekin_momentum_drain" },
    { "eoc:EOC_TELEKIN_SHIELD_DRAIN", "mom:telekinesis.telekin_shield_drain" },
    { "eoc:EOC_TELEKIN_STRENGTH_DRAIN", "mom:telekinesis.telekin_strength_drain" },
    { "eoc:EOC_TELEKIN_SUMMON_JACKING_TOOL_DRAIN", "mom:telekinesis.telekin_summon_jacking_tool_drain" },
    { "eoc:EOC_TELEKIN_WATER_WALKING_DRAIN", "mom:telekinesis.telekin_water_walking_drain" },
    { "eoc:EOC_TELEPATH_CONCENTRATION_DRAIN", "mom:telepathy.telepath_concentration_drain" },
    { "eoc:EOC_TELEPATH_MORALE_DRAIN", "mom:telepathy.telepath_morale_drain" },
    { "eoc:EOC_TELEPATH_SENSE_MINDS_DRAIN", "mom:telepathy.telepath_sense_minds_drain" },
    { "eoc:EOC_TELEPATH_SHIELD_DRAIN", "mom:telepathy.telepath_shield_drain" },
    { "eoc:EOC_TELEPORTER_THE_HOUNDS_FOLLOW_GATEWAY_2", "mom:teleportation_gateways.teleporter_the_hounds_follow_gateway_2" },
    { "eoc:EOC_TELEPORT_EPHEMERAL_WALK_DRAIN", "mom:teleportation_powers.teleport_ephemeral_walk_drain" },
    { "eoc:EOC_TELEPORT_GATEWAY_ATTUNE_01_SUCCESS", "mom:teleportation_gateways.teleport_gateway_attune_01_success" },
    { "eoc:EOC_TELEPORT_GATEWAY_ATTUNE_02_SUCCESS", "mom:teleportation_gateways.teleport_gateway_attune_02_success" },
    { "eoc:EOC_TELEPORT_GATEWAY_ATTUNE_03_SUCCESS", "mom:teleportation_gateways.teleport_gateway_attune_03_success" },
    { "eoc:EOC_TELEPORT_GATEWAY_ATTUNE_04_SUCCESS", "mom:teleportation_gateways.teleport_gateway_attune_04_success" },
    { "eoc:EOC_TELEPORT_GATEWAY_ATTUNE_05_SUCCESS", "mom:teleportation_gateways.teleport_gateway_attune_05_success" },
    { "eoc:EOC_TELEPORT_GATEWAY_ATTUNE_06_SUCCESS", "mom:teleportation_gateways.teleport_gateway_attune_06_success" },
    { "eoc:EOC_TELEPORT_GATEWAY_ATTUNE_07_SUCCESS", "mom:teleportation_gateways.teleport_gateway_attune_07_success" },
    { "eoc:EOC_TELEPORT_GATEWAY_ATTUNE_08_SUCCESS", "mom:teleportation_gateways.teleport_gateway_attune_08_success" },
    { "eoc:EOC_TELEPORT_GATEWAY_ATTUNE_09_SUCCESS", "mom:teleportation_gateways.teleport_gateway_attune_09_success" },
    { "eoc:EOC_TELEPORT_GATEWAY_ATTUNE_10_SUCCESS", "mom:teleportation_gateways.teleport_gateway_attune_10_success" },
    { "eoc:EOC_TELEPORT_LOCI_ESTABLISHMENT_DRAIN", "mom:teleportation_powers.teleport_loci_establishment_drain" },
    { "eoc:EOC_TELEPORT_REACTIVE_DISPLACEMENT_DRAIN", "mom:teleportation_powers.teleport_reactive_displacement_drain" },
    { "eoc:EOC_TELEPORT_STRIDE_DRAIN", "mom:teleportation_powers.teleport_stride_drain" },
    { "eoc:EOC_TELEPORT_WARPED_STRIKES_DRAIN", "mom:teleportation_powers.teleport_warped_strikes_drain" },
    { "eoc:EOC_TELEPORT_WARPER_COMBAT_DRAIN", "mom:teleportation_powers.teleport_warper_combat_drain" },
    { "eoc:EOC_VITAKIN_CONCENTRATED_HEALING_DERMATIK_CHECK", "mom:vitakinesis.vitakin_concentrated_healing_dermatik_check" },
    { "eoc:EOC_VITAKIN_CONCENTRATED_HEALING_DRAIN", "mom:vitakinesis.vitakin_concentrated_healing_drain" },
    { "eoc:EOC_VITAKIN_CURE_DISEASE_CHECKS", "mom:vitakinesis.vitakin_cure_disease_checks" },
    { "eoc:EOC_VITAKIN_CURE_DISEASE_DRAIN", "mom:vitakinesis.vitakin_cure_disease_drain" },
    { "eoc:EOC_VITAKIN_DEXTOXIFICATION_CHECK_2", "mom:vitakinesis.vitakin_dextoxification_check_2" },
    { "eoc:EOC_VITAKIN_DEXTOXIFICATION_TOXICFLESH_REMOVE", "mom:vitakinesis.vitakin_dextoxification_toxicflesh_remove" },
    { "eoc:EOC_VITAKIN_HEALING_TRANCE_EXPERIENCE", "mom:vitakinesis.vitakin_healing_trance_experience" },
    { "eoc:EOC_VITAKIN_HEALING_TRANCE_ONGOING_KAL_COSTS", "mom:vitakinesis.vitakin_healing_trance_ongoing_kal_costs" },
    { "eoc:EOC_VITAKIN_HEALING_TRANCE_ONGOING_NETHER_ATTUNEMENT", "mom:nether_attunement.vitakin_healing_trance_ongoing_nether_attunement" },
    { "eoc:EOC_VITAKIN_HEALTH_POWER_DRAIN", "mom:vitakinesis.vitakin_health_power_drain" },
    { "eoc:EOC_VITAKIN_INCREASED_HP_DRAIN", "mom:vitakinesis.vitakin_increased_hp_drain" },
    { "eoc:EOC_VITAKIN_NO_NEED_FOR_SLEEP_DRAIN", "mom:vitakinesis.vitakin_no_need_for_sleep_drain" },
    { "eoc:EOC_VITAKIN_REMOVE_RETURN_FROM_DEATH_2", "mom:vitakinesis.vitakin_remove_return_from_death_2" },
    { "eoc:EOC_VITAKIN_RETURN_FROM_DEATH_DRAIN", "mom:vitakinesis.vitakin_return_from_death_drain" },
    { "eoc:EOC_VITAKIN_RETURN_FROM_DEATH_RUN_HEALING", "mom:vitakinesis.vitakin_return_from_death_run_healing" },
    { "eoc:EOC_VITAKIN_SLEEP_EXPERIENCE", "mom:vitakinesis.vitakin_sleep_experience" },
    { "eoc:EOC_VITAKIN_SLOW_BLEEDING_DRAIN", "mom:vitakinesis.vitakin_slow_bleeding_drain" },
    { "eoc:EOC_VITAKIN_SUPER_HEAL_DRAIN", "mom:vitakinesis.vitakin_super_heal_drain" },
    { "eoc:EOC_VITAKIN_SUPER_HEAL_RUN_HEALING", "mom:vitakinesis.vitakin_super_heal_run_healing" },
}

local WORLD_RECURRING_TASKS = {
    { "eoc_glob:EOC_BANDIT_ASSASSIN", "dda:refugee_factions.bandit_assassin", "ccb" },
    { "eoc_glob:EOC_BANDIT_ASSASSIN_2", "dda:refugee_factions.bandit_assassin_2", "ccb" },
    { "eoc_glob:EOC_BANDIT_ASSASSIN_3", "dda:refugee_factions.bandit_assassin_3", "ccb" },
    { "eoc_glob:EOC_NETHER_CONDUIT_VALUE_DECREASER", "mom:nether_attunement.nether_conduit_value_decreaser" },
    { "eoc_glob:EOC_OLD_GUARD_ASSASSIN", "dda:refugee_factions.old_guard_assassin", "ccb" },
    { "eoc_glob:EOC_VITAKIN_HEALTH_POWER_VS_DISEASE_CHECK", "mom:vitakinesis.vitakin_health_power_vs_disease_check" },
}

local RETIRED_TASKS = {
    { "mindovermatter", "eoc:EOC_LIEUTENANT_SPAWN_SHADOW_PREMONITION" },
    { "mindovermatter", "eoc:EOC_LIEUTENANT_SPAWN_SHADOW_PREP" },
}

local PROCEDURAL_TASKS = {
    -- crafting_knowledge.lua
    { "grant_grounding_meditation", "mom:crafting_knowledge.grant_grounding_meditation" },
    { "grant_psionic_crafting_basics", "mom:crafting_knowledge.grant_psionic_crafting_basics" },
    { "grant_psionic_crafting_biokinesis", "mom:crafting_knowledge.grant_psionic_crafting_biokinesis" },
    { "grant_psionic_crafting_pyrokinesis", "mom:crafting_knowledge.grant_psionic_crafting_pyrokinesis" },
    { "grant_psionic_crafting_teleportation", "mom:crafting_knowledge.grant_psionic_crafting_teleportation" },
    { "grant_psionic_crafting_vitakinesis", "mom:crafting_knowledge.grant_psionic_crafting_vitakinesis" },
    { "discover_extended_channeling", "mom:crafting_knowledge.discover_extended_channeling" },
    { "discover_torrential_channeling", "mom:crafting_knowledge.discover_torrential_channeling" },
    -- heart_of_fire.lua
    { "heart_of_fire_start_due", "mom:heart_of_fire.start_due" },
    { "heart_of_fire_pressure_due", "mom:heart_of_fire.pressure_due" },
    -- matrix_awakening.lua
    { "portal_electro_overload_due", "mom:matrix_awakening.portal_electro_overload_due" },
    { "portal_awakening_distant_due", "mom:matrix_awakening.portal_awakening_distant_due" },
    { "portal_awakening_medium_due", "mom:matrix_awakening.portal_awakening_medium_due" },
    { "portal_awakening_close_due", "mom:matrix_awakening.portal_awakening_close_due" },
    -- matrix_elixirs.lua
    { "come_down_from_biokin_elixir", "mom:matrix_elixirs.come_down_from_biokin_elixir" },
    { "come_down_from_clair_elixir", "mom:matrix_elixirs.come_down_from_clair_elixir" },
    { "come_down_from_electrokin_elixir", "mom:matrix_elixirs.come_down_from_electrokin_elixir" },
    { "come_down_from_photokin_elixir", "mom:matrix_elixirs.come_down_from_photokin_elixir" },
    { "come_down_from_pyrokin_elixir", "mom:matrix_elixirs.come_down_from_pyrokin_elixir" },
    { "come_down_from_telekin_elixir", "mom:matrix_elixirs.come_down_from_telekin_elixir" },
    { "come_down_from_telepath_elixir", "mom:matrix_elixirs.come_down_from_telepath_elixir" },
    { "come_down_from_teleport_elixir", "mom:matrix_elixirs.come_down_from_teleport_elixir" },
    { "come_down_from_vitakin_elixir", "mom:matrix_elixirs.come_down_from_vitakin_elixir" },
    { "blink_during_teleport_elixir_comedown", "mom:matrix_elixirs.blink_during_teleport_elixir_comedown" },
    { "come_down_from_noetic_resilience", "mom:matrix_elixirs.come_down_from_noetic_resilience" },
    -- monster_oubliette.lua
    { "mom_oubliette_return_due", "mom:monster_oubliette.return_due" },
    { "mom_oubliette_highlands_return_due", "mom:monster_oubliette.highlands_return_due" },
    -- mutations.lua
    { "telelixir_cast_tick", "mom:mutations.telelixir_cast_tick" },
    -- portal_storm_warning.lua
    { "mom_portal_warning_due", "mom:portal_storm_warning.due" },
    -- psychic_concentration.lua
    { "clear_return_from_death_due", "mom:psychic_concentration.clear_return_from_death_due" },
    -- psychic_contemplation.lua
    { "psychic_contemplation_metaphysics", "mom:psychic_contemplation.metaphysics_due" },
    { "psychic_contemplation_focus", "mom:psychic_contemplation.focus_due" },
    { "psychic_contemplation_proficiency", "mom:psychic_contemplation.proficiency_due" },
    { "psychic_contemplation_attunement", "mom:psychic_contemplation.attunement_due" },
    -- psychic_insights.lua
    { "initial_psychic_awakening_odds", "mom:psychic_insights.initial_awakening_odds" },
    { "refresh_psychic_insight_counter", "mom:psychic_insights.refresh_counter" },
}

local INSIGHT_SPELLS = {
    "biokin_breathe_skin",
    "biokin_flexibility",
    "biokin_dash",
    "biokin_armor_skin",
    "biokin_climate_control",
    "biokin_adrenaline",
    "biokin_enhance_mobility",
    "biokin_hammerhand",
    "biokin_reflex_enhance",
    "biokin_sealed_system",
    "biokin_metabolism_enhance",
    "biokin_vitaminosis",
    "biokin_combat_dance",
    "biokin_perfected_motion",
    "biokin_hurricane_blows",
    "clair_danger_sense",
    "clair_spot_weakness",
    "clair_night_vision",
    "clair_see_auras",
    "clair_ranged_enhance",
    "clair_examine_item",
    "clair_sense_hostile_creatures",
    "clair_voyance",
    "clair_dodge_power",
    "clair_craft_bonus",
    "clair_perfect_shot",
    "clair_see_map",
    "clair_clear_sight",
    "clair_astral_projection",
    "clair_group_tactics",
    "clair_omniscience",
    "electrokinetic_zap_enemies",
    "electrokinetic_melee_attacks",
    "electrokinetic_personal_battery",
    "electrokinetic_paralysis",
    "electrokinetic_reduce_pain",
    "electrokinetic_hacking_interface",
    "electrokinetic_lightning_bolt",
    "electrokinetic_recharge_vehicle",
    "electrokinetic_pain_immune",
    "electrokinetic_speed_boost",
    "electrokinetic_robot_interface",
    "electrokinetic_kill_robot",
    "electrokinetic_lightning_aura",
    "electrokinetic_lightning_blast",
    "electrokinetic_revive",
    "photokinetic_light_up_enemy",
    "photokinetic_snuff_light",
    "photokinetic_light_dodge",
    "photokinetic_light_beam",
    "photokinetic_camouflage",
    "photokinetic_rad_immunity",
    "photokinetic_light_arms",
    "photokinetic_hide_ugly",
    "photokinetic_flash_bang",
    "photokinetic_light_image",
    "photokinetic_radio",
    "photokinetic_sterilize_food",
    "photokinetic_stun_robots",
    "photokinetic_invisibility",
    "photokinetic_light_flash",
    "photokinetic_blinding_glare",
    "photokinetic_light_disintegrate",
    "photokinetic_light_army",
    "pyrokinetic_eruption",
    "pyrokinetic_cauterize",
    "pyrokinetic_call_flames",
    "pyrokinetic_quell_flames",
    "pyrokinetic_cloak",
    "pyrokinetic_flamethrower",
    "pyrokinetic_lance",
    "pyrokinetic_thermogenesis",
    "pyrokinetic_aura",
    "pyrokinetic_flame_immunity",
    "pyrokinetic_blast",
    "pyrokinetic_aoe_blast",
    "pyrokinetic_incineration",
    "telekinetic_noise",
    "telekinetic_slam_down",
    "telekinetic_momentum",
    "telekinetic_slowfall",
    "telekinetic_wave",
    "telekinetic_water_walk",
    "telekinetic_lifting_field",
    "telekinetic_strength",
    "telekinetic_hammer",
    "telekinetic_vehicle_lift",
    "telekinetic_shield",
    "telekinetic_explosion",
    "telekinetic_levitation",
    "telekinetic_move_large_weight",
    "telekinetic_aegis",
    "telekinetic_earthshaker",
    "telepathic_shield",
    "telepathic_mesmerize",
    "telepathic_morale",
    "telepathic_blast",
    "telepathic_animal_mind_control",
    "telepathic_confusion",
    "telepathic_fear",
    "telepathic_invisibility",
    "telepathic_blast_radius",
    "telepathic_beast_taming",
    "telepathic_mind_control",
    "telepathic_network",
    "teleport_phase",
    "teleport_warped_strikes",
    "teleport_ephemeral_walk",
    "teleport_item_apport",
    "teleport_stride",
    "teleport_transpose",
    "teleport_displacement",
    "teleport_reactive_displacement",
    "teleport_collapse",
    "teleport_farstep",
    "teleport_banish",
    "teleport_loci_establishment",
    "teleport_gateway",
    "teleport_dilated_gateway",
    "teleport_relocation",
    "teleport_summon",
    "teleport_reality_tear",
    "vita_concentrated_healing",
    "vita_stop_bleeding",
    "vita_health_power_ally",
    "vita_hurt_touch",
    "vita_remove_poison",
    "vita_cure_disease",
    "vita_increased_hp",
    "vita_sleeping_trance",
    "vita_stop_infection",
    "vita_healing_trance",
    "vita_attack_touch",
    "vita_blood_purge",
    "vita_no_need_for_sleep",
    "vita_banish_illness",
    "vita_super_heal",
    "vita_degenerating_touch",
    "vita_return_from_death",
}

for _, spec in ipairs(SCHEDULED_TASKS) do
    task_migrations.migrate_task("mindovermatter", spec[1], spec[2])
end

for _, spec in ipairs(PROCEDURAL_TASKS) do
    task_migrations.migrate_task("mindovermatter", spec[1], spec[2])
end

for _, spell in ipairs(INSIGHT_SPELLS) do
    task_migrations.migrate_task("mindovermatter", "insight_" .. spell, "mom:psychic_insights.insight_" .. spell)
end

task_migrations.migrate_task("mindovermatter", "drain_matrix_crystal", "mom:matrix_awakening.drain_matrix_crystal", {
    map_args = preserve_crystal,
})

task_migrations.migrate_task("mindovermatter", "psychic_contemplation_learn", "mom:psychic_contemplation.learn_due", {
    map_args = preserve_spell,
})

for _, spec in ipairs(WORLD_RECURRING_TASKS) do
    task_migrations.migrate_task("mindovermatter", spec[1], spec[2], {
        owner = spec[3],
        map_args = with_every_tick,
    })
end

task_migrations.migrate_task("mindovermatter", "eoc_glob:DEFENSE_MODE_WAVE_CONTROL", "defense_mode:defense_waves.wave_control", {
    owner = "defense_mode",
    map_args = with_every_tick,
})

task_migrations.retire_tasks(RETIRED_TASKS)
