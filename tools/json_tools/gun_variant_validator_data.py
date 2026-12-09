"""Static constants and blacklists for gun_variant_validator.py."""

INHERITED_KEYS = [
    "abstract",
    "id",
    "type",
    "subtypes",
    "name",
    "ammo",
    "flags",
    "volume",
    "weight",
    "modes",
    "barrel_length",
    "ranged_damage",
    "reload",
    "longest_side",
    "linkage",
    "pocket_data",
    "dispersion",
    "recoil",
    "barrel_volume",
    "blackpowder_tolerance",
]
WEIGHT_UNITS = {"kg": 1000, "g": 1}
VOLUME_UNITS = {"L": 1000, "ml": 1}
LENGTH_UNITS = {"mm": 1}
UNIT_KEYS = [
    "weight",
    "volume",
    "barrel_volume",
    "longest_side",
    "barrel_length",
]
UNIT_UNITS = {
    "weight": WEIGHT_UNITS,
    "volume": VOLUME_UNITS,
    "barrel_volume": VOLUME_UNITS,
    "longest_side": LENGTH_UNITS,
    "barrel_length": LENGTH_UNITS,
}
GUNS_BLACKLIST = {
    # Well named, faction-specific weapon, with weird ammo
    "brogyeki",
    "khuunaofaai",
    "exodii_plasma_fan",
    "exodii_plasma_projectile",
    "nl_chem_thrower",
}
AMMO_BLACKLIST = {
    "arrow",
    "bolt",
    "payload",
    "chemical_spray",
    "fishspear",
    "nail",
    "paintball",
    "signal_flare",
    "water",
}
VARIANT_CHECK_BLACKLIST = {
    "pamd68rubik",

}
VARIANT_CHECK_PAIR_BLACKLIST = {
    # FIXME: fix and remove these
    ("pamd68", "pamd68mountable"),
    ("type99", "type99_sniper"),
    ("ithaca37", "remington_1100"),
    ("browning_a5", "benelli_sa"),
    ("m1014", "remington_870_express"),
    # one is semi-auto, another is pump-action,
    # but we do not represent the difference between two meaningfully,
    # except min_cycle_recoil, but this validator do not check it
    # regional service weapons intentionally share base gun statistics
    ("m249", "c9a2"),
    ("m240", "c6a1"),
    ("bren2_556", "fx05_patrol"),
    ("c7a2", "c8a3"),
    ("c7a2", "fx05"),
    ("c8a3", "fx05"),

}
IDENTIFIER_CHECK_BLACKLIST = {
    # FIXME: fix and remove these
    "ar12_shotgun",
    "bigun",
    "fn_fal_semi",
    "gfy_1",
    "hpt3895",
    "m1a",
    "m2carbine",
    "mdrx",
    "rfb_308",
    "srm_1216",
}
NAME_CHECK_BLACKLIST = {
    # FIXME: fix and remove these
    "AT4",
    "atgm_launcher",
    "bbgun",
    "brogyaga",
    "fn_p90",
    "hi_power_40",
    "hptjcp",
    "iwi_tavor_x95_300blk",
    "m1911a1_38super",
    "m2010",
    "m203",
    "m320_mod",
    "mgl",
    "obrez",
    "p226_357sig",
    "p320_357sig",
    "pressin",
    "pseudo_m203",
    "px4_40",
    "raging_bull",
    "scar_l",
    "shotgun_410",
    "sig_40",
    "sig_mcx_rattler_sbr",
    "weatherby_5",
    "win70",
    "xedra_gun",
}
# Stripped from gun/mag names before checking for an identifier
BAD_IDENTIFIERS = [
    "10mm",
    ".22",
    ".30-06",
    ".300",
    ".338",
    ".357",
    ".380",
    ".38 Super",
    ".38",
    ".32",
    ".40",
    ".44",
    ".450",
    ".45",
    ".500",
    ".50",
    "5x50mm",
    "5.7mm",
    "7.7mm",
    "8x40mm",
    "9x19mm",
    "magazine-fed",
    "-round",
    "clip",
    "magazine",
    "stripper",
    "speedloader",
]
# Common tokens that will be rejected
BAD_COMMON_TOKENS = {
    "rifle",
    "carbine",
    "pistol",
    "revolver",
    "shotgun",
    "handgun",
    "five-shooter",
    "six-shooter",
    "SMG",
    "submachine gun",
    "grenade launcher",
    "ing"
}
# Common tokens that are permitted to be below length reqs
SHORT_COMMON_TOKENS = {
    "AI",  # Abbreviation of gun manufacturer
    "AK",  # Common name for a gun family
    "FN",  # Common name for a manufacturer
    "G3",  # Common name for a certain gun
    "M9",  # Common name for a certain gun
}
TYPE_DESCRIPTORS = [
    "automagnum",
    "blunderbuss",
    "cannon",
    "carbine",
    "coilgun",
    # Not great, but weird can get a pass
    "combination gun",
    "derringer",
    "flamethrower",
    "flintlock",
    # Special faction-specific invented weapons get a pass
    "FSP",
    "gatling gun",
    "grenade launcher",
    "hand cannon",
    "handgun",
    "HMG",
    # Special faction-specific invented weapons get a pass
    "HWP",
    "launcher",
    "lever gun",
    "LMG",
    "machine gun",
    "minigun",
    # This is as close as you can get without a giant name
    "operational briefcase",
    "pistol",
    "railgun",
    "revolver",
    "rifle",
    "shotgun",
    "five-shooter",
    "six-shooter",
    "SMG",
    "submachine gun",
    "trenchgun",
]
DUPE_CHECK_BLACKLIST = [
    # {"similar_gun1_id", "similar_gun2_id"},
]
