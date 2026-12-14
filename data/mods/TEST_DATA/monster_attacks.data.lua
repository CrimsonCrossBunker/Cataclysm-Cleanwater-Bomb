local ccb = require("ccb")
local t = ccb.content.text_without_extraction

ccb.content.define_monster_attack {
    kind = "melee",
    id = "test_conditions_1",
    cooldown = 5,
    move_cost = 0,
    damage = { { type = "cut", amount = 0 } },
    effects_require_damage = false,
    when = "test_monster_attack_conditions_1",
    avatar_hit = t("The %1$s tests your %2$s, covering it in acid!"),
    avatar_miss = t("The %1$s tries to test your %2$s, but you dodge!"),
    avatar_no_damage = t("The %1$s tests your %2$s, bouncing off yor armor!"),
}

ccb.content.define_monster_attack {
    kind = "melee",
    id = "TEST_COOLDOWN",
    cooldown = 5,
}
