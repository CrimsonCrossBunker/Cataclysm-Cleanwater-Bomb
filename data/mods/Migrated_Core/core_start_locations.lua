local ccb = require("ccb")
local content = ccb.content

-- Native composable start locations
local function replace_start_location(id, name, calls)
    local definition = content.StartLocation {
        id = id,
        name = name,
    }
    for _, call in ipairs(calls) do
        if type(call) == "string" then
            definition:terrain(call)
        elseif call[1] == "terrain" then
            definition:terrain(call[2], call[3])
        elseif call[1] == "flag" then
            definition:flag(call[2])
        elseif call[1] == "city_distance" then
            definition:city_distance(call[2], call[3])
        end
    end
    content.replace(definition)
end

replace_start_location("sloc_fort", "Bastion Fort", { { "terrain", "fort", { match = "prefix", } } })

replace_start_location("sloc_shelter_safe", "Evacuation Shelter", {
    { "terrain", "shelter", { match = "type", parameters = { ["shelter_palette"] = "shelter_basic", }, } },
})

replace_start_location("sloc_shelter_vandal", "Vandalized Evacuation Shelter", {
    { "terrain", "shelter", { match = "type", parameters = { ["shelter_palette"] = "shelter_vandal", }, } },
})

replace_start_location("sloc_shelter_under_infested", "Infested Evacuation Shelter Basement", {
    { "terrain", "shelter_under", { match = "type", parameters = { ["shelter_palette"] = "shelter_infested_scenario", }, } },
})

replace_start_location("sloc_town_hall", "Town Hall", {
    "town_hall_0_0_0", "town_hall_1_0_0", "town_hall_0_1_0", "town_hall_1_1_0",
    "town_hall_0_0_1", "town_hall_1_0_1", "town_hall_0_1_1", "town_hall_1_1_1",
    "town_hall_0_0_roof",
})

replace_start_location("sloc_refugee_center", "Refugee Center", { "evac_center_18", { "flag", "ALLOW_OUTSIDE" } })

replace_start_location("sloc_exodii_castle", "Exodii castle", { "exodii_base_x0y3z0", { "flag", "ALLOW_OUTSIDE" } })

replace_start_location("sloc_house_boarded", "House (boarded up)", {
    "house_w_1", "house_2story_basement", "house_crack1", "house_crack2", "house_crack3",
    "house_wooded", "house_prepper", "house_prepper2", "house_fortified", "duplex",
    "house_duplex2", "house_duplex3", "house_duplex4", "house_duplex5", "house_duplex6",
    "house_duplex7", "house_duplex8", "house_duplex9", "house_duplex10", "house_duplex11",
    "house_w_2", "house_w_3", "house_w_4", "house_w_5", "house_w_6", "house_01", "house_02",
    "house_03", "house_04", "house_05", "house_06", "house_07", "house_08", "house_09",
    "house_10", "house_11", "house_12", "house_13", "house_14", "house_15", "house_16",
    "house_17", "house_18", "house_19", "house_20", "house_21", "house_22", "house_23",
    "house_24", "house_25", "house_26", "house_27", "house_28", "house_29", "house_30",
    "house_31", "house_32", "house_garage", "house_garage2", "house_garage3", "house_garage4",
    "house_garage5", "house_garage6", "house_garage7", "house_garage8", "rural_house1",
    "rural_house2", "house_toolshed", "house_suicide", "house_quiverfull", "house_rv",
    "house_porch", "house_patio", "house_modern_1", "house_library", "house_detatched1",
    "house_detatched2", "house_detatched3", "house_detatched4", "house_detatched5",
    "house_detatched6", "house_detatched7", "house_detatched8", "house_detatched9",
    "house_detatched10", "house_dogs", "house_gardener", "house_inner_garden", "house_vacant",
    "house_vacant2", { "flag", "BOARDED" },
})

replace_start_location("sloc_field", "Field", { "field", { "flag", "ALLOW_OUTSIDE" } })

replace_start_location("sloc_ocean_shore", "Beach", { "ocean_shore", { "flag", "ALLOW_OUTSIDE" } })

replace_start_location("sloc_house", "House", {
    "house_w_1", "house_2story_basement", "house_crack1", "house_crack2", "house_crack3",
    "house_wooded", "house_prepper", "house_prepper2", "house_fortified", "duplex",
    "house_duplex2", "house_duplex3", "house_duplex4", "house_duplex5", "house_duplex6",
    "house_duplex7", "house_duplex8", "house_duplex9", "house_duplex10", "house_duplex11",
    "house_w_2", "house_w_3", "house_w_4", "house_w_5", "house_w_6", "house_01", "house_02",
    "house_03", "house_04", "house_05", "house_06", "house_07", "house_08", "house_09",
    "house_10", "house_11", "house_12", "house_13", "house_14", "house_15", "house_16",
    "house_17", "house_18", "house_19", "house_20", "house_21", "house_22", "house_23",
    "house_24", "house_25", "house_26", "house_27", "house_28", "house_29", "house_30",
    "house_31", "house_32", "house_garage", "house_garage2", "house_garage3", "house_garage4",
    "house_garage5", "house_garage6", "house_garage7", "house_garage8", "rural_house1",
    "rural_house2", "house_toolshed", "house_suicide", "house_quiverfull", "house_rv",
    "house_porch", "house_patio", "house_modern_1", "house_library", "house_detatched1",
    "house_detatched2", "house_detatched3", "house_detatched4", "house_detatched5",
    "house_detatched6", "house_detatched7", "house_detatched8", "house_detatched9",
    "house_detatched10", "house_dogs", "house_gardener", "house_inner_garden", "house_vacant",
    "house_vacant2",
})

replace_start_location("sloc_grocery_store", "Grocery Store", { "s_grocery", "s_grocery_1" })

replace_start_location("sloc_gun_store", "Gun Store", { "s_gun_a", "s_gun_b_store" })

replace_start_location("sloc_garage", "Garage", {
    "s_garage", "s_garage_1", "s_garage_2", "garage_gas_1", "garage_gas_2", "garage_gas_3",
})

replace_start_location("sloc_pawn_shop", "Pawn Shop", {
    "pawn", "pawn_1", "pawn_pf",
})

replace_start_location("sloc_bank", "Bank", { "bank", "bank_1" })

replace_start_location("sloc_pharm", "Pharmacy", { "s_pharm", "s_pharm_1" })

replace_start_location("sloc_hardware", "Hardware Store", {
    "s_hardware", "s_hardware_1", "s_hardware_2", "s_hardware_3",
})

replace_start_location("sloc_dojo", "Dojo", { "dojo", "dojo_1" })

replace_start_location("sloc_gym", "Gym", {
    "gym", "gym_fitness", "gym_fitness_1",
})

replace_start_location("sloc_clothes", "Clothing Store", {
    "s_clothes", "s_clothes_1", "s_clothes_2", "s_clothes_3", "s_clothes_4", "s_clothes_5",
    "s_clothes_6",
})

replace_start_location("sloc_restaurant", "Restaurant", {
    "s_restaurant", "s_restaurant_1", "s_restaurant_2", "s_restaurant_3",
})

replace_start_location("sloc_bar", "Bar", { "bar", "bar_1" })

replace_start_location("sloc_electronics", "Electronics Store", {
    "s_electronics", "s_electronics_1", "s_electronicstore",
})

replace_start_location("sloc_arcade", "Arcade", { "s_arcade" })

replace_start_location("sloc_animalshelter", "Animal Shelter", { "animalshelter" })

replace_start_location("sloc_laundromat", "Laundromat", { "s_laundromat", "s_laundromat_1" })

replace_start_location("sloc_stripclub", "Strip Club", {
    "stripclub", "stripclub_1", "stripclub_2",
})

replace_start_location("sloc_sexshop", "Sex Shop", { "cs_sex_shop" })

replace_start_location("sloc_candyshop", "Candy Shop", { "candy_shop", "candy_shop_1" })

replace_start_location("sloc_bikeshop", "Bike Shop", { "s_bike_shop", "s_bike_shop_1" })

replace_start_location("sloc_petstore", "Pet Store", {
    "s_petstore", "s_petstore_1", "s_petstore_2",
})

replace_start_location("sloc_military_surplus", "Military Surplus", {
    "mil_surplus", "mil_surplus_1", "mil_surplus_2",
})

replace_start_location("sloc_furniture_store", "Furniture Store", { "furniture" })

replace_start_location("sloc_library", "Library", {
    "s_library", "s_library_1", "s_library_2", "s_library_3",
    { "terrain", "urban_library", { match = "prefix", } },
})

replace_start_location("sloc_bookstore", "Bookstore", {
    "s_bookstore", "s_bookstore_1", "s_bookstore_2",
})

replace_start_location("sloc_cabin", "Cabin", {
    "cabin_3", "cabin_4", "cabin_5", "cabin_6", "cabin_7",
})

replace_start_location("sloc_liam_cabin", "Liam's Cabin", { "cabin_liam" })

replace_start_location("sloc_hospital", "Hospital", { "hospital_5" })

replace_start_location("sloc_lmoe", "LMOE shelter (surface)", { "lmoe" })

replace_start_location("sloc_lmoe_under", "LMOE shelter (underground)", { "lmoe_under" })

replace_start_location("sloc_forest", "Middle of Nowhere", { "forest", { "flag", "ALLOW_OUTSIDE" } })

replace_start_location("sloc_river", "River", { "river", { "flag", "ALLOW_OUTSIDE" } })

replace_start_location("sloc_bridge", "Bridge", { "bridgehead_ground", { "flag", "ALLOW_OUTSIDE" } })

replace_start_location("sloc_desert_island", "Desert Island", {
    "island_sand", "island_forest", "island_forest_thick", "island_forest_water",
    "island_field", { "flag", "ALLOW_OUTSIDE" },
})

replace_start_location("sloc_lab_concourse_area", "Cargo area Trans-Coast Logistics", { "lab_CORE_2x1_1DN" })

replace_start_location("sloc_lab_medical", "Medical area Trans-Coast Logistics", { "lab_health_z-3_B" })

replace_start_location("sloc_mall_loading_area", "Mall (loading area)", { "mall_a_12" })

replace_start_location("sloc_mall_food_court", "Mall (food court)", { "mall_a_30" })

replace_start_location("sloc_fire_station", "Fire Station", { "fire_station", "fire_station_1" })

replace_start_location("sloc_police", "Police Station", {
    "police", "police_1", "police_2",
})

replace_start_location("sloc_restaraunt_foodplace_break_room", "Foodplace Break Room", { "s_restaurant_foodplace_roof" })

replace_start_location("sloc_school", "School", {
    { "terrain", "school_1", { match = "prefix", } },
    { "terrain", "school_2", { match = "prefix", } },
    { "terrain", "school_3", { match = "prefix", } },
})

replace_start_location("sloc_school_rooftop", "School Rooftop", {
    "school_4_6", "school_4_5", "school_4_4", "school_4_9", "school_4_8", "school_4_7",
    { "flag", "ALLOW_OUTSIDE" },
})

replace_start_location("sloc_mine_finale", "Bottom of a mine", { "mine_finale" })

replace_start_location("sloc_prison", "Prison", { "prison_1_5" })

replace_start_location("sloc_prison_alcatraz", "Island prison type A", { "prison_alcatraz_3" })

replace_start_location("sloc_prison_island", "Island prison type B", { "prison_island_1_1" })

replace_start_location("sloc_mi-go_camp", "Mi-go camp", { "mi-go_camp1" })

replace_start_location("sloc_hermit_shack", "Hermit Shack", { "hunter_shack" })

replace_start_location("sloc_campsite", "Campsite", { { "terrain", "campsite", { match = "contains", } } })

replace_start_location("sloc_campground", "Campground", {
    "campground_1a", "campground_1b", "campground_2a", "campground_2b",
})

replace_start_location("sloc_farm_survivalist", "Farm", { "farm_2" })

replace_start_location("sloc_church", "Church", {
    "church_3rdfloor_1", "church_1", "church_steeple_end", "church",
})

replace_start_location("sloc_cemetery", "Cemetery", {
    { "terrain", "cemetery_4square", { match = "prefix", } },
    { "terrain", "Cemetery", { match = "prefix", } },
    { "terrain", "cemetery_small", { match = "prefix", } },
})

replace_start_location("sloc_zoo_cafeteria", "Zoo (Cafeteria)", { "zoo_0_1" })

replace_start_location("sloc_golfcourse_mid_course", "Golf Course (mid course)", { "golfcourse_11" })

replace_start_location("sloc_golfcourse_clubhouse", "Golf Course (clubhouse)", { "golfcourse_31" })

replace_start_location("sloc_apartments_rooftop", "Apartment Building (rooftop)", {
    "apartments_con_tower_114", "apartments_con_tower_014", "apartments_con_tower_104",
    "apartments_con_tower_004", { "flag", "ALLOW_OUTSIDE" },
})

replace_start_location("sloc_apartments_rooftop2", "Apartment Building Alternate (rooftop)", {
    "apartments_mod_tower_113", "apartments_mod_tower_013", "apartments_mod_tower_103",
    "apartments_mod_tower_003", { "flag", "ALLOW_OUTSIDE" },
})

replace_start_location("sloc_apartment_complex_roof", "Apartment Complex (rooftop)", {
    "apartment_complex_corner_roof", "apartment_complex_corner_inner_roof",
    "apartment_complex_straight_roof", "apartment_complex_straight_stairs_even_roof",
    "apartment_complex_straight_stairs_odd_roof", { "flag", "ALLOW_OUTSIDE" },
})

replace_start_location("sloc_convention_center_rooftop", "Convention Center Rooftop", {
    "convention_0_0_2", "convention_1_0_2", "convention_2_0_2", "convention_3_0_2",
    "convention_4_0_2", "convention_0_1_2", "convention_1_1_2", "convention_2_1_2",
    "convention_3_1_2", "convention_4_1_2", "convention_0_2_2", "convention_1_2_2",
    "convention_2_2_2", "convention_3_2_2", "convention_4_2_2", { "flag", "ALLOW_OUTSIDE" },
})

replace_start_location("sloc_horse_ranch", "Horse Ranch", { "farm_horse_stable_1" })

replace_start_location("sloc_cabin_lake", "Lake Cabin", { "cabin_lake" })

replace_start_location("sloc_freshwater_research_station", "Freshwater Research Station", { "sealab_small_surface" })

replace_start_location("sloc_lodge_ground", "Hunting Lodge", { "lodge_ground1" })

replace_start_location("sloc_gas_station", "Gas Station", { "s_gas_rural" })

replace_start_location("sloc_lighthouse_ground", "Lighthouse Island", { "lighthouse_ground" })

replace_start_location("sloc_lighthouse_small_ground", "Small lighthouse island", { "lighthouse_small_ground" })

replace_start_location("sloc_military_base_warehouse", "Military Base Warehouse", { "mil_base_2g" })

replace_start_location("aircraft_carrier_berth", "Aircraft Carrier Berth", { "aircraft_carrier_1b" })

replace_start_location("aircraft_carrier_bridge", "Aircraft Carrier Captain's Bridge", { "aircraft_carrier_1b" })

replace_start_location("sloc_private_resort", "Private resort", { "p_resort_2ss" })

replace_start_location("sloc_road", "Road", { "road", { "city_distance", 10, 2147483647 } })

replace_start_location("sloc_light_industry_scen", "Industrial Offices", {
    { "terrain", "s_lightindustry_10", { match = "type", parameters = { ["safe"] = "true", }, } },
})

replace_start_location("sloc_mansion_basement", "Normal Mansion Basement (Random)", {
    "mansion_t2d", "mansion_t6d", "mansion_+2d",
})

replace_start_location("sloc_enclosed_mansion_panic_room", "Enclosed Mansion Panic Room", { "mansion_boarded_t2_start" })

replace_start_location("sloc_enclosed_mansion_sex_lair", "Enclosed Mansion Sex Lair", { "mansion_boarded_t2d_start" })

replace_start_location("sloc_hotel_rooftop", "Hotel Rooftop", {
    "hotel_tower_roof_1_9", "hotel_tower_roof_1_8", "hotel_tower_roof_1_7",
    { "flag", "ALLOW_OUTSIDE" },
})

replace_start_location("sloc_office_tower_rooftop", "Office Tower Rooftop", {
    "loffice_tower_13", "loffice_tower_14", "loffice_tower_15", "loffice_tower_16",
    { "flag", "ALLOW_OUTSIDE" },
})

replace_start_location("sloc_office_tower_2_rooftop", "Office Tower 2 Rooftop", {
    "office_tower_2_a1_roof", "office_tower_2_a2_roof", "office_tower_2_b1_roof",
    "office_tower_2_b2_roof", "office_tower_2_b3_roof", { "flag", "ALLOW_OUTSIDE" },
})

replace_start_location("sloc_cathedral_rooftop", "Cathedral Rooftop", {
    "cathedral_3_NW", "cathedral_3_NE", "cathedral_3_SW", "cathedral_3_SE",
    { "flag", "ALLOW_OUTSIDE" },
})

replace_start_location("sloc_retirement_community", "Retirement Community - Townhouse", { "retirement_community_b_5" })

replace_start_location("nuclear_plant", "Nuclear Power Plant", { "nuclear_plant_5_5_1", "nuclear_plant_10_5_1" })

replace_start_location("sloc_motel", "Motel", { "motel_twd_1_f1" })

replace_start_location("sloc_mobile_home", "Mobile Home", {
    "trailer_hub_00", "trailer_hub_11", "trailer_caravan_00", "trailer_public_00",
})

replace_start_location("sloc_stadium", "Stadium", {
    "stadium_football_1_1", "stadium_football_2_1", "stadium_football_3_1",
    "stadium_football_4_1", "stadium_football_5_1", "stadium_football_6_1",
    "stadium_football_7_1", "stadium_football_1_2", "stadium_football_7_2",
    "stadium_football_1_3", "stadium_football_7_3", "stadium_football_1_4",
    "stadium_football_7_4", "stadium_football_1_5", "stadium_football_2_5",
    "stadium_football_3_5", "stadium_football_4_5", "stadium_football_6_5",
    "stadium_football_7_5",
})

replace_start_location("sloc_middle_of_nowhere", "Middle of Nowhere", {
    "state_park_1_0", "sewage_treatment_1_0_0", "pwr_sub_s", "derelict_property",
    "ws_regional_dump_2_0", "waiting_area",
})

replace_start_location("sloc_sewer", "Sewer", { "sewer" })

replace_start_location("sloc_nesw_manhole", "Intersection", {
    { "terrain", "road_nesw_manhole", { match = "prefix", } }, { "flag", "ALLOW_OUTSIDE" },
})

replace_start_location("sloc_town_in_the_open", "Town, in the open", {
    { "terrain", "road_nesw_manhole", { match = "prefix", } }, "playground", "park",
    { "flag", "ALLOW_OUTSIDE" },
})
