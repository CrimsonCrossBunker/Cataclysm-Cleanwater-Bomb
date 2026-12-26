local ccb = require("ccb")
local hooks = require("ccb_hooks")
local services = ccb.services
local id = services.types.id
local effects = services.effects
local mutations = services.mutations
local state = ccb.state.character

local function checked(result)
    if not result.ok then
        error(result.error.message)
    end
    return result.value
end

local function has_trait(character, trait)
    return checked(mutations.has_id_text(character, trait))
end

local function has_effect(character, effect)
    return checked(effects.has(character, id("effect", effect)))
end

local function add_message(character, text, severity)
    if character.subtype == "avatar" then
        services.messages.add(text, severity)
    end
end

local function has_scheduled_hook(hook_id, character)
    local loc = character and character.locator
    if type(loc) == "function" then
        loc = character:locator()
    end
    local want_id = type(loc) == "table" and loc.stable_id or nil
    local page = ccb.tasks.list("__ccb_hook_task", "character", 1024)
    for _, entry in ipairs(page.items or {}) do
        if type(entry.payload) == "table" and entry.payload.hook_id == hook_id
            and (want_id == nil or entry.actor_character_id == want_id) then
            return true
        end
    end
    return false
end

local telelixir_state = "telelixir_cast_state"
local telelixir_tick = "telelixir_cast_tick"
local telelixir_tick_hook = "mom:mutations.telelixir_cast_tick"
local telelixir_spell = id("spell", "telelixir_random")

hooks.define {
    id = "mom:mutations.telelixir_cast",
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        checked(services.characters.cast_spell(p.actor, telelixir_spell, {
            targeted = true,
            message = services.translate("Your crystal-fueled powers activate!"),
        }))
    end,
}

local function queue_telelixir_cast(character)
    hooks.schedule(services.random.native_int(2, 5), telelixir_tick_hook, {}, {
        scope = "character",
        actor = character,
    })
    state.set(telelixir_state, "scheduled")
end

hooks.define {
    id = "mom:mutations.telelixir_cast_once",
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        local character = p.actor
        if not has_trait(character, "TELELIXIRDOWN_active") then
            return
        end
        hooks.call("mom:mutations.telelixir_cast", { actor = character })
        if not has_scheduled_hook(telelixir_tick_hook, character) then
            queue_telelixir_cast(character)
        end
    end,
}
ccb.runtime.handler("telelixir_cast_once", function(context)
    hooks.call("mom:mutations.telelixir_cast_once", { actor = context.character })
end)

hooks.define {
    id = telelixir_tick_hook,
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        local character = p.actor
        if not has_trait(character, "TELELIXIRDOWN_active") then
            state.set(telelixir_state, "dormant")
            return
        end
        hooks.call("mom:mutations.telelixir_cast", { actor = character })
        queue_telelixir_cast(character)
    end,
}
ccb.runtime.handler(telelixir_tick, function(task)
    hooks.call(telelixir_tick_hook, { actor = task.character })
end)

hooks.define {
    id = "mom:mutations.initialize_telelixir_cast_timer",
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        local character = p.actor
        if not has_trait(character, "TELELIXIRDOWN_active") then
            state.set(telelixir_state, "dormant")
            return
        end
        if state.get(telelixir_state) ~= "dormant" and not has_scheduled_hook(telelixir_tick_hook, character) then
            queue_telelixir_cast(character)
        end
    end,
}
ccb.runtime.handler("initialize_telelixir_cast_timer", function(event)
    hooks.call("mom:mutations.initialize_telelixir_cast_timer", { actor = event.actors.character })
end)
ccb.runtime.on("character_ready", "initialize_telelixir_cast_timer")

hooks.define {
    id = "mom:mutations.resume_telelixir_cast_timer",
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        local character = p.actor
        if state.get(telelixir_state) == "dormant" and has_trait(character, "TELELIXIRDOWN_active") then
            queue_telelixir_cast(character)
        end
    end,
}
ccb.runtime.handler("resume_telelixir_cast_timer", function(event)
    hooks.call("mom:mutations.resume_telelixir_cast_timer", { actor = event.actors.character })
end)
ccb.runtime.on("character_conditions_changed", "resume_telelixir_cast_timer")

hooks.define {
    id = "mom:mutations.toggle_psi_extended_channeling",
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        local character = p.actor
        if not has_trait(character, "PSI_EXTENDED_CHANNELING_active") then
            if has_trait(character, "PSI_TORRENTIAL_CHANNELING_active") then
                checked(mutations.invoke_activation(character, id("mutation", "PSI_TORRENTIAL_CHANNELING"), false))
            end
            checked(mutations.replace(character, id("mutation", "PSI_EXTENDED_CHANNELING_active")))
            add_message(character, services.translate("You begin to take more care in channeling your powers."), "good")
        else
            checked(mutations.erase(character, id("mutation", "PSI_EXTENDED_CHANNELING_active")))
            add_message(character, services.translate("You return to your previous speed in channeling your powers."), "neutral")
        end
    end,
}
ccb.runtime.handler("toggle_psi_extended_channeling", function(context)
    hooks.call("mom:mutations.toggle_psi_extended_channeling", { actor = context.character })
end)

hooks.define {
    id = "mom:mutations.activate_psi_torrential_channeling",
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        local character = p.actor
        if not has_effect(character, "effect_mom_cascade_stone") then
            if has_trait(character, "PSI_EXTENDED_CHANNELING_active") then
                checked(mutations.invoke_activation(character, id("mutation", "PSI_EXTENDED_CHANNELING"), false))
            end
            checked(mutations.replace(character, id("mutation", "PSI_TORRENTIAL_CHANNELING_active")))
            add_message(character, services.translate("You begin drawing deeply on the Nether."), "good")
        else
            add_message(character,
                services.translate("No matter how you try, you cannot draw more deeply on the Nether than you already are."), "mixed")
        end
    end,
}
ccb.runtime.handler("activate_psi_torrential_channeling", function(context)
    hooks.call("mom:mutations.activate_psi_torrential_channeling", { actor = context.character })
end)

hooks.define {
    id = "mom:mutations.deactivate_psi_torrential_channeling",
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        local character = p.actor
        if not has_effect(character, "effect_mom_cascade_stone") then
            checked(mutations.erase(character, id("mutation", "PSI_TORRENTIAL_CHANNELING_active")))
            add_message(character, services.translate("You cut off the overflow of Nether power."), "neutral")
        else
            add_message(character, services.translate("You attempt to cut off the flow of Nether power but it's locked open!"), "bad")
        end
    end,
}
ccb.runtime.handler("deactivate_psi_torrential_channeling", function(context)
    hooks.call("mom:mutations.deactivate_psi_torrential_channeling", { actor = context.character })
end)
