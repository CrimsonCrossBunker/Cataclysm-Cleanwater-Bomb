local ccb = require("ccb")

ccb.content.define_monster {
    id = "mon_secubot_balthazar",
    copy_from = "mon_secubot",
    default_faction = "balthazar",
    aggression = 9,
    aggressive_to_characters = true,
    anger_triggers = { "FRIEND_ATTACKED", "FRIEND_DIED", "HURT" },
    starting_ammo = { ["556"] = 60 },
    pathing = { max_distance = 30, avoid_traps = true },
    death = {
        outcome = { corpse = "BROKEN", on_death = "mon_die_secubot_balthazar_outcome_balthazar_secubot_death" },
    },
}

ccb.content.define_monster {
    id = "mon_turret_rifle_balthazar",
    copy_from = "mon_turret_rifle",
    default_faction = "balthazar",
    aggression = 9,
    aggressive_to_characters = true,
    anger_triggers = { "FRIEND_ATTACKED", "FRIEND_DIED", "HURT" },
    starting_ammo = { ["556"] = 1600 },
    death = {
        outcome = { corpse = "BROKEN", on_death = "mon_die_turret_rifle_balthazar_outcome_balthazar_turret_death" },
    },
}
