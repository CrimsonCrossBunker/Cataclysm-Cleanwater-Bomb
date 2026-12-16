local content = require("ccb").content

local function register_disassemblies(entries)
    for _, spec in ipairs(entries) do
        local opts = {}
        if spec.options then
            for k, v in pairs(spec.options) do
                opts[k] = v
            end
        end
        opts.id = "uncraft_" .. spec[1]
        opts.result = spec[1]
        opts.uncraft = true
        opts.reversible = true
        opts.autolearn = false
        opts.duration_moves = spec[2]
        opts.activity_level = spec[3]
        local entry = content.Recipe(opts)
        if spec.calls then
            for _, call in ipairs(spec.calls) do
                entry[call[1]](entry, table.unpack(call, 2))
            end
        end
        content.add(entry)
    end
end

register_disassemblies(require("disassembly.deconstruction.apparel_and_containers"))
register_disassemblies(require("disassembly.deconstruction.tools_and_electronics"))
register_disassemblies(require("disassembly.deconstruction.weapons_and_gear"))
register_disassemblies(require("disassembly.deconstruction.household_and_furniture"))
register_disassemblies(require("disassembly.deconstruction.materials_and_vehicles"))
register_disassemblies(require("disassembly.deconstruction.misc_components"))
