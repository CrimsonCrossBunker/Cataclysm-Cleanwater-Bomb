local ccb = require("ccb")
local content = ccb.content
local services = ccb.services

local function value(result)
    if not result.ok then
        error(result.error.message)
    end
    return result.value
end

ccb.runtime.handler("iso_bullet_on_damage", function(payload)
    local source = payload.source
    if not source then
        return
    end
    if value(services.creatures.snapshot(source)).kind ~= "monster"
        and value(services.mutations.has_id_text(source, "iso_backup"))
    then
        value(services.effects.add(
            source,
            services.types.id("effect", "iso_eff_backup"),
            services.time.duration(2, "turn")
        ))
    end
end, 1)

local function replace_damage_types(entries)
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
        content.replace(entry)
    end
end

replace_damage_types {
    {
        id = "bullet",
        name = content.text("ballistic", { context = "damage_type" }),
        magic_color = "light_red",
        bash_conversion_factor = 0.5,
        physical = true,
        monster_difficulty = true,
        material_required = true,
        calls = {
            { "immune_character_flag", "BULLET_IMMUNE" },
            { "immune_monster_flag", "BULLETPROOF" },
            { "on_damage", "iso_bullet_on_damage" },
        },
    },
}
