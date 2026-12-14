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
        entry_type = "EventStatistic",
        id = "num_gains_metaphysics_level_4",
        statistic_type = "count",
        event_transformation = "avatar_gains_metaphysics_level_4",
        description = "Metaphysics skill level 4 gained",
        description_plural = "Metaphysics skill level 4 gained",
    },
    {
        entry_type = "EventTransformation",
        id = "avatar_gains_metaphysics_level_4", event_type = "gains_skill_level",
        calls = {
            { "where_statistic", "character", "avatar_id" },
            { "where_equals", "skill", "skill_id", "metaphysics" },
            { "where_equals", "new_level", "int", "4" },
            { "drop", "character" },
            { "drop", "skill" },
            { "drop", "new_level" },
        },
    },
    {
        entry_type = "EventStatistic",
        id = "num_gains_metaphysics_level_7",
        statistic_type = "count",
        event_transformation = "avatar_gains_metaphysics_level_7",
        description = "Metaphysics skill level 7 gained",
        description_plural = "Metaphysics skill level 7 gained",
    },
    {
        entry_type = "EventTransformation",
        id = "avatar_gains_metaphysics_level_7", event_type = "gains_skill_level",
        calls = {
            { "where_statistic", "character", "avatar_id" },
            { "where_equals", "skill", "skill_id", "metaphysics" },
            { "where_equals", "new_level", "int", "7" },
            { "drop", "character" },
            { "drop", "skill" },
            { "drop", "new_level" },
        },
    },
    {
        entry_type = "EventStatistic",
        id = "num_gains_metaphysics_level_10",
        statistic_type = "count",
        event_transformation = "avatar_gains_metaphysics_level_10",
        description = "Metaphysics skill level 10 gained",
        description_plural = "Metaphysics skill level 10 gained",
    },
    {
        entry_type = "EventTransformation",
        id = "avatar_gains_metaphysics_level_10", event_type = "gains_skill_level",
        calls = {
            { "where_statistic", "character", "avatar_id" },
            { "where_equals", "skill", "skill_id", "metaphysics" },
            { "where_equals", "new_level", "int", "10" },
            { "drop", "character" },
            { "drop", "skill" },
            { "drop", "new_level" },
        },
    },
}
