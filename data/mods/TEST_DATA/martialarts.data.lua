local ccb = require("ccb")
local t = ccb.content.text_without_extraction

ccb.content.define_technique {
    id = "test_tech_condition_sweep",
    name = t("Test Sweep"),
    unarmed_allowed = true,
    when = "test_tech_condition_sweep",
    down_dur = 2,
    messages = { t("You see if you can sweep %s"), t("<npcname> sees if they can sweep %s") },
    attack_vectors = { "vector_foot_toes" },
}

ccb.content.define_technique {
    id = "test_tech_condition_stun",
    name = t("Test Stun"),
    messages = { t("You see if you can stun %s"), t("<npcname> tries stunning %s") },
    melee_allowed = true,
    when = "test_tech_condition_stun",
    stun_dur = 1,
    weapon_categories = { "MEDIUM_SWORDS" },
    attack_vectors = { "vector_null" },
}

ccb.content.define_technique {
    id = "test_tech_condition_knockback",
    name = t("Test Knockback"),
    messages = { t("You try to toss %s aside"), t("<npcname> tries to toss %s aside") },
    melee_allowed = true,
    when = "test_tech_condition_knockback",
    knockback_dist = 2,
    weapon_categories = { "MACES" },
    attack_vectors = { "vector_null" },
}
