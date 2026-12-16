local ccb = require("ccb")
local jmath = require("jmath")
local content = ccb.content
local services = ccb.services

local function value(result)
    if not result.ok then
        error(result.error.message)
    end
    return result.value
end

local addiction_rational = jmath.addiction_rational

ccb.runtime.handler("dda_mutagen_addiction_tick", function(payload)
    local character = payload.character
    local intensity = payload.intensity
    local avatar = value(services.creatures.snapshot(character)).kind == "avatar"
    local morale_mutagen = services.types.id("morale", "morale_craving_mutagen")
    local has_mut_junkie = value(services.mutations.has_id_text(character, "MUT_JUNKIE")) == true

    if has_mut_junkie then
        if services.random.native_int(0, 600) <= addiction_rational(600, 50, intensity) then
            if avatar then
                if services.random.native_int(0, 6) < intensity then
                    services.messages.add(
                        services.translate("You so miss the exquisite rainbow of post-humanity."),
                        "warning"
                    )
                else
                    services.messages.add(
                        services.translate("Your body is SOO booorrrring.  Just a little sip to liven things up?"),
                        "warning"
                    )
                end
            end
            value(services.morale.add(character, morale_mutagen, -20, -200))
        end

        local focus = value(services.characters.snapshot(character)).needs.focus
        if focus > 40 and services.random.native_int(0, 800) <= addiction_rational(800, 20, intensity) then
            value(services.needs.set(character, { focus = focus - intensity }))
            if avatar then
                services.messages.add(
                    services.translate("You daydream what it'd be like if you were *different*.  Different is good."),
                    "warning"
                )
            end
        end
    else
        if services.random.native_int(0, 500) <= addiction_rational(500, 15, intensity) then
            if avatar then
                if services.random.native_int(0, 6) < intensity then
                    services.messages.add(services.translate("You haven't had any mutagen lately."), "warning")
                else
                    services.messages.add(services.translate("You could use some new parts…"), "warning")
                end
            end
            value(services.morale.add(character, morale_mutagen, -5, -50))
        end
    end

    return has_mut_junkie
end, 1)

local function register_addictions(entries)
    for _, spec in ipairs(entries) do
        local opts = {}
        for k, v in pairs(spec) do
            if k ~= "calls" then
                opts[k] = v
            end
        end
        local entry = content.AddictionType(opts)
        if spec.calls then
            for _, call in ipairs(spec.calls) do
                entry[call[1]](entry, table.unpack(call, 2))
            end
        end
        content.add(entry)
    end
end

register_addictions {
    {
        id = "mutagen",
        name = "Mutation Withdrawal",
        type_name = "mutation",
        description = "You've gotten a taste for mutating and the chemicals that cause it.  But you can stop, yeah, any time you want.",
        craving_morale = "morale_craving_mutagen",
        calls = { { "tick_policy", "dda_mutagen_addiction_tick" } },
    },
    {
        id = "caffeine",
        name = "Caffeine Withdrawal",
        type_name = "caffeine",
        description = "Strength - 1;   Slight sluggishness;   Occasional cravings.",
        sated_turns = 21600,
        satisfying_effects = { "caffeine_eff" },
        craving_morale = "morale_craving_caffeine",
        calls = { { "tick_policy", "addict_caffeine_addiction" } },
    },
    {
        id = "sleeping pill",
        name = "Sleeping Pill Dependence",
        type_name = "sleeping pills",
        description = "You may find it difficult to sleep without medication.",
        sated_turns = 21600,
        satisfying_effects = { "took_antihistamine", "took_xanax", "valium" },
        calls = { { "tick_policy", "addict_sleep_addiction" } },
    },
    {
        id = "marloss_r",
        name = "Marloss Longing",
        type_name = "Marloss berries",
        description = "You should try some of those pink berries.",
        sated_turns = 28800,
        craving_morale = "morale_craving_marloss",
        calls = { { "tick_policy", "addict_marloss_r_addiction" } },
    },
    {
        id = "marloss_b",
        name = "Marloss Desire",
        type_name = "Marloss seeds",
        description = "You should try some of those cyan seeds.",
        sated_turns = 28800,
        craving_morale = "morale_craving_marloss",
        calls = { { "tick_policy", "addict_marloss_b_addiction" } },
    },
    {
        id = "marloss_y",
        name = "Marloss Cravings",
        type_name = "Marloss gel",
        description = "You should try some of that golden gel.",
        sated_turns = 28800,
        craving_morale = "morale_craving_marloss",
        calls = { { "tick_policy", "addict_marloss_y_addiction" } },
    },
}

-- WAVE16B_START
local hooks = require("ccb_hooks")

ccb.runtime.handler("addict_caffeine_addiction", function(payload)
    return hooks.call("dda:character_needs.caffeine_addiction", {
        actor = payload and payload.character or nil,
    }) == true
end, 1)

ccb.runtime.handler("addict_sleep_addiction", function(payload)
    return hooks.call("dda:character_needs.sleep_addiction", {
        actor = payload and payload.character or nil,
    }) == true
end, 1)

ccb.runtime.handler("addict_marloss_r_addiction", function(payload)
    return hooks.call("dda:bionics_mutations.marloss_r_addiction", {
        actor = payload and payload.character or nil,
    }) == true
end, 1)

ccb.runtime.handler("addict_marloss_b_addiction", function(payload)
    return hooks.call("dda:bionics_mutations.marloss_b_addiction", {
        actor = payload and payload.character or nil,
    }) == true
end, 1)

ccb.runtime.handler("addict_marloss_y_addiction", function(payload)
    return hooks.call("dda:bionics_mutations.marloss_y_addiction", {
        actor = payload and payload.character or nil,
    }) == true
end, 1)
-- WAVE16B_END
