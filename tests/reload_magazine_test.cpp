#include <functional>
#include <memory>
#include <set>
#include <vector>

#include "avatar.h"
#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/character/character.h"
#include "domains/items/inventory.h"
#include "item.h"
#include "domains/items/item_location.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/character/pimpl.h"
#include "domains/systems/type_id.h"
#include "domains/items/visitable.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_firearm_ops.h"

static const ammotype ammo_223( "223" );
static const ammotype ammo_38( "38" );

static const itype_id itype_223( "223" );
static const itype_id itype_357mag_fmj( "357mag_fmj" );
static const itype_id itype_38_special( "38_special" );
static const itype_id itype_556( "556" );
static const itype_id itype_9mm( "9mm" );
static const itype_id itype_backpack( "backpack" );
static const itype_id itype_debug_modular_m4_carbine( "debug_modular_m4_carbine" );
static const itype_id itype_glockmag( "glockmag" );
static const itype_id itype_stanag30( "stanag30" );
static const itype_id itype_sw_619( "sw_619" );

// NOLINTNEXTLINE(readability-function-size)
TEST_CASE( "reload_magazine", "[magazine] [visitable] [item] [item_location] [reload]" )
{
    const itype_id gun_id = itype_debug_modular_m4_carbine;
    const ammotype gun_ammo = ammo_223;
    const itype_id ammo_id = itype_556; // any type of compatible ammo
    const itype_id alt_ammo = itype_223; // any alternative type of compatible ammo
    const itype_id bad_ammo = itype_9mm; // any type of incompatible ammo
    const itype_id mag_id = itype_stanag30; // must be set to default magazine
    const itype_id bad_mag = itype_glockmag; // any incompatible magazine
    const int mag_cap = 30; // amount of bullets that fit into default magazine

    CHECK( ammo_id != alt_ammo );
    CHECK( ammo_id != bad_ammo );
    CHECK( alt_ammo != bad_ammo );
    CHECK( mag_id != bad_mag );
    CHECK( mag_cap > 0 );

    avatar &player_character = get_avatar();
    ccb::domains::character::clear_worn( player_character );
    player_character.inventory_state().inv->clear();
    player_character.remove_weapon();
    player_character.wear_item( item( itype_backpack ) ); // so we don't drop anything

    item_location mag = player_character.i_add( item( mag_id ) );
    const item ammo_it( itype_556 ); // any type of compatible ammo
    const item alt_ammo_it( itype_223 ); // any alternative type of compatible ammo
    const item bad_ammo_it( itype_9mm ); // any type of incompatible ammo
    const item mag_it( itype_stanag30 ); // must be set to default magazine
    const item bad_mag_it( itype_glockmag ); // any incompatible magazine
    CHECK( mag->is_magazine() );
    CHECK( ccb::domains::items::is_reloadable( *(mag) ) );
    CHECK( ccb::domains::items::can_reload_with( *(mag),  ammo_it, true ) );
    CHECK( ccb::domains::items::can_reload_with( *(mag),  alt_ammo_it, true ) );
    CHECK_FALSE( ccb::domains::items::can_reload_with( *(mag),  bad_ammo_it, true ) );
    CHECK( ccb::domains::character::can_reload( player_character,  mag_it ) );
    CHECK( ccb::domains::character::can_reload( player_character,  *mag, &ammo_it ) );
    CHECK( ccb::domains::character::can_reload( player_character,  *mag, &alt_ammo_it ) );
    CHECK_FALSE( ccb::domains::character::can_reload( player_character,  *mag, &bad_ammo_it ) );
    CHECK( mag->ammo_types().count( gun_ammo ) );
    CHECK( ccb::domains::items::ammo_capacity( *(mag),  gun_ammo ) == mag_cap );
    CHECK( mag->ammo_current().is_null() );
    CHECK( !ccb::domains::items::has_ammo_data( *(mag) ) );

    GIVEN( "An empty magazine" ) {
        CHECK( mag->ammo_remaining( ) == 0 );

        WHEN( "the magazine is reloaded with incompatible ammo" ) {
            item_location ammo = player_character.i_add( item( bad_ammo ) );
            bool ok = ccb::domains::items::reload( *(mag),  player_character, ammo, ccb::domains::items::ammo_capacity( *(mag),  gun_ammo ) );
            THEN( "reloading should fail" ) {
                REQUIRE_FALSE( ok );
                REQUIRE( mag->ammo_remaining( ) == 0 );
            }
        }

        WHEN( "the magazine is loaded with an excess of ammo" ) {
            item_location ammo = player_character.i_add( item( ammo_id, calendar::turn, mag_cap + 5 ) );
            REQUIRE( ammo->charges == mag_cap + 5 );

            bool ok = ccb::domains::items::reload( *(mag),  player_character, ammo, ccb::domains::items::ammo_capacity( *(mag),  gun_ammo ) );
            THEN( "reloading is successful" ) {
                REQUIRE( ok );

                AND_THEN( "the current ammo is updated" ) {
                    REQUIRE( mag->ammo_current() == ammo_id );
                    REQUIRE( ccb::domains::items::has_ammo_data( *(mag) ) );
                }
                AND_THEN( "the magazine is filled to capacity" ) {
                    REQUIRE( ccb::domains::items::remaining_ammo_capacity( *(mag) ) == 0 );
                }
                AND_THEN( "a single correctly sized ammo stack remains in the inventory" ) {
                    std::vector<const item *> found;
                    player_character.visit_items( [&ammo_id, &found]( const item * e, item * ) {
                        if( e->typeId() == ammo_id ) {
                            found.push_back( e );
                        }
                        // ignore ammo contained within guns or magazines
                        return ( e->is_gun() || e->is_magazine() ) ? VisitResponse::SKIP : VisitResponse::NEXT;
                    } );
                    REQUIRE( found.size() == 1 );
                    REQUIRE( found[0]->charges == 5 );
                }
            }
        }

        WHEN( "the magazine is partially reloaded with compatible ammo" ) {
            item_location ammo = player_character.i_add( item( ammo_id, calendar::turn, mag_cap - 2 ) );
            REQUIRE( ammo->charges == mag_cap - 2 );

            bool ok = ccb::domains::items::reload( *(mag),  player_character, ammo, ccb::domains::items::ammo_capacity( *(mag),  gun_ammo ) );
            THEN( "reloading is successful" ) {
                REQUIRE( ok );

                AND_THEN( "the current ammo is updated" ) {
                    REQUIRE( mag->ammo_current() == ammo_id );
                    REQUIRE( ccb::domains::items::has_ammo_data( *(mag) ) );
                }
                AND_THEN( "the magazine is filled with the correct quantity" ) {
                    REQUIRE( mag->ammo_remaining( ) == mag_cap - 2 );
                }
                AND_THEN( "the ammo stack was completely used" ) {
                    std::vector<const item *> found;
                    player_character.visit_items( [&ammo_id, &found]( const item * e, item * ) {
                        if( e->typeId() == ammo_id ) {
                            found.push_back( e );
                        }
                        // ignore ammo contained within guns or magazines
                        return ( e->is_gun() || e->is_magazine() ) ? VisitResponse::SKIP : VisitResponse::NEXT;
                    } );
                    REQUIRE( found.empty() );
                }
            }

            AND_WHEN( "the magazine is further reloaded with matching ammo" ) {
                item_location ammo = player_character.i_add( item( ammo_id, calendar::turn, 10 ) );
                REQUIRE( ammo->charges == 10 );
                REQUIRE( mag->ammo_remaining( ) == mag_cap - 2 );

                bool ok = ccb::domains::items::reload( *(mag),  player_character, ammo, ccb::domains::items::ammo_capacity( *(mag),  gun_ammo ) );
                THEN( "further reloading is successful" ) {
                    REQUIRE( ok );

                    AND_THEN( "the magazine is filled to capacity" ) {
                        REQUIRE( ccb::domains::items::remaining_ammo_capacity( *(mag) ) == 0 );
                    }
                    AND_THEN( "a single correctly sized ammo stack remains in the inventory" ) {
                        std::vector<const item *> found;
                        player_character.visit_items( [&ammo_id, &found]( const item * e, item * ) {
                            if( e->typeId() == ammo_id ) {
                                found.push_back( e );
                            }
                            // ignore ammo contained within guns or magazines
                            return ( e->is_gun() || e->is_magazine() ) ? VisitResponse::SKIP : VisitResponse::NEXT;
                        } );
                        REQUIRE( found.size() == 1 );
                        REQUIRE( found[0]->charges == 8 );
                    }
                }
            }

            AND_WHEN( "the magazine is further reloaded with compatible but different ammo" ) {
                item_location ammo = player_character.i_add( item( alt_ammo ) );
                bool ok = ccb::domains::items::reload( *(mag),  player_character, ammo, ccb::domains::items::ammo_capacity( *(mag),  gun_ammo ) );
                THEN( "further reloading should be succesful" ) {
                    REQUIRE( ok );
                    REQUIRE( mag->ammo_remaining( ) == mag_cap );
                }
            }

            AND_WHEN( "the magazine is further reloaded with incompatible ammo" ) {
                item_location ammo = player_character.i_add( item( bad_ammo ) );
                bool ok = ccb::domains::items::reload( *(mag),  player_character, ammo, ccb::domains::items::ammo_capacity( *(mag),  gun_ammo ) );
                THEN( "further reloading should fail" ) {
                    REQUIRE_FALSE( ok );
                    REQUIRE( mag->ammo_remaining( ) == mag_cap - 2 );
                }
            }
        }
    }

    GIVEN( "an empty gun without an integral magazine" ) {
        item_location gun = player_character.i_add( item( gun_id ) );
        CHECK( gun->is_gun() );
        CHECK( ccb::domains::items::is_reloadable( *(gun) ) );
        CHECK( ccb::domains::character::can_reload( player_character,  *gun ) );
        CHECK( ccb::domains::character::can_reload( player_character,  *gun, &mag_it ) );
        CHECK_FALSE( ccb::domains::character::can_reload( player_character,  *gun, &ammo_it ) );
        CHECK_FALSE( ccb::domains::items::magazine_integral( *(gun) ) );
        CHECK( ccb::domains::items::magazine_default( *(gun) ) == mag_id );
        CHECK( ccb::domains::items::magazine_compatible( *(gun) ).count( mag_id ) == 1 );
        CHECK( ccb::domains::items::magazine_current( *(gun) ) == nullptr );
        CHECK( item( ccb::domains::items::magazine_default( *(gun) ) ).ammo_types().count( gun_ammo ) );
        CHECK( ccb::domains::items::ammo_capacity( *(gun),  gun_ammo ) == 0 );
        CHECK( gun->ammo_remaining( ) == 0 );
        CHECK( gun->ammo_current().is_null() );
        CHECK( !ccb::domains::items::has_ammo_data( *(gun) ) );

        WHEN( "the gun is reloaded with an incompatible magazine" ) {
            item_location mag = player_character.i_add( item( bad_mag ) );
            bool ok = ccb::domains::items::reload( *(gun),  player_character, mag, 1 );
            THEN( "reloading should fail" ) {
                REQUIRE_FALSE( ok );
                REQUIRE_FALSE( ccb::domains::items::magazine_current( *(gun) ) );
            }
        }

        WHEN( "the gun is reloaded with an empty compatible magazine" ) {
            CHECK( mag->ammo_remaining( ) == 0 );

            bool ok = ccb::domains::items::reload( *(gun),  player_character, mag, 1 );
            THEN( "reloading is successful" ) {
                REQUIRE( ok );
                REQUIRE( ccb::domains::items::magazine_current( *(gun) ) );

                AND_THEN( "the gun contains the correct magazine" ) {
                    REQUIRE( ccb::domains::items::magazine_current( *(gun) )->typeId() == mag_id );
                }
                AND_THEN( "the ammo type for the gun remains unchanged" ) {
                    REQUIRE( item( ccb::domains::items::magazine_default( *(gun) ) ).ammo_types().count( gun_ammo ) );
                }
                AND_THEN( "the ammo capacity is correctly set" ) {
                    REQUIRE( ccb::domains::items::ammo_capacity( *(gun),  gun_ammo ) == mag_cap );
                }
                AND_THEN( "the gun contains no ammo" ) {
                    REQUIRE( gun->ammo_current().is_null() );
                    REQUIRE( gun->ammo_remaining( ) == 0 );
                    REQUIRE( !ccb::domains::items::has_ammo_data( *(gun) ) );
                }
            }
        }

        WHEN( "the gun is reloaded with a partially filled compatible magazine" ) {
            mag->ammo_set( ammo_id, mag_cap - 2 );
            CHECK( mag->ammo_current() == ammo_id );
            CHECK( mag->ammo_remaining( ) == mag_cap - 2 );

            bool ok = ccb::domains::items::reload( *(gun),  player_character, mag, 1 );
            THEN( "reloading is successful" ) {
                REQUIRE( ok );
                REQUIRE( ccb::domains::items::magazine_current( *(gun) ) );

                AND_THEN( "the gun contains the correct magazine" ) {
                    REQUIRE( ccb::domains::items::magazine_current( *(gun) )->typeId() == mag_id );
                }
                AND_THEN( "the ammo type for the gun remains unchanged" ) {
                    REQUIRE( item( ccb::domains::items::magazine_default( *(gun) ) ).ammo_types().count( gun_ammo ) );
                }
                AND_THEN( "the ammo capacity is correctly set" ) {
                    REQUIRE( ccb::domains::items::ammo_capacity( *(gun),  gun_ammo ) == mag_cap );
                }
                AND_THEN( "the gun contains the correct amount and type of ammo" ) {
                    REQUIRE( gun->ammo_remaining( ) == mag_cap - 2 );
                    REQUIRE( gun->ammo_current() == ammo_id );
                    REQUIRE( ccb::domains::items::has_ammo_data( *(gun) ) );
                }

                AND_WHEN( "the guns magazine is further reloaded with compatible but different ammo" ) {
                    item_location ammo = player_character.i_add( item( alt_ammo, calendar::turn, 10 ) );
                    bool ok = ccb::domains::items::reload( *(ccb::domains::items::magazine_current( *(gun) )),  player_character, ammo, 10 );
                    THEN( "further reloading should be succesful" ) {
                        REQUIRE( ok );
                        REQUIRE( gun->ammo_remaining( ) == mag_cap );
                    }
                }

                AND_WHEN( "the guns magazine is further reloaded with incompatible ammo" ) {
                    item_location ammo = player_character.i_add( item( bad_ammo, calendar::turn, 10 ) );
                    bool ok = ccb::domains::items::reload( *(ccb::domains::items::magazine_current( *(gun) )),  player_character, ammo, 10 );
                    THEN( "further reloading should fail" ) {
                        REQUIRE_FALSE( ok );
                        REQUIRE( gun->ammo_remaining( ) == mag_cap - 2 );
                    }
                }

                AND_WHEN( "the guns magazine is further reloaded with matching ammo" ) {
                    item_location ammo = player_character.i_add( item( ammo_id, calendar::turn, 10 ) );
                    REQUIRE( ammo->charges == 10 );

                    bool ok = ccb::domains::items::reload( *(ccb::domains::items::magazine_current( *(gun) )),  player_character, ammo, 10 );
                    THEN( "further reloading is successful" ) {
                        REQUIRE( ok );

                        AND_THEN( "the guns contained magazine is filled to capacity" ) {
                            REQUIRE( gun->ammo_remaining( ) == mag_cap );
                        }
                        AND_THEN( "a single correctly sized ammo stack remains in the inventory" ) {
                            std::vector<const item *> found;
                            player_character.visit_items( [&ammo_id, &found]( const item * e, item * ) {
                                if( e->typeId() == ammo_id ) {
                                    found.push_back( e );
                                }
                                // ignore ammo contained within guns or magazines
                                return ( e->is_gun() || e->is_magazine() ) ?
                                       VisitResponse::SKIP : VisitResponse::NEXT;
                            } );
                            REQUIRE( found.size() == 1 );
                            REQUIRE( found[0]->charges == 8 );
                        }
                    }
                }
                AND_WHEN( "the gun is reloaded with a full magazine" ) {
                    item_location another_mag = player_character.i_add( item( mag_id ) );
                    another_mag->ammo_set( ammo_id, mag_cap );
                    std::vector<item::reload_option> ammo_list;
                    CHECK( player_character.list_ammo( gun, ammo_list, false ) );
                    CHECK( !ammo_list.empty() );
                    bool ok = ccb::domains::items::reload( *(gun),  player_character, another_mag, 1 );
                    THEN( "the gun is now loaded with the full magazine" ) {
                        CHECK( ok );
                        CHECK( gun->ammo_remaining( ) == mag_cap );
                    }
                }
            }
        }
    }
}

TEST_CASE( "reload_revolver", "[visitable] [item] [item_location] [reload]" )
{
    map &here = get_map();
    const itype_id gun_id = itype_sw_619;
    const ammotype gun_ammo = ammo_38;
    const itype_id ammo_id = itype_38_special; // any type of compatible ammo
    const itype_id alt_ammo = itype_357mag_fmj; // any alternative type of compatible ammo
    const itype_id bad_ammo = itype_9mm; // any type of incompatible ammo
    const int mag_cap = 7; // amount of bullets that fit into cylinder

    const item ammo_it( itype_38_special ); // any type of compatible ammo

    CHECK( ammo_id != alt_ammo );
    CHECK( ammo_id != bad_ammo );
    CHECK( alt_ammo != bad_ammo );

    Character &player_character = get_player_character();
    ccb::domains::character::clear_worn( player_character );
    player_character.inventory_state().inv->clear();
    player_character.remove_weapon();
    player_character.wear_item( item( itype_backpack ) ); // so we don't drop anything

    GIVEN( "an empty gun with an integral magazine" ) {
        item_location gun = player_character.i_add( item( gun_id ) );
        CHECK( gun->is_gun() );
        CHECK( ccb::domains::items::is_reloadable( *(gun) ) );
        CHECK( ccb::domains::character::can_reload( player_character,  *gun ) );
        CHECK( ccb::domains::character::can_reload( player_character,  *gun, &ammo_it ) );
        CHECK( ccb::domains::items::magazine_integral( *(gun) ) );
        CHECK( ccb::domains::items::ammo_capacity( *(gun),  gun_ammo ) == mag_cap );
        CHECK( gun->ammo_remaining( ) == 0 );
        CHECK( gun->ammo_current().is_null() );
        CHECK( !ccb::domains::items::has_ammo_data( *(gun) ) );

        WHEN( "the gun is reloaded with incompatible ammo" ) {
            item_location ammo = player_character.i_add( item( bad_ammo ) );
            bool ok = ccb::domains::items::reload( *(gun),  player_character, ammo, ccb::domains::items::ammo_capacity( *(gun),  gun_ammo ) );
            THEN( "reloading should fail" ) {
                REQUIRE_FALSE( ok );
                REQUIRE( ccb::domains::items::ammo_remaining_linked( *(gun),  here ) == 0 );
            }
        }

        WHEN( "the gun is loaded with an excess of ammo" ) {
            item_location ammo = player_character.i_add( item( ammo_id, calendar::turn, mag_cap + 5 ) );
            REQUIRE( ammo->charges == mag_cap + 5 );

            bool ok = ccb::domains::items::reload( *(gun),  player_character, ammo, ccb::domains::items::ammo_capacity( *(gun),  gun_ammo ) );
            THEN( "reloading is successful" ) {
                REQUIRE( ok );

                AND_THEN( "the current ammo is updated" ) {
                    REQUIRE( gun->ammo_current() == ammo_id );
                    REQUIRE( ccb::domains::items::has_ammo_data( *(gun) ) );
                }
                AND_THEN( "the gun is filled to capacity" ) {
                    REQUIRE( ccb::domains::items::remaining_ammo_capacity( *(gun) ) == 0 );
                }
                AND_THEN( "a single correctly sized ammo stack remains in the inventory" ) {
                    std::vector<const item *> found;
                    player_character.visit_items( [&ammo_id, &found]( const item * e, item * ) {
                        if( e->typeId() == ammo_id ) {
                            found.push_back( e );
                        }
                        // ignore ammo contained within guns or magazines
                        return ( e->is_gun() || e->is_magazine() ) ? VisitResponse::SKIP : VisitResponse::NEXT;
                    } );
                    REQUIRE( found.size() == 1 );
                    REQUIRE( found[0]->charges == 5 );
                }
            }
        }

        WHEN( "the gun is partially reloaded with compatible ammo" ) {
            item_location ammo = player_character.i_add( item( ammo_id, calendar::turn, mag_cap - 2 ) );
            REQUIRE( ammo->charges == mag_cap - 2 );

            bool ok = ccb::domains::items::reload( *(gun),  player_character, ammo, ccb::domains::items::ammo_capacity( *(gun),  gun_ammo ) );
            THEN( "reloading is successful" ) {
                REQUIRE( ok == true );

                AND_THEN( "the current ammo is updated" ) {
                    REQUIRE( gun->ammo_current() == ammo_id );
                    REQUIRE( ccb::domains::items::has_ammo_data( *(gun) ) );
                }
                AND_THEN( "the gun is filled with the correct quantity" ) {
                    REQUIRE( gun->ammo_remaining( ) == mag_cap - 2 );
                }
                AND_THEN( "the ammo stack was completely used" ) {
                    std::vector<const item *> found;
                    player_character.visit_items( [&ammo_id, &found]( const item * e, item * ) {
                        if( e->typeId() == ammo_id ) {
                            found.push_back( e );
                        }
                        // ignore ammo contained within guns or magazines
                        return ( e->is_gun() || e->is_magazine() ) ? VisitResponse::SKIP : VisitResponse::NEXT;
                    } );
                    REQUIRE( found.empty() );
                }
            }

            AND_WHEN( "the gun is further reloaded with matching ammo" ) {
                item_location ammo = player_character.i_add( item( ammo_id, calendar::turn, 10 ) );
                REQUIRE( ammo->charges == 10 );
                REQUIRE( gun->ammo_remaining( ) == mag_cap - 2 );

                bool ok = ccb::domains::items::reload( *(gun),  player_character, ammo, ccb::domains::items::ammo_capacity( *(gun),  gun_ammo ) );
                THEN( "further reloading is successful" ) {
                    REQUIRE( ok );

                    AND_THEN( "the gun is filled to capacity" ) {
                        REQUIRE( ccb::domains::items::remaining_ammo_capacity( *(gun) ) == 0 );
                    }
                    AND_THEN( "a single correctly sized ammo stack remains in the inventory" ) {
                        std::vector<const item *> found;
                        player_character.visit_items( [&ammo_id, &found]( const item * e, item * ) {
                            if( e->typeId() == ammo_id ) {
                                found.push_back( e );
                            }
                            // ignore ammo contained within guns or magazines
                            return ( e->is_gun() || e->is_magazine() ) ? VisitResponse::SKIP : VisitResponse::NEXT;
                        } );
                        REQUIRE( found.size() == 1 );
                        REQUIRE( found[0]->charges == 8 );
                    }
                }
            }

            AND_WHEN( "the gun is further reloaded with compatible but different ammo" ) {
                item_location ammo = player_character.i_add( item( alt_ammo ) );
                bool ok = ccb::domains::items::reload( *(gun),  player_character, ammo, ccb::domains::items::ammo_capacity( *(gun),  gun_ammo ) );
                THEN( "further reloading should fail" ) {
                    REQUIRE_FALSE( ok );
                    REQUIRE( gun->ammo_remaining( ) == mag_cap - 2 );
                }
            }

            AND_WHEN( "the gun is further reloaded with incompatible ammo" ) {
                item_location ammo = player_character.i_add( item( bad_ammo ) );
                bool ok = ccb::domains::items::reload( *(gun),  player_character, ammo, ccb::domains::items::ammo_capacity( *(gun),  gun_ammo ) );
                THEN( "further reloading should fail" ) {
                    REQUIRE_FALSE( ok );
                    REQUIRE( gun->ammo_remaining( ) == mag_cap - 2 );
                }
            }
        }
    }
}
