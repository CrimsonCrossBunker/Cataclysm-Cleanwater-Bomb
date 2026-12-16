local ccb = require("ccb")
local content = ccb.content

local function register_body_parts(entries)
    for _, spec in ipairs(entries) do
        local opts = {}
        for k, v in pairs(spec) do
            if k ~= "calls" then
                opts[k] = v
            end
        end
        local entry = content.BodyPart(opts)
        if spec.calls then
            for _, call in ipairs(spec.calls) do
                entry[call[1]](entry, table.unpack(call, 2))
            end
        end
        content.add(entry)
    end
end

register_body_parts(require("mutation_body_parts.head_and_eyes"))
register_body_parts(require("mutation_body_parts.mouths_and_torso"))
register_body_parts(require("mutation_body_parts.arms_and_wings"))
register_body_parts(require("mutation_body_parts.hands_and_vines"))
register_body_parts(require("mutation_body_parts.legs_and_tentacles"))
register_body_parts(require("mutation_body_parts.feet_and_tails"))
register_body_parts(require("mutation_body_parts.special_limbs"))
