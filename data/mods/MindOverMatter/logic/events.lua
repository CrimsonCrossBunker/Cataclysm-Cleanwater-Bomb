-- Native game event listeners, avatar_fatal hook, and recurring drivers for MindOverMatter.

local ccb = require("ccb")
local hooks = require("ccb_hooks")
local helpers = require("logic.shared.helpers")
local services = ccb.services

local function str_or_nil(v)
    return type(v) == "string" and v or nil
end

local function num_or_nil(v)
    return type(v) == "number" and v or nil
end

local function resolve_actors(payload)
    local actors = (payload and payload.actors) or {}
    local actor = actors.speaker or actors.avatar_id or actors.character
        or actors.attacker or actors.killer or actors.npc
    if not actor then
        actor = services.characters.avatar()
    end
    local target = actors.interlocutor or actors.item or actors.victim or nil
    return actor, target, (payload and payload.data) or {}
end

local function bind_simple_events(specs)
    for i = 1, #specs do
        local spec = specs[i]
        local handler_id = "mom:ev_" .. spec.event
        local event_hooks = spec.hooks
        ccb.runtime.handler(handler_id, function(payload)
            local actor, target = resolve_actors(payload)
            local args = { actor = actor, target = target }
            for j = 1, #event_hooks do
                hooks.call(event_hooks[j], args)
            end
        end)
        ccb.runtime.on("game:" .. spec.event, handler_id)
    end
end

local function bind_event(event_name, hook_list, build_args)
    local handler_id = "mom:ev_" .. event_name
    ccb.runtime.handler(handler_id, function(payload)
        local actor, target, data = resolve_actors(payload)
        local args = build_args(actor, target, data)
        for i = 1, #hook_list do
            hooks.call(hook_list[i], args)
        end
    end)
    ccb.runtime.on("game:" .. event_name, handler_id)
end

bind_simple_events({
    {
        event = "avatar_enters_omt",
        hooks = {
            "mom:psionic_learning.premonition_quiet_farmstead_warning",
            "mom:electrokinesis.electrokin_hacking_interface_updater",
        },
    },
    {
        event = "character_melee_attacks_character",
        hooks = {
            "mom:photokinesis.photokin_remove_invisibility_melee_character",
        },
    },
    {
        event = "character_melee_attacks_monster",
        hooks = {
            "mom:photokinesis.photokin_remove_invisibility_melee_monster",
        },
    },
    {
        event = "character_wakes_up",
        hooks = {
            "mom:psionic_learning.drinking_nether_water_nightmares_occur",
            "mom:psionic_maintenance.nether_attention_nightmares",
        },
    },
    {
        event = "gains_mutation",
        hooks = {
            "mom:nether_attunement.biokin_guided_evolution_nether_attunement_backfire",
        },
    },
    {
        event = "opens_spellbook",
        hooks = {
            "mom:nether_attunement.psionics_set_nether_attunement_boost",
            "mom:biokinesis.biokin_matrix_boost",
            "mom:clairsentience.clair_matrix_boost",
            "mom:electrokinesis.electro_matrix_boost",
            "mom:photokinesis.photo_matrix_boost",
            "mom:pyrokinesis.pyro_matrix_boost",
            "mom:telekinesis.telekin_matrix_boost",
            "mom:telepathy.teep_matrix_boost",
            "mom:teleportation_powers.teleport_matrix_boost",
            "mom:vitakinesis.vitakin_matrix_boost",
            "mom:psionic_learning.you_are_near_nether_power_boost",
            "mom:psionic_learning.you_are_in_nether_power_boost",
            "mom:psionic_learning.interstice_mom_physiology_reduces_power_cost",
            "mom:nether_attunement.cascade_stone_power_boost",
            "mom:psionic_maintenance.psi_extended_channeling",
            "mom:nether_attunement.boost",
            "mom:psionic_learning.perk_in_the_zone_actual_cost_adjustment",
            "mom:psionic_maintenance.perk_phoenix_rising",
            "mom:teleportation_powers.si_pre_teleport_location_checking",
            "mom:psionic_learning.xe_noetic_range_booster_active_check",
        },
    },
    {
        event = "phase_move",
        hooks = {
            "mom:teleportation_gateways.mom_teleporting_phasing_in_portal_storm_dungeon",
        },
    },
})

bind_event("avatar_moves", {
    "mom:biokinesis.biokin_hurricane_blows_move_cancel",
    "mom:photokinesis.photokin_invisibility_cancel_walk",
    "mom:photokinesis.photokin_invisibility_cancel_run",
    "mom:biokinesis.perfected_motion_water_run",
    "mom:clairsentience.clair_astral_projection_movement_stamina",
    "mom:clairsentience.clair_astral_projection_no_stamina_return",
    "mom:teleportation_powers.teleport_ephemeral_walk_additional_stamina_cost",
}, function(actor, target, data)
    return { actor = actor, target = target, movement_mode = str_or_nil(data.movement_mode) }
end)

bind_event("character_casts_spell", {
    "mom:teleportation_gateways.teleporter_the_hounds_follow_gateway",
}, function(actor, target, data)
    return {
        actor = actor,
        target = target,
        spell = str_or_nil(data.spell),
        school = str_or_nil(data.school),
    }
end)

bind_event("character_finished_activity", {
    "mom:clairsentience.clair_crafting_remove_blindness_when_done_crafting",
    "mom:teleportation_powers.eco_teleporter_cancelling_attuning_cancels_attune",
}, function(actor, target, data)
    return {
        actor = actor,
        target = target,
        activity = str_or_nil(data.activity),
        canceled = data.canceled,
    }
end)

bind_event("character_starts_activity", {
    "mom:clairsentience.clair_crafting_add_blindness_when_crafting",
    "mom:clairsentience.clair_astral_projection_cant_do_that",
}, function(actor, target, data)
    return {
        actor = actor,
        target = target,
        activity = str_or_nil(data.activity),
    }
end)

bind_event("character_gains_effect", {
    "mom:nether_attunement.psi_gain_nether_attunement_achievement",
    "mom:psionic_learning.drinking_nether_water_nightmares_gain",
    "mom:psionic_learning.dimensional_anchor_will_cancel_powers",
    "mom:psionic_learning.psionics_psi_neutralized_ends_all_powers",
    "mom:psionic_maintenance.psionics_concentration_effect_gain_check",
    "mom:psionic_learning.xe_torpor_ends_powers",
}, function(actor, target, data)
    return {
        actor = actor,
        target = target,
        effect = str_or_nil(data.effect),
        intensity = num_or_nil(data.intensity),
    }
end)

bind_event("character_loses_effect", {
    "mom:nether_attunement.cascade_stone_wear_off",
    "mom:biokinesis.biokin_loses_guided_evolution_backfire",
}, function(actor, target, data)
    return {
        actor = actor,
        target = target,
        effect = str_or_nil(data.effect),
    }
end)

local function build_damage_args(actor, target, data)
    return {
        actor = actor,
        target = target,
        damage = num_or_nil(data.damage),
        pain = num_or_nil(data.pain),
        bodypart = str_or_nil(data.bodypart),
    }
end

bind_event("character_takes_damage", {
    "mom:psionic_maintenance.psi_no_combat_power_character_damage_check",
    "mom:photokinesis.photokin_dodge_cancel_attacked",
    "mom:psionic_learning.perk_mind_cry_take_damage",
    "mom:telepathy.telepath_mesmerism_removal_character",
    "mom:telepathy.telepath_obscurity_removal_character",
    "mom:vitakinesis.vitakinesis_return_from_death_damage_tracker",
}, build_damage_args)

bind_event("monster_takes_damage", {
    "mom:psionic_maintenance.psi_no_combat_power_monster_damage_check",
    "mom:telepathy.telepath_mesmerism_removal_monster",
    "mom:telepathy.telepath_obscurity_removal_monster",
}, build_damage_args)

bind_event("spellcasting_finish", {
    "mom:psionic_learning.psionics_metaphysics_skill_exp_success",
    "mom:psionic_learning.psionics_metaphysics_skill_exp_failure",
    "mom:nether_attunement.nether_conduit_value_increaser",
    "mom:nether_attunement.psionics_gain_nether_attunement",
    "mom:nether_attunement.psionics_gain_nether_attunement_torrential_active",
    "mom:nether_attunement.psionics_nether_attunement_consequences_setup",
    "mom:nether_attunement.feedback_check",
    "mom:biokinesis.powers_in_nether_check_biokinesis",
    "mom:clairsentience.powers_in_nether_check_clairsentience",
    "mom:electrokinesis.powers_in_nether_check_electrokinesis",
    "mom:photokinesis.powers_in_nether_check_photokinesis",
    "mom:pyrokinesis.powers_in_nether_check_pyrokinesis",
    "mom:telekinesis.powers_in_nether_check_telekinesis",
    "mom:telepathy.powers_in_nether_check_telepathy",
    "mom:teleportation_powers.powers_in_nether_check_teleportation",
    "mom:vitakinesis.powers_in_nether_check_vitakinesis",
    "mom:teleportation_gateways.channel_teleporter_powers_while_the_hounds_are_watching",
    "mom:teleportation_gateways.mom_teleporting_in_portal_storm_dungeon",
    "mom:nether_attunement.psionics_nether_area_check",
    "mom:biokinesis.psionics_biokinetic_channeling_failure",
    "mom:clairsentience.psionics_clairsentient_channeling_failure",
    "mom:electrokinesis.psionics_electrokinetic_channeling_failure",
    "mom:photokinesis.psionics_photokinetic_channeling_failure",
    "mom:pyrokinesis.psionics_pyrokinetic_channeling_failure",
    "mom:telekinesis.psionics_telekinetic_channeling_failure",
    "mom:telepathy.psionics_telepath_channeling_failure",
    "mom:teleportation_powers.psionics_teleporter_channeling_failure",
    "mom:vitakinesis.psionics_vitakinetic_channeling_failure",
    "mom:psionic_maintenance.psionics_initial_kcal_cost",
    "mom:psionic_maintenance.psionics_channel_maintenance_check",
    "mom:psionic_maintenance.psionics_channel_costs_focus",
    "mom:teleportation_gateways.teleporter_the_hounds_follow",
    "mom:nether_attunement.cascade_stone_consequences",
    "mom:telepathy.psychic_vampire_telepathy",
    "mom:vitakinesis.mom_psychic_vampire_vitakinesis",
    "mom:nether_attunement.perk_burning_bright_channeling_finish_raise_attunement",
    "mom:nether_attunement.perk_in_the_zone_add_effect_trigger",
    "mom:nether_attunement.perk_in_the_zone_remove_effect_trigger",
    "mom:teleportation_powers.si_pre_teleport_power_checking",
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

ccb.runtime.handler("mom:on_avatar_fatal", function(payload)
    local actor = (payload and payload.character) or services.characters.avatar()
    local res = hooks.call("mom:vitakinesis.vitakinesis_return_from_death", { actor = actor })
    if type(res) == "table" and res.prevent_death == true then
        return false
    end
    return true
end)
ccb.runtime.hook("on_avatar_fatal", "mom:on_avatar_fatal")

local CHAR_RECURRING = {
    {
        id = "mom:psionic_maintenance.psyshield_partial_effect_granter",
        old_id = "EOC_PSYSHIELD_PARTIAL_EFFECT_GRANTER",
        due_key = "__ccb_recurring_15779070727046635055",
        interval = function() return helpers.rand_int(120, 480) end,
    },
    {
        id = "mom:telepathy.reset_telepathic_stealing_timer",
        old_id = "EOC_RESET_TELEPATHIC_STEALING_TIMER",
        due_key = "__ccb_recurring_2125789987629078383",
        interval = function() return helpers.rand_int(72000, 100800) end,
    },
    {
        id = "mom:matrix_awakening.check_near_nether_crystal_recurring",
        old_id = "EOC_CHECK_NEAR_NETHER_CRYSTAL_RECURRING",
        due_key = "__ccb_recurring_2957478296313915759",
        interval = function() return helpers.rand_int(7200, 57600) end,
    },
    {
        id = "mom:psionic_maintenance.concentration_limit_instant_updater",
        old_id = "EOC_CONCENTRATION_LIMIT_INSTANT_UPDATER",
        due_key = "__ccb_recurring_7923987558309838959",
        interval = 1,
    },
    {
        id = "mom:nether_attunement.psi_nether_attunement_periodic_adjustment",
        old_id = "EOC_PSI_NETHER_ATTUNEMENT_PERIODIC_ADJUSTMENT",
        due_key = "__ccb_recurring_2582184687840426183",
        interval = 30,
    },
    {
        id = "mom:nether_attunement.perk_burning_bright_attunement_maintained",
        old_id = "EOC_PERK_BURNING_BRIGHT_ATTUNEMENT_MAINTAINED",
        due_key = "__ccb_recurring_14636194823856801143",
        interval = function() return helpers.rand_int(5, 15) end,
    },
    {
        id = "mom:psionic_learning.xe_noetic_range_booster_possession_headaches_and_fever",
        old_id = "EOC_MOM_XE_NOETIC_RANGE_BOOSTER_POSSESSION_HEADACHES_AND_FEVER",
        due_key = "__ccb_recurring_17602446330810706965",
        interval = function() return helpers.rand_int(7200, 259200) end,
    },
    {
        id = "mom:psionic_learning.xe_noetic_range_booster_active_headaches_and_fever",
        old_id = "EOC_MOM_XE_NOETIC_RANGE_BOOSTER_ACTIVE_HEADACHES_AND_FEVER",
        due_key = "__ccb_recurring_9684976898562287101",
        interval = function() return helpers.rand_int(60, 1800) end,
    },
    {
        id = "mom:clairsentience.clair_rad_sense_outside_recurring",
        old_id = "EOC_CLAIR_RAD_SENSE_OUTSIDE_RECURRING",
        due_key = "__ccb_recurring_3540102860825565711",
        interval = 10,
    },
}

for i = 1, #CHAR_RECURRING do
    local spec = CHAR_RECURRING[i]
    hooks.every({
        id = spec.id,
        scope = "character",
        avatar_only = true,
        interval = spec.interval,
        deact_key = "eoc_deact:" .. spec.old_id,
        legacy_due_key = spec.due_key,
    })
end

local WORLD_RECURRING = {
    {
        id = "mom:nether_attunement.nether_conduit_value_decreaser",
        old_id = "EOC_NETHER_CONDUIT_VALUE_DECREASER",
        interval = function() return helpers.rand_int(3, 15) end,
    },
    {
        id = "mom:vitakinesis.vitakin_health_power_vs_disease_check",
        old_id = "EOC_VITAKIN_HEALTH_POWER_VS_DISEASE_CHECK",
        interval = function() return helpers.rand_int(14400, 28800) end,
    },
    {
        id = "mom:refugee_factions.bandit_assassin",
        old_id = "EOC_BANDIT_ASSASSIN",
        interval = function() return helpers.rand_int(5184000, 8640000) end,
    },
    {
        id = "mom:refugee_factions.bandit_assassin_2",
        old_id = "EOC_BANDIT_ASSASSIN_2",
        interval = function() return helpers.rand_int(5184000, 8640000) end,
    },
    {
        id = "mom:refugee_factions.bandit_assassin_3",
        old_id = "EOC_BANDIT_ASSASSIN_3",
        interval = function() return helpers.rand_int(5184000, 8640000) end,
    },
    {
        id = "mom:refugee_factions.old_guard_assassin",
        old_id = "EOC_OLD_GUARD_ASSASSIN",
        interval = function() return helpers.rand_int(5184000, 8640000) end,
    },
}

for i = 1, #WORLD_RECURRING do
    local spec = WORLD_RECURRING[i]
    hooks.every({
        id = spec.id,
        scope = "world",
        interval = spec.interval,
        start_key = "eoc_glob_started:" .. spec.old_id,
        deact_key = "eoc_deact:" .. spec.old_id,
    })
end
