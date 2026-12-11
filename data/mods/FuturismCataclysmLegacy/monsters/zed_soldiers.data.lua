local ccb = require("ccb")

ccb.content.define_monster {
    id = "fcl_abstract_zombie_bio_op",
    abstract = true,
    name = ccb.content.text("zombie bio-operator"),
    description = ccb.content.text("This armored soldier zombie appears to have been some sort of special forces agent.  Its malfunctioning equipment sends out occasional showers of sparks."),
    copy_from = "mon_zombie_base",
    difficulty_adjustment = 5,
    hp = 120,
    speed = 95,
    color = "red_cyan",
    melee_skill = 7,
    melee_dice = 3,
    melee_sides = 6,
    melee_damage = { { type = "electric", amount = 4 } },
    luminance = 4,
    attacks = { { id = "bio_op_takedown", cooldown = 20 } },
    defense = { id = "ZAPBACK", chance = 75 },
    death = { drops = "fcl_mon_zombie_bio_op_death_drops" },
    armor = { bash = 10, cut = 18, bullet = 14, electric = 3 },
    harvest = "fcl_zombie_humanoid_burnt_CBM",
    dissect = "CBM_OP",
    inheritance = {
        add = {
            weakpoint_sets = { "wps_humanoid_body_armor", "wps_humanoid_open_helmet", "wps_humanoid_gasmask" },
            families = { "prof_wp_syn_armored" },
            flags = { "ELECTRIC", "INFRARED_VISION" },
        },
    },
}

ccb.content.define_monster {
    id = "mon_zombie_bio_op",
    copy_from = "fcl_abstract_zombie_bio_op",
}

ccb.content.define_monster {
    id = "mon_zombie_bio_op2",
    copy_from = "fcl_abstract_zombie_bio_op",
    looks_like = "mon_zombie_bio_op",
    name = ccb.content.text("elite zombie bio-operator"),
    description = ccb.content.text("Once a highly trained soldier, various bionics cover this zombie's broken body.  Strangely, it maintains a vague martial arts stance.  Perhaps the residual malfunction of the bionics happened to hijack the twisted nerves of the corpse."),
    difficulty_adjustment = 10,
    hp = 180,
    melee_skill = 8,
    dodge = 4,
    attacks = {
        { id = "bio_op_takedown", cooldown = 18 },
        { id = "BIO_OP_BIOJUTSU", cooldown = 15 },
    },
    dissect = "CBM_OP2",
    armor = { bash = 15, cut = 27, bullet = 14, electric = 3 },
}
