local content = require("ccb").content

local function register_effects(entries)
    for _, spec in ipairs(entries) do
        local op = spec.op or "add"
        local calls = spec.calls
        local fields = {}
        for key, value in pairs(spec) do
            if key ~= "op" and key ~= "calls" then
                fields[key] = value
            end
        end
        local effect = content.EffectType(fields)
        if calls then
            for _, call in ipairs(calls) do
                effect[call[1]](effect, table.unpack(call, 2))
            end
        end
        content[op](effect)
    end
end

return register_effects
