-- Teleportation gateway anchors, relocation portals, and dilated gateway slot selectors.

local ccb = require("ccb")
local hooks = require("ccb_hooks")
local helpers = require("logic.shared.helpers")
local menus = require("logic.shared.menus")
local psionics = require("logic.shared.psionics")
local services = ccb.services

local function pad2(i)
    return i < 10 and ("0" .. i) or tostring(i)
end

local function has_gateway_slot(actor, slot)
    return helpers.var_exists(actor, "gateway_destination_" .. slot)
end

local function can_use_gateway_slot(actor, slot)
    if slot <= 1 then
        return true
    end
    local lvl = helpers.spell_level(actor, "teleport_gateway")
    local mem = 1 + (helpers.has_trait(actor, "GOODMEMORY") and 0.2 or 0)
    local forg = 1 + (helpers.has_trait(actor, "FORGETFUL") and 0.33 or 0)
    return (((lvl * mem) / forg) / 3) >= (slot - 1)
end

local function is_dimensionally_anchored(actor)
    return helpers.has_worn_flag(actor, "DIMENSIONAL_ANCHOR")
        or helpers.has_flag(actor, "DIMENSIONAL_ANCHOR")
        or helpers.has_flag(actor, "TELEPORT_LOCK")
end

for slot = 1, 10 do
    local nn = pad2(slot)
    local dest_key = "gateway_destination_" .. slot
    local name_key = "gateway_destination_name_" .. slot
    local attune_hook = "mom:teleportation_gateways.teleport_gateway_attune_" .. nn
    local attune_ok_hook = attune_hook .. "_success"
    local tp_hook = "mom:teleportation_gateways.teleport_gateway_teleport_" .. nn
    local sel_hook = "mom:teleportation_gateways.teleport_gateway_selector_" .. nn
    local rel_sel_hook = "mom:teleportation_gateways.teleport_relocation_select_" .. nn
    local rel_tp_hook = "mom:teleportation_gateways.teleport_relocation_teleport_" .. nn
    local rel_fail_hook = "mom:teleportation_gateways.teleport_relocation_teleport_fail_" .. nn
    local dil_sel_hook = "mom:teleportation_gateways.teleport_dilated_gateway_select_" .. nn

    hooks.define({
        id = attune_hook .. ".can",
        kind = "query",
        params = { actor = "creature?" },
        run = function(_) return true end,
    })

    hooks.define({
        id = attune_hook,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            local actor = helpers.resolve_actor(p)
            hooks.call("mom:teleportation_powers.teleporter_attuning_message", { actor = actor })
            helpers.add_effect(actor, "effect_teleporter_attuning_to_area", 28800)
            helpers.assign_activity(actor, "ACT_PSI_TELEPORTER_ATTUNING", 28800)
            local delay = math.floor(28800 - helpers.clamp(helpers.spell_level(actor, "teleport_gateway") * 1200, 0, 27000))
            hooks.schedule(delay, attune_ok_hook, { actor = actor }, actor and { scope = "character", actor = actor } or nil)
            return true
        end,
    })

    hooks.define({
        id = attune_ok_hook,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            local actor = helpers.resolve_actor(p)
            if not helpers.has_effect(actor, "effect_teleporter_attuning_to_area") then
                return false
            end
            local label = menus.input_text("Input a destination name:", "", actor)
            if label ~= nil then
                helpers.set_var(actor, name_key, label)
            end
            local pos = helpers.creature_pos(actor)
            if pos then
                helpers.set_var(actor, dest_key, pos)
            end
            hooks.call("mom:teleportation_powers.teleporter_attuned_message", { actor = actor })
            return true
        end,
    })

    hooks.define({
        id = tp_hook .. ".can",
        kind = "query",
        params = { actor = "creature?" },
        run = function(p)
            return has_gateway_slot(helpers.resolve_actor(p), slot)
        end,
    })

    hooks.define({
        id = tp_hook,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            local actor = helpers.resolve_actor(p)
            if not has_gateway_slot(actor, slot) then
                return false
            end
            if helpers.var_num(actor, "teleport_total_carried_volume") >= 0 then
                if slot == 2 then
                    helpers.msg("Destination coordinates are <u_val:gateway_destination_2>.", "debug", actor)
                end
                helpers.teleport(actor, helpers.get_tripoint(actor, dest_key))
                hooks.call("mom:teleportation_gateways.teleporter_gateway_message", { actor = actor })
            else
                hooks.call("mom:teleportation_gateways.teleporter_gateway_message_carrying_too_much", { actor = actor })
            end
            return true
        end,
    })

    hooks.define({
        id = sel_hook .. ".can",
        kind = "query",
        params = { actor = "creature?" },
        run = function(p)
            return can_use_gateway_slot(helpers.resolve_actor(p), slot)
        end,
    })

    hooks.define({
        id = sel_hook,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            local actor = helpers.resolve_actor(p)
            if not can_use_gateway_slot(actor, slot) then
                return false
            end
            menus.choose(actor, {
                title = "Select an option",
                allow_cancel = true,
                choices = {
                    {
                        id = "teleport",
                        label = string.format("Destination: <u_val:%s>", name_key),
                        description = string.format("Teleport to <u_val:%s>.", name_key),
                        hotkey = "1",
                        when = function(a) return hooks.query(tp_hook .. ".can", { actor = a }) end,
                        run = tp_hook,
                    },
                    {
                        id = "attune",
                        label = "Attune to Area",
                        description = "Attune to a new destination.",
                        hotkey = "2",
                        when = function(a) return hooks.query(attune_hook .. ".can", { actor = a }) end,
                        run = attune_hook,
                    },
                },
            }, p)
            return true
        end,
    })

    hooks.define({
        id = rel_sel_hook .. ".can",
        kind = "query",
        params = { actor = "creature?" },
        run = function(p)
            return has_gateway_slot(helpers.resolve_actor(p), slot)
        end,
    })

    hooks.define({
        id = rel_sel_hook,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            local actor = helpers.resolve_actor(p)
            if not has_gateway_slot(actor, slot) then
                return false
            end
            local max_vol = ((helpers.spell_level(actor, "teleport_relocation") * 10000) + 10000) * psionics.psionic_power_modifiers(actor)
            helpers.run_inv_items(actor, {
                slot = "wielded",
                mode = "all",
                filter = function(item)
                    local vol = helpers.creature_volume(item)
                    return vol > 0 and vol <= max_vol
                end,
                on_item = function(item)
                    hooks.call(rel_tp_hook, { actor = actor, target_item = item })
                end,
                on_empty = function(a)
                    hooks.call(rel_fail_hook, { actor = a })
                end,
            })
            return true
        end,
    })

    hooks.define({
        id = rel_tp_hook,
        kind = "action",
        params = { actor = "creature?", target_item = "item?" },
        run = function(p)
            local actor = helpers.resolve_actor(p)
            local item = helpers.resolve_item(p)
            if item then
                helpers.teleport(item, helpers.get_tripoint(actor, dest_key))
            end
            helpers.msg("The items in your hands vanish with a faint pop sound.", "neutral", actor)
            return true
        end,
    })

    hooks.define({
        id = rel_fail_hook,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            helpers.msg("The items in your hands flicker and appear to shrink before returning to normal.  Nothing else happens.", "neutral", helpers.resolve_actor(p))
            return true
        end,
    })

    hooks.define({
        id = dil_sel_hook .. ".can",
        kind = "query",
        params = { actor = "creature?" },
        run = function(p)
            return has_gateway_slot(helpers.resolve_actor(p), slot)
        end,
    })

    hooks.define({
        id = dil_sel_hook,
        kind = "action",
        params = { actor = "creature?", target = "creature?" },
        run = function(p)
            local actor = helpers.resolve_actor(p)
            local target = helpers.resolve_target(p)
            if not has_gateway_slot(actor, slot) then
                return false
            end
            local src = (target and has_gateway_slot(target, slot)) and target or actor
            local pos = helpers.get_tripoint(src, dest_key)
            if pos then
                helpers.set_var(actor, "dilated_gateway_location", pos)
            end
            hooks.call("mom:teleportation_gateways.dilated_gateway_activate", { actor = actor })
            return true
        end,
    })
end

hooks.define({
    id = "mom:teleportation_gateways.teleport_gateway_selector",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if is_dimensionally_anchored(actor) then
            helpers.msg("You feel a strange, inward force.", "bad", actor)
            return false
        end
        hooks.call("mom:teleportation_powers.teleport_self_carried_volume_checker", { actor = actor })
        local lim = ((helpers.spell_level(actor, "teleport_gateway") * 7500) + 10000) * psionics.psionic_power_modifiers(actor)
        helpers.set_var(actor, "teleport_total_carried_volume", helpers.var_num(actor, "teleport_total_carried_volume") <= lim and 1 or -1)
        local choices = {}
        for slot = 1, 10 do
            local nn = pad2(slot)
            local hook_id = "mom:teleportation_gateways.teleport_gateway_selector_" .. nn
            choices[#choices + 1] = {
                id = "slot_" .. nn,
                label = string.format("Gateway: <u_val:gateway_destination_name_%d>", slot),
                description = "Teleport/Attune to a destination.",
                hotkey = slot == 10 and "0" or tostring(slot),
                when = function(a) return hooks.query(hook_id .. ".can", { actor = a }) end,
                run = hook_id,
            }
        end
        menus.choose(actor, {
            title = "Select an option",
            allow_cancel = true,
            choices = choices,
        }, p)
        return true
    end,
})

hooks.define({
    id = "mom:teleportation_gateways.teleport_relocation_teleport_fail_no_held_item_pre",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        helpers.msg("Try as you might, you cannot teleport nothing.", "neutral", helpers.resolve_actor(p))
        return true
    end,
})

hooks.define({
    id = "mom:teleportation_gateways.teleport_relocation_selector",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local choices = {}
        for slot = 1, 10 do
            local nn = pad2(slot)
            local hook_id = "mom:teleportation_gateways.teleport_relocation_select_" .. nn
            choices[#choices + 1] = {
                id = "rel_" .. nn,
                label = string.format("Item Portal: <u_val:gateway_destination_name_%d>", slot),
                description = "Teleport items to a destination.",
                hotkey = slot == 10 and "0" or tostring(slot),
                when = function(a) return hooks.query(hook_id .. ".can", { actor = a }) end,
                run = hook_id,
            }
        end
        menus.choose(actor, {
            title = "Select an option",
            allow_cancel = true,
            choices = choices,
        }, p)
        return true
    end,
})

hooks.define({
    id = "mom:teleportation_gateways.teleport_relocation_pre_check",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        helpers.run_inv_items(actor, {
            slot = "wielded",
            mode = "all",
            filter = function(item) return helpers.creature_volume(item) > 0 end,
            on_item = function()
                hooks.call("mom:teleportation_gateways.teleport_relocation_selector", { actor = actor })
            end,
            on_empty = function(a)
                hooks.call("mom:teleportation_gateways.teleport_relocation_teleport_fail_no_held_item_pre", { actor = a })
            end,
        })
        return true
    end,
})

hooks.define({
    id = "mom:teleportation_gateways.teleport_dilated_gateway_selector",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local choices = {}
        for slot = 1, 10 do
            local nn = pad2(slot)
            local hook_id = "mom:teleportation_gateways.teleport_dilated_gateway_select_" .. nn
            choices[#choices + 1] = {
                id = "dil_" .. nn,
                label = string.format("Dilated Gateway: <u_val:gateway_destination_name_%d>", slot),
                description = "Teleport target to a destination.",
                hotkey = slot == 10 and "0" or tostring(slot),
                when = function(a) return hooks.query(hook_id .. ".can", { actor = a }) end,
                run = hook_id,
            }
        end
        menus.choose(actor, {
            title = "Select an option",
            allow_cancel = true,
            choices = choices,
        }, p)
        return true
    end,
})
