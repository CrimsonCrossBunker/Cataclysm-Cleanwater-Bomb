local task_migrations = require("std.task_migrations")

local function with_every_tick(args)
    local out = {}
    for k, v in pairs(args) do
        out[k] = v
    end
    out.__ccb_every_tick = true
    return out
end

local SCHEDULED_TASKS = {
    { "eoc:EOC_ARVORE_SEED_BEARER_SWITCH_EFFECTS_WINTER", "xedra:changeling_courts.arvore_seed_bearer_switch_effects_winter" },
    { "eoc:EOC_BLOODTHORNE_DRUID_STOP_BLEEDING_CLEANUP", "xedra:vampire.bloodthorne_druid_stop_bleeding_cleanup" },
    { "eoc:EOC_BLOODTHORNE_DRUID_SYMBIOTIC_PLANT_UPGRADE_FORMICATION", "xedra:vampire.bloodthorne_druid_symbiotic_plant_upgrade_formication" },
    { "eoc:EOC_BLOODTHORNE_DRUID_VAMPIRE_VIRUS_HEARTVINE_PERIODIC_BLOOD_DRAIN", "xedra:vampire.bloodthorne_druid_vampire_virus_heartvine_periodic_blood_drain" },
    { "eoc:EOC_BLOOD_CRAVING_CAUSE", "xedra:vampire.blood_craving_cause" },
    { "eoc:EOC_CALL_NEXT_WEATHER", "xedra:paraclesians.call_next_weather" },
    { "eoc:EOC_CHANGELING_AUTUMN_CHANGE_WEATHER_DENSE_FOG_REMOVE", "xedra:changeling_courts.changeling_autumn_change_weather_dense_fog_remove" },
    { "eoc:EOC_CHANGELING_NOBLE_RIGHT_OF_PASSAGE_deactivate_future", "xedra:changeling_courts.changeling_noble_right_of_passage_deactivate_future" },
    { "eoc:EOC_CHANGELING_NO_CASTING_OTHER_GLAMOURS_CHECKER", "xedra:changeling_courts.changeling_no_casting_other_glamours_checker" },
    { "eoc:EOC_CHANGELING_SUMMER_COMBAT_PROWESS_POWERFUL_BUFF_END", "xedra:changeling_courts.changeling_summer_combat_prowess_powerful_buff_end" },
    { "eoc:EOC_CHANGELING_SUMMER_RING_OF_FLAMES_CONTINUOUS", "xedra:changeling_courts.changeling_summer_ring_of_flames_continuous" },
    { "eoc:EOC_CHANGELING_WINTER_NEUTRALIZE_MORALE_CONTINUANCE", "xedra:changeling_courts.changeling_winter_neutralize_morale_continuance" },
    { "eoc:EOC_CHECKING_THE_BLACK_HORSE", "xedra:changeling_folk.checking_the_black_horse" },
    { "eoc:EOC_DEVIL_TAIL_CONTINUE", "xedra:labyrinth_world.devil_tail_continue" },
    { "eoc:EOC_DHAMPIR_BLEED_STOLEN_BLOOD", "xedra:vampire.dhampir_bleed_stolen_blood" },
    { "eoc:EOC_ETHEREAL_WINGS_CONTINUE", "xedra:labyrinth_world.ethereal_wings_continue" },
    { "eoc:EOC_GENERATE_ACCELERATED_TIME_CONTINUE", "xedra:dreams_inventors.generate_accelerated_time_continue" },
    { "eoc:EOC_HEDGE_ASTRAL_PROJECTION_WEARINESS_RECURRING", "xedra:hedge_magic.hedge_astral_projection_weariness_recurring" },
    { "eoc:EOC_HEDGE_TURN_INTO_BEAR_SIDE_EFFECTS", "xedra:hedge_magic.hedge_turn_into_bear_side_effects" },
    { "eoc:EOC_HEDGE_TURN_INTO_BEAR_SIDE_EFFECTS_CURE_FAST", "xedra:hedge_magic.hedge_turn_into_bear_side_effects_cure_fast" },
    { "eoc:EOC_HEDGE_TURN_INTO_BEAR_UNWEAR_ITEM_FOLLOWUP", "xedra:hedge_magic.hedge_turn_into_bear_unwear_item_followup" },
    { "eoc:EOC_HOMULLUS_DOLL_FORM_ANGER_RELATIONS_REGAIN", "xedra:paraclesians.homullus_doll_form_anger_relations_regain" },
    { "eoc:EOC_ITEM_HEDGE_WITCHLIGHT_DISMISS_ACTUAL", "xedra:hedge_magic.item_hedge_witchlight_dismiss_actual" },
    { "eoc:EOC_KARMA_ARMS_CONTINUE", "xedra:labyrinth_world.karma_arms_continue" },
    { "eoc:EOC_LILIN_CHANGE_WEATHER_DENSE_FOG_REMOVE", "xedra:lilin_werewolf.lilin_change_weather_dense_fog_remove" },
    { "eoc:EOC_LILIN_GAIN_POWERS_AT_NIGHT_ACTIVE", "xedra:lilin_werewolf.lilin_gain_powers_at_night_active" },
    { "eoc:EOC_LILIN_INCREMENTAL_SPEED_BOOST_TRIGGER", "xedra:lilin_werewolf.lilin_incremental_speed_boost_trigger" },
    { "eoc:EOC_LOSE_COMMUNE_OAKS", "xedra:changeling_folk.lose_commune_oaks" },
    { "eoc:EOC_OPEN_DIALOGUE_VAMPIRE_HUNTER_BLOODTHORNE_PERFORM_CURE", "xedra:vampire.open_dialogue_vampire_hunter_bloodthorne_perform_cure" },
    { "eoc:EOC_PERENNIAL_REBIRTH_FINALIZE", "xedra:changeling_folk.perennial_rebirth_finalize" },
    { "eoc:EOC_REMOVE_LUNA_MISSION", "xedra:lilin_werewolf.remove_luna_mission" },
    { "eoc:EOC_SELKIE_CHANGE_WEATHER_DENSE_FOG_REMOVE", "xedra:changeling_folk.selkie_change_weather_dense_fog_remove" },
    { "eoc:EOC_SELKIE_CHANGE_WEATHER_LIGHTNINGSTORM_END", "xedra:changeling_folk.selkie_change_weather_lightningstorm_end" },
    { "eoc:EOC_SLEEPING_SEIZED_BY_LILIT_EFFECTS", "xedra:lilin_werewolf.sleeping_seized_by_lilit_effects" },
    { "eoc:EOC_STALKER_EYES_CONTINUE", "xedra:labyrinth_world.stalker_eyes_continue" },
    { "eoc:EOC_VAMPIRE_BLEED_STOLEN_BLOOD", "xedra:vampire.bleed_stolen_blood" },
    { "eoc:EOC_WEATHER_CONTROL_DOWNGRADE", "xedra:paraclesians.weather_control_downgrade" },
    { "eoc:EOC_WEATHER_CONTROL_DRIZZLE_TO_LIGHT_DRIZZLE", "xedra:paraclesians.weather_control_drizzle_to_light_drizzle" },
    { "eoc:EOC_WEATHER_CONTROL_DRIZZLE_TO_RAIN", "xedra:paraclesians.weather_control_drizzle_to_rain" },
    { "eoc:EOC_WEATHER_CONTROL_FLURRIES_TO_NOTHING", "xedra:paraclesians.weather_control_flurries_to_nothing" },
    { "eoc:EOC_WEATHER_CONTROL_FLURRIES_TO_SNOWING", "xedra:paraclesians.weather_control_flurries_to_snowing" },
    { "eoc:EOC_WEATHER_CONTROL_INITIATE", "xedra:paraclesians.weather_control_initiate" },
    { "eoc:EOC_WEATHER_CONTROL_LIGHT_DRIZZLE_TO_DRIZZLE", "xedra:paraclesians.weather_control_light_drizzle_to_drizzle" },
    { "eoc:EOC_WEATHER_CONTROL_LIGHT_DRIZZLE_TO_NOTHING", "xedra:paraclesians.weather_control_light_drizzle_to_nothing" },
    { "eoc:EOC_WEATHER_CONTROL_RAINSTORM_TO_RAIN", "xedra:paraclesians.weather_control_rainstorm_to_rain" },
    { "eoc:EOC_WEATHER_CONTROL_RAINSTORM_TO_THUNDERSTORM", "xedra:paraclesians.weather_control_rainstorm_to_thunderstorm" },
    { "eoc:EOC_WEATHER_CONTROL_RAIN_TO_DRIZZLE", "xedra:paraclesians.weather_control_rain_to_drizzle" },
    { "eoc:EOC_WEATHER_CONTROL_RAIN_TO_RAINSTORM", "xedra:paraclesians.weather_control_rain_to_rainstorm" },
    { "eoc:EOC_WEATHER_CONTROL_SNOWING_TO_FLURRIES", "xedra:paraclesians.weather_control_snowing_to_flurries" },
    { "eoc:EOC_WEATHER_CONTROL_SNOWING_TO_SNOWSTORM", "xedra:paraclesians.weather_control_snowing_to_snowstorm" },
    { "eoc:EOC_WEATHER_CONTROL_THUNDERSTORM_TO_LIGHTNINGSTORM", "xedra:paraclesians.weather_control_thunderstorm_to_lightningstorm" },
    { "eoc:EOC_WEATHER_CONTROL_THUNDERSTORM_TO_RAINSTORM", "xedra:paraclesians.weather_control_thunderstorm_to_rainstorm" },
    { "eoc:EOC_WEREWOLF_SUMMON_FOG_REMOVE", "xedra:lilin_werewolf.werewolf_summon_fog_remove" },
    { "eoc:EOC_XEDRA_CHRONOMANCER_LOOPING_WOUND_DAMAGE", "xedra:chronomancer.looping_wound_damage" },
    { "eoc:EOC_XEDRA_CHRONOMANCER_UNSTABLE_POWERS", "xedra:chronomancer.unstable_powers" },
    { "eoc:EOC_XEDRA_TIME_LOOP_LOOP", "xedra:chronomancer.time_loop_loop" },
    { "eoc:EOC_XE_CAUSE_OMINOUS_FOG_WEATHER", "xedra:labyrinth_world.xe_cause_ominous_fog_weather" },
    { "eoc:EOC_XE_DDOTD_DHAMPIRS_VAMPIRES_RESIST_INFECTION_FOLLOWUP", "xedra:vampire.xe_ddotd_dhampirs_vampires_resist_infection_followup" },
    { "eoc:EOC_XE_IRON_INTOLERANCE_WEARING_IRON_FOLLOWUP", "xedra:changeling_courts.xe_iron_intolerance_wearing_iron_followup" },
    { "eoc:EOC_XE_IRON_INTOLERANCE_WEARING_STEEL_FOLLOWUP", "xedra:changeling_courts.xe_iron_intolerance_wearing_steel_followup" },
    { "eoc:EOC_XE_REMOVE_OMINOUS_FOG_WEATHER", "xedra:labyrinth_world.xe_remove_ominous_fog_weather" },
    { "eoc:EOC_XE_SI_POST_TELEPORT_FOLLOWUP", "xedra:teleportation.xe_si_post_teleport_followup" },
    { "eoc:EOC_XE_SI_PRE_TELEPORT_POST_TELEPORT_FOLLOWUP", "xedra:teleportation.xe_si_pre_teleport_post_teleport_followup" },
    { "eoc:HYDRATING_GOUT_SYMPTOMS_START", "xedra:changeling_folk.hydrating_gout_symptoms_start" },
}

local WORLD_RECURRING_TASKS = {
    { "eoc_glob:CHARGE_STORMWROUGHT_BLOOD", "xedra:vampire.charge_stormwrought_blood" },
    { "eoc_glob:EOC_ACTIVATE_ANATHEMA", "xedra:labyrinth_world.activate_anathema" },
    { "eoc_glob:EOC_ANATHEMA_WITHDRAWS_FOR_NOW", "xedra:labyrinth_world.anathema_withdraws_for_now" },
    { "eoc_glob:EOC_CHANGELING_GLOBAL_SET_SEASON_FOR_JMATH", "xedra:changeling_courts.changeling_global_set_season_for_jmath" },
    { "eoc_glob:EOC_EATER_CHECK", "xedra:dreams_inventors.eater_check" },
    { "eoc_glob:EOC_INVENTOR_CBM_DEGRADATION", "xedra:dreams_inventors.inventor_cbm_degradation" },
    { "eoc_glob:EOC_INVENTOR_CRAFTED_DEGRADATION", "xedra:dreams_inventors.inventor_crafted_degradation" },
    { "eoc_glob:EOC_INVENTOR_CRAFTED_GEAR", "xedra:dreams_inventors.inventor_crafted_gear" },
    { "eoc_glob:EOC_RandEnc_March_Lord_Hunting_Party", "xedra:labyrinth_world.randenc_march_lord_hunting_party" },
    { "eoc_glob:EOC_RandEnc_Roadstop_Jotunn", "xedra:labyrinth_world.randenc_roadstop_jotunn" },
    { "eoc_glob:EOC_RandEnc_XE_Wraiths_On_Dark_Nights", "xedra:labyrinth_world.randenc_xe_wraiths_on_dark_nights" },
    { "eoc_glob:EOC_XE_OMINOUS_FOG_WEATHER", "xedra:labyrinth_world.xe_ominous_fog_weather" },
    { "eoc_glob:EOC_Xedra_Evolved_RandEnc_remove", "xedra:labyrinth_world.evolved_randenc_remove" },
    { "eoc_glob:HYDRATING_GOUT_SYMPTOMS", "xedra:changeling_folk.hydrating_gout_symptoms" },
    { "eoc_glob:faeblood_hallu_light", "xedra:changeling_folk.faeblood_hallu_light" },
    { "eoc_glob:magic_weather_lightning", "xedra:conditions.magic_weather_lightning" },
    { "eoc_glob:magic_weather_thunder", "xedra:conditions.magic_weather_thunder" },
}

local RETIRED_TASKS = {
    { "xedra_evolved", "eoc:EOC_LIEUTENANT_SHADOW_WITHDRAWS_FOR_NOW" },
    { "xedra_evolved", "eoc:EOC_LIEUTENANT_SPAWN_SHADOW_MESSAGE" },
    { "xedra_evolved", "eoc:EOC_LIEUTENANT_SPAWN_SHADOW_NOW" },
    { "xedra_evolved", "eoc:EOC_SHADOW_SPAWN_CONDITIONS_XE_EFFECTS" },
}

for _, spec in ipairs(SCHEDULED_TASKS) do
    task_migrations.migrate_task("xedra_evolved", spec[1], spec[2])
end

for _, spec in ipairs(WORLD_RECURRING_TASKS) do
    task_migrations.migrate_task("xedra_evolved", spec[1], spec[2], {
        map_args = with_every_tick,
    })
end

task_migrations.migrate_task("xedra_evolved", "eoc:EOC_RESET_DREAM_COUNTER", "dda:character_needs.reset_dream_counter", {
    owner = "ccb",
    map_args = function()
        return {}
    end,
})

task_migrations.retire_tasks(RETIRED_TASKS)
