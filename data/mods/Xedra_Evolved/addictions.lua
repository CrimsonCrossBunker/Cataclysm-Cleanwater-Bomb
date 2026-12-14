local ccb = require("ccb")
local hooks = require("ccb_hooks")
local content = ccb.content
local services = ccb.services

local function value(result)
    if not result.ok then
        error(result.error.message)
    end
    return result.value
end

local function addiction_rational(max_value, scale, intensity)
    return (max_value / math.max(1, max_value - (scale * intensity))) - 1
end

ccb.runtime.handler("xe_lotus_blossom_addiction_tick", function(payload)
    if services.random.native_int(0, 800) > addiction_rational(800, 20, payload.intensity) then
        return false
    end
    local character = payload.character
    if value(services.creatures.snapshot(character)).kind == "avatar" then
        local asleep = value(services.effects.has(character, services.types.id("effect", "sleep")))
        local text = services.snippets.native_random(asleep and "lotus_addiction_dream" or "lotus_addiction")
        if text and text ~= "" then
            services.messages.add(text, "warning")
        end
    end
    return true
end, 1)

ccb.runtime.handler("addict_blood_addiction", function(payload)
    return hooks.call("xedra:vampire.blood_addiction", {
        actor = payload and payload.character or nil,
    }) == true
end, 1)

ccb.runtime.handler("addict_faewild_addiction", function(payload)
    return hooks.call("xedra:changeling_folk.faewild_addiction", {
        actor = payload and payload.character or nil,
    }) == true
end, 1)

local function add_addiction_types(entries)
    for _, spec in ipairs(entries) do
        local fields = {}
        for key, value in pairs(spec) do
            if key ~= "calls" then
                fields[key] = value
            end
        end
        local entry = content.AddictionType(fields)
        if spec.calls then
            for _, call in ipairs(spec.calls) do
                entry[call[1]](entry, table.unpack(call, 2))
            end
        end
        content.add(entry)
    end
end

add_addiction_types {
    {
        id = "lotus_blossom",
        name = "Lotus Eater",
        type_name = "lotus_eater",
        description = "You ate the lotus, you experienced the universe.  You washed the pain away.",
        craving_morale = "morale_craving_lotus_blossom",
        calls = { { "tick_policy", "xe_lotus_blossom_addiction_tick" } },
    },
    {
        id = "human_blood",
        name = "Blood Hunger",
        type_name = "blood_hunger",
        description = "You suffer from a quite unnatural thirst for the blood of your fellow man.  Unfortunately, the supply has shrunk by about 99% from a few months ago.",
        calls = { { "tick_policy", "addict_blood_addiction" } },
    },
    {
        id = "faewild",
        name = "ælfadl",
        type_name = "faewild",
        description = "You consumed faewild until it has left its mark upon you.  You have become elf addled.",
        -- Upstream Xedra Evolved addictions.json referenced undefined morale_craving_faewild.
        calls = { { "tick_policy", "addict_faewild_addiction" } },
    },
}
