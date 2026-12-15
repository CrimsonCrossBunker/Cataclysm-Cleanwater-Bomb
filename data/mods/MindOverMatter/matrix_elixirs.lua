local ccb = require("ccb")
local hooks = require("ccb_hooks")
local services = ccb.services
local id = services.types.id
local effects = services.effects
local mutations = services.mutations
local variables = services.variables
local state = ccb.state.character

local boost = "effect_matrix_potion_nether_boost"
local electro_comedown = "effect_electrokin_potion_comedown"
local teleport_comedown = "effect_teleport_potion_comedown"
local jitter_key = "preexisting_jittery_trait"
local blink_state = "teleport_elixir_blink_state"
local blink_handler = "blink_during_teleport_elixir_comedown"
local blink_hook = "mom:matrix_elixirs.blink_during_teleport_elixir_comedown"

local function checked(result)
    if not result.ok then error(result.error.message) end
    return result.value
end

local function has_effect(character, effect)
    return checked(effects.has(character, id("effect", effect)))
end

local function add_effect(character, effect, turns)
    local result = effects.add(character, id("effect", effect), services.time.duration_from_turns(turns))
    if not result.ok and result.error.code ~= "rejected" then checked(result) end
end

local function remove_effect(character, effect)
    checked(effects.remove(character, id("effect", effect)))
end

local function has_trait(character, trait)
    return checked(mutations.has_id_text(character, trait))
end

local function set_trait(character, trait)
    checked(mutations.replace(character, id("mutation", trait)))
end

local function remove_temporary_form(character, trait)
    checked(mutations.erase(character, id("mutation", trait)))
    checked(mutations.erase(character, id("mutation", trait .. "_active")))
end

local function had_jittery(character)
    return checked(variables.get_number(character, jitter_key)).value == 1
end

local function random_hours(lo, hi)
    return services.random.native_int(lo * 3600, hi * 3600)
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

local function queue_blink(character)
    hooks.schedule(services.random.native_int(30 * 60, 90 * 60), blink_hook, {}, {
        scope = "character",
        actor = character,
    })
    state.set(blink_state, "scheduled")
end

local disciplines = {
    "biokin", "clair", "electrokin", "photokin", "pyrokin", "telekin", "telepath", "teleport", "vitakin",
}

for _, discipline in ipairs(disciplines) do
    local power = "effect_" .. discipline .. "_potion"
    local comedown = power .. "_comedown"
    local drink_handler = "drink_" .. discipline .. "_elixir"
    local drink_hook = "mom:matrix_elixirs." .. drink_handler
    local due = "come_down_from_" .. discipline .. "_elixir"
    local due_hook = "mom:matrix_elixirs." .. due

    hooks.define {
        id = drink_hook,
        kind = "action",
        params = { actor = "character" },
        run = function(p)
            local character = p.actor
            local cannot_gain_powers = has_trait(character, "CANNOT_GAIN_PSIONICS")
            if character.subtype == "avatar" then
                services.messages.add(ccb.services.translate("You drink the concoction."))
            end
            if cannot_gain_powers then
                add_effect(character, "effect_matrix_potion_headblind", random_hours(6, 15))
                return
            end

            remove_effect(character, comedown)
            add_effect(character, power, 30 * 3600)
            add_effect(character, boost, 30 * 3600)
            if discipline == "electrokin" then
                if has_trait(character, "JITTERY") and not has_effect(character, electro_comedown) then
                    checked(variables.set(character, jitter_key, 1, { include_before = false }))
                end
            elseif discipline == "photokin" then
                set_trait(character, "PHOTOLIXIR_LIGHT")
            elseif discipline == "telekin" then
                set_trait(character, "TELELIXIRDOWN")
            end
            hooks.schedule(random_hours(12, 30), due_hook, {}, {
                scope = "character",
                actor = character,
            })
        end,
    }
    ccb.runtime.handler(drink_handler, function(context)
        hooks.call(drink_hook, { actor = context.character })
    end)

    hooks.define {
        id = due_hook,
        kind = "action",
        params = { actor = "character" },
        run = function(p)
            local character = p.actor
            remove_effect(character, power)
            remove_effect(character, boost)
            if discipline == "electrokin" and not had_jittery(character) then
                set_trait(character, "JITTERY")
            elseif discipline == "photokin" then
                remove_temporary_form(character, "PHOTOLIXIR_LIGHT")
            end
            add_effect(character, comedown, random_hours(24, 55))
            if discipline == "telekin" then
                remove_temporary_form(character, "TELELIXIRDOWN")
            elseif discipline == "teleport" and not has_scheduled_hook(blink_hook, character) then
                queue_blink(character)
            end
        end,
    }
    ccb.runtime.handler(due, function(task)
        hooks.call(due_hook, { actor = task.character })
    end)
end

hooks.define {
    id = "mom:matrix_elixirs.finish_electrokin_elixir_jitters",
    kind = "action",
    params = { actor = "character?", effect = "string?" },
    run = function(p)
        if p.effect == electro_comedown then
            local character = p.actor or services.creatures.avatar()
            if not had_jittery(character) then
                checked(mutations.erase(character, id("mutation", "JITTERY")))
            end
        end
    end,
}
ccb.runtime.handler("finish_electrokin_elixir_jitters", function(event)
    hooks.call("mom:matrix_elixirs.finish_electrokin_elixir_jitters", {
        actor = event.actors.character,
        effect = event.data.effect,
    })
end)
ccb.runtime.on("game:character_loses_effect", "finish_electrokin_elixir_jitters")

hooks.define {
    id = blink_hook,
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        local character = p.actor
        if not has_effect(character, teleport_comedown) then
            state.set(blink_state, "dormant")
            return
        end
        checked(services.characters.cast_spell(character, id("spell", "teleport_blink_monster"), {
            message = ccb.services.translate("Reality suddenly warps around you and you are somewhere else!"),
        }))
        queue_blink(character)
    end,
}
ccb.runtime.handler(blink_handler, function(task)
    hooks.call(blink_hook, { actor = task.character })
end)

hooks.define {
    id = "mom:matrix_elixirs.initialize_teleport_elixir_blink_timer",
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        local character = p.actor
        if not has_effect(character, teleport_comedown) then
            state.set(blink_state, "dormant")
            return
        end
        if state.get(blink_state) ~= "dormant" and not has_scheduled_hook(blink_hook, character) then
            queue_blink(character)
        end
    end,
}
ccb.runtime.handler("initialize_teleport_elixir_blink_timer", function(event)
    hooks.call("mom:matrix_elixirs.initialize_teleport_elixir_blink_timer", { actor = event.actors.character })
end)
ccb.runtime.on("character_ready", "initialize_teleport_elixir_blink_timer")

hooks.define {
    id = "mom:matrix_elixirs.resume_teleport_elixir_blink_timer",
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        local character = p.actor
        if state.get(blink_state) == "dormant" and has_effect(character, teleport_comedown)
            and not has_scheduled_hook(blink_hook, character) then
            queue_blink(character)
        end
    end,
}
ccb.runtime.handler("resume_teleport_elixir_blink_timer", function(event)
    hooks.call("mom:matrix_elixirs.resume_teleport_elixir_blink_timer", { actor = event.actors.character })
end)
ccb.runtime.on("character_conditions_changed", "resume_teleport_elixir_blink_timer")

local noetic_resilience_due_hook = "mom:matrix_elixirs.come_down_from_noetic_resilience"

hooks.define {
    id = "mom:matrix_elixirs.start_noetic_resilience",
    kind = "action",
    params = { actor = "character?", effect = "string?" },
    run = function(p)
        if p.effect == "effect_noetic_resilience_trigger" then
            local character = p.actor or services.creatures.avatar()
            remove_effect(character, "effect_noetic_resilience_comedown")
            add_effect(character, "effect_noetic_resilience", 30 * 3600)
            hooks.schedule(random_hours(18, 30), noetic_resilience_due_hook, {}, {
                scope = "character",
                actor = character,
            })
        elseif p.effect == teleport_comedown then
            local character = p.actor or services.creatures.avatar()
            if state.get(blink_state) == "dormant" and not has_scheduled_hook(blink_hook, character) then
                queue_blink(character)
            end
        end
    end,
}
ccb.runtime.handler("start_noetic_resilience", function(event)
    hooks.call("mom:matrix_elixirs.start_noetic_resilience", {
        actor = event.actors.character,
        effect = event.data.effect,
    })
end)
ccb.runtime.on("game:character_gains_effect", "start_noetic_resilience")

hooks.define {
    id = noetic_resilience_due_hook,
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        remove_effect(p.actor, "effect_noetic_resilience")
        add_effect(p.actor, "effect_noetic_resilience_comedown", random_hours(24, 55))
    end,
}
ccb.runtime.handler("come_down_from_noetic_resilience", function(task)
    hooks.call(noetic_resilience_due_hook, { actor = task.character })
end)

local psionic_schools = {
    "BIOKINETIC", "CLAIRSENTIENT", "ELECTROKINETIC", "PHOTOKINETIC", "PYROKINETIC",
    "TELEKINETIC", "TELEPATH", "TELEPORTER", "VITAKINETIC",
}

hooks.define {
    id = "mom:matrix_elixirs.apply_noetic_resilience_comedown_penalty",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        local character = p.actor or services.creatures.avatar()
        if not has_effect(character, "effect_noetic_resilience_comedown") then return end
        for _, school in ipairs(psionic_schools) do
            local adjustment = school == "TELEPATH" and -3 or -4
            checked(services.spells.adjust_casting(character, "caster_level", adjustment,
                { school = id("mutation", school) }))
        end
    end,
}
ccb.runtime.handler("apply_noetic_resilience_comedown_penalty", function(event)
    hooks.call("mom:matrix_elixirs.apply_noetic_resilience_comedown_penalty", { actor = event.actors.character })
end)
ccb.runtime.on("game:opens_spellbook", "apply_noetic_resilience_comedown_penalty")
