local ccb = require("ccb")
local content = ccb.content
local parts = require("sub_body_parts")

local function register_sub_body_parts(entries)
    for _, spec in ipairs(entries) do
        if spec.inherit_from then
            local opts = {}
            for k, v in pairs(spec) do
                if k ~= "inherit_from" then
                    opts[k] = v
                end
            end
            parts.inherit(spec.inherit_from, opts)
        elseif spec.template then
            local opts = {}
            for k, v in pairs(spec) do
                if k ~= "template" then
                    opts[k] = v
                end
            end
            parts.template(opts)
        else
            content.add(content.SubBodyPart(spec))
        end
    end
end

register_sub_body_parts(require("mutation_sub_body_parts.heads_eyes_and_muzzles"))
register_sub_body_parts(require("mutation_sub_body_parts.beaks_mouths_and_torso"))
register_sub_body_parts(require("mutation_sub_body_parts.arms_and_wings"))
register_sub_body_parts(require("mutation_sub_body_parts.hands_and_paws"))
register_sub_body_parts(require("mutation_sub_body_parts.legs_feet_and_tails"))
