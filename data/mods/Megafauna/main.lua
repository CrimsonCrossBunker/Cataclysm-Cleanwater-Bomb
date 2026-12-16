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
    {
        kind = "monster",
        whitelist = false,
        calls = {
            { "entry", "mon_beaver_mutant_huge" },
            { "entry", "mon_horse" },
            { "entry", "mon_boar_wild_piglet" },
            { "entry", "mon_boar_wild" },
            { "entry", "mon_cow_calf" },
            { "entry", "mon_cow" },
            { "entry", "mon_sheep_lamb" },
            { "entry", "mon_sheep" },
            { "entry", "mon_pig_piglet" },
            { "entry", "mon_pig" },
            { "entry", "mon_goat_kid" },
            { "entry", "mon_goat" },
            { "entry", "mon_cat" },
            { "entry", "mon_cat_longhair" },
            { "entry", "mon_cat_longhair_kitten" },
            { "entry", "mon_cat_maine_coon" },
            { "entry", "mon_cat_maine_coon_kitten" },
            { "entry", "mon_cat_siamese" },
            { "entry", "mon_cat_siamese_kitten" },
            { "entry", "mon_cat_persian" },
            { "entry", "mon_cat_persian_kitten" },
            { "entry", "mon_cat_bengal" },
            { "entry", "mon_cat_bengal_kitten" },
            { "entry", "mon_cat_devon_rex_kitten" },
            { "entry", "mon_cat_sphynx" },
            { "entry", "mon_cat_sphynx_kitten" },
            { "entry", "mon_cat_tabby" },
            { "entry", "mon_cat_tabby_kitten" },
            { "entry", "mon_cat_calico" },
            { "entry", "mon_cat_chonker" },
            { "entry", "mon_cat_chonker_kitten" },
            { "entry", "mon_dog" },
            { "entry", "mon_dog_pup" },
            { "entry", "mon_dog_bull" },
            { "entry", "mon_dog_bull_pup" },
            { "entry", "mon_dog_pitbullmix" },
            { "entry", "mon_dog_pitbullmix_pup" },
            { "entry", "mon_dog_beagle" },
            { "entry", "mon_dog_beagle_pup" },
            { "entry", "mon_dog_bcollie" },
            { "entry", "mon_dog_bcollie_pup" },
            { "entry", "mon_dog_boxer" },
            { "entry", "mon_dog_boxer_pup" },
            { "entry", "mon_dog_chihuahua" },
            { "entry", "mon_dog_chihuahua_pup" },
            { "entry", "mon_dog_dachshund" },
            { "entry", "mon_dog_dachshund_pup" },
            { "entry", "mon_dog_gshepherd" },
            { "entry", "mon_dog_gshepherd_pup" },
            { "entry", "mon_dog_gpyrenees" },
            { "entry", "mon_dog_gpyrenees_pup" },
            { "entry", "mon_dog_rottweiler" },
            { "entry", "mon_dog_rottweiler_pup" },
            { "entry", "mon_dog_auscattle" },
            { "entry", "mon_dog_auscattle_pup" },
            { "entry", "mon_dog_samoyed" },
            { "entry", "mon_dog_samoyed_pup" },
            { "entry", "mon_tiger" },
        },
    },
}

require("craft_recipes")
require("monster_groups")
require("tileset")
