local ccb = require("ccb")
local content = ccb.content

content.add(content.Wound {
    id = "thermal_blister",
    name = ccb.content.text("heat blister"),
    plural_name = "heat blisters",
    description = ccb.content.text("Painful blisters caused by exposure to heat."),
    damage_min = 0,
    damage_max = 0,
    weight = 0,
    per_part_limit = 1,
    pain_min = 3,
    pain_max = 3,
    healing_min_turns = 28800,
    healing_max_turns = 28800,
}
    :limb_score("manip", 0.05)
    :limb_score("block", 0.05)
    :limb_score("move_speed", 0.05))

content.add(content.Wound {
    id = "thermal_burn",
    name = ccb.content.text("severe burn"),
    plural_name = "severe burns",
    description = ccb.content.text("A deep burn that makes it painful to use the affected body part."),
    damage_min = 0,
    damage_max = 0,
    weight = 0,
    per_part_limit = 1,
    pain_min = 10,
    pain_max = 10,
    healing_min_turns = 172800,
    healing_max_turns = 172800,
}
    :limb_score("manip", 0.2)
    :limb_score("block", 0.2)
    :limb_score("move_speed", 0.15))
