local ccb = require("ccb")
local hooks = require("ccb_hooks")
local services = ccb.services
local id = services.types.id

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

local realm_spell_id = "realm_qi_refining"
local realm_trait = id("mutation", "immortal_path_qi_cultivator")
local basic_pill_recipe = id("recipe", "immortal_path_qi_gathering_pill")
local qi_vit = id("vitamin", "qi")

local art_bindings = {
    {
        spell = "immortal_path_meditate_evergreen",
        trait = id("mutation", "immortal_path_body_evergreen"),
        recipe = id("recipe", "immortal_path_evergreen_pill"),
    },
    {
        spell = "immortal_path_meditate_blazing_sun",
        trait = id("mutation", "immortal_path_body_blazing_sun"),
    },
    {
        spell = "immortal_path_meditate_deep_earth",
        trait = id("mutation", "immortal_path_body_deep_earth"),
    },
    {
        spell = "immortal_path_meditate_true_metal",
        trait = id("mutation", "immortal_path_body_true_metal"),
    },
    {
        spell = "immortal_path_meditate_cold_pool",
        trait = id("mutation", "immortal_path_body_cold_pool"),
    },
    {
        spell = "immortal_path_meditate_blood_fiend",
        trait = id("mutation", "immortal_path_body_blood_fiend"),
    },
}

local function checked(result)
    if not result.ok then error(result.error.message) end
    return result.value
end

local function knows_spell(character, raw_id)
    return checked(services.spells.effective_level(character, raw_id)) > -1
end

local function has_trait(character, mut_id)
    return checked(services.mutations.has(character, mut_id))
end

local function ensure_realm_trait(character)
    if knows_spell(character, realm_spell_id) and not has_trait(character, realm_trait) then
        checked(services.mutations.replace(character, realm_trait))
    end
end

local function schedule_recurring(hook_id, actor)
    hooks.schedule(services.random.native_int(30, 90), hook_id, { actor = actor or services.characters.avatar() })
end

hooks.define {
    id = "immortal_path:cultivation.on_learn_spell",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        local actor = p and p.actor or nil
        if not actor or not actor:is_valid() then return false end

        ensure_realm_trait(actor)

        for _, art in ipairs(art_bindings) do
            if knows_spell(actor, art.spell) and not has_trait(actor, art.trait) then
                checked(services.mutations.replace(actor, art.trait))
                if art.recipe then
                    checked(services.recipes.learn(actor, art.recipe))
                end
            end
        end
        return true
    end,
}

ccb.runtime.handler("immortal_path_on_learn_spell", function(event)
    return hooks.call("immortal_path:cultivation.on_learn_spell", { actor = event.actors.character })
end)
ccb.runtime.on("game:character_learns_spell", "immortal_path_on_learn_spell")

hooks.define {
    id = "immortal_path:cultivation.ensure_realm_trait_due",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        local avatar = (p and p.actor) or services.characters.avatar()
        if avatar and avatar:is_valid() then
            ensure_realm_trait(avatar)
        end
        schedule_recurring("immortal_path:cultivation.ensure_realm_trait_due", avatar)
        return true
    end,
}

ccb.runtime.handler("immortal_path_ensure_realm_trait_due", function(payload)
    return hooks.call("immortal_path:cultivation.ensure_realm_trait_due", {
        actor = (payload and payload.character) or services.characters.avatar(),
    })
end)

hooks.define {
    id = "immortal_path:cultivation.ensure_basic_elixir_recipe_due",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        local avatar = (p and p.actor) or services.characters.avatar()
        if avatar and avatar:is_valid() and knows_spell(avatar, realm_spell_id)
            and not checked(services.recipes.knows(avatar, basic_pill_recipe)) then
            checked(services.recipes.learn(avatar, basic_pill_recipe))
        end
        schedule_recurring("immortal_path:cultivation.ensure_basic_elixir_recipe_due", avatar)
        return true
    end,
}

ccb.runtime.handler("immortal_path_ensure_basic_elixir_recipe_due", function(payload)
    return hooks.call("immortal_path:cultivation.ensure_basic_elixir_recipe_due", {
        actor = (payload and payload.character) or services.characters.avatar(),
    })
end)

hooks.define {
    id = "immortal_path:cultivation.qi_clamp_due",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        local avatar = (p and p.actor) or services.characters.avatar()
        if avatar and avatar:is_valid() then
            local cap = checked(services.characters.enchantment_value(avatar, "qi_max", 100))
            local current = checked(services.needs.get_vitamin(avatar, qi_vit))
            if current > cap then
                checked(services.needs.set_vitamin(avatar, qi_vit, math.modf(cap)))
            end
        end
        schedule_recurring("immortal_path:cultivation.qi_clamp_due", avatar)
        return true
    end,
}

ccb.runtime.handler("immortal_path_qi_clamp_due", function(payload)
    return hooks.call("immortal_path:cultivation.qi_clamp_due", {
        actor = (payload and payload.character) or services.characters.avatar(),
    })
end)

local recurring_tasks = {
    { "immortal_path_ensure_realm_trait_due", "immortal_path:cultivation.ensure_realm_trait_due" },
    { "immortal_path_ensure_basic_elixir_recipe_due", "immortal_path:cultivation.ensure_basic_elixir_recipe_due" },
    { "immortal_path_qi_clamp_due", "immortal_path:cultivation.qi_clamp_due" },
}

hooks.define {
    id = "immortal_path:cultivation.cultivation_ready",
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        local actor = p.actor
        if not actor or actor.subtype ~= "avatar" then return false end
        for _, entry in ipairs(recurring_tasks) do
            if not has_scheduled_hook(actor, entry[2]) and not ccb.tasks.has_avatar_turn(entry[1]) then
                schedule_recurring(entry[2], actor)
            end
        end
        return true
    end,
}

ccb.runtime.handler("immortal_path_cultivation_ready", function(event)
    return hooks.call("immortal_path:cultivation.cultivation_ready", { actor = event.actors.character })
end)
ccb.runtime.on("character_ready", "immortal_path_cultivation_ready")
