#include <cstdlib>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "avatar.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/character/character_attire.h"
#include "domains/systems/coordinates.h"
#include "domains/items/flag.h"
#include "game.h"
#include "item.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "player_helpers.h"
#include "domains/items/pocket_type.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/type_id.h"
#include "domains/systems/value_ptr.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_movement_ops.h"

static const efftype_id effect_antifungal( "antifungal" );
static const efftype_id effect_asthma( "asthma" );
static const efftype_id effect_bile_irritant( "bile_irritant" );
static const efftype_id effect_bloodworms( "bloodworms" );
static const efftype_id effect_boomered( "boomered" );
static const efftype_id effect_brainworms( "brainworms" );
static const efftype_id effect_conjunctivitis( "conjunctivitis" );
static const efftype_id effect_cureall( "cureall" );
static const efftype_id effect_dermatik( "dermatik" );
static const efftype_id effect_fungus( "fungus" );
static const efftype_id effect_glowing( "glowing" );
static const efftype_id effect_hallu( "hallu" );
static const efftype_id effect_high( "high" );
static const efftype_id effect_paincysts( "paincysts" );
static const efftype_id effect_shakes( "shakes" );
static const efftype_id effect_slimed( "slimed" );
static const efftype_id effect_smoke_lungs( "smoke_lungs" );
static const efftype_id effect_spores( "spores" );
static const efftype_id effect_tapeworm( "tapeworm" );
static const efftype_id effect_teargas( "teargas" );
static const efftype_id effect_took_anticonvulsant_visible( "took_anticonvulsant_visible" );
static const efftype_id effect_took_prozac( "took_prozac" );
static const efftype_id effect_took_prozac_visible( "took_prozac_visible" );
static const efftype_id effect_took_thorazine( "took_thorazine" );
static const efftype_id effect_took_xanax( "took_xanax" );
static const efftype_id effect_took_xanax_visible( "took_xanax_visible" );
static const efftype_id effect_valium( "valium" );
static const efftype_id effect_visuals( "visuals" );

static const itype_id itype_albuterol( "albuterol" );
static const itype_id itype_antifungal( "antifungal" );
static const itype_id itype_antiparasitic( "antiparasitic" );
static const itype_id itype_atomic_coffee( "atomic_coffee" );
static const itype_id itype_coffee( "coffee" );
static const itype_id itype_diazepam( "diazepam" );
static const itype_id itype_gasfilter_med( "gasfilter_med" );
static const itype_id itype_inhaler( "inhaler" );
static const itype_id itype_mask_gas( "mask_gas" );
static const itype_id itype_oxygen( "oxygen" );
static const itype_id itype_oxygen_tank( "oxygen_tank" );
static const itype_id itype_panacea( "panacea" );
static const itype_id itype_prozac( "prozac" );
static const itype_id itype_saline( "saline" );
static const itype_id itype_thorazine( "thorazine" );
static const itype_id itype_towel( "towel" );
static const itype_id itype_towel_wet( "towel_wet" );
static const itype_id itype_xanax( "xanax" );

static const vitamin_id vitamin_caffeine( "caffeine" );

static const morale_type morale_wet( "morale_wet" );

TEST_CASE( "eyedrops", "[iuse][eyedrops]" )
{
    avatar dummy;
    //Give eyes to our dummy
    dummy.set_body();
    REQUIRE( dummy.has_part( bodypart_id( "eyes" ) ) );
    dummy.normalize();

    item eyedrops( itype_saline, calendar::turn_zero, item::default_charges_tag{} );

    int charges_before = eyedrops.charges;
    REQUIRE( charges_before > 0 );

    GIVEN( "avatar is boomered" ) {
        dummy.add_effect( effect_boomered, 1_hours );
        REQUIRE( dummy.has_effect( effect_boomered ) );

        WHEN( "they use eye drops" ) {
            ccb::domains::character::consume( dummy,  eyedrops );

            THEN( "one dose is depleted" ) {
                CHECK( eyedrops.charges == charges_before - 1 );

                AND_THEN( "it removes the boomered effect" ) {
                    CHECK_FALSE( dummy.has_effect( effect_boomered ) );
                }
            }
        }
    }

    charges_before = eyedrops.charges;
    REQUIRE( charges_before > 0 );

    GIVEN( "avatar gets conjunctivitis" ) {
        dummy.add_effect( effect_conjunctivitis, 72_hours, bodypart_id( "eyes" ) );
        REQUIRE( dummy.has_effect( effect_conjunctivitis, bodypart_id( "eyes" ) ) );
        REQUIRE( dummy.get_effect_dur( effect_conjunctivitis, bodypart_id( "eyes" ) ) > 24_hours );

        WHEN( "they use eye drops" ) {
            ccb::domains::character::consume( dummy,  eyedrops );

            THEN( "one dose is depleted" ) {
                CHECK( eyedrops.charges == charges_before - 1 );

                AND_THEN( "it shortens the duration of conjunctivitis" ) {
                    CHECK( dummy.get_effect_dur( effect_conjunctivitis, bodypart_id( "eyes" ) ) <= 24_hours );
                }
            }
        }
    }

    charges_before = eyedrops.charges;
    REQUIRE( charges_before > 0 );

    GIVEN( "avatar is underwater" ) {
        ccb::domains::character::set_underwater( dummy,  true );

        WHEN( "they try to use eye drops" ) {
            ccb::domains::character::consume( dummy,  eyedrops );

            THEN( "None were used" ) {
                CHECK( eyedrops.charges == charges_before );
            }
        }
    }
}

TEST_CASE( "antifungal", "[iuse][antifungal]" )
{
    avatar dummy;
    dummy.normalize();

    item_location antifungal = dummy.i_add( item( itype_antifungal, calendar::turn ) );

    REQUIRE( dummy.has_item_with( []( const item & it ) {
        return it.typeId() == itype_antifungal;
    } ) );

    GIVEN( "avatar has a fungal infection" ) {
        dummy.add_effect( effect_fungus, 1_hours );
        REQUIRE( dummy.has_effect( effect_fungus ) );

        WHEN( "they take an antifungal drug" ) {
            ccb::domains::character::consume( dummy,  antifungal );

            THEN( "antifungal is used up" ) {
                CHECK_FALSE( dummy.has_item_with( []( const item & it ) {
                    return it.typeId() == itype_antifungal;
                } ) );

                AND_THEN( "it applies the antifungal effect" ) {
                    CHECK( dummy.has_effect( effect_antifungal ) );
                }
                AND_WHEN( "time passes" ) {
                    const time_duration fungal_clock = dummy.get_effect_dur( effect_fungus );
                    REQUIRE( fungal_clock == 1_hours );
                    dummy.process_effects();
                    THEN( "duration of fungal infection shortens" ) {
                        CHECK( fungal_clock > dummy.get_effect_dur( effect_fungus ) );
                    }
                }
            }
        }
    }

    GIVEN( "avatar has fungal spores" ) {
        dummy.add_effect( effect_spores, 1_hours );
        REQUIRE( dummy.has_effect( effect_spores ) );

        WHEN( "they take an antifungal drug" ) {
            ccb::domains::character::consume( dummy,  antifungal );

            THEN( "antifungal is used up" ) {
                CHECK_FALSE( dummy.has_item_with( []( const item & it ) {
                    return it.typeId() == itype_antifungal;
                } ) );

                AND_THEN( "it has no effect on the spores" ) {
                    CHECK( dummy.has_effect( effect_spores ) );
                }
            }
        }
    }
}

TEST_CASE( "antiparasitic", "[iuse][antiparasitic]" )
{
    avatar dummy;
    dummy.normalize();

    item_location antiparasitic = dummy.i_add( item( itype_antiparasitic, calendar::turn ) );

    REQUIRE( dummy.has_item_with( []( const item & it ) {
        return it.typeId() == itype_antiparasitic;
    } ) );

    GIVEN( "avatar has parasite infections" ) {
        dummy.add_effect( effect_dermatik, 1_hours );
        dummy.add_effect( effect_tapeworm, 1_hours );
        dummy.add_effect( effect_bloodworms, 1_hours );
        dummy.add_effect( effect_brainworms, 1_hours );
        dummy.add_effect( effect_paincysts, 1_hours );

        REQUIRE( dummy.has_effect( effect_dermatik ) );
        REQUIRE( dummy.has_effect( effect_tapeworm ) );
        REQUIRE( dummy.has_effect( effect_bloodworms ) );
        REQUIRE( dummy.has_effect( effect_brainworms ) );
        REQUIRE( dummy.has_effect( effect_paincysts ) );

        WHEN( "they use an antiparasitic drug" ) {
            ccb::domains::character::consume( dummy,  antiparasitic );

            THEN( "antiparasitic was used up" ) {
                CHECK_FALSE( dummy.has_item_with( []( const item & it ) {
                    return it.typeId() == itype_antiparasitic;
                } ) );

                AND_THEN( "it cures all parasite infections" ) {
                    CHECK_FALSE( dummy.has_effect( effect_dermatik ) );
                    CHECK_FALSE( dummy.has_effect( effect_tapeworm ) );
                    CHECK_FALSE( dummy.has_effect( effect_bloodworms ) );
                    CHECK_FALSE( dummy.has_effect( effect_brainworms ) );
                    CHECK_FALSE( dummy.has_effect( effect_paincysts ) );
                }
            }
        }
    }

    GIVEN( "avatar has a fungal infection" ) {
        REQUIRE( dummy.has_item_with( []( const item & it ) {
            return it.typeId() == itype_antiparasitic;
        } ) );

        dummy.add_effect( effect_fungus, 1_hours );
        REQUIRE( dummy.has_effect( effect_fungus ) );

        WHEN( "they use an antiparasitic drug" ) {
            ccb::domains::character::consume( dummy,  antiparasitic );

            THEN( "antiparasitic was used up" ) {
                CHECK_FALSE( dummy.has_item_with( []( const item & it ) {
                    return it.typeId() == itype_antiparasitic;
                } ) );

                AND_THEN( "it has no effect on the fungal infection" ) {
                    CHECK( dummy.has_effect( effect_fungus ) );
                }
            }
        }
    }
}

TEST_CASE( "anticonvulsant", "[iuse][anticonvulsant]" )
{
    avatar dummy;
    dummy.normalize();

    item_location anticonvulsant = dummy.i_add( item( itype_diazepam, calendar::turn ) );

    REQUIRE( dummy.has_item_with( []( const item & it ) {
        return it.typeId() == itype_diazepam;
    } ) );

    GIVEN( "avatar has the shakes" ) {
        dummy.add_effect( effect_shakes, 1_hours );
        REQUIRE( dummy.has_effect( effect_shakes ) );

        WHEN( "they use an anticonvulsant drug" ) {
            ccb::domains::character::consume( dummy,  anticonvulsant );

            THEN( "anticonvulsant was used up" ) {
                CHECK_FALSE( dummy.has_item_with( []( const item & it ) {
                    return it.typeId() == itype_diazepam;
                } ) );

                AND_THEN( "it cures the shakes" ) {
                    CHECK_FALSE( dummy.has_effect( effect_shakes ) );

                    AND_THEN( "it has side-effects" ) {
                        CHECK( dummy.has_effect( effect_valium ) );
                        CHECK( dummy.has_effect( effect_high ) );
                        CHECK( dummy.has_effect( effect_took_anticonvulsant_visible ) );
                    }
                }
            }
        }
    }
}

// test the `iuse::oxygen_bottle` function
TEST_CASE( "oxygen_tank", "[iuse][oxygen_bottle]" )
{
    avatar dummy;
    if( g != nullptr ) {
        dummy.bind_world( &g->runtime() );
    }
    dummy.normalize();

    item oxygen( itype_oxygen_tank );
    oxygen.ammo_set( itype_oxygen );

    int charges_before = oxygen.ammo_remaining( );
    REQUIRE( charges_before > 0 );

    // Ensure baseline painkiller value to measure painkiller effects
    dummy.set_painkiller( 0 );
    REQUIRE( dummy.get_painkiller() == 0 );

    GIVEN( "avatar is suffering from smoke inhalation" ) {
        dummy.add_effect( effect_smoke_lungs, 1_hours );
        REQUIRE( dummy.has_effect( effect_smoke_lungs ) );

        THEN( "a dose of oxygen relieves the smoke inhalation" ) {
            dummy.invoke_item( &oxygen );
            CHECK( oxygen.ammo_remaining( ) == charges_before - 1 );
            CHECK_FALSE( dummy.has_effect( effect_smoke_lungs ) );

            AND_THEN( "it acts as a mild painkiller" ) {
                CHECK( dummy.get_painkiller() == 2 );
            }
        }
    }

    GIVEN( "avatar is suffering from tear gas" ) {
        dummy.add_effect( effect_teargas, 1_hours );
        REQUIRE( dummy.has_effect( effect_teargas ) );

        THEN( "a dose of oxygen relieves the effects of tear gas" ) {
            dummy.invoke_item( &oxygen );
            CHECK( oxygen.ammo_remaining( ) == charges_before - 1 );
            CHECK_FALSE( dummy.has_effect( effect_teargas ) );

            AND_THEN( "it acts as a mild painkiller" ) {
                CHECK( dummy.get_painkiller() == 2 );
            }
        }
    }

    GIVEN( "avatar is suffering from asthma" ) {
        dummy.add_effect( effect_asthma, 1_hours );
        REQUIRE( dummy.has_effect( effect_asthma ) );

        THEN( "a dose of oxygen relieves the effects of asthma" ) {
            dummy.invoke_item( &oxygen );
            CHECK( oxygen.ammo_remaining( ) == charges_before - 1 );
            CHECK_FALSE( dummy.has_effect( effect_asthma ) );

            AND_THEN( "it acts as a mild painkiller" ) {
                CHECK( dummy.get_painkiller() == 2 );
            }
        }
    }

    GIVEN( "avatar has no ill effects for the oxygen to treat" ) {
        REQUIRE_FALSE( dummy.has_effect( effect_smoke_lungs ) );
        REQUIRE_FALSE( dummy.has_effect( effect_teargas ) );
        REQUIRE_FALSE( dummy.has_effect( effect_asthma ) );

        WHEN( "they are not already stimulated" ) {
            dummy.set_stim( 0 );
            REQUIRE( dummy.get_stim() == 0 );

            THEN( "a dose of oxygen is stimulating" ) {
                dummy.invoke_item( &oxygen );
                CHECK( oxygen.ammo_remaining( ) == charges_before - 1 );
                // values should match iuse function `oxygen_bottle`
                CHECK( dummy.get_stim() == 8 );

                AND_THEN( "it acts as a stronger painkiller" ) {
                    CHECK( dummy.get_painkiller() == 4 );
                }
            }
        }

        WHEN( "they are already quite stimulated" ) {
            // "quite stimulated" meaning the max-stimulation cutoff defined in
            // iuse function `oxygen_bottle`, which should match `max_stim` here:
            int max_stim = 16;

            dummy.set_stim( max_stim );
            REQUIRE( dummy.get_stim() == max_stim );

            THEN( "a dose of oxygen has no additional stimulation effects" ) {
                dummy.invoke_item( &oxygen );
                CHECK( oxygen.ammo_remaining( ) == charges_before - 1 );
                CHECK( dummy.get_stim() == max_stim );

                AND_THEN( "it acts as a mild painkiller" ) {
                    CHECK( dummy.get_painkiller() == 2 );
                }
            }
        }
    }
}

// test caffeine delivery through the caffeine vitamin
TEST_CASE( "caffeine_and_atomic_caffeine", "[iuse][caff][atomic_caff]" )
{
    avatar dummy;
    dummy.normalize();

    // Baseline sleepiness level before caffeinating
    int sleepiness_before = 200;
    dummy.set_sleepiness( sleepiness_before );

    // No stimulants or radiation
    dummy.set_stim( 0 );
    dummy.set_rad( 0 );
    REQUIRE( dummy.get_stim() == 0 );
    REQUIRE( dummy.get_rad() == 0 );

    SECTION( "coffee delivers caffeine to the stomach without an instant effect" ) {
        item coffee( itype_coffee, calendar::turn_zero, item::default_charges_tag{} );
        ccb::domains::character::consume( dummy,  coffee );
        CHECK( dummy.metabolism().stomach.get_vitamin( vitamin_caffeine ) == 90 );
        CHECK( dummy.get_stim() == 0 );
        // Drug vitamins absorb on the first stomach step, so any sleepiness
        // relief comes later through the caffeine_eff effect, not right away.
        CHECK( dummy.get_sleepiness() == sleepiness_before );
    }

    SECTION( "atomic coffee delivers a larger dose" ) {
        item atomic_coffee( itype_atomic_coffee, calendar::turn_zero, item::default_charges_tag{} );
        ccb::domains::character::consume( dummy,  atomic_coffee );
        CHECK( dummy.metabolism().stomach.get_vitamin( vitamin_caffeine ) == 200 );
        CHECK( dummy.get_stim() == 0 );
        CHECK( dummy.get_sleepiness() == sleepiness_before );
    }
}

TEST_CASE( "towel", "[iuse][towel]" )
{
    avatar dummy;
    if( g != nullptr ) {
        dummy.bind_world( &g->runtime() );
    }
    dummy.normalize();

    item towel( itype_towel, calendar::turn_zero, item::default_charges_tag{} );

    GIVEN( "avatar is wet" ) {
        // Saturate torso, head, and both arms
        ccb::domains::character::drench( dummy,  100, { body_part_torso, body_part_head, body_part_arm_l, body_part_arm_r },
                                         false );
        REQUIRE( dummy.get_part_wetness( bodypart_id( "torso" ) ) > 0 );
        REQUIRE( dummy.get_part_wetness( bodypart_id( "head" ) ) > 0 );
        REQUIRE( dummy.get_part_wetness( bodypart_id( "arm_l" ) ) > 0 );
        REQUIRE( dummy.get_part_wetness( bodypart_id( "arm_r" ) ) > 0 );

        WHEN( "they use a dry towel" ) {
            REQUIRE_FALSE( towel.has_flag( flag_WET ) );
            dummy.invoke_item( &towel );

            THEN( "it dries them off" ) {
                CHECK( dummy.get_part_wetness( bodypart_id( "torso" ) ) == 0 );
                CHECK( dummy.get_part_wetness( bodypart_id( "head" ) ) == 0 );
                CHECK( dummy.get_part_wetness( bodypart_id( "arm_l" ) ) == 0 );
                CHECK( dummy.get_part_wetness( bodypart_id( "arm_r" ) ) == 0 );

                AND_THEN( "the towel becomes wet" ) {
                    CHECK( towel.typeId().str() == "towel_wet" );
                }
            }
        }

        WHEN( "they use a wet towel" ) {
            towel.convert( itype_towel_wet );
            REQUIRE( towel.has_flag( flag_WET ) );
            dummy.invoke_item( &towel );

            THEN( "it does not dry them off" ) {
                CHECK( dummy.get_part_wetness( bodypart_id( "torso" ) ) > 0 );
                CHECK( dummy.get_part_wetness( bodypart_id( "head" ) ) > 0 );
                CHECK( dummy.get_part_wetness( bodypart_id( "arm_l" ) ) > 0 );
                CHECK( dummy.get_part_wetness( bodypart_id( "arm_r" ) ) > 0 );
            }
        }
    }

    GIVEN( "avatar has poor morale due to being wet" ) {
        ccb::domains::character::drench( dummy,  100, { body_part_torso, body_part_head, body_part_arm_l, body_part_arm_r },
                                         false );
        dummy.add_morale( morale_wet, -10, -10, 1_hours, 1_hours );
        REQUIRE( dummy.has_morale( morale_wet ) == -10 );

        WHEN( "they use a wet towel" ) {
            towel.convert( itype_towel_wet );
            REQUIRE( towel.has_flag( flag_WET ) );
            dummy.invoke_item( &towel );

            THEN( "it does not improve their morale" ) {
                CHECK( dummy.has_morale( morale_wet ) == -10 );
            }
        }

        WHEN( "they use a dry towel" ) {
            REQUIRE_FALSE( towel.has_flag( flag_WET ) );
            dummy.invoke_item( &towel );

            THEN( "it improves their morale" ) {
                CHECK( dummy.has_morale( morale_wet ) == 0 );

                AND_THEN( "the towel becomes wet" ) {
                    CHECK( towel.typeId() == itype_towel_wet );
                }
            }
        }
    }

    GIVEN( "avatar is slimed, boomered, glowing, and bile irritated." ) {
        dummy.add_effect( effect_slimed, 1_hours );
        dummy.add_effect( effect_boomered, 1_hours );
        dummy.add_effect( effect_glowing, 1_hours );
        dummy.add_effect( effect_bile_irritant, 1_hours );
        REQUIRE( dummy.has_effect( effect_slimed ) );
        REQUIRE( dummy.has_effect( effect_boomered ) );
        REQUIRE( dummy.has_effect( effect_glowing ) );
        REQUIRE( dummy.has_effect( effect_bile_irritant ) );

        WHEN( "they use a dry towel" ) {
            REQUIRE_FALSE( towel.has_flag( flag_WET ) );
            dummy.invoke_item( &towel );

            THEN( "it removes all those effects at once" ) {
                CHECK_FALSE( dummy.has_effect( effect_slimed ) );
                CHECK_FALSE( dummy.has_effect( effect_boomered ) );
                CHECK_FALSE( dummy.has_effect( effect_glowing ) );
                CHECK_FALSE( dummy.has_effect( effect_bile_irritant ) );

                AND_THEN( "the towel becomes filthy" ) {
                    CHECK( towel.is_filthy() );
                }
            }
        }
    }

    GIVEN( "avatar is boomered and wet" ) {
        dummy.add_effect( effect_boomered, 1_hours );
        dummy.add_morale( morale_wet, -10, -10, 1_hours, 1_hours );
        REQUIRE( std::abs( dummy.has_morale( morale_wet ) ) );

        WHEN( "they use a dry towel" ) {
            REQUIRE_FALSE( towel.has_flag( flag_WET ) );
            dummy.invoke_item( &towel );

            THEN( "it removes the boomered effect, but not the wetness" ) {
                CHECK_FALSE( dummy.has_effect( effect_boomered ) );
                CHECK( std::abs( dummy.has_morale( morale_wet ) ) );

                AND_THEN( "the towel becomes filthy" ) {
                    CHECK( towel.is_filthy() );
                }
            }
        }
    }
}

TEST_CASE( "thorazine", "[iuse][thorazine]" )
{
    avatar dummy;
    dummy.normalize();
    item_location thorazine = dummy.i_add( item( itype_thorazine, calendar::turn ) );

    REQUIRE( dummy.has_item_with( []( const item & it ) {
        return it.typeId() == itype_thorazine;
    } ) );
    dummy.set_sleepiness( 0 );

    GIVEN( "avatar has hallucination, visuals, and high effects" ) {
        dummy.add_effect( effect_hallu, 1_hours );
        dummy.add_effect( effect_visuals, 1_hours );
        dummy.add_effect( effect_high, 1_hours );
        REQUIRE( dummy.has_effect( effect_hallu ) );
        REQUIRE( dummy.has_effect( effect_visuals ) );
        REQUIRE( dummy.has_effect( effect_high ) );

        WHEN( "they take some thorazine" ) {
            ccb::domains::character::consume( dummy,  thorazine );

            THEN( "it relieves all those effects with a single dose" ) {
                CHECK_FALSE( dummy.has_item_with( []( const item & it ) {
                    return it.typeId() == itype_thorazine;
                } ) );
                REQUIRE_FALSE( dummy.has_effect( effect_hallu ) );
                REQUIRE_FALSE( dummy.has_effect( effect_visuals ) );
                REQUIRE_FALSE( dummy.has_effect( effect_high ) );

                AND_THEN( "it causes some sleepiness" ) {
                    CHECK( dummy.get_sleepiness() >= 5 );
                }
            }
        }
    }

    GIVEN( "avatar has already taken some thorazine" ) {
        item thora( itype_thorazine, calendar::turn );
        ccb::domains::character::consume( dummy,  thora );

        REQUIRE( dummy.has_item_with( []( const item & it ) {
            return it.typeId() == itype_thorazine;
        } ) );

        REQUIRE( dummy.has_effect( effect_took_thorazine ) );

        WHEN( "they take more thorazine" ) {
            ccb::domains::character::consume( dummy,  thorazine );

            THEN( "it only causes more sleepiness" ) {
                CHECK_FALSE( dummy.has_item_with( []( const item & it ) {
                    return it.typeId() == itype_thorazine;
                } ) );
                CHECK( dummy.get_sleepiness() >= 20 );
            }
        }
    }
}

TEST_CASE( "prozac", "[iuse][prozac]" )
{
    avatar dummy;
    dummy.normalize();

    item prozac( itype_prozac, calendar::turn_zero, item::default_charges_tag{} );

    SECTION( "prozac gives prozac and visible prozac effect" ) {
        REQUIRE_FALSE( dummy.has_effect( effect_took_prozac ) );
        REQUIRE_FALSE( dummy.has_effect( effect_took_prozac_visible ) );

        ccb::domains::character::consume( dummy,  prozac );
        CHECK( dummy.has_effect( effect_took_prozac ) );
        CHECK( dummy.has_effect( effect_took_prozac_visible ) );
    }

    SECTION( "taking prozac twice gives a stimulant effect" ) {
        dummy.set_stim( 0 );

        ccb::domains::character::consume( dummy,  prozac );
        CHECK( dummy.get_stim() == -5 ); // The iuse action gives +0 and item itself -5
        item second_prozac( itype_prozac, calendar::turn_zero, item::default_charges_tag{} );
        ccb::domains::character::consume( dummy,  second_prozac );
        CHECK( dummy.get_stim() == -7 ); // Second iuse gives +3
    }
}

TEST_CASE( "inhaler", "[iuse][inhaler]" )
{
    clear_avatar();
    avatar &dummy = get_avatar();
    item inhaler( itype_inhaler );
    inhaler.ammo_set( itype_albuterol );
    REQUIRE( inhaler.ammo_remaining( ) > 0 );

    item_location inhaler_loc = dummy.i_add( inhaler );
    REQUIRE( dummy.has_item( *inhaler_loc ) );

    GIVEN( "avatar is suffering from smoke inhalation" ) {
        dummy.add_effect( effect_smoke_lungs, 1_hours );
        REQUIRE( dummy.has_effect( effect_smoke_lungs ) );

        THEN( "inhaler relieves it" ) {
            dummy.use( inhaler_loc );
            CHECK_FALSE( dummy.has_effect( effect_smoke_lungs ) );
        }
    }

    GIVEN( "avatar is suffering from asthma" ) {
        dummy.add_effect( effect_asthma, 1_hours );
        REQUIRE( dummy.has_effect( effect_asthma ) );

        THEN( "inhaler relieves the effects of asthma" ) {
            dummy.use( inhaler_loc );
            CHECK_FALSE( dummy.has_effect( effect_asthma ) );
        }
    }

    GIVEN( "avatar is not suffering from asthma" ) {
        REQUIRE_FALSE( dummy.has_effect( effect_asthma ) );

        THEN( "inhaler reduces sleepiness" ) {
            dummy.set_sleepiness( 10 );
            dummy.use( inhaler_loc );
            CHECK( dummy.get_sleepiness() < 10 );
        }
    }
}

TEST_CASE( "panacea", "[iuse][panacea]" )
{
    avatar dummy;
    dummy.normalize();

    item panacea( itype_panacea, calendar::turn_zero, item::default_charges_tag{} );

    SECTION( "panacea gives cure-all effect" ) {
        REQUIRE_FALSE( dummy.has_effect( effect_cureall ) );

        ccb::domains::character::consume( dummy,  panacea );
        CHECK( dummy.has_effect( effect_cureall ) );
    }
}

TEST_CASE( "xanax", "[iuse][xanax]" )
{
    avatar dummy;
    dummy.normalize();

    item xanax( itype_xanax, calendar::turn_zero, item::default_charges_tag{} );

    SECTION( "xanax gives xanax and visible xanax effects" ) {
        REQUIRE_FALSE( dummy.has_effect( effect_took_xanax ) );
        REQUIRE_FALSE( dummy.has_effect( effect_took_xanax_visible ) );

        ccb::domains::character::consume( dummy,  xanax );
        CHECK( dummy.has_effect( effect_took_xanax ) );
        CHECK( dummy.has_effect( effect_took_xanax_visible ) );
    }
}

// Gas mask has no charges_per_use; iuse::gasmask must drain the filter via
// ammo_consume directly. consume_tool_uses bails out without draining when
// charges_to_use() is zero.
TEST_CASE( "gasmask_filter_drains_on_full_absorption", "[iuse][gasmask]" )
{
    avatar dummy;
    dummy.bind_world( &g->runtime() );
    dummy.normalize();
    map &here = get_map();
    const tripoint_bub_ms pos = dummy.pos_bub( here );

    item mask( itype_mask_gas, calendar::turn, item::default_charges_tag{}, &g->runtime() );
    REQUIRE( mask.put_in( item( itype_gasfilter_med, calendar::turn, item::default_charges_tag{},
                                &g->runtime() ), pocket_type::MAGAZINE_WELL ).success() );
    const int charges_before = mask.ammo_remaining();
    REQUIRE( charges_before > 0 );

    item_location mask_loc = dummy.i_add( mask );
    REQUIRE( dummy.wear( mask_loc, false ) );
    item *worn_mask = dummy.inventory_state().worn.top_items_loc( dummy ).front().get_item();
    REQUIRE( worn_mask != nullptr );
    REQUIRE( dummy.is_worn( *worn_mask ) );

    worn_mask->active = true;
    worn_mask->set_var( "gas_absorbed", 60 );

    iuse::gasmask( &dummy, worn_mask, pos );

    CHECK( worn_mask->ammo_remaining() == charges_before - 1 );
    CHECK( worn_mask->get_var( "gas_absorbed", -1 ) == 0 );
}

TEST_CASE( "ground_active_iuse_ticks_do_not_require_carrier", "[iuse][gasmask]" )
{
    map &here = get_map();
    const tripoint_bub_ms pos = get_player_character().pos_bub( here );
    here.i_clear( pos );

    SECTION( "active gasmask ticks on ground and deactivates when empty" ) {
        item mask( itype_mask_gas, calendar::turn, item::default_charges_tag{}, &g->runtime() );
        REQUIRE( mask.put_in( item( itype_gasfilter_med, calendar::turn, item::default_charges_tag{},
                                    &g->runtime() ), pocket_type::MAGAZINE_WELL ).success() );
        mask.active = true;
        mask.set_var( "overwrite_env_resist", 15 );
        item &ground_mask = here.add_item_or_charges( pos, mask );
        REQUIRE( ground_mask.active );

        REQUIRE_NOTHROW( ground_mask.type->tick( nullptr, ground_mask, &here, pos ) );
        CHECK( ground_mask.active );
        CHECK( ground_mask.get_var( "overwrite_env_resist", 0 ) == 15 );

        REQUIRE_NOTHROW( iuse::gasmask( nullptr, &ground_mask, pos ) );
        CHECK( ground_mask.active );

        ground_mask.remove_items_with( []( const item & it ) {
            return it.typeId() == itype_gasfilter_med;
        } );
        REQUIRE( ground_mask.ammo_remaining() == 0 );
        REQUIRE_NOTHROW( ground_mask.type->tick( nullptr, ground_mask, &here, pos ) );
        CHECK_FALSE( ground_mask.active );
        CHECK( ground_mask.get_var( "overwrite_env_resist", -1 ) == 0 );
    }

    SECTION( "active papr blower ticks on ground without null dereference" ) {
        item blower( itype_id( "basic_papr_belt_on" ), calendar::turn, item::default_charges_tag{},
                     &g->runtime() );
        blower.active = true;
        blower.set_var( "gas_absorbed", 60 );
        item &ground_blower = here.add_item_or_charges( pos, blower );
        REQUIRE( ground_blower.active );

        REQUIRE_NOTHROW( ground_blower.type->tick( nullptr, ground_blower, &here, pos ) );
        CHECK( ground_blower.get_var( "gas_absorbed", -1 ) == 0 );

        ground_blower.remove_items_with( []( const item & it ) {
            return it.typeId() == itype_gasfilter_med;
        } );
        REQUIRE_NOTHROW( ground_blower.type->tick( nullptr, ground_blower, &here, pos ) );
        CHECK_FALSE( ground_blower.active );
    }

    SECTION( "active remotevehcontrol deactivates cleanly without operator" ) {
        item controller( itype_id( "remotevehcontrol" ), calendar::turn, item::default_charges_tag{},
                         &g->runtime() );
        controller.active = true;
        item &ground_ctrl = here.add_item_or_charges( pos, controller );
        REQUIRE( ground_ctrl.active );

        REQUIRE_NOTHROW( iuse::remoteveh_tick( nullptr, &ground_ctrl, pos ) );
        CHECK_FALSE( ground_ctrl.active );
    }

    here.i_clear( pos );
}
