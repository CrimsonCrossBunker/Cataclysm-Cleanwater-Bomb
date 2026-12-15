local task_migrations = require("std.task_migrations")

local function with_every_tick(args)
    local out = {}
    for k, v in pairs(args) do
        out[k] = v
    end
    out.__ccb_every_tick = true
    return out
end

local function preserve_ley_tap_token(args)
    local token = args.token
    if token == nil and type(args.data) == "table" then
        token = args.data.token
    end
    local out = {}
    for k, v in pairs(args) do
        out[k] = v
    end
    if out.token == nil and token ~= nil then
        out.token = token
    end
    return out
end

local ACTOR_TASK_MIGRATIONS = {
    { "eoc:EOC_CLEANSING_FLAME_FIRE_FOOSTEPS_2", "magiclysm:arcane_schools.cleansing_flame_fire_foosteps_2" },
    { "eoc:EOC_CLEANSING_FLAME_FIRE_FOOSTEPS_CLEANUP", "magiclysm:arcane_schools.cleansing_flame_fire_foosteps_cleanup" },
    { "eoc:EOC_CONJURE_UPS_EFFECT_BEGIN", "magiclysm:conjuration_items.conjure_ups_effect_begin" },
    { "eoc:EOC_CONJURE_UPS_REMOVER", "magiclysm:conjuration_items.conjure_ups_remover" },
    { "eoc:EOC_DEMON_POSSESSION_REMOVE", "magiclysm:encounters_perks.demon_possession_remove" },
    { "eoc:EOC_DUST_REBORN_2", "magiclysm:conjuration_items.dust_reborn_2" },
    { "eoc:EOC_GIANT_GROWTH_MUTATION_REMOVE", "magiclysm:encounters_perks.giant_growth_mutation_remove" },
    { "eoc:EOC_IRON_ALLERGY_WEARING_IRON_FOLLOWUP", "magiclysm:conjuration_items.iron_allergy_wearing_iron_followup" },
    { "eoc:EOC_IRON_ALLERGY_WEARING_STEEL_FOLLOWUP", "magiclysm:conjuration_items.iron_allergy_wearing_steel_followup" },
    { "eoc:EOC_LOSE_CLOAK_OF_FROG_MUTATIONS", "magiclysm:encounters_perks.lose_cloak_of_frog_mutations" },
    { "eoc:EOC_LOSE_STAG_BEETLE_BOND", "magiclysm:conjuration_items.lose_stag_beetle_bond" },
    { "eoc:EOC_LOVES_SHINY_OBJECTS_FOLLOWUP", "magiclysm:conjuration_items.loves_shiny_objects_followup" },
    { "eoc:EOC_MAGICLYSM_SI_POST_TELEPORT_FOLLOWUP", "magiclysm:encounters_perks.si_post_teleport_followup" },
    { "eoc:EOC_MAGICLYSM_SI_PRE_TELEPORT_POST_TELEPORT_FOLLOWUP", "magiclysm:encounters_perks.si_pre_teleport_post_teleport_followup" },
    { "eoc:EOC_MAGICLYSM_WEARING_RING_OF_SUSTENANCE_FOLLOW_UP", "magiclysm:conjuration_items.wearing_ring_of_sustenance_follow_up" },
    { "eoc:EOC_SUMMON_MUSHROOMS", "magiclysm:conjuration_items.summon_mushrooms" },
    { "eoc:EOC_SUMMON_STAG_BEETLE", "magiclysm:conjuration_items.summon_stag_beetle" },
    { "reset_druid_bear", "magiclysm:druid_forms.reset_bear" },
    { "reset_druid_cougar", "magiclysm:druid_forms.reset_cougar" },
    { "reset_druid_deer", "magiclysm:druid_forms.reset_deer" },
    { "reset_druid_raven", "magiclysm:druid_forms.reset_raven" },
    { "choose_starting_druid_form", "magiclysm:druid_forms.choose_starting_form" },
    { "magiclysm_druid_training_due", "magiclysm:druid_forms.druid_training_due" },
    { "druid_whisper_leaves_due", "magiclysm:druid_spells.whisper_leaves_due" },
    { "druid_disinfectant_cleanup", "magiclysm:druid_spells.disinfectant_cleanup" },
    { "magiclysm_human_build_due", "magiclysm:heritage.human_build_due" },
    { "magiclysm_chronomancer_build_due", "magiclysm:heritage.chronomancer_build_due" },
    { "magiclysm_lost_faith_due", "magiclysm:scenarios.lost_faith_due" },
}

for _, entry in ipairs(ACTOR_TASK_MIGRATIONS) do
    task_migrations.migrate_task("magiclysm", entry[1], entry[2])
end

task_migrations.migrate_task(
    "magiclysm",
    "magiclysm_mana_to_bionic_power_tick",
    "magiclysm:bionics.mana_to_bionic_power_tick",
    { map_args = preserve_ley_tap_token }
)

task_migrations.migrate_task(
    "magiclysm",
    "eoc_glob:EOC_MANA_LEECH_PLAYER_NOT_WORN",
    "magiclysm:arcane_schools.mana_leech_player_not_worn",
    { map_args = with_every_tick }
)
