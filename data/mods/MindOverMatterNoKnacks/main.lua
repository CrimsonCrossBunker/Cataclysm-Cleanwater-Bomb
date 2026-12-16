require("item_blacklists")

local ccb = require("ccb")
local content = ccb.content

local function add_blacklists(entries)
    for _, spec in ipairs(entries) do
        local fields = {}
        for key, value in pairs(spec) do
            if key ~= "calls" then
                fields[key] = value
            end
        end
        local entry = content.Blacklist(fields)
        if spec.calls then
            for _, call in ipairs(spec.calls) do
                entry[call[1]](entry, table.unpack(call, 2))
            end
        end
        content.add(entry)
    end
end

add_blacklists {
    -- Extremely powerful human psions are blacklisted.  Tier 2 are not--ferals can use their ferality to get more powerful than the player can
    {
        kind = "monster",
        whitelist = false,
        calls = {
            { "entry", "mon_feral_scientist_psychic" },
            { "entry", "mon_feral_security_psychic" },
            { "entry", "mon_mutant_biokinetic_alpha" },
            { "entry", "mon_transcendant_alpha_psion" },
            { "entry", "mon_feral_human_bio3" },
            { "entry", "mon_feral_human_clair3" },
            { "entry", "mon_feral_human_electrokin3" },
            { "entry", "mon_feral_human_photokin3" },
            { "entry", "mon_feral_human_pyrokin3" },
            { "entry", "mon_feral_human_telekin3" },
            { "entry", "mon_feral_human_teep3" },
            { "entry", "mon_feral_human_porter" },
            { "entry", "mon_feral_human_porter2" },
            { "entry", "mon_feral_human_porter3" },
            { "entry", "mon_feral_human_vita3" },
        },
    },
}

require("attribute_scaling")
require("scenario_filters")
require("blacklists")
require("jmath")
