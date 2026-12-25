--- Item use/tick handlers and shield generator hooks for Aftershock: Exoplanet.
local ccb = require("ccb")
local hooks = require("ccb_hooks")
local H = require("logic.shared.helpers")

hooks.define {
    id = "aftershock_exoplanet:cybernetics.afs_backpack_shieldgen_tick.can",
    kind = "query",
    params = {
        actor = "creature?",
    },
    run = function(p)
        return p.actor ~= nil
    end,
}

hooks.define {
    id = "aftershock_exoplanet:cybernetics.afs_backpack_shieldgen_tick",
    kind = "action",
    params = {
        actor = "creature?",
        target_item = "item?",
    },
    run = function(p)
        if p.actor ~= nil then
            H.set_var(p.actor, "shield_power_ratio", H.bionic_power(p.target_item, "power_percentage"))
            return true
        end
        H.transform_item(p.target_item, "afs_backpack_shieldgen")
        return false
    end,
}

hooks.define {
    id = "aftershock_exoplanet:cybernetics.afs_energy_shield",
    kind = "action",
    params = {
        actor = "creature?",
        target_item = "item?",
    },
    run = function(p)
        return hooks.call("aftershock_exoplanet:cybernetics_hacking.afs_do_shield", {
            actor = p.actor,
        })
    end,
}

hooks.define {
    id = "aftershock_exoplanet:cybernetics.afs_backpack_shieldgen_activate",
    kind = "action",
    params = {
        actor = "creature?",
        target_item = "item?",
    },
    run = function(p)
        return hooks.call("aftershock_exoplanet:cybernetics_hacking.start_shield", {
            actor = p.actor,
            target_item = p.target_item,
            transform_target = "afs_backpack_shieldgen_on",
            shield_max_hp = 600,
            shield_regen = 2,
            shield_regen_rate = 1,
            turn_cost = 1,
            success_message = "a",
            failure_message = "b",
        })
    end,
}

hooks.define {
    id = "aftershock_exoplanet:cybernetics.afs_backpack_shieldgen_deactivate",
    kind = "action",
    params = {
        actor = "creature?",
        target_item = "item?",
    },
    run = function(p)
        return hooks.call("aftershock_exoplanet:cybernetics_hacking.stop_shield", {
            actor = p.actor,
            target_item = p.target_item,
            transform_target = "afs_backpack_shieldgen",
        })
    end,
}

ccb.runtime.handler("item_tick_afs_energy_shield", function(payload)
    hooks.call("aftershock_exoplanet:cybernetics.afs_energy_shield", {
        actor = payload and payload.character or nil,
        target_item = payload and payload.item or nil,
    })
    return 0
end)

ccb.runtime.handler("item_use_afs_backpack_shieldgen_activate", function(payload)
    hooks.call("aftershock_exoplanet:cybernetics.afs_backpack_shieldgen_activate", {
        actor = payload and payload.character or nil,
        target_item = payload and payload.item or nil,
    })
    return 0
end)

ccb.runtime.handler("item_use_afs_backpack_shieldgen_deactivate", function(payload)
    hooks.call("aftershock_exoplanet:cybernetics.afs_backpack_shieldgen_deactivate", {
        actor = payload and payload.character or nil,
        target_item = payload and payload.item or nil,
    })
    return 0
end)

ccb.runtime.handler("item_tick_afs_backpack_shieldgen_tick", function(payload)
    hooks.call("aftershock_exoplanet:cybernetics.afs_backpack_shieldgen_tick", {
        actor = payload and payload.character or nil,
        target_item = payload and payload.item or nil,
    })
    return 0
end)

ccb.runtime.handler("item_use_afs_call_augustmoon_shuttle", function(payload)
    hooks.call("aftershock_exoplanet:spaceship_navigation.afs_call_augustmoon_shuttle", {
        actor = payload and payload.character or nil,
    })
    return 0
end)

do
    local item = ccb.content.Item { id = "afs_energy_shield", copy_from = "afs_energy_shield" }
    item:on_tick("item_tick_afs_energy_shield")
    ccb.content.replace(item)
end
do
    local item = ccb.content.Item { id = "afs_backpack_shieldgen", copy_from = "afs_backpack_shieldgen" }
    item:on_use("item_use_afs_backpack_shieldgen_activate", ccb.content.text("Activate"), nil, { ammo_scale = 1 })
    ccb.content.replace(item)
end
do
    local item = ccb.content.Item { id = "afs_backpack_shieldgen_on", copy_from = "afs_backpack_shieldgen_on" }
    item:on_use("item_use_afs_backpack_shieldgen_deactivate", ccb.content.text("Deactivate"), nil, { ammo_scale = 0 })
    item:on_tick("item_tick_afs_backpack_shieldgen_tick")
    ccb.content.replace(item)
end
do
    local item = ccb.content.Item { id = "afs_shuttle_radiobeacon", copy_from = "afs_shuttle_radiobeacon" }
    item:on_use("item_use_afs_call_augustmoon_shuttle", ccb.content.text("Activate"), ccb.content.text("Call a shuttle."))
    ccb.content.replace(item)
end
