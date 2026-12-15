local ccb = require("ccb")
local hooks = require("ccb_hooks")
local content = ccb.content
local services = ccb.services
local id = services.types.id
local state = ccb.state.character
local sky_island = content.is_mod_active("skyisland")
local mind_over_matter = content.is_mod_active("mindovermatter")
local xedra = content.is_mod_active("xedra_evolved")

local builds = {
    "ELVEN_BUILD",
    "DWARVEN_BUILD",
    "GOBLIN_BUILD",
    "RAVENFOLK_BUILD",
    "LIZARDFOLK_BUILD",
}
local xedra_heritages = {
    "NATIVE_SHAPESHIFTER",
    "DHAMPIR_TRAIT",
    "CHANGELING_MAGIC",
    "FAIR_FOLK_COMMONER_SELECTOR",
    "UNKNOWING_CHANGELING_NOBLE",
    "UNKNOWING_CHANGELING_COMMONER_BROWNIE",
    "UNKNOWING_CHANGELING_COMMONER_POOKA",
    "UNKNOWING_CHANGELING_COMMONER_SELKIE",
    "UNKNOWING_CHANGELING_COMMONER_TROW",
    "LILIN_TRAITS",
    "GRACKEN",
    "XEDRA_CHRONOMANCER",
}

local function value(result)
    if not result.ok then error(result.error.message) end
    return result.value
end

local function has(character, name)
    return value(services.mutations.has_id_text(character, name))
end

local function has_any(character, traits)
    for _, trait in ipairs(traits) do
        if has(character, trait) then return true end
    end
    return false
end

local function has_scheduled_hook_task(character, hook_id)
    local loc = character and character.locator or nil
    if type(loc) == "function" then
        loc = character:locator()
    end
    local want_id = type(loc) == "table" and loc.stable_id or nil
    local page = ccb.tasks.list("__ccb_hook_task", "character", 1024)
    local items = type(page) == "table" and page.items or nil
    if type(items) ~= "table" then
        return false
    end
    for _, entry in ipairs(items) do
        local payload = entry.payload
        if type(payload) == "table" and payload.hook_id == hook_id
            and (want_id == nil or entry.actor_character_id == want_id) then
            return true
        end
    end
    return false
end

hooks.define {
    id = "magiclysm:heritage.has_other_heritage",
    kind = "query",
    params = { actor = "character" },
    run = function(p)
        local character = p.actor
        return has_any(character, builds)
            or (mind_over_matter and has(character, "FIFTH_SUN_PEOPLE"))
            or (xedra and has_any(character, xedra_heritages))
    end,
}

local function other_heritage(character)
    return hooks.query("magiclysm:heritage.has_other_heritage", { actor = character })
end

local function install(name, apply, eligible, inactive, hook_domain)
    local domain = hook_domain or "heritage"
    local base_name = string.gsub(name, "^magiclysm_", "")
    local key = name .. "_timer"
    local due = name .. "_due"
    local due_hook = "magiclysm:" .. domain .. "." .. base_name .. "_due"
    local ready_hook = "magiclysm:" .. domain .. "." .. base_name .. "_ready"
    local wake_hook = "magiclysm:" .. domain .. "." .. base_name .. "_wake"

    local function schedule(character)
        hooks.schedule(1, due_hook, {}, {
            scope = "character",
            actor = character,
        })
        state.set(key, "scheduled")
    end

    local function wake(character)
        if state.get(key) == "dormant" and not inactive(character) then
            schedule(character)
        end
    end

    hooks.define {
        id = due_hook,
        kind = "action",
        params = { actor = "character" },
        run = function(p)
            local character = p.actor
            if eligible(character) then
                apply(character)
            elseif inactive(character) then
                state.set(key, "dormant")
                return
            end
            schedule(character)
        end,
    }

    ccb.runtime.handler(due, function(event)
        hooks.call(due_hook, { actor = event.character })
    end)

    hooks.define {
        id = ready_hook,
        kind = "action",
        params = { actor = "character" },
        run = function(p)
            local character = p.actor
            if has_scheduled_hook_task(character, due_hook) then
                state.set(key, "scheduled")
            elseif state.get(key) == "dormant" then
                wake(character)
            else
                schedule(character)
            end
        end,
    }

    local ready = name .. "_ready"
    ccb.runtime.handler(ready, function(event)
        hooks.call(ready_hook, { actor = event.actors.character })
    end)
    ccb.runtime.on("character_ready", ready)

    hooks.define {
        id = wake_hook,
        kind = "action",
        params = { actor = "character" },
        run = function(p)
            wake(p.actor)
        end,
    }

    local changed = name .. "_conditions"
    ccb.runtime.handler(changed, function(event)
        hooks.call(wake_hook, { actor = event.actors.character })
    end)
    ccb.runtime.on("character_conditions_changed", changed)
end

install("magiclysm_human_build", function(character)
    value(services.mutations.replace(character, id("mutation", "HUMAN_BUILD")))
end, function(character)
    return not other_heritage(character)
        and not (sky_island and has(character, "SI_TRIFFID_DECOR_MUTATION"))
end, function(character)
    return has(character, "HUMAN_BUILD") or other_heritage(character)
end)

if xedra then
    install("magiclysm_chronomancer_build", function(character)
        value(services.mutations.replace(character, id("mutation", "HUMAN_CHRONOMANCER_BUILD")))
    end, function(character)
        return has(character, "XEDRA_CHRONOMANCER")
    end, function(character)
        return not has(character, "XEDRA_CHRONOMANCER") or has(character, "HUMAN_CHRONOMANCER_BUILD")
    end)
end

return install
