local content = require("ccb").content

do
    local group = content.ItemGroup { id = "bionics_common", kind = "distribution" }
    group:item("fcl_bio_linguistic_coprocessor", 8)
    content.extend_item_group(group)
end

do
    local group = content.ItemGroup { id = "bionics_mil", kind = "distribution" }
    group:item("bio_shock_absorber", 2)
    group:item("fcl_bio_neurosoft_aeronautics", 10)
    group:item("fcl_bio_neurosoft_aircraft_mechanic", 10)
    group:item("fcl_bio_railgun", 5)
    group:item("fcl_bio_melee_counteraction", 10)
    group:item("fcl_bio_melee_optimization_unit", 10)
    group:item("fcl_bio_monowhip", 10)
    group:item("fcl_bio_blood_brain", 10)
    content.extend_item_group(group)
end

do
    local group = content.ItemGroup { id = "fcl_bionics_op", kind = "distribution" }
    group:item("bio_betavoltaic", 5)
    group:item("bio_claws", 10)
    group:item("fcl_bio_missiles", 10)
    group:item("fcl_bio_melee_counteraction", 10)
    group:item("fcl_bio_monowhip", 10)
    group:item("fcl_bio_melee_optimization_unit", 10)
    group:item("fcl_bio_neurosoft_aeronautics", 10)
    group:item("fcl_bio_neurosoft_aircraft_mechanic", 10)
    group:item("fcl_bio_dopamine_stimulators", 10)
    group:item("bio_shock_absorber", 2)
    content.add(group)
end

do
    local group = content.ItemGroup { id = "fcl_bionics_op_or_power", kind = "distribution" }
    group:group("fcl_bionics_op", 10)
    group:item("bio_power_storage_mkII", 10)
    content.add(group)
end

do
    -- What the commandos get.
    local group = content.ItemGroup { id = "bionics_op", kind = "distribution" }
    group:group("fcl_bionics_op", 10)
    group:item("bio_power_storage_mkII", 10)
    group:item("bio_batteries", 10)
    group:item("bio_metabolics", 20)
    group:item("bio_torsionratchet", 20)
    group:item("bio_ups", 10)
    group:item("bio_ears", 10)
    group:item("bio_sunglasses", 10)
    group:item("bio_eye_optic", 10)
    group:item("bio_eye_enhancer", 10)
    group:item("bio_dex_enhancer", 10)
    group:item("bio_str_enhancer", 10)
    group:item("bio_night_vision", 15)
    group:item("bio_infrared", 15)
    group:item("bio_recycler", 20)
    group:item("bio_digestion", 15)
    group:item("bio_evap", 15)
    group:item("bio_water_extractor", 10)
    group:item("bio_armor_head", 10)
    group:item("bio_armor_torso", 10)
    group:item("bio_armor_arms", 10)
    group:item("bio_armor_legs", 10)
    group:item("bio_armor_eyes", 10)
    group:item("bio_targeting", 20)
    group:item("bio_ground_sonar", 10)
    group:item("bio_face_mask", 10)
    group:item("bio_scent_mask", 10)
    group:item("bio_cloak", 10)
    group:item("bio_fingerhack", 15)
    group:item("bio_lockpick", 20)
    group:item("bio_night", 5)
    group:item("bio_nanobots", 20)
    group:item("bio_blood_anal", 10)
    group:item("bio_geiger", 10)
    group:item("bio_radscrubber", 15)
    group:item("bio_ads", 10)
    group:item("bio_ods", 10)
    group:item("bio_uncanny_dodge", 10)
    group:item("bio_laser", 15)
    group:item("bio_emp", 10)
    group:item("bio_emp_armgun", 10)
    group:item("fcl_bio_railgun", 10)
    group:item("bio_flashbang", 15)
    group:item("bio_chain_lightning", 10)
    group:item("bio_time_freeze", 5)
    group:item("bio_teleport", 5)
    group:item("bio_probability_travel", 5)
    group:item("bio_cqb", 5)
    group:item("bio_blade", 5)
    group:item("bio_speed", 5)
    group:item("bio_adrenaline", 15)
    group:item("bio_watch", 10)
    group:item("bio_meteorologist", 10)
    group:item("bio_cable", 10)
    group:item("bio_jointservo", 20)
    group:item("bio_shotgun", 10)
    content.upsert_item_group(group)
end

do
    -- Elite zombie bio-operator offense CBMs.
    local group = content.ItemGroup { id = "bionics_op2_off", kind = "distribution" }
    group:item("bio_blade", 10)
    group:item("bio_chain_lightning", 10)
    group:item("bio_claws", 10)
    group:item("bio_cqb", 10)
    group:item("bio_emp", 10)
    group:item("bio_emp_armgun", 10)
    group:item("bio_flashbang", 10)
    group:item("bio_heat_absorb", 10)
    group:item("bio_laser", 10)
    group:item("fcl_bio_railgun", 10)
    group:item("bio_shotgun", 10)
    group:item("bio_shock", 10)
    group:item("bio_targeting", 10)
    content.add(group)
end

do
    -- Elite zombie bio-operator defense CBMs.
    local group = content.ItemGroup { id = "bionics_op2_def", kind = "distribution" }
    group:item("bio_ads", 10)
    group:item("bio_armor_arms", 10)
    group:item("bio_armor_eyes", 10)
    group:item("bio_armor_head", 10)
    group:item("bio_armor_legs", 10)
    group:item("bio_armor_torso", 10)
    group:item("bio_carbon", 10)
    group:item("bio_cloak", 10)
    group:item("bio_faraday", 10)
    group:item("bio_nanobots", 10)
    group:item("bio_ods", 10)
    group:item("bio_uncanny_dodge", 10)
    content.add(group)
end

do
    -- Elite zombie bio-operator utility CBMs.
    local group = content.ItemGroup { id = "bionics_op2_utl", kind = "distribution" }
    group:item("bio_eye_enhancer", 10)
    group:item("bio_dex_enhancer", 10)
    group:item("bio_int_enhancer", 10)
    group:item("bio_str_enhancer", 10)
    group:item("bio_eye_optic", 10)
    group:item("bio_gills", 10)
    group:item("bio_infrared", 10)
    group:item("bio_memory", 10)
    group:item("bio_night_vision", 10)
    group:item("bio_speed", 10)
    group:item("bio_ups", 10)
    group:item("bio_weight", 10)
    content.add(group)
end

do
    -- Bionics used by technicians.
    local group = content.ItemGroup { id = "bionics_tech", kind = "distribution" }
    group:item("bio_torsionratchet", 20)
    group:item("bio_fuel_cell_gasoline", 10)
    group:item("bio_memory", 20)
    group:item("bio_sunglasses", 20)
    group:item("bio_heatsink", 20)
    group:item("bio_watch", 20)
    group:item("bio_faraday", 20)
    group:item("bio_weight", 20)
    group:item("bio_soporific", 20)
    content.add(group)
end

do
    -- Bionics dropped by substation mini-boss.
    local group = content.ItemGroup { id = "bionics_subs", kind = "distribution" }
    group:item("bio_power_storage", 20)
    group:item("bio_batteries", 20)
    group:item("bio_ups", 15)
    group:item("bio_torsionratchet", 20)
    group:item("bio_sunglasses", 25)
    group:item("bio_dex_enhancer", 12)
    group:item("bio_str_enhancer", 12)
    group:item("bio_infrared", 25)
    group:item("bio_targeting", 20)
    group:item("bio_emp", 20)
    group:item("bio_chain_lightning", 15)
    group:item("bio_adrenaline", 20)
    group:item("bio_ods", 10)
    group:item("bio_weight", 15)
    group:item("fcl_bio_dopamine_stimulators", 15)
    content.add(group)
end

do
    -- High-tech bionics, handy for the harried researcher.  They get access to classified toys too, but only stuff a scientist would have use for.
    local group = content.ItemGroup { id = "bionics_sci", kind = "distribution" }
    group:item("burnt_out_bionic", 60)
    group:item("bio_batteries", 30)
    group:item("bio_power_storage", 30)
    group:item("bio_metabolics", 5)
    group:item("bio_ethanol", 5)
    group:item("bio_ups", 10)
    group:item("bio_torsionratchet", 30)
    group:item("bio_tools", 10)
    group:item("bio_flashlight", 30)
    group:item("bio_lighter", 25)
    group:item("bio_magnet", 20)
    group:item("bio_memory", 15)
    group:item("bio_ears", 10)
    group:item("bio_sunglasses", 10)
    group:item("bio_eye_optic", 10)
    group:item("bio_eye_enhancer", 5)
    group:item("bio_dex_enhancer", 5)
    group:item("bio_int_enhancer", 10)
    group:item("bio_night_vision", 1)
    group:item("bio_infrared", 2)
    group:item("bio_synaptic_regen", 12)
    group:item("bio_gills", 5)
    group:item("bio_climate", 2)
    group:item("bio_heatsink", 2)
    group:item("bio_blood_filter", 10)
    group:item("bio_fingerhack", 2)
    group:item("bio_lockpick", 2)
    group:item("bio_surgical_razor", 8)
    group:item("bio_nanobots", 15)
    group:item("bio_blood_anal", 10)
    group:item("bio_geiger", 15)
    group:item("bio_radscrubber", 10)
    group:item("bio_watch", 40)
    group:item("bio_leukocyte", 15)
    group:item("bio_syringe", 2)
    group:item("bio_jointservo", 10)
    group:item("bio_soporific", 2)
    content.add(group)
end

do
    local group = content.ItemGroup { id = "bionics", kind = "distribution" }
    group:item("bio_shock_absorber", 2)
    group:item("fcl_bio_neurosoft_aeronautics", 10)
    group:item("fcl_bio_neurosoft_aircraft_mechanic", 10)
    group:item("fcl_bio_railgun", 5)
    group:item("fcl_bio_missiles", 10)
    group:item("fcl_bio_linguistic_coprocessor", 10)
    group:item("fcl_bio_dopamine_stimulators", 10)
    content.extend_item_group(group)
end
