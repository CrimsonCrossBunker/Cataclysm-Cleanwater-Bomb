local ccb = require("ccb")
local hooks = require("ccb_hooks")
local services = ccb.services
local mutations = services.mutations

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

local function trait(name)
    return services.types.id("mutation", name)
end

local function limb(side, part, replacements, targets)
    local prosthetics = {}
    for _, replacement in ipairs(replacements) do
        prosthetics[#prosthetics + 1] = trait(side .. "_" .. replacement)
    end
    local name = side .. "_" .. part
    local suffix = side == "LEFT" and "l" or "r"
    local parts = {}
    for index, target in ipairs(targets) do
        parts[index] = services.types.id("body_part", target .. "_" .. suffix)
    end
    return {
        name = name:lower(),
        blocker = services.types.id("effect", "prosthetic_" .. part:lower() .. "_" .. suffix .. "_fake_blocker"),
        targets = parts,
        missing = trait("NO_" .. name),
        present = trait("HAS_" .. name),
        marker = "traits_limbs_missing_" .. name:lower(),
        prosthetics = prosthetics,
    }
end

local arm_prosthetics = { "PROSTHETIC_ARM", "NEUROPROSTHETIC_ARM", "COSMETIC_PROSTHETIC_ARM" }
local leg_prosthetics = { "PROSTHETIC_LEG", "PEG_LEG" }
local arm_targets = { "arm_prosthetic", "arm_neuroprosthetic", "arm_prosthetic_cosmetic" }
local leg_targets = { "leg_prosthetic", "leg_prosthetic" }
local arms = { limb("LEFT", "ARM", arm_prosthetics, arm_targets), limb("RIGHT", "ARM", arm_prosthetics, arm_targets) }
local legs = { limb("LEFT", "LEG", leg_prosthetics, leg_targets), limb("RIGHT", "LEG", leg_prosthetics, leg_targets) }

local function has_any(character, traits)
    for _, mutation in ipairs(traits) do
        if checked(mutations.has(character, mutation)) then return true end
    end
    return false
end

local function initialize(character, limbs)
    local actor = character or services.characters.avatar()
    for _, part in ipairs(limbs) do
        if not checked(mutations.has(actor, part.missing)) and not has_any(actor, part.prosthetics) then
            checked(mutations.replace(actor, part.present))
        end
    end
end

hooks.define {
    id = "limb_wip:limb_traits.initialize_arms",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        initialize(p and p.actor or nil, arms)
        return true
    end,
}

ccb.runtime.handler("initialize_arm_traits", function(event)
    return hooks.call("limb_wip:limb_traits.initialize_arms", {
        actor = event.actors.speaker or services.characters.avatar(),
    })
end)
ccb.runtime.on("game:game_begin", "initialize_arm_traits")

hooks.define {
    id = "limb_wip:limb_traits.initialize_legs",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        initialize(p and p.actor or nil, legs)
        return true
    end,
}

ccb.runtime.handler("initialize_leg_traits", function(event)
    return hooks.call("limb_wip:limb_traits.initialize_legs", {
        actor = event.actors.speaker or services.characters.avatar(),
    })
end)
ccb.runtime.on("game:game_start", "initialize_leg_traits")

local arm_mutations = {
    trait("INSECT_ARMS"), trait("INSECT_ARMS_OK"), trait("ARACHNID_ARMS"), trait("ARACHNID_ARMS_OK"),
    trait("AMORPHOUS"), trait("ARM_TENTACLES"), trait("ARM_TENTACLES_4"), trait("ARM_TENTACLES_8"),
}
local leg_mutations = {
    trait("CRAB_LEGS"), trait("GASTROPOD_FOOT"), trait("AMORPHOUS"), trait("ROOTS1"), trait("LEG_TENTACLES"),
}

local function restore(character, limbs, triggers)
    if not has_any(character, triggers) then return end
    for _, part in ipairs(limbs) do checked(mutations.erase(character, part.missing)) end
    for _, part in ipairs(limbs) do checked(mutations.replace(character, part.present)) end
    for _, part in ipairs(limbs) do
        checked(services.variables.remove(character, part.marker, { include_before = false }))
    end
end

hooks.define {
    id = "limb_wip:limb_traits.restore_mutated_limbs",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        local character = (p and p.actor) or services.characters.avatar()
        restore(character, arms, arm_mutations)
        restore(character, legs, leg_mutations)
        return true
    end,
}

ccb.runtime.handler("restore_mutated_limbs", function(event)
    return hooks.call("limb_wip:limb_traits.restore_mutated_limbs", {
        actor = event.actors.speaker or event.actors.character or services.characters.avatar(),
    })
end)
ccb.runtime.on("game:gains_mutation", "restore_mutated_limbs")
ccb.runtime.on("game:evolves_mutation", "restore_mutated_limbs")

local blocker_order = { legs[2], legs[1], arms[2], arms[1] }
local one_turn = services.time.duration(1, "turn")

local function update_blocker(character, part)
    for index, prosthetic in ipairs(part.prosthetics) do
        if checked(mutations.has(character, prosthetic)) then
            checked(services.effects.add(character, part.blocker, one_turn, {
                permanent = true, body_part = part.targets[index],
            }))
            return
        end
    end
    checked(services.effects.remove(character, part.blocker))
end

for _, part in ipairs(blocker_order) do
    ccb.runtime.handler("wear_" .. part.name .. "_prosthetic", function(context)
        local character = context.character
        if checked(mutations.has(character, part.missing)) and has_any(character, part.prosthetics) then
            checked(mutations.erase(character, part.missing))
            checked(services.variables.set(character, part.marker, "yes", { include_before = false }))
        end
        for _, limb_part in ipairs(blocker_order) do update_blocker(character, limb_part) end
    end)

    local due = "check_missing_" .. part.name
    local due_hook = "limb_wip:limb_traits.check_missing_" .. part.name
    hooks.define {
        id = due_hook,
        kind = "action",
        params = { actor = "character" },
        run = function(p)
            local character = p.actor
            if not has_any(character, part.prosthetics)
                and checked(services.variables.get_string(character, part.marker)).value == "yes" then
                checked(mutations.replace(character, part.missing))
            end
            hooks.schedule(5, due_hook, { actor = character })
            return true
        end,
    }
    ccb.runtime.handler(due, function(context)
        return hooks.call(due_hook, { actor = context.character })
    end)
end

hooks.define {
    id = "limb_wip:limb_traits.schedule_missing_limbs",
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        local character = p.actor
        for _, part in ipairs(blocker_order) do
            local due = "check_missing_" .. part.name
            local due_hook = "limb_wip:limb_traits.check_missing_" .. part.name
            if not has_scheduled_hook(character, due_hook) and not ccb.tasks.has_character_turn(character, due) then
                hooks.schedule(5, due_hook, { actor = character })
            end
        end
        return true
    end,
}

ccb.runtime.handler("schedule_missing_limbs", function(event)
    return hooks.call("limb_wip:limb_traits.schedule_missing_limbs", { actor = event.actors.character })
end)
ccb.runtime.on("character_ready", "schedule_missing_limbs")
