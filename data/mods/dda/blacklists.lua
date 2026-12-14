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
        local entry = content.Blacklist(opts)
        if spec.calls then
            for _, call in ipairs(spec.calls) do
                entry[call[1]](entry, table.unpack(call, 2))
            end
        end
        content.add(entry)
    end
end

register_entries {
    -- Native monster blacklists
    {
        kind = "monster",
        whitelist = false,
    },
    -- Native charge-removal blacklists
    {
        kind = "charge_removal",
        whitelist = false,
        calls = { { "entry", "hinge" } },
    },
    -- Native temperature-removal blacklists
    {
        kind = "temperature_removal",
        whitelist = false,
        calls = {
            { "entry", "napkin" },
            { "entry", "cardboard" },
            { "entry", "adhesive_bandages" },
            { "entry", "alcohol_wipes" },
            { "entry", "bandages" },
            { "entry", "bandages_makeshift" },
            { "entry", "bandages_makeshift_bleached" },
            { "entry", "bandages_makeshift_boiled" },
            { "entry", "cotton_ball" },
            { "entry", "disinrag" },
            { "entry", "disincotton_ball" },
            { "entry", "medical_gauze" },
            { "entry", "ammonia_liquid" },
            { "entry", "chem_sulphur" },
            { "entry", "insecticide" },
            { "entry", "wax" },
            { "entry", "bifocal_contacts_weekly" },
            { "entry", "bifocal_transition_contacts_weekly" },
            { "entry", "butternut" },
            { "entry", "bone_demihuman" },
            { "entry", "bone_human" },
            { "entry", "bone_tainted" },
            { "entry", "large_bone" },
            { "entry", "chem_peptone_broth" },
            { "entry", "chem_agar" },
            { "entry", "chem_acrylamide" },
            { "entry", "chem_citric_acid" },
            { "entry", "bone" },
            { "entry", "meal_bone" },
            { "entry", "melatonin_tablet" },
            { "entry", "adderall" },
            { "entry", "antibiotics" },
            { "entry", "antifungal" },
            { "entry", "antiparasitic" },
            { "entry", "aspirin" },
            { "entry", "ibuprofen" },
            { "entry", "naproxen" },
            { "entry", "acetaminophen" },
            { "entry", "metaprolol" },
            { "entry", "bfipowder" },
            { "entry", "caffeine" },
            { "entry", "cig" },
            { "entry", "cigar" },
            { "entry", "codeine" },
            { "entry", "coke" },
            { "entry", "crack" },
            { "entry", "diazepam" },
            { "entry", "handrolled_cig" },
            { "entry", "heroin" },
            { "entry", "iodine" },
            { "entry", "joint" },
            { "entry", "lsd" },
            { "entry", "meth" },
            { "entry", "pure_meth" },
            { "entry", "morphine" },
            { "entry", "antihistamine" },
            { "entry", "oxycodone" },
            { "entry", "pills_sleep" },
            { "entry", "poppy_pain" },
            { "entry", "poppy_sleep" },
            { "entry", "prozac" },
            { "entry", "prussian_blue" },
            { "entry", "quikclot" },
            { "entry", "thorazine" },
            { "entry", "tobacco" },
            { "entry", "tramadol" },
            { "entry", "vitamins" },
            { "entry", "calcium_tablet" },
            { "entry", "bonemeal_tablet" },
            { "entry", "flavored_bonemeal_tablet" },
            { "entry", "vitc_tablet" },
            { "entry", "gummy_vitamins" },
            { "entry", "homeopathic_pills" },
            { "entry", "inj_iron" },
            { "entry", "weed" },
            { "entry", "xanax" },
            { "entry", "weak_antibiotic" },
            { "entry", "tums" },
            { "entry", "panacea" },
            { "entry", "strong_antibiotic" },
        },
    },
}
