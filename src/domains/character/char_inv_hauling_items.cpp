#include <algorithm>
#include <climits>
#include <cstddef>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <limits>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <ostream>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "activity_actor_definitions.h"
#include "activities/activity_helpers.h"
#include "bionics.h"
#include "body_part_set.h"
#include "bodypart.h"
#include "cached_options.h"
#include "calendar.h"
#include "cata_scope_helpers.h"
#include "catacharset.h"
#include "character_action_guard.h"
#include "item_source.h"
#include "item_move.h"
#include "craft_reservation.h"
#include "crafting.h"
#include "character_attire.h"
#include "character_martial_arts.h"
#include "color.h"
#include "coordinates.h"
#include "debug.h"
#include "effect.h"
#include "enums.h"
#include "event.h"
#include "event_bus.h"
#include "flag.h"
#include "game_constants.h"
#include "gun_mode.h"
#include "handle_liquid.h"
#include "inventory.h"
#include "item_disposition.h"
#include "item_uid.h"
#include "item_contents.h"
#include "item_location.h"
#include "item_pocket.h"
#include "item_stack.h"
#include "item_tname.h"
#include "item_unload.h"
#include "json.h"
#include "itype.h"
#include "iuse.h"
#include "iuse_actor.h"
#include "line.h"
#include "map_iterator.h"
#include "map_selector.h"
#include "mapdata.h"
#include "messages.h"
#include "monster.h"
#include "morale.h"
#include "mtype.h"
#include "mutation.h"
#include "overmapbuffer.h"
#include "pickup.h"
#include "pimpl.h"
#include "pocket_type.h"
#include "profession.h"
#include "requirements.h"
#include "ret_val.h"
#include "rng.h"
#include "string_formatter.h"
#include "subbodypart.h"
#include "translation.h"
#include "translations.h"
#include "trap.h"
#include "type_id.h"
#include "units.h"
#include "value_ptr.h"
#include "visitable.h"
#include "vpart_position.h"
#include "vpart_range.h"


static const activity_id ACT_MOVE_ITEMS( "ACT_MOVE_ITEMS" );
static const ammotype ammo_battery( "battery" );
static const bionic_id bio_ground_sonar( "bio_ground_sonar" );
static const efftype_id effect_subaquatic_sonar( "subaquatic_sonar" );
static const itype_id itype_battery( "battery" );
static const proficiency_id proficiency_prof_spotting( "prof_spotting" );
static const proficiency_id proficiency_prof_traps( "prof_traps" );
static const proficiency_id proficiency_prof_trapsetting( "prof_trapsetting" );

std::string Character::weapname( bool color_faults ) const
{
    std::string name = weapname_simple( color_faults );
    const std::string mode = weapname_mode();
    const std::string ammo = weapname_ammo();

    if( !mode.empty() ) {
        name = string_format( "%s %s", mode, name );
    }
    if( !ammo.empty() ) {
        name = string_format( "%s %s", name, ammo );
    }

    return name;
}

std::string Character::weapname_simple( bool color_faults ) const
{
    //To make wield state consistent, gun_nam; when calling tname, is disabling 'with_collapsed' flag
    if( inventory_.weapon.is_gun() ) {
        gun_mode current_mode = inventory_.weapon.gun_current_mode();
        const bool no_mode = !current_mode.target;
        tname::segment_bitset segs( tname::default_tname );
        segs.reset( tname::segments::TAGS );
        std::string gun_name = no_mode ? inventory_.weapon.display_name( 1, color_faults ) :
                               current_mode->tname( 1, segs, color_faults );
        return gun_name;

    } else if( !is_armed() ) {
        return _( "fists" );
    } else {
        return inventory_.weapon.tname( 1, tname::default_tname, color_faults );
    }
}

std::string Character::weapname_mode() const
{
    if( inventory_.weapon.is_gun() ) {
        gun_mode current_mode = inventory_.weapon.gun_current_mode();
        const bool no_mode = !current_mode.target;
        std::string gunmode;
        if( !no_mode && current_mode->gun_all_modes().size() > 1 ) {
            gunmode = current_mode.tname();
        }
        return gunmode;
    } else {
        return "";
    }
}

std::string Character::weapname_ammo() const
{
    // Per-pocket summary for multimag guns. Single-well aggregation
    // resolves ammo_capacity(NULL_ID) == 0 on an empty projectile
    // pocket and prints "/0".
    if( inventory_.weapon.uses_firing_requirements() && inventory_.weapon.is_gun() ) {
        std::vector<std::string> parts;
        for( const item_pocket *p : inventory_.weapon.get_pockets( []( const item_pocket & ) {
        return true;
    } ) ) {
            int cur = 0;
            int max = 0;
            if( p->is_type( pocket_type::MAGAZINE_WELL ) ) {
                if( const item *mag = p->magazine_current() ) {
                    cur = mag->ammo_remaining( );
                    const itype *adata = mag->ammo_data();
                    if( adata ) {
                        max = mag->ammo_capacity( adata->ammo->type );
                    } else if( const std::optional<ammotype> at = item::ammotype_of( mag->ammo_default() ) ) {
                        max = mag->ammo_capacity( *at );
                    }
                } else {
                    const pocket_data *pd = p->get_pocket_data();
                    if( pd && !pd->default_magazine.is_null() && pd->default_magazine->magazine ) {
                        max = pd->default_magazine->magazine->capacity;
                    }
                }
            } else if( p->is_type( pocket_type::MAGAZINE ) ) {
                for( const item *e : p->all_items_top() ) {
                    if( e->has_flag( flag_CASING ) ) {
                        continue;
                    }
                    cur += e->charges > 0 ? e->charges : 1;
                }
                const pocket_data *pd = p->get_pocket_data();
                if( pd != nullptr && !pd->ammo_restriction.empty() ) {
                    max = pd->ammo_restriction.begin()->second;
                }
            } else {
                continue;
            }
            nc_color color = c_white;
            if( cur == 0 ) {
                color = c_light_red;
            } else if( max > 0 && cur < max ) {
                const double ratio = static_cast<double>( cur ) / static_cast<double>( max );
                if( ratio < 1.0 / 3.0 ) {
                    color = c_red;
                } else if( ratio < 2.0 / 3.0 ) {
                    color = c_yellow;
                } else {
                    color = c_light_green;
                }
            }
            parts.emplace_back( colorize( string_format( "%i/%i", cur, max ), color ) );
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
    if( inventory_.weapon.is_gun() ) {
        gun_mode current_mode = inventory_.weapon.gun_current_mode();
        const bool no_mode = !current_mode.target;
        // only required for empty mags and empty guns
        std::string mag_ammo;

        if( !no_mode && ( current_mode->uses_magazine() || current_mode->magazine_integral() ) ) {
            if( current_mode->uses_magazine() && !current_mode->magazine_current() ) {
                mag_ammo = _( "(empty)" );
            } else {
                int cur_ammo = current_mode->ammo_remaining( );
                int max_ammo;
                if( cur_ammo == 0 ) {
                    max_ammo = current_mode->ammo_capacity( item( current_mode->ammo_default() ).ammo_type() );
                } else {
                    max_ammo = current_mode->ammo_capacity( current_mode->loaded_ammo().ammo_type() );
                }

                const double ratio = static_cast<double>( cur_ammo ) / static_cast<double>( max_ammo );
                nc_color charges_color;
                if( cur_ammo == 0 ) {
                    charges_color = c_light_red;
                } else if( cur_ammo == max_ammo ) {
                    charges_color = c_white;
                } else if( ratio < 1.0 / 3.0 ) {
                    charges_color = c_red;
                } else if( ratio < 2.0 / 3.0 ) {
                    charges_color = c_yellow;
                } else {
                    charges_color = c_light_green;
                }
                mag_ammo = string_format( "(%s)", colorize( string_format( "%i/%i", cur_ammo, max_ammo ),
                    charges_color ) );
            }
        }

        return mag_ammo;

    } else {
        return "";
    }
}

void Character::toggle_hauling()
{
    map &here = get_map();

    if( inventory_.hauling ) {
        stop_hauling();
    } else {
        std::vector<item_location> items = here.get_haulable_items( pos_bub() );
        if( items.empty() ) {
            add_msg_if_player( m_info, _( "There are no items to haul here." ) );
            return;
        }
        start_hauling( items );
        start_autohaul();
    }
}

void Character::start_hauling( const std::vector<item_location> &items_to_haul = {} )
{
    map &here = get_map();

    if( here.veh_at( pos_bub() ) ) {
        add_msg_if_player( m_info, _( "You cannot haul inside vehicles." ) );
        return;
    } else if( here.has_flag( ter_furn_flag::TFLAG_DEEP_WATER, pos_bub() ) ) {
        add_msg_if_player( m_info, _( "You cannot haul while in deep water." ) );
        return;
    } else if( !here.can_put_items( pos_bub() ) || here.impassable_field_at( pos_bub() ) ) {
        add_msg_if_player( m_info, _( "You cannot haul items here." ) );
        return;
    }

    add_msg_if_player( _( "You start hauling items along the ground." ) );
    if( is_armed() ) {
        add_msg_if_player( m_warning, _( "Your hands are not free, which makes hauling slower." ) );
    }

    inventory_.hauling = true;
    inventory_.haul_list = items_to_haul;
}

void Character::stop_hauling()
{
    if( inventory_.hauling ) {
        add_msg_if_player( _( "You stop hauling items." ) );
        inventory_.hauling = false;
        inventory_.autohaul = false;
        inventory_.haul_list.clear();
    }
    if( has_activity( ACT_MOVE_ITEMS ) ) {
        cancel_activity();
    }
}

bool Character::is_hauling() const
{
    return inventory_.hauling;
}

void Character::start_autohaul()
{
    inventory_.autohaul = true;
    if( !is_hauling() ) {
        start_hauling();
    }
}

void Character::stop_autohaul()
{
    inventory_.autohaul = false;
    if( inventory_.haul_list.empty() ) {
        stop_hauling();
    }
}

bool Character::is_autohauling() const
{
    return inventory_.autohaul;
}

bool Character::trim_haul_list( const std::vector<item_location> &valid_items )
{
    size_t qty_before = inventory_.haul_list.size();
    inventory_.haul_list.erase( std::remove_if( inventory_.haul_list.begin(),
    inventory_.haul_list.end(), [&valid_items]( const item_location & it ) {
        return std::count( valid_items.begin(), valid_items.end(), it ) == 0;
    } ), inventory_.haul_list.end() );

    const bool lost_items = qty_before != inventory_.haul_list.size();
    // Several charge stacks can merge when dropped on the same tile.  Their
    // returned locations then all refer to one item, which must only be moved once.
    std::unordered_set<const item *> seen;
    inventory_.haul_list.erase( std::remove_if( inventory_.haul_list.begin(),
    inventory_.haul_list.end(), [&seen]( const item_location & it ) {
        return !seen.insert( it.get_item() ).second;
    } ), inventory_.haul_list.end() );

    return lost_items;
}

void Character::migrate_items_to_storage( bool disintegrate )
{
    inventory_.inv->visit_items( [&]( const item * it, item * ) {
        if( disintegrate ) {
            if( try_add( *it, /*avoid=*/nullptr, it ) == item_location::nowhere ) {
                std::string profession_id = identity_.prof->ident().str();
                debugmsg( "ERROR: Could not put %s (%s) into inventory.  Check if the "
                          "profession (%s) has enough space.",
                          it->tname(), it->typeId().str(), profession_id );
                return VisitResponse::ABORT;
            }
        } else {
            item_location added = i_add( *it, true, /*avoid=*/nullptr,
                                         it, /*allow_drop=*/false, /*allow_wield=*/!has_wield_conflicts( *it ) );
            if( added == item_location::nowhere ) {
                put_into_vehicle_or_drop( *this, item_drop_reason::tumbling, { *it } );
            }
        }
        return VisitResponse::SKIP;
    } );
    inventory_.inv->clear();
}

std::string Character::is_snuggling() const
{
    map &here = get_map();
    map_stack items_here = here.i_at( pos_bub() );
    item_stack::const_iterator begin = items_here.begin();
    item_stack::const_iterator end = items_here.end();

    if( body_state_.in_vehicle ) {
        if( const std::optional<vpart_reference> ovp = here.veh_at( pos_bub() ).cargo() ) {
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
        } else if( candidate->volume() > 250_ml && candidate->get_warmth() > 0 &&
                   ( candidate->covers( body_part_torso ) || candidate->covers( body_part_leg_l ) ||
                     candidate->covers( body_part_leg_r ) ) ) {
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
bool Character::can_use_pockets() const
{
    // TODO Check that the pocket actually has enough space for the wielded item?
    return inventory_.weapon.volume() < 500_ml;
}

// If the player's head is not encumbered, check if hood can be put up
bool Character::can_use_hood() const
{
    return encumb( body_part_head ) < 10;
}

// If the player's mouth is not encumbered, check if collar can be put up
bool Character::can_use_collar() const
{
    return encumb( body_part_mouth ) < 10;
}

bool Character::add_or_drop_with_msg( item &it, const bool /*unloading*/, const item *avoid,
                                      const item *original_inventory_item )
{
    if( it.made_of( phase_id::LIQUID ) ) {
        liquid_handler::consume_liquid( it, 1, avoid );
        return it.charges <= 0;
    }
    if( !this->can_pickVolume( it, false, avoid ) ) {
        put_into_vehicle_or_drop( *this, item_drop_reason::too_large, { it } );
    } else if( !this->can_pickWeight( it, false ) ) {
        put_into_vehicle_or_drop( *this, item_drop_reason::too_heavy, { it } );
    } else {
        bool wielded_has_it = false;
        // Cannot use weapon.has_item(it) because it skips any pockets that
        // are not containers such as magazines and magazine wells.
        for( const item *scan_contents : inventory_.weapon.all_items_top() ) {
            if( scan_contents == &it ) {
                wielded_has_it = true;
                break;
            }
        }
        const std::vector<item *> wielded_mags = inventory_.weapon.magazines_current();
        const bool wielded_mag_collision = std::find( wielded_mags.begin(), wielded_mags.end(),
            &it ) != wielded_mags.end();
        const bool allow_wield = !wielded_has_it && !wielded_mag_collision;
        const int prev_charges = it.charges;
        item_location ni = i_add( it, true, avoid,
                                  original_inventory_item, /*allow_drop=*/false, /*allow_wield=*/allow_wield );
        if( ni == item_location::nowhere ) {
            // failed to add
            put_into_vehicle_or_drop( *this, item_drop_reason::tumbling, { it } );
        } else if( &*ni == &it ) {
            // merged into the original stack, restore original charges
            it.charges = prev_charges;
            put_into_vehicle_or_drop( *this, item_drop_reason::tumbling, { it } );
        } else {
            // successfully added
            add_msg( _( "You put the %s in your inventory." ), ni->tname() );
            add_msg( m_info, "%c - %s", ni->invlet == 0 ? ' ' : ni->invlet, ni->tname() );
        }
    }
    return true;
}

bool Character::unload( item_location &loc, bool bypass_activity,
                        const item_location &new_container )
{
    const auto selection = query_unload_selection( loc, bypass_activity );
    return selection && start_item_unload( *this, loc, *selection, bypass_activity, new_container );
}

void Character::invalidate_pseudo_items()
{
    inventory_.pseudo_items_valid = false;
}

void Character::on_worn_item_transform( const item &old_it, const item &new_it )
{
    mind_.morale->on_worn_item_transform( old_it, new_it );
}

void Character::leak_items()
{
    map &here = get_map();

    std::vector<item_location> removed_items;
    if( inventory_.weapon.is_container() ) {
        if( inventory_.weapon.leak( here, this, pos_bub() ) ) {
            inventory_.weapon.spill_contents( pos_bub() );
        }
    } else if( inventory_.weapon.made_of( phase_id::LIQUID ) ) {
        if( inventory_.weapon.leak( here, this, pos_bub() ) ) {
            here.add_item_or_charges( pos_bub(), inventory_.weapon );
            removed_items.emplace_back( *this, &inventory_.weapon );
            add_msg_if_player( m_warning, _( "%s spilled from your hand." ), inventory_.weapon.tname() );
        }
    }

    for( item_location it : top_items_loc() ) {
        if( !it || ( !it->is_container() && !it->made_of( phase_id::LIQUID ) ) ) {
            continue;
        }
        if( it->leak( here, this, pos_bub() ) ) {
            it->spill_contents( pos_bub() );
            removed_items.push_back( it );
        }
    }
    for( item_location removed : removed_items ) {
        removed.remove_item();
    }
}

void Character::process_items( map *here )
{
    if( inventory_.weapon.process( *here, this, pos_bub( *here ) ) ) {
        inventory_.weapon.spill_contents( here,  pos_bub( *here ) );
        remove_weapon();
    }

    std::vector<item_location> removed_items;
    for( item_location it : top_items_loc() ) {
        if( !it ) {
            continue;
        }
        if( it->process( *here, this, pos_bub( *here ) ) ) {
            it->spill_contents( here, pos_bub( *here ) );
            removed_items.push_back( it );
        }
    }
    for( item_location removed : removed_items ) {
        removed.remove_item();
    }

    // Active item processing done, now we're recharging.
    if( inventory_.worn.check_item_encumbrance_flag( get_check_encumbrance() ) ) {
        calc_encumbrance();
        set_check_encumbrance( false );
    }

    // Load all items that use the UPS and have their own battery to their minimal functional charge,
    // The tool is not really useful if its charges are below charges_to_use
    std::vector<item_location> inv_use_ups = cache_get_items_with( flag_USE_UPS, [&here](
    item_location & it ) {
        return ( it->ammo_capacity( ammo_battery ) > it->ammo_remaining_linked( *here, nullptr ) ||
                 ( it->type->battery && it->type->battery->max_capacity > it->energy_remaining( nullptr ) ) );
    } );
    if( !inv_use_ups.empty() ) {
        const units::energy available_charges = available_ups();
        units::energy ups_used = 0_kJ;
        for( item_location &it : inv_use_ups ) {
            // For powered armor, an armor-powering bionic should always be preferred over UPS usage.
            if( it->is_power_armor() && can_interface_armor() && has_power() ) {
                // Bionic power costs are handled elsewhere
                continue;
            } else if( it->active && !it->ammo_sufficient( this ) ) {
                it->deactivate();
                add_msg_if_player( _( "Your %s shut down due to lack of power." ), it->tname() );
            } else if( available_charges - ups_used >= 1_kJ &&
                       it->ammo_remaining_linked( *here, nullptr ) < it->ammo_capacity( ammo_battery ) ) {
                // Charge the battery in the UPS modded tool
                ups_used += 1_kJ;
                it->ammo_set( itype_battery, it->ammo_remaining_linked( *here, nullptr ) + 1 );
            }
        }
        if( ups_used > 0_kJ ) {
            consume_ups( ups_used );
        }
    }
}

void Character::search_surroundings()
{
    if( body_state_.controlling_vehicle ) {
        return;
    }
    if( has_effect( effect_subaquatic_sonar ) && is_underwater() && calendar::once_every( 4_turns ) ) {
        echo_pulse();
    }
    map &here = get_map();
    // Search for traps in a larger area than before because this is the only
    // way we can "find" traps that aren't marked as visible.
    // Detection formula takes care of likelihood of seeing within this range.
    for( const tripoint_bub_ms &tp : here.points_in_radius( pos_bub(), 5 ) ) {
        const trap &tr = here.tr_at( tp );
        if( tr.is_null() || tp == pos_bub() ) {
            continue;
        }
        // Note that echolocation and SONAR also do this separately in echo_pulse()
        if( has_active_bionic( bio_ground_sonar ) && !knows_trap( tp ) && tr.detected_by_ground_sonar() ) {
            const std::string direction = direction_name( direction_from( pos_bub(), tp ) );
            add_msg_if_player( m_warning, _( "Your ground sonar detected a %1$s to the %2$s!" ),
                               tr.name(), direction );
            add_known_trap( tp, tr );
        }
        if( !sees( here, tp ) ) {
            continue;
        }
        if( tr.can_see( tp, *this ) ) {
            // Already seen, or can never be seen
            continue;
        }
        // Chance to detect traps we haven't yet seen.
        if( tr.detect_trap( tp, *this ) ) {
            if( !tr.is_trivial_to_spot() ) {
                // Only bug player about traps that aren't trivial to spot.
                const std::string direction = direction_name(
                                                  direction_from( pos_bub(), tp ) );
                practice_proficiency( proficiency_prof_spotting, 1_minutes );
                // Seeing a trap set properly gives you a little bonus to trapsetting profs.
                practice_proficiency( proficiency_prof_traps, 10_seconds );
                practice_proficiency( proficiency_prof_trapsetting, 10_seconds );
                add_msg_if_player( _( "You've spotted a %1$s to the %2$s!" ),
                                   tr.name(), direction );
            }
            add_known_trap( tp, tr );
        }
    }
}
