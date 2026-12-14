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
        id = "avatar_changeling_kills", event_transformation = "avatar_species_kills",
        calls = { { "where_equals", "species", "species_id", "CHANGELING" } },
    },
    {
        entry_type = "EventStatistic",
        id = "num_avatar_changeling_kills",
        statistic_type = "count",
        event_transformation = "avatar_changeling_kills",
        description = "changeling killed",
        description_plural = "changelings killed",
    },
    {
        entry_type = "EventTransformation",
        id = "avatar_vampire_kills", event_transformation = "avatar_species_kills",
        calls = { { "where_equals", "species", "species_id", "VAMPIRE" } },
    },
    {
        entry_type = "EventStatistic",
        id = "num_avatar_vampire_kills",
        statistic_type = "count",
        event_transformation = "avatar_vampire_kills",
        description = "vampire killed",
        description_plural = "vampires killed",
    },
    {
        entry_type = "EventTransformation",
        id = "avatar_gains_deduction_level_1", event_type = "gains_skill_level",
        calls = {
            { "where_statistic", "character", "avatar_id" },
            { "where_equals", "skill", "skill_id", "deduction" },
            { "where_equals", "new_level", "int", "1" },
            { "drop", "character" },
            { "drop", "skill" },
            { "drop", "new_level" },
        },
    },
    {
        entry_type = "EventStatistic",
        id = "num_gains_deduction_level_1",
        statistic_type = "count",
        event_transformation = "avatar_gains_deduction_level_1",
        description = "Investigation skill level 1 gained",
        description_plural = "Investigation skill level 1 gained",
    },
    {
        entry_type = "EventTransformation",
        id = "avatar_gains_deduction_level_5", event_type = "gains_skill_level",
        calls = {
            { "where_statistic", "character", "avatar_id" },
            { "where_equals", "skill", "skill_id", "deduction" },
            { "where_equals", "new_level", "int", "5" },
            { "drop", "character" },
            { "drop", "skill" },
            { "drop", "new_level" },
        },
    },
    {
        entry_type = "EventStatistic",
        id = "num_gains_deduction_level_5",
        statistic_type = "count",
        event_transformation = "avatar_gains_deduction_level_5",
        description = "Investigation skill level 5 gained",
        description_plural = "Investigation skill level 5 gained",
    },
    {
        entry_type = "EventTransformation",
        id = "avatar_gains_deduction_level_10", event_type = "gains_skill_level",
        calls = {
            { "where_statistic", "character", "avatar_id" },
            { "where_equals", "skill", "skill_id", "deduction" },
            { "where_equals", "new_level", "int", "10" },
            { "drop", "character" },
            { "drop", "skill" },
            { "drop", "new_level" },
        },
    },
    {
        entry_type = "EventStatistic",
        id = "num_gains_deduction_level_10",
        statistic_type = "count",
        event_transformation = "avatar_gains_deduction_level_10",
        description = "Investigation skill level 10 gained",
        description_plural = "Investigation skill level 10 gained",
    },
}
