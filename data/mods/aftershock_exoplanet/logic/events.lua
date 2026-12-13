--- Native event subscriptions and fatal/death lifecycle hooks for Aftershock: Exoplanet.
local ccb = require("ccb")
local services = ccb.services
local hooks = require("ccb_hooks")
local H = require("logic.shared.helpers")

local function register_event(event_name, handler_id, fn)
    ccb.runtime.handler(handler_id, function(payload)
        local actor, data = H.resolve_event_actor(payload)
        fn(actor, data, payload)
    end)
    ccb.runtime.on(event_name, handler_id)
end

register_event("game:avatar_moves", "aftershock_exoplanet:ev_avatar_moves", function(actor, data)
    local args = { actor = actor, movement_mode = data.movement_mode }
    hooks.call("aftershock_exoplanet:cybernetics_hacking.jetpack_run_active", args)
    hooks.call("aftershock_exoplanet:cybernetics_hacking.jetpack_run_deactivate", args)
end)

register_event("game:broken_bone", "aftershock_exoplanet:ev_broken_bone", function(actor)
    hooks.call("aftershock_exoplanet:esper_psionics.afs_esper_broken_limb_ends_powers", { actor = actor })
end)

register_event("game:character_armor_destroyed", "aftershock_exoplanet:ev_character_armor_destroyed", function(actor, data)
    hooks.call("aftershock_exoplanet:cybernetics_hacking.detonate_shield", {
        actor = actor,
        itype = data.itype,
    })
end)

register_event("game:character_consumes_item", "aftershock_exoplanet:ev_character_consumes_item", function(actor, data)
    hooks.call("aftershock_exoplanet:exoplanet_environment.afs_stimpack", {
        actor = actor,
        itype = data.itype,
    })
end)

register_event("game:character_finished_activity", "aftershock_exoplanet:ev_character_finished_activity", function(actor, data)
    local args = { actor = actor, activity = data.activity }
    hooks.call("aftershock_exoplanet:cybernetics_hacking.check_drop_shield_gen", args)
    hooks.call("aftershock_exoplanet:esper_psionics.afs_precog_crafting_remove_blindness_when_done_crafting", args)
end)

register_event("game:character_gains_effect", "aftershock_exoplanet:ev_character_gains_effect", function(actor, data)
    hooks.call("aftershock_exoplanet:exoplanet_environment.afs_medigel_add", {
        actor = actor,
        effect = data.effect,
        bodypart = data.bodypart,
    })
    local eff_args = { actor = actor, effect = data.effect }
    hooks.call("aftershock_exoplanet:esper_psionics.afs_esper_sleep_ends_powers", eff_args)
    hooks.call("aftershock_exoplanet:esper_psionics.afs_esper_winded_ends_powers", eff_args)
    hooks.call("aftershock_exoplanet:esper_psionics.afs_esper_stunned_ends_powers", eff_args)
    hooks.call("aftershock_exoplanet:esper_psionics.afs_esper_dazed_ends_powers", eff_args)
    hooks.call("aftershock_exoplanet:esper_psionics.afs_esper_weariness_ends_powers", eff_args)
end)

register_event("game:character_loses_effect", "aftershock_exoplanet:ev_character_loses_effect", function(actor, data)
    hooks.call("aftershock_exoplanet:exoplanet_environment.afs_medigel_remove", {
        actor = actor,
        effect = data.effect,
        bodypart = data.bodypart,
    })
end)

register_event("game:character_starts_activity", "aftershock_exoplanet:ev_character_starts_activity", function(actor, data)
    hooks.call("aftershock_exoplanet:esper_psionics.afs_precog_crafting_add_blindness_when_crafting", {
        actor = actor,
        activity = data.activity,
    })
end)

register_event("game:character_takes_damage", "aftershock_exoplanet:ev_character_takes_damage", function(actor)
    hooks.call("aftershock_exoplanet:esper_psionics.afs_precog_forewarning_remove", { actor = actor })
end)

register_event("game:game_begin", "aftershock_exoplanet:ev_game_begin", function(actor)
    local args = { actor = actor }
    hooks.call("aftershock_exoplanet:spaceship_navigation.afs_find_port_augustmoon", args)
    hooks.call("aftershock_exoplanet:spaceship_navigation.afs_find_landing_pad", args)
    hooks.call("aftershock_exoplanet:esper_psionics.afs_electrokinetic_recipe_teacher", args)
    hooks.call("aftershock_exoplanet:esper_psionics.afs_precog_recipe_teacher", args)
    hooks.call("aftershock_exoplanet:esper_psionics.afs_telekinetic_recipe_teacher", args)
    hooks.call("aftershock_exoplanet:esper_psionics.afs_telepath_recipe_teacher", args)
    hooks.call("aftershock_exoplanet:esper_psionics.afs_esper_old_effects_removal", args)
end)

register_event("game:game_load", "aftershock_exoplanet:ev_game_load", function(actor)
    hooks.call("aftershock_exoplanet:missions_encounters.afs_upgrade_espers_on_load", { actor = actor })
end)

register_event("game:game_start", "aftershock_exoplanet:ev_game_start", function(actor)
    hooks.call("aftershock_exoplanet:missions_encounters.afs_upgrade_espers_on_game_start", { actor = actor })
end)

register_event("game:spellcasting_finish", "aftershock_exoplanet:ev_spellcasting_finish", function(actor, data)
    local school_args = { actor = actor, school = data.school }
    local diff_args = { actor = actor, school = data.school, difficulty = data.difficulty }
    hooks.call("aftershock_exoplanet:esper_psionics.afs_esper_channel_costs_focus", school_args)
    hooks.call("aftershock_exoplanet:esper_psionics.afs_repeated_channeling_value_increaser", school_args)
    hooks.call("aftershock_exoplanet:esper_psionics.afs_psi_makes_you_weary", diff_args)
    hooks.call("aftershock_exoplanet:esper_psionics.afs_esper_consequences_value_increaser", school_args)
    hooks.call("aftershock_exoplanet:esper_psionics.afs_psionics_adverse_events", diff_args)
    hooks.call("aftershock_exoplanet:esper_psionics.afs_psi_skill_increase_on_use_initialize", diff_args)
end)

ccb.runtime.handler("aftershock_exoplanet:on_avatar_fatal", function(payload)
    local u = (type(payload) == "table" and payload.character) or services.characters.avatar()
    local res = hooks.call("aftershock_exoplanet:exoplanet_environment.afs_eoc_blood_brain_heal", { actor = u })
    if type(res) == "table" and res.prevent_death == true then
        return false
    end
    return true
end)
ccb.runtime.hook("on_avatar_fatal", "aftershock_exoplanet:on_avatar_fatal")

ccb.runtime.handler("aftershock_exoplanet:ev_avatar_death", function(payload)
    hooks.call("aftershock_exoplanet:spaceship_navigation.afs_leadership_switch", {
        actor = nil,
        avatar_death = type(payload) == "table" and payload or nil,
    })
end)
ccb.runtime.on("avatar_death", "aftershock_exoplanet:ev_avatar_death")
