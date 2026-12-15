local ccb = require("ccb")
local hooks = require("ccb_hooks")
local services = ccb.services
local variables = services.variables

local function checked(result)
    if not result.ok then error(result.error.message) end
    return result.value
end

local function actor_variables(character)
    local function number(key)
        return checked(variables.get_number(character, key)).value or 0
    end
    local function set(key, value)
        checked(variables.set(character, key, value, { include_before = false }))
    end
    return number, set
end

local function award(character, amount)
    local number, set = actor_variables(character)
    set("bonus_exp", number("bonus_exp") + amount)
    for _, integration in ipairs {
        { "bombastic_perks", "bombastic_perks:xp_progression.check_experience" },
        { "perk_melee_system", "perk_melee:xp_progression.check_experience" },
        { "sorcerer", "sorcerer:xp_progression.check_experience" },
    } do
        if services.gameplay.mods.is_loaded(integration[1]) then
            hooks.call(integration[2], { actor = character }, { optional = true })
        end
    end
end

hooks.define {
    id = "innawood:xp_progression.shard_reward",
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        award(p.actor, 25)
        return true
    end,
}

ccb.runtime.handler("innawood_shard_reward", function(character)
    return hooks.call("innawood:xp_progression.shard_reward", { actor = character })
end)

hooks.define {
    id = "innawood:xp_progression.material_reward",
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        local owed = checked(variables.get_global_number("owed_material_tokens")).value or 0
        award(p.actor, owed * 2 / 5)
        return true
    end,
}

ccb.runtime.handler("innawood_material_reward", function(character)
    return hooks.call("innawood:xp_progression.material_reward", { actor = character })
end)
