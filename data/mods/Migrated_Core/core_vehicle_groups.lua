local ccb = require("ccb")
local content = ccb.content

-- Native weighted vehicle groups
local function replace_vehicle_group(id, vehicles)
    local definition = content.VehicleGroup { id = id }
    for _, entry in ipairs(vehicles) do
        definition:vehicle(entry[1], entry[2])
    end
    content.replace(definition)
end

replace_vehicle_group("city_vehicles", {
    { "car", 700 }, { "car_diesel", 350 }, { "car_anmlcmpt", 250 }, { "car_hatch", 200 },
    { "car_hatch_diesel", 100 }, { "car_luxury", 200 }, { "electric_car", 175 },
    { "car_micro", 300 }, { "car_micro_hybrid", 300 }, { "car_micro_electric", 300 },
    { "scompact", 50 }, { "scompact_hybrid", 150 }, { "scompact_electric", 100 },
    { "scompact_tandem_stow", 150 }, { "scompact_tandem_hboard", 150 },
    { "scompact_tandem_electric_stow", 150 }, { "scompact_tandem_electric_hboard", 150 },
    { "scompact_tandem_2wheel_stow", 150 }, { "scompact_tandem_2wheel_hboard", 150 },
    { "scompact_tandem_electric_2wheel_stow", 150 },
    { "scompact_tandem_electric_2wheel_hboard", 150 }, { "scompact_tandem_3wheel_stow", 150 },
    { "scompact_tandem_3wheel_hboard", 150 }, { "scompact_tandem_electric_3wheel_stow", 150 },
    { "scompact_tandem_electric_3wheel_hboard", 150 }, { "car_shootingbrake_v8", 150 },
    { "car_shootingbrake_v12", 150 }, { "car_shootingbrake_electric", 150 },
    { "car_shootingbrake_long_v8", 150 }, { "car_shootingbrake_long_v12", 150 },
    { "car_shootingbrake_long_electric", 150 }, { "car_sedan", 300 },
    { "car_sedan_diesel_i4", 200 }, { "car_sedan_diesel_v6", 150 }, { "car_sedan_v8", 100 },
    { "car_sedan_sports_v12", 150 }, { "car_sedan_sports_v6", 200 },
    { "car_sedan_luxury_v6", 200 }, { "car_sedan_electric", 200 },
    { "car_sedan_luxury_electric", 50 }, { "car_sedan_sports_electric", 100 },
    { "car_town", 300 }, { "car_town_diesel", 100 }, { "car_town_budget", 150 },
    { "car_town_budget_superior", 100 }, { "car_town_diesel_budget", 100 }, { "car_coupe", 300 },
    { "car_coupe_diesel_i4", 150 }, { "car_coupe_diesel_v6", 150 }, { "car_coupe_muscle", 100 },
    { "car_coupe_sports_v12", 150 }, { "car_coupe_sports_v6", 100 },
    { "car_coupe_luxury_v6", 100 }, { "car_coupe_electric", 200 },
    { "car_coupe_luxury_electric", 100 }, { "car_coupe_sports_electric", 200 },
    { "car_super_v12", 150 }, { "suv", 800 }, { "suv_electric", 120 }, { "car_mini", 400 },
    { "car_hybrid", 500 }, { "beetle", 500 }, { "bicycle", 800 }, { "bicycle_dirt", 200 },
    { "bicycle_electric", 100 }, { "motorcycle", 200 }, { "motorcycle_cross", 20 },
    { "motorcycle_enduro", 50 }, { "superbike", 50 }, { "motorcycle_3wheel", 50 },
    { "motorcycle_3wheel_super", 50 }, { "motorcycle_sidecart", 100 }, { "scooter", 200 },
    { "scooter_electric", 300 }, { "skateboard", 100 }, { "policecar", 250 },
    { "policecar_k9", 3 }, { "policesuv", 250 }, { "policesuv_k9", 5 }, { "police_k9tpt", 1 },
    { "truck_swat", 200 }, { "prisoner_van_1", 50 }, { "ambulance", 500 }, { "fire_truck", 300 },
    { "fire_engine", 200 }, { "flatbed_truck", 800 }, { "pickup", 800 }, { "road_roller", 200 },
    { "autosweeper", 200 }, { "hippie_van", 200 }, { "van_full-size", 800 },
    { "van_full-size_hybrid", 200 }, { "van_mini", 1000 }, { "van_mini_hybrid", 250 },
    { "van_cargo", 600 }, { "cube_van_cheap", 400 }, { "cube_van", 300 }, { "fridge_van", 300 },
    { "security_van", 500 }, { "schoolbus", 100 }, { "bus", 300 }, { "bus_rack", 200 },
    { "bus_tour", 50 }, { "rv", 500 }, { "limousine", 200 }, { "lux_rv", 100 },
    { "meth_lab", 200 }, { "armored_car", 200 }, { "apc", 100 }, { "apc-gl", 50 },
    { "humvee", 150 }, { "humvee_gl", 50 }, { "icecream_truck", 50 }, { "food_truck", 50 },
    { "food_truck_taco", 50 }, { "wienermobile", 5 }, { "tatra_truck", 100 },
    { "4seat_pickup", 125 }, { "extended_pickup", 65 }, { "4x4_car", 250 },
    { "4x4_car_diesel", 250 }, { "underlift_tow_truck", 250 },
})

replace_vehicle_group("boatrent", {
    { "canoe", 2000 }, { "kayak", 1500 }, { "kayak_racing", 500 }, { "raft", 2000 },
    { "wood_rowboat_double", 1500 },
})

replace_vehicle_group("food_trucks", {
    { "icecream_truck", 10 }, { "food_truck", 10 }, { "food_truck_taco", 10 },
    { "wienermobile", 1 },
})

replace_vehicle_group("lake", {
    { "cabin_cruiser_wood", 1500 },
})

replace_vehicle_group("boats_narrow", {
    { "canoe", 2000 }, { "kayak", 1500 }, { "kayak_racing", 500 },
})

replace_vehicle_group("boats_shore", {
    { "canoe", 2 }, { "kayak", 2 }, { "wood_rowboat_double", 6 },
})

replace_vehicle_group("jetskis", {
    { "jetski", 2 }, { "jetski_electric", 1 },
})

replace_vehicle_group("trains_and_cars", {
    { "train_car_passenger", 250 }, { "train_electrical_loco1300", 500 },
})

replace_vehicle_group("city_pileup", {
    { "car", 950 }, { "car_diesel", 275 }, { "car_anmlcmpt", 600 }, { "car_hatch", 300 },
    { "car_hatch_diesel", 200 }, { "car_luxury", 650 }, { "electric_car", 350 },
    { "car_micro", 450 }, { "car_micro_hybrid", 450 }, { "car_micro_electric", 450 },
    { "scompact", 50 }, { "scompact_hybrid", 150 }, { "scompact_electric", 100 },
    { "scompact_tandem_stow", 200 }, { "scompact_tandem_hboard", 200 },
    { "scompact_tandem_electric_stow", 200 }, { "scompact_tandem_electric_hboard", 200 },
    { "scompact_tandem_2wheel_stow", 200 }, { "scompact_tandem_2wheel_hboard", 200 },
    { "scompact_tandem_electric_2wheel_stow", 200 },
    { "scompact_tandem_electric_2wheel_hboard", 200 }, { "scompact_tandem_3wheel_stow", 200 },
    { "scompact_tandem_3wheel_hboard", 200 }, { "scompact_tandem_electric_3wheel_stow", 200 },
    { "scompact_tandem_electric_3wheel_hboard", 200 }, { "car_shootingbrake_v8", 200 },
    { "car_shootingbrake_v12", 200 }, { "car_shootingbrake_electric", 200 },
    { "car_shootingbrake_long_v8", 200 }, { "car_shootingbrake_long_v12", 200 },
    { "car_shootingbrake_long_electric", 200 }, { "car_sedan", 200 },
    { "car_sedan_diesel_i4", 200 }, { "car_sedan_diesel_v6", 200 }, { "car_sedan_v8", 200 },
    { "car_sedan_sports_v12", 200 }, { "car_sedan_sports_v6", 200 },
    { "car_sedan_luxury_v6", 200 }, { "car_sedan_electric", 200 },
    { "car_sedan_luxury_electric", 200 }, { "car_sedan_sports_electric", 200 },
    { "car_town", 300 }, { "car_town_diesel", 100 }, { "car_town_budget", 150 },
    { "car_town_budget_superior", 100 }, { "car_town_diesel_budget", 100 }, { "car_coupe", 400 },
    { "car_coupe_diesel_i4", 200 }, { "car_coupe_diesel_v6", 200 }, { "car_coupe_muscle", 200 },
    { "car_coupe_sports_v12", 200 }, { "car_coupe_sports_v6", 200 },
    { "car_coupe_luxury_v6", 200 }, { "car_coupe_electric", 200 },
    { "car_coupe_luxury_electric", 200 }, { "car_coupe_sports_electric", 200 },
    { "car_super_v12", 100 }, { "suv", 800 }, { "suv_electric", 150 }, { "car_mini", 500 },
    { "beetle", 500 }, { "pickup", 600 }, { "flatbed_truck", 400 }, { "cube_van", 500 },
    { "cube_van_cheap", 500 }, { "fridge_van", 500 }, { "hippie_van", 200 },
    { "van_full-size", 200 }, { "van_mini", 300 }, { "van_cargo", 400 }, { "4x4_car", 250 },
    { "4x4_car_diesel", 250 }, { "extended_pickup", 65 }, { "car_hybrid", 500 },
    { "underlift_tow_truck", 250 },
})

replace_vehicle_group("police_pileup", {
    { "policecar", 400 }, { "policesuv", 400 }, { "policecar_k9", 2 }, { "policesuv_k9", 3 },
    { "police_k9tpt", 1 },
})

replace_vehicle_group("highway", {
    { "car", 1000 }, { "car_diesel", 500 }, { "car_anmlcmpt", 250 }, { "car_hatch", 300 },
    { "car_hatch_diesel", 500 }, { "car_luxury", 200 }, { "electric_car", 175 },
    { "car_hybrid", 300 }, { "car_shootingbrake_v8", 500 }, { "car_shootingbrake_v12", 200 },
    { "car_shootingbrake_electric", 200 }, { "car_shootingbrake_long_v8", 200 },
    { "car_shootingbrake_long_v12", 200 }, { "car_shootingbrake_long_electric", 200 },
    { "car_sedan", 500 }, { "car_sedan_diesel_i4", 400 }, { "car_sedan_diesel_v6", 300 },
    { "car_sedan_v8", 200 }, { "car_sedan_sports_v12", 200 }, { "car_sedan_sports_v6", 200 },
    { "car_sedan_luxury_v6", 200 }, { "car_sedan_electric", 200 },
    { "car_sedan_luxury_electric", 200 }, { "car_sedan_sports_electric", 200 },
    { "car_town", 300 }, { "car_town_diesel", 100 }, { "car_town_budget", 150 },
    { "car_town_budget_superior", 100 }, { "car_town_diesel_budget", 100 }, { "car_coupe", 200 },
    { "car_coupe_diesel_i4", 200 }, { "car_coupe_diesel_v6", 200 }, { "car_coupe_muscle", 200 },
    { "car_coupe_sports_v12", 200 }, { "car_coupe_sports_v6", 200 },
    { "car_coupe_luxury_v6", 200 }, { "car_coupe_electric", 200 },
    { "car_coupe_luxury_electric", 200 }, { "car_coupe_sports_electric", 200 },
    { "car_super_v12", 800 }, { "pickup", 600 }, { "flatbed_truck", 500 }, { "semi_truck", 600 },
    { "humvee", 600 }, { "humvee_gl", 150 }, { "military_cargo_truck", 300 },
    { "military_cargo_truck_b", 300 }, { "policecar", 400 }, { "policecar_k9", 2 },
    { "policesuv", 400 }, { "policesuv_k9", 3 }, { "police_k9tpt", 1 }, { "car_fbi", 300 },
    { "truck_swat", 200 }, { "hippie_van", 200 }, { "van_full-size", 600 }, { "van_cargo", 400 },
    { "van_camper", 200 }, { "apc", 300 }, { "apc-gl", 100 }, { "aapc-mg", 100 },
    { "aapc-gl", 50 }, { "schoolbus", 50 }, { "bus", 225 }, { "bus_rack", 125 },
    { "bus_tour", 25 }, { "rv", 800 }, { "limousine", 200 }, { "lux_rv", 100 }, { "surv_rv", 1 },
    { "meth_lab", 300 }, { "armored_car", 300 }, { "superbike", 50 },
    { "motorcycle_3wheel", 50 }, { "motorcycle_3wheel_super", 50 }, { "surv_car", 2 },
    { "wienermobile", 5 }, { "tatra_truck", 300 }, { "4x4_car", 200 }, { "4x4_car_diesel", 200 },
    { "extended_pickup", 65 }, { "underlift_tow_truck", 250 },
})

replace_vehicle_group("suburban_home", {
    { "car", 500 }, { "car_diesel", 250 }, { "car_rack", 700 }, { "car_anmlcmpt", 150 },
    { "car_hatch", 500 }, { "car_hatch_diesel", 250 }, { "car_hatch_rack", 500 },
    { "car_luxury", 150 }, { "car_mini", 250 }, { "electric_car", 175 }, { "car_hybrid", 200 },
    { "car_hybrid_rack", 400 }, { "beetle", 300 }, { "car_micro", 200 },
    { "car_micro_hybrid", 200 }, { "car_micro_electric", 200 }, { "scompact", 50 },
    { "scompact_hybrid", 150 }, { "scompact_electric", 100 }, { "scompact_tandem_stow", 100 },
    { "scompact_tandem_hboard", 100 }, { "scompact_tandem_electric_stow", 100 },
    { "scompact_tandem_electric_hboard", 100 }, { "scompact_tandem_2wheel_stow", 100 },
    { "scompact_tandem_2wheel_hboard", 100 }, { "scompact_tandem_electric_2wheel_stow", 100 },
    { "scompact_tandem_electric_2wheel_hboard", 100 }, { "scompact_tandem_3wheel_stow", 100 },
    { "scompact_tandem_3wheel_hboard", 100 }, { "scompact_tandem_electric_3wheel_stow", 100 },
    { "scompact_tandem_electric_3wheel_hboard", 100 }, { "car_shootingbrake_v8", 200 },
    { "car_shootingbrake_v12", 200 }, { "car_shootingbrake_electric", 200 },
    { "car_shootingbrake_long_v8", 200 }, { "car_shootingbrake_long_v12", 200 },
    { "car_shootingbrake_long_electric", 200 }, { "car_sedan", 300 },
    { "car_sedan_diesel_i4", 100 }, { "car_sedan_diesel_v6", 100 }, { "car_sedan_v8", 100 },
    { "car_sedan_sports_v12", 100 }, { "car_sedan_sports_v6", 100 },
    { "car_sedan_luxury_v6", 100 }, { "car_sedan_electric", 100 },
    { "car_sedan_luxury_electric", 100 }, { "car_sedan_sports_electric", 100 },
    { "car_coupe", 100 }, { "car_coupe_diesel_i4", 100 }, { "car_coupe_diesel_v6", 100 },
    { "car_coupe_muscle", 100 }, { "car_coupe_sports_v12", 100 }, { "car_coupe_sports_v6", 100 },
    { "car_coupe_luxury_v6", 100 }, { "car_coupe_electric", 100 },
    { "car_coupe_luxury_electric", 100 }, { "car_coupe_sports_electric", 100 },
    { "car_super_v12", 100 }, { "superbike", 50 }, { "motorcycle_3wheel", 50 },
    { "motorcycle_3wheel_super", 50 }, { "motorcycle", 200 }, { "motorcycle_cross", 25 },
    { "motorcycle_enduro", 50 }, { "motorcycle_sidecart", 100 }, { "scooter", 100 },
    { "scooter_electric", 100 }, { "suv", 500 }, { "suv_electric", 120 },
    { "suv_electric_rack", 120 }, { "pickup", 300 }, { "4seat_pickup", 125 }, { "bicycle", 200 },
    { "bicycle_dirt", 150 }, { "bicycle_electric", 100 }, { "tricycle", 5 },
    { "skateboard", 100 }, { "4x4_car", 100 }, { "4x4_car_diesel", 100 }, { "wheelbarrow", 100 },
})

replace_vehicle_group("suburban_home_compact", {
    { "car_hatch", 500 }, { "car_hatch_diesel", 250 }, { "car_hatch_rack", 500 },
    { "car_mini", 250 }, { "beetle", 300 }, { "car_micro", 200 }, { "car_micro_hybrid", 200 },
    { "car_micro_electric", 200 }, { "scompact", 50 }, { "scompact_hybrid", 150 },
    { "scompact_electric", 100 }, { "scompact_tandem_stow", 100 },
    { "scompact_tandem_hboard", 100 }, { "scompact_tandem_electric_stow", 100 },
    { "scompact_tandem_electric_hboard", 100 }, { "scompact_tandem_2wheel_stow", 100 },
    { "scompact_tandem_2wheel_hboard", 100 }, { "scompact_tandem_electric_2wheel_stow", 100 },
    { "scompact_tandem_electric_2wheel_hboard", 100 }, { "scompact_tandem_3wheel_stow", 100 },
    { "scompact_tandem_3wheel_hboard", 100 }, { "scompact_tandem_electric_3wheel_stow", 100 },
    { "scompact_tandem_electric_3wheel_hboard", 100 }, { "car_shootingbrake_v8", 100 },
    { "car_shootingbrake_v12", 100 }, { "car_shootingbrake_electric", 100 },
    { "car_super_v12", 100 }, { "superbike", 50 }, { "motorcycle_3wheel", 50 },
    { "motorcycle_3wheel_super", 50 }, { "motorcycle", 200 }, { "motorcycle_cross", 25 },
    { "motorcycle_enduro", 50 }, { "motorcycle_sidecart", 100 }, { "scooter", 100 },
    { "scooter_electric", 100 }, { "bicycle", 200 }, { "bicycle_dirt", 150 },
    { "bicycle_electric", 100 }, { "tricycle", 5 }, { "skateboard", 100 },
    { "wheelbarrow", 100 },
})

replace_vehicle_group("dirtlot", {
    { "motorcycle_3wheel", 50 }, { "motorcycle_3wheel_super", 50 }, { "quad_bike", 100 },
    { "pickup", 300 }, { "bicycle_dirt", 100 }, { "motorcycle_cross", 75 },
    { "motorcycle_enduro", 150 }, { "wheelbarrow", 100 },
})

replace_vehicle_group("parkinglot", {
    { "humvee", 100 }, { "humvee_gl", 50 }, { "rv", 200 }, { "limousine", 100 },
    { "schoolbus", 200 }, { "bus_tour", 50 }, { "fire_truck", 200 }, { "policecar", 100 },
    { "policecar_k9", 1 }, { "policesuv", 100 }, { "policesuv_k9", 1 },
    { "motorcycle_3wheel", 50 }, { "motorcycle_3wheel_super", 50 }, { "quad_bike", 100 },
    { "semi_truck", 500 }, { "cube_van", 400 }, { "fridge_van", 800 }, { "flatbed_truck", 400 },
    { "car_mini", 375 }, { "beetle", 350 }, { "car", 500 }, { "car_diesel", 250 },
    { "car_anmlcmpt", 100 }, { "car_hatch", 500 }, { "car_hatch_diesel", 250 },
    { "car_luxury", 100 }, { "car_micro", 200 }, { "car_micro_hybrid", 200 },
    { "car_micro_electric", 200 }, { "scompact", 50 }, { "scompact_hybrid", 150 },
    { "scompact_electric", 100 }, { "scompact_tandem_stow", 100 },
    { "scompact_tandem_hboard", 100 }, { "scompact_tandem_electric_stow", 100 },
    { "scompact_tandem_electric_hboard", 100 }, { "scompact_tandem_2wheel_stow", 100 },
    { "scompact_tandem_2wheel_hboard", 100 }, { "scompact_tandem_electric_2wheel_stow", 100 },
    { "scompact_tandem_electric_2wheel_hboard", 100 }, { "scompact_tandem_3wheel_stow", 100 },
    { "scompact_tandem_3wheel_hboard", 100 }, { "scompact_tandem_electric_3wheel_stow", 100 },
    { "scompact_tandem_electric_3wheel_hboard", 100 }, { "car_shootingbrake_v8", 200 },
    { "car_shootingbrake_v12", 200 }, { "car_shootingbrake_electric", 200 },
    { "car_shootingbrake_long_v8", 200 }, { "car_shootingbrake_long_v12", 200 },
    { "car_shootingbrake_long_electric", 200 }, { "car_sedan", 300 },
    { "car_sedan_diesel_i4", 100 }, { "car_sedan_diesel_v6", 100 }, { "car_sedan_v8", 100 },
    { "car_sedan_sports_v12", 100 }, { "car_sedan_sports_v6", 100 },
    { "car_sedan_luxury_v6", 100 }, { "car_sedan_electric", 100 },
    { "car_sedan_luxury_electric", 100 }, { "car_sedan_sports_electric", 100 },
    { "car_town", 300 }, { "car_town_diesel", 100 }, { "car_town_budget", 150 },
    { "car_town_budget_superior", 10 }, { "car_town_diesel_budget", 100 }, { "car_coupe", 200 },
    { "car_coupe_diesel_i4", 100 }, { "car_coupe_diesel_v6", 100 }, { "car_coupe_muscle", 100 },
    { "car_coupe_sports_v12", 100 }, { "car_coupe_sports_v6", 100 },
    { "car_coupe_luxury_v6", 100 }, { "car_coupe_electric", 100 },
    { "car_coupe_luxury_electric", 100 }, { "car_coupe_sports_electric", 100 },
    { "car_super_v12", 100 }, { "electric_car", 350 }, { "car_hybrid", 250 },
    { "extended_pickup", 95 }, { "4seat_pickup", 125 }, { "hippie_van", 750 },
    { "van_full-size", 600 }, { "van_mini", 400 }, { "van_cargo", 100 }, { "golf_cart", 300 },
    { "scooter", 300 }, { "bicycle", 1000 }, { "unicycle", 100 }, { "bicycle_electric", 200 },
    { "motorcycle", 500 }, { "superbike", 50 }, { "motorcycle_3wheel", 50 },
    { "motorcycle_3wheel_super", 50 }, { "motorcycle_sidecart", 300 }, { "shopping_cart", 1000 },
    { "icecream_truck", 50 }, { "food_truck", 20 }, { "wienermobile", 5 }, { "4x4_car", 100 },
    { "4x4_car_diesel", 100 }, { "underlift_tow_truck", 250 },
})

replace_vehicle_group("garage", {
    { "car", 5 }, { "car_diesel", 2 }, { "car_hatch", 2 }, { "car_hatch_diesel", 1 },
    { "car_sedan", 5 }, { "car_sedan_diesel_i4", 5 }, { "car_sedan_diesel_v6", 5 },
    { "car_sedan_v8", 5 }, { "car_sedan_sports_v12", 5 }, { "car_sedan_sports_v6", 5 },
    { "car_sedan_luxury_v6", 5 }, { "car_sedan_electric", 5 },
    { "car_sedan_luxury_electric", 5 }, { "car_sedan_sports_electric", 5 }, { "car_town", 1 },
    { "car_town_diesel", 1 }, { "car_town_budget", 1 }, { "car_town_budget_superior", 1 },
    { "car_town_diesel_budget", 1 }, { "car_coupe", 5 }, { "car_coupe_diesel_i4", 5 },
    { "car_coupe_diesel_v6", 5 }, { "car_coupe_muscle", 5 }, { "car_coupe_sports_v12", 5 },
    { "car_coupe_sports_v6", 5 }, { "car_coupe_luxury_v6", 5 }, { "car_coupe_electric", 5 },
    { "car_coupe_luxury_electric", 5 }, { "car_coupe_sports_electric", 5 },
    { "car_super_v12", 1 }, { "car_chassis", 20 }, { "engine_crane", 40 }, { "motorcycle", 10 },
    { "motorcycle_chassis", 20 }, { "motorcycle_3wheel", 5 }, { "motorcycle_3wheel_super", 5 },
    { "quad_bike", 10 }, { "quad_bike_chassis", 20 }, { "car_racing_electric", 5 },
    { "superbike", 5 }, { "welding_cart", 20 },
})

replace_vehicle_group("military_vehicles", {
    { "military_cargo_truck", 1000 }, { "military_cargo_truck_b", 1000 }, { "humvee", 500 },
    { "humvee_gl", 250 }, { "humvee_tow", 125 }, { "apc", 500 }, { "apc-gl", 250 },
    { "aapc-mg", 250 }, { "aapc-gl", 125 },
})

replace_vehicle_group("military_cargo_trucks", {
    { "military_cargo_truck", 500 }, { "military_cargo_truck_b", 500 },
})

replace_vehicle_group("farm_vehicles", {
    { "tractor_plow", 1000 }, { "tractor_seed", 1000 }, { "tractor_reaper", 1000 },
    { "oldtractor", 100 }, { "autotractor", 1000 }, { "excavator", 500 }, { "wheelbarrow", 100 },
})

replace_vehicle_group("farm_horse_vehicles", {
    { "tractor_plow", 250 }, { "tractor_seed", 250 }, { "tractor_reaper", 250 },
    { "oldtractor", 250 }, { "horse_trailer", 1000 },
})

replace_vehicle_group("industrial_vehicles", {
    { "autosweeper", 20 }, { "excavator", 120 }, { "flatbed_truck", 40 }, { "pickup", 20 },
    { "road_roller", 80 }, { "tatra_truck", 20 }, { "trencher", 40 },
})

replace_vehicle_group("warehouse_vehicles", {
    { "engine_crane", 50 }, { "handjack", 150 }, { "wheelbarrow", 100 }, { "forklift", 100 },
    { "forklift_diesel", 100 },
})

replace_vehicle_group("forklift_vehicles", {
    { "forklift", 100 }, { "forklift_diesel", 100 },
})

replace_vehicle_group("school_vehicles", {
    { "schoolbus", 50 }, { "fire_truck", 70 }, { "bus", 30 },
})

replace_vehicle_group("bandit_vehicles", {
    { "pickup_technical", 150 }, { "quad_bike", 150 }, { "motorcycle", 300 },
    { "motorcycle_3wheel", 50 }, { "motorcycle_3wheel_super", 50 },
})

replace_vehicle_group("junkyard_vehicles", {
    { "car", 750 }, { "car_diesel", 350 }, { "car_hatch", 750 }, { "car_hatch_diesel", 400 },
    { "car_luxury", 100 }, { "car_chassis", 2000 }, { "electric_car", 200 },
    { "car_hybrid", 400 }, { "car_micro", 200 }, { "car_micro_hybrid", 200 },
    { "car_micro_electric", 200 }, { "scompact", 50 }, { "scompact_hybrid", 150 },
    { "scompact_electric", 100 }, { "scompact_tandem_stow", 100 },
    { "scompact_tandem_hboard", 100 }, { "scompact_tandem_electric_stow", 100 },
    { "scompact_tandem_electric_hboard", 100 }, { "scompact_tandem_2wheel_stow", 100 },
    { "scompact_tandem_2wheel_hboard", 100 }, { "scompact_tandem_electric_2wheel_stow", 100 },
    { "scompact_tandem_electric_2wheel_hboard", 100 }, { "scompact_tandem_3wheel_stow", 100 },
    { "scompact_tandem_3wheel_hboard", 100 }, { "scompact_tandem_electric_3wheel_stow", 100 },
    { "scompact_tandem_electric_3wheel_hboard", 100 }, { "car_shootingbrake_v8", 200 },
    { "car_shootingbrake_v12", 200 }, { "car_shootingbrake_electric", 200 },
    { "car_shootingbrake_long_v8", 200 }, { "car_shootingbrake_long_v12", 200 },
    { "car_shootingbrake_long_electric", 200 }, { "car_sedan", 300 },
    { "car_sedan_diesel_i4", 100 }, { "car_sedan_diesel_v6", 100 }, { "car_sedan_v8", 100 },
    { "car_sedan_sports_v12", 100 }, { "car_sedan_sports_v6", 100 },
    { "car_sedan_luxury_v6", 100 }, { "car_sedan_electric", 100 },
    { "car_sedan_luxury_electric", 100 }, { "car_sedan_sports_electric", 100 },
    { "car_town", 200 }, { "car_town_diesel", 100 }, { "car_town_budget", 150 },
    { "car_town_budget_superior", 100 }, { "car_town_diesel_budget", 100 }, { "car_coupe", 200 },
    { "car_coupe_diesel_i4", 100 }, { "car_coupe_diesel_v6", 100 }, { "car_coupe_muscle", 100 },
    { "car_coupe_sports_v12", 100 }, { "car_coupe_sports_v6", 100 },
    { "car_coupe_luxury_v6", 100 }, { "car_coupe_electric", 100 },
    { "car_coupe_luxury_electric", 100 }, { "car_coupe_sports_electric", 100 },
    { "car_super_v12", 100 }, { "extended_pickup", 25 }, { "4seat_pickup", 50 }, { "suv", 500 },
    { "suv_electric", 120 }, { "car_mini", 300 }, { "beetle", 500 }, { "pickup", 600 },
    { "hippie_van", 200 }, { "van_full-size", 500 }, { "van_mini", 300 }, { "4x4_car", 250 },
    { "4x4_car_diesel", 250 },
})

replace_vehicle_group("dumpsite_vehicles", {
    { "car", 500 }, { "car_diesel", 250 }, { "car_hatch", 500 }, { "car_hatch_diesel", 250 },
    { "car_luxury", 100 }, { "car_chassis", 1200 }, { "car_micro", 200 },
    { "car_micro_hybrid", 200 }, { "car_micro_electric", 200 }, { "scompact", 50 },
    { "scompact_hybrid", 150 }, { "scompact_electric", 100 }, { "scompact_tandem_stow", 100 },
    { "scompact_tandem_hboard", 100 }, { "scompact_tandem_electric_stow", 100 },
    { "scompact_tandem_electric_hboard", 100 }, { "scompact_tandem_2wheel_stow", 100 },
    { "scompact_tandem_2wheel_hboard", 100 }, { "scompact_tandem_electric_2wheel_stow", 100 },
    { "scompact_tandem_electric_2wheel_hboard", 100 }, { "scompact_tandem_3wheel_stow", 100 },
    { "scompact_tandem_3wheel_hboard", 100 }, { "scompact_tandem_electric_3wheel_stow", 100 },
    { "scompact_tandem_electric_3wheel_hboard", 100 }, { "car_shootingbrake_v8", 200 },
    { "car_shootingbrake_v12", 200 }, { "car_shootingbrake_electric", 200 },
    { "car_shootingbrake_long_v8", 200 }, { "car_shootingbrake_long_v12", 200 },
    { "car_shootingbrake_long_electric", 200 }, { "car_sedan", 300 },
    { "car_sedan_diesel_i4", 100 }, { "car_sedan_diesel_v6", 100 }, { "car_sedan_v8", 100 },
    { "car_sedan_sports_v12", 100 }, { "car_sedan_sports_v6", 100 },
    { "car_sedan_luxury_v6", 100 }, { "car_sedan_electric", 100 },
    { "car_sedan_luxury_electric", 100 }, { "car_sedan_sports_electric", 100 },
    { "car_town", 200 }, { "car_town_diesel", 100 }, { "car_town_budget", 150 },
    { "car_town_budget_superior", 100 }, { "car_town_diesel_budget", 100 }, { "car_coupe", 300 },
    { "car_coupe_diesel_i4", 100 }, { "car_coupe_diesel_v6", 100 }, { "car_coupe_muscle", 100 },
    { "car_coupe_sports_v12", 100 }, { "car_coupe_sports_v6", 100 },
    { "car_coupe_luxury_v6", 100 }, { "car_coupe_electric", 100 },
    { "car_coupe_luxury_electric", 100 }, { "car_coupe_sports_electric", 100 },
    { "car_super_v12", 100 }, { "suv", 400 }, { "car_mini", 250 }, { "car_hybrid", 200 },
    { "rv", 250 }, { "meth_lab", 50 }, { "beetle", 400 }, { "schoolbus", 100 },
    { "flatbed_truck", 200 }, { "cube_van_cheap", 400 }, { "pickup", 500 },
    { "hippie_van", 350 }, { "4x4_car", 250 }, { "4x4_car_diesel", 250 },
})

replace_vehicle_group("campground_vehicles", {
    { "car", 500 }, { "car_diesel", 250 }, { "car_hatch", 475 }, { "car_hatch_diesel", 225 },
    { "car_anmlcmpt", 150 }, { "electric_car", 100 }, { "car_hybrid", 100 },
    { "car_luxury", 50 }, { "car_shootingbrake_v8", 50 }, { "car_shootingbrake_v12", 50 },
    { "car_shootingbrake_electric", 50 }, { "car_shootingbrake_long_v8", 50 },
    { "car_shootingbrake_long_v12", 50 }, { "car_shootingbrake_long_electric", 50 },
    { "car_sedan", 250 }, { "car_sedan_diesel_i4", 150 }, { "car_sedan_diesel_v6", 150 },
    { "car_sedan_v8", 150 }, { "car_sedan_sports_v12", 150 }, { "car_sedan_sports_v6", 150 },
    { "car_sedan_luxury_v6", 150 }, { "car_sedan_electric", 150 },
    { "car_sedan_luxury_electric", 150 }, { "car_sedan_sports_electric", 150 },
    { "car_town", 250 }, { "car_town_diesel", 150 }, { "car_town_budget", 150 },
    { "car_town_budget_superior", 150 }, { "car_town_diesel_budget", 150 }, { "car_coupe", 250 },
    { "car_coupe_diesel_i4", 150 }, { "car_coupe_diesel_v6", 150 }, { "car_coupe_muscle", 150 },
    { "car_coupe_sports_v12", 150 }, { "car_coupe_sports_v6", 150 },
    { "car_coupe_luxury_v6", 150 }, { "car_coupe_electric", 150 },
    { "car_coupe_luxury_electric", 150 }, { "car_coupe_sports_electric", 150 }, { "suv", 800 },
    { "suv_electric", 100 }, { "suv_electric_rack", 100 }, { "bicycle_dirt", 50 },
    { "motorcycle_cross", 75 }, { "motorcycle_enduro", 150 }, { "extended_pickup", 15 },
    { "4seat_pickup", 35 }, { "car_mini", 100 }, { "beetle", 200 }, { "pickup", 700 },
    { "hippie_van", 200 }, { "van_camper", 200 }, { "van_motorhome", 50 }, { "4x4_car", 400 },
    { "4x4_car_diesel", 400 },
})

replace_vehicle_group("forgotten_vehicles", {
    { "car", 500 }, { "car_diesel", 250 }, { "car_hatch", 500 }, { "car_hatch_diesel", 250 },
    { "car_luxury", 100 }, { "car_shootingbrake_v8", 50 }, { "car_shootingbrake_v12", 50 },
    { "car_shootingbrake_electric", 50 }, { "car_shootingbrake_long_v8", 50 },
    { "car_shootingbrake_long_v12", 50 }, { "car_shootingbrake_long_electric", 50 },
    { "car_sedan", 300 }, { "car_sedan_diesel_i4", 150 }, { "car_sedan_diesel_v6", 150 },
    { "car_sedan_v8", 150 }, { "car_sedan_sports_v12", 150 }, { "car_sedan_sports_v6", 150 },
    { "car_sedan_luxury_v6", 150 }, { "car_sedan_electric", 150 },
    { "car_sedan_luxury_electric", 50 }, { "car_sedan_sports_electric", 50 },
    { "car_town", 200 }, { "car_town_diesel", 100 }, { "car_town_budget", 150 },
    { "car_town_budget_superior", 100 }, { "car_town_diesel_budget", 100 }, { "car_coupe", 250 },
    { "car_coupe_diesel_i4", 150 }, { "car_coupe_diesel_v6", 150 }, { "car_coupe_muscle", 150 },
    { "car_coupe_sports_v12", 150 }, { "car_coupe_sports_v6", 150 },
    { "car_coupe_luxury_v6", 150 }, { "car_coupe_electric", 150 },
    { "car_coupe_luxury_electric", 150 }, { "car_coupe_sports_electric", 150 },
    { "car_super_v12", 100 }, { "car_anmlcmpt", 100 }, { "suv", 400 }, { "rv", 200 },
    { "van_motorhome", 50 }, { "car_hybrid", 200 }, { "cube_van_cheap", 200 }, { "pickup", 500 },
    { "hippie_van", 300 },
})

replace_vehicle_group("parkinglotbasic", {
    { "cube_van", 1000 }, { "fridge_van", 750 }, { "car_mini", 375 }, { "beetle", 750 },
    { "car", 500 }, { "car_diesel", 250 }, { "car_hatch", 500 }, { "car_hatch_diesel", 250 },
    { "car_luxury", 200 }, { "car_anmlcmpt", 150 }, { "electric_car", 250 },
    { "car_micro", 200 }, { "car_micro_hybrid", 200 }, { "car_micro_electric", 200 },
    { "scompact", 50 }, { "scompact_hybrid", 150 }, { "scompact_electric", 100 },
    { "scompact_tandem_stow", 100 }, { "scompact_tandem_hboard", 100 },
    { "scompact_tandem_electric_stow", 100 }, { "scompact_tandem_electric_hboard", 100 },
    { "scompact_tandem_2wheel_stow", 100 }, { "scompact_tandem_2wheel_hboard", 100 },
    { "scompact_tandem_electric_2wheel_stow", 100 },
    { "scompact_tandem_electric_2wheel_hboard", 100 }, { "scompact_tandem_3wheel_stow", 100 },
    { "scompact_tandem_3wheel_hboard", 100 }, { "scompact_tandem_electric_3wheel_stow", 100 },
    { "scompact_tandem_electric_3wheel_hboard", 100 }, { "car_shootingbrake_v8", 200 },
    { "car_shootingbrake_v12", 200 }, { "car_shootingbrake_electric", 200 },
    { "car_shootingbrake_long_v8", 200 }, { "car_shootingbrake_long_v12", 200 },
    { "car_shootingbrake_long_electric", 200 }, { "car_sedan", 300 },
    { "car_sedan_diesel_i4", 100 }, { "car_sedan_diesel_v6", 100 }, { "car_sedan_v8", 100 },
    { "car_sedan_sports_v12", 100 }, { "car_sedan_sports_v6", 100 },
    { "car_sedan_luxury_v6", 100 }, { "car_sedan_electric", 100 },
    { "car_sedan_luxury_electric", 100 }, { "car_sedan_sports_electric", 100 },
    { "car_town", 200 }, { "car_town_diesel", 100 }, { "car_town_budget", 150 },
    { "car_town_budget_superior", 100 }, { "car_town_diesel_budget", 100 }, { "car_coupe", 200 },
    { "car_coupe_diesel_i4", 100 }, { "car_coupe_diesel_v6", 100 }, { "car_coupe_muscle", 100 },
    { "car_coupe_sports_v12", 100 }, { "car_coupe_sports_v6", 100 },
    { "car_coupe_luxury_v6", 100 }, { "car_coupe_electric", 100 },
    { "car_coupe_luxury_electric", 100 }, { "car_coupe_sports_electric", 100 },
    { "car_super_v12", 100 }, { "car_hybrid", 500 }, { "hippie_van", 250 }, { "pickup", 25 },
    { "van_full-size", 400 }, { "van_mini", 300 }, { "motorcycle", 500 }, { "superbike", 50 },
    { "motorcycle_3wheel", 50 }, { "motorcycle_3wheel_super", 50 },
    { "motorcycle_sidecart", 300 }, { "underlift_tow_truck", 250 },
})

replace_vehicle_group("golf_carts", {
    { "golf_cart", 100 }, { "golf_cart_4seat", 65 },
})

replace_vehicle_group("workshop_vehicles", {
    { "welding_cart", 30 },
})

replace_vehicle_group("crashed_helicopters", {
    { "helicopter_apache_1a", 1 }, { "helicopter_apache_1b", 4 },
    { "helicopter_apache_1c", 2 }, { "helicopter_osprey_2a", 1 }, { "helicopter_osprey_2b", 4 },
    { "helicopter_osprey_2c", 2 }, { "helicopter_blackhawk_3a", 10 },
    { "helicopter_blackhawk_3b", 40 }, { "helicopter_blackhawk_3c", 20 },
    { "2seater2_Wreck", 4000 }, { "SmallFlier3_Wreck", 4000 }, { "Smallflier1_Wreck", 4000 },
    { "SmallFlier2_Wreck", 4000 }, { "Medevac1_Wreck", 400 }, { "Medevac2_Wreck", 400 },
})

replace_vehicle_group("crashed_helicopters_small", {
    { "helicopter_apache_1a", 1 }, { "helicopter_apache_1b", 4 },
    { "helicopter_apache_1c", 2 }, { "helicopter_blackhawk_3a", 10 },
    { "helicopter_blackhawk_3b", 40 }, { "helicopter_blackhawk_3c", 20 },
    { "2seater2_Wreck", 4000 }, { "SmallFlier3_Wreck", 4000 }, { "Smallflier1_Wreck", 4000 },
    { "SmallFlier2_Wreck", 4000 }, { "Medevac1_Wreck", 400 }, { "Medevac2_Wreck", 400 },
})

replace_vehicle_group("helicopters", {
    { "2seater2", 100 }, { "SmallFlier1", 400 }, { "2seater2_Wreck", 200 },
    { "SmallFlier3_Wreck", 100 }, { "SmallFlier2", 400 }, { "Medevac1", 10 },
    { "Smallflier1_Wreck", 200 }, { "SmallFlier2_Wreck", 200 }, { "Medevac1_Wreck", 10 },
    { "SmallFlier3", 400 }, { "Medevac2", 20 }, { "Medevac2_Wreck", 20 },
})

replace_vehicle_group("helicopters_no_wreck", {
    { "2seater2", 100 }, { "SmallFlier1", 400 }, { "SmallFlier2", 400 }, { "Medevac1", 10 },
    { "SmallFlier3", 400 }, { "Medevac2", 20 },
})

replace_vehicle_group("mil_helicopters", {
    { "Medevac1", 200 }, { "Medevac2", 200 }, { "Medevac1_Wreck", 200 },
    { "Medevac2_Wreck", 200 }, { "helicopter_apache_1a", 2 }, { "helicopter_apache_1b", 4 },
    { "helicopter_apache_1c", 2 }, { "helicopter_osprey_2a", 1 }, { "helicopter_osprey_2b", 4 },
    { "helicopter_osprey_2c", 2 }, { "helicopter_blackhawk_3a", 10 },
    { "helicopter_blackhawk_3b", 40 }, { "helicopter_blackhawk_3c", 20 },
})

replace_vehicle_group("mil_helicopters_small", {
    { "Medevac1", 200 }, { "Medevac2", 200 }, { "Medevac1_Wreck", 200 },
    { "Medevac2_Wreck", 200 }, { "helicopter_apache_1a", 2 }, { "helicopter_apache_1b", 4 },
    { "helicopter_apache_1c", 2 }, { "helicopter_blackhawk_3a", 10 },
    { "helicopter_blackhawk_3b", 40 }, { "helicopter_blackhawk_3c", 20 },
})

replace_vehicle_group("bikeshop", {
    { "bicycle", 1000 }, { "bicycle_electric", 600 }, { "bicycle_dirt", 750 },
    { "unicycle", 50 }, { "scooter", 100 }, { "scooter_electric", 50 }, { "tandem", 300 },
    { "tricycle", 50 },
})

replace_vehicle_group("back_alley", {
    { "bicycle", 800 }, { "autosweeper", 100 }, { "bicycle_electric", 600 },
    { "bicycle_dirt", 750 }, { "scompact", 50 }, { "scompact_hybrid", 150 },
    { "scompact_electric", 100 }, { "scompact_tandem_stow", 50 },
    { "scompact_tandem_hboard", 50 }, { "scompact_tandem_electric_stow", 50 },
    { "scompact_tandem_electric_hboard", 50 }, { "scompact_tandem_2wheel_stow", 50 },
    { "scompact_tandem_2wheel_hboard", 50 }, { "scompact_tandem_electric_2wheel_stow", 50 },
    { "scompact_tandem_electric_2wheel_hboard", 50 }, { "scompact_tandem_3wheel_stow", 50 },
    { "scompact_tandem_3wheel_hboard", 50 }, { "scompact_tandem_electric_3wheel_stow", 50 },
    { "scompact_tandem_electric_3wheel_hboard", 50 }, { "unicycle", 50 }, { "scooter", 100 },
    { "scooter_electric", 50 }, { "tandem", 300 }, { "tricycle", 20 }, { "motorcycle", 200 },
    { "motorcycle_cross", 150 }, { "motorcycle_enduro", 100 }, { "superbike", 100 },
    { "skateboard", 75 }, { "motorcycle_3wheel", 50 }, { "motorcycle_3wheel_super", 50 },
    { "motorcycle_sidecart", 100 }, { "golf_cart", 10 }, { "golf_cart_4seat", 10 },
})

replace_vehicle_group("oa_vg_cs_vehicles", {
    { "electric_car", 100 }, { "suv_electric", 70 }, { "car_luxury", 40 }, { "car_micro", 40 },
    { "car_micro_hybrid", 40 }, { "car_micro_electric", 40 }, { "scompact", 40 },
    { "scompact_hybrid", 40 }, { "scompact_electric", 40 }, { "scompact_tandem_stow", 40 },
    { "scompact_tandem_hboard", 40 }, { "scompact_tandem_electric_stow", 40 },
    { "scompact_tandem_electric_hboard", 40 }, { "scompact_tandem_2wheel_stow", 40 },
    { "scompact_tandem_2wheel_hboard", 40 }, { "scompact_tandem_electric_2wheel_stow", 40 },
    { "scompact_tandem_electric_2wheel_hboard", 40 }, { "scompact_tandem_3wheel_stow", 40 },
    { "scompact_tandem_3wheel_hboard", 40 }, { "scompact_tandem_electric_3wheel_stow", 40 },
    { "scompact_tandem_electric_3wheel_hboard", 40 }, { "car_super_v12", 50 },
})

replace_vehicle_group("showroom_small_vehicles", {
    { "motorcycle", 200 }, { "motorcycle_cross", 150 }, { "motorcycle_enduro", 100 },
    { "superbike", 100 }, { "motorcycle_3wheel", 100 }, { "motorcycle_3wheel_super", 100 },
    { "motorcycle_sidecart", 100 }, { "scooter", 200 }, { "scooter_electric", 200 },
    { "golf_cart", 200 }, { "golf_cart_4seat", 100 },
})

replace_vehicle_group("industrial_transport", {
    { "semi_truck", 200 }, { "truck_trailer", 200 }, { "cube_van", 400 },
    { "cube_van_cheap", 500 }, { "fridge_van", 400 }, { "van_cargo", 300 },
    { "flatbed_truck", 300 }, { "tatra_truck", 200 }, { "pickup", 100 },
})

replace_vehicle_group("industrial_transport_no_truck", {
    { "cube_van", 400 }, { "cube_van_cheap", 500 }, { "fridge_van", 400 },
    { "van_cargo", 300 }, { "tatra_truck", 200 }, { "pickup", 100 },
})

replace_vehicle_group("oa_vg_cd_vehicles", {
    { "car", 1000 }, { "car_diesel", 500 }, { "car_hatch", 1000 }, { "car_hatch_diesel", 500 },
    { "car_luxury", 1000 }, { "electric_car", 500 }, { "car_hybrid", 500 }, { "car_micro", 200 },
    { "car_micro_hybrid", 200 }, { "car_micro_electric", 200 }, { "scompact", 100 },
    { "scompact_hybrid", 100 }, { "scompact_electric", 100 }, { "scompact_tandem_stow", 100 },
    { "scompact_tandem_hboard", 100 }, { "scompact_tandem_electric_stow", 100 },
    { "scompact_tandem_electric_hboard", 100 }, { "scompact_tandem_2wheel_stow", 100 },
    { "scompact_tandem_2wheel_hboard", 100 }, { "scompact_tandem_electric_2wheel_stow", 100 },
    { "scompact_tandem_electric_2wheel_hboard", 100 }, { "scompact_tandem_3wheel_stow", 100 },
    { "scompact_tandem_3wheel_hboard", 100 }, { "scompact_tandem_electric_3wheel_stow", 100 },
    { "scompact_tandem_electric_3wheel_hboard", 100 }, { "car_sedan", 300 },
    { "car_sedan_diesel_i4", 100 }, { "car_sedan_diesel_v6", 100 }, { "car_sedan_v8", 100 },
    { "car_sedan_sports_v12", 100 }, { "car_sedan_sports_v6", 100 },
    { "car_sedan_luxury_v6", 100 }, { "car_sedan_electric", 100 },
    { "car_sedan_luxury_electric", 100 }, { "car_sedan_sports_electric", 100 },
    { "car_town", 200 }, { "car_town_diesel", 100 }, { "car_town_budget", 150 },
    { "car_town_budget_superior", 100 }, { "car_town_diesel_budget", 100 }, { "car_coupe", 200 },
    { "car_coupe_diesel_i4", 100 }, { "car_coupe_diesel_v6", 100 }, { "car_coupe_muscle", 100 },
    { "car_coupe_sports_v12", 100 }, { "car_coupe_sports_v6", 100 },
    { "car_coupe_luxury_v6", 100 }, { "car_coupe_electric", 100 },
    { "car_coupe_luxury_electric", 100 }, { "car_coupe_sports_electric", 100 }, { "suv", 800 },
    { "suv_electric", 200 }, { "car_mini", 400 }, { "beetle", 500 }, { "motorcycle", 200 },
    { "motorcycle_sidecart", 100 }, { "scooter", 200 }, { "scooter_electric", 300 },
    { "pickup", 800 }, { "hippie_van", 200 },
})

replace_vehicle_group("buses", {
    { "bus", 900 }, { "bus_rack", 100 }, { "schoolbus", 100 }, { "bus_tour", 50 },
})

replace_vehicle_group("VETS", {
    { "car", 300 }, { "pickup", 100 }, { "suv", 50 },
})

replace_vehicle_group("parking_garage", {
    { "4x4_car", 100 }, { "4x4_car_diesel", 100 }, { "car_sports_electric", 100 },
    { "car_mini", 375 }, { "car_hybrid", 200 }, { "beetle", 250 }, { "car", 500 },
    { "car_diesel", 250 }, { "car_micro", 100 }, { "car_micro_hybrid", 100 },
    { "car_micro_electric", 100 }, { "scompact", 50 }, { "scompact_hybrid", 50 },
    { "scompact_electric", 50 }, { "scompact_tandem_stow", 50 },
    { "scompact_tandem_hboard", 50 }, { "scompact_tandem_electric_stow", 50 },
    { "scompact_tandem_electric_hboard", 50 }, { "scompact_tandem_2wheel_stow", 50 },
    { "scompact_tandem_2wheel_hboard", 50 }, { "scompact_tandem_electric_2wheel_stow", 50 },
    { "scompact_tandem_electric_2wheel_hboard", 50 }, { "scompact_tandem_3wheel_stow", 50 },
    { "scompact_tandem_3wheel_hboard", 50 }, { "scompact_tandem_electric_3wheel_stow", 50 },
    { "scompact_tandem_electric_3wheel_hboard", 50 }, { "car_shootingbrake_v8", 50 },
    { "car_shootingbrake_v12", 50 }, { "car_shootingbrake_electric", 50 },
    { "car_shootingbrake_long_v8", 50 }, { "car_shootingbrake_long_v12", 50 },
    { "car_shootingbrake_long_electric", 50 }, { "car_sedan", 300 },
    { "car_sedan_diesel_i4", 100 }, { "car_sedan_diesel_v6", 100 }, { "car_sedan_v8", 100 },
    { "car_sedan_sports_v12", 100 }, { "car_sedan_sports_v6", 100 },
    { "car_sedan_luxury_v6", 100 }, { "car_sedan_electric", 100 },
    { "car_sedan_luxury_electric", 100 }, { "car_sedan_sports_electric", 100 },
    { "car_coupe", 200 }, { "car_coupe_diesel_i4", 100 }, { "car_coupe_diesel_v6", 100 },
    { "car_coupe_muscle", 100 }, { "car_coupe_sports_v12", 100 }, { "car_coupe_sports_v6", 100 },
    { "car_coupe_luxury_v6", 100 }, { "car_coupe_electric", 100 },
    { "car_coupe_luxury_electric", 100 }, { "car_coupe_sports_electric", 100 },
    { "car_super_v12", 50 }, { "car_hatch", 750 }, { "car_hatch_diesel", 400 },
    { "car_luxury", 175 }, { "suv", 800 }, { "suv_electric", 100 }, { "suv_electric_rack", 100 },
    { "pickup", 50 }, { "4seat_pickup", 25 }, { "extended_pickup", 15 }, { "car_anmlcmpt", 150 },
    { "electric_car", 250 }, { "hippie_van", 250 }, { "motorcycle", 500 },
    { "motorcycle_enduro", 50 }, { "superbike", 50 }, { "motorcycle_3wheel", 50 },
    { "motorcycle_3wheel_super", 50 }, { "motorcycle_sidecart", 50 },
})

replace_vehicle_group("parking_garage_short", {
    { "car_sports_electric", 100 }, { "car_mini", 375 }, { "car_hybrid", 200 },
    { "beetle", 750 }, { "car", 500 }, { "car_diesel", 250 }, { "car_micro", 200 },
    { "car_micro_hybrid", 200 }, { "car_micro_electric", 200 }, { "scompact", 100 },
    { "scompact_hybrid", 100 }, { "scompact_electric", 100 }, { "scompact_tandem_stow", 100 },
    { "scompact_tandem_hboard", 100 }, { "scompact_tandem_electric_stow", 100 },
    { "scompact_tandem_electric_hboard", 100 }, { "scompact_tandem_2wheel_stow", 100 },
    { "scompact_tandem_2wheel_hboard", 100 }, { "scompact_tandem_electric_2wheel_stow", 100 },
    { "scompact_tandem_electric_2wheel_hboard", 100 }, { "scompact_tandem_3wheel_stow", 100 },
    { "scompact_tandem_3wheel_hboard", 100 }, { "scompact_tandem_electric_3wheel_stow", 100 },
    { "scompact_tandem_electric_3wheel_hboard", 100 }, { "car_shootingbrake_v8", 50 },
    { "car_shootingbrake_v12", 50 }, { "car_shootingbrake_electric", 50 },
    { "car_shootingbrake_long_v8", 50 }, { "car_shootingbrake_long_v12", 50 },
    { "car_shootingbrake_long_electric", 50 }, { "car_sedan", 350 },
    { "car_sedan_diesel_i4", 150 }, { "car_sedan_diesel_v6", 150 }, { "car_sedan_v8", 150 },
    { "car_sedan_sports_v12", 150 }, { "car_sedan_sports_v6", 150 },
    { "car_sedan_luxury_v6", 150 }, { "car_sedan_electric", 150 },
    { "car_sedan_luxury_electric", 150 }, { "car_sedan_sports_electric", 150 },
    { "car_coupe", 250 }, { "car_coupe_diesel_i4", 150 }, { "car_coupe_diesel_v6", 150 },
    { "car_coupe_muscle", 150 }, { "car_coupe_sports_v12", 150 }, { "car_coupe_sports_v6", 150 },
    { "car_coupe_luxury_v6", 150 }, { "car_coupe_electric", 150 },
    { "car_coupe_luxury_electric", 150 }, { "car_coupe_sports_electric", 150 },
    { "car_super_v12", 50 }, { "car_hatch", 350 }, { "car_hatch_diesel", 400 },
    { "car_luxury", 175 }, { "car_anmlcmpt", 150 }, { "electric_car", 250 },
    { "motorcycle", 500 }, { "motorcycle_enduro", 50 }, { "superbike", 50 },
    { "motorcycle_3wheel", 50 }, { "motorcycle_3wheel_super", 50 },
    { "motorcycle_sidecart", 50 },
})

replace_vehicle_group("trains_draisine", {
    { "motorized_draisine_6seats", 500 }, { "motorized_draisine_2seats", 2000 },
})

replace_vehicle_group("oa_vg_wreck", {
    { "car", 1000 }, { "car_diesel", 500 }, { "car_hatch", 500 }, { "car_hatch_diesel", 250 },
    { "car_luxury", 100 }, { "electric_car", 500 }, { "car_hybrid", 400 }, { "car_micro", 100 },
    { "car_micro_hybrid", 100 }, { "car_micro_electric", 100 }, { "scompact", 50 },
    { "scompact_hybrid", 50 }, { "scompact_electric", 50 }, { "scompact_tandem_stow", 50 },
    { "scompact_tandem_hboard", 50 }, { "scompact_tandem_electric_stow", 50 },
    { "scompact_tandem_electric_hboard", 50 }, { "scompact_tandem_2wheel_stow", 50 },
    { "scompact_tandem_2wheel_hboard", 50 }, { "scompact_tandem_electric_2wheel_stow", 50 },
    { "scompact_tandem_electric_2wheel_hboard", 50 }, { "scompact_tandem_3wheel_stow", 50 },
    { "scompact_tandem_3wheel_hboard", 50 }, { "scompact_tandem_electric_3wheel_stow", 50 },
    { "scompact_tandem_electric_3wheel_hboard", 50 }, { "car_sedan", 300 },
    { "car_sedan_diesel_i4", 100 }, { "car_sedan_diesel_v6", 100 }, { "car_sedan_v8", 100 },
    { "car_sedan_sports_v12", 100 }, { "car_sedan_sports_v6", 100 },
    { "car_sedan_luxury_v6", 100 }, { "car_sedan_electric", 100 },
    { "car_sedan_luxury_electric", 100 }, { "car_sedan_sports_electric", 100 },
    { "car_town", 200 }, { "car_town_diesel", 200 }, { "car_town_budget", 200 },
    { "car_town_budget_superior", 200 }, { "car_town_diesel_budget", 200 }, { "car_coupe", 200 },
    { "car_coupe_diesel_i4", 100 }, { "car_coupe_diesel_v6", 100 }, { "car_coupe_muscle", 100 },
    { "car_coupe_sports_v12", 100 }, { "car_coupe_sports_v6", 100 },
    { "car_coupe_luxury_v6", 100 }, { "car_coupe_electric", 100 },
    { "car_coupe_luxury_electric", 100 }, { "car_coupe_sports_electric", 100 }, { "suv", 800 },
    { "suv_electric", 200 }, { "car_mini", 400 }, { "beetle", 500 }, { "motorcycle", 200 },
    { "motorcycle_sidecart", 100 }, { "scooter", 200 }, { "scooter_electric", 300 },
    { "pickup", 800 }, { "hippie_van", 200 }, { "schoolbus", 800 }, { "lux_rv", 800 },
    { "meth_lab", 800 }, { "road_roller", 800 }, { "truck_trailer", 800 }, { "semi_truck", 800 },
    { "flatbed_truck", 800 }, { "semi_truck", 800 }, { "military_cargo_truck", 800 },
    { "military_cargo_truck_b", 800 }, { "humvee_gl", 800 }, { "humvee", 800 },
    { "security_van", 800 }, { "tractor_seed", 800 }, { "tractor_reaper", 800 },
    { "tractor_plow", 800 }, { "cube_van", 800 }, { "fridge_van", 800 }, { "car_mini", 800 },
})

replace_vehicle_group("oa_vg_ts_vehicles", {
    { "car", 2000 }, { "car_diesel", 1000 }, { "car_luxury", 200 }, { "car_hatch", 1000 },
    { "car_hatch_diesel", 500 }, { "electric_car", 500 }, { "car_hybrid", 400 }, { "suv", 800 },
    { "suv_electric", 200 }, { "car_mini", 400 }, { "beetle", 500 }, { "motorcycle", 200 },
    { "motorcycle_cross", 50 }, { "motorcycle_enduro", 50 }, { "motorcycle_sidecart", 100 },
    { "scooter", 200 }, { "scooter_electric", 300 }, { "pickup", 800 }, { "hippie_van", 1000 },
})

replace_vehicle_group("sugar_house_vehicles", {
    { "water_cart", 100 },
})

replace_vehicle_group("pump_station_vehicles", {
    { "car", 750 }, { "car_diesel", 350 }, { "car_luxury", 150 }, { "car_hatch", 1000 },
    { "car_hatch_diesel", 500 }, { "electric_car", 175 }, { "car_micro", 100 },
    { "car_micro_hybrid", 100 }, { "car_micro_electric", 100 }, { "scompact", 50 },
    { "scompact_hybrid", 50 }, { "scompact_electric", 50 }, { "scompact_tandem_stow", 50 },
    { "scompact_tandem_hboard", 50 }, { "scompact_tandem_electric_stow", 50 },
    { "scompact_tandem_electric_hboard", 50 }, { "scompact_tandem_2wheel_stow", 50 },
    { "scompact_tandem_2wheel_hboard", 50 }, { "scompact_tandem_electric_2wheel_stow", 50 },
    { "scompact_tandem_electric_2wheel_hboard", 50 }, { "scompact_tandem_3wheel_stow", 50 },
    { "scompact_tandem_3wheel_hboard", 50 }, { "scompact_tandem_electric_3wheel_stow", 50 },
    { "scompact_tandem_electric_3wheel_hboard", 50 }, { "car_sedan", 350 },
    { "car_sedan_diesel_i4", 150 }, { "car_sedan_diesel_v6", 150 }, { "car_sedan_v8", 150 },
    { "car_sedan_sports_v12", 150 }, { "car_sedan_sports_v6", 150 },
    { "car_sedan_luxury_v6", 150 }, { "car_sedan_electric", 150 },
    { "car_sedan_luxury_electric", 150 }, { "car_sedan_sports_electric", 150 },
    { "car_town", 200 }, { "car_town_diesel", 200 }, { "car_town_budget", 200 },
    { "car_town_budget_superior", 200 }, { "car_town_diesel_budget", 200 }, { "car_coupe", 250 },
    { "car_coupe_diesel_i4", 150 }, { "car_coupe_diesel_v6", 150 }, { "car_coupe_muscle", 150 },
    { "car_coupe_sports_v12", 150 }, { "car_coupe_sports_v6", 150 },
    { "car_coupe_luxury_v6", 150 }, { "car_coupe_electric", 150 },
    { "car_coupe_luxury_electric", 150 }, { "car_coupe_sports_electric", 150 },
    { "car_hybrid", 150 }, { "car_mini", 250 }, { "suv", 800 }, { "suv_electric", 200 },
    { "suv_electric", 50 }, { "flatbed_truck", 800 }, { "cube_van_cheap", 800 },
    { "cube_van", 600 }, { "fridge_van", 600 }, { "pickup", 1000 }, { "policecar", 400 },
    { "ambulance", 300 }, { "fire_truck", 150 },
})

replace_vehicle_group("dealership", {
    { "car", 500 }, { "car_diesel", 250 }, { "car_luxury", 500 }, { "electric_car", 100 },
    { "car_hybrid", 100 }, { "car_micro", 200 }, { "car_micro_hybrid", 200 },
    { "car_micro_electric", 200 }, { "scompact", 100 }, { "scompact_hybrid", 100 },
    { "scompact_electric", 100 }, { "scompact_tandem_stow", 100 },
    { "scompact_tandem_hboard", 100 }, { "scompact_tandem_electric_stow", 100 },
    { "scompact_tandem_electric_hboard", 100 }, { "scompact_tandem_2wheel_stow", 100 },
    { "scompact_tandem_2wheel_hboard", 100 }, { "scompact_tandem_electric_2wheel_stow", 100 },
    { "scompact_tandem_electric_2wheel_hboard", 100 }, { "scompact_tandem_3wheel_stow", 100 },
    { "scompact_tandem_3wheel_hboard", 100 }, { "scompact_tandem_electric_3wheel_stow", 100 },
    { "scompact_tandem_electric_3wheel_hboard", 100 }, { "car_shootingbrake_v8", 50 },
    { "car_shootingbrake_v12", 50 }, { "car_shootingbrake_electric", 50 },
    { "car_shootingbrake_long_v8", 50 }, { "car_shootingbrake_long_v12", 50 },
    { "car_shootingbrake_long_electric", 50 }, { "car_sedan", 350 },
    { "car_sedan_diesel_i4", 150 }, { "car_sedan_diesel_v6", 150 }, { "car_sedan_v8", 150 },
    { "car_sedan_sports_v12", 150 }, { "car_sedan_sports_v6", 150 },
    { "car_sedan_luxury_v6", 150 }, { "car_sedan_electric", 150 },
    { "car_sedan_luxury_electric", 150 }, { "car_sedan_sports_electric", 150 },
    { "car_town", 250 }, { "car_town_diesel", 250 }, { "car_town_budget", 250 },
    { "car_town_budget_superior", 250 }, { "car_town_diesel_budget", 250 }, { "car_coupe", 150 },
    { "car_coupe_diesel_i4", 50 }, { "car_coupe_diesel_v6", 50 }, { "car_coupe_muscle", 50 },
    { "car_coupe_sports_v12", 50 }, { "car_coupe_sports_v6", 50 }, { "car_coupe_luxury_v6", 50 },
    { "car_coupe_electric", 50 }, { "car_coupe_luxury_electric", 50 },
    { "car_coupe_sports_electric", 50 }, { "car_super_v12", 400 }, { "suv", 500 },
    { "suv_electric", 500 }, { "car_mini", 500 }, { "beetle", 200 }, { "motorcycle", 200 },
    { "superbike", 200 }, { "motorcycle_3wheel", 150 }, { "motorcycle_3wheel_super", 150 },
    { "motorcycle_sidecart", 100 }, { "scooter", 100 }, { "scooter_electric", 150 },
    { "pickup", 800 }, { "4seat_pickup", 125 }, { "extended_pickup", 85 }, { "hippie_van", 200 },
    { "van_full-size", 100 }, { "van_full-size_hybrid", 50 }, { "van_mini", 200 },
    { "van_mini_hybrid", 50 }, { "rv", 50 },
})

replace_vehicle_group("park_playground_vehicles", {
    { "ice_cream_cart", 100 }, { "food_cart", 200 }, { "bicycle", 150 },
    { "bicycle_dirt", 125 }, { "tricycle", 5 }, { "skateboard", 25 },
})

replace_vehicle_group("food_carts", {
    { "ice_cream_cart", 100 }, { "food_cart", 200 },
})

replace_vehicle_group("wagons_all", {
    { "gig_carriage", 100 }, { "stagecoach", 100 }, { "covered_wagon", 100 },
    { "uncovered_wagon", 100 },
})

replace_vehicle_group("prison_vehicles", {
    { "policecar", 15 }, { "policesuv", 15 }, { "truck_swat", 5 }, { "bus_prison", 25 },
    { "ambulance", 10 },
})

replace_vehicle_group("cars_only", {
    { "4x4_car", 100 }, { "4x4_car_diesel", 100 }, { "car_sports_electric", 100 },
    { "car_mini", 375 }, { "car_hybrid", 200 }, { "beetle", 750 }, { "car", 1500 },
    { "car_diesel", 750 }, { "car_hatch", 750 }, { "car_hatch_diesel", 400 },
    { "car_hatch_rack", 200 }, { "car_luxury", 500 }, { "suv", 800 }, { "suv_electric", 100 },
    { "suv_electric_rack", 100 }, { "car_anmlcmpt", 150 }, { "electric_car", 750 },
    { "hippie_van", 250 }, { "car_sports", 30 },
})

replace_vehicle_group("small_cars_only", {
    { "car_sports_electric", 50 }, { "car_mini", 375 }, { "beetle", 250 },
    { "car_hatch", 350 }, { "car_hatch_diesel", 150 }, { "car_hatch_rack", 100 },
    { "car_sports", 50 }, { "motorcycle_3wheel", 50 }, { "motorcycle_3wheel_super", 50 },
    { "car_micro", 300 }, { "car_micro_hybrid", 300 }, { "car_micro_electric", 300 },
    { "scompact", 50 }, { "scompact_hybrid", 150 }, { "scompact_electric", 100 },
    { "scompact_tandem_stow", 150 }, { "scompact_tandem_hboard", 150 },
    { "scompact_tandem_electric_stow", 150 }, { "scompact_tandem_electric_hboard", 150 },
    { "scompact_tandem_2wheel_stow", 150 }, { "scompact_tandem_2wheel_hboard", 150 },
    { "scompact_tandem_electric_2wheel_stow", 150 },
    { "scompact_tandem_electric_2wheel_hboard", 150 }, { "scompact_tandem_3wheel_stow", 150 },
    { "scompact_tandem_3wheel_hboard", 150 }, { "scompact_tandem_electric_3wheel_stow", 150 },
    { "scompact_tandem_electric_3wheel_hboard", 150 },
})

replace_vehicle_group("personal_aircraft_small", {
    { "aircanoe", 60 }, { "airboat", 40 },
})

replace_vehicle_group("personal_aircraft_large", {
    { "airship", 100 },
})
