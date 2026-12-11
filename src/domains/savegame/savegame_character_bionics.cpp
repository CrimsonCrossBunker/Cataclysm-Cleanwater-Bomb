#include "domains/savegame/savegame_internal.h"
#include "domains/savegame/savegame.h"

#include <algorithm>
#include <vector>

#include "domains/character/bionics.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/character/character.h"
#include "domains/items/flag.h"
#include "domains/items/inventory.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/itype.h"
#include "domains/systems/cata_variant.h"
#include "domains/systems/debug.h"
#include "domains/systems/type_id.h"

namespace
{

const itype_id fuel_type_battery( "battery" );
const itype_id fuel_type_chem_ethanol( "chem_ethanol" );
const itype_id fuel_type_gasoline( "gasoline" );
const itype_id fuel_type_motor_oil( "motor_oil" );
const itype_id itype_internal_battery_compartment( "internal_battery_compartment" );
const itype_id itype_internal_ethanol_tank( "internal_ethanol_tank" );
const itype_id itype_internal_gasoline_tank( "internal_gasoline_tank" );
const itype_id itype_internal_oil_tank( "internal_oil_tank" );
const itype_id itype_medium_battery_cell( "medium_battery_cell" );

void migrate_integrated_pseudo_fuel( Character &who, item &pseudo, const itype_id &b_it )
{
    if( b_it == itype_internal_gasoline_tank && !who.get_value( "gasoline" ).is_empty() ) {
        item gasoline( fuel_type_gasoline );
        gasoline.charges = who.get_value( "gasoline" ).dbl();
        who.remove_value( "gasoline" );
        pseudo.put_in( gasoline, pocket_type::CONTAINER );
    } else if( b_it == itype_internal_ethanol_tank && !who.get_value( "alcohol" ).is_empty() ) {
        item ethanol( fuel_type_chem_ethanol );
        ethanol.charges = who.get_value( "alcohol" ).dbl();
        who.remove_value( "alcohol" );
        pseudo.put_in( ethanol, pocket_type::CONTAINER );
    } else if( b_it == itype_internal_oil_tank && !who.get_value( "motor_oil" ).is_empty() ) {
        item oil( fuel_type_motor_oil );
        oil.charges = who.get_value( "motor_oil" ).dbl();
        who.remove_value( "motor_oil" );
        pseudo.put_in( oil, pocket_type::CONTAINER );
    } else if( b_it == itype_internal_battery_compartment && !who.get_value( "battery" ).is_empty() ) {
        item battery( itype_medium_battery_cell );
        item battery_charge( fuel_type_battery );
        battery_charge.charges = std::min( 500., who.get_value( "battery" ).dbl() );
        battery.put_in( battery_charge, pocket_type::MAGAZINE );
        who.remove_value( "battery" );
        pseudo.put_in( battery, pocket_type::MAGAZINE_WELL );
    }
}

void migrate_character_bionic_uids( Character &who )
{
    auto &body = who.body_state();
    for( bionic &bio : *body.my_bionics ) {
        // Assign UID if missing before applying other migrations
        if( !bio.get_uid() ) {
            bio.set_uid( ccb::domains::character::generate_bionic_uid( who ) );
            // Migrated bionics might not have their initial weapon yet
            if( !bio.has_weapon() && bio.id->fake_weapon.is_valid() ) {
                const item new_weapon = item( bio.id->fake_weapon );
                bio.install_weapon( new_weapon, true );
            }
        }
    }

    item_location weapon = who.get_wielded_item();
    bool has_old_bionic_weapon = !ccb::domains::character::is_using_bionic_weapon( who ) && weapon &&
                                 ( weapon->has_flag( flag_BIONIC_WEAPON ) || weapon->has_flag( flag_BIONIC_GUN ) ) &&
                                 weapon->has_flag( flag_NO_UNWIELD ) && !weapon->ethereal;

    const auto find_parent = [&who]( bionic_id & bio_id ) {
        for( const bionic &bio : *who.body_state().my_bionics ) {
            if( std::find( bio.id->included_bionics.begin(), bio.id->included_bionics.end(),
                           bio_id ) != bio.id->included_bionics.end() ) {
                return bio.get_uid();
            }
        }
        return bionic_uid( 0 );
    };

    // Migrations that depend on UIDs
    for( bionic &bio : *body.my_bionics ) {
        if( has_old_bionic_weapon && bio.powered && bio.has_weapon() &&
            bio.get_weapon().typeId() == who.get_wielded_item()->typeId() ) {
            body.weapon_bionic_uid = bio.get_uid();
            has_old_bionic_weapon = false;
        }
        // Assign parent if missing
        if( bio.id->included ) {
            if( !bio.get_parent_uid() ) {
                if( bionic_uid parent_uid = find_parent( bio.id ) ) {
                    bio.set_parent_uid( parent_uid );
                } else {
                    debugmsg( "Migration failed when trying to find a candidate parent bionic for \"%s\"",
                              bio.id.str() );
                }
            }
        } else if( bio.get_parent_uid() ) {
            // Previously integrated CBM is now standalone
            bio.set_parent_uid( 0 );
        }
    }

    if( has_old_bionic_weapon ) {
        debugmsg( "Couldn't find the bionic UID for the current bionic weapon.  You will need to reactivate it." );
        who.set_wielded_item( item() );
    }

    // Add included bionics that somehow hadn't been added on install
    // or are missing after a save migration
    for( const bionic &bio : *body.my_bionics ) {
        for( const bionic_id &bid : bio.id->included_bionics ) {
            if( !who.has_bionic( bid ) ) {
                who.add_bionic( bid, bio.get_uid() );
            }
        }
    }
}

void migrate_character_bionic_items( Character &who )
{
    // Add missing pseudoitems
    std::vector<item_location> items = ccb::domains::character::top_items_loc( who );
    for( const bionic &bio : *who.body_state().my_bionics ) {
        for( const itype_id &b_it : bio.id->passive_pseudo_items ) {
            const bool pseudo_found = std::any_of( items.begin(), items.end(),
            [&b_it]( const item_location & it ) {
                return it->typeId() == b_it;
            } );
            if( pseudo_found ) {
                continue;
            }
            // No pseudoitem was found so add it.
            item pseudo( b_it );
            if( pseudo.has_flag( flag_INTEGRATED ) ) {
                migrate_integrated_pseudo_fuel( who, pseudo, b_it );
                who.wear_item( pseudo, false );
            }
        }
    }

    // Fixes bugged characters for CBM's preventing mutations.
    for( const bionic_id &bid : ccb::domains::character::get_bionics( who ) ) {
        for( const trait_id &mid : bid->canceled_mutations ) {
            if( who.has_trait( mid ) ) {
                ccb::domains::character::remove_mutation( who, mid );
            }
        }
    }
}

} // namespace

namespace ccb::internal::savegame_split
{

void migrate_character_bionics( Character &who )
{
    migrate_character_bionic_uids( who );
    migrate_character_bionic_items( who );
}

} // namespace ccb::internal::savegame_split
