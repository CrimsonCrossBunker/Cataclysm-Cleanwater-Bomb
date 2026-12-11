local ccb = require("ccb")

ccb.content.define_monster {
    id = "mon_zombie_scientist",
    copy_from = "mon_zombie_scientist",
    harvest = "CBM_SCI",
    dissect = "dissect_mon_zombie_scientist_xe",
}

ccb.content.define_harvest {
    id = "dissect_mon_zombie_scientist_xe",
    copy_from = "dissect_mon_zombie_scientist_xe",
    extend = {
        drops = {
            {
                output = "bionics_sci",
                category = "bionic_group",
                flags = { "FILTHY", "NO_STERILE", "NO_PACKED" },
                faults = { "fault_bionic_salvaged" },
            },
        },
    },
}
