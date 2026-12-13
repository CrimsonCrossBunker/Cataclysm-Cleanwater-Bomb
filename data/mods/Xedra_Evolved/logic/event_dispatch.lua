local ccb = require("ccb")
local hooks = require("ccb_hooks")
local services = ccb.services

local function str_or_nil(v)
    return type(v) == "string" and v or nil
end

local function num_or_nil(v)
    return type(v) == "number" and v or nil
end

local function resolve_actors(payload, allow_avatar_fallback)
    local actors = (payload and payload.actors) or {}
    local actor = actors.speaker or actors.avatar_id or actors.character
        or actors.attacker or actors.killer or actors.npc
    if not actor and allow_avatar_fallback ~= false then
        actor = services.characters.avatar()
    end
    local target = actors.interlocutor or actors.item or actors.victim or nil
    return actor, target, (payload and payload.data) or {}
end

local function bind_simple_events(specs)
    for _, spec in ipairs(specs) do
        local handler_id = "xedra:ev:" .. spec.event
        ccb.runtime.handler(handler_id, function(payload)
            local actor, target = resolve_actors(payload, true)
            local args = { actor = actor, target = target }
            for _, hook_id in ipairs(spec.hooks) do
                hooks.call(hook_id, args)
            end
        end)
        ccb.runtime.on("game:" .. spec.event, handler_id)
    end
end

bind_simple_events({
    {
        event = "avatar_enters_omt",
        hooks = {
            "xedra:paraclesians.undine_warp_pool_bottom_floor",
            "xedra:paraclesians.check_arvore_is_in_forest_on_omt_enter",
            "xedra:conditions.check_homullus_in_civilization_on_omt_enter",
            "xedra:conditions.check_homullus_near_faction_on_omt_enter",
            "xedra:paraclesians.check_undine_near_water_on_omt_enter",
            "xedra:conditions.holy_burn_check",
            "xedra:conditions.vast_water_burn_check",
            "xedra:lilin_werewolf.check_lilin_in_city_on_omt_enter",
        },
    },
    {
        event = "character_attempt_to_fall_asleep",
        hooks = { "xedra:hedge_magic.sleep_near_sevenoclock" },
    },
    {
        event = "character_effect_intensity_changed",
        hooks = { "xedra:conditions.poppy_intensity_changed" },
    },
    {
        event = "character_falls_asleep",
        hooks = {
            "xedra:lilin_werewolf.sleeping_seized_by_lilit",
            "xedra:lilin_werewolf.war_form_shift_back_on_sleep",
            "xedra:hedge_magic.lose_effects_on_sleep",
        },
    },
    {
        event = "character_finished_activity",
        hooks = { "xedra:changeling_folk.trow_end_mining" },
    },
    {
        event = "character_kills_character",
        hooks = { "xedra:changeling_courts.changeling_summer_ring_of_flames_kill_target_npc" },
    },
    {
        event = "character_kills_monster",
        hooks = {
            "xedra:vampire.bloodthorne_druid_upgrade_gain_heartwhip",
            "xedra:vampire.bloodthorne_druid_upgrade_gain_progression",
            "xedra:changeling_courts.changeling_summer_ring_of_flames_kill_target_monster",
        },
    },
    {
        event = "character_smashes_tile",
        hooks = { "xedra:vampire.unholy_devastation_bonuses" },
    },
    {
        event = "character_wakes_up",
        hooks = {
            "xedra:labyrinth_world.book_lies_nightmares",
            "xedra:changeling_folk.checking_the_black_horse",
            "xedra:dreams_inventors.dreams_and_nightmares",
            "xedra:lilin_werewolf.sleeping_seized_by_lilit_warning",
            "xedra:dreams_inventors.inventor_sleep_gaming",
            "xedra:cybernetics.wake_up_from_sleep_shield",
            "xedra:dreams_inventors.xe_queue_leveling",
            "xedra:hedge_magic.give_nightmares",
            "xedra:hedge_magic.xe_alchemy_perk_wake_up_run",
            "xedra:vampire.bloodthorne_druid_purge_vampirism",
            "xedra:paraclesians.homullus_dreamwalker_gain_dreamdross",
            "xedra:paraclesians.paraclesian_gossamer_recipes",
            "xedra:lilin_werewolf.ruach_drained_awakening_penalties",
        },
    },
    {
        event = "game_begin",
        hooks = { "xedra:paraclesians.homullus_migrate_to_mimimized_mutations" },
    },
    {
        event = "game_start",
        hooks = {
            "xedra:chronomancer.check_gamestart_chronomancer",
            "xedra:hedge_magic.xe_xe_operative_magic_squares_book_understanding",
        },
    },
    {
        event = "monster_takes_damage",
        hooks = {
            "xedra:vampire.break_vampire_truce",
            "xedra:changeling_folk.arvore_lose_pact_of_green_if_attacking_triffid",
            "xedra:hedge_magic.hedge_prevent_wild_animal_attacks_exploit_preventer",
            "xedra:lilin_werewolf.lilin_mesmerism_removal_monster",
        },
    },
    {
        event = "opens_spellbook",
        hooks = {
            "xedra:dreams_inventors.caster_necklace_boost",
            "xedra:teleportation.xe_si_pre_teleport_location_checking",
            "xedra:paraclesians.salamander_near_fire_check_spellbook",
            "xedra:vampire.set_vampire_trait_numbers_for_npc_use",
        },
    },
})

local function register_event(event_name, hooks_list, arg_builder)
    local handler_id = "xedra:ev:" .. event_name
    ccb.runtime.handler(handler_id, function(payload)
        local actor, target, data = resolve_actors(payload, true)
        local args = arg_builder(actor, target, data)
        for _, hook_id in ipairs(hooks_list) do
            hooks.call(hook_id, args)
        end
    end)
    ccb.runtime.on("game:" .. event_name, handler_id)
end

register_event("avatar_moves", {
    "xedra:paraclesians.homullus_running_give_stamina",
    "xedra:paraclesians.homullus_doll_form_movement_set_to_zero",
    "xedra:paraclesians.homullus_doll_form_movement_increasing",
    "xedra:paraclesians.homullus_doll_form_movement_break_checker",
    "xedra:paraclesians.ierde_detect_nearby_monsters_check",
    "xedra:paraclesians.ierde_sleep_in_earth_remover",
    "xedra:vampire.unholy_devastation_bonuses_remove",
    "xedra:vampire.zephyr_water_run",
    "xedra:changeling_courts.changeling_summer_run_for_long_periods_continuance",
    "xedra:changeling_courts.changeling_summer_ring_of_flames_check_movement",
    "xedra:hedge_magic.movement_cancel",
    "xedra:hedge_magic.hedge_walk_on_water_continuance",
    "xedra:hedge_magic.hedge_walk_on_water_running_cancel",
    "xedra:hedge_magic.hedge_astral_projection_weariness_on_move",
}, function(actor, target, data)
    return { actor = actor, target = target, movement_mode = str_or_nil(data.movement_mode) }
end)

ccb.runtime.handler("xedra:ev:character_gains_effect", function(payload)
    local actor, target, data = resolve_actors(payload, true)
    local args = { actor = actor, target = target, effect = str_or_nil(data.effect) }
    local gain_hooks = {
        "xedra:chronomancer.time_freeze_character_start_activity",
        "xedra:chronomancer.time_loop_start_loop",
        "xedra:chronomancer.stable_timeloop_gain_effect",
        "xedra:vampire.bleed_check",
        "xedra:changeling_folk.hydrating_gout_symptoms_incubation",
        "xedra:vampire.xe_ddotd_dhampirs_vampires_resist_infection",
        "xedra:vampire.bloodthorne_druid_vampire_virus_heartvine_warning",
        "xedra:conditions.wants_to_talk",
        "xedra:vampire.bloodthorne_druid_protect_from_vampirism",
        "xedra:changeling_courts.changeling_summer_gain_stay_awake_in_sunlight_effect",
        "xedra:hedge_magic.hedge_astral_projection_too_much_weariness_ends",
        "xedra:lilin_werewolf.lilin_speed_boost_uncanny_dodge_on",
        "xedra:dreams_inventors.lucid_dream_start",
    }
    if not ccb.content.is_mod_active("bombastic_perks") then
        hooks.call("xedra:dreams_inventors.absit_invidia_holy_symbol", args)
    end
    for _, hook_id in ipairs(gain_hooks) do
        hooks.call(hook_id, args)
    end
end)
ccb.runtime.on("game:character_gains_effect", "xedra:ev:character_gains_effect")

register_event("character_loses_effect", {
    "xedra:chronomancer.time_freeze_character_end_activity",
    "xedra:chronomancer.time_loop_ended_loop",
    "xedra:chronomancer.stable_timeloop_lose_effect",
    "xedra:paraclesians.weather_control_lose_effect_reset_variables",
    "xedra:hedge_magic.arvore_seed_bearer_switch_effects",
    "xedra:changeling_courts.changeling_autumn_freeze_in_place_cancel",
    "xedra:changeling_courts.changeling_summer_sun_glasses_remover",
    "xedra:changeling_courts.changeling_winter_feign_death_limiter_on_loss",
    "xedra:lilin_werewolf.lilin_speed_boost_uncanny_dodge_off",
    "xedra:dreams_inventors.lucid_dream_end",
}, function(actor, target, data)
    return { actor = actor, target = target, effect = str_or_nil(data.effect) }
end)

local function build_combat_args(actor, target, data)
    return { actor = actor, target = target, hits = num_or_nil(data.hits) }
end

register_event("character_melee_attacks_character", {
    "xedra:paraclesians.melee_character_cancel_toggles",
    "xedra:paraclesians.sylph_lightning_melee_attacks_melee_character",
    "xedra:lilin_werewolf.lilin_disease_melee_strikes_character_attack",
    "xedra:hedge_magic.melee_character_cancel",
}, build_combat_args)

register_event("character_melee_attacks_monster", {
    "xedra:paraclesians.melee_monster_cancel_toggles",
    "xedra:paraclesians.sylph_lightning_melee_attacks_melee_monster",
    "xedra:changeling_courts.noble_attacks_someone_while_right_of_passage_melee_monster",
    "xedra:lilin_werewolf.lilin_disease_melee_strikes_monster_attack",
    "xedra:hedge_magic.melee_monster_cancel",
    "xedra:dreams_inventors.blessed_weapon_attacks",
}, build_combat_args)

register_event("character_ranged_attacks_character", {
    "xedra:paraclesians.homullus_ranged_character_cancel_mien",
    "xedra:hedge_magic.ranged_character_cancel",
}, build_combat_args)

register_event("character_ranged_attacks_monster", {
    "xedra:paraclesians.ranged_monster_cancel_toggles",
    "xedra:changeling_courts.noble_attacks_someone_while_right_of_passage_ranged_monster",
    "xedra:hedge_magic.ranged_monster_cancel",
}, build_combat_args)

register_event("character_starts_activity", {
    "xedra:vampire.xe_shapeshifted_animals_cant_do_that",
    "xedra:paraclesians.salamander_near_fire_check_crafting",
    "xedra:changeling_folk.trow_start_mining",
    "xedra:dreams_inventors.war_form_banned_activity_physical",
    "xedra:dreams_inventors.war_form_banned_activity_mental",
    "xedra:changeling_courts.changeling_winter_feign_death_lost_on_activity",
    "xedra:hedge_magic.hedge_activity_type_breaks_increase_healing_rate",
}, function(actor, target, data)
    return { actor = actor, target = target, activity = str_or_nil(data.activity) }
end)

local function build_item_args(actor, target, data)
    return { actor = actor, target = target, itype = str_or_nil(data.itype) }
end

register_event("character_takeoff_item", {
    "xedra:changeling_courts.xe_iron_intolerance_unwearing_iron_or_steel",
    "xedra:hedge_magic.hedge_turn_into_bear_unwear_item",
}, build_item_args)

register_event("character_wears_item", {
    "xedra:changeling_courts.xe_iron_intolerance_wearing_iron_or_steel",
    "xedra:hedge_magic.hedge_turn_into_bear_wear_item",
}, build_item_args)

register_event("character_wields_item", {
    "xedra:changeling_courts.xe_iron_intolerance_wielding_iron_or_steel",
}, build_item_args)

register_event("character_takes_damage", {
    "xedra:chronomancer.track_last_hit",
    "xedra:paraclesians.ierde_earthen_shield_reducer",
    "xedra:paraclesians.ierde_body_of_adamant_limb_healer",
    "xedra:paraclesians.undine_water_push_away",
    "xedra:paraclesians.undine_water_form_traits_lose_water",
    "xedra:vampire.vampiric_resilience_flesh_of_marble",
    "xedra:lilin_werewolf.lilin_prevent_death_damage_tracker",
    "xedra:labyrinth_world.xe_getting_hit_while_using_ethereal_wings",
    "xedra:hedge_magic.hedge_protect_the_mind_from_psychic_assault",
    "xedra:hedge_magic.hedge_wearing_raziel_protective_amulet",
    "xedra:lilin_werewolf.lilin_mesmerism_removal_character",
    "xedra:labyrinth_world.xe_getting_hit_while_using_nether_sorcery_wind_dodge",
}, function(actor, target, data)
    return {
        actor = actor,
        target = target,
        damage = num_or_nil(data.damage),
        pain = num_or_nil(data.pain),
        bodypart = str_or_nil(data.bodypart),
    }
end)

register_event("gains_mutation", {
    "xedra:paraclesians.salamander_water_to_booze",
    "xedra:paraclesians.salamander_water_to_fuel",
    "xedra:paraclesians.undine_learn_saltwater_to_freshwater",
    "xedra:paraclesians.undine_learn_foul_water",
    "xedra:paraclesians.undine_learn_liquid_to_water",
    "xedra:changeling_folk.pookie_gain_pinnacle_of_forms_trait",
    "xedra:lilin_werewolf.lilin_drain_ruach_increase_distance",
    "xedra:lilin_werewolf.lilin_gains_strength_to_strength_choose_initial",
    "xedra:lilin_werewolf.lilin_incremental_speed_boost_setup",
}, function(actor, target, data)
    return { actor = actor, target = target, trait = str_or_nil(data.trait) }
end)

register_event("player_levels_spell", {
    "xedra:conditions.xe_got_a_spell_lvl",
}, function(actor, target, data)
    return { actor = actor, target = target, school = str_or_nil(data.school) }
end)

register_event("spellcasting_finish", {
    "xedra:dreams_inventors.dreams_deduction_skill_exp",
    "xedra:labyrinth_world.xe_nether_sorcery_weariness_cost",
    "xedra:labyrinth_world.xe_nether_sorcery_resonance_consequences",
    "xedra:labyrinth_world.xe_nether_sorcery_resonance_consequences",
    "xedra:teleportation.xe_si_pre_teleport_power_checking",
    "xedra:changeling_folk.fae_gramarye_skill_exp",
}, function(actor, target, data)
    return {
        actor = actor,
        target = target,
        school = str_or_nil(data.school),
        difficulty = num_or_nil(data.difficulty),
        spell = str_or_nil(data.spell),
        success = data.success,
    }
end)

local PREVENT_DEATH_HOOKS = {
    "xedra:chronomancer.stable_timeloop_prevent_death",
    "xedra:changeling_folk.perennial_rebirth",
    "xedra:paraclesians.homullus_death_door_rebirth",
    "xedra:paraclesians.salamander_reborn_in_flames",
    "xedra:vampire.last_breath_mist",
    "xedra:lilin_werewolf.lilin_prevent_death_initiate",
    "xedra:dreams_inventors.lucid_rebirth",
}

ccb.runtime.handler("xedra:on_avatar_fatal", function(payload)
    local actor = (payload and payload.character) or services.characters.avatar()
    for _, hook_id in ipairs(PREVENT_DEATH_HOOKS) do
        local res = hooks.call(hook_id, { actor = actor })
        if type(res) == "table" and res.prevent_death == true then
            return false
        end
    end
    return true
end)
ccb.runtime.hook("on_avatar_fatal", "xedra:on_avatar_fatal")
