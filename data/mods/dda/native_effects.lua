local ccb = require("ccb")
local content = ccb.content

local function register_effects(entries)
    for _, spec in ipairs(entries) do
        local opts = {}
        for k, v in pairs(spec) do
            if k ~= "calls" and k ~= "upsert" then
                opts[k] = v
            end
        end
        local entry = content.EffectType(opts)
        if spec.calls then
            for _, call in ipairs(spec.calls) do
                entry[call[1]](entry, table.unpack(call, 2))
            end
        end
        if spec.upsert then
            content.upsert_effect_type(entry)
        else
            content.add(entry)
        end
    end
end

register_effects(require("native_effects.ai_and_status"))
register_effects(require("native_effects.bionics_and_limbs"))
register_effects(require("native_effects.environmental_and_hazards"))
register_effects(require("native_effects.toxins_and_infections"))
register_effects(require("native_effects.mutations_and_combat"))
register_effects(require("native_effects.vision_and_hallucinations"))
register_effects(require("native_effects.weather_and_sleep"))
