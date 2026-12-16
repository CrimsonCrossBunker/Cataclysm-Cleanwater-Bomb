local ccb = require("ccb")
local hooks = require("ccb_hooks")
local core = require("logic.shared.core")
local services = ccb.services

local NOOP_IMPACTS = {
    "spell_impact_vampire_suck_vampire_bite",
    "spell_impact_vampire_bat_form_fly_upward_vampire_bat_form_ascend",
    "spell_impact_arvore_sun_foods_on_spell_sun_foods_on_kcal",
    "spell_impact_arvore_reduce_thirst_spell_arvore_tree_reduce_thirst_dep",
}

for _, handler_name in ipairs(NOOP_IMPACTS) do
    ccb.runtime.handler(handler_name, function() end)
end

local SELF_IMPACT_HOOKS = {
    spell_impact_increase_berserking_increase_berserker = "xedra:dreams_inventors.increase_berserker",
    spell_impact_vampire_anathema_react_to_hit_anathema_buff_on_hit = "xedra:labyrinth_world.anathema_buff_on_hit",
    spell_impact_mon_shabriri_blind_spell_reduce_anger_shabriri_reduce_anger = "xedra:lilin_werewolf.shabriri_reduce_anger",
    spell_impact_arvore_commune_with_nature = "xedra:paraclesians.commune_with_nature",
    spell_impact_arvore_tree_singing_spell = "xedra:changeling_folk.arvore_tree_singing",
    spell_impact_arvore_summon_floral_boat_arvore_summon_floral_boat_check = "xedra:changeling_folk.arvore_summon_floral_boat_check",
    spell_impact_arvore_summon_briars_arvore_briars_selector = "xedra:changeling_folk.arvore_briars_selector",
    spell_impact_arvore_growing_wood_walls_growing_wood_walls_selector = "xedra:changeling_folk.growing_wood_walls_selector",
    spell_impact_paraclesian_spell_dodge_bonus_apply_paraclesian_dodge_bonus = "xedra:paraclesians.apply_paraclesian_dodge_bonus",
    spell_impact_arvore_perennial_rebirth_spell_perennial_rebirth_initial = "xedra:changeling_folk.perennial_rebirth_initial_check",
    spell_impact_arvore_overgrowth_spell = "xedra:changeling_folk.arvore_overgrowth",
    spell_impact_arvore_traverse_the_wilds_arvore_walk_wilds_teleport_check = "xedra:changeling_folk.arvore_walk_wilds_teleport_check",
    spell_impact_homullus_self_deception_spell = "xedra:paraclesians.homullus_self_deception",
    spell_impact_homullus_cultivate_goblin_fruit_homullus_goblin_fruit = "xedra:paraclesians.homullus_goblin_fruit",
    spell_impact_homullus_road_translocate_spell_homullus_all_roads = "xedra:paraclesians.homullus_all_roads_translocate_check",
    spell_impact_homullus_road_translocate_attune_homullus_all_roads = "xedra:paraclesians.homullus_all_roads_attunement_check",
    spell_impact_ierde_no_sleep_meditate_spell = "xedra:paraclesians.ierde_no_sleep_meditate",
    spell_impact_ierde_tunnel_translocation_spell_ierde_tunnel_translocate = "xedra:paraclesians.ierde_tunnel_translocate_check",
    spell_impact_ierde_tunnel_translocation_attune_ierde_tunnel_attunement = "xedra:paraclesians.ierde_tunnel_attunement_check",
    spell_impact_ierde_cultivate_goblin_fruit_ierde_goblin_fruit = "xedra:paraclesians.ierde_goblin_fruit",
    spell_impact_ierde_iron_armor_spell = "xedra:paraclesians.ierde_iron_armor_spell",
    spell_impact_ierde_reveal_earth_map_spell_ierde_reveal_map = "xedra:paraclesians.ierde_reveal_map",
    spell_impact_ierde_reshape_the_earth_spell_reshape_the_earth_selector = "xedra:paraclesians.reshape_the_earth_selector",
    spell_impact_ierde_earthen_shield_spell = "xedra:paraclesians.ierde_earthen_shield_spell",
    spell_impact_salamander_fire_fly = "xedra:paraclesians.salamander_fire_fly",
    spell_impact_sylph_reveal_overmap_spell = "xedra:paraclesians.sylph_reveal_overmap",
    spell_impact_sylph_cultivate_goblin_fruit_sylph_goblin_fruit = "xedra:paraclesians.sylph_goblin_fruit",
    spell_impact_sylph_massive_lightning_bolt_spell = "xedra:paraclesians.sylph_massive_lightning_bolt",
    spell_impact_sylph_wind_translocation_spell_sylph_wind_translocate_check = "xedra:paraclesians.sylph_wind_translocate_check",
    spell_impact_sylph_wind_translocation_attune_sylph_wind_attunement_check = "xedra:paraclesians.sylph_wind_attunement_check",
    spell_impact_undine_cultivate_goblin_fruit_undine_goblin_fruit = "xedra:paraclesians.undine_goblin_fruit",
    spell_impact_undine_drag_inward_spell_undine_drag_inward_selector = "xedra:paraclesians.undine_drag_inward_selector",
    spell_impact_shared_migrate_spell = "xedra:conditions.migrate_spell",
    spell_impact_arvore_forest_mapping_spell_gain_commune_oaks = "xedra:changeling_folk.gain_commune_oaks",
    spell_impact_consume_human_blood = "xedra:vampire.consume_human_blood",
    spell_impact_bloodthorne_druid_stop_bleeding_spell = "xedra:vampire.bloodthorne_druid_stop_bleeding",
    spell_impact_bloodthorne_druid_heal_from_spilled_blood_spell = "xedra:vampire.bloodthorne_druid_heal_from_spilled_blood",
    spell_impact_changeling_autumn_harm_and_stun_robots_spell_set_yrax = "xedra:changeling_courts.xe_changeling_set_yrax_attention_variable",
    spell_impact_changeling_autumn_call_mists_spell_changeling_autumn = "xedra:changeling_courts.changeling_autumn_change_weather_dense_fog",
    spell_impact_changeling_spring_minor_restore_stamina_and_pain_spell = "xedra:changeling_courts.changeling_spring_minor_restore_stamina_and_pain",
    spell_impact_changeling_spring_summon_flower_warriors_spell = "xedra:changeling_courts.changeling_spring_summon_flower_warriors",
    spell_impact_changeling_spring_remove_fatigue_and_sleep_deprivation = "xedra:changeling_courts.changeling_spring_remove_fatigue_and_sleep_deprivation_initiate",
    spell_impact_changeling_spring_summon_rain_shower_spell = "xedra:changeling_courts.changeling_spring_summon_rain_shower",
    spell_impact_changeling_summer_light_spell_changeling_summer_light = "xedra:changeling_courts.changeling_summer_light_initiate",
    spell_impact_changeling_summer_light_fire_spell_changeling_summer_light = "xedra:changeling_courts.changeling_summer_light_fire_initiate",
    spell_impact_changeling_summer_run_for_long_periods_spell = "xedra:changeling_courts.changeling_summer_run_for_long_periods",
    spell_impact_changeling_summer_create_thunderstorm_spell_changeling = "xedra:changeling_courts.changeling_summer_create_thunderstorm_initiate",
    spell_impact_changeling_summer_combat_prowess_powerful_buff_spell = "xedra:changeling_courts.changeling_summer_combat_prowess_powerful_buff_initiate",
    spell_impact_changeling_summer_powerful_sunlight_spell_changeling = "xedra:changeling_courts.changeling_summer_powerful_sunlight_initiate",
    spell_impact_changeling_winter_feign_death_spell = "xedra:changeling_courts.changeling_winter_feign_death",
    spell_impact_changeling_winter_neutralize_morale_spell = "xedra:changeling_courts.changeling_winter_neutralize_morale",
    spell_impact_changeling_winter_hail_attack_spell = "xedra:changeling_courts.changeling_winter_hail_attack",
    spell_impact_changeling_winter_pure_area_darkness_spell = "xedra:changeling_courts.changeling_winter_pure_area_darkness",
    spell_impact_changeling_brownie_blink_indoors_spell_brownie_indoor_blink = "xedra:changeling_folk.brownie_indoor_blink",
    spell_impact_changeling_teleport_home_spell_brownie_home_teleport = "xedra:changeling_folk.brownie_home_teleport_actual_teleport",
    spell_impact_selkie_fog_cloak_spell = "xedra:changeling_folk.selkie_fog_cloak",
    spell_impact_selkie_change_weather_dense_fog_spell = "xedra:changeling_folk.selkie_change_weather_dense_fog",
    spell_impact_selkie_change_weather_rains_spell = "xedra:changeling_folk.selkie_change_weather_rains",
    spell_impact_selkie_change_weather_rainstorm_spell = "xedra:changeling_folk.selkie_change_weather_rainstorm",
    spell_impact_selkie_change_weather_lightningstorm_spell = "xedra:changeling_folk.selkie_change_weather_lightningstorm",
    spell_impact_selkie_cultivate_goblin_fruit_selkie_goblin_fruit = "xedra:changeling_folk.selkie_goblin_fruit",
    spell_impact_brownie_cultivate_goblin_fruit_brownie_goblin_fruit = "xedra:changeling_folk.brownie_goblin_fruit",
    spell_impact_pooka_cultivate_goblin_fruit_pooka_goblin_fruit = "xedra:changeling_folk.pooka_goblin_fruit",
    spell_impact_trow_cultivate_goblin_fruit_trow_goblin_fruit = "xedra:changeling_folk.trow_goblin_fruit",
    spell_impact_noble_cultivate_goblin_fruit_noble_goblin_fruit = "xedra:changeling_courts.noble_goblin_fruit",
    spell_impact_xedra_chronomancer_revert_wound_xedra_damage_reversal = "xedra:chronomancer.damage_reversal",
    spell_impact_call_daffodil = "xedra:changeling_folk.call_daffodil",
    spell_impact_boann_retaliation = "xedra:changeling_folk.boann_retaliation",
    spell_impact_summon_winch_winch_initial = "xedra:conditions.winch_initial",
    spell_impact_dreamer_artifact_dreamer_artifact_spawn = "xedra:dreams_inventors.dreamer_artifact_spawn",
    spell_impact_xedra_dreamer_generate_accelerated_time_generate = "xedra:dreams_inventors.generate_accelerated_time_initiate",
    spell_impact_ethereal_wings_ethereal_wings_initiate = "xedra:labyrinth_world.ethereal_wings_initiate",
    spell_impact_karma_arms_karma_arms_initiate = "xedra:labyrinth_world.karma_arms_initiate",
    spell_impact_stalker_eyes_stalker_eyes_initiate = "xedra:labyrinth_world.stalker_eyes_initiate",
    spell_impact_devil_tail_devil_tail_initiate = "xedra:labyrinth_world.devil_tail_initiate",
    spell_impact_dreamer_lucid_dreams_lucid_dream_switch = "xedra:hedge_magic.lucid_dream_switch",
    spell_impact_eat_dreamdross_fun_1_eater_dross_fun_1 = "xedra:dreams_inventors.eater_dross_fun_1",
    spell_impact_eat_dreamdross_fun_2_eater_dross_fun_2 = "xedra:dreams_inventors.eater_dross_fun_2",
    spell_impact_eat_dreamdross_fun_3_eater_dross_fun_3 = "xedra:dreams_inventors.eater_dross_fun_3",
    spell_impact_hedge_make_plants_grow = "xedra:hedge_magic.hedge_make_plants_grow",
    spell_impact_hedge_light_fire = "xedra:hedge_magic.hedge_light_fire",
    spell_impact_hedge_see_fae_necklace = "xedra:hedge_magic.hedge_see_fae_necklace",
    spell_impact_hedge_stunning_spell = "xedra:hedge_magic.hedge_stunning_spell",
    spell_impact_hedge_clairvoyance_cone = "xedra:hedge_magic.hedge_clairvoyance_cone",
    spell_impact_hedge_hide_in_forest = "xedra:hedge_magic.hedge_hide_in_forest",
    spell_impact_hedge_turn_into_bear_hedge_turn_into_bear_spawn_item = "xedra:hedge_magic.hedge_turn_into_bear_spawn_item",
    spell_impact_hedge_walk_on_water = "xedra:hedge_magic.hedge_walk_on_water",
    spell_impact_hedge_bless_steel_weapon = "xedra:hedge_magic.hedge_bless_steel_weapon",
    spell_impact_hedge_astral_projection = "xedra:hedge_magic.hedge_astral_projection",
    spell_impact_hedge_astral_projection_return_hedge_astral_projection = "xedra:hedge_magic.hedge_astral_projection_deactivate",
    spell_impact_hedge_scare_shabriri = "xedra:hedge_magic.hedge_scare_shabriri",
    spell_impact_lilin_instant_heal_spell = "xedra:lilin_werewolf.lilin_instant_heal",
    spell_impact_lilin_aoe_daze_spell = "xedra:lilin_werewolf.lilin_aoe_daze",
    spell_impact_lilin_avoid_sleep_spell = "xedra:lilin_werewolf.lilin_avoid_sleep",
    spell_impact_lilin_change_weather_fog_spell_lilin_change_weather_dense = "xedra:lilin_werewolf.lilin_change_weather_dense_fog",
    spell_impact_xe_nether_sorcery_summon_kreck_pack = "xedra:labyrinth_world.xe_nether_sorcery_summon_kreck_pack",
    spell_impact_vampire_smell_nearby_blood_spell_vampire_scent_blood = "xedra:vampire.scent_blood_activated",
    spell_impact_vampire_commune_with_night_spell_commune_night_map = "xedra:vampire.commune_night_map",
    spell_impact_blood_heal_bloodheal_activated = "xedra:vampire.bloodheal_activated",
    spell_impact_vampire_earth_slumber_spell_vampire_earth_slumber_activated = "xedra:vampire.earth_slumber_activated",
    spell_impact_vampire_torpor_vampire_torpor_activated = "xedra:vampire.torpor_activated",
    spell_impact_vampire_mist_form_pass_through_doors_and_windows_vampire = "xedra:vampire.mist_form_seep_through_door_window",
    spell_impact_vampire_invisible_in_dark = "xedra:vampire.invisible_in_dark",
    spell_impact_mentor_vanish = "xedra:conditions.mentor_vanish",
    spell_impact_blood_cost_familiar_attempt_horse_familiar = "xedra:changeling_folk.attempt_horse_familiar",
    spell_impact_feed_arion_feed_horse_familiar = "xedra:changeling_folk.feed_horse_familiar",
    spell_impact_xe_werewolf_summon_fog_spell = "xedra:lilin_werewolf.werewolf_summon_fog",
}

for handler_name, hook_id in pairs(SELF_IMPACT_HOOKS) do
    ccb.runtime.handler(handler_name, function(payload)
        return hooks.call(hook_id, {
            actor = payload and (payload.target_creature or payload.caster) or nil,
            target = payload and payload.caster or nil,
            spell_level = payload and payload.level or 0,
        })
    end)
end

local TARGETED_IMPACT_HOOKS = {
    spell_impact_perk_gracken_friendship_aggression_perk_gracken_friendship = "xedra:conditions.perk_gracken_friendship_aggression_adjustment",
    spell_impact_mon_xe_strange_brownie_open_conversation_xe_strange_event = "xedra:changeling_folk.xe_strange_event_brownie_conversation",
    spell_impact_mon_vampire_fear_gaze_xe_vampire_monster_fear_gaze = "xedra:vampire.xe_vampire_monster_fear_gaze",
    spell_impact_solar_spirit_flare_spell_monster_solar_spirit_aoe_flare = "xedra:dreams_inventors.solar_spirit_aoe_flare",
    spell_impact_arvore_turn_into_tree_arvore_verdant_imprisonment = "xedra:changeling_folk.arvore_verdant_imprisonment",
    spell_impact_arvore_damage_zombies_heal_living = "xedra:changeling_folk.arvore_damage_zombies_heal_living",
    spell_impact_homullus_invisible_to_humans_spell = "xedra:paraclesians.homullus_invisible_to_humans",
    spell_impact_ierde_entrap_target_in_stone = "xedra:paraclesians.ierde_entrap_target_in_stone",
    spell_impact_bloodthorne_druid_regain_blood_spell = "xedra:vampire.bloodthorne_druid_regain_blood",
    spell_impact_bloodthorne_druid_create_thorn_prison_spell = "xedra:vampire.bloodthorne_druid_create_thorn_prison",
    spell_impact_changeling_autumn_touch_of_frailty_spell = "xedra:changeling_courts.changeling_autumn_touch_of_frailty",
    spell_impact_changeling_autumn_scare_animals_spell = "xedra:changeling_courts.changeling_autumn_scare_animals",
    spell_impact_changeling_autumn_freeze_in_place_spell = "xedra:changeling_courts.changeling_autumn_freeze_in_place",
    spell_impact_changeling_autumn_time_fells_mighty_warrior = "xedra:changeling_courts.changeling_autumn_time_fells_mighty_warrior",
    spell_impact_changeling_spring_healing_increase_while_outside_spell = "xedra:changeling_courts.changeling_spring_healing_increase_while_outside_initiate",
    spell_impact_changeling_summer_sun_glasses_spell_changeling_summer_sun = "xedra:changeling_courts.changeling_summer_sun_glasses_initiate",
    spell_impact_changeling_summer_absorb_strength_spell_changeling_summer = "xedra:changeling_courts.changeling_summer_absorb_strength_initiate",
    spell_impact_changeling_summer_ring_of_flames_spell_changeling_summer = "xedra:changeling_courts.changeling_summer_ring_of_flames_initiate",
    spell_impact_changeling_summer_powerful_sunlight_spell_aura_effects = "xedra:changeling_courts.changeling_summer_powerful_sunlight_aura_effects",
    spell_impact_changeling_summer_protect_from_hot_weather = "xedra:changeling_courts.changeling_summer_protect_from_hot_weather",
    spell_impact_changeling_winter_freeze_target_in_place_spell = "xedra:changeling_courts.changeling_winter_freeze_target_in_place",
    spell_impact_changeling_winter_stop_bleeding_spell = "xedra:changeling_courts.changeling_winter_stop_bleeding",
    spell_impact_changeling_noble_movement_buffs_spell = "xedra:changeling_courts.changeling_noble_movement_buffs",
    spell_impact_boann_banish_monsters_check_boann_retaliation_non_player = "xedra:changeling_folk.boann_retaliation_non_player_targeting",
    spell_impact_return_critters_return_summons = "xedra:conditions.return_summons",
    spell_impact_hedge_chicken_sacrifice_make_rain = "xedra:hedge_magic.hedge_chicken_sacrifice_make_rain",
    spell_impact_hedge_prevent_wild_animal_attacks = "xedra:hedge_magic.hedge_prevent_wild_animal_attacks",
    spell_impact_dream_drainer_maker_summon_dream_drainer = "xedra:dreams_inventors.summon_dream_drainer",
    spell_impact_lilin_drain_ruach_lilin_ruach_drain = "xedra:lilin_werewolf.lilin_ruach_drain",
    spell_impact_lilin_blinding_target_spell = "xedra:lilin_werewolf.lilin_blinding_target",
    spell_impact_lilin_mesmerize_target_spell = "xedra:lilin_werewolf.lilin_mesmerize_target",
    spell_impact_lilin_aoe_line_disease_spell = "xedra:lilin_werewolf.lilin_aoe_line_disease",
    spell_impact_lilin_disease_enhancement_damage_spell = "xedra:lilin_werewolf.lilin_disease_enhancement_damage",
    spell_impact_vampire_fear_gaze_spell_vampire_fear_gaze_activated = "xedra:vampire.fear_gaze_activated",
    spell_impact_hypnotic_gaze_hypnotic_gaze_activated = "xedra:vampire.hypnotic_gaze_activated",
}

for handler_name, hook_id in pairs(TARGETED_IMPACT_HOOKS) do
    ccb.runtime.handler(handler_name, function(payload)
        if not (payload and payload.target_creature) then
            return false
        end
        return hooks.call(hook_id, {
            actor = payload.target_creature,
            target = payload.caster,
            spell_level = payload.level or 0,
        })
    end)
end

ccb.runtime.handler("spell_impact_arvore_growing_wood_walls_wall", function(payload)
    local loc = nil
    if payload and type(payload.target) == "table" and payload.caster then
        local caster_pos = core.creature_pos(payload.caster)
        if caster_pos then
            local bub_c = services.world.to_bubble(caster_pos)
            if bub_c then
                loc = services.coords.tripoint_abs_ms(
                    caster_pos.x + (payload.target.x - bub_c.x),
                    caster_pos.y + (payload.target.y - bub_c.y),
                    payload.target.z
                )
            end
        end
    end
    return hooks.call("xedra:changeling_folk.growing_wood_walls_wall", {
        actor = payload and payload.caster or nil,
        spell_location = loc,
        spell_level = payload and payload.level or 0,
    })
end)
