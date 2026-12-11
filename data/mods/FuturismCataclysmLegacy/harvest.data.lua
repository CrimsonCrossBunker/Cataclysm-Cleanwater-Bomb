local ccb = require("ccb")

ccb.content.define_harvest {
    id = "fcl_zombie_humanoid_non_message",
    copy_from = "zombie_decay_bone_human_skull",
    extend = {
        drops = {
            { output = "meat_tainted_human", category = "flesh", mass_ratio = 0.25 },
            { output = "blood_tainted_human", category = "blood", mass_ratio = 0.1 },
            { output = "fat_tainted_human", category = "flesh", mass_ratio = 0.08 },
            { output = "tainted_innards_human", category = "offal", mass_ratio = 0.15 },
            { output = "tainted_marrow_human", category = "bone", mass_ratio = 0.005 },
            { output = "sinew", category = "bone", mass_ratio = 0.00035 },
        },
    },
}

ccb.content.define_harvest {
    id = "fcl_zombie_humanoid_burnt_CBM",
    copy_from = "fcl_zombie_humanoid_non_message",
    extend = {
        drops = {
            {
                output = "burnt_out_bionic",
                category = "bionic",
                flags = { "FILTHY", "NO_STERILE", "NO_PACKED" },
                faults = { "fault_bionic_salvaged" },
                skill_quantity = { 1, 1 },
                maximum = 1,
            },
        },
    },
}

ccb.content.define_harvest {
    id = "fcl_mr_bones_burnt_CBM",
    copy_from = "mr_bones",
    extend = {
        drops = {
            {
                output = "burnt_out_bionic",
                category = "bionic",
                flags = { "FILTHY", "NO_STERILE", "NO_PACKED" },
                faults = { "fault_bionic_salvaged" },
                skill_quantity = { 1, 1 },
                maximum = 1,
            },
        },
    },
}

ccb.content.define_harvest {
    id = "CBM_CIV",
    copy_from = "fcl_zombie_humanoid_non_message",
    extend = {
        drops = {
            {
                output = "bio_power_storage",
                category = "bionic",
                flags = { "FILTHY", "NO_STERILE", "NO_PACKED" },
                faults = { "fault_bionic_salvaged" },
            },
            {
                output = "bionics_common",
                category = "bionic_group",
                flags = { "FILTHY", "NO_STERILE", "NO_PACKED" },
                faults = { "fault_bionic_salvaged" },
            },
        },
    },
}

ccb.content.define_harvest {
    id = "CBM_CIV_mr_bones",
    copy_from = "mr_bones",
    extend = {
        drops = {
            {
                output = "bio_power_storage",
                category = "bionic",
                flags = { "FILTHY", "NO_STERILE", "NO_PACKED" },
                faults = { "fault_bionic_salvaged" },
            },
            {
                output = "bionics_common",
                category = "bionic_group",
                flags = { "FILTHY", "NO_STERILE", "NO_PACKED" },
                faults = { "fault_bionic_salvaged" },
            },
        },
    },
}

ccb.content.define_harvest {
    id = "CBM_SUBS",
    copy_from = "fcl_zombie_humanoid_non_message",
    extend = {
        drops = {
            {
                output = "bio_power_storage",
                category = "bionic",
                flags = { "FILTHY", "NO_STERILE", "NO_PACKED" },
                faults = { "fault_bionic_salvaged" },
            },
            {
                output = "bionics_subs",
                category = "bionic_group",
                flags = { "FILTHY", "NO_STERILE", "NO_PACKED" },
                faults = { "fault_bionic_salvaged" },
            },
            {
                output = "bionics_subs",
                category = "bionic_group",
                flags = { "FILTHY", "NO_STERILE", "NO_PACKED" },
                faults = { "fault_bionic_salvaged" },
            },
        },
    },
}

ccb.content.define_harvest {
    id = "CBM_SCI",
    copy_from = "fcl_zombie_humanoid_non_message",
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

ccb.content.define_harvest {
    id = "CBM_TECH",
    copy_from = "fcl_zombie_humanoid_non_message",
    extend = {
        drops = {
            {
                output = "bio_power_storage",
                category = "bionic",
                flags = { "FILTHY", "NO_STERILE", "NO_PACKED" },
                faults = { "fault_bionic_salvaged" },
            },
            {
                output = "bionics_tech",
                category = "bionic_group",
                flags = { "FILTHY", "NO_STERILE", "NO_PACKED" },
                faults = { "fault_bionic_salvaged" },
            },
        },
    },
}

ccb.content.define_harvest {
    id = "CBM_OP",
    copy_from = "fcl_zombie_humanoid_non_message",
    extend = {
        drops = {
            {
                output = "bio_power_storage_mkII",
                category = "bionic",
                flags = { "FILTHY", "NO_STERILE", "NO_PACKED" },
                faults = { "fault_bionic_salvaged" },
            },
            {
                output = "bionics_op",
                category = "bionic_group",
                flags = { "FILTHY", "NO_STERILE", "NO_PACKED" },
                faults = { "fault_bionic_salvaged" },
            },
        },
    },
}

ccb.content.define_harvest {
    id = "CBM_OP2",
    copy_from = "fcl_zombie_humanoid_non_message",
    extend = {
        drops = {
            {
                output = "fcl_bionics_op_or_power",
                category = "bionic_group",
                flags = { "FILTHY", "NO_STERILE", "NO_PACKED" },
                faults = { "fault_bionic_salvaged" },
                skill_quantity = { 1, 1 },
                maximum = 1,
            },
            {
                output = "bionics_op2_off",
                category = "bionic_group",
                flags = { "FILTHY", "NO_STERILE", "NO_PACKED" },
                faults = { "fault_bionic_salvaged" },
            },
            {
                output = "bionics_op2_def",
                category = "bionic_group",
                flags = { "FILTHY", "NO_STERILE", "NO_PACKED" },
                faults = { "fault_bionic_salvaged" },
            },
            {
                output = "bionics_op2_utl",
                category = "bionic_group",
                flags = { "FILTHY", "NO_STERILE", "NO_PACKED" },
                faults = { "fault_bionic_salvaged" },
            },
        },
    },
}

ccb.content.define_harvest {
    id = "CBM_DOG",
    drops = {
        {
            output = "burnt_out_bionic",
            category = "bionic",
            flags = { "FILTHY", "NO_STERILE", "NO_PACKED" },
            faults = { "fault_bionic_salvaged" },
        },
        { output = "meat", category = "flesh", mass_ratio = 0.3 },
        { output = "meat_scrap", category = "flesh", mass_ratio = 0.02 },
        { output = "lung", category = "flesh", mass_ratio = 0.0035 },
        { output = "heart", category = "offal", mass_ratio = 0.01 },
        { output = "liver", category = "offal", mass_ratio = 0.01 },
        { output = "brain", category = "flesh", mass_ratio = 0.005 },
        { output = "sweetbread", category = "flesh", mass_ratio = 0.002 },
        { output = "kidney", category = "offal", mass_ratio = 0.002 },
        { output = "stomach", skill_quantity = { 1, 1 }, maximum = 1, category = "offal" },
        { output = "bone", category = "bone", mass_ratio = 0.15 },
        { output = "sinew", category = "bone", mass_ratio = 0.00035 },
        { output = "raw_fur", category = "skin", mass_ratio = 0.02 },
        { output = "fat", category = "flesh", mass_ratio = 0.07 },
    },
}

ccb.content.define_harvest {
    id = "dissect_CBM_DOG",
    drops = {
        {
            output = "bio_power_storage_mkII",
            category = "bionic",
            flags = { "FILTHY", "NO_STERILE", "NO_PACKED" },
            faults = { "fault_bionic_salvaged" },
        },
        {
            output = "fcl_bionics_op",
            category = "bionic_group",
            flags = { "FILTHY", "NO_STERILE", "NO_PACKED" },
            faults = { "fault_bionic_salvaged" },
        },
    },
}
