local ccb = require("ccb")
local hooks = require("ccb_hooks")
local state = ccb.state.character

local function has_scheduled_hook(character, hook_id)
    local want_id = nil
    if character ~= nil then
        local loc = character.locator
        if type(loc) == "function" then
            loc = character:locator()
        end
        if type(loc) == "table" then
            want_id = loc.stable_id
        end
    end
    local page = ccb.tasks.list("__ccb_hook_task", "character", 1024)
    for _, entry in ipairs(page and page.items or {}) do
        if entry.payload and entry.payload.hook_id == hook_id
            and (want_id == nil or entry.actor_character_id == want_id) then
            return true
        end
    end
    return false
end

local function register(key, handler, interval, eligible, effect, hook_id)
    local target_hook = hook_id or ("xedra:character_timers." .. string.lower(handler))
    local ready_hook = target_hook .. "_ready"
    local wake_hook = target_hook .. "_wake"

    local function schedule(character)
        hooks.schedule(interval(), target_hook, { actor = character })
        if state.get(key) ~= "scheduled" then
            state.set(key, "scheduled")
        end
    end

    hooks.define {
        id = target_hook,
        kind = "action",
        params = { actor = "character" },
        when = function(p)
            return eligible(p.actor)
        end,
        run = function(p)
            local character = p.actor
            if hooks.query(target_hook, { actor = character }) then
                effect(character)
                schedule(character)
            else
                state.set(key, "dormant")
            end
        end,
    }

    hooks.define {
        id = ready_hook,
        kind = "action",
        params = { actor = "character" },
        run = function(p)
            if state.get(key) == nil then
                if has_scheduled_hook(p.actor, target_hook) then
                    state.set(key, "scheduled")
                elseif hooks.query(target_hook, { actor = p.actor }) then
                    schedule(p.actor)
                else
                    state.set(key, "dormant")
                end
            end
        end,
    }

    hooks.define {
        id = wake_hook,
        kind = "action",
        params = { actor = "character" },
        run = function(p)
            local character = p.actor
            if state.get(key) == "dormant" and hooks.query(target_hook, { actor = character }) then
                schedule(character)
            end
        end,
    }

    ccb.runtime.handler(handler, function(event)
        hooks.call(target_hook, { actor = event.character })
    end, 1)

    local ready = handler .. "_ready"
    ccb.runtime.handler(ready, function(event)
        hooks.call(ready_hook, { actor = event.actors.character })
    end, 1)
    ccb.runtime.on("character_ready", ready)

    local wake = handler .. "_wake"
    ccb.runtime.handler(wake, function(event)
        hooks.call(wake_hook, { actor = event.actors.character })
    end, 1)
    ccb.runtime.on("character_conditions_changed", wake)
end

return { register = register }
