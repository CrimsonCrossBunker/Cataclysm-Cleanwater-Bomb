local ccb = require("ccb")
local hooks = require("ccb_hooks")
local core = require("logic.shared.core")
local formulas = require("logic.shared.formulas")
local services = ccb.services

ccb.runtime.handler("spell_stat_arvore_commune_with_nature_min_duration", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return ((((22845 + (core.spell_count(u, "ARVORE") * 2548)) + (core.skill(u, "gramarye") * 8165)) * formulas.scaling_factor(core.stat(u, "perception"))) * formulas.paraclesian_post_threshold_doubler(u, 1))
end)

ccb.runtime.handler("spell_stat_arvore_commune_with_nature_max_duration", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return ((((49285 + (core.spell_count(u, "ARVORE") * 5942)) + (core.skill(u, "gramarye") * 14953)) * formulas.scaling_factor(core.stat(u, "perception"))) * formulas.paraclesian_post_threshold_doubler(u, 1))
end)

ccb.runtime.handler("spell_stat_arvore_commune_with_nature_base_energy_cost", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((500 + (core.spell_count(u, "ARVORE") * (-8.2))) + (core.skill(u, "gramarye") * (-11))), 250))
end)

ccb.runtime.handler("spell_cast_arvore_condition_check_arvore_on_natural_terrain_condition", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return ((core.creature_snap(u) or {}).outside == true) and hooks.query("xedra:paraclesians.check_arvore_on_natural_terrain", { actor = u }) and hooks.query("xedra:paraclesians.check_arvore_in_the_wild", { actor = u })
end)

ccb.runtime.handler("spell_stat_arvore_cultivate_goblin_fruit_base_energy_cost", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((450 + (core.spell_count(u, "ARVORE") * (-4.2))) + (core.skill(u, "gramarye") * (-6))), 350))
end)

ccb.runtime.handler("spell_stat_arvore_cultivate_goblin_fruit_base_casting_time", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((180000 + (core.spell_count(u, "ARVORE") * (-986))) + (core.skill(u, "gramarye") * (-3185))), 6000))
end)

ccb.runtime.handler("spell_stat_arvore_tree_singing_spell_base_energy_cost", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((800 + (core.spell_count(u, "ARVORE") * (-15.7))) + (core.skill(u, "gramarye") * (-23))), 500))
end)

ccb.runtime.handler("spell_stat_arvore_tree_singing_spell_base_casting_time", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((360000 + (core.spell_count(u, "ARVORE") * (-1280))) + (core.skill(u, "gramarye") * (-6842))), 18000))
end)

ccb.runtime.handler("spell_stat_arvore_summon_preservation_container_min_duration", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (((51840000 + (core.spell_count(u, "ARVORE") * 1224000)) + (core.skill(u, "gramarye") * 4590000)) * formulas.scaling_factor(core.stat(u, "perception")))
end)

ccb.runtime.handler("spell_stat_arvore_summon_preservation_container_max_duration", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (((51840000 + (core.spell_count(u, "ARVORE") * 30240000)) + (core.skill(u, "gramarye") * 7560000)) * formulas.scaling_factor(core.stat(u, "perception")))
end)

ccb.runtime.handler("spell_stat_arvore_summon_preservation_container_base_energy_cost", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((800 + (core.spell_count(u, "ARVORE") * (-7.8))) + (core.skill(u, "gramarye") * (-12.5))), 300))
end)

ccb.runtime.handler("spell_stat_arvore_summon_preservation_container_base_casting_time", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((6000 + (core.spell_count(u, "ARVORE") * (-85.8))) + (core.skill(u, "gramarye") * (-127.6))), 1500))
end)

ccb.runtime.handler("spell_stat_arvore_summon_floral_boat_base_energy_cost", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((1000 + (core.spell_count(u, "ARVORE") * (-12.8))) + (core.skill(u, "gramarye") * (-25.5))), 600))
end)

ccb.runtime.handler("spell_stat_arvore_summon_floral_boat_base_casting_time", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((3000 + (core.spell_count(u, "ARVORE") * (-35.5))) + (core.skill(u, "gramarye") * (-78))), 100))
end)

ccb.runtime.handler("spell_stat_arvore_summon_briars_base_energy_cost", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((550 + (core.spell_count(u, "ARVORE") * 9.8)) + (core.skill(u, "gramarye") * (-15.2))), 250))
end)

ccb.runtime.handler("spell_stat_arvore_summon_briars_base_casting_time", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((150 + (core.spell_count(u, "ARVORE") * 2.1)) + (core.skill(u, "gramarye") * (-4.5))), 75))
end)

ccb.runtime.handler("spell_stat_arvore_growing_wood_walls_base_energy_cost", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((600 + (core.spell_count(u, "ARVORE") * 8.5)) + (core.skill(u, "gramarye") * (-18.4))), 350))
end)

ccb.runtime.handler("spell_stat_arvore_growing_wood_walls_base_casting_time", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((30000 + (core.spell_count(u, "ARVORE") * (-762))) + (core.skill(u, "gramarye") * (-1315))), 12000))
end)

ccb.runtime.handler("spell_stat_paraclesian_spell_dodge_bonus_arvore_min_duration", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (((20485 + (core.spell_count(u, "ARVORE") * 6712)) + (core.skill(u, "gramarye") * 9785)) * formulas.scaling_factor(core.stat(u, "perception")))
end)

ccb.runtime.handler("spell_stat_paraclesian_spell_dodge_bonus_arvore_max_duration", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (((39855 + (core.spell_count(u, "ARVORE") * 10235)) + (core.skill(u, "gramarye") * 21853)) * formulas.scaling_factor(core.stat(u, "perception")))
end)

ccb.runtime.handler("spell_stat_paraclesian_spell_dodge_bonus_arvore_base_energy_cost", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((600 + (core.spell_count(u, "ARVORE") * (-4.8))) + (core.skill(u, "gramarye") * (-6.7))), 400))
end)

ccb.runtime.handler("spell_stat_arvore_overgrowth_spell_base_energy_cost", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((1500 + (core.spell_count(u, "ARVORE") * (-19.7))) + (core.skill(u, "gramarye") * (-28.9))), 750))
end)

ccb.runtime.handler("spell_stat_arvore_overgrowth_spell_base_casting_time", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((500 + (core.spell_count(u, "ARVORE") * (-8.2))) + (core.skill(u, "gramarye") * (-12.6))), 250))
end)

ccb.runtime.handler("spell_stat_arvore_traverse_the_wilds_base_energy_cost", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((250 + (core.spell_count(u, "ARVORE") * 5.3)) + (core.skill(u, "gramarye") * (-7.6))), 80))
end)

ccb.runtime.handler("spell_stat_arvore_traverse_the_wilds_base_casting_time", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((250 + (core.spell_count(u, "ARVORE") * 4.1)) + (core.skill(u, "gramarye") * (-6.8))), 125))
end)

ccb.runtime.handler("spell_cast_arvore_forest_translocate_condition_check_arvore_in_the", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return ((core.creature_snap(u) or {}).outside == true) and hooks.query("xedra:paraclesians.check_arvore_in_the_forest", { actor = u }) and (not (core.at_om_location(u, "field")))
end)

ccb.runtime.handler("spell_stat_arvore_forest_translocate_attune_base_casting_time", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((2880000 + (core.spell_count(u, "ARVORE") * 59341)) + (core.skill(u, "gramarye") * (-98963))), 180000))
end)

ccb.runtime.handler("spell_stat_arvore_turn_into_tree_min_range", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.min((((3 + (core.spell_count(u, "ARVORE") * 0.45)) + (core.skill(u, "gramarye") * 0.8)) * formulas.scaling_factor(core.stat(u, "perception"))), 35))
end)

ccb.runtime.handler("spell_stat_arvore_turn_into_tree_base_energy_cost", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((1750 + (core.spell_count(u, "ARVORE") * 27.4)) + (core.skill(u, "gramarye") * (-38.1))), 850))
end)

ccb.runtime.handler("spell_stat_arvore_turn_into_tree_base_casting_time", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((200 + (core.spell_count(u, "ARVORE") * 2.1)) + (core.skill(u, "gramarye") * (-2.9))), 100))
end)

ccb.runtime.handler("spell_cast_arvore_turn_into_tree", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return ((core.creature_snap(u) or {}).outside == true)
end)

ccb.runtime.handler("spell_target_arvore_turn_into_tree", function(payload)
    local npc = (payload and payload.has_interlocutor and payload.interlocutor) or nil
    return ((core.creature_snap(npc) or {}).outside == true)
end)

ccb.runtime.handler("spell_stat_arvore_damage_zombies_heal_living_min_aoe", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.min((((2.5 + (core.spell_count(u, "ARVORE") * 0.65)) + (core.skill(u, "gramarye") * 1.1)) * formulas.scaling_factor(core.stat(u, "intelligence"))), 25))
end)

ccb.runtime.handler("spell_stat_arvore_damage_zombies_heal_living_base_energy_cost", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((2200 + (core.spell_count(u, "ARVORE") * 25.6)) + (core.skill(u, "gramarye") * (-37.9))), 1500))
end)

ccb.runtime.handler("spell_stat_arvore_damage_zombies_heal_living_base_casting_time", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((350 + (core.spell_count(u, "ARVORE") * 6.3)) + (core.skill(u, "gramarye") * (-8.6))), 100))
end)

ccb.runtime.handler("spell_stat_homullus_self_deception_spell_min_duration", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return ((360000 + (core.spell_level(u, "homullus_self_deception_spell") * 90000)) * formulas.scaling_factor(core.stat(u, "perception")))
end)

ccb.runtime.handler("spell_stat_shared_max_level_5", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (formulas.stat_to_level(u, "perception", 1))
end)

ccb.runtime.handler("spell_stat_homullus_invisible_to_humans_spell_min_aoe", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.min((((core.spell_level(u, "homullus_invisible_to_humans_spell") * 1) + 3) * formulas.scaling_factor(core.stat(u, "intelligence"))), 25))
end)

ccb.runtime.handler("spell_stat_homullus_invisible_to_humans_spell_min_duration", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return ((6000 + (core.spell_level(u, "homullus_invisible_to_humans_spell") * 3000)) * formulas.scaling_factor(core.stat(u, "intelligence")))
end)

ccb.runtime.handler("spell_stat_shared_max_level_2", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (formulas.stat_to_level(u, "intelligence", 1))
end)

ccb.runtime.handler("spell_stat_homullus_road_translocate_attune_base_casting_time", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (1440000 - math.max((core.spell_level(u, "homullus_road_translocate") * 108000), 90000))
end)

ccb.runtime.handler("spell_stat_ierde_tunnel_translocation_attune_base_casting_time", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (2880000 - math.max((core.spell_level(u, "ierde_tunnel_translocation_spell") * 108000), 180000))
end)

ccb.runtime.handler("spell_stat_ierde_earthen_shield_spell_min_duration", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (((core.spell_level(u, "ierde_earthen_shield_spell") * 1500) + 30000) * formulas.scaling_factor(core.stat(u, "strength")))
end)

ccb.runtime.handler("spell_stat_ierde_earthen_shield_spell_max_level", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (formulas.stat_to_level(u, "strength", 1))
end)

ccb.runtime.handler("spell_stat_ierde_entrap_target_in_stone_min_range", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (((core.spell_level(u, "ierde_entrap_target_in_stone") * 1.1) + 2) * formulas.scaling_factor(core.stat(u, "perception")))
end)

ccb.runtime.handler("spell_stat_salamander_fire_fly_base_casting_time", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((150 + (core.spell_count(u, "SALAMANDER") * (-3.9))) + (core.skill(u, "gramarye") * (-5.1))), 50))
end)

ccb.runtime.handler("spell_cast_salamander_fire_fly_field_fd_fire", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (core.char_in_field(u, "fd_fire")) == true
end)

ccb.runtime.handler("spell_stat_shared_max_level_4", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (formulas.stat_to_level(u, "dexterity", 1))
end)

ccb.runtime.handler("spell_stat_sylph_wind_translocation_attune_base_casting_time", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (1440000 - math.max((core.spell_level(u, "sylph_wind_translocation_spell") * 108000), 90000))
end)

ccb.runtime.handler("spell_stat_paraclesian_spell_dodge_bonus_min_duration", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (((core.spell_level(u, "paraclesian_spell_dodge_bonus") * 1800) + 21000) * formulas.scaling_factor(core.stat(u, "perception")))
end)

ccb.runtime.handler("spell_stat_paraclesian_spell_dodge_bonus_max_duration", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (((core.spell_level(u, "paraclesian_spell_dodge_bonus") * 4200) + 39000) * formulas.scaling_factor(core.stat(u, "perception")))
end)

ccb.runtime.handler("spell_stat_bloodthorne_druid_regain_blood_spell_base_energy_cost", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max((200 - (formulas.bloodthorn_druid_traits_sum(u) * 5)), 50))
end)

ccb.runtime.handler("spell_cast_bloodthorne_druid_regain_blood_spell_condition_check_arvore", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return hooks.query("xedra:paraclesians.check_arvore_on_natural_terrain", { actor = u }) or hooks.query("xedra:paraclesians.check_arvore_in_the_forest", { actor = u })
end)

ccb.runtime.handler("spell_stat_bloodthorne_druid_stop_bleeding_spell_base_energy_cost", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max((150 - (formulas.bloodthorn_druid_traits_sum(u) * 4)), 50))
end)

ccb.runtime.handler("spell_cast_bloodthorne_druid_stop_bleeding_spell_effect_body_part", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (core.has_effect(u, "bleed", "head")) or (core.has_effect(u, "bleed", "torso")) or (core.has_effect(u, "bleed", "arm_r")) or (core.has_effect(u, "bleed", "arm_l")) or (core.has_effect(u, "bleed", "leg_r")) or (core.has_effect(u, "bleed", "leg_l"))
end)

ccb.runtime.handler("spell_stat_bloodthorne_druid_prevent_vampirism_spell_min_duration", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (((61988 + (4381 * formulas.bloodthorn_druid_traits_sum(u))) + (2418 * core.sum_traits_cat(u, "ARVORE_ALCHEMY", "ALL"))) + (core.skill(u, "deduction") * 1542))
end)

ccb.runtime.handler("spell_stat_bloodthorne_druid_prevent_vampirism_spell_max_duration", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (((153153 + (13741 * formulas.bloodthorn_druid_traits_sum(u))) + (6791 * core.sum_traits_cat(u, "ARVORE_ALCHEMY", "ALL"))) + (core.skill(u, "deduction") * 3913))
end)

ccb.runtime.handler("spell_stat_bloodthorne_druid_prevent_vampirism_spell_base_energy_cost", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max((500 - (formulas.bloodthorn_druid_traits_sum(u) * 5)), 200))
end)

ccb.runtime.handler("spell_cast_bloodthorne_druid_prevent_vampirism_spell_condition_check", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return hooks.query("xedra:paraclesians.check_arvore_in_the_forest", { actor = u })
end)

ccb.runtime.handler("spell_stat_bloodthorne_druid_heal_from_spilled_blood_spell_min_aoe", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return ((1 + (0.2 * formulas.bloodthorn_druid_traits_sum(u))) + (0.05 * core.sum_traits_cat(u, "ARVORE_ALCHEMY", "ALL")))
end)

ccb.runtime.handler("spell_stat_bloodthorne_druid_heal_from_spilled_blood_spell_base_energy", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max((600 - (formulas.bloodthorn_druid_traits_sum(u) * 10)), 350))
end)

ccb.runtime.handler("spell_cast_bloodthorne_druid_heal_from_spilled_blood_spell_json_flag", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return ((core.creature_terrain_has_flag(u, "PLOWABLE")) or (core.creature_terrain_has_flag(u, "SHRUB")) or (core.creature_terrain_has_flag(u, "YOUNG"))) == true
end)

ccb.runtime.handler("spell_target_bloodthorne_druid_create_thorn_prison_spell_json_flag", function(payload)
    local npc = (payload and payload.has_interlocutor and payload.interlocutor) or nil
    return ((core.creature_terrain_has_flag(npc, "DIGGABLE")) or (core.creature_terrain_has_flag(npc, "YOUNG")) or (core.creature_terrain_has_flag(npc, "SHRUB"))) == true
end)

ccb.runtime.handler("spell_stat_changeling_autumn_touch_of_frailty_spell_min_duration_global", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (((562 + (core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_AUTUMN") * 185)) + (core.skill(u, "gramarye") * 253)) * ((core.global_num("global_what_is_the_season") == 3) and (3) or (1)))
end)

ccb.runtime.handler("spell_stat_changeling_autumn_touch_of_frailty_spell_max_duration_global", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (((1235 + (core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_AUTUMN") * 385)) + (core.skill(u, "gramarye") * 498)) * ((core.global_num("global_what_is_the_season") == 3) and (3) or (1)))
end)

ccb.runtime.handler("spell_stat_changeling_autumn_touch_of_frailty_spell_base_energy_cost", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((100 - (core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_AUTUMN") * 1)) - (core.skill(u, "gramarye") * 3)), 40))
end)

ccb.runtime.handler("spell_stat_changeling_autumn_scare_animals_spell_min_range", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.min(((2 + (core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_AUTUMN") * 0.4)) + (core.skill(u, "gramarye") * 0.6)), 10))
end)

ccb.runtime.handler("spell_stat_changeling_autumn_scare_animals_spell_base_energy_cost", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((150 - (core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_AUTUMN") * 3)) - (core.skill(u, "gramarye") * 6)), 50))
end)

ccb.runtime.handler("spell_stat_changeling_autumn_call_mists_spell_min_duration_global_what", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (((45812 + (core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_AUTUMN") * 7952)) + (core.skill(u, "gramarye") * 15371)) * ((core.global_num("global_what_is_the_season") == 1) and (0.6) or (1)))
end)

ccb.runtime.handler("spell_stat_changeling_autumn_call_mists_spell_max_duration_global_what", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (((91527 + (core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_AUTUMN") * 21685)) + (core.skill(u, "gramarye") * 39852)) * ((core.global_num("global_what_is_the_season") == 1) and (0.4) or (1)))
end)

ccb.runtime.handler("spell_stat_changeling_autumn_call_mists_spell_base_energy_cost_effect", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return ((core.effect_intensity(u, "effect_controlling_weather_fog") > (-1)) and (50) or (math.max(((400 - (core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_AUTUMN") * 6)) - (core.skill(u, "gramarye") * 10)), 150)))
end)

ccb.runtime.handler("spell_stat_changeling_autumn_call_mists_spell_base_casting_time_effect", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return ((core.effect_intensity(u, "effect_controlling_weather_fog") > (-1)) and (50) or (math.max(((6000 - (core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_AUTUMN") * 56)) - (core.skill(u, "gramarye") * 125)), 400)))
end)

ccb.runtime.handler("spell_stat_changeling_autumn_freeze_in_place_spell_base_energy_cost", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((600 - (core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_AUTUMN") * 7)) - (core.skill(u, "gramarye") * 12)), 250))
end)

ccb.runtime.handler("spell_stat_changeling_autumn_time_fells_mighty_warrior_min_duration", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (((2519 + (core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_AUTUMN") * 284)) + (core.skill(u, "gramarye") * 425)) * ((core.global_num("global_what_is_the_season") == 3) and (3) or (1)))
end)

ccb.runtime.handler("spell_stat_changeling_autumn_time_fells_mighty_warrior_max_duration", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (((5069 + (core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_AUTUMN") * 618)) + (core.skill(u, "gramarye") * 1114)) * ((core.global_num("global_what_is_the_season") == 3) and (3) or (1)))
end)

ccb.runtime.handler("spell_stat_changeling_autumn_time_fells_mighty_warrior_base_energy_cost", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((850 - (core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_AUTUMN") * 6)) - (core.skill(u, "gramarye") * 11)), 550))
end)

ccb.runtime.handler("spell_stat_changeling_spring_minor_restore_stamina_and_pain_spell_base", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((200 - (core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_SPRING") * 8)) - (core.skill(u, "gramarye") * 10)), 75))
end)

ccb.runtime.handler("spell_stat_changeling_spring_minor_restore_stamina_and_pain_spell_base_2", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((1500 - (core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_SPRING") * 25)) - (core.skill(u, "gramarye") * 50)), 150))
end)

ccb.runtime.handler("spell_stat_changeling_spring_summon_flower_warriors_spell_min_duration", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return ((3051 + (core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_SPRING") * 510)) + (core.skill(u, "gramarye") * 952))
end)

ccb.runtime.handler("spell_stat_changeling_spring_summon_flower_warriors_spell_max_duration", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return ((7512 + (core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_SPRING") * 1204)) + (core.skill(u, "gramarye") * 2185))
end)

ccb.runtime.handler("spell_stat_changeling_spring_summon_flower_warriors_spell_base_energy", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((500 - (core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_SPRING") * 6)) - (core.skill(u, "gramarye") * 10)), 200))
end)

ccb.runtime.handler("spell_stat_changeling_spring_remove_fatigue_and_sleep_deprivation_2", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((550 - (core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_SPRING") * 6)) - (core.skill(u, "gramarye") * 12)), 250))
end)

ccb.runtime.handler("spell_stat_changeling_spring_remove_fatigue_and_sleep_deprivation_spell", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((6000 - (core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_SPRING") * 75)) - (core.skill(u, "gramarye") * 125)), 500))
end)

ccb.runtime.handler("spell_stat_changeling_spring_summon_rain_shower_spell_min_duration", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return ((55653 + (core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_SPRING") * 14677)) + (core.skill(u, "gramarye") * 26749))
end)

ccb.runtime.handler("spell_stat_changeling_spring_summon_rain_shower_spell_max_duration", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return ((125650 + (core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_SPRING") * 20548)) + (core.skill(u, "gramarye") * 68740))
end)

ccb.runtime.handler("spell_stat_changeling_spring_summon_rain_shower_spell_base_energy_cost", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return ((core.effect_intensity(u, "effect_controlling_weather_rains") > (-1)) and (0) or (math.max(((500 - (core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_SPRING") * 4)) - (core.skill(u, "gramarye") * 8)), 250)))
end)

ccb.runtime.handler("spell_stat_changeling_spring_summon_rain_shower_spell_base_casting_time", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return ((core.effect_intensity(u, "effect_controlling_weather_rains") > (-1)) and (0) or (math.max(((45000 - (core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_SPRING") * 75)) - (core.skill(u, "gramarye") * 1000)), 6000)))
end)

ccb.runtime.handler("spell_stat_changeling_spring_healing_increase_while_outside_spell_min", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return ((84612 + (core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_SPRING") * 12952)) + (core.skill(u, "gramarye") * 38542))
end)

ccb.runtime.handler("spell_stat_changeling_spring_healing_increase_while_outside_spell_max", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return ((168524 + (core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_SPRING") * 34815)) + (core.skill(u, "gramarye") * 89851))
end)

ccb.runtime.handler("spell_stat_changeling_spring_healing_increase_while_outside_spell_base", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((800 - (core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_SPRING") * 8)) - (core.skill(u, "gramarye") * 15)), 450))
end)

ccb.runtime.handler("spell_stat_changeling_spring_healing_increase_while_outside_spell_base_2", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((2000 - (core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_SPRING") * 50)) - (core.skill(u, "gramarye") * 75)), 250))
end)

ccb.runtime.handler("spell_stat_changeling_summer_light_spell_min_duration_global_what_is", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (((38697 + (core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_SUMMER") * 9791)) + (core.skill(u, "gramarye") * 16250)) * ((core.global_num("global_what_is_the_season") == 4) and (0.6) or (1)))
end)

ccb.runtime.handler("spell_stat_changeling_summer_light_spell_max_duration_global_what_is", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (((91527 + (core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_SUMMER") * 26531)) + (core.skill(u, "gramarye") * 48615)) * ((core.global_num("global_what_is_the_season") == 4) and (0.4) or (1)))
end)

ccb.runtime.handler("spell_stat_changeling_summer_light_spell_base_energy_cost_effect", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return ((core.effect_intensity(u, "effect_changeling_summer_light") > (-1)) and (0) or (math.max(((100 - (core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_SUMMER") * 3)) - (core.skill(u, "gramarye") * 3)), 25)))
end)

ccb.runtime.handler("spell_stat_changeling_summer_light_fire_spell_base_energy_cost", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((75 - (core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_SUMMER") * 2)) - (core.skill(u, "gramarye") * 2)), 25))
end)

ccb.runtime.handler("spell_stat_changeling_summer_sun_glasses_spell_min_duration", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return ((58052 + (core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_SUMMER") * 10982)) + (core.skill(u, "gramarye") * 22365))
end)

ccb.runtime.handler("spell_stat_changeling_summer_sun_glasses_spell_max_duration", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return ((118521 + (core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_SUMMER") * 31825)) + (core.skill(u, "gramarye") * 81682))
end)

ccb.runtime.handler("spell_stat_changeling_summer_sun_glasses_spell_base_energy_cost", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((100 - (core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_SUMMER") * 3)) - (core.skill(u, "gramarye") * 3)), 25))
end)

ccb.runtime.handler("spell_stat_changeling_summer_absorb_strength_spell_min_duration", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return ((8064 + (core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_SUMMER") * 1351)) + (core.skill(u, "gramarye") * 4508))
end)

ccb.runtime.handler("spell_stat_changeling_summer_absorb_strength_spell_max_duration", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return ((14085 + (core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_SUMMER") * 3012)) + (core.skill(u, "gramarye") * 9981))
end)

ccb.runtime.handler("spell_stat_changeling_summer_absorb_strength_spell_base_energy_cost", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((250 - (core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_SUMMER") * 2)) - (core.skill(u, "gramarye") * 3)), 75))
end)

ccb.runtime.handler("spell_cast_changeling_summer_absorb_strength_spell", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (not (services.time_snapshot().season_id == string.lower("winter"))) or (((core.creature_snap(u) or {}).outside == true) and (not services.gameplay.environment.is_night()) and (services.time_snapshot().season_id == string.lower("winter")))
end)

ccb.runtime.handler("spell_stat_changeling_summer_run_for_long_periods_spell_base_energy_cost", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((450 - (core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_SUMMER") * 5)) - (core.skill(u, "gramarye") * 7)), 250))
end)

ccb.runtime.handler("spell_stat_changeling_summer_create_thunderstorm_spell_min_duration", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return ((42810 + (core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_SUMMER") * 11290)) + (core.skill(u, "gramarye") * 20576))
end)

ccb.runtime.handler("spell_stat_changeling_summer_create_thunderstorm_spell_max_duration", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return ((89750 + (core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_SUMMER") * 24916)) + (core.skill(u, "gramarye") * 49107))
end)

ccb.runtime.handler("spell_stat_changeling_summer_create_thunderstorm_spell_base_energy_cost", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((700 - (core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_SUMMER") * 4)) - (core.skill(u, "gramarye") * 8)), 400))
end)

ccb.runtime.handler("spell_stat_changeling_summer_create_thunderstorm_spell_base_casting_time", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((30000 - (core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_SUMMER") * 50)) - (core.skill(u, "gramarye") * 750)), 6000))
end)

ccb.runtime.handler("spell_stat_changeling_summer_ring_of_flames_spell_base_energy_cost", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return ((core.effect_intensity(u, "effect_changeling_summer_ring_of_flames") > (-1)) and (0) or (math.max(((750 - (core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_SUMMER") * 4)) - (core.skill(u, "gramarye") * 10)), 500)))
end)

ccb.runtime.handler("spell_stat_changeling_summer_combat_prowess_powerful_buff_spell_min", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return ((3845 + (core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_SUMMER") * 605)) + (core.skill(u, "gramarye") * 1285))
end)

ccb.runtime.handler("spell_stat_changeling_summer_combat_prowess_powerful_buff_spell_max", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return ((15315 + (core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_SUMMER") * 1405)) + (core.skill(u, "gramarye") * 2354))
end)

ccb.runtime.handler("spell_stat_changeling_summer_combat_prowess_powerful_buff_spell_base", function(payload)
    local u = (payload and payload.has_speaker and payload.speaker) or nil
    return (math.max(((800 - (core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_SUMMER") * 6)) - (core.skill(u, "gramarye") * 9)), 550))
end)
