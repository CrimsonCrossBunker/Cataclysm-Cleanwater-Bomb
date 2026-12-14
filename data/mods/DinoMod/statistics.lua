local ccb = require("ccb")
local content = ccb.content

local function register_entries(entries)
    for _, spec in ipairs(entries) do
        local fields = {}
        for key, value in pairs(spec) do
            if key ~= "entry_type" and key ~= "calls" then
                fields[key] = value
            end
        end
        local entry = content[spec.entry_type](fields)
        if spec.calls then
            for _, call in ipairs(spec.calls) do
                entry[call[1]](entry, table.unpack(call, 2))
            end
        end
        content.add(entry)
    end
end

register_entries {
    {
        entry_type = "EventTransformation",
        id = "avatar_dino_kills", event_transformation = "avatar_species_kills",
        calls = { { "where_equals", "species", "species_id", "DINOSAUR" } },
    },
    {
        entry_type = "EventStatistic",
        id = "num_avatar_dino_kills",
        statistic_type = "count",
        event_transformation = "avatar_dino_kills",
        description = "dino killed",
        description_plural = "dinos killed",
    },
}
