local ccb = require("ccb")

return {
    {
        id = "DEBUG_ONLY",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This is not intended to be visible during normal gameplay.  <bad>Please file a bug report</bad> unless you are seeing this in the debug menu."),
    },
    {
        id = "NO_PAINT",
        info = ccb.content.text("This vehicle part keeps its own sprite colors and is never tinted by a vehicle color palette."),
    },
    {
        id = "SWIM_UNDER",
        info = ccb.content.text("Terrain with this flag is treated as having water beneath a covering (e.g. ice); entities may be considered under water for swimming and related mechanics."),
    },
    {
        id = "ABLATIVE_CHAINMAIL_ARMS",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("You can use this armor <info>with chainmail</info> without encumbrance penalty."),
        restriction = ccb.content.text("Item must be a chainmail compatible armor piece"),
    },
    {
        id = "ABLATIVE_CHAINMAIL_ELBOWS",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("You can use this armor <info>with chainmail</info> without encumbrance penalty."),
        restriction = ccb.content.text("Item must be a chainmail compatible armor piece"),
    },
    {
        id = "ABLATIVE_CHAINMAIL_LEGS",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("You can use this armor <info>with chainmail</info> without encumbrance penalty."),
        restriction = ccb.content.text("Item must be a chainmail compatible armor piece"),
    },
    {
        id = "ABLATIVE_CHAINMAIL_KNEES",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("You can use this armor <info>with chainmail</info> without encumbrance penalty."),
        restriction = ccb.content.text("Item must be a chainmail compatible armor piece"),
    },
    {
        id = "ABLATIVE_CHAINMAIL_TORSO",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("You can use this armor <info>with chainmail</info> without encumbrance penalty."),
        restriction = ccb.content.text("Item must be a chainmail compatible armor piece"),
    },
    {
        id = "ABLATIVE_LARGE",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This plate will fit in <info>large</info> armor pockets."),
        restriction = ccb.content.text("Item must be a large ablative plate"),
    },
    {
        id = "ABLATIVE_MANTLE",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This will hook to a <info>Hub 01 proprietary</info> mantle connector."),
        restriction = ccb.content.text("Item must be an armored mantle"),
    },
    {
        id = "STAR_PLATE",
        info = ccb.content.text("This can be supported by the ryūsei battle kit."),
        restriction = ccb.content.text("Item must be resonance plate"),
    },
    {
        id = "STAR_SHOULDER",
        info = ccb.content.text("This can be supported by the ryūsei battle kit."),
        restriction = ccb.content.text("Item must be resonance shoulder"),
    },
    {
        id = "STAR_SKIRT",
        info = ccb.content.text("This can be supported by the ryūsei battle kit."),
        restriction = ccb.content.text("Item must be resonance skirt"),
    },
    {
        id = "ABLATIVE_MEDIUM",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This plate will fit in <info>medium</info> armor pockets."),
        restriction = ccb.content.text("Item must be a medium ablative plate"),
    },
    {
        id = "ABLATIVE_SKIRT",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This will hook to a <info>Hub 01 proprietary</info> skirt connector."),
        restriction = ccb.content.text("Item must be an armored skirt"),
    },
    {
        id = "ABLATIVE_HELMET",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This will hook to a <info>Hub 01 proprietary</info> helmet connector."),
        restriction = ccb.content.text("Item must be an armored helmet"),
    },
    {
        id = "ACTIVE_CLOAKING",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This gear has <info>cloaking tech</info> that will <good>make you invisible</good> when active, at the cost of <info>power from a UPS</info>."),
    },
    "ALLOWS_TAIL",
    "ALLOWS_GASTROPOD_FOOT",
    "ALLOWS_LEG_TENTACLES",
    "ALLOWS_WING_ARMS",
    "ALLOWS_WINGS",
    "ALLOWS_TALONS",
    {
        id = "ALARMCLOCK",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This gear has an <info>alarm clock</info> feature."),
    },
    {
        id = "ALLOWS_BODY_BLOCK",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This item <info>won't prevent you from blocking with your body, such as arms or legs</info> when wielded as a weapon."),
    },
    {
        id = "ALLOWS_NATURAL_ATTACKS",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This clothing won't hinder special attacks that involve <info>mutated or cybernetic anatomy</info>."),
    },
    {
        id = "ALLOWS_REMOTE_USE",
        info = ccb.content.text("This item can be activated or reloaded from an adjacent tile without picking it up."),
    },
    {
        id = "CAN_USE_IN_DARK",
        info = ccb.content.text("This item can use all of its features in darkness."),
    },
    {
        id = "ALWAYS_AIMED",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This gun is <good>always fully aimed</good>."),
    },
    -- This item goes in the outer aura layer, intended for metaphysical effects.
    {
        id = "AURA",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This is in your <info>outer aura</info>."),
    },
    {
        id = "BAROMETER",
        info = ccb.content.text("This gear is equipped with an accurate barometer (which is used to measure atmospheric pressure)."),
    },
    {
        id = "BELT_CLIP",
        restriction = ccb.content.text("Item must clip onto a belt loop"),
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This item can be <info>clipped onto a belt loop</info> of the appropriate size."),
    },
    -- Layer for backpacks and things worn over outerwear.
    {
        id = "BELTED",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This gear is <info>strapped</info> onto you."),
    },
    {
        id = "BIONIC_INSTALLATION_DATA",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This item <info>provides</info> instructions and other required data for several bionics, allowing installation of them with <good>minimal failure chance</good>."),
    },
    {
        id = "BIONIC_NPC_USABLE",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("A <good>follower</good> could <info>make use of this CBM</info> if installed properly."),
    },
    -- Blinds the wearer while worn, and provides nominal protection vs flashbang flashes.
    {
        id = "BLIND",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This gear <bad>prevents</bad> you from <info>seeing</info> anything."),
    },
    {
        id = "BLOCK_WHILE_WORN",
        info = ccb.content.text("This item can be used to block attacks when worn."),
    },
    {
        id = "CALORIES_INTAKE",
        info = ccb.content.text("This item enables you to keep track of calorie intake."),
    },
    {
        id = "CALORIE_BURN",
        info = ccb.content.text("This item enables you to keep track of calorie consumption.  Includes CALORIES_INTAKE."),
    },
    {
        id = "CRYOGENIC_ROT",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This item <info>requires specialized cryogenic preservation</info> and will <bad>spoil rapidly</bad> even at subzero temperatures."),
    },
    {
        id = "CASELESS_ROUNDS",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("Being caseless rounds, these <bad>cannot be disassembled or reloaded</bad>."),
    },
    {
        id = "CBM",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This item is a Compact Bionic Module.  You'll need to <info>use specialized machinery</info> or <info>ask a surgeon</info> to install it into your body."),
    },
    {
        id = "COLLAR",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This clothing has a <info>wide collar</info> that can keep your mouth warm if it is unencumbered."),
    },
    {
        id = "COLLAPSE_CONTENTS",
        info = ccb.content.text("Contents are hidden by default in inventory view."),
    },
    {
        id = "DEAF",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This gear <bad>prevents</bad> you from <info>hearing any sounds</info>."),
        calls = { { "conflicts_with", "PARTIAL_DEAF" } },
    },
    "DESTROY_ON_CHARGE_USE",
    {
        id = "OVERHEATS",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("Continuously firing this weapon will cause it to <bad>overheat</bad> and <info>can potentially damage it</info>."),
    },
    {
        id = "DIAMOND",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This item has a <good>diamond coating</good> improving its <info>cutting or piercing damage</info>."),
        inherit = false,
    },
    {
        id = "GEMSTONE",
        info = ccb.content.text("This item is a precious gemstone, used for ornamentation.  This is mostly useless post-Cataclysm."),
    },
    {
        id = "DIG_TOOL",
        info = ccb.content.text("While wielded, this item allows you to mine through rocks and other hard obstacles by moving into tiles with them.  Note that automatic mining option should be set to true for this to work."),
    },
    "DURABLE",
    {
        id = "DURABLE_MELEE",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("As a weapon, this item is <good>well-made</good> and will <info>withstand the punishment of combat</info>."),
        calls = { { "conflicts_with", "FRAGILE_MELEE" } },
    },
    {
        id = "EASY_CLEAN",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This gun is made of <info>relatively simple parts</info> which makes powder fouling <good>easier to clean</good>."),
    },
    "FIELD_DRESS",
    "FIELD_DRESS_FAILED",
    {
        id = "HIDDEN",
        info = ccb.content.text("You have marked this article to not display a sprite when worn."),
    },
    "QUARTERED",
    {
        id = "SCIENCE_CARD",
        info = ccb.content.text("You could probably use this to get into a secure science facility."),
    },
    {
        id = "MILITARY_CARD",
        info = ccb.content.text("You could probably use this to get into a secure military facility."),
    },
    {
        id = "INDOOR_GROWTH",
        info = ccb.content.text("It allows planting indoors without sunlight."),
    },
    {
        id = "INDUSTRIAL_CARD",
        info = ccb.content.text("You could probably use this to get into a secure industrial facility."),
    },
    {
        id = "ANDURIL_AR_CARD",
        info = ccb.content.text("You could probably use this to get into a secure Anduril Industries facility."),
    },
    {
        id = "EXODII_STRING_DIMENSION_CARD",
        info = ccb.content.text("You could probably use this to open some lock."),
    },
    {
        id = "COOP_CARD",
        info = ccb.content.text("Gives you access to the artisans workshop."),
    },
    "SKINNED",
    "BLED",
    {
        id = "CANT_HEAL_EVERYONE",
        info = ccb.content.text("This med can't be used by everyone, it requires a special mutation."),
    },
    {
        id = "CANT_WEAR",
        info = ccb.content.text("This armor can't be worn directly."),
        inherit = false,
    },
    {
        id = "DECAY_EXPOSED_ATMOSPHERE",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("If exposed to the atmosphere, it will <bad>start to go bad</bad>."),
    },
    "DIRTY",
    {
        id = "EATEN_COLD",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This tastes <good>better</good> while <color_light_cyan>cold</color>."),
    },
    {
        id = "EATEN_HOT",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This tastes <good>better</good> while <color_red>hot</color>."),
    },
    {
        id = "HUNGER_DISRUPTION",
        info = ccb.content.text("You don't know how hungry you are when you are effected by this."),
    },
    {
        id = "CANNOT_CONSUME_DRUGS",
        info = ccb.content.text("You cannot use any item with the consume_drug use_action when you have this flag."),
    },
    {
        id = "ELECTRIC_IMMUNE",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This gear <good>completely protects</good> you from <info>electric discharges</info>."),
    },
    {
        id = "BIO_IMMUNE",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This gear <good>completely protects</good> you from <info>biological damage</info>."),
    },
    {
        id = "BASH_IMMUNE",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This gear <good>completely protects</good> you from <info>bash damage</info>."),
    },
    {
        id = "EMP_IMMUNE",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This gear <good>completely protects</good> you from <info>EMP blasts</info>."),
    },
    {
        id = "CUT_IMMUNE",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This gear <good>completely protects</good> you from <info>cut damage</info>."),
    },
    {
        id = "BULLET_IMMUNE",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This gear <good>completely protects</good> you from <info>bullet damage</info>."),
    },
    {
        id = "ACID_IMMUNE",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This gear <good>completely protects</good> you from <info>acid damage</info>."),
    },
    {
        id = "STAB_IMMUNE",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This gear <good>completely protects</good> you from <info>stab damage</info>."),
    },
    {
        id = "HEAT_IMMUNE",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This gear <good>completely protects</good> you from <info>high temperatures</info>."),
    },
    {
        id = "HELMET_FACE_SHIELD",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This item is attachable in the front of <info>hard hats and helmets</info> to protect your eyes or face."),
        restriction = ccb.content.text("Item must be some kind of face shield"),
    },
    {
        id = "HELMET_FRONT_ATTACHMENT",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This item is attachable in the front of <info>military helmets</info>."),
        restriction = ccb.content.text("Item must be some kind of frontal helmet attachment"),
    },
    {
        id = "HELMET_EAR_ATTACHMENT",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This item is attachable in <info>hard hats and helmets</info> to cover the ears."),
        restriction = ccb.content.text("Item must be some kind of ear attachment"),
    },
    {
        id = "HELMET_NAPE_PROTECTOR",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This item is attachable in <info>hard hats and helmets</info> as a nape protector."),
        restriction = ccb.content.text("Item must be some kind of nape protector"),
    },
    {
        id = "HELMET_MANDIBLE_GUARD",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This item is attachable as a mandible guard in military <info>helmets</info> or headgear specifically adapted with rails for attachments."),
        restriction = ccb.content.text("Item must be some kind of rail-mounted mandible guard"),
    },
    {
        id = "HELMET_MANDIBLE_GUARD_STRAPPED",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This item is attachable as a mandible guard in <info>hard hats and helmets</info>."),
        restriction = ccb.content.text("Item must be some kind of strapped mandible guard"),
    },
    {
        id = "HELMET_BACK_POUCH",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This item is attachable in the back of <info>hard hats and helmets</info> as a counterweight pouch."),
        restriction = ccb.content.text("Item must be some kind of back pouch"),
    },
    {
        id = "HELMET_HEAD_ATTACHMENT",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This item is attachable in <info>tactical helmets</info> as a flashlight."),
        restriction = ccb.content.text("Item must be some kind of flashlight"),
    },
    {
        id = "HELMET_AVENTAIL",
        info = ccb.content.text("This item is attachable to metal cap helmets as a face and neck protective layer."),
        restriction = ccb.content.text("Item must be some kind of chainmail veil"),
    },
    {
        id = "BOOT_FINS",
        info = ccb.content.text("This item is attachable to commercial diving boots as fins."),
        restriction = ccb.content.text("Item must be some kind of fins"),
    },
    {
        id = "BOOT_FINS_CUSTOM",
        info = ccb.content.text("This item is attachable to custom diving boots as fins."),
        restriction = ccb.content.text("Item must be some kind of custom fins"),
    },
    {
        id = "HEAD_STRAP_MOUNT",
        info = ccb.content.text("This item is attachable to straps and mountings on some masks and hoods."),
        restriction = ccb.content.text("Item must be some kind of item that can be attached to straps on masks and hoods"),
    },
    {
        id = "WRIST_MOUNT_ATTACHMENT",
        info = ccb.content.text("This item is attachable to a proprietary wrist mount."),
        restriction = ccb.content.text("Item must be some kind of item that can be attached to a proprietary wrist mount"),
    },
    {
        id = "EXTRA_PLATING",
        info = ccb.content.text("This item is wearable over some armors as an extra layer of plating."),
        restriction = ccb.content.text("Item must be some kind of strapped additional plating"),
    },
    {
        id = "NO_WING_GLIDING",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This item <bad>prevents using wings to glide</bad>."),
    },
    {
        id = "COLD_IMMUNE",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This gear <good>completely protects</good> you from <info>low temperatures</info>."),
    },
    "ACID",
    "CORROSIVE",
    {
        id = "COSPLAY_COSTUME",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This clothing is <info>cosplay costume</info>."),
        calls = { { "conflicts_with", "COSPLAY_PROPS" } },
    },
    {
        id = "COSPLAY_PROPS",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This item is <info>cosplay prop</info>."),
        calls = { { "conflicts_with", "COSPLAY_COSTUME" } },
    },
    {
        id = "ONE_PER_LAYER",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("<info>Only one</info> item can be worn on this clothing layer."),
    },
    {
        id = "FIRE",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This item counts as <color_red>fire</color> for crafting purposes."),
    },
    {
        id = "FIRESTARTER",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This item can start <color_red>fire</color>."),
    },
    {
        id = "FIREWOOD",
        info = ccb.content.text("This item can serve as a firewood."),
    },
    {
        id = "FIX_FARSIGHT",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This gear <good>corrects farsightedness</good>."),
    },
    {
        id = "FIX_NEARSIGHT",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This gear <good>corrects nearsightedness</good>."),
    },
    -- Like MYOPIC, but can't be fixed by glasses.
    "MYOPIC_SUPERNATURAL",
    -- Like MYOPIC_IN_LIGHT, but can't be fixed by glasses.
    "MYOPIC_IN_LIGHT_SUPERNATURAL",
    -- Supernatural healing effects, like magical spells, do not work while you have this flag.  Does not block u_hp EoC effects
    "BLOCK_SUPERNATURAL_HEALING",
    -- Zombie-dropped clothing giving various penalties if Filthy mod is active.  Also CBMs harvested from zombies.
    {
        id = "FILTHY",
        craft_inherit = true,
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This item is <bad>filthy</bad>."),
    },
    -- Used for eyes protection from flashbang.
    "FLASH_PROTECTION",
    {
        id = "FLOTATION",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This clothing <info>prevents going underwater</info> including both <good>drowning</good> and <bad>diving</bad>."),
    },
    {
        id = "FIN",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This clothing has fins that <good>improve swimming speed</good>, but <bad>reduce movement speed</bad> on land."),
    },
    {
        id = "FRAGILE",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This gear is <bad>fragile</bad> and <info>won't protect you for long</info>."),
        inherit = false,
        calls = { { "conflicts_with", "STURDY" } },
    },
    {
        id = "FRAGILE_MELEE",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("As a weapon, this item is <bad>flimsy</bad> and <info>won't last long in combat</info> before breaking apart."),
        calls = { { "conflicts_with", "DURABLE_MELEE" } },
    },
    {
        id = "GAS_PROOF",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This gear <good>completely protects</good> you from <info>any gas</info>."),
    },
    {
        id = "HOOD",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This clothing has a <info>hood</info> to keep your head warm if your head is unencumbered."),
    },
    {
        id = "HYGROMETER",
        info = ccb.content.text("This gear is equipped with an accurate hygrometer (which is used to measure humidity)."),
    },
    -- You can visually inspect how much it is burned out (candle, torch).
    "BURNOUT",
    {
        id = "BRASS_CATCHER",
        info = ccb.content.text("This gun mod catches ejected casings."),
    },
    {
        id = "IRREMOVABLE",
        info = ccb.content.text("This item is a component of the gun it is attached to.  It can't be removed without destroying it."),
        inherit = false,
    },
    -- Item is on the normal layer.
    {
        id = "NORMAL",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This gear <info>fits like</info> normal clothing."),
    },
    -- Item can never be used with a CVD machine.
    "NO_CVD",
    -- Prevents repairing of this item even if otherwise suitable tools exist.
    {
        id = "NO_REPAIR",
        inherit = false,
    },
    -- items that are impossible to clean no matter how hard you try
    {
        id = "NO_CLEAN",
        info = ccb.content.text("This item is impossible to clean."),
    },
    -- forces calories and vitamins to be the ones defined in the json, instead of inheriting from ingredients
    "NUTRIENT_OVERRIDE",
    -- This thing has been removed from the game
    {
        id = "OBSOLETE",
        info = ccb.content.text("This thing no longer spawns naturally and has been obsoleted."),
    },
    {
        id = "PLANTABLE_SEED",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("You could probably <color_brown>plant</color> these."),
    },
    {
        id = "POST_UP",
        info = ccb.content.text("This item can be put up on a wall, like a poster."),
    },
    {
        id = "MELTS",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This food <neutral>melts when not in a very cold climate</neutral>, and tastes much <good>better</good> when <color_light_cyan>frozen</color>."),
    },
    "MAG_DESTROY",
    "MOP",
    -- This clothing is a prosthetic limb for the arms, and can only be used as a replacement limb.
    "ARM_PROSTHETIC",
    -- This clothing is a prosthetic limb for the legs, and can only be used as a replacement limb.
    "LEG_PROSTHETIC",
    -- Outer garment layer.
    {
        id = "OUTER",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This gear is generally <info>worn over</info> clothing."),
    },
    -- Can always be worn no matter encumbrance/mutations/bionics/etc., but prevents any other clothing being worn over this.
    {
        id = "OVERSIZE",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This clothing is large enough to accommodate <info>abnormally large mutated anatomy</info>."),
    },
    -- This clothing can be worn comfortably by mutants with Tiny or Unassuming.  Too small for anyone else.
    "UNDERSIZE",
    {
        id = "PARTIAL_DEAF",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This gear <good>reduces</good> the volume of <info>sounds</info> to a safe level."),
        calls = { { "conflicts_with", "DEAF" } },
    },
    -- This item goes in the personal aura layer, intended for metaphysical effects.
    {
        id = "PERSONAL",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This is in your <info>personal aura</info>."),
    },
    -- Increases warmth for hands if the player's hands are cold and the player is wielding nothing.
    {
        id = "POCKETS",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This clothing has <info>pockets</info> to warm your hands when you are wielding nothing."),
    },
    {
        id = "POLEARM",
        info = ccb.content.text("As a weapon, this item needs considerable space to use properly and does 70% of its normal damage to adjacent enemies."),
    },
    -- Designates a food that is usually undesirable but gives a morale bonus to characters with predator mutations.
    "PREDATOR_FUN",
    -- This item will store the tripoint_abs_ms it spawned in the 'spawn_location' var
    "PRESERVE_SPAWN_LOC",
    -- Shows a snippet of how far the character from the `spawn_location`: 1 OMT or less is `(from here)`, less than 6 OMT is `(from nearby)`, less than 30 OMT is `(from this area)`, anything more is (from far away)
    "HINT_THE_LOCATION",
    -- Shows a snippet with the name of the closest city to the `spawn_location`
    "LOCATION_PRECISE_CLOSEST_CITY",
    -- This item provides martial arts techniques in addition to the character's weapon
    "PROVIDES_TECHNIQUES",
    -- This item will spawn active. Not advised for items that drain power when active.
    "SPAWN_ACTIVE",
    "STAB",
    "SPEAR",
    "PRIMITIVE_RANGED_WEAPON",
    "SOLARPACK_ON",
    "PSEUDO",
    "RADIOSIGNAL_1",
    "RADIOSIGNAL_2",
    "RADIOSIGNAL_3",
    "RADIO_ACTIVATION",
    "RADIO_MOD",
    "RADIOCARITEM",
    "DISCOUNT_VALUE_1",
    "DISCOUNT_VALUE_2",
    "DISCOUNT_VALUE_3",
    {
        id = "MC_MOBILE",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("Can be used to <info>store data</info> for other devices."),
    },
    {
        id = "MC_HAS_DATA",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("Some of your data is <info>stored</info> here."),
    },
    "NO_PARASITES",
    "MUSHY",
    {
        id = "IRRADIATED",
        info = ccb.content.text("This food item has been irradiated, and will spoil 4 times slower."),
    },
    "FREEZERBURN",
    {
        id = "OLD_CURRENCY",
        info = ccb.content.text("This item used to be legal tender before the Cataclysm."),
    },
    "NO_AUTO_CONSUME",
    {
        id = "NO_WEAR_EFFECT",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This item can be worn, but it <neutral>won't provide any effects</neutral>."),
    },
    {
        id = "PADDED",
        info = ccb.content.text("This item has notable padding and will be comfortable worn without clothing under it."),
    },
    {
        id = "PALS_SMALL",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This item will <good>attach directly</good> to <info>load bearing vests</info>, taking a <good>small amount of space</good>."),
    },
    {
        id = "PALS_MEDIUM",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This item will <good>attach directly</good> to <info>load bearing vests</info>, taking an average amount of space."),
    },
}
