#include "domains/iexamine/iexamine.h"

#include <algorithm>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

#include "activities/actor_defs_study_loot.h"
#include "domains/character/bionic_activation.h"
#include "domains/character/bionics.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/character.h"
#include "domains/character/character_action_guard.h"
#include "domains/combat/damage.h"
#include "domains/iexamine/iexamine_internal.h"
#include "item.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_location.h"
#include "domains/items/item_reload.h"
#include "domains/iuse/iuse.h"
#include "domains/iuse/iuse_actor_transform_tools.h"
#include "domains/map/map.h"
#include "domains/map/mapdata.h"
#include "domains/systems/calendar.h"
#include "domains/systems/color.h"
#include "domains/systems/messages.h"
#include "domains/systems/output_text.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_collision.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/vehicles/vehicle_uid.h"
#include "domains/vehicles/vpart_position.h"
#include "protocol/command.h"
#include "sim/world/world_runtime.h"
#include "sim/world/world_session_hooks.h"

namespace
{

map &target_map( const Character &who )
{
    if( who.world() != nullptr && who.world()->active_map_context() != nullptr ) {
        return who.world()->current_map();
    }
    throw std::logic_error( "iexamine character has no bound WorldRuntime map context" );
}

const bionic_id bio_lockpick( "bio_lockpick" );
const quality_id qual_HACK( "HACK" );
const quality_id qual_LOCKPICK( "LOCKPICK" );
const quality_id qual_PRY( "PRY" );
const trait_id trait_ILLITERATE( "ILLITERATE" );

void pry_locked_object( Character &you, map &here, const tripoint_bub_ms &examp,
                        const std::string &target_name, item &best_prying )
{
    //~ %1$s: terrain/furniture name, %2$s: prying tool name
    you.add_msg_if_player( _( "You attempt to pry open the %1$s using your %2$s…" ),
                           target_name, best_prying.tname() );
    if( you.world() != nullptr && &you == &you.world()->player() &&
        you.world()->mp_hooks() != nullptr ) {
        const tripoint_abs_ms target_abs = here.get_abs( examp );
        if( you.world()->mp_hooks()->client_examine_pry(
                *you.world(), form_loc_recursive<Character>( you, best_prying ),
                ccb::protocol::world_coord{ target_abs.x(), target_abs.y(), target_abs.z() } ) ) {
            return;
        }
    }
    iuse::crowbar( &you, &best_prying, examp );
}

void pry_locked_vehicle_part( Character &you, map &here, const tripoint_bub_ms &examp,
                              vehicle &veh, int locked_part, item &best_prying )
{
    if( locked_part < 0 || locked_part >= veh.part_count() ) {
        return;
    }
    const vehicle_part &vp = veh.part( locked_part );
    const std::string part_name = vp.name();
    const std::string &pid = vp.info().id.str();
    const int pry_req = ( pid.rfind( "hd", 0 ) == 0 || pid.rfind( "xl", 0 ) == 0 ) ? 3 : 2;
    const int pry_has = ccb::domains::items::get_quality( best_prying, qual_PRY );
    if( pry_has < pry_req ) {
        you.add_msg_if_player( m_info,
                               _( "You can't get sufficient leverage to pry open the %1$s with your %2$s." ),
                               part_name, best_prying.tname() );
        return;
    }
    const character_action_guard lifetime( you );
    const auto context = here.get_context_reference();
    const tripoint_abs_ms origin = you.pos_abs();
    const std::int64_t vehicle_id = veh.uid().get_value();
    const point_rel_ms mount = vp.mount;
    const vpart_id part_id = vp.info().id;
    const item_location tool = form_loc_recursive<Character>( you, best_prying );
    const std::string tool_name = best_prying.tname();
    const int moves = to_moves<int>( 10_seconds );
    if( !lifetime || !context || you.pos_abs() != origin ) {
        return;
    }
    if( you.world() != nullptr && you.world()->primary_character() == &you ) {
        const std::optional<bool> confirmed = ccb::internal::iexamine_split::query_actor_confirm(
                you, "iexamine::pry_locked_vehicle_part",
                string_format(
                    _( "Violently pry open the %1$s with your %2$s?  This costs %3$d action points, damages the vehicle and may trigger its alarm." ),
                    part_name, tool_name, moves ) );
        if( !confirmed || !*confirmed ) {
            return;
        }
    }
    if( !lifetime || !context || you.pos_abs() != origin || !tool ||
        ccb::domains::items::get_quality( *tool, qual_PRY ) < pry_req ) {
        return;
    }
    const optional_vpart_position refreshed = here.veh_at( examp );
    if( !refreshed || refreshed->vehicle().uid().get_value() != vehicle_id ||
        !refreshed->vehicle().handle_potential_theft( you ) ||
        !lifetime || !context || you.pos_abs() != origin || !tool ) {
        return;
    }
    const optional_vpart_position current = here.veh_at( examp );
    if( !current || current->vehicle().uid().get_value() != vehicle_id ||
        locked_part >= current->vehicle().part_count() ) {
        return;
    }
    vehicle &target = current->vehicle();
    vehicle_part &door = target.part( locked_part );
    if( door.removed || door.is_broken() || door.open || !door.locked ||
        door.mount != mount || door.info().id != part_id ) {
        return;
    }
    you.add_msg_if_player( m_bad, _( "You violently pry open the %1$s using your %2$s!" ),
                           part_name, tool_name );
    if( ccb::domains::vehicles::interaction::has_security_working( target, here ) ) {
        target.is_alarm_on = true;
    }
    sounds::sound( you.world(), examp, 20, sounds::sound_t::combat, _( "CRACK-SCRAPE!" ) );
    const int dmg = ccb::sim::random::range( you.world(), 35, 85 );
    you.mod_moves( -moves );
    ccb::domains::vehicles::collision::damage_direct(
        target, here, door, dmg, damage_type_id( "bash" ) );
    if( !lifetime || !context ) {
        return;
    }
    const optional_vpart_position remaining = here.veh_at( examp );
    if( remaining && remaining->vehicle().uid().get_value() == vehicle_id &&
        locked_part < remaining->vehicle().part_count() ) {
        vehicle_part &part = remaining->vehicle().part( locked_part );
        if( !part.removed && !part.is_broken() && part.mount == mount && part.info().id == part_id ) {
            part.locked = false;
            ccb::domains::vehicles::interaction::open( remaining->vehicle(), here, locked_part );
        }
    }
}

void examine_locked_vehicle_door( Character &you, map &here, const tripoint_bub_ms &examp,
                                  vehicle &v, const int locked_part, const int pickable_part,
                                  item &best_prying, item &best_lockpick )
{
    if( v.try_unlock_with_key( you, &examp ) ) {
        return;
    }
    const bool is_elock = v.has_locked_electronic_part_at( here, examp );
    const std::string target_name = v.part( locked_part ).name();
    const bool has_prying = !best_prying.is_null();
    const bool can_pick = !is_elock && pickable_part >= 0 &&
                          ( !best_lockpick.is_null() || you.has_bionic( bio_lockpick ) );
    item &best_hack = ccb::domains::character::best_item_with_quality( you, qual_HACK );
    const bool can_hack_veh = is_elock && !you.has_trait( trait_ILLITERATE ) &&
                              !best_hack.is_null() &&
                              ccb::domains::items::ammo_sufficient( best_hack, &you );
    std::vector<ccb::protocol::ChoiceOption> options;
    if( can_hack_veh ) {
        options.push_back( { "hack", _( "Hack the electronic lock" ), true } );
    }
    if( can_pick ) {
        options.push_back( { "pick", _( "Pick the lock" ), true } );
    }
    if( has_prying ) {
        options.push_back( { "pry", _( "Pry open (destructive)" ), true } );
    }
    std::string chosen;
    if( options.size() > 1 ) {
        const std::string prompt_text = string_format( _( "What to do with the %s?" ), target_name );
        chosen = ccb::internal::iexamine_split::query_menu_id(
                     you.world(), "iexamine::locked_object", prompt_text, options, true );
        if( chosen.empty() ) {
            return;
        }
    } else if( options.size() == 1 ) {
        chosen = options.front().id;
    }
    if( chosen == "hack" ) {
        iexamine::try_start_hacking( you, examp );
    } else if( chosen == "pick" ) {
        iexamine::locked_object_pickable( you, examp );
    } else if( chosen == "pry" ) {
        pry_locked_vehicle_part( you, here, examp, v, locked_part, best_prying );
    } else if( is_elock ) {
        ccb::sim::messages::push(
            you.world(), m_info,
            _( "The %s is electronically locked.  You need its paired car key fob, an electrohack, or a heavy prying tool…" ),
            target_name );
    } else {
        ccb::sim::messages::push(
            you.world(), m_info,
            _( "The %s is locked.  You could pry it open with the right tool…" ), target_name );
    }
}

bool try_bionic_lockpick( Character &you, const map &here, const tripoint_bub_ms &examp )
{
    if( !you.has_bionic( bio_lockpick ) ) {
        return false;
    }
    if( you.get_power_level() >= bio_lockpick->power_activate ) {
        const auto bio = you.find_bionic_by_type( bio_lockpick );
        const bionic_activation_choices choices{ here.get_abs( examp ) };
        if( bio && you.activate_bionic( **bio, false, nullptr, &choices ) ) {
            return true;
        }
    } else {
        you.add_msg_if_player( m_info, _( "You don't have enough power to activate your %s." ),
                               bio_lockpick->name );
    }
    return false;
}

} // namespace

void iexamine::locked_object( Character &you, const tripoint_bub_ms &examp )
{
    map &here = target_map( you );
    item &best_prying = ccb::domains::character::best_item_with_quality( you, qual_PRY );
    item &best_lockpick = ccb::domains::character::best_item_with_quality( you, qual_LOCKPICK );
    optional_vpart_position veh = here.veh_at( examp );
    int locked_part = -1;
    int pickable_part = -1;

    // Check if the locked thing is a lockable door part.
    if( veh ) {
        std::vector<vehicle_part *> parts_at_target = veh->vehicle().get_parts_at(
                    &here, examp, "LOCKABLE_DOOR", part_status_flag::available );
        for( vehicle_part *const vp_cand : parts_at_target ) {
            if( !vp_cand->open && vp_cand->locked ) {
                const int idx = veh->vehicle().index_of_part( vp_cand );
                if( locked_part < 0 ) {
                    locked_part = idx;
                }
                const int unlock_idx =
                    ccb::domains::vehicles::interaction::next_part_to_unlock( veh->vehicle(), idx );
                if( unlock_idx >= 0 && pickable_part < 0 ) {
                    pickable_part = unlock_idx;
                }
            }
        }
        if( locked_part >= 0 ) {
            examine_locked_vehicle_door( you, here, examp, veh->vehicle(), locked_part,
                                         pickable_part, best_prying, best_lockpick );
            return;
        }
    }

    const std::string target_name = here.has_furn( examp ) ? here.furnname( examp ) :
                                    here.tername( examp );
    const bool has_prying = !best_prying.is_null();
    const bool can_pick = here.has_flag( ter_furn_flag::TFLAG_PICKABLE, examp ) &&
                          ( !best_lockpick.is_null() || you.has_bionic( bio_lockpick ) );
    enum act {
        pick = 0,
        pry = 1,
        none = 2
    };
    int action = act::none;

    if( has_prying && can_pick ) {
        const int pry_has = ccb::domains::items::get_quality( best_prying, qual_PRY );
        const int pry_req = here.has_furn( examp ) ?
                            here.furn( examp )->prying->prying_data().prying_level :
                            here.ter( examp )->prying->prying_data().prying_level;
        if( pry_has < pry_req ) {
            action = act::pick;
        } else {
            const std::string prompt_text = string_format( _( "What to do with the %s?" ), target_name );
            std::vector<ccb::protocol::ChoiceOption> options;
            options.reserve( 2 );
            options.push_back( { "pick", _( "Pick the lock" ), true } );
            options.push_back( { "pry", _( "Pry open" ), true } );
            const std::string chosen = ccb::internal::iexamine_split::query_menu_id(
                                           you.world(), "iexamine::locked_object", prompt_text, options, true );
            if( chosen == "pick" ) {
                action = act::pick;
            } else if( chosen == "pry" ) {
                action = act::pry;
            } else {
                return;
            }
        }
    } else {
        action = has_prying ? act::pry : can_pick ? act::pick : act::none;
    }

    if( action == act::none ) {
        ccb::sim::messages::push( you.world(), m_info,
                                  _( "The %s is locked.  You could pry it open with the right tool…" ),
                                  target_name );
    } else if( action == act::pry ) {
        pry_locked_object( you, here, examp, target_name, best_prying );
    } else if( action == act::pick ) {
        locked_object_pickable( you, examp );
    }
}

void iexamine::locked_object_pickable( Character &you, const tripoint_bub_ms &examp )
{
    map &here = target_map( you );
    const optional_vpart_position veh = here.veh_at( examp );
    int locked_part = -1;

    if( veh ) {
        const std::vector<vehicle_part *> parts_at_target = veh->vehicle().get_parts_at(
                    &here, examp, "LOCKABLE_DOOR", part_status_flag::available );
        const vehicle_part *locked_vp = nullptr;
        for( vehicle_part *const vp_cand : parts_at_target ) {
            if( !vp_cand->open && vp_cand->locked ) {
                locked_vp = vp_cand;
                const int unlock_idx = ccb::domains::vehicles::interaction::next_part_to_unlock(
                                           veh->vehicle(), veh->vehicle().index_of_part( vp_cand ) );
                if( unlock_idx >= 0 ) {
                    locked_part = unlock_idx;
                    break;
                }
            }
        }
        if( locked_part < 0 && locked_vp != nullptr &&
            veh->vehicle().has_locked_electronic_part_at( here, examp ) ) {
            ccb::sim::messages::push(
                you.world(), m_info,
                _( "The %s has an electronic lock and cannot be mechanically picked." ),
                locked_vp->name() );
            return;
        }
    }

    const std::string target_name = here.has_furn( examp ) ? here.furnname( examp ) :
                                    locked_part >= 0 ? veh->vehicle().part( locked_part ).name() : here.tername( examp );

    if( try_bionic_lockpick( you, here, examp ) ) {
        return;
    }

    std::vector<item *> picklocks = you.items_with( [&you]( const item & it ) {
        return !you.is_worn( it ) && it.type->get_use( "PICK_LOCK" ) != nullptr;
    } );
    if( picklocks.empty() ) {
        ccb::sim::messages::push( you.world(), m_info,
                                  _( "The %s is locked.  If only you had something to pick its lock with…" ),
                                  target_name );
        return;
    }

    std::sort( picklocks.begin(), picklocks.end(), [&]( const item * a, const item * b ) {
        int a_quality = ccb::domains::items::get_quality( *a, qual_LOCKPICK );
        int b_quality = ccb::domains::items::get_quality( *b, qual_LOCKPICK );
        return a_quality == b_quality ? a->damage() > b->damage() : a_quality > b_quality;
    } );

    for( size_t idx = 0; idx < picklocks.size(); ++idx ) {
        item *const it = picklocks[idx];
        const item_location pick_loc = form_loc_recursive<Character>( you, *it );
        int required_moves = lockpick_activity_actor::lockpicking_moves( pick_loc, you );
        time_duration required_time = time_duration::from_turns( required_moves / you.get_speed() );
        const std::string time_string = colorize( to_string( you.world(), required_time, true ),
                                        c_light_gray );
        std::string query = string_format( _( "Pick the lock of %1$s using your %2$s?" ),
                                           target_name, it->tname() ) +
                            "\n" + _( "Time to attempt: " ) + time_string;
        const std::string choice_id = idx == 0 ?
                                      std::string( "iexamine::locked_object_pick" ) :
                                      string_format( "iexamine::locked_object_pick_%zu", idx );
        const std::optional<bool> pick_ans = ccb::internal::iexamine_split::query_confirm(
                you.world(), choice_id, query );
        if( !pick_ans || !*pick_ans ) {
            return;
        }
        const use_function *iuse_fn = it->type->get_use( "PICK_LOCK" );
        you.add_msg_if_player( _( "You attempt to pick the lock of %1$s using your %2$s…" ),
                               target_name, it->tname() );
        const ret_val<void> can_use = iuse_fn->can_call( you, *it, examp );
        if( can_use.success() ) {
            std::string method = "PICK_LOCK";
            if( you.world() != nullptr && &you == &you.world()->player() &&
                you.world()->mp_hooks() != nullptr ) {
                const tripoint_abs_ms target_abs = here.get_abs( examp );
                if( you.world()->mp_hooks()->client_activate_item(
                        *you.world(), pick_loc, method,
                        ccb::protocol::world_coord{ target_abs.x(), target_abs.y(), target_abs.z() },
                        nullptr ) ) {
                    return;
                }
            }
            iuse_fn->call( &you, *it, examp );
            return;
        }
        you.add_msg_if_player( m_bad, can_use.str() );
    }
}
