--- Persistent scheduled task migrations for dda (owner `"ccb"`).
-- RC5 migrations (`eoc:EOC_RESET_DREAM_COUNTER`, `eoc:EOC_Nunez_Travel_To_Tacoma`) and the
-- 26 retired Shadow/Reclaimer `ccb` tasks are registered by `std.task_migrations`.

local task_migrations = require("std.task_migrations")

local ACTOR_SCHEDULED_TASKS = {
    { "eoc:EOC_AO_SPATIAL_ANCHOR_TP", "dda:portal_storm.ao_spatial_anchor_tp" },
    { "eoc:EOC_BARRY_CHECK_IF_HOME_DEACTIVATE", "dda:exodii_robofac.barry_check_if_home_deactivate" },
    { "eoc:EOC_BEM_ANCHOR_SELLER_GONE", "dda:labs_dungeons.bem_anchor_seller_gone" },
    { "eoc:EOC_BEM_BEM_CHATTING_VETERANS_DRUNK_MESSAGE", "dda:refugee_factions.bem_bem_chatting_veterans_drunk_message" },
    { "eoc:EOC_BEM_BEM_CHATTING_VETERANS_DRUNK_TP", "dda:refugee_factions.bem_bem_chatting_veterans_drunk_tp" },
    { "eoc:EOC_BEM_HUMAN_SAMPLE_BUY", "dda:labs_dungeons.bem_human_sample_buy" },
    { "eoc:EOC_EXODII_FM_UPDATES", "dda:exodii_robofac.exodii_fm_updates" },
    { "eoc:EOC_EXODII_FM_UPDATE_BUILD_BASE_AT_EXODII", "dda:exodii_robofac.exodii_fm_update_build_base_at_exodii" },
    { "eoc:EOC_EXODII_FM_UPDATE_PLACE_AUTODOC", "dda:exodii_robofac.exodii_fm_update_place_autodoc" },
    { "eoc:EOC_EXODII_HATES_YOU", "dda:exodii_robofac.exodii_hates_you" },
    { "eoc:EOC_EXODII_MERCHANT_Exodize_Cyberframe_done", "dda:exodii_robofac.exodii_merchant_exodize_cyberframe_done" },
    { "eoc:EOC_GAVE_BEGGAR_CANNIBAL_PROOF", "dda:refugee_factions.gave_beggar_cannibal_proof" },
    { "eoc:EOC_HAUNTING", "dda:random_encounters.haunting" },
    { "eoc:EOC_HAUNTING_STOP", "dda:random_encounters.haunting_stop" },
    { "eoc:EOC_INNER_CABINS_INTERSTICE_COUNTER", "dda:portal_storm.inner_cabins_interstice_counter" },
    { "eoc:EOC_INNER_CABINS_UPDATE_EXIT_1", "dda:portal_storm.inner_cabins_update_exit_1" },
    { "eoc:EOC_INNER_CABINS_UPDATE_EXIT_2", "dda:portal_storm.inner_cabins_update_exit_2" },
    { "eoc:EOC_INNER_CABINS_UPDATE_EXIT_3", "dda:portal_storm.inner_cabins_update_exit_3" },
    { "eoc:EOC_INNER_CABINS_UPDATE_EXIT_4", "dda:portal_storm.inner_cabins_update_exit_4" },
    { "eoc:EOC_INNER_CABINS_UPDATE_EXIT_5", "dda:portal_storm.inner_cabins_update_exit_5" },
    { "eoc:EOC_INNER_CABINS_UPDATE_EXIT_6", "dda:portal_storm.inner_cabins_update_exit_6" },
    { "eoc:EOC_INNER_CABINS_UPDATE_EXIT_7", "dda:portal_storm.inner_cabins_update_exit_7" },
    { "eoc:EOC_INNER_CABINS_UPDATE_EXIT_8", "dda:portal_storm.inner_cabins_update_exit_8" },
    { "eoc:EOC_INNER_CABINS_UPDATE_EXIT_9", "dda:portal_storm.inner_cabins_update_exit_9" },
    { "eoc:EOC_INNER_CABINS_UPDATE_EXIT_10", "dda:portal_storm.inner_cabins_update_exit_10" },
    { "eoc:EOC_INNER_CABINS_UPDATE_EXIT_11", "dda:portal_storm.inner_cabins_update_exit_11" },
    { "eoc:EOC_LS_SAFEHOUSE_WATER_COOLER_REFILL_CHECK", "dda:portal_storm.ls_safehouse_water_cooler_refill_check" },
    { "eoc:EOC_LS_earth_jaunt_extraction", "dda:portal_storm.ls_earth_jaunt_extraction" },
    { "eoc:EOC_MAGIC_CASCADE", "dda:random_encounters.magic_cascade" },
    { "eoc:EOC_MUTE_BEAK_LOSE_2", "dda:bionics_mutations.mute_beak_lose_2" },
    { "eoc:EOC_MUTE_GASTROPOD_LOSE_2", "dda:bionics_mutations.mute_gastropod_lose_2" },
    { "eoc:EOC_PORTAL_DEPENDENT_MESSAGES_DEX_BAD", "dda:portal_storm.portal_dependent_messages_dex_bad" },
    { "eoc:EOC_PORTAL_DEPENDENT_MESSAGES_INT_BAD", "dda:portal_storm.portal_dependent_messages_int_bad" },
    { "eoc:EOC_PORTAL_DEPENDENT_MESSAGES_PER_BAD", "dda:portal_storm.portal_dependent_messages_per_bad" },
    { "eoc:EOC_PORTAL_DEPENDENT_MESSAGES_STR_BAD", "dda:portal_storm.portal_dependent_messages_str_bad" },
    { "eoc:EOC_PORTAL_STORM_CELL_TELEPORT", "dda:portal_storm.cell_teleport" },
    { "eoc:EOC_PORTAL_STORM_DUNGEON_REFLECTION_SPAWN", "dda:portal_storm.dungeon_reflection_spawn" },
    { "eoc:EOC_PORTAL_STORM_SHADOW_SPAWN", "dda:portal_storm.shadow_spawn" },
    { "eoc:EOC_PORTAL_TELEPORT_STUCK_LOOP", "dda:portal_storm.portal_teleport_stuck_loop" },
    { "eoc:EOC_ROBOFAC_CHOP_SHOP_CLEAN_UP_MERCS", "dda:exodii_robofac.robofac_chop_shop_clean_up_mercs" },
    { "eoc:EOC_ROBOFAC_CHOP_SHOP_HATES_YOU", "dda:exodii_robofac.robofac_chop_shop_hates_you" },
    { "eoc:EOC_ROBOFAC_CHOP_SHOP_REPORTED_YOU_TO_HUB", "dda:exodii_robofac.robofac_chop_shop_reported_you_to_hub" },
    { "eoc:EOC_ROBOFAC_CHOP_SHOP_SCIENTIST_1_REPORTED_YOU_TO_HUB", "dda:exodii_robofac.robofac_chop_shop_scientist_1_reported_you_to_hub" },
    { "eoc:EOC_bio_hydraulics_act", "dda:bionics_mutations.bio_hydraulics_act" },
    { "eoc:EOC_camp_rumor_spread", "dda:refugee_factions.camp_rumor_spread" },
    { "eoc:EOC_vitrified_farm_explore", "dda:refugee_factions.vitrified_farm_explore" },
    { "eoc:EOC_vitrified_farm_init", "dda:refugee_factions.vitrified_farm_init" },
    { "eoc:EOC_vitrified_int_drain", "dda:refugee_factions.vitrified_int_drain" },
    { "eoc:eoc_update_quadraphract_walkers", "dda:bionics_mutations.update_quadraphract_walkers" },
    { "eoc:isherwood_mission_damage_flee_message", "dda:refugee_factions.isherwood_mission_damage_flee_message" },
    { "eoc:isherwood_mission_lisa_coming", "dda:refugee_factions.isherwood_mission_lisa_coming" },
}

for i = 1, #ACTOR_SCHEDULED_TASKS do
    local spec = ACTOR_SCHEDULED_TASKS[i]
    task_migrations.migrate_task("ccb", spec[1], spec[2])
end

local WORLD_RECURRING_TASKS = {
    { "eoc_glob:EOC_BANDIT_ASSASSIN", "dda:refugee_factions.bandit_assassin" },
    { "eoc_glob:EOC_BANDIT_ASSASSIN_2", "dda:refugee_factions.bandit_assassin_2" },
    { "eoc_glob:EOC_BANDIT_ASSASSIN_3", "dda:refugee_factions.bandit_assassin_3" },
    { "eoc_glob:EOC_DAILY_BALTHAZAR_POWER", "dda:exodii_robofac.daily_balthazar_power" },
    { "eoc_glob:EOC_EXODII_FM_UPDATES_RECURRANCE", "dda:exodii_robofac.exodii_fm_updates_recurrance" },
    { "eoc_glob:EOC_OLD_GUARD_ASSASSIN", "dda:refugee_factions.old_guard_assassin" },
    { "eoc_glob:EOC_REFUGEE_CENTER_NPC_MOVEMENT", "dda:refugee_factions.refugee_center_npc_movement" },
    { "eoc_glob:EOC_ROBOFAC_HQ_UPDATE_RECURRENCE", "dda:exodii_robofac.robofac_hq_update_recurrence" },
    { "eoc_glob:EOC_ROBOFAC_SCIENTIST_GARAGE_ADVANCE_EXODII_CBM_KNOWLEDGE", "dda:exodii_robofac.robofac_scientist_garage_advance_exodii_cbm_knowledge" },
    { "eoc_glob:EOC_RandEnc_RC_JohnBailey_add", "dda:labs_dungeons.randenc_rc_johnbailey_add" },
    { "eoc_glob:EOC_RandEnc_RC_JohnBailey_remove", "dda:labs_dungeons.randenc_rc_johnbailey_remove" },
    { "eoc_glob:EOC_RandEnc_RC_Shoppers_add", "dda:labs_dungeons.randenc_rc_shoppers_add" },
    { "eoc_glob:EOC_RandEnc_RC_Shoppers_remove", "dda:labs_dungeons.randenc_rc_shoppers_remove" },
    { "eoc_glob:EOC_RandEnc_Roadstop_add", "dda:refugee_factions.randenc_roadstop_add" },
    { "eoc_glob:EOC_RandEnc_Roadstop_camper_add", "dda:refugee_factions.randenc_roadstop_camper_add" },
    { "eoc_glob:EOC_RandEnc_Roadstop_refugee_add", "dda:refugee_factions.randenc_roadstop_refugee_add" },
    { "eoc_glob:EOC_RandEnc_remove", "dda:labs_dungeons.randenc_remove" },
    { "eoc_glob:EOC_SCARLET_STORM", "dda:portal_storm.scarlet_storm" },
    { "eoc_glob:EOC_SCARLET_STORM_WARNING", "dda:portal_storm.scarlet_storm_warning" },
    { "eoc_glob:EOC_reroll_bar_mercs", "dda:labs_dungeons.reroll_bar_mercs" },
    { "eoc_glob:MAKAYLA_MUTATOR_portal_storm", "dda:portal_storm.makayla_mutator_portal_storm" },
    { "eoc_glob:ambient_lab_subway", "dda:labs_dungeons.ambient_lab_subway" },
    { "eoc_glob:ambient_sewer", "dda:labs_dungeons.ambient_sewer" },
    { "eoc_glob:ambient_subway", "dda:labs_dungeons.ambient_subway" },
    { "eoc_glob:lightning", "dda:random_encounters.lightning" },
    { "eoc_glob:robofac_surveillance", "dda:exodii_robofac.robofac_surveillance" },
    { "eoc_glob:scarlet_gust_1", "dda:random_encounters.scarlet_gust_1" },
    { "eoc_glob:scarlet_gust_2", "dda:random_encounters.scarlet_gust_2" },
    { "eoc_glob:scarlet_gust_3", "dda:random_encounters.scarlet_gust_3" },
    { "eoc_glob:scarlet_lightning", "dda:random_encounters.scarlet_lightning" },
    { "eoc_glob:scarlet_thunder", "dda:random_encounters.scarlet_thunder" },
    { "eoc_glob:snow", "dda:random_encounters.snow" },
    { "eoc_glob:snowstorm", "dda:portal_storm.snowstorm" },
    { "eoc_glob:sunrise_morale_buff", "dda:character_needs.sunrise_morale_buff" },
    { "eoc_glob:sunset_morale_buff", "dda:character_needs.sunset_morale_buff" },
    { "eoc_glob:theresa_remove", "dda:labs_dungeons.theresa_remove" },
    { "eoc_glob:thunder", "dda:random_encounters.thunder" },
}

for i = 1, #WORLD_RECURRING_TASKS do
    local spec = WORLD_RECURRING_TASKS[i]
    task_migrations.migrate_world_every("ccb", spec[1], spec[2])
end
