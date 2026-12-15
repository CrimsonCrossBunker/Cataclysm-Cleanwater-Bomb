local ccb = require("ccb")
local hooks = require("ccb_hooks")
local services = ccb.services
local id = services.types.id
local disciplines = require("matrix_awakening_data")
local portal_outcomes = require("portal_awakening_data")
local knack_recipes = require("knack_recipe_data")
local knacks_only = ccb.content.is_mod_active("mom_knacks_only")
local xedra = ccb.content.is_mod_active("xedra_evolved")

local disciplines_by_name = {}
for _, discipline in ipairs(disciplines) do
    disciplines_by_name[discipline.name] = discipline
end

local function value(result)
    if not result.ok then
        error(result.error.message)
    end
    return result.value
end

local function has_trait(character, trait)
    return value(services.mutations.has_id_text(character, trait))
end

local function number(character, key)
    return value(services.variables.get_number(character, key)).value or 0
end

local function set_number(character, key, amount)
    value(services.variables.set(character, key, amount, { include_before = false }))
end

local function character_stable_id(character)
    if not character then return nil end
    local loc = character.locator
    if type(loc) == "function" then
        loc = character:locator()
    end
    return type(loc) == "table" and loc.stable_id or nil
end

local function scheduled_hook_set(character)
    local want_id = character_stable_id(character)
    local page = ccb.tasks.list("__ccb_hook_task", "character", 1024)
    local active = {}
    for _, entry in ipairs(page.items or {}) do
        if type(entry.payload) == "table" and type(entry.payload.hook_id) == "string"
            and (want_id == nil or entry.actor_character_id == want_id) then
            active[entry.payload.hook_id] = true
        end
    end
    return active
end

local function default_expand(character, expand)
    if type(expand) == "function" then
        return expand
    end
    return function(message)
        return value(services.text.expand_for(message, character))
    end
end

local function awakening_odds(character, count, divisor)
    if knacks_only then
        return 0
    end
    local bonus = value(services.characters.enchantment_value(character, "awakening_odds_traits_mod", 0))
    return 100 * math.exp(1) ^ ((count - math.max(bonus * 0.75, 0)) / -divisor)
end

local function show(character, expand, message, popup)
    if character.subtype ~= "avatar" then
        return
    end
    local text = expand(message)
    if popup then
        ccb.presentation.notice(text)
        services.activities.offer_interruption("")
    end
    services.messages.add(text)
end

local function add_effect(character, effect, turns)
    local result = services.effects.add(character, id("effect", effect), services.time.duration(turns, "turn"))
    if not result.ok and result.error.code ~= "rejected" then
        error(result.error.message)
    end
end

local function overload(character, stunned_turns)
    add_effect(character, "psionic_overload", 3600)
    add_effect(character, "stunned", stunned_turns)
end

local function show_overload(character, expand, popup)
    show(character, expand, ccb.services.translate("You gaze into the strange crystal and the light slowly grows brighter.  It starts pulsing, first slowly and more rapidly, and your head starts pounding in time with the light.  You tear your gaze away but the pounding in your head remains."), popup)
    overload(character, 10)
end

hooks.define {
    id = "mom:matrix_awakening.use_drained_matrix",
    kind = "action",
    params = { actor = "character?", expand = "function?" },
    run = function(p)
        local character = p.actor
        if character then
            show(character, default_expand(character, p.expand), ccb.services.translate("You gaze into the strange crystal and the light slowly grows brighter.  You become aware of your skin, of every cut and bruise and scrape, of the food sitting in your stomach and the air moving in and out of your lungs.  The sensation grows rapidly until your stomach feels like it will burst and every brush of clothing on your skin is like rasping sandpaper.  As the light fades from the crystal, a searing pains fills your head."), true)
            overload(character, 10)
        end
        return 1
    end,
}

ccb.runtime.handler("use_drained_matrix", function(use)
    return hooks.call("mom:matrix_awakening.use_drained_matrix", {
        actor = use.character,
        expand = function(message)
            return use:expand_text(message)
        end,
    })
end)

local function spell_level(character, spell)
    return value(services.spells.effective_level(character, spell))
end

local function convert_knacks(character, discipline)
    if not discipline.knacks or not has_trait(character, "PSYCHIC_KNACK") then
        return
    end
    for _, change in ipairs(discipline.knacks) do
        local learned, replacement, forgotten = table.unpack(change)
        local level = spell_level(character, learned)
        if level > 0 then
            value(services.spells.set_level(character, id("spell", replacement), level))
            value(services.spells.set_level(character, id("spell", forgotten or learned), -1))
        end
    end
    if value(services.spells.count(character, id("mutation", "PSYCHIC_KNACK"))) == 0 then
        value(services.mutations.erase(character, id("mutation", "PSYCHIC_KNACK")))
    end
end

local function teach_discipline(character, discipline)
    for _, entry in ipairs(discipline.recipes) do
        local spell, recipe = table.unpack(entry)
        if has_trait(character, discipline.trait) and spell_level(character, spell) >= 0 then
            value(services.recipes.learn(character, id("recipe", recipe or "practice_" .. spell)))
        end
    end
end

local function finalize(character, discipline)
    local count = number(character, "awakening_countup") + 1
    set_number(character, "awakening_countup", count)
    set_number(character, "awakening_reducer", awakening_odds(character, count, 1.7))
    value(services.mutations.erase(character, id("mutation", "ALWAYS_GAIN_PSIONICS")))
    value(services.mutations.replace(character, id("mutation", discipline.trait)))
    value(services.mutations.replace(character, id("mutation", discipline.ability)))
    teach_discipline(character, discipline)
    convert_knacks(character, discipline)
    if character.subtype == "avatar" then
        value(services.achievements.complete(id("achievement", "mom_psi_awakening_" .. discipline.name)))
    end
end

local function teach_knack_recipes(character)
    for _, spell in ipairs(knack_recipes) do
        if spell_level(character, spell) >= 1 then
            value(services.recipes.learn(character, id("recipe", "practice_" .. spell)))
        end
    end
end

hooks.define {
    id = "mom:matrix_awakening.teach_existing_psionics_recipes",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        local character = p.actor or services.characters.avatar()
        for _, discipline in ipairs(disciplines) do
            if has_trait(character, discipline.trait) then
                teach_discipline(character, discipline)
            end
        end
        if has_trait(character, "PSYCHIC_KNACK") then
            teach_knack_recipes(character)
        end
    end,
}
ccb.runtime.handler("teach_existing_psionics_recipes", function(event)
    hooks.call("mom:matrix_awakening.teach_existing_psionics_recipes", { actor = event.actors.character })
end, 1)
ccb.runtime.on("game:game_begin", "teach_existing_psionics_recipes")

local wild_talent_spells = {
    id("spell", "biokin_flexibility_knack"),
    id("spell", "biokin_adrenaline_knack"),
    id("spell", "clair_better_senses_knack"),
    id("spell", "clair_danger_sense_knack"),
    id("spell", "clair_examine_item_knack"),
    id("spell", "clair_astral_projection_knack"),
    id("spell", "electrokinetic_see_electric_knack"),
    id("spell", "electrokinetic_pain_immune_knack"),
    id("spell", "electrokinetic_hacking_interface_knack"),
    id("spell", "photokinetic_camouflage_knack"),
    id("spell", "photokinetic_hide_ugly_knack"),
    id("spell", "photokinetic_radio_knack"),
    id("spell", "pyrokinetic_intensify_flames_knack"),
    id("spell", "pyrokinetic_flash_knack"),
    id("spell", "pyrokinetic_eruption_knack"),
    id("spell", "pyrokinetic_call_flames_knack"),
    id("spell", "pyrokinetic_cloak_knack"),
    id("spell", "telekinetic_pull_knack"),
    id("spell", "telekinetic_push_knack"),
    id("spell", "telekinetic_slam_down_knack"),
    id("spell", "telekinetic_wave_knack"),
    id("spell", "telepathic_shield_knack"),
    id("spell", "telepathic_mind_sense_knack"),
    id("spell", "telepathic_morale_knack"),
    id("spell", "telepathic_blast_knack"),
    id("spell", "telepathic_mesmerize_knack"),
    id("spell", "telepathic_animal_mind_control_knack"),
    id("spell", "telepathic_invisibility_knack"),
    id("spell", "telepathic_blast_radius_knack"),
    id("spell", "vita_health_power_knack"),
    id("spell", "vita_concentrated_healing_knack"),
    id("spell", "vita_remove_poison_knack"),
    id("spell", "vita_cure_disease_knack"),
    id("spell", "vita_banish_illness_knack"),
}

hooks.define {
    id = "mom:matrix_awakening.grant_starting_wild_talents",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        local character = p.actor or services.characters.avatar()
        if not has_trait(character, "PSYCHIC_KNACK") then
            return
        end
        local rolls = 0
        for count = 1, 6 do
            local marker = "PSYCHIC_KNACK_WILD_TALENT_" .. count
            if has_trait(character, marker) then
                value(services.mutations.erase(character, id("mutation", marker)))
                set_number(character, "knack_wild_talent_iterations", count)
                rolls = count
            end
        end
        if rolls == 0 then
            return
        end
        for _ = 1, rolls do
            value(services.progression.grant_random_missing(character, "spell", wild_talent_spells))
        end
        value(services.spells.adjust_school_levels(character, id("mutation", "PSYCHIC_KNACK"), 4))
        teach_knack_recipes(character)
    end,
}
ccb.runtime.handler("grant_starting_wild_talents", function(event)
    hooks.call("mom:matrix_awakening.grant_starting_wild_talents", { actor = event.actors.character })
end, 1)
ccb.runtime.on("game:game_start", "grant_starting_wild_talents")

local function meditate(character)
    value(services.activities.assign_timed(character, id("activity", "ACT_CRYSTAL_AWAKENING_MEDITATION"),
        services.time.duration(5, "turn")))
end

local drain_crystal_hook = "mom:matrix_awakening.drain_matrix_crystal"

local function queue_drain(character, crystal)
    if not knacks_only or crystal == "matrix_crystal_coruscating" then
        hooks.schedule(1, drain_crystal_hook, { crystal = crystal }, {
            scope = "character",
            actor = character,
        })
    end
end

local drained_crystal = id("item", "matrix_crystal_drained")
hooks.define {
    id = drain_crystal_hook,
    kind = "action",
    params = { actor = "character", crystal = "string" },
    run = function(p)
        if knacks_only and p.crystal ~= "matrix_crystal_coruscating" then
            return
        end
        local character = p.actor
        local crystal = id("item", p.crystal)
        if value(services.inventory.has_items(character, crystal, 1, 0)) then
            value(services.inventory.consume_by_type(character, crystal, 1, 0))
            value(services.inventory.receive_item(character, drained_crystal, 1))
        end
    end,
}
ccb.runtime.handler("drain_matrix_crystal", function(task)
    hooks.call(drain_crystal_hook, {
        actor = task.character,
        crystal = task.data and task.data.crystal or nil,
    })
end)

local function finish(character, discipline, expand, success)
    local crystal = "matrix_crystal_" .. discipline.name
    if success then
        show(character, expand, discipline.success_text(), true)
        finalize(character, discipline)
        for _, effect in ipairs(discipline.effects or {}) do
            add_effect(character, effect[1], effect[2])
        end
        if discipline.after_awakening then
            discipline.after_awakening(character)
        end
    else
        show(character, expand, discipline.failure_text(), true)
        overload(character, discipline.failure_stun)
        if discipline.failure_drains_first then
            queue_drain(character, crystal)
            meditate(character)
            return
        end
    end
    meditate(character)
    queue_drain(character, crystal)
end

hooks.define {
    id = "mom:matrix_awakening.awaken",
    kind = "action",
    params = { actor = "character", discipline = "string", expand = "function?" },
    run = function(p)
        local character = p.actor
        local discipline = disciplines_by_name[p.discipline]
        if not discipline then
            return
        end
        local expand = default_expand(character, p.expand)
        if (knacks_only and discipline.suppress_in_psychic_scream)
            or has_trait(character, discipline.trait) or has_trait(character, "CANNOT_GAIN_PSIONICS") then
            show_overload(character, expand, false)
            return
        end
        local odds = awakening_odds(character, number(character, "awakening_countup"), 1.7)
        set_number(character, "awakening_reducer", odds)
        finish(character, discipline, expand, services.random.native_probability(odds, 100))
    end,
}

for _, discipline in ipairs(disciplines) do
    local handler = "awaken_from_" .. discipline.name .. "_crystal"
    local hook_id = "mom:matrix_awakening." .. handler
    hooks.define {
        id = hook_id,
        kind = "action",
        params = { actor = "character", expand = "function?" },
        run = function(p)
            hooks.call("mom:matrix_awakening.awaken", {
                actor = p.actor,
                discipline = discipline.name,
                expand = p.expand,
            })
            return 1
        end,
    }
    ccb.runtime.handler(handler, function(use)
        if not use:require_wielded() then
            return nil
        end
        return hooks.call(hook_id, {
            actor = use.character,
            expand = function(message)
                return use:expand_text(message)
            end,
        })
    end)
end

local discipline_weights = { 1, 1, 1, 1, 1, 1, 1, 1, 1 }
hooks.define {
    id = "mom:matrix_awakening.use_coruscating_matrix",
    kind = "action",
    params = { actor = "character?", expand = "function?" },
    run = function(p)
        local character = p.actor
        if character then
            local expand = default_expand(character, p.expand)
            if has_trait(character, "CANNOT_GAIN_PSIONICS") then
                show_overload(character, expand, true)
            else
                local discipline = disciplines[services.random.weighted_index(discipline_weights)]
                finish(character, discipline, expand, not has_trait(character, discipline.trait))
                meditate(character)
            end
            queue_drain(character, "matrix_crystal_coruscating")
        end
        return 1
    end,
}
ccb.runtime.handler("use_coruscating_matrix", function(use)
    return hooks.call("mom:matrix_awakening.use_coruscating_matrix", {
        actor = use.character,
        expand = function(message)
            return use:expand_text(message)
        end,
    })
end)

hooks.define {
    id = "mom:matrix_awakening.awaken_from_biokinetic_artifact",
    kind = "action",
    params = { target = "creature?", caster = "creature?" },
    run = function(p)
        local character = p.target
        if character and character.subtype ~= "monster" then
            hooks.call("mom:matrix_awakening.awaken", {
                actor = character,
                discipline = disciplines[1].name,
                expand = function(message)
                    return value(services.text.expand_for(message, character, p.caster))
                end,
            })
        end
    end,
}
ccb.runtime.handler("awaken_from_biokinetic_artifact", function(impact)
    hooks.call("mom:matrix_awakening.awaken_from_biokinetic_artifact", {
        target = impact.target_creature,
        caster = impact.caster,
    })
end)

local function has_effect(character, effect)
    return value(services.effects.has(character, id("effect", effect)))
end

local function strength()
    return value(services.variables.get_global_number("ps_str")).value or 0
end

hooks.define {
    id = "mom:matrix_awakening.portal_proof",
    kind = "query",
    params = { actor = "character" },
    run = function(p)
        local character = p.actor
        if value(services.inventory.has_worn_flag(character, id("json_flag", "PORTAL_PROOF")))
            or (xedra and value(services.creatures.has_flag_text(character, "MAGICAL_MIND_PROTECTION"))) then
            return true
        end
        if not has_effect(character, "effect_telepathic_psi_armor") then
            return false
        end
        local highest = -1
        for _, discipline in ipairs(disciplines) do
            highest = math.max(highest, value(services.spells.school_level(character, id("mutation", discipline.trait))))
        end
        local shield_level = spell_level(character, "telepathic_shield")
        if not xedra then
            shield_level = shield_level + spell_level(character, "telepathic_shield_knack")
        end
        local drain = value(services.needs.get_vitamin(character, id("vitamin", "vitamin_psionic_drain")))
        return shield_level >= drain / 10 + highest / 3 + number(character, "awakening_countup") / 3
    end,
}

local electro_overload_due_hook = "mom:matrix_awakening.portal_electro_overload_due"

hooks.define {
    id = "mom:matrix_awakening.electro_overload",
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        local character = p.actor
        if not has_effect(character, "effect_electrokin_overload") then
            return
        end
        if character.subtype == "avatar" then
            services.messages.add(ccb.services.translate("Your muscles suddenly seize up!"), "bad")
        end
        add_effect(character, "downed", services.random.native_int(2, 8))
        add_effect(character, "stunned", services.random.native_int(1, 4))
        hooks.schedule(services.random.native_int(60, 2700), electro_overload_due_hook, {}, {
            scope = "character",
            actor = character,
        })
    end,
}

hooks.define {
    id = electro_overload_due_hook,
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        hooks.call("mom:matrix_awakening.electro_overload", { actor = p.actor })
    end,
}
ccb.runtime.handler("portal_electro_overload_due", function(task)
    hooks.call(electro_overload_due_hook, { actor = task.character })
end)

hooks.define {
    id = "mom:matrix_awakening.attempt_portal_awakening",
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        local character = p.actor
        if not value(services.creatures.snapshot(character)).outside
            or hooks.query("mom:matrix_awakening.portal_proof", { actor = character })
            or has_effect(character, "sleep") or has_trait(character, "CANNOT_GAIN_PSIONICS") then
            return false
        end

        local divisor = 3
        local odds = awakening_odds(character, number(character, "awakening_countup"), divisor)
        set_number(character, "awakening_reducer", odds)
        local chance = 450 * math.exp(1) ^ (-0.24 * strength()) + 20
        if has_effect(character, "psi_nether_attention") then
            chance = chance * 0.5
        end
        if character.subtype == "avatar" then
            services.messages.add(("Odds of awakening are 1 in %.6g."):format(chance), "debug")
        end
        if services.random.weighted_index({ math.modf(chance), 1 }) ~= 2 then
            return true
        end

        local chosen = services.random.weighted_index(discipline_weights)
        local discipline = disciplines[chosen]
        local outcome = portal_outcomes[discipline.name]
        local function expand(text)
            return value(services.text.expand_for(text, character, nil, nil, nil, true))
        end
        if not has_trait(character, discipline.trait) and not has_effect(character, "psionic_awakened")
            and services.random.native_probability(odds, 100) then
            show(character, expand, outcome.success_text(), true)
            finalize(character, discipline)
            for _, effect in ipairs(outcome.success_effects or {}) do
                add_effect(character, effect[1], effect[2])
            end
            add_effect(character, "psionic_awakened", math.modf(strength() * 7200))
            set_number(character, "awakening_reducer", awakening_odds(character, number(character, "awakening_countup"), divisor))
        else
            show(character, expand, outcome.failure_text(), false)
            add_effect(character, "psionic_overload", math.modf(strength() * 3600))
            for _, effect in ipairs(outcome.failure_effects) do
                add_effect(character, effect[1], math.modf(strength() * effect[2]))
            end
            if outcome.electro_overload then
                hooks.call("mom:matrix_awakening.electro_overload", { actor = character })
            end
            if outcome.heat_field then
                services.gameplay.environment.add_field_area(value(services.creatures.snapshot(character)).position,
                    "fd_hot_air3", { radius = 2, outdoor_only = true })
            end
            local stamina = value(services.needs.get(character)).stamina
            value(services.needs.set(character, { stamina = stamina - 4000 }))
        end
        return true
    end,
}

local timers = {
    { key = "portal_awakening_distant", weather = "distant_portal_storm", min = 300, max = 600 },
    { key = "portal_awakening_medium", weather = "portal_storm", min = 60, max = 120 },
    { key = "portal_awakening_close", weather = "close_portal_storm", min = 120, max = 300 },
}
local persistent = ccb.state.character

local function avatar_or_nil()
    local ok, av = pcall(services.characters.avatar)
    return ok and av or nil
end

local function schedule_portal_timer(timer, actor)
    local target = actor or avatar_or_nil()
    local hook_id = "mom:matrix_awakening." .. timer.key .. "_due"
    hooks.schedule(
        services.random.native_int(timer.min, timer.max),
        hook_id,
        {},
        target and { scope = "character", actor = target } or { scope = "world" }
    )
    persistent.set(timer.key, "scheduled")
end

for _, timer in ipairs(timers) do
    local handler_name = timer.key .. "_due"
    local hook_id = "mom:matrix_awakening." .. handler_name
    hooks.define {
        id = hook_id,
        kind = "action",
        params = { actor = "character?" },
        run = function(p)
            if knacks_only then
                return
            end
            if services.weather.current().weather.value ~= timer.weather then
                persistent.set(timer.key, "dormant")
                return
            end
            local avatar = p.actor or avatar_or_nil()
            local avatar_activated = avatar and hooks.call("mom:matrix_awakening.attempt_portal_awakening", { actor = avatar }) or false
            for _, npc in ipairs(value(services.npcs.loaded())) do
                if services.weather.current().weather.value == timer.weather then
                    hooks.call("mom:matrix_awakening.attempt_portal_awakening", { actor = npc.handle })
                end
            end
            if avatar_activated or services.weather.current().weather.value == timer.weather then
                schedule_portal_timer(timer, avatar)
            else
                persistent.set(timer.key, "dormant")
            end
        end,
    }
    ccb.runtime.handler(handler_name, function(payload)
        hooks.call(hook_id, { actor = payload and payload.character or nil })
    end)
end

hooks.define {
    id = "mom:matrix_awakening.portal_awakening_timers_ready",
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        if knacks_only or p.actor.subtype ~= "avatar" then
            return
        end
        local current = services.weather.current().weather.value
        local active = scheduled_hook_set(p.actor)
        for _, timer in ipairs(timers) do
            local hook_id = "mom:matrix_awakening." .. timer.key .. "_due"
            if active[hook_id] then
                persistent.set(timer.key, "scheduled")
            else
                local status = persistent.get(timer.key)
                if status == nil or current == timer.weather then
                    schedule_portal_timer(timer, p.actor)
                end
            end
        end
    end,
}

hooks.define {
    id = "mom:matrix_awakening.portal_awakening_weather_changed",
    kind = "action",
    params = {},
    run = function()
        if knacks_only then
            return
        end
        local current = services.weather.current().weather.value
        for _, timer in ipairs(timers) do
            if current == timer.weather and persistent.get(timer.key) == "dormant" then
                schedule_portal_timer(timer, avatar_or_nil())
            end
        end
    end,
}

if not knacks_only then
    ccb.runtime.handler("portal_awakening_timers_ready", function(event)
        hooks.call("mom:matrix_awakening.portal_awakening_timers_ready", { actor = event.actors.character })
    end)
    ccb.runtime.on("character_ready", "portal_awakening_timers_ready")

    ccb.runtime.handler("portal_awakening_weather_changed", function()
        hooks.call("mom:matrix_awakening.portal_awakening_weather_changed", {})
    end)
    ccb.runtime.hook("on_weather_changed", "portal_awakening_weather_changed")
end
