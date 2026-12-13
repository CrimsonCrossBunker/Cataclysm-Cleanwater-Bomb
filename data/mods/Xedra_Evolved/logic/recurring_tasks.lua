local hooks = require("ccb_hooks")
local core = require("logic.shared.core")

local function rand_interval(lo, hi)
    return function()
        return core.rand_int(lo, hi)
    end
end

local function clamp_turns(v)
    local t = math.floor(v)
    if t < 1 then
        return 1
    end
    if t > 31536000 then
        return 31536000
    end
    return t
end

local CHARACTER_RECURRING = {
    {
        id = "xedra:vampire.blood_spiders_itch",
        interval = rand_interval(1500, 4500),
        deact_key = "eoc_deact:blood_spiders_itch",
        legacy_due_key = "__ccb_recurring_17771217660155274784",
    },
    {
        id = "xedra:labyrinth_world.xe_night_messages",
        interval = rand_interval(28800, 259200),
        deact_key = "eoc_deact:xe_night_messages",
        legacy_due_key = "__ccb_recurring_2218084111126175298",
    },
    {
        id = "xedra:labyrinth_world.xe_day_messages",
        interval = rand_interval(28800, 259200),
        deact_key = "eoc_deact:xe_day_messages",
        legacy_due_key = "__ccb_recurring_14360528052491259978",
    },
    {
        id = "xedra:labyrinth_world.xe_scraggy_boo_messages",
        interval = rand_interval(7200, 43200),
        deact_key = "eoc_deact:xe_scraggy-boo_messages",
        legacy_due_key = "__ccb_recurring_4071985721657736950",
    },
    {
        id = "xedra:labyrinth_world.xe_book_lies_carried",
        interval = rand_interval(1200, 2400),
        deact_key = "eoc_deact:xe_book_lies_carried",
        legacy_due_key = "__ccb_recurring_14394677851668179088",
    },
    {
        id = "xedra:labyrinth_world.xe_book_lies_carried_no_tick_down",
        interval = 60,
        deact_key = "eoc_deact:xe_book_lies_carried_no_tick_down",
        legacy_due_key = "__ccb_recurring_2233953008189120414",
    },
    {
        id = "xedra:changeling_folk.faeblood_hallu_hard",
        interval = rand_interval(1740, 1740),
        deact_key = "eoc_deact:faeblood_hallu_hard",
        legacy_due_key = "__ccb_recurring_15227493380946383894",
    },
    {
        id = "xedra:labyrinth_world.discover_jotunn",
        interval = 8,
        deact_key = "eoc_deact:EOC_discover_jotunn",
        legacy_due_key = "__ccb_recurring_12286773069406404614",
    },
    {
        id = "xedra:conditions.decrease_berserker",
        interval = 25,
        deact_key = "eoc_deact:DECREASE_BERSERKER",
        legacy_due_key = "__ccb_recurring_9086062859901344864",
    },
    {
        id = "xedra:changeling_folk.feeding_the_black_horse",
        interval = rand_interval(518400, 691200),
        deact_key = "eoc_deact:EOC_FEEDING_THE_BLACK_HORSE",
        legacy_due_key = "__ccb_recurring_3916825615572897110",
    },
    {
        id = "xedra:changeling_folk.xe_brownie_in_your_faction_base",
        interval = rand_interval(432000, 1036800),
        deact_key = "eoc_deact:EOC_XE_BROWNIE_IN_YOUR_FACTION_BASE",
        legacy_due_key = "__ccb_recurring_6552037281378293930",
    },
    {
        id = "xedra:dreams_inventors.xe_magic_bad_dreams",
        interval = rand_interval(1800, 7200),
        deact_key = "eoc_deact:EOC_XE_MAGIC_BAD_DREAMS",
        legacy_due_key = "__ccb_recurring_198441826295397350",
    },
    {
        id = "xedra:dreams_inventors.calorie_storage",
        interval = rand_interval(50, 70),
        deact_key = "eoc_deact:EOC_calorie_storage",
        legacy_due_key = "__ccb_recurring_3119094097204763342",
    },
    {
        id = "xedra:dreams_inventors.bio_inventor_book_burn_boost_vitamin_drain",
        interval = function(p)
            local actor = core.resolve_actor(p)
            local base = 660 - (core.effect_intensity(actor, "effect_burned_books") * 60)
            return clamp_turns(core.rand_int(base, base))
        end,
        deact_key = "eoc_deact:EOC_bio_inventor_book_burn_boost_vitamin_drain",
        legacy_due_key = "__ccb_recurring_16816665175231892744",
    },
    {
        id = "xedra:conditions.xe_magic_potential_conducts",
        interval = rand_interval(28800, 57600),
        deact_key = "eoc_deact:EOC_XE_MAGIC_POTENTIAL_CONDUCTS",
        legacy_due_key = "__ccb_recurring_8268664517085184190",
    },
    {
        id = "xedra:labyrinth_world.xe_nether_sorcery_requires_unlock_setup",
        interval = 1,
        deact_key = "eoc_deact:EOC_XE_NETHER_SORCERY_REQUIRES_UNLOCK_SETUP",
        legacy_due_key = "__ccb_recurring_17396883069616001218",
    },
    {
        id = "xedra:lilin_werewolf.scenario_revenant_periodic_fix_needs",
        interval = rand_interval(3600, 3600),
        deact_key = "eoc_deact:EOC_SCENARIO_REVENANT_PERIODIC_FIX_NEEDS",
        legacy_due_key = "__ccb_recurring_8693300701844538656",
    },
    {
        id = "xedra:vampire.dhampir_update_blood_spent_amounts",
        interval = 1,
        deact_key = "eoc_deact:EOC_DHAMPIR_UPDATE_BLOOD_SPENT_AMOUNTS",
        legacy_due_key = "__ccb_recurring_16232362486644159786",
    },
    {
        id = "xedra:vampire.dhampir_check_for_power_upgrades",
        interval = 3600,
        deact_key = "eoc_deact:EOC_DHAMPIR_CHECK_FOR_POWER_UPGRADES",
        legacy_due_key = "__ccb_recurring_10136357893432411296",
    },
    {
        id = "xedra:vampire.dhampir_weakness_bloodlust_checks",
        interval = rand_interval(900, 129600),
        deact_key = "eoc_deact:EOC_DHAMPIR_WEAKNESS_BLOODLUST_CHECKS",
        legacy_due_key = "__ccb_recurring_14691459311994084798",
    },
    {
        id = "xedra:conditions.gracken_convert_rads_to_calories",
        interval = rand_interval(75, 175),
        deact_key = "eoc_deact:EOC_GRACKEN_CONVERT_RADS_TO_CALORIES",
        legacy_due_key = "__ccb_recurring_13195416049623531174",
    },
    {
        id = "xedra:hedge_magic.eggsac_host",
        interval = rand_interval(18000, 432000),
        deact_key = "eoc_deact:eoc_eggsac_host",
        legacy_due_key = "__ccb_recurring_9935267170912387634",
    },
    {
        id = "xedra:changeling.manifest_destiny_goblin",
        interval = rand_interval(259200, 432000),
        deact_key = "eoc_deact:manifest_destiny_goblin",
        legacy_due_key = "__ccb_recurring_15984587943111653950",
    },
    {
        id = "xedra:changeling.manifested_destiny_goblin",
        interval = rand_interval(259200, 432000),
        deact_key = "eoc_deact:manifested_destiny_goblin",
        legacy_due_key = "__ccb_recurring_1017094183577156162",
    },
    {
        id = "xedra:monsters.manifest_destiny_spider",
        interval = rand_interval(259200, 432000),
        deact_key = "eoc_deact:manifest_destiny_spider",
        legacy_due_key = "__ccb_recurring_10182977316019776986",
    },
    {
        id = "xedra:monsters.manifested_destiny_spider",
        interval = rand_interval(259200, 432000),
        deact_key = "eoc_deact:manifested_destiny_spider",
        legacy_due_key = "__ccb_recurring_3071374234991293334",
    },
    {
        id = "xedra:changeling_folk.arvore_sun_foods_on_kcal",
        interval = rand_interval(60, 60),
        deact_key = "eoc_deact:EOC_ARVORE_SUN_FOODS_ON_KCAL",
        legacy_due_key = "__ccb_recurring_17608621953879419004",
    },
    {
        id = "xedra:changeling_folk.arvore_tree_singing_learn_recipes",
        interval = rand_interval(21600, 129600),
        deact_key = "eoc_deact:EOC_ARVORE_TREE_SINGING_LEARN_RECIPES",
        legacy_due_key = "__ccb_recurring_16645107004687574794",
    },
    {
        id = "xedra:changeling_folk.arvore_tree_reduce_thirst",
        interval = rand_interval(180, 180),
        deact_key = "eoc_deact:EOC_ARVORE_TREE_REDUCE_THIRST",
        legacy_due_key = "__ccb_recurring_6640095330777633426",
    },
    {
        id = "xedra:paraclesians.homullus_gain_bionic_power_in_cities",
        interval = 30,
        deact_key = "eoc_deact:EOC_HOMULLUS_GAIN_BIONIC_POWER_IN_CITIES",
        legacy_due_key = "__ccb_recurring_891661300030403476",
    },
    {
        id = "xedra:paraclesians.homullus_cut_off_further_homullus_mutations_2",
        interval = 600,
        deact_key = "eoc_deact:EOC_HOMULLUS_CUT_OFF_FURTHER_HOMULLUS_MUTATIONS_2",
        legacy_due_key = "__ccb_recurring_2096481607279858394",
    },
    {
        id = "xedra:paraclesians.homullus_doll_form_movement_counter_zero_checker",
        interval = 1,
        deact_key = "eoc_deact:EOC_HOMULLUS_DOLL_FORM_MOVEMENT_COUNTER_ZERO_CHECKER",
        legacy_due_key = "__ccb_recurring_10738414114735765848",
    },
    {
        id = "xedra:paraclesians.cannot_use_purifier",
        interval = 600,
        deact_key = "eoc_deact:EOC_PARACLESIANS_CANNOT_USE_PURIFIER",
        legacy_due_key = "__ccb_recurring_5551573791502683514",
    },
    {
        id = "xedra:paraclesians.salamander_near_fire_check_recurring",
        interval = rand_interval(60, 60),
        deact_key = "eoc_deact:EOC_SALAMANDER_NEAR_FIRE_CHECK_RECURRING",
        legacy_due_key = "__ccb_recurring_9421195306523562722",
    },
    {
        id = "xedra:changeling_folk.trow_while_mining",
        interval = 300,
        deact_key = "eoc_deact:EOC_TROW_WHILE_MINING",
        legacy_due_key = "__ccb_recurring_17901202441391635186",
    },
    {
        id = "xedra:vampire.blood_to_kcal",
        interval = rand_interval(3000, 4200),
        deact_key = "eoc_deact:eoc_vampire_blood_to_kcal",
        legacy_due_key = "__ccb_recurring_5777154163319956906",
    },
    {
        id = "xedra:vampire.need_living_blood_give_effect",
        interval = rand_interval(172800, 259200),
        deact_key = "eoc_deact:EOC_NEED_LIVING_BLOOD_GIVE_EFFECT",
        legacy_due_key = "__ccb_recurring_13808192938278517810",
    },
    {
        id = "xedra:vampire.blood_craving_start",
        interval = rand_interval(36000, 57600),
        deact_key = "eoc_deact:EOC_BLOOD_CRAVING_START",
        legacy_due_key = "__ccb_recurring_2008311238661550758",
    },
    {
        id = "xedra:conditions.no_fun_check",
        interval = rand_interval(2, 4),
        deact_key = "eoc_deact:EOC_NO_FUN_CHECK",
        legacy_due_key = "__ccb_recurring_7538612503928280680",
    },
    {
        id = "xedra:vampire.heal_in_dark",
        interval = 60,
        deact_key = "eoc_deact:EOC_VAMPIRE_HEAL_IN_DARK",
        legacy_due_key = "__ccb_recurring_11854879196277612160",
    },
    {
        id = "xedra:vampire.anathema_weakness_need_vampire_blood",
        interval = rand_interval(86400, 86400),
        deact_key = "eoc_deact:EOC_ANATHEMA_WEAKNESS_NEED_VAMPIRE_BLOOD",
        legacy_due_key = "__ccb_recurring_8529563430106181344",
    },
    {
        id = "xedra:vampire.anathema_weakness_need_vampire_blood_drain",
        interval = 1,
        deact_key = "eoc_deact:EOC_ANATHEMA_WEAKNESS_NEED_VAMPIRE_BLOOD_DRAIN",
        legacy_due_key = "__ccb_recurring_12163343021350198094",
    },
    {
        id = "xedra:lilin_werewolf.lilin_ruach_drain_self",
        interval = rand_interval(360, 360),
        deact_key = "eoc_deact:EOC_LILIN_RUACH_DRAIN_SELF",
        legacy_due_key = "__ccb_recurring_8689118946320731064",
    },
    {
        id = "xedra:lilin_werewolf.lilin_gain_powers_at_night_setup",
        interval = function()
            return clamp_turns(core.time_until_named("sunset", false))
        end,
        deact_key = "eoc_deact:EOC_LILIN_GAIN_POWERS_AT_NIGHT_SETUP",
        legacy_due_key = "__ccb_recurring_7541677165648671596",
    },
    {
        id = "xedra:lilin_werewolf.lilin_drain_ruach_increase_distance_fallback",
        interval = rand_interval(360, 360),
        deact_key = "eoc_deact:EOC_LILIN_DRAIN_RUACH_INCREASE_DISTANCE_FALLBACK",
        legacy_due_key = "__ccb_recurring_12988450193520565594",
    },
    {
        id = "xedra:lilin_werewolf.lilin_ruach_ui_updater",
        interval = 1,
        deact_key = "eoc_deact:EOC_LILIN_RUACH_UI_UPDATER",
        legacy_due_key = "__ccb_recurring_1849097859865389670",
    },
    {
        id = "xedra:lilin_werewolf.lilin_incremental_speed_boost",
        interval = rand_interval(86400, 86400),
        deact_key = "eoc_deact:EOC_LILIN_INCREMENTAL_SPEED_BOOST",
        legacy_due_key = "__ccb_recurring_4686369606398701906",
    },
    {
        id = "xedra:lilin_werewolf.lilin_plague_demon_proximity_plague_disease_enhancement_damage",
        interval = rand_interval(21600, 604800),
        deact_key = "eoc_deact:EOC_LILIN_PLAGUE_DEMON_PROXIMITY_PLAGUE_DISEASE_ENHANCEMENT_DAMAGE",
        legacy_due_key = "__ccb_recurring_17444391436344886408",
    },
    {
        id = "xedra:lilin_werewolf.lilin_plague_demon_proximity_plague_stealth_modifier_in_darkness",
        interval = rand_interval(21600, 604800),
        deact_key = "eoc_deact:EOC_LILIN_PLAGUE_DEMON_PROXIMITY_PLAGUE_STEALTH_MODIFIER_IN_DARKNESS",
        legacy_due_key = "__ccb_recurring_13075797169597978784",
    },
    {
        id = "xedra:lilin_werewolf.lilin_plague_demon_proximity_plague_disease_melee_strikes",
        interval = rand_interval(21600, 604800),
        deact_key = "eoc_deact:EOC_LILIN_PLAGUE_DEMON_PROXIMITY_PLAGUE_DISEASE_MELEE_STRIKES",
        legacy_due_key = "__ccb_recurring_5704863882906969066",
    },
    {
        id = "xedra:hedge_magic.hedge_activity_level_breaks_increase_healing_rate",
        interval = 1,
        deact_key = "eoc_deact:EOC_HEDGE_ACTIVITY_LEVEL_BREAKS_INCREASE_HEALING_RATE",
        legacy_due_key = "__ccb_recurring_49123687596638362",
    },
}

for _, spec in ipairs(CHARACTER_RECURRING) do
    hooks.every({
        id = spec.id,
        scope = "character",
        avatar_only = true,
        interval = spec.interval,
        deact_key = spec.deact_key,
        legacy_due_key = spec.legacy_due_key,
    })
end

local WORLD_RECURRING = {
    {
        id = "xedra:changeling_folk.faeblood_hallu_light",
        old_id = "faeblood_hallu_light",
        interval = rand_interval(1740, 1740),
    },
    {
        id = "xedra:dreams_inventors.eater_check",
        old_id = "EOC_EATER_CHECK",
        interval = rand_interval(43200, 259200),
        stop_when = function(p)
            if core.has_trait_bool(core.resolve_actor(p), "EATER_SIXTH_SENSE") then
                core.set_global("eoc_deact:EOC_EATER_CHECK", 1)
                return true
            end
            return false
        end,
    },
    {
        id = "xedra:labyrinth_world.evolved_randenc_remove",
        old_id = "EOC_Xedra_Evolved_RandEnc_remove",
        interval = 200,
    },
    {
        id = "xedra:labyrinth_world.randenc_roadstop_jotunn",
        old_id = "EOC_RandEnc_Roadstop_Jotunn",
        interval = 43400,
    },
    {
        id = "xedra:labyrinth_world.randenc_march_lord_hunting_party",
        old_id = "EOC_RandEnc_March_Lord_Hunting_Party",
        interval = 27600,
    },
    {
        id = "xedra:labyrinth_world.randenc_xe_wraiths_on_dark_nights",
        old_id = "EOC_RandEnc_XE_Wraiths_On_Dark_Nights",
        interval = 69480,
    },
    {
        id = "xedra:dreams_inventors.inventor_crafted_degradation",
        old_id = "EOC_INVENTOR_CRAFTED_DEGRADATION",
        interval = rand_interval(86400, 172800),
    },
    {
        id = "xedra:dreams_inventors.inventor_cbm_degradation",
        old_id = "EOC_INVENTOR_CBM_DEGRADATION",
        interval = rand_interval(86400, 172800),
    },
    {
        id = "xedra:dreams_inventors.inventor_crafted_gear",
        old_id = "EOC_INVENTOR_CRAFTED_GEAR",
        interval = rand_interval(300, 300),
    },
    {
        id = "xedra:vampire.charge_stormwrought_blood",
        old_id = "CHARGE_STORMWROUGHT_BLOOD",
        interval = 300,
        stop_when = function()
            local w = core.weather_id()
            if w ~= "portal_storm" and w ~= "distant_portal_storm" and w ~= "close_portal_storm" then
                core.set_global("eoc_deact:CHARGE_STORMWROUGHT_BLOOD", 1)
                return true
            end
            return false
        end,
    },
    {
        id = "xedra:changeling_folk.hydrating_gout_symptoms",
        old_id = "HYDRATING_GOUT_SYMPTOMS",
        interval = rand_interval(45, 75),
        stop_when = function(p)
            if not core.has_effect(core.resolve_actor(p), "xe_hydrating_gout") then
                core.set_global("eoc_deact:HYDRATING_GOUT_SYMPTOMS", 1)
                return true
            end
            return false
        end,
    },
    {
        id = "xedra:labyrinth_world.activate_anathema",
        old_id = "EOC_ACTIVATE_ANATHEMA",
        interval = 86400,
        stop_when = function()
            if core.global_num("Anathema_Activated") == 1 then
                core.set_global("eoc_deact:EOC_ACTIVATE_ANATHEMA", 1)
                return true
            end
            return false
        end,
    },
    {
        id = "xedra:labyrinth_world.anathema_withdraws_for_now",
        old_id = "EOC_ANATHEMA_WITHDRAWS_FOR_NOW",
        interval = 1,
    },
    {
        id = "xedra:changeling_courts.changeling_global_set_season_for_jmath",
        old_id = "EOC_CHANGELING_GLOBAL_SET_SEASON_FOR_JMATH",
        interval = 1,
    },
    {
        id = "xedra:conditions.magic_weather_thunder",
        old_id = "magic_weather_thunder",
        interval = 1,
        stop_when = function()
            local w = core.weather_id()
            if w ~= "magic_weather_thunder" and w ~= "magic_weather_lightning" then
                core.set_global("eoc_deact:magic_weather_thunder", 1)
                return true
            end
            return false
        end,
    },
    {
        id = "xedra:conditions.magic_weather_lightning",
        old_id = "magic_weather_lightning",
        interval = 1,
        stop_when = function()
            if core.weather_id() ~= "magic_weather_lightning" then
                core.set_global("eoc_deact:magic_weather_lightning", 1)
                return true
            end
            return false
        end,
    },
    {
        id = "xedra:labyrinth_world.xe_ominous_fog_weather",
        old_id = "EOC_XE_OMINOUS_FOG_WEATHER",
        interval = rand_interval(1209600, 2419200),
        stop_when = function()
            if core.global_num("xe_weather_ominous_fog_scenario") == 1 then
                core.set_global("eoc_deact:EOC_XE_OMINOUS_FOG_WEATHER", 1)
                return true
            end
            return false
        end,
    },
}

for _, spec in ipairs(WORLD_RECURRING) do
    hooks.every({
        id = spec.id,
        scope = "world",
        interval = spec.interval,
        start_key = "eoc_glob_started:" .. spec.old_id,
        deact_key = "eoc_deact:" .. spec.old_id,
        stop_when = spec.stop_when,
    })
end
