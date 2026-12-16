local ccb = require("ccb")
local core = require("logic.shared.core")
local formulas = require("logic.shared.formulas")
local services = ccb.services

ccb.runtime.handler("spell_cast_changeling_summer_combat_prowess_powerful_buff_spell_effect", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return not (core.has_effect(u, "effect_changeling_summer_combat_prowess_powerful_buff"))
end)

ccb.runtime.handler("spell_stat_changeling_summer_powerful_sunlight_spell_min_duration", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return ((595 + (core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_SUMMER") * 152)) + (core.skill(u, "gramarye") * 251))
end)

ccb.runtime.handler("spell_stat_changeling_summer_powerful_sunlight_spell_max_duration", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return ((1520 + (core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_SUMMER") * 382)) + (core.skill(u, "gramarye") * 601))
end)

ccb.runtime.handler("spell_stat_changeling_summer_powerful_sunlight_spell_base_energy_cost", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((900 - (core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_SUMMER") * 5)) - (core.skill(u, "gramarye") * 10)), 600))
end)

ccb.runtime.handler("spell_stat_changeling_winter_freeze_target_in_place_spell_min_range", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.min(((2 + (core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_WINTER") * 0.5)) + (core.skill(u, "gramarye") * 0.75)), 15))
end)

ccb.runtime.handler("spell_stat_changeling_winter_freeze_target_in_place_spell_min_duration", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (((251 + (core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_WINTER") * 245)) + (core.skill(u, "gramarye") * 350)) * ((core.global_num("global_what_is_the_season") == 2) and (0.6) or (1)))
end)

ccb.runtime.handler("spell_stat_changeling_winter_freeze_target_in_place_spell_max_duration", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (((652 + (core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_WINTER") * 555)) + (core.skill(u, "gramarye") * 791)) * ((core.global_num("global_what_is_the_season") == 2) and (0.4) or (1)))
end)

ccb.runtime.handler("spell_stat_changeling_winter_freeze_target_in_place_spell_base_energy", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((200 - (core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_WINTER") * 4)) - (core.skill(u, "gramarye") * 6)), 75))
end)

ccb.runtime.handler("spell_stat_changeling_winter_feign_death_spell_base_energy_cost_global", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((100 - core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_WINTER")) - (core.skill(u, "gramarye") * 2)), 40) * ((core.global_num("global_what_is_the_season") == 2) and (3) or (1)))
end)

ccb.runtime.handler("spell_stat_changeling_winter_stop_bleeding_spell_min_duration_global", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (((1812 + (core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_WINTER") * 582)) + (core.skill(u, "gramarye") * 1546)) * ((core.global_num("global_what_is_the_season") == 2) and (0.4) or (1)))
end)

ccb.runtime.handler("spell_stat_changeling_winter_stop_bleeding_spell_max_duration_global", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (((3521 + (core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_WINTER") * 1346)) + (core.skill(u, "gramarye") * 3646)) * ((core.global_num("global_what_is_the_season") == 2) and (0.4) or (1)))
end)

ccb.runtime.handler("spell_stat_changeling_winter_stop_bleeding_spell_base_energy_cost", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((200 - core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_WINTER")) - (core.skill(u, "gramarye") * 3)), 100))
end)

ccb.runtime.handler("spell_stat_changeling_winter_neutralize_morale_spell_min_duration", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (((2912 + (core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_WINTER") * 1582)) + (core.skill(u, "gramarye") * 3184)) * ((core.global_num("global_what_is_the_season") == 2) and (0) or (1)))
end)

ccb.runtime.handler("spell_stat_changeling_winter_neutralize_morale_spell_max_duration", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (((6952 + (core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_WINTER") * 4185)) + (core.skill(u, "gramarye") * 9052)) * ((core.global_num("global_what_is_the_season") == 2) and (0) or (1)))
end)

ccb.runtime.handler("spell_stat_changeling_winter_neutralize_morale_spell_base_energy_cost", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((500 - (core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_WINTER") * 2)) - (core.skill(u, "gramarye") * 4)), 350))
end)

ccb.runtime.handler("spell_stat_changeling_winter_hail_attack_spell_min_aoe", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.min(((2 + (core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_WINTER") * 0.2)) + (core.skill(u, "gramarye") * 0.4)), 10))
end)

ccb.runtime.handler("spell_stat_changeling_winter_hail_attack_spell_base_energy_cost", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((650 - (core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_WINTER") * 3)) - (core.skill(u, "gramarye") * 5)), 350))
end)

ccb.runtime.handler("spell_stat_changeling_winter_pure_area_darkness_spell_min_duration", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (((3985 + (core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_WINTER") * 1678)) + (core.skill(u, "gramarye") * 4985)) * ((core.global_num("global_what_is_the_season") == 2) and (0.3) or (1)))
end)

ccb.runtime.handler("spell_stat_changeling_winter_pure_area_darkness_spell_max_duration", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (((13347 + (core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_WINTER") * 6815)) + (core.skill(u, "gramarye") * 12085)) * ((core.global_num("global_what_is_the_season") == 2) and (0.2) or (1)))
end)

ccb.runtime.handler("spell_stat_changeling_winter_pure_area_darkness_spell_base_energy_cost", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((1300 - (core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_WINTER") * 8)) - (core.skill(u, "gramarye") * 20)), 700))
end)

ccb.runtime.handler("spell_stat_changeling_winter_pure_area_darkness_spell_base_casting_time", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((2000 - (core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_WINTER") * 10)) - (core.skill(u, "gramarye") * 50)), 500))
end)

ccb.runtime.handler("spell_stat_changeling_noble_movement_buffs_spell_min_duration", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (((core.sum_traits_cat(u, "FAIR_FOLK_NOBLE", "ALL") * 550) + (core.skill(u, "gramarye") * 3900)) + 22500)
end)

ccb.runtime.handler("spell_stat_changeling_noble_movement_buffs_spell_max_duration", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (((core.sum_traits_cat(u, "FAIR_FOLK_NOBLE", "ALL") * 1230) + (core.skill(u, "gramarye") * 8900)) + 69100)
end)

ccb.runtime.handler("spell_stat_changeling_noble_movement_buffs_spell_base_energy_cost", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((300 - (core.sum_traits_cat(u, "FAIR_FOLK_NOBLE", "ALL") * 2)) - (core.skill(u, "gramarye") * 25)), 100))
end)

ccb.runtime.handler("spell_stat_changeling_noble_movement_buffs_spell_base_casting_time", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((200 - (core.sum_traits_cat(u, "FAIR_FOLK_NOBLE", "ALL") * 2)) - (core.skill(u, "gramarye") * 10)), 50))
end)

ccb.runtime.handler("spell_stat_changeling_brownie_blink_indoors_spell_base_energy_cost", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((500 - (core.sum_traits_cat(u, "FAIR_FOLK_COMMONER_BROWNIE", "ALL") * 3)) - (core.skill(u, "gramarye") * 15)), 250))
end)

ccb.runtime.handler("spell_stat_changeling_brownie_blink_indoors_spell_base_casting_time", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((150 - (core.sum_traits_cat(u, "FAIR_FOLK_COMMONER_BROWNIE", "ALL") * 1)) - (core.skill(u, "gramarye") * 4)), 50))
end)

ccb.runtime.handler("spell_stat_changeling_teleport_home_spell_base_energy_cost", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((800 - (core.sum_traits_cat(u, "FAIR_FOLK_COMMONER_BROWNIE", "ALL") * 10)) - (core.skill(u, "gramarye") * 25)), 400))
end)

ccb.runtime.handler("spell_stat_changeling_teleport_home_spell_base_casting_time", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((100 - (core.sum_traits_cat(u, "FAIR_FOLK_COMMONER_BROWNIE", "ALL") * 3)) - (core.skill(u, "gramarye") * 5)), 25))
end)

ccb.runtime.handler("spell_stat_selkie_fog_cloak_spell_min_duration", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return ((((core.sum_traits_cat(u, "FAIR_FOLK_COMMONER_SELKIE", "ALL") * 560) + (core.skill(u, "gramarye") * 5120)) + 13540) * formulas.selkie_has_weather_mastery(u))
end)

ccb.runtime.handler("spell_stat_selkie_fog_cloak_spell_max_duration", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return ((((core.sum_traits_cat(u, "FAIR_FOLK_COMMONER_SELKIE", "ALL") * 1380) + (core.skill(u, "gramarye") * 12305)) + 49850) * formulas.selkie_has_weather_mastery(u))
end)

ccb.runtime.handler("spell_stat_selkie_fog_cloak_spell_base_energy_cost_effect_selkie_fog", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return ((core.effect_intensity(u, "effect_selkie_fog_cloak") > (-1)) and (0) or (math.max(((450 - (core.sum_traits_cat(u, "FAIR_FOLK_COMMONER_SELKIE", "ALL") * 5)) - (core.skill(u, "gramarye") * 15)), 100)))
end)

ccb.runtime.handler("spell_stat_selkie_fog_cloak_spell_base_casting_time", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((100 - core.sum_traits_cat(u, "FAIR_FOLK_COMMONER_SELKIE", "ALL")) - (core.skill(u, "gramarye") * 3)), 40))
end)

ccb.runtime.handler("spell_stat_selkie_change_weather_dense_fog_spell_min_duration", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return ((((core.sum_traits_cat(u, "FAIR_FOLK_COMMONER_SELKIE", "ALL") * 980) + (core.skill(u, "gramarye") * 3453)) + 20310) * formulas.selkie_has_weather_mastery(u))
end)

ccb.runtime.handler("spell_stat_selkie_change_weather_dense_fog_spell_max_duration", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return ((((core.sum_traits_cat(u, "FAIR_FOLK_COMMONER_SELKIE", "ALL") * 2415) + (core.skill(u, "gramarye") * 10275)) + 74775) * formulas.selkie_has_weather_mastery(u))
end)

ccb.runtime.handler("spell_stat_selkie_change_weather_dense_fog_spell_base_energy_cost", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return ((core.effect_intensity(u, "effect_controlling_weather_fog") > (-1)) and (50) or (math.max(((750 - (core.sum_traits_cat(u, "FAIR_FOLK_COMMONER_SELKIE", "ALL") * 3)) - (core.skill(u, "gramarye") * 25)), 400)))
end)

ccb.runtime.handler("spell_stat_selkie_change_weather_dense_fog_spell_base_casting_time", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((30000 - (core.sum_traits_cat(u, "FAIR_FOLK_COMMONER_SELKIE", "ALL") * 25)) - (core.skill(u, "gramarye") * 500)), 6000))
end)

ccb.runtime.handler("spell_stat_selkie_change_weather_rains_min_duration", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return ((((core.sum_traits_cat(u, "FAIR_FOLK_COMMONER_SELKIE", "ALL") * 1715) + (core.skill(u, "gramarye") * 6043)) + 35543) * formulas.selkie_has_weather_mastery(u))
end)

ccb.runtime.handler("spell_stat_selkie_change_weather_rains_max_duration", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return ((((core.sum_traits_cat(u, "FAIR_FOLK_COMMONER_SELKIE", "ALL") * 4226) + (core.skill(u, "gramarye") * 17981)) + 123379) * formulas.selkie_has_weather_mastery(u))
end)

ccb.runtime.handler("spell_stat_selkie_change_weather_rains_spell_base_energy_cost_effect", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return ((core.effect_intensity(u, "effect_controlling_weather_rains") > (-1)) and (0) or (math.max(((950 - (core.sum_traits_cat(u, "FAIR_FOLK_COMMONER_SELKIE", "ALL") * 3)) - (core.skill(u, "gramarye") * 25)), 450)))
end)

ccb.runtime.handler("spell_stat_selkie_change_weather_rains_spell_base_casting_time", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((60000 - (core.sum_traits_cat(u, "FAIR_FOLK_COMMONER_SELKIE", "ALL") * 45)) - (core.skill(u, "gramarye") * 1000)), 6000))
end)

ccb.runtime.handler("spell_stat_selkie_change_weather_rainstorm_spell_base_energy_cost", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return ((core.effect_intensity(u, "effect_controlling_weather_rainstorm") > (-1)) and (0) or (math.max(((1200 - (core.sum_traits_cat(u, "FAIR_FOLK_COMMONER_SELKIE", "ALL") * 4)) - (core.skill(u, "gramarye") * 25)), 600)))
end)

ccb.runtime.handler("spell_stat_selkie_change_weather_rainstorm_spell_base_casting_time", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((90000 - (core.sum_traits_cat(u, "FAIR_FOLK_COMMONER_SELKIE", "ALL") * 45)) - (core.skill(u, "gramarye") * 1000)), 9000))
end)

ccb.runtime.handler("spell_stat_selkie_change_weather_lightningstorm_spell_base_energy_cost", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return ((core.effect_intensity(u, "effect_controlling_weather_lightningstorm") > (-1)) and (50) or (math.max(((500 - core.sum_traits_cat(u, "FAIR_FOLK_COMMONER_SELKIE", "ALL")) - (core.skill(u, "gramarye") * 15)), 200)))
end)

ccb.runtime.handler("spell_stat_selkie_change_weather_lightningstorm_spell_base_casting_time", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((9000 - (core.sum_traits_cat(u, "FAIR_FOLK_COMMONER_SELKIE", "ALL") * 10)) - (core.skill(u, "gramarye") * 250)), 1000))
end)

ccb.runtime.handler("spell_stat_selkie_cultivate_goblin_fruit_base_energy_cost", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((450 - (core.sum_traits_cat(u, "FAIR_FOLK_COMMONER_SELKIE", "ALL") * 2)) - (core.skill(u, "gramarye") * 5)), 350))
end)

ccb.runtime.handler("spell_stat_selkie_cultivate_goblin_fruit_base_casting_time", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((180000 - (core.sum_traits_cat(u, "FAIR_FOLK_COMMONER_SELKIE", "ALL") * 2500)) - (core.skill(u, "gramarye") * 4500)), 100))
end)

ccb.runtime.handler("spell_stat_brownie_cultivate_goblin_fruit_base_energy_cost", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((450 - (core.sum_traits_cat(u, "FAIR_FOLK_COMMONER_BROWNIE", "ALL") * 2)) - (core.skill(u, "gramarye") * 5)), 350))
end)

ccb.runtime.handler("spell_stat_brownie_cultivate_goblin_fruit_base_casting_time", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((180000 - (core.sum_traits_cat(u, "FAIR_FOLK_COMMONER_BROWNIE", "ALL") * 2500)) - (core.skill(u, "gramarye") * 4500)), 100))
end)

ccb.runtime.handler("spell_stat_pooka_cultivate_goblin_fruit_base_energy_cost", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((450 - (core.sum_traits_cat(u, "FAIR_FOLK_COMMONER_POOKA", "ALL") * 2)) - (core.skill(u, "gramarye") * 5)), 350))
end)

ccb.runtime.handler("spell_stat_pooka_cultivate_goblin_fruit_base_casting_time", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((180000 - (core.sum_traits_cat(u, "FAIR_FOLK_COMMONER_POOKA", "ALL") * 2500)) - (core.skill(u, "gramarye") * 4500)), 100))
end)

ccb.runtime.handler("spell_stat_trow_cultivate_goblin_fruit_base_energy_cost", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((450 - (core.sum_traits_cat(u, "FAIR_FOLK_COMMONER_TROW", "ALL") * 2)) - (core.skill(u, "gramarye") * 5)), 350))
end)

ccb.runtime.handler("spell_stat_trow_cultivate_goblin_fruit_base_casting_time", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((180000 - (core.sum_traits_cat(u, "FAIR_FOLK_COMMONER_TROW", "ALL") * 2500)) - (core.skill(u, "gramarye") * 4500)), 100))
end)

ccb.runtime.handler("spell_stat_noble_cultivate_goblin_fruit_base_energy_cost", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((450 - (core.sum_traits_cat(u, "FAIR_FOLK_NOBLE", "ALL") * 2)) - (core.skill(u, "gramarye") * 5)), 350))
end)

ccb.runtime.handler("spell_stat_noble_cultivate_goblin_fruit_base_casting_time", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((180000 - (core.sum_traits_cat(u, "FAIR_FOLK_NOBLE", "ALL") * 2500)) - (core.skill(u, "gramarye") * 4500)), 100))
end)

ccb.runtime.handler("spell_stat_xedra_chronomancer_revert_wound_max_level", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (formulas.xedra_chronomancer_level(u, 1))
end)

ccb.runtime.handler("spell_stat_shared_max_level_3", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (formulas.dreamer_level(u, 1))
end)

ccb.runtime.handler("spell_stat_summon_winch_base_casting_time", function(payload)
    return (formulas.spell_time(180))
end)

ccb.runtime.handler("spell_stat_summon_winch_final_casting_time", function(payload)
    return (formulas.spell_time(6))
end)

ccb.runtime.handler("spell_stat_summon_winch_casting_time_increment", function(payload)
    return ((-1) * formulas.spell_time(180))
end)

ccb.runtime.handler("spell_stat_shared_base_casting_time", function(payload)
    return (formulas.spell_time(600))
end)

ccb.runtime.handler("spell_stat_xedra_dreamer_generate_accelerated_time_min_duration", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (((core.spell_level(u, "xedra_dreamer_generate_accelerated_time") + 1) * 750) * 100)
end)

ccb.runtime.handler("spell_stat_xedra_dreamer_generate_accelerated_time_base_energy_cost", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return ((core.effect_intensity(u, "effect_xedra_dreamer_generate_accelerated_time") > (-1)) and (0) or (200))
end)

ccb.runtime.handler("spell_stat_xedra_dreamer_generate_accelerated_time_base_casting_time", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return ((core.effect_intensity(u, "effect_xedra_dreamer_generate_accelerated_time") > (-1)) and (0) or (1500))
end)

ccb.runtime.handler("spell_stat_ethereal_wings_min_duration", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (((core.spell_level(u, "spell_ethereal_wings") + 1) * 500) * 100)
end)

ccb.runtime.handler("spell_stat_ethereal_wings_base_energy_cost", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return core.has_trait_bool(u, "ethereal_wings") and 0 or 200
end)

ccb.runtime.handler("spell_stat_ethereal_wings_base_casting_time", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return core.has_trait_bool(u, "ethereal_wings") and 0 or 2000
end)

ccb.runtime.handler("spell_stat_karma_arms_min_duration", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (((core.spell_level(u, "spell_karma_arms") + 1) * 500) * 100)
end)

ccb.runtime.handler("spell_stat_karma_arms_base_energy_cost", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return core.has_trait_bool(u, "karma_arms") and 0 or 200
end)

ccb.runtime.handler("spell_stat_karma_arms_base_casting_time", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return core.has_trait_bool(u, "karma_arms") and 0 or 2000
end)

ccb.runtime.handler("spell_stat_stalker_eyes_min_duration", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (((core.spell_level(u, "spell_stalker_eyes") + 1) * 1300) * 100)
end)

ccb.runtime.handler("spell_stat_stalker_eyes_base_energy_cost", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return core.has_trait_bool(u, "stalker_eyes") and 0 or 200
end)

ccb.runtime.handler("spell_stat_stalker_eyes_base_casting_time", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return core.has_trait_bool(u, "stalker_eyes") and 0 or 1000
end)

ccb.runtime.handler("spell_stat_devil_tail_min_duration", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (((core.spell_level(u, "spell_devil_tail") + 1) * 900) * 100)
end)

ccb.runtime.handler("spell_stat_devil_tail_base_energy_cost", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return core.has_trait_bool(u, "devil_tail") and 0 or 100
end)

ccb.runtime.handler("spell_stat_devil_tail_base_casting_time", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return core.has_trait_bool(u, "devil_tail") and 0 or 1500
end)

ccb.runtime.handler("spell_stat_dreamer_lucid_dreams_min_duration", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (((core.spell_level(u, "dreamer_lucid_dreams") + 1) * 700) * 100)
end)

ccb.runtime.handler("spell_stat_dreamer_lucid_dreams_base_energy_cost", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return core.has_trait_bool(u, "LUCID_DREAM") and 0 or 900
end)

ccb.runtime.handler("spell_stat_dreamer_lucid_dreams_base_casting_time", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return core.has_trait_bool(u, "LUCID_DREAM") and 0 or 1000
end)

ccb.runtime.handler("spell_cast_hedge_make_plants_grow", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return ((core.char_terrain_id(u) == "t_dirt") or (core.char_terrain_id(u) == "t_dirtmound")) == true
end)

ccb.runtime.handler("spell_stat_lilin_instant_heal_spell_base_energy_cost", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (1200 * formulas.lilin_has_ruach_efficiency(u))
end)

ccb.runtime.handler("spell_cast_lilin_drain_ruach", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return ((not ((core.creature_snap(u) or {}).outside == true)) and (not services.gameplay.environment.is_night())) or (not (not services.gameplay.environment.is_night()))
end)

ccb.runtime.handler("spell_stat_lilin_aoe_daze_spell_min_aoe", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return ((core.vitamin(u, "lilin_ruach_vitamin") / 500) + 6)
end)

ccb.runtime.handler("spell_stat_lilin_aoe_daze_spell_min_duration", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return ((core.vitamin(u, "lilin_ruach_vitamin") * 500) * (core.has_trait(u, "THRESH_LILIN") + 1))
end)

ccb.runtime.handler("spell_stat_lilin_aoe_daze_spell_max_duration", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return ((core.vitamin(u, "lilin_ruach_vitamin") * 1200) * (core.has_trait(u, "THRESH_LILIN") + 1))
end)

ccb.runtime.handler("spell_stat_lilin_aoe_daze_spell_base_energy_cost", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (160 * formulas.lilin_has_ruach_efficiency(u))
end)

ccb.runtime.handler("spell_stat_lilin_blinding_target_spell_min_range", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return ((core.vitamin(u, "lilin_ruach_vitamin") / 600) + 5)
end)

ccb.runtime.handler("spell_stat_lilin_blinding_target_spell_min_duration", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return ((core.vitamin(u, "lilin_ruach_vitamin") * 800) * (core.has_trait(u, "THRESH_LILIN") + 1))
end)

ccb.runtime.handler("spell_stat_lilin_blinding_target_spell_max_duration", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return ((core.vitamin(u, "lilin_ruach_vitamin") * 2400) * (core.has_trait(u, "THRESH_LILIN") + 1))
end)

ccb.runtime.handler("spell_stat_lilin_blinding_target_spell_base_energy_cost", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (120 * formulas.lilin_has_ruach_efficiency(u))
end)

ccb.runtime.handler("spell_cast_lilin_blinding_target_spell", function(payload)
    return not (not services.gameplay.environment.is_night())
end)

ccb.runtime.handler("spell_stat_lilin_mesmerize_target_spell_min_range", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return ((core.vitamin(u, "lilin_ruach_vitamin") / 750) + 3)
end)

ccb.runtime.handler("spell_stat_lilin_mesmerize_target_spell_base_energy_cost", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (320 * formulas.lilin_has_ruach_efficiency(u))
end)

ccb.runtime.handler("spell_stat_lilin_aoe_line_disease_spell_min_range", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return ((core.vitamin(u, "lilin_ruach_vitamin") / 400) + 6)
end)

ccb.runtime.handler("spell_stat_lilin_aoe_line_disease_spell_min_duration", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (100 + ((((core.vitamin(u, "lilin_ruach_vitamin") * 9) * ((core.has_trait(u, "INFIMMUNE") * 0.25) + 1)) * ((core.has_trait(u, "DISIMMUNE") * 0.25) + 1)) * ((core.has_trait(u, "LILIN_DISEASE_DAMAGE_STRIKES") * 0.35) + 1)))
end)

ccb.runtime.handler("spell_stat_lilin_aoe_line_disease_spell_max_duration", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (1500 + ((((core.vitamin(u, "lilin_ruach_vitamin") * 24) * ((core.has_trait(u, "INFIMMUNE") * 0.25) + 1)) * ((core.has_trait(u, "DISIMMUNE") * 0.25) + 1)) * ((core.has_trait(u, "LILIN_DISEASE_DAMAGE_STRIKES") * 0.35) + 1)))
end)

ccb.runtime.handler("spell_stat_lilin_base_energy_cost", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (240 * formulas.lilin_has_ruach_efficiency(u))
end)

ccb.runtime.handler("spell_stat_lilin_disease_enhancement_damage_spell_min_range", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return ((core.vitamin(u, "lilin_ruach_vitamin") / 350) + 7)
end)

ccb.runtime.handler("spell_stat_lilin_disease_enhancement_damage_spell_min_dot", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.min((((core.vitamin(u, "lilin_ruach_vitamin") / 12000) * (core.has_trait(u, "LILIN_DISEASE_DAMAGE_STRIKES") * 0.35)) + 1), 0.2))
end)

ccb.runtime.handler("spell_stat_lilin_disease_enhancement_damage_spell_max_dot", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.min((((core.vitamin(u, "lilin_ruach_vitamin") / 9000) * (core.has_trait(u, "LILIN_DISEASE_DAMAGE_STRIKES") * 0.35)) + 1), 0.5))
end)

ccb.runtime.handler("spell_stat_lilin_disease_enhancement_damage_spell_min_duration", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (100 + ((((core.vitamin(u, "lilin_ruach_vitamin") * 3) * ((core.has_trait(u, "INFIMMUNE") * 0.25) + 1)) * ((core.has_trait(u, "DISIMMUNE") * 0.25) + 1)) * ((core.has_trait(u, "LILIN_DISEASE_DAMAGE_STRIKES") * 0.35) + 1)))
end)

ccb.runtime.handler("spell_stat_lilin_disease_enhancement_damage_spell_max_duration", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (1500 + ((((core.vitamin(u, "lilin_ruach_vitamin") * 9) * ((core.has_trait(u, "INFIMMUNE") * 0.25) + 1)) * ((core.has_trait(u, "DISIMMUNE") * 0.25) + 1)) * ((core.has_trait(u, "LILIN_DISEASE_DAMAGE_STRIKES") * 0.35) + 1)))
end)

ccb.runtime.handler("spell_stat_lilin_disease_enhancement_damage_spell_base_energy_cost", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (180 * formulas.lilin_has_ruach_efficiency(u))
end)

ccb.runtime.handler("spell_stat_lilin_avoid_sleep_spell_base_energy_cost", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (300 * formulas.lilin_has_ruach_efficiency(u))
end)

ccb.runtime.handler("spell_cast_lilin_avoid_sleep_spell", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (((core.char_snap(u) or {}).needs or {}).sleepiness or 0) > 200
end)

ccb.runtime.handler("spell_stat_lilin_change_weather_fog_spell_min_duration", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return ((45000 + (core.vitamin(u, "lilin_ruach_vitamin") * 10)) + (((core.moon_phase() > 4) and (core.moon_phase() - 4) or ((core.moon_phase() - 4) * (-1))) * 36000))
end)

ccb.runtime.handler("spell_stat_lilin_change_weather_fog_spell_max_duration", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return ((180000 + ((core.vitamin(u, "lilin_ruach_vitamin") / 3) * 100)) + (((core.moon_phase() > 4) and (core.moon_phase() - 4) or ((core.moon_phase() - 4) * (-1))) * 60000))
end)

ccb.runtime.handler("spell_cast_shared", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return core.vitamin(u, "human_blood_vitamin") > (-500)
end)

ccb.runtime.handler("spell_stat_vampire_fear_gaze_spell_min_range", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.min(((((3 + (formulas.vampire_total_tier_one_traits(u) * 0.2)) + (formulas.vampire_total_tier_two_traits(u) * 0.33)) + (formulas.vampire_total_tier_three_traits(u) * 0.5)) + (formulas.vampire_total_tier_four_traits_plus_potence(u) * 0.75)), 12))
end)

ccb.runtime.handler("spell_stat_xe_werewolf_summon_fog_spell_min_duration", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.min((((((18652 + (formulas.werewolf_tier_one_traits(u) * 950)) + (formulas.werewolf_tier_two_traits(u) * 1812)) + (formulas.werewolf_tier_three_traits(u) * 2750)) + (formulas.werewolf_tier_four_traits(u) * 4185)) + (formulas.werewolf_tier_five_traits(u) * 6852)), 360000))
end)

ccb.runtime.handler("spell_stat_xe_werewolf_summon_fog_spell_max_duration", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.min((((((31850 + (formulas.werewolf_tier_one_traits(u) * 2150)) + (formulas.werewolf_tier_two_traits(u) * 3950)) + (formulas.werewolf_tier_three_traits(u) * 5510)) + (formulas.werewolf_tier_four_traits(u) * 9521)) + (formulas.werewolf_tier_five_traits(u) * 15705)), 900000))
end)

ccb.runtime.handler("spell_stat_xe_werewolf_summon_fog_spell_base_energy_cost_effect", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return ((core.effect_intensity(u, "effect_controlling_weather_fog") > (-1)) and (0) or (500))
end)
