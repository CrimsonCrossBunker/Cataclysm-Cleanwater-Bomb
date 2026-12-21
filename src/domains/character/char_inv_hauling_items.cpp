#include <algorithm>
#include <cstddef>
#include <functional>
#include <initializer_list>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#include "activities/activity_actor_definitions.h"
#include "activities/activity_helpers.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_action_guard.h"
#include "domains/items/item_source.h"
#include "domains/items/item_move.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/crafting/crafting.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_martial_arts.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/character/effect.h"
#include "domains/systems/enums.h"
#include "domains/systems/event_bus.h"
#include "domains/items/flag.h"
#include "domains/items/gun_mode.h"
#include "sim/world/world_runtime.h"
#include "domains/items/handle_liquid.h"
#include "domains/items/inventory.h"
#include "domains/items/item_disposition.h"
#include "domains/items/item_uid.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_stack.h"
#include "domains/items/item_tname.h"
#include "domains/items/item_unload.h"
#include "domains/systems/json.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/map/line.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/character/morale.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/items/pickup.h"
#include "domains/items/pocket_type.h"
#include "domains/systems/profession.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/items/visitable.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_items_ops.h"
#include "domains/character/character.h"
#include "domains/map/map.h"
#include "domains/vehicles/vehicle.h"


static const activity_id ACT_MOVE_ITEMS( "ACT_MOVE_ITEMS" );
static const ammotype ammo_battery( "battery" );
static const bionic_id bio_ground_sonar( "bio_ground_sonar" );
static const efftype_id effect_subaquatic_sonar( "subaquatic_sonar" );
static const itype_id itype_battery( "battery" );
static const proficiency_id proficiency_prof_spotting( "prof_spotting" );
static const proficiency_id proficiency_prof_traps( "prof_traps" );
static const proficiency_id proficiency_prof_trapsetting( "prof_trapsetting" );

std::string ccb::domains::character::weapname( const Character &char_self,  bool color_faults )
{
    std::string name = ccb::domains::character::weapname_simple( char_self,  color_faults );
    const std::string mode = ccb::domains::character::weapname_mode( char_self );
    const std::string ammo = ccb::domains::character::weapname_ammo( char_self );

    if( !mode.empty() ) {
        name = string_format( "%s %s", mode, name );
    }
    if( !ammo.empty() ) {
        name = string_format( "%s %s", name, ammo );
    }

    return name;
}

std::string ccb::domains::character::weapname_simple( const Character &char_self,
        bool color_faults )
{
    //To make wield state consistent, gun_nam; when calling tname, is disabling 'with_collapsed' flag
    if( char_self.inventory_state().weapon.is_gun() ) {
        gun_mode current_mode = ccb::domains::items::gun_current_mode( char_self.inventory_state().weapon );
        const bool no_mode = !current_mode.target;
        tname::segment_bitset segs( tname::default_tname );
        segs.reset( tname::segments::TAGS );
        std::string gun_name = no_mode ? char_self.inventory_state().weapon.display_name( 1,
                               color_faults ) :
                               current_mode->tname( 1, segs, color_faults );
        return gun_name;

    } else if( !char_self.is_armed() ) {
        return _( "fists" );
    } else {
        return char_self.inventory_state().weapon.tname( 1, tname::default_tname, color_faults );
    }
}

std::string ccb::domains::character::weapname_mode( const Character &char_self )
{
    if( char_self.inventory_state().weapon.is_gun() ) {
        gun_mode current_mode = ccb::domains::items::gun_current_mode( char_self.inventory_state().weapon );
        const bool no_mode = !current_mode.target;
        std::string gunmode;
        if( !no_mode && ccb::domains::items::gun_all_modes( *( current_mode ) ).size() > 1 ) {
            gunmode = current_mode.tname();
        }
        return gunmode;
    } else {
        return "";
    }
}

namespace
{

std::string format_multimag_pocket_ammo( const item_pocket &p, const ccb::sim::WorldRuntime *world )
{
    int cur = 0;
    int max = 0;
    if( p.is_type( pocket_type::MAGAZINE_WELL ) ) {
        if( const item *mag = p.magazine_current() ) {
            cur = mag->ammo_remaining();
            const itype *adata = ccb::domains::items::ammo_data( *mag );
            if( adata != nullptr && adata->ammo != nullptr ) {
                max = ccb::domains::items::ammo_capacity( *mag, adata->ammo->type, false, world );
            } else if( const std::optional<ammotype> at =
                           ccb::domains::items::ammotype_of( mag->ammo_default() ) ) {
                max = ccb::domains::items::ammo_capacity( *mag, *at, false, world );
            }
        } else {
            const pocket_data *pd = p.get_pocket_data();
            if( pd != nullptr && !pd->default_magazine.is_null() && pd->default_magazine->magazine ) {
                max = pd->default_magazine->magazine->capacity;
            }
        }
    } else if( p.is_type( pocket_type::MAGAZINE ) ) {
        for( const item *e : p.all_items_top() ) {
            if( !e->has_flag( flag_CASING ) ) {
                cur += e->charges > 0 ? e->charges : 1;
            }
        }
        const pocket_data *pd = p.get_pocket_data();
        if( pd != nullptr && !pd->ammo_restriction.empty() ) {
            max = pd->ammo_restriction.begin()->second;
        }
    } else {
        return std::string();
    }
    nc_color color = c_white;
    if( cur == 0 ) {
        color = c_light_red;
    } else if( max > 0 && cur < max ) {
        const double ratio = static_cast<double>( cur ) / static_cast<double>( max );
        color = ratio < 1.0 / 3.0 ? c_red : ( ratio < 2.0 / 3.0 ? c_yellow : c_light_green );
    }
    return colorize( string_format( "%i/%i", cur, max ), color );
}

std::string format_multimag_weapname_ammo( const item &weapon, const ccb::sim::WorldRuntime *world )
{
    std::vector<std::string> parts;
    for( const item_pocket *p : ccb::domains::items::get_pockets( weapon, []( const item_pocket & ) {
    return true;
} ) ) {
        std::string entry = format_multimag_pocket_ammo( *p, world );
        if( !entry.empty() ) {
            parts.emplace_back( std::move( entry ) );
        }
    }
    if( parts.empty() ) {
        return std::string();
    }
    std::string joined;
    for( size_t i = 0; i < parts.size(); ++i ) {
        if( i > 0 ) {
            joined += ", ";
        }
        joined += parts[i];
    }
    return "(" + joined + ")";
}

} // namespace

std::string ccb::domains::character::weapname_ammo( const Character &char_self )
{
    // Per-pocket summary for multimag guns. Single-well aggregation
    // resolves ammo_capacity(NULL_ID) == 0 on an empty projectile
    // pocket and prints "/0".
    if( ccb::domains::items::uses_firing_requirements( char_self.inventory_state().weapon ) &&
        char_self.inventory_state().weapon.is_gun() ) {
        return format_multimag_weapname_ammo( char_self.inventory_state().weapon, char_self.world() );
    }
    if( !char_self.inventory_state().weapon.is_gun() ) {
        return "";
    }
    gun_mode current_mode = ccb::domains::items::gun_current_mode( char_self.inventory_state().weapon );
    if( !current_mode.target ||
        ( !ccb::domains::items::uses_magazine( *current_mode ) &&
          !ccb::domains::items::magazine_integral( *current_mode ) ) ) {
        return std::string();
    }
    if( ccb::domains::items::supports_chamber( *current_mode ) ) {
        const bool has_mag = !ccb::domains::items::uses_magazine( *current_mode ) ||
                             ccb::domains::items::magazine_current( *current_mode ) != nullptr;
        const int cur_ammo = current_mode->ammo_remaining();
        int max_ammo = 0;
        if( has_mag && cur_ammo == 0 ) {
            max_ammo = ccb::domains::items::ammo_capacity( *current_mode,
                       item( current_mode->ammo_default() ).ammo_type(), false, char_self.world() );
        } else if( has_mag ) {
            if( const itype *adata = ccb::domains::items::ammo_data( *current_mode );
                adata != nullptr && adata->ammo != nullptr ) {
                max_ammo = ccb::domains::items::ammo_capacity( *current_mode,
                           adata->ammo->type, false, char_self.world() );
            }
        }
        const int mag_count = has_mag ?
                              std::max( 0, cur_ammo - ccb::domains::items::chamber_ammo_count( *current_mode ) ) :
                              0;
        std::string mag_ammo = ccb::domains::items::format_chamber_ammo_display(
                                   *current_mode, mag_count, max_ammo, "" );
        if( !mag_ammo.empty() && mag_ammo.front() == ' ' ) {
            mag_ammo.erase( 0, 1 );
        }
        return mag_ammo;
    }
    if( ccb::domains::items::uses_magazine( *current_mode ) &&
        !ccb::domains::items::magazine_current( *current_mode ) ) {
        return _( "(empty)" );
    }
    const int cur_ammo = current_mode->ammo_remaining();
    const int max_ammo = cur_ammo == 0
                         ? ccb::domains::items::ammo_capacity( *current_mode,
                                 item( current_mode->ammo_default() ).ammo_type(), false, char_self.world() )
                         : ccb::domains::items::ammo_capacity( *current_mode,
                                 ccb::domains::items::loaded_ammo( *current_mode ).ammo_type(), false, char_self.world() );
    const double ratio = static_cast<double>( cur_ammo ) / static_cast<double>( max_ammo );
    nc_color charges_color = c_light_green;
    if( cur_ammo == 0 ) {
        charges_color = c_light_red;
    } else if( cur_ammo == max_ammo ) {
        charges_color = c_white;
    } else if( ratio < 1.0 / 3.0 ) {
        charges_color = c_red;
    } else if( ratio < 2.0 / 3.0 ) {
        charges_color = c_yellow;
    }
    return string_format( "(%s)", colorize( string_format( "%i/%i", cur_ammo, max_ammo ),
                                            charges_color ) );
}

void ccb::domains::character::toggle_hauling( Character &char_self )
{
    map &here = char_self.active_map();

    if( char_self.inventory_state().hauling ) {
        ccb::domains::character::stop_hauling( char_self );
    } else {
        std::vector<item_location> items = ccb::domains::maps::get_haulable_items( here,
                                           char_self.pos_bub() );
        if( items.empty() ) {
            char_self.add_msg_if_player( m_info, _( "There are no items to haul here." ) );
            return;
        }
        ccb::domains::character::start_hauling( char_self,  items );
        ccb::domains::character::start_autohaul( char_self );
    }
}

void ccb::domains::character::start_hauling( Character &char_self,
        const std::vector<item_location> &items_to_haul = {} )
{
    map &here = char_self.active_map();

    if( here.veh_at( char_self.pos_bub() ) ) {
        char_self.add_msg_if_player( m_info, _( "You cannot haul inside vehicles." ) );
        return;
    } else if( here.has_flag( ter_furn_flag::TFLAG_DEEP_WATER, char_self.pos_bub() ) ) {
        char_self.add_msg_if_player( m_info, _( "You cannot haul while in deep water." ) );
        return;
    } else if( !here.can_put_items( char_self.pos_bub() ) ||
               ccb::domains::maps::impassable_field_at( here,  char_self.pos_bub() ) ) {
        char_self.add_msg_if_player( m_info, _( "You cannot haul items here." ) );
        return;
    }

    char_self.add_msg_if_player( _( "You start hauling items along the ground." ) );
    if( char_self.is_armed() ) {
        char_self.add_msg_if_player( m_warning,
                                     _( "Your hands are not free, which makes hauling slower." ) );
    }

    char_self.inventory_state().hauling = true;
    char_self.inventory_state().haul_list = items_to_haul;
}

void ccb::domains::character::stop_hauling( Character &char_self )
{
    if( char_self.inventory_state().hauling ) {
        char_self.add_msg_if_player( _( "You stop hauling items." ) );
        char_self.inventory_state().hauling = false;
        char_self.inventory_state().autohaul = false;
        char_self.inventory_state().haul_list.clear();
    }
    if( char_self.has_activity( ACT_MOVE_ITEMS ) ) {
        char_self.cancel_activity();
    }
}

bool Character::is_hauling() const
{
    return inventory_.hauling;
}

void ccb::domains::character::start_autohaul( Character &char_self )
{
    char_self.inventory_state().autohaul = true;
    if( !char_self.is_hauling() ) {
        ccb::domains::character::start_hauling( char_self );
    }
}

void ccb::domains::character::stop_autohaul( Character &char_self )
{
    char_self.inventory_state().autohaul = false;
    if( char_self.inventory_state().haul_list.empty() ) {
        ccb::domains::character::stop_hauling( char_self );
    }
}

bool ccb::domains::character::is_autohauling( const Character &char_self )
{
    return char_self.inventory_state().autohaul;
}

bool ccb::domains::character::trim_haul_list( Character &char_self,
        const std::vector<item_location> &valid_items )
{
    size_t qty_before = char_self.inventory_state().haul_list.size();
    char_self.inventory_state().haul_list.erase( std::remove_if(
                char_self.inventory_state().haul_list.begin(),
    char_self.inventory_state().haul_list.end(), [&valid_items]( const item_location & it ) {
        return std::count( valid_items.begin(), valid_items.end(), it ) == 0;
    } ), char_self.inventory_state().haul_list.end() );

    const bool lost_items = qty_before != char_self.inventory_state().haul_list.size();
    // Several charge stacks can merge when dropped on the same tile.  Their
    // returned locations then all refer to one item, which must only be moved once.
    std::unordered_set<const item *> seen;
    char_self.inventory_state().haul_list.erase( std::remove_if(
                char_self.inventory_state().haul_list.begin(),
    char_self.inventory_state().haul_list.end(), [&seen]( const item_location & it ) {
        return !seen.insert( it.get_item() ).second;
    } ), char_self.inventory_state().haul_list.end() );

    return lost_items;
}

void ccb::domains::character::migrate_items_to_storage( Character &char_self,  bool disintegrate )
{
    if( char_self.inventory_state().inv->size() == 0 ) {
        return;
    }
    char_self.inventory_state().inv->visit_items( [&]( const item * it, item * ) {
        if( disintegrate ) {
            if( char_self.try_add( *it, /*avoid=*/nullptr, it ) == item_location::nowhere ) {
                std::string profession_id = char_self.identity().prof->ident().str();
                debugmsg( "ERROR: Could not put %s (%s) into inventory.  Check if the "
                          "profession (%s) has enough space.",
                          it->tname(), it->typeId().str(), profession_id );
                return VisitResponse::ABORT;
            }
        } else {
            item_location added = char_self.i_add( *it, true, /*avoid=*/nullptr,
                                                   it, /*allow_drop=*/false, /*allow_wield=*/!char_self.has_wield_conflicts( *it ) );
            if( added == item_location::nowhere ) {
                put_into_vehicle_or_drop( char_self, item_drop_reason::tumbling, { *it } );
            }
        }
        return VisitResponse::SKIP;
    } );
    char_self.inventory_state().inv->clear();
}

std::string ccb::domains::character::is_snuggling( const Character &char_self )
{
    map &here = char_self.active_map();
    map_stack items_here = here.i_at( char_self.pos_bub() );
    item_stack::const_iterator begin = items_here.begin();
    item_stack::const_iterator end = items_here.end();

    if( char_self.body_state().in_vehicle ) {
        if( const std::optional<vpart_reference> ovp = here.veh_at( char_self.pos_bub() ).cargo() ) {
            const vehicle_stack vs = ovp->items();
            begin = vs.begin();
            end = vs.end();
        }
    }
    const item *floor_armor = nullptr;
    int ticker = 0;

    // If there are no items on the floor, return nothing
    if( begin == end ) {
        return "nothing";
    }

    for( auto candidate = begin; candidate != end; ++candidate ) {
        if( !candidate->is_armor() ) {
            continue;
        } else if( candidate->volume() > 250_ml && ccb::domains::items::get_warmth( *( candidate ) ) > 0 &&
                   ( ccb::domains::items::covers( *( candidate ),  body_part_torso ) ||
                     ccb::domains::items::covers( *( candidate ),  body_part_leg_l ) ||
                     ccb::domains::items::covers( *( candidate ),  body_part_leg_r ) ) ) {
            floor_armor = &*candidate;
            ticker++;
        }
    }

    if( ticker == 0 ) {
        return "nothing";
    } else if( ticker == 1 ) {
        return floor_armor->type_name();
    } else if( ticker > 1 ) {
        return "many";
    }

    return "nothing";
}

// If the player is not wielding anything big, check if hands can be put in pockets
bool ccb::domains::character::can_use_pockets( const Character &char_self )
{
    // TODO Check that the pocket actually has enough space for the wielded item?
    return char_self.inventory_state().weapon.volume() < 500_ml;
}

// If the player's head is not encumbered, check if hood can be put up
bool ccb::domains::character::can_use_hood( const Character &char_self )
{
    return ccb::domains::character::encumb( char_self,  body_part_head ) < 10;
}

// If the player's mouth is not encumbered, check if collar can be put up
bool ccb::domains::character::can_use_collar( const Character &char_self )
{
    return ccb::domains::character::encumb( char_self,  body_part_mouth ) < 10;
}

bool ccb::domains::character::add_or_drop_with_msg( Character &char_self,  item &it,
        const bool /*unloading*/, const item *avoid,
        const item *original_inventory_item )
{
    if( it.made_of( phase_id::LIQUID ) ) {
        liquid_handler::consume_liquid( char_self, it, 1, avoid );
        return it.charges <= 0;
    }
    if( !char_self.can_pickVolume( it, false, avoid ) ) {
        put_into_vehicle_or_drop( char_self, item_drop_reason::too_large, { it } );
    } else if( !ccb::domains::character::can_pickWeight( char_self,  it, false ) ) {
        put_into_vehicle_or_drop( char_self, item_drop_reason::too_heavy, { it } );
    } else {
        bool wielded_has_it = false;
        // Cannot use weapon.has_item(it) because it skips any pockets that
        // are not containers such as magazines and magazine wells.
        for( const item *scan_contents : char_self.inventory_state().weapon.all_items_top() ) {
            if( scan_contents == &it ) {
                wielded_has_it = true;
                break;
            }
        }
        const std::vector<item *> wielded_mags = ccb::domains::items::magazines_current(
                    char_self.inventory_state().weapon );
        const bool wielded_mag_collision = std::find( wielded_mags.begin(), wielded_mags.end(),
                                           &it ) != wielded_mags.end();
        const bool allow_wield = !wielded_has_it && !wielded_mag_collision;
        const int prev_charges = it.charges;
        item_location ni = char_self.i_add( it, true, avoid,
                                            original_inventory_item, /*allow_drop=*/false, /*allow_wield=*/allow_wield );
        if( ni == item_location::nowhere ) {
            // failed to add
            put_into_vehicle_or_drop( char_self, item_drop_reason::tumbling, { it } );
        } else if( &*ni == &it ) {
            // merged into the original stack, restore original charges
            it.charges = prev_charges;
            put_into_vehicle_or_drop( char_self, item_drop_reason::tumbling, { it } );
        } else {
            // successfully added
            ccb::sim::messages::push( char_self.world(),  _( "You put the %s in your inventory." ),
                                      ni->tname() );
            ccb::sim::messages::push( char_self.world(),  m_info, "%c - %s", ni->invlet == 0 ? ' ' : ni->invlet,
                                      ni->tname() );
        }
    }
    return true;
}

bool ccb::domains::character::unload( Character &char_self,  item_location &loc,
                                      bool bypass_activity,
                                      const item_location &new_container )
{
    const auto selection = query_unload_selection( loc, bypass_activity );
    return selection && start_item_unload( char_self, loc, *selection, bypass_activity, new_container );
}

void ccb::domains::character::invalidate_pseudo_items( Character &char_self )
{
    char_self.inventory_state().pseudo_items_valid = false;
}

void ccb::domains::character::on_worn_item_transform( Character &char_self,  const item &old_it,
        const item &new_it )
{
    char_self.mind().morale->on_worn_item_transform( char_self, old_it, new_it );
}

void ccb::domains::character::leak_items( Character &char_self )
{
    map &here = char_self.active_map();

    std::vector<item_location> removed_items;
    if( char_self.inventory_state().weapon.is_container() ) {
        if( ccb::domains::items::leak( char_self.inventory_state().weapon,  here, ( &char_self ),
                                       char_self.pos_bub() ) ) {
            ccb::domains::items::spill_contents( char_self.inventory_state().weapon, &here,
                                                 char_self.pos_bub( here ) );
        }
    } else if( char_self.inventory_state().weapon.made_of( phase_id::LIQUID ) ) {
        if( ccb::domains::items::leak( char_self.inventory_state().weapon,  here, ( &char_self ),
                                       char_self.pos_bub() ) ) {
            here.add_item_or_charges( char_self.pos_bub(), char_self.inventory_state().weapon );
            removed_items.emplace_back( char_self, &char_self.inventory_state().weapon );
            char_self.add_msg_if_player( m_warning, _( "%s spilled from your hand." ),
                                         char_self.inventory_state().weapon.tname() );
        }
    }

    for( item_location it : ccb::domains::character::top_items_loc( char_self ) ) {
        if( !it || ( !it->is_container() && !it->made_of( phase_id::LIQUID ) ) ) {
            continue;
        }
        if( ccb::domains::items::leak( *( it ),  here, ( &char_self ), char_self.pos_bub() ) ) {
            ccb::domains::items::spill_contents( *( it ), &here, char_self.pos_bub( here ) );
            removed_items.push_back( it );
        }
    }
    for( item_location removed : removed_items ) {
        removed.remove_item();
    }
}

void ccb::domains::character::process_items( Character &char_self,  map *here )
{
    if( ccb::domains::items::process( char_self.inventory_state().weapon,  *here, ( &char_self ),
                                      char_self.pos_bub( *here ) ) ) {
        ccb::domains::items::spill_contents( char_self.inventory_state().weapon,  here,
                                             char_self.pos_bub( *here ) );
        char_self.remove_weapon();
    }

    std::vector<item_location> removed_items;
    for( item_location it : ccb::domains::character::top_items_loc( char_self ) ) {
        if( !it ) {
            continue;
        }
        if( ccb::domains::items::process( *( it ),  *here, ( &char_self ), char_self.pos_bub( *here ) ) ) {
            ccb::domains::items::spill_contents( *( it ),  here, char_self.pos_bub( *here ) );
            removed_items.push_back( it );
        }
    }
    for( item_location removed : removed_items ) {
        removed.remove_item();
    }

    // Active item processing done, now we're recharging.
    if( char_self.inventory_state().worn.check_item_encumbrance_flag(
            ccb::domains::character::get_check_encumbrance( char_self ) ) ) {
        char_self.calc_encumbrance();
        ccb::domains::character::set_check_encumbrance( char_self,  false );
    }

    // Load all items that use the UPS and have their own battery to their minimal functional charge,
    // The tool is not really useful if its charges are below charges_to_use
    const ccb::sim::WorldRuntime *const wr =
        here != nullptr ? here->world() : char_self.world();
    std::vector<item_location> inv_use_ups = ccb::domains::character::cache_get_items_with( char_self,
            flag_USE_UPS, [&here, wr](
    item_location & it ) {
        return ( ccb::domains::items::ammo_capacity( *it, ammo_battery, false, wr ) >
                 ccb::domains::items::ammo_remaining_linked( *it, *here, nullptr ) ||
                 ( it->type->battery &&
                   it->type->battery->max_capacity > ccb::domains::items::energy_remaining( *( it ),  nullptr ) ) );
    } );
    if( !inv_use_ups.empty() ) {
        const units::energy available_charges = ccb::domains::character::available_ups( char_self );
        units::energy ups_used = 0_kJ;
        for( item_location &it : inv_use_ups ) {
            // For powered armor, an armor-powering bionic should always be preferred over UPS usage.
            if( ccb::domains::items::is_power_armor( *( it ) ) &&
                ccb::domains::character::can_interface_armor( char_self ) &&
                ccb::domains::character::has_power( char_self ) ) {
                // Bionic power costs are handled elsewhere
                continue;
            } else if( it->active && !ccb::domains::items::ammo_sufficient( *( it ), ( &char_self ) ) ) {
                it->deactivate();
                char_self.add_msg_if_player( _( "Your %s shut down due to lack of power." ), it->tname() );
            } else if( available_charges - ups_used >= 1_kJ &&
                       ccb::domains::items::ammo_remaining_linked( *it, *here, nullptr ) <
                       ccb::domains::items::ammo_capacity( *it, ammo_battery, false, wr ) ) {
                // Charge the battery in the UPS modded tool
                ups_used += 1_kJ;
                it->ammo_set( itype_battery, ccb::domains::items::ammo_remaining_linked( *( it ),  *here,
                              nullptr ) + 1 );
            }
        }
        if( ups_used > 0_kJ ) {
            ccb::domains::character::consume_ups( char_self,  ups_used );
        }
    }
}

void ccb::domains::character::search_surroundings( Character &char_self )
{
    if( char_self.body_state().controlling_vehicle ) {
        return;
    }
    if( char_self.has_effect( effect_subaquatic_sonar ) && char_self.is_underwater() &&
        calendar::once_every( char_self.world(), 4_turns ) ) {
        ccb::domains::character::echo_pulse( char_self );
    }
    map &here = char_self.active_map();
    // Search for traps in a larger area than before because this is the only
    // way we can "find" traps that aren't marked as visible.
    // Detection formula takes care of likelihood of seeing within this range.
    for( const tripoint_bub_ms &tp : here.points_in_radius( char_self.pos_bub(), 5 ) ) {
        const trap &tr = here.tr_at( tp );
        if( tr.is_null() || tp == char_self.pos_bub() ) {
            continue;
        }
        // Note that echolocation and SONAR also do this separately in echo_pulse()
        if( ccb::domains::character::has_active_bionic( char_self,  bio_ground_sonar ) &&
            !ccb::domains::character::knows_trap( char_self,  tp ) && tr.detected_by_ground_sonar() ) {
            const std::string direction = direction_name( direction_from( char_self.pos_bub(), tp ) );
            char_self.add_msg_if_player( m_warning, _( "Your ground sonar detected a %1$s to the %2$s!" ),
                                         tr.name(), direction );
            ccb::domains::character::add_known_trap( char_self,  tp, tr );
        }
        if( !char_self.sees( here, tp ) ) {
            continue;
        }
        if( tr.can_see( tp, char_self ) ) {
            // Already seen, or can never be seen
            continue;
        }
        // Chance to detect traps we haven't yet seen.
        if( tr.detect_trap( tp, char_self ) ) {
            if( !tr.is_trivial_to_spot() ) {
                // Only bug player about traps that aren't trivial to spot.
                const std::string direction = direction_name(
                                                  direction_from( char_self.pos_bub(), tp ) );
                char_self.practice_proficiency( proficiency_prof_spotting, 1_minutes );
                // Seeing a trap set properly gives you a little bonus to trapsetting profs.
                char_self.practice_proficiency( proficiency_prof_traps, 10_seconds );
                char_self.practice_proficiency( proficiency_prof_trapsetting, 10_seconds );
                char_self.add_msg_if_player( _( "You've spotted a %1$s to the %2$s!" ),
                                             tr.name(), direction );
            }
            ccb::domains::character::add_known_trap( char_self,  tp, tr );
        }
    }
}
