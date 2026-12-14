require("item_migrations")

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
            { "entry", "mon_grouse" },
            { "entry", "mon_grouse_chick" },
            { "entry", "mon_goose_canadian" },
            { "entry", "mon_goose_canadian_chick" },
            { "entry", "mon_pheasant" },
            { "entry", "mon_pheasant_chick" },
            { "entry", "mon_turkey" },
            { "entry", "mon_turkey_chick" },
            { "entry", "mon_cardinal" },
            { "entry", "mon_cardinal_chick" },
            { "entry", "mon_robin" },
            { "entry", "mon_robin_chick" },
            { "entry", "mon_bluejay" },
            { "entry", "mon_bluejay_chick" },
            { "entry", "mon_chickadee" },
            { "entry", "mon_chickadee_chick" },
            { "entry", "mon_waxwing" },
            { "entry", "mon_waxwing_chick" },
            { "entry", "mon_woodpecker" },
            { "entry", "mon_woodpecker_chick" },
            { "entry", "mon_grebe" },
            { "entry", "mon_grebe_chick" },
            { "entry", "mon_hummingbird" },
            { "entry", "mon_hummingbird_chick" },
            { "entry", "mon_coot" },
            { "entry", "mon_coot_chick" },
            { "entry", "mon_cormorant" },
            { "entry", "mon_cormorant_chick" },
            { "entry", "mon_fish_brown_trout" },
            { "entry", "mon_fry_brown_trout" },
            { "entry", "mon_fish_brook_trout" },
            { "entry", "mon_fry_brook_trout" },
            { "entry", "mon_fish_lake_trout" },
            { "entry", "mon_fry_lake_trout" },
            { "entry", "mon_fish_salmon" },
            { "entry", "mon_fry_salmon" },
            { "entry", "mon_fish_kokanee_salmon" },
            { "entry", "mon_fry_kokanee_salmon" },
            { "entry", "mon_fish_whitefish" },
            { "entry", "mon_fry_whitefish" },
            { "entry", "mon_fish_whitefish_round" },
            { "entry", "mon_fry_whitefish_round" },
            { "entry", "mon_fish_sbass" },
            { "entry", "mon_fry_sbass" },
            { "entry", "mon_fish_pbass" },
            { "entry", "mon_fry_pbass" },
            { "entry", "mon_fish_perch" },
            { "entry", "mon_fry_perch" },
            { "entry", "mon_fish_walleye" },
            { "entry", "mon_fry_walleye" },
            { "entry", "mon_fish_sunfish" },
            { "entry", "mon_fry_sunfish" },
            { "entry", "mon_fish_pumpkinseed" },
            { "entry", "mon_fry_pumpkinseed" },
            { "entry", "mon_fish_bluegill" },
            { "entry", "mon_fry_bluegill" },
            { "entry", "mon_fish_redbreast" },
            { "entry", "mon_fry_redbreast" },
            { "entry", "mon_fish_green_sunfish" },
            { "entry", "mon_fry_green_sunfish" },
            { "entry", "mon_fish_rock_bass" },
            { "entry", "mon_fry_rock_bass" },
            { "entry", "mon_fish_calico_bass" },
            { "entry", "mon_fry_calico_bass" },
            { "entry", "mon_fish_warmouth" },
            { "entry", "mon_fry_warmouth" },
            { "entry", "mon_fish_bullhead" },
            { "entry", "mon_fry_bullhead" },
            { "entry", "mon_fish_bullhead_yellow" },
            { "entry", "mon_fry_bullhead_yellow" },
            { "entry", "mon_fish_channel_catfish" },
            { "entry", "mon_fry_channel_catfish" },
            { "entry", "mon_fish_white_catfish" },
            { "entry", "mon_fry_white_catfish" },
            { "entry", "mon_fish_pike" },
            { "entry", "mon_fry_pike" },
            { "entry", "mon_fish_pickerel" },
            { "entry", "mon_fry_pickerel" },
            { "entry", "mon_fish_pickerel_american" },
            { "entry", "mon_fry_pickerel_american" },
            { "entry", "mon_fish_muskellunge" },
            { "entry", "mon_fry_muskellunge" },
            { "entry", "mon_fish_white_sucker" },
            { "entry", "mon_fry_white_sucker" },
            { "entry", "mon_fish_grass_carp" },
            { "entry", "mon_fry_grass_carp" },
            { "entry", "mon_fish_bowfin" },
            { "entry", "mon_fry_bowfin" },
            { "entry", "mon_fish_gar_longnose" },
            { "entry", "mon_fry_gar_longnose" },
            { "entry", "mon_fish_burbot" },
            { "entry", "mon_fry_burbot" },
            { "entry", "mon_fish_sturgeon_lake" },
            { "entry", "mon_fry_sturgeon_lake" },
            { "entry", "mon_fish_sturgeon_shortnose" },
            { "entry", "mon_fry_sturgeon_shortnose" },
            { "entry", "mon_fish_fallfish" },
            { "entry", "mon_fry_fallfish" },
            { "entry", "mon_bear_cub" },
            { "entry", "mon_bear" },
            { "entry", "mon_beaver" },
            { "entry", "mon_boar_wild_piglet" },
            { "entry", "mon_boar_wild" },
            { "entry", "mon_bobcat" },
            { "entry", "mon_chipmunk" },
            { "entry", "mon_coyote" },
            { "entry", "mon_hare" },
            { "entry", "mon_groundhog" },
            { "entry", "mon_lemming" },
            { "entry", "mon_moose" },
            { "entry", "mon_muskrat" },
            { "entry", "mon_fowler_toad" },
            { "entry", "mon_fowler_tadpole" },
            { "entry", "mon_freedom_toad" },
            { "entry", "mon_freedom_tadpole" },
            { "entry", "mon_peeper_frog" },
            { "entry", "mon_peeper_tadpole" },
            { "entry", "mon_gray_frog" },
            { "entry", "mon_gray_tadpole" },
            { "entry", "mon_rattlesnake" },
            { "entry", "mon_rattlesnake_s" },
            { "entry", "mon_gartersnake" },
            { "entry", "mon_gartersnake_baby" },
            { "entry", "mon_wormsnake" },
            { "entry", "mon_wormsnake_baby" },
            { "entry", "mon_turtle_painted" },
            { "entry", "mon_turtle_painted_baby" },
            { "entry", "mon_turtle_snapping_common" },
            { "entry", "mon_turtle_snapping_common_baby" },
            { "entry", "mon_skink_fivelined" },
            { "entry", "mon_skink_fivelined_baby" },
            { "entry", "mon_bear_mutant_3headed" },
            { "entry", "mon_beaver_mutant_huge" },
            { "entry", "mon_beaver_mutant_avian" },
            { "entry", "mon_coyote_mutant_shark" },
            { "entry", "mon_coyote_mutant_venom" },
            { "entry", "mon_tusked_moose_calf" },
            { "entry", "mon_tusked_moose" },
            { "entry", "mon_zoose_brute" },
            { "entry", "mon_zoose_thorny" },
            { "entry", "mon_zombeaver" },
            { "entry", "mon_zoose" },
        },
    },
}

require("requirements")
require("weather_generators")
require("overmap_locations")
require("food_recipes")
require("item_groups")
require("item_group_changes")
require("effect_types")
require("monster_groups")
require("overmap_connections")
require("migrations")
require("monster_attack_predicates")
