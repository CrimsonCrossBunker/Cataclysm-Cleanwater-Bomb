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
        id = "avatar_moxie_kills", event_transformation = "avatar_species_kills",
        calls = { { "where_equals", "species", "species_id", "MOXIE" } },
    },
    {
        entry_type = "EventTransformation",
        id = "avatar_enters_crashed_ship", event_transformation = "avatar_enters_oter_type",
        calls = {
            { "where_any", "oter_type_id", "oter_type_str_id", { "afs_crashed_cargo_shuttle", "afs_crashed_cargo_shuttle_wraitheon" } },
        },
    },
    {
        entry_type = "EventStatistic",
        id = "num_avatar_enters_crashed_ship",
        statistic_type = "count",
        event_transformation = "avatar_enters_crashed_ship",
        description = "crashed ship visited",
        description_plural = "crashed ships visited",
    },
    {
        entry_type = "EventTransformation",
        id = "avatar_enters_ruins", event_transformation = "avatar_enters_oter_type",
        calls = {
            { "where_any", "oter_type_id", "oter_type_str_id", { "afs_formless_ruins_dynamic", "afs_formless_ruins_aeolian", "afs_formless_ruins_industrial", "afs_formless_ruins_pipe" } },
        },
    },
    {
        entry_type = "EventStatistic",
        id = "num_avatar_enters_ruins",
        statistic_type = "count",
        event_transformation = "avatar_enters_ruins",
        description = "ruin visited",
        description_plural = "ruins visited",
    },
    {
        entry_type = "EventTransformation",
        id = "avatar_wields_archeotech_gun", event_transformation = "avatar_wields_item",
        calls = {
            { "where_any", "itype", "itype_id", { "afs_archeotech_laspistol", "afs_electro_anomaly_rifle" } },
            { "drop", "itype" },
        },
    },
    {
        entry_type = "EventStatistic",
        id = "num_avatar_wields_archeotech_gun",
        statistic_type = "count",
        event_transformation = "avatar_wields_archeotech_gun",
    },
    {
        entry_type = "EventTransformation",
        id = "avatar_kills_independent_merc", event_type = "character_kills_character",
        calls = {
            { "where_statistic", "killer", "avatar_id" },
            { "where_any", "victim_class", "string", { "NC_AFS_SOLO", "cryo_hacker" } },
            { "drop", "killer" },
            { "drop", "victim_class" },
        },
    },
    {
        entry_type = "EventStatistic",
        id = "num_avatar_independent_merc_kills",
        statistic_type = "count",
        event_transformation = "avatar_kills_independent_merc",
        description = "independent contractor killed",
        description_plural = "independent contractors killed",
    },
    {
        entry_type = "EventTransformation",
        id = "avatar_kills_uica_soldier", event_type = "character_kills_character",
        calls = {
            { "where_statistic", "killer", "avatar_id" },
            { "where_any", "victim_class", "string", { "augustmoon_security", "uica_ground_officer", "uica_ground_soldier" } },
            { "drop", "killer" },
            { "drop", "victim_class" },
        },
    },
    {
        entry_type = "EventStatistic",
        id = "num_avatar_uica_soldier_kills",
        statistic_type = "count",
        event_transformation = "avatar_kills_uica_soldier",
        description = "dead cop",
        description_plural = "dead cops",
    },
    {
        entry_type = "EventStatistic",
        id = "avatar_max_damage",
        statistic_type = "maximum",
        event_transformation = "avatar_takes_damage",
        field = "damage",
        description = "maximum damage taken in a single instant.",
        description_plural = "maximum damage taken in a single instant.",
    },
    {
        entry_type = "EventTransformation",
        id = "avatar_wields_plasma_gun", event_transformation = "avatar_wields_item",
        calls = {
            { "where_any", "itype", "itype_id", { "afs_magnadrive_230k", "afs_pam-41", "afs_plasma_torch_gun", "afs_makeshift_fusion_gun" } },
            { "drop", "itype" },
        },
    },
    {
        entry_type = "EventStatistic",
        id = "num_avatar_wields_plasma_gun",
        statistic_type = "count",
        event_transformation = "avatar_wields_plasma_gun",
    },
    {
        entry_type = "EventTransformation",
        id = "avatar_wields_prediscontinuity_weapon", event_transformation = "avatar_wields_item",
        calls = {
            { "where_equals", "itype", "itype_id", "crowbar" },
            { "drop", "itype" },
        },
    },
    {
        entry_type = "EventStatistic",
        id = "num_avatar_moxie_kills",
        statistic_type = "count",
        event_transformation = "avatar_moxie_kills",
        description = "moxie killed",
        description_plural = "moxies killed",
    },
    {
        entry_type = "EventTransformation",
        id = "avatar_uplift_kills", event_transformation = "avatar_species_kills",
        calls = { { "where_equals", "species", "species_id", "UPLIFT" } },
    },
    {
        entry_type = "EventStatistic",
        id = "num_avatar_uplift_kills",
        statistic_type = "count",
        event_transformation = "avatar_uplift_kills",
        description = "uplift killed",
        description_plural = "uplifts killed",
    },
    {
        entry_type = "EventTransformation",
        id = "avatar_biomachine_kills", event_transformation = "avatar_species_kills",
        calls = { { "where_equals", "species", "species_id", "BIOMACHINE" } },
    },
    {
        entry_type = "EventStatistic",
        id = "num_avatar_biomachine_kills",
        statistic_type = "count",
        event_transformation = "avatar_biomachine_kills",
        description = "biomachine killed",
        description_plural = "biomachines killed",
    },
}
