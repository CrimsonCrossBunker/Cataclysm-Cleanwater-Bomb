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
        id = "avatar_levels_spell", event_type = "player_levels_spell",
        calls = {
            { "where_statistic", "character", "avatar_id" },
            { "drop", "character" },
        },
    },
    {
        entry_type = "EventTransformation",
        id = "avatar_learns_spell", event_type = "character_learns_spell",
        calls = {
            { "where_statistic", "character", "avatar_id" },
            { "drop", "character" },
        },
    },
    {
        entry_type = "EventStatistic",
        id = "num_spells_learned",
        statistic_type = "count",
        event_transformation = "avatar_learns_spell",
        description = "spell learned",
        description_plural = "spells learned",
    },
    {
        entry_type = "EventTransformation",
        id = "avatar_forgets_spell", event_type = "character_forgets_spell",
        calls = {
            { "where_statistic", "character", "avatar_id" },
            { "drop", "character" },
        },
    },
    {
        entry_type = "EventStatistic",
        id = "num_spells_forgotten",
        statistic_type = "count",
        event_transformation = "avatar_forgets_spell",
        description = "spell forgotten",
        description_plural = "spells forgotten",
    },
    {
        entry_type = "EventStatistic",
        id = "avatar_max_spell_level",
        statistic_type = "maximum",
        event_transformation = "avatar_levels_spell",
        field = "new_level",
        description = "maximum spell level earned",
        description_plural = "maximum spell level earned",
    },
}
