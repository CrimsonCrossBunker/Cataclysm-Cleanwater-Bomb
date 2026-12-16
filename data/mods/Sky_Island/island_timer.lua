local ccb = require("ccb")
local hooks = require("ccb_hooks")
local saved = ccb.state.character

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

return function(name, enabled, interval, tick)
    local timer = name .. "_timer"
    local due = name .. "_due"
    local due_hook = "skyisland:island_timer." .. name .. "_due"
    local ready_hook = "skyisland:island_timer." .. name .. "_ready"
    local wake_hook = "skyisland:island_timer." .. name .. "_wake"

    local function schedule(character)
        hooks.schedule(interval(), due_hook, { actor = character })
        saved.set(timer, "scheduled")
    end

    local function wake(character)
        if saved.get(timer) == "dormant" and enabled(character) then
            schedule(character)
        end
    end

    hooks.define {
        id = due_hook,
        kind = "action",
        params = { actor = "character" },
        run = function(p)
            local character = p.actor
            if not enabled(character) then
                saved.set(timer, "dormant")
                return false
            end
            tick(character)
            schedule(character)
            return true
        end,
    }

    ccb.runtime.handler(due, function(payload)
        return hooks.call(due_hook, { actor = payload.character })
    end)

    hooks.define {
        id = ready_hook,
        kind = "action",
        params = { actor = "character" },
        run = function(p)
            local character = p.actor
            if has_scheduled_hook(character, due_hook) or ccb.tasks.has_character_turn(character, due) then
                saved.set(timer, "scheduled")
            elseif saved.get(timer) == "dormant" then
                wake(character)
            else
                schedule(character)
            end
            return true
        end,
    }

    local ready = name .. "_ready"
    ccb.runtime.handler(ready, function(event)
        return hooks.call(ready_hook, { actor = event.actors.character })
    end)
    ccb.runtime.on("character_ready", ready)

    hooks.define {
        id = wake_hook,
        kind = "action",
        params = { actor = "character" },
        run = function(p)
            wake(p.actor)
            return true
        end,
    }

    local conditions = name .. "_conditions"
    ccb.runtime.handler(conditions, function(event)
        return hooks.call(wake_hook, { actor = event.actors.character })
    end)
    ccb.runtime.on("character_conditions_changed", conditions)
end
