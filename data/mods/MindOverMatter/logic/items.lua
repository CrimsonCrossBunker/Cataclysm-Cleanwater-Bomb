-- Item-use runtime handlers and item replacements for MindOverMatter.

local ccb = require("ccb")
local hooks = require("ccb_hooks")

ccb.runtime.handler("item_use_force_field_generator_activation", function(payload)
    hooks.call("mom:matrix_awakening.force_field_generator_activation", {
        actor = payload and payload.character or nil,
        target_item = payload and payload.item or nil,
    })
    return 0
end)

ccb.runtime.handler("item_use_nether_effect_apply_teleport_misjump", function(payload)
    hooks.call("mom:teleportation_gateways.nether_effect_apply_teleport_misjump", {
        actor = payload and payload.character or nil,
        target_item = payload and payload.item or nil,
    })
    return 1
end)

ccb.runtime.handler("item_use_mom_abjuration_stone_effects", function(payload)
    hooks.call("mom:nether_attunement.abjuration_stone_effects", {
        actor = payload and payload.character or nil,
        target_item = payload and payload.item or nil,
    })
    return 1
end)

ccb.runtime.handler("item_use_mom_cascade_stone_effects", function(payload)
    hooks.call("mom:nether_attunement.cascade_stone_effects", {
        actor = payload and payload.character or nil,
        target_item = payload and payload.item or nil,
    })
    return 1
end)

ccb.runtime.handler("item_use_psi_transporter_remote_teleport", function(payload)
    hooks.call("mom:teleportation_gateways.psi_transporter_remote_teleport", {
        actor = payload and payload.character or nil,
        target_item = payload and payload.item or nil,
    })
    return 0
end)

local ITEM_USE_BINDINGS = {
    { id = "force_field_generator", handler = "item_use_force_field_generator_activation", name = ccb.content.text("Activate"), msg = ccb.content.text("Insert a black matrix crystal and flip the toggle.") },
    { id = "translation_stone", handler = "item_use_nether_effect_apply_teleport_misjump", name = ccb.content.text("Activate"), msg = ccb.content.text("Seems like movement in solid form.") },
    { id = "abjuration_stone", handler = "item_use_mom_abjuration_stone_effects", name = ccb.content.text("Activate"), msg = ccb.content.text("Seems like a localized disruption.") },
    { id = "cascade_stone", handler = "item_use_mom_cascade_stone_effects", name = ccb.content.text("Activate"), msg = ccb.content.text("Seems like compressed power.") },
    { id = "psionic_transporter_remote_on", handler = "item_use_psi_transporter_remote_teleport", name = ccb.content.text("Activate the remote"), msg = ccb.content.text("Begin the transportation process.  It will take several minutes for the remote to zero in on the beacon location.") },
}

for _, spec in ipairs(ITEM_USE_BINDINGS) do
    local item = ccb.content.Item { id = spec.id, copy_from = spec.id }
    item:on_use(spec.handler, spec.name, spec.msg)
    ccb.content.replace(item)
end
