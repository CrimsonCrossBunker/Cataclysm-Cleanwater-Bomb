--- Mutation ability activation, deactivation, and process handlers for perks.data.lua.
local ccb = require("ccb")
local hooks = require("ccb_hooks")
local helpers = require("logic.shared.helpers")

local ABILITY_HOOKS = {
    mut_activate_perk_troubleseeker_troubleseek_on = "bombastic_perks:perk_combat.troubleseek_on",
    mut_deactivate_perk_troubleseeker_troubleseek_off = "bombastic_perks:perk_combat.troubleseek_off",
    mut_process_perk_troubleseeker_troubleseeking = "bombastic_perks:perk_combat.troubleseeking",
    mut_activate_perk_artifact_resonance_detection = "bombastic_perks:perk_combat.perk_artifact_resonance_detection",
    mut_activate_perk_secret_closet_storage_bombastic_perks_closet_storage = "bombastic_perks:perk_combat.closet_storage_travel_to_closetland",
    mut_deactivate_perk_secret_closet_storage_bombastic_perks_closet = "bombastic_perks:perk_combat.closet_storage_travel_back_from_closetland",
    mut_process_perk_secret_closet_storage_bombastic_perks_closet_storage = "bombastic_perks:perk_combat.closet_storage_sleep_deprivation_cost_in_closetland",
    mut_activate_perk_secret_closet_teleporter_paths_bombastic_perks_closet = "bombastic_perks:perk_combat.closet_storage_different_paths_of_closetland",
}

for handler_id, hook_id in pairs(ABILITY_HOOKS) do
    ccb.runtime.handler(handler_id, function(payload)
        hooks.call(hook_id, {
            actor = helpers.resolve_actor(payload and payload.character or nil),
        })
    end)
end
