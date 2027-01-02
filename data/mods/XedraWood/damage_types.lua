local ccb = require("ccb")
local content = ccb.content
local services = ccb.services

local function value(result)
    if not result.ok then
        error(result.error.message)
    end
    return result.value
end

ccb.runtime.handler("xedrawood_psychic_on_damage", function(payload)
    local target = payload.target
    if not target or payload.damage_taken <= 0 then
        return
    end
    if services.random.native_probability(1, 3) then
        value(services.effects.add(
            target,
            services.types.id("effect", "psi_stunned"),
            services.time.duration(1, "turn")
        ))
    end
    if services.random.native_probability(2, 3) then
        value(services.effects.add(
            target,
            services.types.id("effect", "psi_dazed"),
            services.time.duration(2, "turn")
        ))
    end
    if services.random.native_probability(1, 20) then
        value(services.effects.add(
            target,
            services.types.id("effect", "downed"),
            services.time.duration(1, "turn")
        ))
    end
end, 1)

local function add_damage_types(entries)
    for _, spec in ipairs(entries) do
        local fields = {}
        for key, value in pairs(spec) do
            if key ~= "calls" then
                fields[key] = value
            end
        end
        local entry = content.DamageType(fields)
        if spec.calls then
            for _, call in ipairs(spec.calls) do
                entry[call[1]](entry, table.unpack(call, 2))
            end
        end
        content.add(entry)
    end
end

add_damage_types {
    {
        id = "psychic_damage",
        name = ccb.content.text("psychic"),
        magic_color = "white",
        physical = false,
        calls = { { "on_damage", "xedrawood_psychic_on_damage" } },
    },
}

local function add_damage_info_orders(entries)
    for _, spec in ipairs(entries) do
        local fields = {}
        for key, value in pairs(spec) do
            if key ~= "calls" then
                fields[key] = value
            end
        end
        local entry = content.DamageInfoOrder(fields)
        if spec.calls then
            for _, call in ipairs(spec.calls) do
                entry[call[1]](entry, table.unpack(call, 2))
            end
        end
        content.add(entry)
    end
end

add_damage_info_orders {
    {
        id = "psychic_damage",
        display = "detailed",
        verb = ccb.content.text("mindblasting"),
        calls = {
            { "section", "bionic", 999900, false },
            { "section", "protection", 999900, false },
            { "section", "pet_protection", 999900, false },
            { "section", "melee", 999900, false },
            { "section", "ablative", 999900, false },
        },
    },
}
