local ccb = require("ccb")

ccb.content.define_item {
    id = "regional_ca_blouse",
    copy_from = "jacket_army_modern",
    looks_like = "jacket_army_modern",
    name = ccb.content.text("CADPAT combat blouse"),
    description = ccb.content.text("A combat blouse in the CADPAT camouflage pattern."),
}

ccb.content.define_item {
    id = "regional_ca_shirt",
    copy_from = "combat_shirt",
    looks_like = "combat_shirt",
    name = ccb.content.text("CADPAT combat shirt"),
    description = ccb.content.text("A breathable combat shirt with sleeves in CADPAT camouflage."),
}

ccb.content.define_item {
    id = "regional_ca_trousers",
    copy_from = "pants_army",
    looks_like = "pants_army",
    name = ccb.content.plural_text("CADPAT combat trousers", "CADPAT combat trousers"),
    description = ccb.content.text("A pair of military cargo trousers in CADPAT camouflage."),
}

ccb.content.define_item {
    id = "regional_ca_winter_coat",
    copy_from = "winter_jacket_army",
    looks_like = "winter_jacket_army",
    name = ccb.content.text("Canadian Armed Forces cold-weather jacket"),
    description = ccb.content.text("An insulated military jacket patterned in CADPAT camouflage."),
}

ccb.content.define_item {
    id = "regional_ca_winter_trousers",
    copy_from = "winter_pants_army",
    looks_like = "winter_pants_army",
    name = ccb.content.plural_text("Canadian Armed Forces cold-weather trousers", "Canadian Armed Forces cold-weather trousers"),
    description = ccb.content.text("Insulated trousers patterned in CADPAT camouflage."),
}

ccb.content.define_item {
    id = "regional_ca_plate_carrier",
    copy_from = "ballistic_vest_esapi",
    looks_like = "ballistic_vest_esapi",
    name = ccb.content.text("Canadian Armed Forces plate carrier"),
    description = ccb.content.text("A plate carrier in CADPAT camouflage, with pockets for front, back, and side plates."),
    variants = {},
}

ccb.content.define_item {
    id = "regional_ca_patrol_vest",
    copy_from = "level_3_vest",
    looks_like = "level_3_vest",
    name = ccb.content.text("RCMP patrol vest"),
    description = ccb.content.text("A dark duty vest with pockets for protective inserts, marked for RCMP service."),
    color = "dark_gray",
    variants = {},
}

ccb.content.define_item {
    id = "regional_ca_tactical_carrier",
    copy_from = "ballistic_vest_esapi",
    looks_like = "ballistic_vest_esapi",
    name = ccb.content.text("RCMP tactical plate carrier"),
    description = ccb.content.text("A dark plate carrier fitted with attachment points and marked for RCMP tactical teams."),
    color = "dark_gray",
    variants = {},
}

ccb.content.define_item {
    id = "regional_mx_blouse",
    copy_from = "jacket_army_modern",
    looks_like = "jacket_army_modern",
    name = ccb.content.text("Mexican woodland digital combat blouse"),
    description = ccb.content.text("A combat blouse in the Mexican woodland digital camouflage pattern."),
}

ccb.content.define_item {
    id = "regional_mx_shirt",
    copy_from = "combat_shirt",
    looks_like = "combat_shirt",
    name = ccb.content.text("Mexican woodland digital combat shirt"),
    description = ccb.content.text("A breathable combat shirt with sleeves in Mexican woodland digital camouflage."),
}

ccb.content.define_item {
    id = "regional_mx_trousers",
    copy_from = "pants_army",
    looks_like = "pants_army",
    name = ccb.content.plural_text("Mexican woodland digital combat trousers", "Mexican woodland digital combat trousers"),
    description = ccb.content.text("A pair of military cargo trousers in Mexican woodland digital camouflage."),
}

ccb.content.define_item {
    id = "regional_mx_winter_coat",
    copy_from = "winter_jacket_army",
    looks_like = "winter_jacket_army",
    name = ccb.content.text("Mexican armed forces cold-weather jacket"),
    description = ccb.content.text("An insulated military jacket patterned in Mexican woodland digital camouflage."),
}

ccb.content.define_item {
    id = "regional_mx_winter_trousers",
    copy_from = "winter_pants_army",
    looks_like = "winter_pants_army",
    name = ccb.content.plural_text("Mexican armed forces cold-weather trousers", "Mexican armed forces cold-weather trousers"),
    description = ccb.content.text("Insulated trousers patterned in Mexican woodland digital camouflage."),
}

ccb.content.define_item {
    id = "regional_mx_plate_carrier",
    copy_from = "ballistic_vest_esapi",
    looks_like = "ballistic_vest_esapi",
    name = ccb.content.text("Mexican armed forces plate carrier"),
    description = ccb.content.text("A plate carrier in Mexican woodland digital camouflage, with pockets for front, back, and side plates."),
    variants = {},
}

ccb.content.define_item {
    id = "regional_mx_patrol_vest",
    copy_from = "level_3_vest",
    looks_like = "level_3_vest",
    name = ccb.content.text("Mexican police patrol vest"),
    description = ccb.content.text("A dark duty vest with pockets for protective inserts, marked for Mexican police service."),
    color = "dark_gray",
    variants = {},
}

ccb.content.define_item {
    id = "regional_mx_tactical_carrier",
    copy_from = "ballistic_vest_esapi",
    looks_like = "ballistic_vest_esapi",
    name = ccb.content.text("Mexican police tactical plate carrier"),
    description = ccb.content.text("A dark plate carrier fitted with attachment points and marked for Mexican police tactical teams."),
    color = "dark_gray",
    variants = {},
}
