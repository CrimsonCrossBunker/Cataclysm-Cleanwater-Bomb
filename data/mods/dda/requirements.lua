local content = require("ccb").content

local function merge_requirements(entries)
    for _, spec in ipairs(entries) do
        local opts = {}
        for k, v in pairs(spec) do
            if k ~= "calls" then
                opts[k] = v
            end
        end
        local entry = content.Requirement(opts)
        if spec.calls then
            for _, call in ipairs(spec.calls) do
                entry[call[1]](entry, table.unpack(call, 2))
            end
        end
        content.merge_requirement(entry)
    end
end

merge_requirements(require("requirements.ammo_and_chemistry"))
merge_requirements(require("requirements.cooking_ingredients"))
merge_requirements(require("requirements.cooking_prepared"))
merge_requirements(require("requirements.cooking_tools_and_materials"))
merge_requirements(require("requirements.materials_and_melee"))
merge_requirements(require("requirements.melee_and_ranged"))
merge_requirements(require("requirements.tailoring"))
