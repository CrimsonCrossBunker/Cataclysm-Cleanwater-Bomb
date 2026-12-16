--- Debug and interactive test hooks migrated from eoc_random_encounters.lua for dda.

local ccb = require("ccb")
local hooks = require("ccb_hooks")
local helpers = require("logic.shared.world_portal_helpers")
local services = ccb.services

hooks.define {
    id = "dda:random_encounters.hello_world_msg",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function(p)
        helpers.notice("hello world", helpers.opt_actor(p))
        return true
    end,
}

hooks.define {
    id = "dda:random_encounters.null_talker_test",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function()
        hooks.call("dda:random_encounters.hello_world_msg", {})
        return true
    end,
}

hooks.define {
    id = "dda:random_encounters.debug_quick_setup",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function(p)
        helpers.notice("EOC_DEBUG_QUICK_SETUP is automatically executed when using quick setup.  Override it for custom functionality during quick setup.", helpers.resolve_actor(p))
        return true
    end,
}

hooks.define {
    id = "dda:random_encounters.debug_tell_me_time",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        for _, spec in ipairs({
            { var = "TIME_TILL_SUNSET", kind = "sunset", msg = "Minutes remaining until sunset is <global_val:TIME_TILL_SUNSET>" },
            { var = "TIME_TILL_NIGHT", kind = "night_time", msg = "Minutes remaining until night time is <global_val:TIME_TILL_NIGHT>" },
            { var = "TIME_TILL_SUNRISE", kind = "sunrise", msg = "Minutes remaining until sunrise is <global_val:TIME_TILL_SUNRISE>" },
            { var = "TIME_TILL_DAYTIME", kind = "daylight_time", msg = "Minutes remaining until daylight is <global_val:TIME_TILL_DAYTIME>" },
            { var = "TIME_TILL_NOON", kind = "noon", msg = "Minutes remaining until noon is <global_val:TIME_TILL_NOON>" },
        }) do
            helpers.set_global(spec.var, helpers.time_until_named(spec.kind, false) / 60)
            helpers.msg(spec.msg, "good", actor)
        end
        return true
    end,
}

hooks.define {
    id = "dda:random_encounters.can_see_location_test_nest",
    kind = "action",
    params = { actor = "creature?", pos = "tripoint?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local pos = helpers.to_tripoint(type(p) == "table" and p.pos or nil)
        local vars = { pos = pos }
        if actor and pos and services.characters.can_see_location(actor, pos).value == true then
            helpers.notice("<u_name> can see <context_val:pos>.", actor, nil, vars)
            return true
        end
        helpers.notice("<u_name> can't see <context_val:pos>.", actor, nil, vars)
        return false
    end,
}

hooks.define {
    id = "dda:random_encounters.can_see_location_test",
    kind = "action",
    params = { actor = "creature?", pos = "tripoint?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local pos = helpers.to_tripoint(type(p) == "table" and p.pos or nil)
        helpers.notice("Select point", actor)
        if pos then
            local see = actor ~= nil and services.characters.can_see_location(actor, pos).value == true
            helpers.notice(see and "You can see <context_val:pos>." or "You can't see <context_val:pos>.", actor, nil, { pos = pos })
            local nr = services.npcs.loaded()
            for _, n in ipairs((nr and nr.ok and nr.value) or {}) do
                hooks.call("dda:random_encounters.can_see_location_test_nest", { actor = n.handle or n, pos = pos })
            end
        else
            helpers.notice("Canceled", actor)
        end
        return true
    end,
}

hooks.define {
    id = "dda:random_encounters.player_see_test_nest",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if actor and services.creatures.player_can_see(actor).value == true then
            helpers.notice("You can see <u_name>.", actor)
            return true
        end
        helpers.notice("You can't see <u_name>.", actor)
        return false
    end,
}

hooks.define {
    id = "dda:random_encounters.player_see_test",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function()
        local nr = services.npcs.loaded()
        for _, n in ipairs((nr and nr.ok and nr.value) or {}) do
            hooks.call("dda:random_encounters.player_see_test_nest", { actor = n.handle or n })
        end
        return true
    end,
}

hooks.define {
    id = "dda:random_encounters.foreach_test",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        helpers.notice("[foreach_test]id of flags", actor)
        local pg = services.registry.list("json_flag", { limit = 5000 })
        for _, e in ipairs((pg and pg.items) or {}) do
            helpers.notice("<context_val:id>", actor, nil, { id = e.id and e.id.value or tostring(e) })
        end
        helpers.notice("[foreach_test]item group", actor)
        local ig = helpers.safe_id("item_group", "forest")
        if ig then
            for _, e in ipairs(services.items.possible_from_group(ig) or {}) do
                helpers.notice("<context_val:id>", actor, nil, { id = e.value or tostring(e) })
            end
        end
        helpers.notice("[foreach_test]monster group", actor)
        local mg = helpers.safe_id("monster_group", "GROUP_ANIMALPOUND_DOGS")
        if mg then
            local gr = services.spawns.group_members(mg)
            for _, e in ipairs((gr.ok and gr.value) or {}) do
                helpers.notice("<context_val:id>", actor, nil, { id = e.id and e.id.value or tostring(e) })
            end
        end
        helpers.notice("[foreach_test]string array", actor)
        for _, ch in ipairs({ "a", "b", "c", "d", "e" }) do
            helpers.notice("<context_val:id>", actor, nil, { id = ch })
        end
        return true
    end,
}

hooks.define {
    id = "dda:random_encounters.has_any_test",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_effect(actor, "hot", "torso") or helpers.has_effect(actor, "cold", "torso") then
            helpers.notice("You are hot or cold.", actor)
            return true
        end
        helpers.notice("You are not hot or cold.", actor)
        return false
    end,
}

hooks.define {
    id = "dda:random_encounters.if_else_test",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.var_str(actor, "eoc_sample_if_else_test") == "yes" then
            helpers.notice("You have variable.", actor)
        else
            helpers.notice("You don't have variable.", actor)
            helpers.set_var(actor, "eoc_sample_if_else_test", "yes")
            helpers.notice("Variable added.", actor)
        end
        return true
    end,
}

for _, spec in ipairs({
    { id = "dda:random_encounters.query_tile_test_anywhere", prompt = "Select point" },
    { id = "dda:random_encounters.query_tile_test_around", prompt = "Choose direction" },
    { id = "dda:random_encounters.query_tile_test_line_of_sight", prompt = "Select point" },
}) do
    hooks.define {
        id = spec.id,
        kind = "action",
        params = { actor = "creature?", pos = "tripoint?" },
        returns = "boolean",
        run = function(p)
            local actor = helpers.resolve_actor(p)
            local pos = helpers.to_tripoint(type(p) == "table" and p.pos or nil)
            helpers.notice(spec.prompt, actor)
            helpers.notice(pos and "<context_val:pos>" or "Canceled", actor, nil, { pos = pos })
            return true
        end,
    }
end

for idx = 1, 2 do
    hooks.define {
        id = "dda:random_encounters.selector_test_" .. idx,
        kind = "action",
        params = { actor = "creature?" },
        returns = "boolean",
        run = function()
            helpers.set_global("key1", idx)
            return true
        end,
    }
end

hooks.define {
    id = "dda:random_encounters.selector_test_3",
    kind = "action",
    params = { actor = "creature?", val = "any?" },
    returns = "boolean",
    run = function(p)
        helpers.set_global("key1", (type(p) == "table" and tonumber(p.val)) or 0)
        return true
    end,
}

hooks.define {
    id = "dda:random_encounters.selector_test_4.can",
    kind = "query",
    params = { actor = "creature?", val = "any?" },
    returns = "boolean",
    run = function() return false end,
}

hooks.define {
    id = "dda:random_encounters.selector_test_4",
    kind = "action",
    params = { actor = "creature?", val = "any?" },
    returns = "boolean",
    when = function() return false end,
    run = function(p)
        if 1 < 0 then
            helpers.set_global("key1", (type(p) == "table" and tonumber(p.val)) or 0)
            return true
        end
        return false
    end,
}

hooks.define {
    id = "dda:random_encounters.selector_test",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local vars = { title = services.translate("EOC Selector Test"), name = "name_3", description = services.translate("option 3") }
        helpers.run_choice_menu("<context_val:title>", {
            { index = 1, hook = "dda:random_encounters.selector_test_1", label = "name_1", description = "option 1", hotkey = "a", show_disabled = true },
            { index = 2, hook = "dda:random_encounters.selector_test_2", label = "name_2", description = "option 2", hotkey = "b", show_disabled = true },
            { index = 3, hook = "dda:random_encounters.selector_test_3", label = "<context_val:name>", description = "<context_val:description>", hotkey = "c", show_disabled = true },
            { index = 4, hook = "dda:random_encounters.selector_test_4", query_hook = "dda:random_encounters.selector_test_4.can", label = "should_fail", description = "should not be available", hotkey = "d", show_disabled = true },
        }, actor, nil, vars, { allow_cancel = true })
        return true
    end,
}

hooks.define {
    id = "dda:random_encounters.selector_test_hidden",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function(p)
        helpers.run_choice_menu("Select an option", {
            { index = 1, hook = "dda:random_encounters.selector_test_1", label = "name_1", description = "option 1", hotkey = "a" },
            { index = 2, hook = "dda:random_encounters.selector_test_2", label = "name_2", description = "option 2", hotkey = "b" },
            { index = 3, hook = "dda:random_encounters.selector_test_3", label = "name_3", description = "option 3", hotkey = "c" },
            { index = 4, hook = "dda:random_encounters.selector_test_4", query_hook = "dda:random_encounters.selector_test_4.can", label = "should_fail", description = "should not be available", hotkey = "d" },
        }, helpers.resolve_actor(p), nil, nil, { allow_cancel = false })
        return true
    end,
}

hooks.define {
    id = "dda:random_encounters.set_talker_test",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local s = helpers.char_snap(actor)
        if s and s.id then
            helpers.set_global("u_character_id", s.id)
        end
        helpers.notice("Your character id is <global_val:u_character_id>", actor)
        return true
    end,
}

hooks.define {
    id = "dda:random_encounters.teleport_test_do",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function(p)
        helpers.teleport(helpers.resolve_actor(p), helpers.get_global_tripoint("teleport_test_pos"))
        return true
    end,
}

hooks.define {
    id = "dda:random_encounters.teleport_test_other_do",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    returns = "boolean",
    run = function(p)
        local target = helpers.resolve_target(p)
        if target then
            helpers.teleport(target, helpers.get_global_tripoint("teleport_test_pos"))
        end
        return true
    end,
}

hooks.define {
    id = "dda:random_encounters.teleport_test_other",
    kind = "action",
    params = { actor = "creature?", target = "creature?", loc = "tripoint?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local loc = helpers.to_tripoint(type(p) == "table" and p.loc or nil)
        helpers.notice("Select point", actor)
        if loc then
            hooks.call("dda:random_encounters.teleport_test_other_do", { actor = actor, target = helpers.resolve_target(p) })
        else
            helpers.notice("Canceled", actor)
        end
        return true
    end,
}

hooks.define {
    id = "dda:random_encounters.teleport_test_setloc",
    kind = "action",
    params = { actor = "creature?", pos = "tripoint?", teleport_test_pos = "any?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local tp = type(p) == "table" and p.teleport_test_pos or nil
        helpers.notice("Select point", actor)
        helpers.notice(tp ~= nil and "<context_val:pos>" or "Canceled", actor, nil, { pos = type(p) == "table" and p.pos or nil })
        return true
    end,
}

hooks.define {
    id = "dda:random_encounters.teleport_test",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function(p)
        helpers.run_choice_menu("Select an option", {
            { index = 1, hook = "dda:random_encounters.teleport_test_setloc", label = "Set location", description = "Set location", hotkey = "a", show_disabled = true },
            { index = 2, hook = "dda:random_encounters.teleport_test_do", label = "Teleport", description = "Teleport", hotkey = "b", show_disabled = true },
            { index = 3, hook = "dda:random_encounters.teleport_test_other", label = "Teleport other", description = "Teleport other", hotkey = "c", show_disabled = true },
        }, helpers.resolve_actor(p), nil, nil, { allow_cancel = true })
        return true
    end,
}

hooks.define {
    id = "dda:random_encounters.variable_weight_volume_test1",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        helpers.set_var(actor, "weight_test", helpers.creature_weight(actor))
        helpers.set_var(actor, "volume_test", helpers.creature_volume(actor))
        helpers.notice("<u_name> weight: <u_val:weight_test> volume: <u_val:volume_test>", actor)
        return true
    end,
}

hooks.define {
    id = "dda:random_encounters.variable_test",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        helpers.notice("[Skill experience test]", actor)
        helpers.set_var(actor, "skill_test", helpers.char_skill_exp(actor, "swimming", false))
        helpers.notice("Swimming skill experience before: <u_val:skill_test>", actor)
        local sg = helpers.safe_id("skill", "swimming")
        if actor and sg then
            services.skills.set(actor, sg, { exercise_percent = math.floor(helpers.char_skill_exp(actor, "swimming", false) + 10) })
        end
        helpers.set_var(actor, "skill_test", helpers.char_skill_exp(actor, "swimming", false))
        helpers.notice("Swimming skill experience after: <u_val:skill_test>", actor)
        helpers.notice("[Weight and volume test]", actor)
        hooks.call("dda:random_encounters.variable_weight_volume_test1", { actor = actor })
        helpers.run_inv_items(actor, {
            mode = "all",
            on_item = function(item_handle)
                hooks.call("dda:refugee_factions.variable_weight_volume_test2", { actor = actor, target_item = item_handle })
            end,
        })
        return true
    end,
}
