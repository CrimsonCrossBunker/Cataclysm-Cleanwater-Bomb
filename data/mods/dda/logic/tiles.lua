--- Tile examination, map reading, and M224 mortar hooks and runtime handlers for dda.

local ccb = require("ccb")
local hooks = require("ccb_hooks")
local helpers = require("logic.shared.world_portal_helpers")
local services = ccb.services

hooks.define {
    id = "dda:tiles.activate_map",
    kind = "action",
    params = { actor = "creature", target_item = "item?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local item = helpers.resolve_item(p)
        helpers.activate_item_action(item, actor, "reveal_map")
        return true
    end,
}

hooks.define {
    id = "dda:tiles.pick_and_read_map",
    kind = "action",
    params = { actor = "creature?", pos = "tripoint?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local pos = helpers.to_tripoint(type(p) == "table" and p.pos or nil)
        helpers.run_map_items(actor, {
            mode = "all",
            pos = pos,
            min_r = 0,
            max_r = 0,
            criteria = { { category = "maps" } },
            on_item = function(item_handle)
                hooks.call("dda:tiles.activate_map", { actor = actor, target_item = item_handle })
            end,
        })
        return true
    end,
}

local SHOT_PROPELLANT_RANGES = { 400, 1340, 2150, 2890 }

hooks.define {
    id = "dda:tiles.60mm_shot",
    kind = "action",
    params = { actor = "creature?", pos = "tripoint?", target = "tripoint?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        helpers.add_effect(actor, "aimed_60mm", 180)
        local sg = helpers.safe_id("skill", "launcher")
        if actor and sg then
            services.skills.set(actor, sg, { exercise_percent = math.floor(helpers.char_skill_exp(actor, "launcher", false) + 1) })
        end
        local origin = helpers.creature_pos(actor)
        local target = helpers.to_tripoint(type(p) == "table" and p.target or nil)
        if origin and target then
            local dist = math.max(math.abs((origin.x or 0) - (target.x or 0)), math.abs((origin.y or 0) - (target.y or 0)))
            for i = 1, #SHOT_PROPELLANT_RANGES do
                if dist <= SHOT_PROPELLANT_RANGES[i] then
                    helpers.spawn_item(actor, "60mm_propellant", 1)
                end
            end
        end
        return true
    end,
}

ccb.runtime.handler("tile_examine_f_board_map_eoc_pick_and_read_map", function(payload)
    local actor = type(payload) == "table" and payload.character or nil
    local pos = helpers.to_tripoint(type(payload) == "table" and payload.position or nil)
    hooks.call("dda:tiles.pick_and_read_map", { actor = actor, pos = pos })
end)

ccb.runtime.handler("mortar_cond_m224_mortar", function(payload)
    local actor = type(payload) == "table" and payload.character or nil
    return helpers.char_skill(actor, "launcher") >= 1
end)

ccb.runtime.handler("mortar_dur_m224_mortar", function(payload)
    local actor = type(payload) == "table" and payload.character or nil
    local skill = math.max(1, helpers.char_skill(actor, "launcher"))
    if helpers.effect_dur(actor, "aimed_60mm") > 1 then
        return math.max(5, 16 / skill)
    end
    return math.max(60, 190 / skill)
end)

ccb.runtime.handler("mortar_dev_m224_mortar", function(payload)
    local actor = type(payload) == "table" and payload.character or nil
    local skill = math.max(1, helpers.char_skill(actor, "launcher"))
    return math.max(0.02, 0.1 / skill)
end)

ccb.runtime.handler("w16b_mortar_f_m224_mortar_fired", function(payload)
    if not payload or not payload.furniture or payload.furniture.value ~= "f_m224_mortar" then
        return
    end
    local target = helpers.to_tripoint(payload.target)
    hooks.call("dda:tiles.60mm_shot", { actor = payload.character, target = target })
end)

ccb.runtime.hook("on_mortar_fired", "w16b_mortar_f_m224_mortar_fired")
