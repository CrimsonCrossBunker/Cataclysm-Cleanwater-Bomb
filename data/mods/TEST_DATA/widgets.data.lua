local ccb = require("ccb")
local define_widget = ccb.content.define_widget
local t = ccb.content.text_without_extraction
local p = ccb.content.dialogue_predicates
local wc = ccb.content.widget_conditions

local function rad_detect_present()
    return p.any {
        wc.test("worn_flag", "RAD_DETECT"),
        wc.test("wielded_flag", "RAD_DETECT"),
    }
end

define_widget {
    id = "test_activity_clauses",
    separator = ": ",
    label = t("Activity"),
    style = "text",
    clauses = {
        { id = "none", text = t("None"), color = "light_gray", when = wc.compare("activity_level", "==", 0) },
        { id = "light", text = t("Light"), color = "yellow", when = wc.compare("activity_level", "==", 1) },
        { id = "moderate", text = t("Moderate"), color = "yellow", when = wc.compare("activity_level", "==", 2) },
        { id = "brisk", text = t("Brisk"), color = "light_red", when = wc.compare("activity_level", "==", 3) },
        { id = "active", text = t("Active"), color = "light_red", when = wc.compare("activity_level", "==", 4) },
        { id = "extreme", text = t("Extreme"), color = "red", when = wc.compare("activity_level", ">=", 5) },
    },
}

define_widget {
    id = "test_sleepiness_clause_template",
    separator = ": ",
    style = "clause",
    clauses = {
        {
            id = "tired",
            text = t("Tired"),
            color = "yellow",
            when = p.all { wc.compare("sleepiness", ">", 191), wc.compare("sleepiness", "<=", 383) },
        },
        {
            id = "dead_tired",
            text = t("Dead Tired"),
            color = "light_red",
            when = p.all { wc.compare("sleepiness", ">", 383), wc.compare("sleepiness", "<=", 575) },
        },
        {
            id = "exhausted",
            text = t("Exhausted"),
            color = "red",
            when = wc.compare("sleepiness", ">", 575),
        },
    },
}

define_widget {
    id = "test_bp_status_indicator_template",
    separator = ": ",
    style = "clause",
    clauses = {
        { id = "bitten", text = t("bitten"), symbol = "B", color = "yellow", when = p.has_effect("speaker", "bite") },
        { id = "infected", text = t("infected"), symbol = "I", color = "pink", when = p.has_effect("speaker", "infected") },
        { id = "broken", text = t("broken"), symbol = "%", color = "magenta", when = wc.compare("bodypart_health", "==", 0) },
        { id = "splinted", text = t("splinted"), symbol = "=", color = "light_gray", when = wc.test("worn_flag", "SPLINT") },
        { id = "bandaged", text = t("bandaged"), symbol = "+", color = "white", when = p.has_effect("speaker", "bandaged") },
        { id = "disinfected", text = t("disinfected"), symbol = "$", color = "light_green", when = p.has_effect("speaker", "disinfected") },
        {
            id = "bleeding",
            text = t("bleeding"),
            symbol = "b",
            color = "light_red",
            when = p.all { p.has_effect("speaker", "bleed", 1), wc.compare("bodypart_effect_intensity", "<", 11, "bleed") },
        },
        {
            id = "bleeding",
            text = t("bleeding"),
            symbol = "b",
            color = "red",
            when = p.all { p.has_effect("speaker", "bleed", 11), wc.compare("bodypart_effect_intensity", "<", 21, "bleed") },
        },
        {
            id = "bleeding",
            text = t("bleeding"),
            symbol = "b",
            color = "red_red",
            when = p.has_effect("speaker", "bleed", 21),
        },
    },
}

define_widget {
    id = "test_rad_badge_template",
    separator = ": ",
    style = "clause",
    clauses = {
        {
            id = "rad_0",
            text = t(" green "),
            color = "white_green",
            when = p.all {
                wc.compare("item_radiation", "<=", 0, "RAD_DETECT"),
                rad_detect_present(),
            },
        },
        {
            id = "rad_30",
            text = t(" blue "),
            color = "h_white",
            when = p.all {
                wc.compare("item_radiation", "<=", 30, "RAD_DETECT"),
                wc.compare("item_radiation", ">", 0, "RAD_DETECT"),
                rad_detect_present(),
            },
        },
        {
            id = "rad_60",
            text = t(" yellow "),
            color = "i_yellow",
            when = p.all {
                wc.compare("item_radiation", "<=", 60, "RAD_DETECT"),
                wc.compare("item_radiation", ">", 30, "RAD_DETECT"),
                rad_detect_present(),
            },
        },
        {
            id = "rad_120",
            text = t(" orange "),
            color = "red_yellow",
            when = p.all {
                wc.compare("item_radiation", "<=", 120, "RAD_DETECT"),
                wc.compare("item_radiation", ">", 60, "RAD_DETECT"),
                rad_detect_present(),
            },
        },
        {
            id = "rad_240",
            text = t(" red "),
            color = "red_red",
            when = p.all {
                wc.compare("item_radiation", "<=", 240, "RAD_DETECT"),
                wc.compare("item_radiation", ">", 120, "RAD_DETECT"),
                rad_detect_present(),
            },
        },
        {
            id = "rad_500",
            text = t(" black "),
            color = "pink",
            when = p.all {
                wc.compare("item_radiation", ">", 240, "RAD_DETECT"),
                rad_detect_present(),
            },
        },
    },
}

define_widget {
    id = "test_thirst_clause_template",
    separator = ": ",
    style = "clause",
    clauses = {
        { id = "parched", text = t("Parched"), color = "light_red", when = wc.compare("thirst", ">", 520) },
        {
            id = "dehydrated",
            text = t("Dehydrated"),
            color = "light_red",
            when = p.all { wc.compare("thirst", ">", 240), wc.compare("thirst", "<=", 520) },
        },
        {
            id = "very_thirsty",
            text = t("Very thirsty"),
            color = "yellow",
            when = p.all { wc.compare("thirst", ">", 80), wc.compare("thirst", "<=", 240) },
        },
        {
            id = "thirsty",
            text = t("Thirsty"),
            color = "yellow",
            when = p.all { wc.compare("thirst", ">", 40), wc.compare("thirst", "<=", 80) },
        },
        {
            id = "neutral",
            text = "",
            color = "white",
            when = p.all { wc.compare("thirst", ">=", 0), wc.compare("thirst", "<=", 40) },
        },
        {
            id = "slaked",
            text = t("Slaked"),
            color = "green",
            when = p.all { wc.compare("thirst", ">=", -20), wc.compare("thirst", "<", 0) },
        },
        {
            id = "hydrated",
            text = t("Hydrated"),
            color = "green",
            when = p.all { wc.compare("thirst", ">=", -60), wc.compare("thirst", "<", -20) },
        },
        { id = "turgid", text = t("Turgid"), color = "green", when = wc.compare("thirst", "<", -60) },
    },
}

define_widget {
    id = "test_hunger_clause_template",
    separator = ": ",
    style = "clause",
    clauses = {
        { id = "engorged", text = t("Engorged"), color = "red", when = p.has_effect("speaker", "hunger_engorged") },
        { id = "full", text = t("Full"), color = "yellow", when = p.has_effect("speaker", "hunger_full") },
        { id = "satisfied", text = t("Satisfied"), color = "green", when = p.has_effect("speaker", "hunger_satisfied") },
        { id = "blank", text = "", color = "white", when = p.has_effect("speaker", "hunger_blank") },
        { id = "hungry", text = t("Hungry"), color = "yellow", when = p.has_effect("speaker", "hunger_hungry") },
        { id = "very_hungry", text = t("Very hungry"), color = "yellow", when = p.has_effect("speaker", "hunger_very_hungry") },
        { id = "near_starving", text = t("Near starving"), color = "red", when = p.has_effect("speaker", "hunger_near_starving") },
        { id = "starving", text = t("Starving!"), color = "red", when = p.has_effect("speaker", "hunger_starving") },
        { id = "famished", text = t("Famished"), color = "light_red", when = p.has_effect("speaker", "hunger_famished") },
    },
}

define_widget {
    id = "test_move_mode_template",
    separator = ": ",
    style = "clause",
    default_clause = { text = t("bugging out"), symbol = "-", color = "dark_gray" },
    clauses = {
        { id = "run", text = t("running"), symbol = "R", color = "red", when = wc.test("movement_mode", "run") },
        { id = "walk", text = t("walking"), symbol = "W", color = "white", when = wc.test("movement_mode", "walk") },
        { id = "crouch", text = t("crouching"), symbol = "C", color = "light_blue", when = wc.test("movement_mode", "crouch") },
        { id = "prone", text = t("prone"), symbol = "P", color = "green", when = wc.test("movement_mode", "prone") },
    },
}

define_widget {
    id = "test_lighting_template",
    separator = ": ",
    style = "clause",
    clauses = {
        { id = "bright", text = t("bright"), color = "yellow", when = wc.compare("fine_detail_vision_mod", "<=", 1) },
        { id = "cloudy", text = t("cloudy"), color = "white", when = wc.compare("fine_detail_vision_mod", "==", 2) },
        { id = "shady", text = t("shady"), color = "light_gray", when = wc.compare("fine_detail_vision_mod", "==", 3) },
        { id = "dark", text = t("dark"), color = "dark_gray", when = wc.compare("fine_detail_vision_mod", "==", 4) },
        { id = "very dark", text = t("very dark"), color = "black_white", when = wc.compare("fine_detail_vision_mod", ">=", 5) },
    },
}

define_widget {
    id = "test_moon_phase_template",
    separator = ": ",
    style = "clause",
    clauses = {
        { id = "new_moon", text = t("New moon"), color = "white", when = wc.compare("moon_phase", "==", 0) },
        { id = "waxing_crescent", text = t("Waxing crescent"), color = "white", when = wc.compare("moon_phase", "==", 1) },
        { id = "half_moon", text = t("Half moon"), color = "white", when = wc.compare("moon_phase", "==", 2) },
        { id = "waxing_gibbous", text = t("Waxing gibbous"), color = "white", when = wc.compare("moon_phase", "==", 3) },
        { id = "full_moon", text = t("Full moon"), color = "white", when = wc.compare("moon_phase", "==", 4) },
        { id = "waning_gibbous", text = t("Waning gibbous"), color = "white", when = wc.compare("moon_phase", "==", 5) },
        { id = "half_moon", text = t("Half moon"), color = "white", when = wc.compare("moon_phase", "==", 6) },
        { id = "waning_crescent", text = t("Waning crescent"), color = "white", when = wc.compare("moon_phase", "==", 7) },
        { id = "dark_moon", text = t("Dark moon"), color = "white", when = wc.compare("moon_phase", "==", 8) },
    },
}

define_widget {
    id = "test_health_clause_template",
    separator = ": ",
    style = "clause",
    clauses = {
        { id = "horrible", text = t("Horrible"), color = "red", when = wc.compare("health", "<", -100) },
        {
            id = "very_bad",
            text = t("Very bad"),
            color = "light_red",
            when = p.all { wc.compare("health", ">=", -100), wc.compare("health", "<", -50) },
        },
        {
            id = "bad",
            text = t("Bad"),
            color = "yellow",
            when = p.all { wc.compare("health", ">=", -50), wc.compare("health", "<", -10) },
        },
        {
            id = "ok",
            text = t("OK"),
            color = "light_gray",
            when = p.all { wc.compare("health", ">=", -10), wc.compare("health", "<", 10) },
        },
        {
            id = "good",
            text = t("Good"),
            color = "white",
            when = p.all { wc.compare("health", ">=", 10), wc.compare("health", "<", 50) },
        },
        {
            id = "very_good",
            text = t("Very good"),
            color = "green",
            when = p.all { wc.compare("health", ">=", 50), wc.compare("health", "<", 100) },
        },
        { id = "excellent", text = t("Excellent"), color = "light_green", when = wc.compare("health", ">=", 100) },
    },
}

define_widget {
    id = "test_body_temp_template",
    separator = ": ",
    style = "clause",
    clauses = {
        { id = "scorching", text = t("Scorching!"), color = "red", when = wc.compare("body_temp", ">", 9500) },
        {
            id = "very_hot",
            text = t("Very hot!"),
            color = "light_red",
            when = p.all { wc.compare("body_temp", "<=", 9500), wc.compare("body_temp", ">", 8000) },
        },
        {
            id = "warm",
            text = t("warm"),
            color = "yellow",
            when = p.all { wc.compare("body_temp", "<=", 8000), wc.compare("body_temp", ">", 6500) },
        },
        {
            id = "comfortable",
            text = t("Comfortable"),
            color = "green",
            when = p.all { wc.compare("body_temp", "<=", 6500), wc.compare("body_temp", ">", 3500) },
        },
        {
            id = "chilly",
            text = t("Chilly"),
            color = "light_blue",
            when = p.all { wc.compare("body_temp", "<=", 3500), wc.compare("body_temp", ">", 2000) },
        },
        {
            id = "very_cold",
            text = t("Very cold!"),
            color = "cyan",
            when = p.all { wc.compare("body_temp", "<=", 2000), wc.compare("body_temp", ">", 500) },
        },
        { id = "freezing", text = t("Freezing!"), color = "blue", when = wc.compare("body_temp", "<=", 500) },
    },
}

define_widget {
    id = "test_body_temp_delta_template",
    separator = ": ",
    style = "clause",
    default_clause = { text = "", symbol = "-", color = "green" },
    clauses = {
        { id = "rising3", text = t("(Rising!!)"), symbol = "↑↑↑", color = "red", when = wc.compare("body_temp_delta", ">", 4500) },
        {
            id = "rising2",
            text = t("(Rising!)"),
            symbol = "↑↑",
            color = "light_red",
            when = p.all { wc.compare("body_temp_delta", "<=", 4500), wc.compare("body_temp_delta", ">", 3000) },
        },
        {
            id = "rising1",
            text = t("(Rising)"),
            symbol = "↑",
            color = "yellow",
            when = p.all { wc.compare("body_temp_delta", "<=", 3000), wc.compare("body_temp_delta", ">", 1500) },
        },
        {
            id = "falling1",
            text = t("(Falling)"),
            symbol = "↓",
            color = "light_blue",
            when = p.all { wc.compare("body_temp_delta", "<", -1500), wc.compare("body_temp_delta", ">=", -3000) },
        },
        {
            id = "falling2",
            text = t("(Falling!)"),
            symbol = "↓↓",
            color = "cyan",
            when = p.all { wc.compare("body_temp_delta", "<", -3000), wc.compare("body_temp_delta", ">=", -4500) },
        },
        { id = "falling3", text = t("(Falling!!)"), symbol = "↓↓↓", color = "blue", when = wc.compare("body_temp_delta", "<", -4500) },
    },
}

define_widget {
    id = "test_bucket_graph",
    separator = ": ",
    style = "graph",
    label = t("BUCKET"),
    width = 4,
    symbols = "0123",
    fill = "bucket",
}

define_widget {
    id = "test_pool_graph",
    separator = ": ",
    style = "graph",
    label = t("POOL"),
    width = 4,
    symbols = "0123",
    fill = "pool",
}

define_widget {
    id = "test_number_widget",
    separator = ": ",
    label = t("NUM"),
    style = "number",
}

define_widget {
    id = "test_color_number_widget",
    separator = ": ",
    label = t("COLORNUM"),
    style = "number",
    colors = { "c_red", "c_yellow", "c_green" },
}

define_widget {
    id = "test_color_graph_widget",
    separator = ": ",
    label = t("COLORGRAPH"),
    style = "graph",
    width = 5,
    symbols = "-=#",
    colors = { "c_red", "c_yellow", "c_light_green", "c_green" },
}

define_widget {
    id = "test_color_graph_10k_widget",
    separator = ": ",
    label = t("COLORGRAPH"),
    style = "graph",
    width = 10,
    symbols = "-=#",
    fill = "pool",
    colors = { "c_red", "c_light_red", "c_yellow", "c_light_green", "c_green" },
}

define_widget { id = "test_focus_num", separator = ": ", label = t("FOCUS"), variable = "focus", style = "number" }
define_widget { id = "test_mana_num", separator = ": ", label = t("MANA"), variable = "mana", style = "number" }
define_widget { id = "test_morale_num", separator = ": ", label = t("MORALE"), variable = "morale_level", style = "number" }
define_widget { id = "test_sundial_text", separator = ": ", label = t("SKY"), style = "text", variable = "sundial_text" }

define_widget {
    id = "test_rad_badge_text",
    separator = ": ",
    label = t("RADIATION"),
    style = "text",
    default_clause = { text = t("Unknown"), color = "light_gray" },
    copy_from = "test_rad_badge_template",
}

define_widget { id = "test_compass_N_nodir_nowidth", separator = ": ", label = t("N"), variable = "compass_text", style = "text" }
define_widget { id = "test_compass_N_nowidth", separator = ": ", label = t("N"), variable = "compass_text", style = "text", direction = "N" }
define_widget { id = "test_compass_N", separator = ": ", label = t("N"), variable = "compass_text", style = "text", direction = "N", width = 4 }

define_widget {
    id = "test_compass_legend_1",
    separator = ": ",
    style = "text",
    variable = "compass_legend_text",
    width = 0,
    text_align = "left",
    flags = { "W_DYNAMIC_HEIGHT" },
}

define_widget {
    id = "test_compass_legend_3",
    separator = ": ",
    style = "text",
    variable = "compass_legend_text",
    height = 3,
    width = 0,
    text_align = "left",
    flags = { "W_DYNAMIC_HEIGHT" },
}

define_widget {
    id = "test_compass_legend_5",
    separator = ": ",
    style = "text",
    variable = "compass_legend_text",
    height = 5,
    width = 0,
    text_align = "left",
    flags = { "W_DYNAMIC_HEIGHT" },
}

define_widget { id = "test_speed_num", separator = ": ", label = t("SPEED"), variable = "speed", style = "number" }
define_widget { id = "test_stamina_num", separator = ": ", label = t("STAMINA"), variable = "stamina", style = "number" }

define_widget {
    id = "test_stamina_graph",
    separator = ": ",
    label = t("STAMINA"),
    variable = "stamina",
    style = "graph",
    fill = "pool",
    width = 10,
    symbols = "-=#",
}

define_widget { id = "test_sound_num", separator = ": ", label = t("SOUND"), variable = "sound", style = "number" }
define_widget { id = "test_move_num", separator = ": ", label = t("MOVE"), variable = "move", style = "number" }
define_widget { id = "test_move_cost_num", separator = ": ", label = t("MOVE COST"), variable = "move_cost", style = "number" }
define_widget { id = "test_move_mode_text", separator = ": ", label = t("MODE"), style = "text", copy_from = "test_move_mode_template" }
define_widget { id = "test_move_mode_letter", separator = ": ", label = t("MODE"), style = "symbol", copy_from = "test_move_mode_template" }
define_widget { id = "test_move_count_mode_text", separator = ": ", label = t("MOVE/MODE"), variable = "move_count_mode_text", style = "text" }

-- Plain text stat widget, for use in column-layout tests where color tags would interfere
define_widget { id = "test_stat_num", separator = ": ", style = "number" }
define_widget { id = "test_str_num", separator = ": ", label = t("STR"), variable = "stat_str", copy_from = "test_stat_num" }
define_widget { id = "test_dex_num", separator = ": ", label = t("DEX"), variable = "stat_dex", copy_from = "test_stat_num" }
define_widget { id = "test_int_num", separator = ": ", label = t("INT"), variable = "stat_int", copy_from = "test_stat_num" }
define_widget { id = "test_per_num", separator = ": ", label = t("PER"), variable = "stat_per", copy_from = "test_stat_num" }

-- Stat widget with color, to indicate below/at/above normal level
define_widget {
    id = "test_stat_color_num",
    colors = { "c_red", "c_light_red", "c_yellow", "c_light_cyan", "c_light_green", "c_green" },
    separator = ": ",
    style = "number",
}
define_widget { id = "test_str_color_num", separator = ": ", label = t("STR"), variable = "stat_str", copy_from = "test_stat_color_num" }
define_widget { id = "test_dex_color_num", separator = ": ", label = t("DEX"), variable = "stat_dex", copy_from = "test_stat_color_num" }
define_widget { id = "test_int_color_num", separator = ": ", label = t("INT"), variable = "stat_int", copy_from = "test_stat_color_num" }
define_widget { id = "test_per_color_num", separator = ": ", label = t("PER"), variable = "stat_per", copy_from = "test_stat_color_num" }

define_widget {
    id = "test_health_color_num",
    colors = { "c_red", "c_light_red", "c_light_green", "c_green" },
    separator = ": ",
    label = t("Health"),
    variable = "health",
    style = "number",
}

define_widget { id = "test_health_clause", separator = ": ", label = t("Health"), style = "text", copy_from = "test_health_clause_template" }
define_widget { id = "test_weather_text", separator = ": ", label = t("Weather"), variable = "weather_text", style = "text" }
define_widget { id = "test_weather_text_height5", separator = ": ", label = t("Weather"), variable = "weather_text", style = "text", height = 5 }
define_widget { id = "test_weariness_num", separator = ": ", label = t("WEARINESS"), variable = "weariness_level", style = "number" }
define_widget { id = "test_sleepiness_clause", separator = ": ", label = t("Rest"), style = "text", copy_from = "test_sleepiness_clause_template" }

define_widget {
    id = "test_hp_head_graph",
    separator = ": ",
    label = t("HEAD"),
    variable = "bp_hp",
    bodypart = "head",
    style = "graph",
    width = 5,
    symbols = ",\\|",
    fill = "bucket",
}

define_widget { id = "test_hp_head_num", separator = ": ", label = t("HEAD"), variable = "bp_hp", bodypart = "head", style = "number" }
define_widget { id = "test_bp_wetness_head_num", separator = ": ", label = t("HEAD WET"), variable = "bp_wetness", bodypart = "head", style = "number" }
define_widget { id = "test_bp_wetness_torso_num", separator = ": ", label = t("TORSO WET"), variable = "bp_wetness", bodypart = "torso", style = "number" }

define_widget {
    id = "test_status_torso_text",
    separator = ": ",
    label = t("TORSO STATUS"),
    bodypart = "torso",
    style = "text",
    default_clause = { text = t("--") },
    copy_from = "test_bp_status_indicator_template",
}

define_widget {
    id = "test_status_left_arm_text",
    separator = ": ",
    label = t("LEFT ARM STATUS"),
    bodypart = "arm_l",
    style = "text",
    default_clause = { text = t("--") },
    copy_from = "test_bp_status_indicator_template",
}

define_widget { id = "test_status_sym_torso_text", separator = ": ", style = "symbol", label = t("TORSO"), bodypart = "torso", copy_from = "test_bp_status_indicator_template" }
define_widget { id = "test_status_sym_left_arm_text", separator = ": ", style = "symbol", label = t("L ARM"), bodypart = "arm_l", copy_from = "test_bp_status_indicator_template" }

define_widget {
    id = "test_status_legend_text",
    separator = ": ",
    label = t("Status Legend"),
    style = "legend",
    bodyparts = { "head", "torso", "arm_l", "arm_r", "leg_l", "leg_r" },
    copy_from = "test_bp_status_indicator_template",
    width = 0,
    height = 3,
    text_align = "left",
    flags = { "W_LABEL_NONE", "W_DYNAMIC_HEIGHT" },
}

define_widget { id = "test_torso_armor_outer_text", separator = ": ", style = "text", label = t("Torso Armor"), variable = "bp_armor_outer_text", bodypart = "torso" }
define_widget { id = "test_overmap_3x3_text", separator = ": ", variable = "overmap_text", style = "text", width = 3, height = 3 }
define_widget { id = "test_thirst_clause", separator = ": ", label = t("THIRST"), style = "text", copy_from = "test_thirst_clause_template" }
define_widget { id = "test_hunger_clause", separator = ": ", label = t("HUNGER"), style = "text", copy_from = "test_hunger_clause_template" }
define_widget { id = "test_lighting_clause", separator = ": ", label = t("LIGHTING"), style = "text", copy_from = "test_lighting_template" }
define_widget { id = "test_moon_phase_clause", separator = ": ", label = t("MOON"), style = "text", copy_from = "test_moon_phase_template" }
define_widget { id = "test_body_temp_clause", separator = ": ", label = t("Heat"), style = "text", copy_from = "test_body_temp_template" }
define_widget { id = "test_body_temp_delta_text", separator = ": ", label = t("Temp change"), style = "text", copy_from = "test_body_temp_delta_template" }
define_widget { id = "test_body_temp_delta_sym", separator = ": ", label = t("Temp change"), style = "symbol", copy_from = "test_body_temp_delta_template" }

define_widget {
    id = "test_disabled_when_empty",
    separator = ": ",
    label = t("NOT EMPTY"),
    style = "text",
    flags = { "W_DISABLED_WHEN_EMPTY" },
    clauses = {
        { text = t("Text exists"), color = "yellow", when = p.actor_state("speaker", "can_see") },
        { text = "", color = "red", when = p.negate(p.actor_state("speaker", "can_see")) },
    },
}

define_widget {
    id = "test_clause_number",
    separator = ": ",
    style = "number",
    label = t("Num Values"),
    default_clause = { value = 1, color = "dark_gray" },
    clauses = {
        { value = -20, color = "red_red", when = p.negate(p.actor_state("speaker", "can_see")) },
        { value = -10, color = "i_yellow", when = p.actor_state("speaker", "deaf") },
        { value = 0, color = "yellow", when = p.conversation_state("daylight") },
        { value = 10, color = "white_green", when = p.has_trait("speaker", "GOODHEARING") },
        { value = 20, color = "light_green", when = p.has_trait("speaker", "NIGHTVISION") },
    },
}

define_widget {
    id = "test_clause_text",
    separator = ": ",
    style = "text",
    label = t("Text Values"),
    default_clause = { text = t("None"), color = "dark_gray" },
    clauses = {
        { text = t("blind"), color = "red_red", when = p.negate(p.actor_state("speaker", "can_see")) },
        { text = t("deaf"), color = "i_yellow", when = p.actor_state("speaker", "deaf") },
        { text = t("daylight"), color = "yellow", when = p.conversation_state("daylight") },
        { text = t("good hearing"), color = "white_green", when = p.has_trait("speaker", "GOODHEARING") },
        { text = t("good vision"), color = "light_green", when = p.has_trait("speaker", "NIGHTVISION") },
    },
}

define_widget {
    id = "test_clause_sym",
    separator = ": ",
    style = "symbol",
    label = t("Symbol Values"),
    default_clause = { symbol = ".", color = "dark_gray" },
    clauses = {
        { symbol = "<", color = "red_red", when = p.negate(p.actor_state("speaker", "can_see")) },
        { symbol = "-", color = "i_yellow", when = p.actor_state("speaker", "deaf") },
        { symbol = "=", color = "yellow", when = p.conversation_state("daylight") },
        { symbol = "+", color = "white_green", when = p.has_trait("speaker", "GOODHEARING") },
        { symbol = ">", color = "light_green", when = p.has_trait("speaker", "NIGHTVISION") },
    },
}

define_widget {
    id = "test_clause_legend",
    separator = ": ",
    style = "legend",
    label = t("Legend Values"),
    height = 5,
    width = 0,
    default_clause = { text = t("None"), symbol = ".", color = "dark_gray" },
    clauses = {
        { text = t("blind"), symbol = "<", color = "red_red", when = p.negate(p.actor_state("speaker", "can_see")) },
        { text = t("deaf"), symbol = "-", color = "i_yellow", when = p.actor_state("speaker", "deaf") },
        { text = t("daylight"), symbol = "=", color = "yellow", when = p.conversation_state("daylight") },
        { text = t("good hearing"), symbol = "+", color = "white_green", when = p.has_trait("speaker", "GOODHEARING") },
        { text = t("good vision"), symbol = ">", color = "light_green", when = p.has_trait("speaker", "NIGHTVISION") },
    },
    flags = { "W_LABEL_NONE", "W_DYNAMIC_HEIGHT" },
}

define_widget {
    id = "test_weight_clauses_normal",
    separator = ": ",
    label = t("Weight"),
    style = "text",
    clauses = {
        { id = "skeletal", text = t("Skeletal"), color = "red", when = wc.compare("bmi_permil", "<=", 1000) },
        {
            id = "emaciated",
            text = t("Emaciated"),
            color = "light_red",
            when = p.all { wc.compare("bmi_permil", ">", 1000), wc.compare("bmi_permil", "<=", 2000) },
        },
        {
            id = "underweight",
            text = t("Underweight"),
            color = "yellow",
            when = p.all { wc.compare("bmi_permil", ">", 2000), wc.compare("bmi_permil", "<=", 3000) },
        },
        {
            id = "normal",
            text = t("Normal"),
            color = "light_gray",
            when = p.all { wc.compare("bmi_permil", ">", 3000), wc.compare("bmi_permil", "<=", 5000) },
        },
        {
            id = "overweight",
            text = t("Overweight"),
            color = "yellow",
            when = p.all { wc.compare("bmi_permil", ">", 5000), wc.compare("bmi_permil", "<=", 10000) },
        },
        {
            id = "obese",
            text = t("Obese"),
            color = "light_red",
            when = p.all { wc.compare("bmi_permil", ">", 10000), wc.compare("bmi_permil", "<=", 15000) },
        },
        {
            id = "very_obese",
            text = t("Very Obese"),
            color = "red",
            when = p.all { wc.compare("bmi_permil", ">", 15000), wc.compare("bmi_permil", "<=", 20000) },
        },
        { id = "morbidly_obese", text = t("Morbidly Obese"), color = "red", when = wc.compare("bmi_permil", ">", 20000) },
    },
}

define_widget {
    id = "test_weight_clauses_fun",
    separator = ": ",
    label = t("Thiccness"),
    style = "text",
    clauses = {
        { text = t("Skin and Bones"), color = "yellow", when = wc.compare("bmi_permil", "<=", 2000) },
        {
            text = t("Boring"),
            color = "white",
            when = p.all { wc.compare("bmi_permil", ">", 2000), wc.compare("bmi_permil", "<=", 10000) },
        },
        { text = t("C H O N K"), color = "pink", when = wc.compare("bmi_permil", ">", 10000) },
    },
}

define_widget {
    id = "test_stat_panel",
    separator = ": ",
    style = "layout",
    arrange = "columns",
    widgets = { "test_str_num", "test_dex_num", "test_int_num", "test_per_num" },
}

define_widget {
    id = "test_2_column_layout",
    separator = ": ",
    style = "layout",
    arrange = "columns",
    widgets = { "test_move_num", "test_speed_num" },
}

define_widget {
    id = "test_3_column_layout",
    separator = ": ",
    style = "layout",
    arrange = "columns",
    widgets = { "test_move_num", "test_speed_num", "test_focus_num" },
}

define_widget {
    id = "test_4_column_layout",
    separator = ": ",
    style = "layout",
    arrange = "columns",
    widgets = { "test_move_num", "test_speed_num", "test_focus_num", "test_mana_num" },
}

define_widget {
    id = "test_text_widget",
    separator = ": ",
    label = t("CLAUSE"),
    style = "text",
    text = t("Zero"),
}

define_widget {
    id = "test_layout_list",
    separator = ": ",
    style = "layout",
    widgets = { "test_text_widget", "test_pool_graph", "test_number_widget" },
}

define_widget {
    id = "test_layout_rows1",
    separator = ": ",
    style = "layout",
    arrange = "rows",
    widgets = { "test_move_num", "test_speed_num", "test_focus_num", "test_mana_num" },
}

define_widget {
    id = "test_layout_rows2",
    separator = ": ",
    style = "layout",
    arrange = "rows",
    widgets = { "test_str_num", "test_dex_num", "test_int_num", "test_per_num" },
}

define_widget {
    id = "test_layout_rows3",
    separator = ": ",
    style = "layout",
    arrange = "rows",
    widgets = { "test_text_widget", "test_pool_graph", "test_number_widget" },
}

define_widget {
    id = "test_layout_rows_in_columns",
    separator = ": ",
    style = "layout",
    arrange = "columns",
    widgets = { "test_overmap_3x3_text", "test_layout_rows1", "test_layout_rows2" },
}

define_widget {
    id = "test_layout_cols_in_cols",
    separator = ": ",
    style = "layout",
    arrange = "columns",
    widgets = { "test_layout_rows3", "test_layout_rows_in_columns" },
}

define_widget {
    id = "test_bp_bleed_sym_arm_l",
    style = "symbol",
    label = t("LA : "),
    bodypart = "arm_l",
    clauses = {
        {
            id = "bleeding",
            text = t("bleeding"),
            symbol = "│",
            color = "c_light_red_white",
            when = p.all { p.has_effect("speaker", "bleed", 1), wc.compare("bodypart_effect_intensity", "<", 11, "bleed") },
        },
        {
            id = "bleeding",
            text = t("bleeding"),
            symbol = "║",
            color = "c_red_white",
            when = p.all { p.has_effect("speaker", "bleed", 11), wc.compare("bodypart_effect_intensity", "<", 21, "bleed") },
        },
        {
            id = "bleeding",
            text = t("bleeding"),
            symbol = "║",
            color = "c_red_red",
            when = p.has_effect("speaker", "bleed", 21),
        },
    },
}

define_widget {
    id = "test_bp_broken_sym_arm_l",
    style = "symbol",
    width = 1,
    bodypart = "arm_l",
    clauses = {
        { id = "broken", text = t("broken"), symbol = "ℵ", color = "c_red_white", when = wc.compare("bodypart_health", "==", 0) },
        { id = "intact", text = t("intact"), symbol = "‖", color = "c_dark_gray_white", when = wc.compare("bodypart_health", ">", 0) },
    },
}

define_widget {
    id = "test_bp_hpgraph_sym_arm_l",
    style = "graph",
    variable = "bp_hp",
    bodypart = "arm_l",
    width = 5,
    symbols = " ▏▎▍▍▌▋▊▉█",
    fill = "bucket",
    colors = { "c_red_white", "c_light_red_white", "c_yellow_white", "c_light_green_white", "c_green_white" },
}

define_widget {
    id = "test_layout_nopad_nested",
    style = "layout",
    arrange = "columns",
    widgets = { "test_bp_bleed_sym_arm_l", "test_bp_broken_sym_arm_l", "test_bp_hpgraph_sym_arm_l" },
}

define_widget {
    id = "test_row_nopad",
    style = "layout",
    arrange = "rows",
    widgets = { "test_layout_nopad_nested" },
}

-- use sidebar width = 36
define_widget {
    id = "test_layout_nopad",
    style = "layout",
    arrange = "columns",
    separator = "",
    widgets = { "test_row_nopad", "test_row_nopad", "test_row_nopad" },
    flags = { "W_NO_PADDING" },
}

-- use sidebar width = 36
define_widget {
    id = "test_layout_nopad_noflag",
    copy_from = "test_layout_nopad",
    flags = {},
}

define_widget {
    id = "test_custom_var_static_range",
    separator = ": ",
    label = t("FOCUS"),
    variable = "custom",
    custom_handler = "test_widget_custom_var_static_range",
    style = "number",
}

define_widget {
    id = "test_custom_var_dynamic_range",
    separator = ": ",
    label = t("STR"),
    variable = "custom",
    custom_handler = "test_widget_custom_var_dynamic_range",
    copy_from = "test_stat_color_num",
}
