--- Tile examine handlers and lock-hack entrypoints for Aftershock: Exoplanet.
local ccb = require("ccb")
local services = ccb.services
local hooks = require("ccb_hooks")
local H = require("logic.shared.helpers")

local LOCK_TILES = {
    {
        hook_id = "aftershock_exoplanet:tiles.unlock_afs_crate",
        examine_handler = "tile_examine_f_sealed_intermodal_crate_unlock_afs_crate",
        t_delay = 1200,
        difficulty = 9,
        t_radius = 0,
    },
    {
        hook_id = "aftershock_exoplanet:tiles.unlock_afs_display_case",
        examine_handler = "tile_examine_f_reinforced_displaycase_unlock_afs_display_case",
        t_delay = 1200,
        difficulty = 10,
        t_radius = 0,
    },
    {
        hook_id = "aftershock_exoplanet:tiles.unlock_afs_security_panel",
        examine_handler = "tile_examine_f_security_panel_unlock_afs_security_panel",
        t_delay = 1200,
        difficulty = 10,
        t_radius = 6,
    },
    {
        hook_id = "aftershock_exoplanet:tiles.unlock_afs_security_panel_10",
        examine_handler = "tile_examine_f_security_panel_10_unlock_afs_security_panel_10",
        t_delay = 1200,
        difficulty = 10,
        t_radius = 10,
    },
    {
        hook_id = "aftershock_exoplanet:tiles.unlock_afs_e_safe",
        examine_handler = "tile_examine_f_e_safe_l_unlock_afs_e_safe",
        t_delay = 3600,
        difficulty = 13,
        t_radius = 1,
    },
    {
        hook_id = "aftershock_exoplanet:tiles.unlock_afs_cryo_storage_unit",
        examine_handler = "tile_examine_f_cryo_storage_l_unlock_afs_cryo_storage_unit",
        t_delay = 1200,
        difficulty = 8,
        t_radius = 0,
        hack_success_hook = "aftershock_exoplanet:cybernetics_hacking.hack_cryo_storage_unit_success",
    },
    {
        hook_id = "aftershock_exoplanet:tiles.unlock_afs_metal_door",
        examine_handler = "tile_examine_t_afs_door_metal_elocked_unlock_afs_metal_door",
        t_delay = 1200,
        difficulty = 9,
        t_radius = 0,
    },
}

for _, spec in ipairs(LOCK_TILES) do
    hooks.define {
        id = spec.hook_id,
        kind = "action",
        params = {
            actor = "creature?",
            pos = "tripoint?",
        },
        run = function(p)
            local actor = p.actor or services.characters.avatar()
            if spec.hack_success_hook then
                H.set_var(actor, "hack_success_hook", spec.hack_success_hook)
            end
            return hooks.call("aftershock_exoplanet:cybernetics_hacking.start_lock_hack", {
                actor = actor,
                furn_pos = p.pos,
                t_delay = spec.t_delay,
                difficulty = spec.difficulty,
                t_radius = spec.t_radius,
                hack_success_hook = spec.hack_success_hook,
            })
        end,
    }

    ccb.runtime.handler(spec.examine_handler, function(payload)
        local pos = payload and payload.position
        local furn_pos = pos and services.coords.tripoint_abs_ms(pos.x, pos.y, pos.z) or nil
        hooks.call(spec.hook_id, {
            actor = payload and payload.character or nil,
            pos = furn_pos,
        })
    end)
end
