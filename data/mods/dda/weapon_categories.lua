local ccb = require("ccb")
local content = ccb.content

local function register_entries(entries)
    for _, spec in ipairs(entries) do
        local opts = {}
        for k, v in pairs(spec) do
            if k ~= "calls" then
                opts[k] = v
            end
        end
        local entry = content.WeaponCategory(opts)
        if spec.calls then
            for _, call in ipairs(spec.calls) do
                entry[call[1]](entry, table.unpack(call, 2))
            end
        end
        content.add(entry)
    end
end

register_entries {
    -- Native weapon categories
    {
        id = "AUTOMATIC_RIFLES",
        name = ccb.content.text("AUTOMATIC RIFLES"),
        calls = {
            { "proficiency", "prof_auto_rifles_familiar" },
            { "proficiency", "prof_auto_rifles_pro" },
            { "proficiency", "prof_auto_rifles_master" },
        },
    },
    {
        id = "AUTOMATIC_PISTOLS",
        name = ccb.content.text("AUTOMATIC PISTOLS"),
        calls = {
            { "proficiency", "prof_auto_pistols_familiar" },
            { "proficiency", "prof_auto_pistols_pro" },
            { "proficiency", "prof_auto_pistols_master" },
        },
    },
    {
        id = "KNIVES",
        name = ccb.content.text("KNIVES"),
        calls = {
            { "proficiency", "prof_knives_familiar" },
            { "proficiency", "prof_knives_pro" },
            { "proficiency", "prof_knives_master" },
        },
    },
    {
        id = "BATONS",
        name = ccb.content.text("BATONS"),
        calls = {
            { "proficiency", "prof_batons_familiar" },
            { "proficiency", "prof_batons_pro" },
            { "proficiency", "prof_batons_master" },
        },
    },
    {
        id = "FLAILS",
        name = ccb.content.text("FLAILS"),
        calls = {
            { "proficiency", "prof_flails_familiar" },
            { "proficiency", "prof_flails_pro" },
            { "proficiency", "prof_flails_master" },
        },
    },
    {
        id = "MACES",
        name = ccb.content.text("MACES"),
        calls = {
            { "proficiency", "prof_maces_familiar" },
            { "proficiency", "prof_maces_pro" },
            { "proficiency", "prof_maces_master" },
        },
    },
    {
        id = "MEDIUM_SWORDS",
        name = ccb.content.text("MEDIUM SWORDS"),
        calls = {
            { "proficiency", "prof_medium_swords_familiar" },
            { "proficiency", "prof_medium_swords_pro" },
            { "proficiency", "prof_medium_swords_master" },
        },
    },
    {
        id = "LONG_SWORDS",
        name = ccb.content.text("LONG SWORDS"),
        calls = {
            { "proficiency", "prof_long_swords_familiar" },
            { "proficiency", "prof_long_swords_pro" },
            { "proficiency", "prof_long_swords_master" },
        },
    },
    {
        id = "SHORT_SWORDS",
        name = ccb.content.text("SHORT SWORDS"),
        calls = {
            { "proficiency", "prof_short_swords_familiar" },
            { "proficiency", "prof_short_swords_pro" },
            { "proficiency", "prof_short_swords_master" },
        },
    },
    {
        id = "QUARTERSTAVES",
        name = ccb.content.text("QUARTERSTAVES"),
        calls = {
            { "proficiency", "prof_quarterstaves_familiar" },
            { "proficiency", "prof_quarterstaves_pro" },
            { "proficiency", "prof_quarterstaves_master" },
        },
    },
    {
        id = "CLAWS",
        name = ccb.content.text("CLAWS"),
        calls = {
            { "proficiency", "prof_claws_familiar" },
            { "proficiency", "prof_claws_pro" },
            { "proficiency", "prof_claws_master" },
        },
    },
    {
        id = "SHIVS",
        name = ccb.content.text("SHIVS"),
        calls = {
            { "proficiency", "prof_shivs_familiar" },
            { "proficiency", "prof_shivs_pro" },
            { "proficiency", "prof_shivs_master" },
        },
    },
    {
        id = "HOOKING_WEAPONRY",
        name = ccb.content.text("HOOKING WEAPONRY"),
        calls = {
            { "proficiency", "prof_hooking_familiar" },
            { "proficiency", "prof_hooking_pro" },
            { "proficiency", "prof_hooking_master" },
        },
    },
    {
        id = "SPEARS",
        name = ccb.content.text("SPEARS"),
        calls = {
            { "proficiency", "prof_spears_familiar" },
            { "proficiency", "prof_spears_pro" },
            { "proficiency", "prof_spears_master" },
        },
    },
    {
        id = "UNARMED",
        name = ccb.content.text("UNARMED"),
        calls = {
            { "proficiency", "prof_unarmed_familiar" },
            { "proficiency", "prof_unarmed_pro" },
            { "proficiency", "prof_unarmed_master" },
        },
    },
    {
        id = "POLEARMS",
        name = ccb.content.text("POLEARMS"),
        calls = {
            { "proficiency", "prof_polearms_familiar" },
            { "proficiency", "prof_polearms_pro" },
            { "proficiency", "prof_polearms_master" },
        },
    },
    {
        id = "FENCING_WEAPONRY",
        name = ccb.content.text("FENCING WEAPONRY"),
        calls = {
            { "proficiency", "prof_fencing_weapons_familiar" },
            { "proficiency", "prof_fencing_weapons_pro" },
            { "proficiency", "prof_fencing_weapons_master" },
        },
    },
    {
        id = "LONG_THRUSTING_SWORDS",
        name = ccb.content.text("LONG THRUSTING SWORDS"),
        calls = {
            { "proficiency", "prof_thrusting_swords_familiar" },
            { "proficiency", "prof_thrusting_swords_pro" },
            { "proficiency", "prof_thrusting_swords_master" },
        },
    },
    {
        id = "BIONIC_WEAPONRY",
        name = ccb.content.text("BIONIC WEAPONRY"),
        calls = {
            { "proficiency", "prof_bionics_familiar" },
            { "proficiency", "prof_bionics_pro" },
            { "proficiency", "prof_bionics_master" },
        },
    },
    {
        id = "BIONIC_SWORDS",
        name = ccb.content.text("BIONIC SWORDS"),
        calls = {
            { "proficiency", "prof_bionic_swords_familiar" },
            { "proficiency", "prof_bionic_swords_pro" },
            { "proficiency", "prof_bionic_swords_master" },
        },
    },
    {
        id = "GREAT_SWORDS",
        name = ccb.content.text("GREAT SWORDS"),
        calls = {
            { "proficiency", "prof_great_swords_familiar" },
            { "proficiency", "prof_great_swords_pro" },
            { "proficiency", "prof_great_swords_master" },
        },
    },
    {
        id = "GREAT_HAMMERS",
        name = ccb.content.text("GREAT HAMMERS"),
        calls = {
            { "proficiency", "prof_great_hammers_familiar" },
            { "proficiency", "prof_great_hammers_pro" },
            { "proficiency", "prof_great_hammers_master" },
        },
    },
    {
        id = "GREAT_AXES",
        name = ccb.content.text("GREAT AXES"),
        calls = {
            { "proficiency", "prof_great_axes_familiar" },
            { "proficiency", "prof_great_axes_pro" },
            { "proficiency", "prof_great_axes_master" },
        },
    },
    {
        id = "HAND_AXES",
        name = ccb.content.text("HAND AXES"),
        calls = {
            { "proficiency", "prof_hand_axes_familiar" },
            { "proficiency", "prof_hand_axes_pro" },
            { "proficiency", "prof_hand_axes_master" },
        },
    },
    {
        id = "WHIPS",
        name = ccb.content.text("WHIPS"),
        calls = {
            { "proficiency", "prof_whips_familiar" },
            { "proficiency", "prof_whips_pro" },
            { "proficiency", "prof_whips_master" },
        },
    },
}
