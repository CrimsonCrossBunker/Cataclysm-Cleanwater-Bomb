local ccb = require("ccb")

return {
    {
        id = "PALS_LARGE",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This item will <good>attach directly</good> to <info>load bearing vests</info>, taking a <bad>large amount of space</bad>."),
    },
    -- 25% chance to protect against fear_paralyze monster attack.
    {
        id = "PSYSHIELD_PARTIAL",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This gear <good>keeps out</good> the <info>mind control rays</info>."),
    },
    {
        id = "RAD_DETECT",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This item can <good>detect</good> dangerous levels of <info>radiation</info>."),
    },
    {
        id = "RAD_PROOF",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This clothing <good>completely protects</good> you from <info>radiation</info>."),
        calls = { { "conflicts_with", "RAD_RESIST" } },
    },
    {
        id = "RAD_RESIST",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This clothing <good>partially protects</good> you from <info>radiation</info>."),
        calls = { { "conflicts_with", "RAD_PROOF" } },
    },
    {
        id = "RAD_STERILIZED",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("Sterilized using radiation, so it's <good>safe to eat</good>."),
    },
    {
        id = "REQUIRES_BALANCE",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This gear requires careful balance to use.  Being hit while wearing it could make you <bad>fall down</bad>."),
    },
    "ROLLER_ONE",
    "ROLLER_INLINE",
    "ROLLER_QUAD",
    {
        id = "TWO_WAY_RADIO",
        info = ccb.content.text("This item can be used to communicate with radio waves."),
    },
    {
        id = "PERFECT_LOCKPICK",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This item can be used to <info>pick locks</info> with <good>zero effort</good>."),
    },
    -- Prevents the covered body-part(s) from getting wet in the rain.
    {
        id = "RAINPROOF",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This clothing is designed to keep you <info>dry</info> in the rain."),
    },
    -- Prevents the player from wielding a weapon two-handed, forcing one-handed use if the weapon permits it.
    "RESTRICT_HANDS",
    -- Prevents the item from participating in the encumbrance system when worn.
    {
        id = "SEMITANGIBLE",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("It seems <info>partially intangible</info>, and can occupy the same space as other things when worn."),
    },
    {
        id = "SHEATH_AXE",
        restriction = ccb.content.text("Item must fit in an axe sheath"),
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This item can <info>fit in an axe sheath</info> of the appropriate size."),
    },
    {
        id = "SHEATH_KNIFE",
        restriction = ccb.content.text("Item must fit in a sheath"),
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This item can <info>fit in a sheath</info> of the appropriate size."),
    },
    {
        id = "SHEATH_SWORD",
        restriction = ccb.content.text("Item must fit in a scabbard"),
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This item can <info>fit in a scabbard</info> of the appropriate size."),
    },
    {
        id = "SHEATH_SPEAR",
        restriction = ccb.content.text("Item must attach to a spear strap"),
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This item can <info>attach to a spear strap</info> of the appropriate size."),
    },
    {
        id = "SHEATH_BOW",
        restriction = ccb.content.text("Item must fit in a bow sling"),
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This item can <info>fit in a bow sling</info> of the appropriate size."),
    },
    -- This item can be stored in a bag of the appropriate size.
    "SHEATH_GOLF",
    -- Undergarment layer.
    {
        id = "SKINTIGHT",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This clothing <info>lies close</info> to the skin."),
    },
    {
        id = "SLEEP_AID",
        info = ccb.content.text("This item provides comfort during sleep."),
    },
    "SLEEP_AID_CONTAINER",
    "REVIVE_SPECIAL",
    {
        id = "STURDY",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This clothing will <good>protect</good> you from harm and withstand <info>a lot of abuse</info>."),
        inherit = false,
        calls = { { "conflicts_with", "FRAGILE" } },
    },
    -- Hardcoded application/removal.
    "FAULT_ON_COMPLETION",
    -- Prevents glaring when in sunlight.
    {
        id = "SUN_GLASSES",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This clothing keeps the <info>glare</info> out of your eyes."),
    },
    -- Allows you to see much further under water.
    {
        id = "SWIM_GOGGLES",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This clothing allows you to <good>see much further</good> <info>under water</info>."),
    },
    {
        id = "THERMOMETER",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This gear is equipped with an <info>accurate thermometer</info>."),
    },
    -- Can be made to fit via tailoring.
    "VARSIZE",
    -- Layer for belts and other things worn on the waist.
    {
        id = "WAIST",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This gear is worn on or around your <info>waist</info>."),
    },
    -- Acts as a watch and allows the player to see actual time.
    {
        id = "WATCH",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This gear allows to see <info>actual time</info>."),
    },
    -- Prevents the covered body-part(s) from getting wet in any circumstance.
    {
        id = "WATERPROOF",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This clothing <info>won't let water through</info>.  Even if you jump into a river."),
    },
    -- Prevents the item from making the body part count as unfriendly to water and thus causing negative morale from being wet.
    {
        id = "WATER_FRIENDLY",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This clothing <good>performs well</good> even when <info>soaking wet</info>.  This can feel good."),
    },
    -- Glare lasts twice as long.
    "HIGH_GLARE",
    {
        id = "ITEM_BROKEN",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This item was broken and <bad>won't activate anymore</bad>."),
    },
    {
        id = "WATER_BREAK",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This item <bad>will get broken</bad> by water."),
    },
    {
        id = "WATER_BREAK_ACTIVE",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This item <bad>will get broken</bad> by water if it gets <info>submerged while active</info>."),
    },
    {
        id = "WATER_DISSOLVE",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This item <bad>will get dissolved</bad> in water."),
    },
    "WET",
    -- Allows power armor to be worn with compatible armors like ear plugs and mouthpieces.
    {
        id = "POWERARMOR_COMPATIBLE",
        info = ccb.content.text("This item can be worn simultaneously with power armor."),
    },
    "ZERO_WEIGHT",
    {
        id = "ZOOM",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This item can be used to <good>better</good> see <info>things far away</info>."),
    },
    {
        id = "furred",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This clothing has a fur lining sewn into it to <good>increase</good> its overall <info>warmth</info>."),
    },
    {
        id = "kevlar_padded",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This gear has Kevlar inserted into strategic locations to <good>increase protection</good> with some <bad>increase to encumbrance</bad>."),
    },
    {
        id = "leather_padded",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This gear has certain parts padded with leather to <good>increase protection</good> with moderate <bad>increase to encumbrance</bad>."),
    },
    {
        id = "steel_padded",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This gear has certain parts padded with steel to <good>increase protection</good> with moderate <bad>increase to encumbrance</bad>."),
    },
    {
        id = "wooled",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This clothing has a wool lining sewn into it to <good>increase</good> its overall <info>warmth</info>."),
    },
    -- This gun wont train marksmanship when fired.  Used in Aftershock smart guns.
    "WONT_TRAIN_MARKSMANSHIP",
    -- Used in Aftershock gene editing.
    "GENE_TECH",
    {
        id = "NANOFAB_REPAIR",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This item has a holographic patch that reflects the light oddly.  It was constructed in a nanofabricator and can be <info>repaired in one</info>."),
    },
    {
        id = "NANOFAB_TEMPLATE",
        info = ccb.content.text("This item contains a nanofabricator recipe."),
    },
    {
        id = "NANOFAB_TEMPLATE_SINGLE_USE",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This template is copy protected and will be <bad>destroyed</bad> after a single use."),
    },
    {
        id = "BIONIC_FAULTY",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This bionic is <bad>faulty</bad>."),
    },
    {
        id = "BIONIC_POWER_SOURCE",
        info = ccb.content.text("This bionic provides power."),
    },
    -- This bionic only has a function when activated, else it causes its effect every turn.
    "BIONIC_TOGGLED",
    -- This bionic is a gun bionic and activating it will fire it.  Prevents all other activation effects.
    "BIONIC_GUN",
    -- This bionic is a weapon bionic and activating it will create (or destroy) bionic's fake_item in user's hands.  Prevents all other activation effects.
    "BIONIC_WEAPON",
    -- Built-in C++ character/bionic flags referenced by bionic definitions across dda and bundled mods.
    "BIONIC_REMOVABLE",
    "BIONIC_SHOCKPROOF",
    "BIONIC_SLEEP_FRIENDLY",
    "CBQ_LEARN_BONUS",
    "EMP_ENERGYDRAIN_IMMUNE",
    "EYE_MEMBRANE",
    "GLARE_RESIST",
    "HEATSINK",
    "IMMUNE_HEARING_DAMAGE",
    "IMMUNE_SPOIL",
    "NIGHT_VISION",
    "NO_SCENT",
    "PARAIMMUNE",
    "SAFECRACK_NO_TOOL",
    "STOP_SLEEP_DEPRIVATION",
    {
        id = "BIONIC_ARMOR_INTERFACE",
        info = ccb.content.text("This bionic can provide power to powered armor."),
    },
    -- This makes the spell's effects permanent.
    "PERMANENT",
    -- Spellcasting never fails for this spell
    "NO_FAIL",
    -- Spellcasting never shows any messages for this spell
    "HIDDEN_SPELL",
    -- This makes the spell's Area of Effect ignore walls.
    "IGNORE_WALLS",
    -- You can cast spells with this item in your hand.
    "MAGIC_FOCUS",
    -- This makes the spell's summoned monster always hostile.  Note that the spell needs to be a summon spell for this to do anything.
    "HOSTILE_SUMMON",
    -- This makes the spell's summoned monster hostile 50% of the time.  Note that the spell needs to be a summon spell for this to do anything.
    "HOSTILE_50",
    -- The spell makes no sound at its point of impact.
    "SILENT",
    -- This spell is much louder at its point of impact.
    "LOUD",
    -- The caster must speak in order to cast the spell.  More mouth encumbrance increases failure percent, and the caster speaks when casting.
    "VERBAL",
    -- The spell requires arm movement to cast.  Arm encumbrance affects failure percentage and casting time.
    "SOMATIC",
    -- The spell does not require hands in order to cast it.  Encumbrance penalties on hands are nullified.
    "NO_HANDS",
    -- This spell does not require leg movement in order to be cast.  All encumbrance penalties for legs are nullified.
    "NO_LEGS",
    -- This spell requires focus to cast.  The lower your focus, the higher failure rate to cast.
    "CONCENTRATE",
    -- Chooses a spell at random to cast from extra_effects.  See MAGIC.md for details
    "WONDER",
    -- A spell extra effects are cast before the main spell.  See MAGIC.md for details
    "EXTRA_EFFECTS_FIRST",
    -- pain altering spells can't be resisted (like with the deadened trait)
    "PAIN_NORESIST",
    -- Allows summoned monsters to drop their usual death drops.  Otherwise, summoned monsters drop nothing on death.
    "SPAWN_WITH_DEATH_DROPS",
    -- The character is in a form other than their natural one due to some preternatural effect.
    "TEMPORARY_SHAPESHIFT",
    -- Due to shapeshifting, the character is size Tiny.
    "SHAPESHIFT_SIZE_TINY",
    -- Due to shapeshifting, the character is size Small.
    "SHAPESHIFT_SIZE_SMALL",
    -- Due to shapeshifting, the character is size Large.
    "SHAPESHIFT_SIZE_LARGE",
    -- Due to shapeshifting, the character is size Huge.
    "SHAPESHIFT_SIZE_HUGE",
    -- Due to shapeshifting, the character lacks humanoid hands.
    "TEMPORARY_SHAPESHIFT_NO_HANDS",
    -- Used to tag armor that is part of the character's new form to apply other flags.
    {
        id = "SHAPESHIFTED_ARMOR",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This item is currently <good>part of your form</good> and <bad>will not protect you</bad>."),
    },
    -- Prevents armor from protecting the character.
    "INTANGIBLE_ARMOR",
    -- Due to mutation, your hands (or paws etc) are not suitable to use firearms.
    "HANDS_CANNOT_USE_FIREARMS",
    -- This mutation does not count toward thresholds at all.
    "NON_THRESH",
    -- Applies robust genetic bonus - mutations give only 1 unit of instability for all traits instead of 1 unit for your current tree, and 2 for any outer tree.
    "ROBUST_GENETIC",
    -- For some reason you're unable to use a computer terminal.
    "CANNOT_USE_COMPUTERS",
    -- If food gives any health bonus or penalty, having this flag would prevent you from receiving such.
    "SKIP_HEALTH",
    -- Contains hallucinogenic compounds from foraged foods.
    {
        id = "HIDDEN_HALLU",
        craft_inherit = true,
    },
    -- Contains poisonous compounds from foraged foods.
    {
        id = "HIDDEN_POISON",
        craft_inherit = true,
    },
    -- Has a bad taste or texture that can't be covered up through cooking.
    {
        id = "BAD_TASTE",
        craft_inherit = true,
        taste_modifier = -5,
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This food is <bad>unappetizing</bad> in a way that <bad>can't be covered up by most cooking</bad>."),
    },
    -- Decreases calories as they appear in JSON def by 25%.  This penalty is removed if the item is used in a recipe that requires heating.
    {
        id = "RAW",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This food is <info>raw</info>, and will be <good>more nutritious</good> if cooked."),
    },
    -- Obsoleted!
    "CANNIBALISM",
    {
        id = "STRICT_HUMANITARIANISM",
        craft_inherit = true,
    },
    "ALLERGEN_BREAD",
    "ALLERGEN_CHEESE",
    "ALLERGEN_DRIED_VEGETABLE",
    "ALLERGEN_EGG",
    "ALLERGEN_FRUIT",
    "ALLERGEN_JUNK",
    "ALLERGEN_MEAT",
    "ALLERGEN_MILK",
    "ALLERGEN_NUT",
    "ALLERGEN_VEGGY",
    "ALLERGEN_WHEAT",
    "ALLERGEN_WOOL",
    "ANIMAL_PRODUCT",
    {
        id = "ALWAYS_TWOHAND",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("<bad>You must</bad> have two free hands to wield this item."),
    },
    "APPLIANCE",
    "BIPOD",
    "BIRD",
    "BOMB",
    "BYPRODUCT",
    "CABLE_SPOOL",
    "CAMERA_PRO",
    "CANNIBAL",
    "CARDIO_MIN_GUARANTE",
    "CARNIVORE_OK",
    "CASING",
    "CATTLE",
    "CHALLENGE",
    "CHARGEDIM",
    "CITY_START",
    "COLD",
    -- this is deprecated for the COLLAPSED_STOCK and FOLDED_STOCK, kept around for mod support
    "COLLAPSIBLE_STOCK",
    -- for weapons whose stock has been cut off.
    {
        id = "REMOVED_STOCK",
        info = ccb.content.text("This item has had its stock removed, it will be hard to shoot with."),
    },
    -- for weapons that stock folds to one side, no change in volume.
    {
        id = "FOLDED_STOCK",
        info = ccb.content.text("This items stock is folded it will be hard to shoot with."),
    },
    -- for weapons that stock collapses into the body reducing volume as well.
    {
        id = "COLLAPSED_STOCK",
        info = ccb.content.text("This items stock is collapsed it will be hard to shoot with."),
    },
    "CONDUCTIVE",
    "CONSUMABLE",
    "COOKED",
    "CORPSE",
    "CRUTCHES",
    "CUSTOM_EXPLOSION",
    "DANGEROUS",
    "DIMENSIONAL_ANCHOR",
    "PORTAL_PROOF",
    "TELEPORT_LOCK",
    "DISABLE_SIGHTS",
    "DROP_ACTION_ONLY_IF_LIQUID",
    "EDIBLE_FROZEN",
    "EFFECT_IMPEDING",
    -- Allows an effect type to trigger the bounded Lua hook when it is first added.
    "EFFECT_LUA_ON_ADDED",
    -- Allows an effect type to trigger the bounded Lua hook while it is processed.
    "EFFECT_LUA_ON_TICK",
    -- Allows an effect type to trigger the bounded Lua hook after it is removed.
    "EFFECT_LUA_ON_REMOVED",
    "ENCUMBRANCE_UPDATE",
    "ETHEREAL_ITEM",
    "E_COMBUSTION",
    "FAKE_MILL",
    "FAKE_SMOKE",
    "FLAT_TIRE",
    "FELINE",
    "FERTILIZER",
    "FIT",
    "FLAMING",
    "FORAGE_HALLU",
    "FORAGE_POISON",
    "FROZEN",
    "FUNGAL_VECTOR",
    "GAS_DISCOUNT",
    "GIBBED",
    "GNV_EFFECT",
    "HIDDEN_ITEM",
    "HOT",
    "HURT_WHEN_WIELDED",
    "IMPERIAL_ROAD_KEY",
    "IMPERIAL_ROAD_TRAVELER",
    "INEDIBLE",
    "INITIAL_PART",
    "INSPIRATIONAL",
    "INSTALL_DIFFICULT",
    {
        id = "INTEGRATED",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This is <info>integrated into the body</info>."),
    },
    {
        id = "MUTATED_ANATOMY_ONLY",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This can only be worn by those with <info>particular mutated anatomy</info> "),
    },
    {
        id = "MORPHIC",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This is <info>naturally sized to the body</info>."),
    },
    "IS_ARMOR",
    "IS_PET_ARMOR",
    {
        id = "IS_UPS",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This item provides power to <info>UPS compatible items</info>."),
        inherit = false,
    },
    "LEAK_DAM",
    "LITCIG",
    "LUPINE",
    "MAG_BELT",
    {
        id = "MAG_BULKY",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This item is <bad>bulky</bad> and may not fit in all magazine pockets."),
        restriction = ccb.content.text("Item must be a bulky magazine"),
    },
    "MAG_EJECT",
    "MANUAL_CBM_INSTALLATION",
    "MECH_BAT",
    "MESSY",
    "MISSION_ITEM",
    -- Allows enchantment check to get modules in pockets of this item (modules are items which have an enchantment effect and the HAS:WORN flag.
    "MODULE_HOLDER",
    {
        id = "MOUNTED_GUN",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This weapon is <bad>too unwieldy</bad> to fire on its own and <info>must be mounted</info> on a vehicle or furniture (window, table, mound of dirt, etc.) before use."),
    },
    -- A jackhammer that can mine and destroy walls
    "MULTI_DRILL",
    -- For items that have relic data but aren't actually magic
    {
        id = "MUNDANE",
        info = ccb.content.text("This item is designed to have special effects"),
    },
    -- For items that do not have relic data, but intended to be magical; changes the color of item to pink
    "RELIC_PINK",
    {
        id = "MUTAGEN_SAMPLE",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("Used in the <neutral>creation of mutagenic drugs</neutral>."),
    },
    {
        id = "MUTAGEN_CATALYST",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("Injecting it will <neutral>jumpstart mutation</neutral>."),
    },
    {
        id = "MUTAGEN_PRIMER",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("Injecting it will <neutral>prime your body for mutation</neutral>."),
    },
    "MYCUS_OK",
    "NEEDS_NO_LUBE",
    {
        id = "NEEDS_SUNLIGHT",
        info = ccb.content.text("This tool only functions in strong direct sunlight.  It will not work indoors, underground, at night, or in overcast weather."),
    },
    -- Does not specifically cause magical effects, but used to know if an item can be considered magical by the code
    "MAGICAL",
    -- should not be used for folding mods, use a transforming mod instead
    "NEEDS_UNFOLD",
    "NEGATIVE_MONOTONY_OK",
    "NEVER_JAMS",
    "NONCONDUCTIVE",
    "NON_FOULING",
    "NO_DROP",
    "NO_INGEST",
    "NO_PACKED",
    "NO_RELOAD",
    "NO_SALVAGE",
    "NO_STERILE",
    "NO_TAKEOFF",
    "NO_TEMP",
    -- This flag should only be applied to GUN definitions, it will prevent generation of a turret vehicle part for the gun.  This blocks fake guns, or player unobtainable ones from appearing in turret list.
    "NO_TURRET",
    {
        id = "NO_UNLOAD",
        inherit = false,
    },
    "NO_UNWIELD",
    "NPC_ACTIVATE",
    "NPC_ALT_ATTACK",
    "NPC_SAFE",
    "NPC_THROWN",
    "NPC_THROW_NOW",
    "NVG_GREEN",
    "ORGANIC",
    "PERPETUAL",
    "PLACE_RANDOMLY",
    "POWERED",
    "PROCESSING",
    "PROCESSING_RESULT",
    "PULPED",
    "PUMP_RAIL",
    {
        id = "LEVER_ACTION",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This weapon uses a manual lever to load each round into the chamber, forcing you to cock the lever after each shot, which <bad>takes additional time</bad> and <bad>messes your aim</bad>.  The penalty is decreased the more experienced with guns you are."),
    },
    {
        id = "SINGLE_ACTION",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This weapon requires you to cock the hammer of a firearm manually, which <bad>takes additional time</bad> and <bad>messes your aim</bad>.  The penalty is decreased the more experienced with guns you are."),
    },
    {
        id = "DA_SA",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This weapon supports both double-action (fires immediately with a heavier, less accurate pull) and single-action (cock the hammer first for a crisp, accurate shot) via firing mode switching.  On semi-automatic pistols, recoil automatically cocks the hammer for follow-up shots."),
    },
    {
        id = "DAO",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This weapon is double-action-only: every trigger pull cocks and releases an internal or bobbed hammer, incurring a <bad>slight accuracy and speed penalty</bad>."),
    },
    {
        id = "PUMP_ACTION",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This weapon requires you to manually pull and insert cartridge into the chamber by sliding a handguard, which <bad>takes additional time</bad> and <bad>messes your aim</bad>.  The penalty is decreased the more experienced with guns you are."),
    },
    {
        id = "BOLT_ACTION",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This weapon requires you to manually pull and insert cartridge into the chamber using a turn-bolt, which <bad>takes additional time</bad> and <bad>messes your aim</bad>.  The penalty is decreased the more experienced with guns you are."),
    },
    "RADIOACTIVE",
    "RADIOCAR",
    "RADIO_CONTAINER",
    "RADIO_INVOKE_PROC",
    "RAIN_PROTECT",
    "REACH3",
    "REACH_ATTACK",
    "REBREATHER",
    "REBREATHER_INTERNAL",
    "RECHARGE",
    "REDUCED_BASHING",
    "REDUCED_WEIGHT",
    "RELOAD_AND_SHOOT",
    "RELOAD_EJECT",
    "RELOAD_ONE",
    "REQUIRES_TINDER",
    "SADDLE_BAG",
    "SAFECRACK",
    {
        id = "SCBA",
        info = ccb.content.text("If paired with an air source and activated, this item can be used to breathe from a self-contained breathing apparatus."),
    },
    {
        id = "SCBA_ON",
        info = ccb.content.text("This item is active and can be used to breathe from self-contained breathing apparatus."),
    },
    {
        id = "SCBA_TANK",
        info = ccb.content.text("When activated, this item can fuel a self-contained breathing apparatus."),
    },
    {
        id = "SCBA_TANK_ON",
        info = ccb.content.text("This item is active and can be used to fuel a self-contained breathing apparatus."),
    },
    "SLEEP_IGNORE",
    "SLOW_WIELD",
    "SMOKED",
    "SOLARPACK",
    {
        id = "SPEEDLOADER",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This item can quickly reload rounds into gun or magazine that <info>have enough space</info>."),
        calls = { { "conflicts_with", "SPEEDLOADER_CLIP" } },
    },
    {
        id = "SPEEDLOADER_CLIP",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This item can quickly reload rounds into gun or magazine that <info>don't have enough space</info>."),
        calls = { { "conflicts_with", "SPEEDLOADER" } },
    },
    "SPLINT",
    "STIRRUP",
    "STR_RELOAD",
    "TACK",
    "TANGLE",
    "TARDIS",
    {
        id = "SLING_LAUNCHER",
        info = ccb.content.text("Can launch sling-ready explosives directly from your inventory."),
    },
    {
        id = "SLING_AMMO",
        info = ccb.content.text("Can be automatically activated and launched with a staff sling."),
    },
    {
        id = "SLING_PROJECTILE",
        info = ccb.content.text("Can be thrown via a compatible sling."),
    },
    {
        id = "THROW_KEEP_WIELDED",
        info = ccb.content.text("Can be kept wielded while throwing another item, boosting the throw."),
    },
    "TIE_UP",
    "TINDER",
    "TOBACCO",
    "TOUGH_FEET",
    "PAIN_IMMUNE",
    "THERMAL_BURN_PROTECTION",
    "EFFECT_ONFIRE",
    "THERMAL_PAIN_CEILING",
    "THERMAL_PAIN_RELIEF",
    "POWERED_THERMAL_PAIN_RELIEF",
    "TOURNIQUET",
    "TOW_CABLE",
    "TRADER_AVOID",
    "TRADER_KEEP",
    "TRADER_KEEP_EQUIPPED",
    "UNDERWATER_GUN",
    "UNRECOVERABLE",
    "URSINE_HONEY",
    "USES_BIONIC_POWER",
    "FIRING_EXT_POWER",
    "USES_NEARBY_AMMO",
    "USE_EAT_VERB",
    "USE_PLAYER_ENERGY",
    "USE_UPS",
    "VEHICLE",
    "WATER_EXTINGUISH",
    "WHIP",
    "WIND_EXTINGUISH",
    "WRITE_MESSAGE",
    {
        id = "MUTE",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This gear <bad>prevents</bad> you from <info>speaking</info>."),
    },
    "IRREPLACEABLE_CONSUMABLE",
    {
        id = "ACTIVATE_ON_PLACE",
        info = ccb.content.text("This item will be activated when it is placed in mapgen."),
    },
    "ACT_IN_FIRE",
    "ACT_ON_RANGED_HIT",
    -- This item cannot be activated by player or NPC, only by some internal game means like by throwing
    "NO_MANUAL_ACTIVATION",
    "BACKBLAST",
    "CAN_HAVE_CHARGES",
    "DETERGENT",
    {
        id = "FIRE_TWOHAND",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("<bad>You must</bad> have two free hands to fire this item."),
    },
    {
        id = "GRENADE",
        restriction = ccb.content.text("Item must be a grenade"),
    },
    "JAVELIN",
    "LEAK_ALWAYS",
    {
        id = "MAG_COMPACT",
        info = ccb.content.text("This item has a small profile consistent with a compact magazine."),
        restriction = ccb.content.text("Item must be a compact magazine"),
    },
    "NOGIB",
    "PUMP_RAIL_COMPATIBLE",
    "RADIO_MODABLE",
    "STR_DRAW",
    "UNBREAKABLE",
    "UNBREAKABLE_MELEE",
    "WATERPROOF_GUN",
    "no_auto_equip",
    "auto_wield",
    "SOFT",
    "HARD",
    -- Sharp or pointy item, capable to make a hole in your tire
    "PUNCTURE_VEHICLE_WHEELS",
    {
        id = "SCIENCE_CARD_VISITOR",
        info = ccb.content.text("You could probably use this to get into a science facility."),
    },
    {
        id = "SCIENCE_CARD_MAINTENANCE_GREEN",
        info = ccb.content.text("You could probably use this to get into a science facility."),
    },
    {
        id = "SCIENCE_CARD_MAINTENANCE_YELLOW",
        info = ccb.content.text("You could probably use this to get into a secured maintenance area."),
    },
    {
        id = "SCIENCE_CARD_MAINTENANCE_BLUE",
        info = ccb.content.text("You could probably use this to get into a secured maintenance area."),
    },
    {
        id = "SCIENCE_CARD_TRANSPORT_1",
        info = ccb.content.text("You could probably use this to get into a science facility."),
    },
    {
        id = "SCIENCE_CARD_SECURITY_YELLOW",
        info = ccb.content.text("You could probably use this to get into a secured law enforcement area."),
    },
    {
        id = "SCIENCE_CARD_SECURITY_MAGENTA",
        info = ccb.content.text("You could probably use this to get into a secured law enforcement area."),
    },
}
