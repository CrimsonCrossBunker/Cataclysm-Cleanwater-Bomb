local ccb = require("ccb")

ccb.content.define_monster {
    id = "mon_zombie_electric",
    copy_from = "mon_zombie_electric",
    harvest = "fcl_zombie_humanoid_burnt_CBM",
    dissect = "CBM_CIV",
}

ccb.content.define_monster {
    id = "mon_skeleton_electric",
    copy_from = "mon_skeleton_electric",
    harvest = "fcl_mr_bones_burnt_CBM",
    dissect = "CBM_CIV_mr_bones",
}

ccb.content.define_monster {
    id = "mon_zombie_brute_shocker",
    copy_from = "mon_zombie_brute_shocker",
    harvest = "fcl_zombie_humanoid_burnt_CBM",
    dissect = "CBM_SUBS",
}

ccb.content.define_monster {
    id = "mon_zombie_nullfield",
    copy_from = "mon_zombie_nullfield",
    harvest = "fcl_zombie_humanoid_burnt_CBM",
    dissect = "CBM_SUBS",
}
