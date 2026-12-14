local ccb = require("ccb")
local content = ccb.content

local function add_scent_types(entries)
    for _, spec in ipairs(entries) do
        local fields = {}
        for key, value in pairs(spec) do
            if key ~= "calls" then
                fields[key] = value
            end
        end
        local entry = content.ScentType(fields)
        if spec.calls then
            for _, call in ipairs(spec.calls) do
                entry[call[1]](entry, table.unpack(call, 2))
            end
        end
        content.add(entry)
    end
end

add_scent_types {
    {
        id = "sc_sugar",
        calls = {
            { "receptive_species", "MAMMAL" },
            { "receptive_species", "INSECT" },
            { "receptive_species", "FUNGUS" },
            { "receptive_species", "MARSHMALLOW" },
            { "receptive_species", "GUMMY" },
            { "receptive_species", "CRACKER" },
            { "receptive_species", "COOKIE" },
            { "receptive_species", "CHEWGUM" },
        },
    },
}
