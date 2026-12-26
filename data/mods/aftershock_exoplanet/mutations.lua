local ccb = require("ccb")
local hooks = require("ccb_hooks")
local services = ccb.services
local id = services.types.id
local state = ccb.state.character

local function checked(result)
    if not result.ok then
        error(result.error.message)
    end
    return result.value
end

local function character_stable_id(character)
    if not character then
        return nil
    end
    local loc = character.locator
    if type(loc) == "function" then
        loc = character:locator()
    end
    return type(loc) == "table" and loc.stable_id or nil
end

local function has_scheduled_character_hook(character, hook_id)
    local want_id = character_stable_id(character)
    local page = ccb.tasks.list("__ccb_hook_task", "character", 1024)
    for _, entry in ipairs(page and page.items or {}) do
        if type(entry.payload) == "table" and entry.payload.hook_id == hook_id
            and (want_id == nil or entry.actor_character_id == want_id) then
            return true
        end
    end
    return false
end

local function add_effect(character, effect_id, turns)
    local result = services.effects.add(character, id("effect", effect_id), services.time.duration_from_turns(turns))
    if not result.ok and result.error.code ~= "rejected" then
        checked(result)
    end
end

hooks.define {
    id = "aftershock_exoplanet:mutations.activate_afs_combat_drug_production",
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        add_effect(p.actor, "afs_combat_stims", 10 * 60)
    end,
}

ccb.runtime.handler("activate_afs_combat_drug_production", function(context)
    hooks.call("aftershock_exoplanet:mutations.activate_afs_combat_drug_production", { actor = context.character })
end)

local function activate_rad_response(character, deprivation_cost, message_text, effect_id, duration_turns)
    local sleep_deprivation = checked(services.needs.get(character)).sleep_deprivation
    if sleep_deprivation <= 14400 then
        checked(services.needs.set(character, { sleep_deprivation = sleep_deprivation + deprivation_cost }))
        if character.subtype == "avatar" then
            services.messages.add(message_text, "good")
        end
        add_effect(character, effect_id, duration_turns)
    elseif character.subtype == "avatar" then
        services.messages.add(services.translate("You are too exhausted to focus your immune system."), "bad")
    end
end

hooks.define {
    id = "aftershock_exoplanet:mutations.activate_migo_rad_adaption",
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        activate_rad_response(p.actor, 15 * 60,
            services.translate("You think about activating your immune system and your body warms with exertion."),
            "migo_rad_away", 5 * 60)
    end,
}

ccb.runtime.handler("activate_migo_rad_adaption", function(context)
    hooks.call("aftershock_exoplanet:mutations.activate_migo_rad_adaption", { actor = context.character })
end)

hooks.define {
    id = "aftershock_exoplanet:mutations.activate_migo_thresh_rad_flush",
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        activate_rad_response(p.actor, 35 * 60,
            services.translate("You think quite pointedly about activating your immune system and your body hums with exertion."),
            "migo_rad_flush", 15 * 60)
    end,
}

ccb.runtime.handler("activate_migo_thresh_rad_flush", function(context)
    hooks.call("aftershock_exoplanet:mutations.activate_migo_thresh_rad_flush", { actor = context.character })
end)

local fast_blood_trait = id("mutation", "AFS_FAST_BLOOD_PRODUCTION")
local fast_blood_vitamins = { id("vitamin", "blood"), id("vitamin", "redcells") }
local fast_blood_state = "afs_fast_blood_production_state"
local fast_blood_handler = "process_afs_fast_blood_production"
local fast_blood_hook = "aftershock_exoplanet:mutations.fast_blood_production_due"
local fast_blood_interval = 5 * 60

local function queue_fast_blood(character)
    hooks.schedule(fast_blood_interval, fast_blood_hook, { actor = character })
    state.set(fast_blood_state, "scheduled")
end

hooks.define {
    id = fast_blood_hook,
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        local character = p.actor
        if not checked(services.mutations.has(character, fast_blood_trait)) then
            state.set(fast_blood_state, "dormant")
            return
        end
        for _, vit in ipairs(fast_blood_vitamins) do
            local current = checked(services.needs.get_vitamin(character, vit))
            checked(services.needs.set_vitamin(character, vit, math.min(0, current + 50)))
        end
        queue_fast_blood(character)
    end,
}

ccb.runtime.handler(fast_blood_handler, function(task)
    hooks.call(fast_blood_hook, { actor = task.character })
end)

hooks.define {
    id = "aftershock_exoplanet:mutations.fast_blood_production_ready",
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        local character = p.actor
        if state.get(fast_blood_state) ~= "dormant" and not has_scheduled_character_hook(character, fast_blood_hook) then
            queue_fast_blood(character)
        end
    end,
}

ccb.runtime.handler("initialize_afs_fast_blood_production", function(event)
    hooks.call("aftershock_exoplanet:mutations.fast_blood_production_ready", { actor = event.actors.character })
end)
ccb.runtime.on("character_ready", "initialize_afs_fast_blood_production")

hooks.define {
    id = "aftershock_exoplanet:mutations.fast_blood_production_resume",
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        local character = p.actor
        if state.get(fast_blood_state) == "dormant" and checked(services.mutations.has(character, fast_blood_trait)) then
            queue_fast_blood(character)
        end
    end,
}

ccb.runtime.handler("resume_afs_fast_blood_production", function(event)
    hooks.call("aftershock_exoplanet:mutations.fast_blood_production_resume", { actor = event.actors.character })
end)
ccb.runtime.on("character_conditions_changed", "resume_afs_fast_blood_production")
