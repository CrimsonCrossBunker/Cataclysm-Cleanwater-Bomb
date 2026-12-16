local ccb = require("ccb")
local hooks = require("ccb_hooks")
local services = ccb.services
local variables = services.variables

local portal_dependent = services.types.id("mutation", "PORTAL_DEPENDENT")

local function has_scheduled_hook(character, hook_id)
    local page = ccb.tasks.list("__ccb_hook_task", "character", 1024)
    local items = type(page) == "table" and page.items or nil
    if type(items) ~= "table" then
        return false
    end
    local loc = character and character.locator
    if type(loc) == "function" then
        loc = character:locator()
    end
    local want_id = type(loc) == "table" and loc.stable_id or nil
    for i = 1, #items do
        local entry = items[i]
        local payload = entry and entry.payload
        if type(payload) == "table" and payload.hook_id == hook_id
            and (want_id == nil or entry.actor_character_id == want_id) then
            return true
        end
    end
    return false
end

local function checked(result)
    if not result.ok then error(result.error.message) end
    return result.value
end

local function number(key, fallback)
    return checked(variables.get_global_number(key)).value or fallback or 0
end

local function set(key, value)
    checked(variables.set_global(key, value, { include_before = false }))
end

hooks.define {
    id = "innawood:portal_storm.worsen",
    kind = "action",
    params = { actor = "character?" },
    run = function()
        local choice = services.random.weighted_index({ 3, 3, 3, 3 })
        if choice == 1 then
            set("ps_base_str", math.min(number("ps_base_str") + 1, 8))
        elseif choice == 2 then
            set("ps_min_length", math.min(4 * 3600, number("ps_min_length", 2 * 3600) + 900))
            set("ps_max_length", math.min(6 * 3600, number("ps_max_length", 4 * 3600) + 900))
        elseif choice == 3 then
            if number("ps_base_str") >= 1 then set("ps_base_str", math.min(number("ps_base_str") - 1, 8)) end
        elseif number("ps_min_length") >= 900 then
            set("ps_min_length", number("ps_min_length") - 900)
            set("ps_max_length", number("ps_max_length") - 900)
        end
        return true
    end,
}

hooks.wrap("dda:portal_storm.worsen", function(_, p)
    return hooks.call("innawood:portal_storm.worsen", { actor = p and p.actor or nil })
end)

local function should_set_milder_storms(character)
    return character and character:is_valid()
        and not checked(services.mutations.has(character, portal_dependent))
        and number("ps_min_woc") < 45 * 86400
end

hooks.define {
    id = "innawood:portal_storm.milder_storms_due",
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        local character = p.actor
        if not should_set_milder_storms(character) then return false end
        set("ps_min_woc", 45 * 86400)
        set("ps_max_woc", 90 * 86400)
        set("ps_min_length", 15 * 60)
        set("ps_max_length", 75 * 60)
        return true
    end,
}

ccb.runtime.handler("innawood_milder_portal_storms_due", function(payload)
    return hooks.call("innawood:portal_storm.milder_storms_due", { actor = payload.character })
end)

hooks.define {
    id = "innawood:portal_storm.milder_storms_ready",
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        local character = p.actor
        if should_set_milder_storms(character)
            and not has_scheduled_hook(character, "innawood:portal_storm.milder_storms_due")
            and not ccb.tasks.has_character_turn(character, "innawood_milder_portal_storms_due") then
            hooks.schedule(1, "innawood:portal_storm.milder_storms_due", { actor = character })
            return true
        end
        return false
    end,
}

ccb.runtime.handler("innawood_milder_portal_storms_ready", function(event)
    return hooks.call("innawood:portal_storm.milder_storms_ready", { actor = event.actors.character })
end)
ccb.runtime.on("character_ready", "innawood_milder_portal_storms_ready")
