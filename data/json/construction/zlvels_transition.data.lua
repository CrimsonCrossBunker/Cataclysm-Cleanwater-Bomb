local ccb = require("ccb")

-- Builds a high end of a concrete ramp going up on this level and down on the level above.
ccb.content.define_construction {
    id = "constr_concrete_ramp_high",
    group = "build_high_end_of_a_concrete_ramp",
    pre_note = ccb.content.text("Build a concrete ramp leading to the next z-level above, and the corresponding ramp down leading from the z-level above to this level.  It must be built next to a low end of a ramp to allow moving between z-levels in both directions."),
    category = "DIG",
    required_skills = { { "fabrication", 3 } },
    duration = "150 m",
    tools = { { { "concrete_mix_tool", 125 } } },
    qualities = { { { id = "SMOOTH", level = 2 } } },
    components = { { { "concrete", 5 } }, { { "water", 5 }, { "water_clean", 5 } } },
    pre_checks = { "check_empty", "check_stable", "check_up_OK", "check_nofloor_above", "check_ramp_high" },
    post_terrain = "t_ramp_up_high",
    completion_actions = "done_ramp_high",
}

-- Builds a low end of a concrete ramp going up on this level and down on the level above.
ccb.content.define_construction {
    id = "constr_concrete_ramp_low",
    group = "build_low_end_of_a_concrete_ramp",
    pre_note = ccb.content.text("Build a concrete ramp leading to the next z-level above, and the corresponding ramp down leading from the z-level above to this level.  The high end of a ramp must be built adjacent to allow moving between z-levels in both directions."),
    category = "DIG",
    required_skills = { { "fabrication", 3 } },
    duration = "150 m",
    tools = { { { "concrete_mix_tool", 125 } } },
    qualities = { { { id = "SMOOTH", level = 2 } } },
    components = { { { "concrete", 5 } }, { { "water", 5 }, { "water_clean", 5 } } },
    pre_checks = { "check_empty", "check_stable", "check_up_OK", "check_nofloor_above" },
    post_terrain = "t_ramp_up_low",
    completion_actions = "done_ramp_low",
}

ccb.content.define_construction {
    id = "constr_dig_downstair",
    group = "dig_downstair",
    category = "DIG",
    required_skills = { { "fabrication", 5 }, { "survival", 3 } },
    duration = "420 m",
    qualities = {
        { { id = "AXE", level = 2 }, { id = "SAW_W", level = 1 } },
        { { id = "HAMMER", level = 2 } },
        { { id = "DIG", level = 2 } },
    },
    tools = {
        { { "pickaxe_list", 1, "LIST" }, { "jackhammering_standard_2_5", 7, "LIST" } },
        { { "tool_rope_long", 1, "LIST" } },
    },
    components = {
        { { "2x4", 18 } },
        { { "wood_beam", 2 } },
        { { "nails", 90, "LIST" }, { "nuts_bolts", 90 } },
    },
    byproducts = { { group = "digging_soil_loam_50L", count = 40 } },
    activity_level = "EXTRA_EXERCISE",
    pre_flags = "DIGGABLE",
    pre_checks = "check_down_OK",
    completion_actions = "done_dig_stair",
    turn_action = "do_turn_shovel",
}

-- Builds a high end of an earth ramp going up on this level and down on the level above.
ccb.content.define_construction {
    id = "constr_earth_ramp_high",
    group = "build_high_end_of_an_earth_ramp",
    pre_note = ccb.content.text("Build an earth ramp leading to the next z-level above, and the corresponding ramp down leading from the z-level above to this level.  It must be built next to a low end of a ramp to allow moving between z-levels in both directions."),
    category = "DIG",
    required_skills = { { "fabrication", 3 } },
    duration = "300 m",
    qualities = { { { id = "HAMMER", level = 2 } }, { { id = "DIG", level = 2 } } },
    components = {
        { { "material_soil", 50 } },
        { { "stick", 10 }, { "2x4", 8 }, { "stick_long", 5 } },
        { { "rock", 20 } },
    },
    pre_checks = { "check_empty", "check_stable", "check_up_OK", "check_nofloor_above", "check_ramp_high" },
    post_terrain = "t_earth_ramp_up_high",
    completion_actions = "done_ramp_high",
}

-- Builds a low end of an earth ramp going up on this level and down on the level above.
ccb.content.define_construction {
    id = "constr_earth_ramp_low",
    group = "build_low_end_of_an_earth_ramp",
    pre_note = ccb.content.text("Build an earth ramp leading to the next z-level above, and the corresponding ramp down leading from the z-level above to this level.  The high end of a ramp must be built adjacent to allow moving between z-levels in both directions."),
    category = "DIG",
    required_skills = { { "fabrication", 3 } },
    duration = "300 m",
    qualities = { { { id = "HAMMER", level = 2 } }, { { id = "DIG", level = 2 } } },
    components = {
        { { "material_soil", 50 } },
        { { "stick", 12 }, { "stick_long", 6 }, { "2x4", 6 } },
        { { "rock", 20 } },
    },
    pre_checks = { "check_empty", "check_stable", "check_up_OK", "check_nofloor_above" },
    post_terrain = "t_earth_ramp_up_low",
    completion_actions = "done_ramp_low",
}

ccb.content.define_construction {
    id = "constr_manhole_cover",
    group = "cover_manhole",
    category = "CONSTRUCT",
    required_skills = { { "mechanics", 0 } },
    duration = "1 m",
    components = { { { "manhole_cover", 1 } } },
    pre_terrain = "t_manhole",
    post_terrain = "t_manhole_cover",
}

ccb.content.define_construction {
    id = "constr_mine_downstair",
    group = "mine_downstair",
    category = "DIG",
    required_skills = { { "fabrication", 6 }, { "survival", 4 } },
    duration = "480 m",
    qualities = {
        { { id = "AXE", level = 2 }, { id = "SAW_W", level = 1 } },
        { { id = "HAMMER", level = 2 } },
        { { id = "DIG", level = 2 } },
    },
    tools = {
        { { "pickaxe_list", 1, "LIST" }, { "jackhammering_standard_2_5", 8, "LIST" } },
        { { "tool_rope_long", 1, "LIST" } },
    },
    components = {
        { { "2x4", 18 } },
        { { "wood_beam", 2 } },
        { { "nails", 90, "LIST" }, { "nuts_bolts", 90 } },
    },
    byproducts = { { group = "mining_rock" } },
    activity_level = "EXTRA_EXERCISE",
    pre_checks = "check_down_OK",
    pre_terrain = { "t_rock_floor", "t_rock_floor_no_roof" },
    completion_actions = "done_mine_downstair",
}

-- Helmets are essential because you're digging up and things may fall on you.
ccb.content.define_construction {
    id = "constr_mine_upstair",
    group = "mine_upstair",
    category = "DIG",
    required_skills = { { "fabrication", 6 }, { "survival", 4 } },
    duration = "480 m",
    qualities = {
        { { id = "AXE", level = 2 }, { id = "SAW_W", level = 1 } },
        { { id = "HAMMER", level = 2 } },
        { { id = "DIG", level = 2 } },
    },
    tools = {
        { { "pickaxe_list", 1, "LIST" }, { "jackhammering_standard_2_5", 8, "LIST" } },
        { { "tool_rope_long", 1, "LIST" } },
        { "hat_hard", "firehelmet", "helmet_ball", "helmet_army", "helmet_riot", "tac_helmet" },
    },
    components = {
        { { "2x4", 18 } },
        { { "wood_beam", 2 } },
        { { "nails", 90, "LIST" }, { "nuts_bolts", 90 } },
    },
    pre_checks = "check_up_OK",
    pre_terrain = "t_rock",
    completion_actions = "done_mine_upstair",
    activity_level = "EXTRA_EXERCISE",
}

-- Fix the broken back to normal
ccb.content.define_construction {
    id = "constr_repair_wood_stairs_up",
    group = "repair_wooden_staircase",
    category = "REPAIR",
    required_skills = { { "fabrication", 4 } },
    duration = "60 m",
    qualities = { { { id = "HAMMER", level = 2 } } },
    components = { { { "2x4", 6 } }, { { "nails", 20, "LIST" } }, { { "wood_panel", 3 } } },
    pre_checks = "check_nofloor_above",
    pre_terrain = "t_wood_stairs_up_broken",
    post_terrain = "t_wood_stairs_up",
    completion_actions = "done_wood_stairs",
}

ccb.content.define_construction {
    id = "constr_scaffolding_pipe_down",
    group = "build_scaffolding",
    category = "CONSTRUCT",
    required_skills = { { "fabrication", 3 } },
    duration = "10 m",
    qualities = { { { id = "WRENCH", level = 1 } } },
    components = {
        { { "pipe", 46 } },
        { { "pipe_fittings", 55 } },
        { { "2x4", 4 }, { "wood_panel", 1 } },
        { { "stick", 2 } },
        { { "rope_natural", 2, "LIST" } },
    },
    pre_note = ccb.content.text("Builds another scaffolding level."),
    pre_terrain = "t_scaffolding_pipe_down",
    pre_checks = { "check_up_OK", "check_nofloor_above" },
    post_terrain = "t_scaffolding_pipe_updown",
    completion_actions = "add_matching_down_above",
}

ccb.content.define_construction {
    id = "constr_scaffolding_pipe_up",
    group = "build_scaffolding",
    category = "CONSTRUCT",
    required_skills = { { "fabrication", 3 } },
    duration = "30 m",
    qualities = { { { id = "WRENCH", level = 1 } } },
    components = {
        { { "pipe", 46 } },
        { { "pipe_fittings", 55 } },
        { { "2x4", 4 }, { "wood_panel", 1 } },
        { { "stick", 2 } },
        { { "rope_natural", 2, "LIST" } },
    },
    pre_note = ccb.content.text("Constructs scaffolding on the tile and provides a platform on the Z level above."),
    pre_checks = { "check_empty", "check_up_OK", "check_nofloor_above" },
    completion_actions = "add_roof",
    post_terrain = "t_scaffolding_pipe_up",
}

-- Step 2: complete the half made stairs by putting paneling on it
ccb.content.define_construction {
    id = "constr_wood_stairs_up",
    group = "build_wooden_staircase",
    category = "CONSTRUCT",
    required_skills = { { "fabrication", 6 } },
    duration = "360 m",
    qualities = { { { id = "HAMMER", level = 2 } }, { { id = "SAW_W", level = 2 } } },
    components = { { { "wood_panel", 4 } }, { { "nails", 30, "LIST" } } },
    pre_checks = "check_nofloor_above",
    pre_terrain = "t_wood_stairs_up_half",
    post_terrain = "t_wood_stairs_up",
    completion_actions = "done_wood_stairs",
}

-- Step 1: stairs frame in an empty space
ccb.content.define_construction {
    id = "constr_wood_stairs_up_half",
    group = "build_wooden_staircase",
    category = "CONSTRUCT",
    required_skills = { { "fabrication", 6 } },
    duration = "360 m",
    qualities = { { { id = "HAMMER", level = 2 } } },
    components = { { { "2x4", 12 } }, { { "nails", 24, "LIST" } } },
    pre_checks = { "check_empty", "check_up_OK" },
    post_terrain = "t_wood_stairs_up_half",
}

ccb.content.define_construction {
    id = "remove_scaffolding_pipe_down_above_updown",
    group = "remove_scaffolding",
    category = "CONSTRUCT",
    required_skills = { { "fabrication", 3 } },
    duration = "30 m",
    qualities = { { { id = "WRENCH", level = 1 } } },
    pre_note = ccb.content.text("Removes down scaffolding from directly above the construction tile."),
    pre_terrain = "t_scaffolding_pipe_updown",
    pre_checks = "check_matching_down_above",
    completion_actions = "remove_above",
    post_terrain = "t_scaffolding_pipe_down",
    byproducts = {
        { item = "pipe", count = 46 },
        { item = "pipe_fittings", count = 55 },
        { item = "2x4", count = 4 },
        { item = "stick", count = 2 },
        { item = "rope_30", count = 2 },
    },
}

ccb.content.define_construction {
    id = "remove_scaffolding_pipe_up",
    group = "remove_scaffolding",
    category = "CONSTRUCT",
    required_skills = { { "fabrication", 3 } },
    duration = "30 m",
    qualities = { { { id = "WRENCH", level = 1 } } },
    pre_note = ccb.content.text("Removes scaffolding."),
    pre_terrain = "t_scaffolding_pipe_up",
    pre_checks = "check_matching_down_above",
    completion_actions = "remove_above",
    post_terrain = "t_dirt",
    byproducts = {
        { item = "pipe", count = 46 },
        { item = "pipe_fittings", count = 55 },
        { item = "2x4", count = 4 },
        { item = "stick", count = 2 },
        { item = "rope_30", count = 2 },
    },
}

-- Removes downward stairs (dug, mined, wooden, or building) and restores paired lower stairs/ladder.
ccb.content.define_construction {
    id = "constr_remove_stairs_down",
    group = "remove_stairs",
    category = "DECONSTRUCT",
    required_skills = { { "fabrication", 3 } },
    duration = "120 m",
    using_requirements = { { "wood_removal_standard", 1 } },
    byproducts = {
        { item = "2x4", count = { 8, 12 } },
        { item = "wood_beam", count = { 1, 2 } },
        { item = "nail", charges = { 30, 50 } },
    },
    pre_terrain = { "t_stairs_down", "t_stairs_down_no_roof", "t_wood_stairs_down" },
    pre_checks = "check_z_transition_removable",
    completion_actions = "remove_z_transition",
}

-- Removes upward stairs / mined upstairs and restores paired upper stairs/ladder.
ccb.content.define_construction {
    id = "constr_remove_stairs_up",
    group = "remove_stairs",
    category = "DECONSTRUCT",
    required_skills = { { "fabrication", 3 } },
    duration = "120 m",
    using_requirements = { { "wood_removal_standard", 1 } },
    byproducts = {
        { item = "2x4", count = { 8, 12 } },
        { item = "wood_beam", count = { 1, 2 } },
        { item = "nail", charges = { 30, 50 } },
    },
    pre_terrain = { "t_stairs_up", "t_wood_stairs_up" },
    pre_checks = "check_z_transition_removable",
    completion_actions = "remove_z_transition",
}

-- Removes a single-direction ladder and restores its paired z-level end.
ccb.content.define_construction {
    id = "constr_remove_ladder_single",
    group = "remove_ladder",
    category = "DECONSTRUCT",
    required_skills = { { "fabrication", 2 } },
    duration = "60 m",
    using_requirements = { { "metal_removal_standard", 1 } },
    byproducts = { { item = "mc_steel_chunk", count = { 1, 4 } }, { item = "scrap", count = { 4, 10 } } },
    pre_terrain = { "t_ladder_down", "t_ladder_up" },
    pre_checks = "check_z_transition_removable",
    completion_actions = "remove_z_transition",
}

-- Removes the upper leg of a bidirectional ladder.
ccb.content.define_construction {
    id = "constr_remove_ladder_updown",
    group = "remove_ladder",
    category = "DECONSTRUCT",
    required_skills = { { "fabrication", 2 } },
    duration = "60 m",
    using_requirements = { { "metal_removal_standard", 1 } },
    byproducts = { { item = "mc_steel_chunk", count = { 1, 4 } }, { item = "scrap", count = { 4, 10 } } },
    pre_terrain = "t_ladder_up_down",
    pre_checks = "check_z_transition_removable",
    completion_actions = "remove_z_transition",
}

-- Removes the downward leg of a bidirectional ladder.
ccb.content.define_construction {
    id = "constr_remove_downward_ladder_updown",
    group = "remove_downward_ladder",
    category = "DECONSTRUCT",
    required_skills = { { "fabrication", 2 } },
    duration = "60 m",
    using_requirements = { { "metal_removal_standard", 1 } },
    byproducts = { { item = "mc_steel_chunk", count = { 1, 4 } }, { item = "scrap", count = { 4, 10 } } },
    pre_terrain = "t_ladder_up_down",
    pre_checks = "check_z_transition_removable_down",
    completion_actions = "remove_z_transition_down",
}

-- Removes an earth ramp section and restores paired base/open-air levels.
ccb.content.define_construction {
    id = "constr_remove_earth_ramp",
    group = "remove_ramp",
    category = "DECONSTRUCT",
    required_skills = { { "fabrication", 2 } },
    duration = "120 m",
    qualities = { { { id = "DIG", level = 2 } } },
    byproducts = {
        { item = "material_soil", count = { 20, 40 } },
        { item = "2x4", count = { 2, 6 } },
        { item = "rock", count = { 8, 15 } },
    },
    pre_terrain = { "t_earth_ramp_up_low", "t_earth_ramp_up_high", "t_earth_ramp_down_low", "t_earth_ramp_down_high" },
    pre_checks = "check_z_transition_removable",
    completion_actions = "remove_z_transition",
}

-- Removes a concrete ramp section and restores paired base/open-air levels.
ccb.content.define_construction {
    id = "constr_remove_concrete_ramp",
    group = "remove_ramp",
    category = "DECONSTRUCT",
    required_skills = { { "fabrication", 4 } },
    duration = "120 m",
    using_requirements = { { "concrete_removal_standard", 1 } },
    byproducts = "concrete_deconstruction_results",
    pre_terrain = {
        "t_concrete_ramp_up_low",
        "t_concrete_ramp_up_high",
        "t_concrete_ramp_down_low",
        "t_concrete_ramp_down_high",
    },
    pre_checks = "check_z_transition_removable",
    completion_actions = "remove_z_transition",
}

-- Removes an asphalt road or sidewalk ramp section and restores paired base/open-air levels.
ccb.content.define_construction {
    id = "constr_remove_road_ramp",
    group = "remove_ramp",
    category = "DECONSTRUCT",
    required_skills = { { "fabrication", 4 } },
    duration = "120 m",
    using_requirements = { { "road_removal_standard", 1 } },
    byproducts = "road_deconstruction_results",
    pre_terrain = {
        "t_ramp_up_low",
        "t_ramp_up_high",
        "t_ramp_down_low",
        "t_ramp_down_high",
        "t_sidewalk_ramp_up_low",
        "t_sidewalk_ramp_up_high",
        "t_sidewalk_ramp_down_low",
        "t_sidewalk_ramp_down_high",
    },
    pre_checks = "check_z_transition_removable",
    completion_actions = "remove_z_transition",
}

-- Removes a railroad ramp section and restores paired base/open-air levels.
ccb.content.define_construction {
    id = "constr_remove_railroad_ramp",
    group = "remove_ramp",
    category = "DECONSTRUCT",
    required_skills = { { "fabrication", 3 } },
    duration = "120 m",
    qualities = { { { id = "DIG", level = 2 } }, { { id = "PRY", level = 2 } } },
    byproducts = {
        { item = "rock", count = { 6, 12 } },
        { item = "material_gravel", count = { 4, 8 } },
        { item = "scrap", count = { 2, 6 } },
    },
    pre_terrain = {
        "t_railroad_ramp_up_low",
        "t_railroad_ramp_up_high",
        "t_railroad_ramp_down_low",
        "t_railroad_ramp_down_high",
    },
    pre_checks = "check_z_transition_removable",
    completion_actions = "remove_z_transition",
}

-- Removes a natural downward or upward slope and seals paired ends.
ccb.content.define_construction {
    id = "constr_remove_slope",
    group = "remove_slope",
    category = "DECONSTRUCT",
    required_skills = { { "survival", 2 } },
    duration = "120 m",
    qualities = { { { id = "DIG", level = 2 } } },
    byproducts = {
        { item = "rock", count = { 6, 12 } },
        { item = "material_soil", count = { 10, 25 } },
    },
    pre_terrain = { "t_slope_down", "t_slope_up" },
    pre_checks = "check_z_transition_removable",
    completion_actions = "remove_z_transition",
}
