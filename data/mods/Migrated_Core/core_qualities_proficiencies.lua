local ccb = require("ccb")
local content = ccb.content

-- Native tool-quality definitions
local function replace_tool_qualities(entries)
    for _, spec in ipairs(entries) do
        local definition = content.ToolQuality {
            id = spec[1],
            name = spec[2],
        }
        if spec[3] then
            for _, usage in ipairs(spec[3]) do
                definition:usage(usage[1], usage[2])
            end
        end
        content.replace(definition)
    end
end

replace_tool_qualities {
    { "CUT", "cutting", { { 1, "salvage" }, { 1, "inscribe" } } },
    { "GRASS_CUT", "grass cutting" },
    { "CUT_FINE", "fine cutting", { { 1, "salvage" }, { 1, "inscribe" } } },
    { "GLARE", "glare protection" },
    { "SHEAR", "shearing" },
    { "CHURN", "churn" },
    { "LEATHER_AWL", "awl" },
    { "SEW_CURVED", "curved needle" },
    { "ANESTHESIA", "anesthesia" },
    { "FISHING_ROD", "fishing", { { 1, "FISH_ROD" } } },
    { "FISH_TRAP", "fish trapping", { { 1, "FISH_TRAP" } } },
    { "TREE_TAP", "tree tapping" },
    { "SMOOTH", "smoothing" },
    { "WELD", "welding" },
    { "HACK", "hacking" },
    { "HAMMER", "hammering" },
    { "HAMMER_FINE", "fine hammering" },
    { "HAMMER_SOFT", "soft hammering" },
    { "SAW_W", "wood sawing", { { 2, "LUMBER" }, { 2, "saw_stock" } } },
    { "SAW_M", "metal sawing", { { 2, "HACKSAW" }, { 2, "saw_barrel" } } },
    { "SAW_M_FINE", "fine metal sawing" },
    { "COOK", "food cooking" },
    { "HOTPLATE", "hotplate" },
    { "BOIL", "boiling" },
    { "CONTAIN", "containing" },
    { "CHEM", "chemical making" },
    { "SIEVE", "sieving" },
    { "WINNOW", "winnowing" },
    { "STRAIN", "straining" },
    { "SMOKE_PIPE", "smoking" },
    { "DISTILL", "distilling" },
    { "AXE", "tree cutting", { { 1, "CHOP_TREE" }, { 1, "CHOP_LOGS" }, { 2, "LUMBER" } } },
    { "DIG", "digging", { { 1, "MAKEMOUND" }, { 1, "DIG" }, { 1, "FILL_PIT" }, { 1, "DIG_CHANNEL" }, { 2, "CLEAR_RUBBLE" } } },
    { "WRENCH", "bolt turning" },
    { "WRENCH_FINE", "fine bolt turning" },
    { "SCREW", "screw driving", { { 1, "REMOVE_ALL_MODS" } } },
    { "SCREW_FINE", "fine screw driving" },
    { "BUTCHER", "butchering" },
    { "DRILL", "drilling" },
    { "DRILL_ROCK", "rock drilling" },
    { "PRY", "prying" },
    { "PRYING_NAIL", "nail prying" },
    { "PUNCH", "punch" },
    { "WRITE", "pencil" },
    { "LIFT", "lifting" },
    { "JACK", "jacking" },
    { "SELF_JACK", "self jacking" },
    { "HOSE", "siphoning", { { 1, "SIPHON" } } },
    { "CHISEL", "chiseling" },
    { "CHISEL_WOOD", "wood chiseling" },
    { "SEW", "sewing" },
    { "KNIT", "knitting" },
    { "PULL", "bullet pulling" },
    { "ANVIL", "anvil" },
    { "ANALYSIS", "analysis" },
    { "CONCENTRATE", "concentration" },
    { "SEPARATE", "separation" },
    { "FINE_DISTILL", "fine distillation" },
    { "CHROMATOGRAPHY", "chromatography" },
    { "LUTHIER", "luthier" },
    { "SNOW_MAKING", "snow making" },
    { "GRIND", "grinding" },
    { "FINE_GRIND", "fine grinding" },
    { "REAM", "reaming" },
    { "FILE", "filing" },
    { "VISE", "clamping" },
    { "PRESSURIZATION", "pressurizing" },
    { "LOCKPICK", "lockpicking", { { 1, "PICK_LOCK" } } },
    { "EXTRACT", "extraction" },
    { "FILTER", "filtration" },
    { "SUSPENDING", "suspending" },
    { "ROPE", "rope" },
    { "SURFACE", "clean surface" },
    { "WHEEL_FAST", "wheel fastening" },
    { "JUMPSTART", "jump starting" },
    { "FABRIC_CUT", "fabric cutting", { { 1, "salvage" }, { 1, "inscribe" } } },
    { "OVEN", "oven cooking" },
    { "GUN", "firearm practice" },
    { "RIFLE", "rifle practice" },
    { "SHOTGUN", "shotgun practice" },
    { "SMG", "submachine gun practice" },
    { "PISTOL", "pistol practice" },
    { "CUT_GLASS", "glass cutting" },
    { "MOP", "mopping" },
    { "BLOW_HOT_AIR", "hot air blowing" },
    { "THREAD_CUT", "thread cutting" },
    { "THREAD_TAP", "thread tapping" },
    { "STRIKING_SURFACE", "striking surface" },
    { "TEMPER", "tempering" },
}

-- Native damage-info presentation order
local function replace_damage_info_orders(entries)
    for _, spec in ipairs(entries) do
        local definition = content.DamageInfoOrder {
            id = spec.id,
            display = spec.display,
            verb = spec.verb,
        }
        for _, sec in ipairs(spec.sections) do
            definition:section(sec[1], sec[2], sec[3])
        end
        content.replace(definition)
    end
end

replace_damage_info_orders {
    { id = "bash", display = "detailed", verb = "bashing", sections = { { "bionic", 100, true }, { "protection", 100, true }, { "pet_protection", 100, true }, { "melee", 100, true }, { "ablative", 100, true } } },
    { id = "cut", display = "detailed", verb = "cutting", sections = { { "bionic", 200, true }, { "protection", 200, true }, { "pet_protection", 200, true }, { "melee", 200, true }, { "ablative", 200, true } } },
    { id = "stab", display = "detailed", verb = "piercing", sections = { { "bionic", 300, true }, { "protection", 400, true }, { "pet_protection", 400, false }, { "melee", 300, true }, { "ablative", 400, true } } },
    { id = "bullet", display = "detailed", verb = "shooting", sections = { { "bionic", 400, true }, { "protection", 300, true }, { "pet_protection", 300, true }, { "melee", 400, false }, { "ablative", 300, true } } },
    { id = "acid", display = "basic", verb = "corroding", sections = { { "bionic", 500, true }, { "protection", 800, true }, { "pet_protection", 500, true }, { "melee", 500, false }, { "ablative", 500, false } } },
    { id = "electric", display = "detailed", verb = "shocking", sections = { { "bionic", 600, true }, { "protection", 700, true }, { "pet_protection", 700, false }, { "melee", 600, false }, { "ablative", 600, false } } },
    { id = "heat", display = "basic", verb = "burning", sections = { { "bionic", 700, true }, { "protection", 900, true }, { "pet_protection", 600, true }, { "melee", 700, false }, { "ablative", 700, false } } },
    { id = "cold", display = "detailed", verb = "freezing", sections = { { "bionic", 800, true }, { "protection", 500, true }, { "pet_protection", 800, false }, { "melee", 800, false }, { "ablative", 800, false } } },
    { id = "biological", display = "detailed", sections = { { "bionic", 900, true }, { "protection", 600, true }, { "pet_protection", 900, false }, { "melee", 900, false }, { "ablative", 900, false } } },
    { id = "pure", display = "none", sections = { { "bionic", 999999, false }, { "protection", 999999, false }, { "pet_protection", 999999, false }, { "melee", 999999, false }, { "ablative", 999999, false } } },
}

-- Native proficiency categories
local function replace_proficiency_categories(entries)
    for _, spec in ipairs(entries) do
        content.replace(content.ProficiencyCategory {
            id = spec[1],
            name = spec[2],
            description = spec[3],
        })
    end
end

replace_proficiency_categories {
    { "prof_weakpoint", "Weakpoint", "Proficiencies that help target weak points on specific creatures." },
    { "prof_combat", "Weapons Proficiencies", "Proficiencies for various weapons." },
    { "prof_chem", "Applied Science", "Proficiencies for scientific understanding and working with certain chemicals and substances." },
    { "prof_food", "Food Handling", "Proficiencies for cooking and food preparation, as well as experience with food handling tools." },
    { "prof_butchering", "Butchering", "Proficiencies for carving and proper dressing of meat and skin of animals." },
    { "prof_electronic", "Electronics", "Proficiencies for building and maintaining electronics and powered devices." },
    { "prof_gunmaking", "Projectile Weaponry", "Proficiencies for creating and modifying projectile weapons." },
    { "prof_firstaid", "Health Care", "Proficiencies for treating injuries and general health care knowledge." },
    { "prof_mechanic", "Mechanics", "Proficiencies for building and maintaining vehicles, engines, and similar equipment." },
    { "prof_smithing", "Metalworking", "Proficiencies for welding, casting and shaping metal." },
    { "prof_woodworking", "Woodworking", "Proficiencies for creating and modifying wood-based crafts." },
    { "prof_devices", "Device Manipulation", "Proficiencies for lockpicking, cracking safes, and general tinkering." },
    { "prof_survival", "Wilderness", "Proficiencies for surviving out in the wild." },
    { "prof_archery", "Archery", "Proficiencies for all things bow and arrows.  Includes knowledge and experience of making and modifying bows, as well as archery form and posture." },
    { "prof_misc_craft", "Miscellaneous Crafts", "Proficiencies for various domain-specific crafts." },
    { "prof_tailoring", "Fabrics and Tailoring", "Proficiencies for sewing, binding and mending fabrics and clothing materials." },
    { "prof_vehicles", "Vehicles", "Proficiencies for driving, piloting, and general vehicle operations." },
    { "prof_athletics", "Athletics", "Proficiencies for various athletic activities." },
}
