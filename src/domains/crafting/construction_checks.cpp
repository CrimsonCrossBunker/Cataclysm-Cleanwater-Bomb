#include "domains/crafting/construction.h"

#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include <cstddef>
#include <optional>

#include "domains/game/action.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/crafting/crafting.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/systems/event_bus.h"
#include "domains/map/finite_water.h"
#include "domains/items/item_group.h"
#include "domains/iuse/iuse.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/creatures/mtype.h"
#include "domains/systems/options.h"
#include "activities/player_activity.h"
#include "domains/map/point.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "domains/character/skill.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/vehicles/veh_appliance.h"
#include "domains/vehicles/veh_type.h"
#include "domains/items/visitable.h"
#include "domains/vehicles/vpart_position.h"


#include "domains/crafting/crafting_internal.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/game/world_ops.h"
#include "domains/map/map_world_ops.h"
#include "domains/character/character.h"
#include "domains/map/map.h"
#include "domains/vehicles/vehicle.h"

static const json_character_flag json_flag_PSYCHOPATH( "PSYCHOPATH" );
static const morale_type morale_gravedigger( "morale_gravedigger" );
static const ter_str_id ter_t_open_air( "t_open_air" );
static const trait_id trait_EATDEAD( "EATDEAD" );
static const trait_id trait_NUMB( "NUMB" );
static const trait_id trait_SAPROVORE( "SAPROVORE" );
static const trait_id trait_SPIRITUAL( "SPIRITUAL" );
static const std::string flag_WIRING( "WIRING" );

using ccb::internal::crafting_split::excavated_pit_floor;

namespace ccb::internal::crafting_split
{

bool construct::check_nothing( const ccb::sim::WorldRuntime *, const tripoint_bub_ms & )
{
    return true;
}

bool construct::check_channel( const ccb::sim::WorldRuntime *const world, const tripoint_bub_ms &p )
{
    if( world == nullptr || !world->active_map_context() ) {
        return false;
    }
    map &here = world->current_map();
    const tripoint_abs_ms abs_p = here.get_abs( p );
    // Treat this proposed tile as one more excavated section.  Existing dry
    // channels remain open parts of the route and will fill automatically if
    // this work connects them to a source.
    const water_source_kind kind = finite_water::check_connection( here, abs_p, true );
    switch( kind ) {
        case water_source_kind::fresh_infinite:
        case water_source_kind::salt_infinite:
        case water_source_kind::fresh_finite:
        case water_source_kind::salt_finite:
            // Digging an open channel does not create or require water.  The
            // connected finite body will redistribute whatever it actually
            // contains when construction finishes, and infinite sources are valid too.
            return true;
        case water_source_kind::conflict:
            ccb::sim::messages::push( here.world(),  m_warning,
                                      _( "Fresh and salt water would mix here, so you can't dig a channel." ) );
            return false;
        case water_source_kind::none:
            ccb::sim::messages::push( here.world(),  m_info,
                                      _( "You need to dig next to a water source or a channel that is connected to one." ) );
            return false;
    }
    return false;
}

bool construct::check_empty_lite( const ccb::sim::WorldRuntime *const world,
                                  const tripoint_bub_ms &p )
{
    if( world == nullptr || !world->active_map_context() ) {
        return false;
    }
    map &here = world->current_map();
    return ( !here.has_furn( p ) &&
             ccb::domains::game::is_empty( *const_cast<ccb::sim::WorldRuntime *>( world ), p ) &&
             here.tr_at( p ).is_null() && here.i_at( p ).empty() && !here.veh_at( p ) );
}

bool construct::check_empty( const ccb::sim::WorldRuntime *const world, const tripoint_bub_ms &p )
{
    if( world == nullptr || !world->active_map_context() ) {
        return false;
    }
    map &here = world->current_map();
    // @TODO should check for *visible* traps only. But calling code must
    // first know how to handle constructing on top of an invisible trap!
    return here.has_flag( ter_furn_flag::TFLAG_FLAT, p ) && !here.has_furn( p ) &&
           ccb::domains::game::is_empty( *const_cast<ccb::sim::WorldRuntime *>( world ), p ) &&
           here.tr_at( p ).is_null() && here.i_at( p ).empty() && !here.veh_at( p );
}

bool construct::check_unblocked( const ccb::sim::WorldRuntime *const world,
                                 const tripoint_bub_ms &p )
{
    if( world == nullptr || !world->active_map_context() ) {
        return false;
    }
    map &here = world->current_map();
    // @TODO should check for *visible* traps only. But calling code must
    // first know how to handle constructing on top of an invisible trap!
    // Should also check for empty space rather than open air, when such a check exists.
    return !here.has_furn( p ) &&
           ( ccb::domains::game::is_empty( *const_cast<ccb::sim::WorldRuntime *>( world ), p ) ||
             here.ter( p ) == ter_t_open_air ) &&
           here.tr_at( p ).is_null() && here.i_at( p ).empty() && !here.veh_at( p );
}

bool construct::check_support( const ccb::sim::WorldRuntime *const world, const tripoint_bub_ms &p )
{
    if( world == nullptr || !world->active_map_context() ) {
        return false;
    }
    const map &here = world->current_map();
    // need two or more orthogonally adjacent supports
    if( here.impassable( p ) ) {
        return false;
    }

    // The current collapse logic is based on the level below supporting a "roof" rather
    // than the orthogonal tiles supporting a roof tile. Thus, the construction logic
    // uses similar criteria, which means you may have to first change grass into a dirt
    // floor before you may be able to build a roof above it.
    int num_supports = 0;
    for( const point &offset : four_adjacent_offsets ) {
        if( here.has_flag( ter_furn_flag::TFLAG_SUPPORTS_ROOF, p + offset ) ||
            ( !here.ter( p + offset )->has_flag( "EMPTY_SPACE" ) &&
              here.has_flag( ter_furn_flag::TFLAG_SUPPORTS_ROOF, p + offset + tripoint::below ) ) ) {
            num_supports++;
        }
    }

    //TODO: This doesn't make any sense for the original purpose of check_support and should be separated

    // We want to find "walls" below (including windows and doors), but not open rooms and the like.
    if( here.has_flag( ter_furn_flag::TFLAG_SUPPORTS_ROOF, p + tripoint::below ) &&
        ( here.has_flag( ter_furn_flag::TFLAG_WALL, p + tripoint::below ) ||
          here.has_flag( ter_furn_flag::TFLAG_DOOR, p + tripoint::below ) ||
          here.has_flag( ter_furn_flag::TFLAG_WINDOW, p + tripoint::below ) ) ) {
        num_supports += 2;
    }

    return num_supports >= 2;
}

bool construct::check_support_below( const ccb::sim::WorldRuntime *const world,
                                     const tripoint_bub_ms &p )
{
    if( world == nullptr || !world->active_map_context() || world->creatures() == nullptr ) {
        return false;
    }
    bool blocking_creature = world->creatures()->get_creature_if( [&]( const Creature & creature ) {
        return creature.pos_bub() == p;
    } ) != nullptr;

    map &here = world->current_map();
    // These checks are based on check_empty_lite, but accept no floor and the traps associated
    // with it, i.e. ledge, and various forms of pits.
    // - Check if there's nothing in the way. The "passable" check rejects tiles you can't
    //   pass through, but we want air and water to be OK as well (that's what we want to bridge).
    // - Apart from that, vehicles, items, creatures, traps and furniture also have to be absent.
    if( !( here.passable( p ) || here.has_flag( ter_furn_flag::TFLAG_LIQUID, p ) ||
           here.has_flag( ter_furn_flag::TFLAG_NO_FLOOR, p ) ) || blocking_creature || here.has_furn( p ) ||
        !here.tr_at( p ).is_null() || !here.i_at( p ).empty() || here.veh_at( p ) ) {
        return false;
    }
    // need two or more orthogonally adjacent supports at the Z level below
    int num_supports = 0;
    for( const point &offset : four_adjacent_offsets ) {
        if( here.has_flag( ter_furn_flag::TFLAG_SUPPORTS_ROOF, p + offset + tripoint::below ) &&
            !here.has_flag( ter_furn_flag::TFLAG_SINGLE_SUPPORT, p + offset + tripoint::below ) ) {
            num_supports++;
        }
    }
    // We want to find "walls" below (including windows and doors), but not open rooms and the like.
    if( here.has_flag( ter_furn_flag::TFLAG_SUPPORTS_ROOF, p + tripoint::below ) &&
        ( here.has_flag( ter_furn_flag::TFLAG_WALL, p + tripoint::below ) ||
          here.has_flag( ter_furn_flag::TFLAG_CONNECT_WITH_WALL, p + tripoint::below ) ) ) {
        num_supports += 2;
    }
    return num_supports >= 2;
}

bool construct::check_single_support( const ccb::sim::WorldRuntime *const world,
                                      const tripoint_bub_ms &p )
{
    if( world == nullptr || !world->active_map_context() ) {
        return false;
    }
    const map &here = world->current_map();
    if( here.impassable( p ) ) {
        return false;
    }
    return here.has_flag( ter_furn_flag::TFLAG_SUPPORTS_ROOF, p + tripoint::below );
}

bool construct::check_stable( const ccb::sim::WorldRuntime *const world, const tripoint_bub_ms &p )
{
    if( world == nullptr || !world->active_map_context() ) {
        return false;
    }
    return world->current_map().has_flag( ter_furn_flag::TFLAG_SUPPORTS_ROOF,
                                          p + tripoint::below );
}

bool construct::check_floor_above( const ccb::sim::WorldRuntime *const world,
                                   const tripoint_bub_ms &p )
{
    return !check_nofloor_above( world, p );
}

bool construct::check_nofloor_above( const ccb::sim::WorldRuntime *const world,
                                     const tripoint_bub_ms &p )
{
    if( world == nullptr || !world->active_map_context() ) {
        return false;
    }
    return world->current_map().has_flag( ter_furn_flag::TFLAG_NO_FLOOR, p + tripoint::above );
}

bool construct::check_deconstruct( const ccb::sim::WorldRuntime *const world,
                                   const tripoint_bub_ms &p )
{
    if( world == nullptr || !world->active_map_context() ) {
        return false;
    }
    const map &here = world->current_map();
    if( here.has_furn( p ) ) {
        // Can deconstruct furniture here, make sure regular deconstruction isn't available if easy deconstruction is possible
        if( here.has_flag_furn( ter_furn_flag::TFLAG_EASY_DECONSTRUCT, p ) ) {
            return false;
        }
        return !!here.furn( p ).obj().deconstruct || !here.furn( p ).obj().base_item.is_null();
    }
    // terrain can only be deconstructed when there is no furniture in the way
    return !!here.ter( p ).obj().deconstruct || !here.furn( p ).obj().base_item.is_null();
}

bool construct::check_up_OK( const ccb::sim::WorldRuntime *const world, const tripoint_bub_ms & )
{
    if( world == nullptr || !world->active_map_context() ) {
        return false;
    }
    const map &here = world->current_map();
    return ( here.get_abs_sub().z() < here.max_z() );
}

bool construct::check_down_OK( const ccb::sim::WorldRuntime *const world, const tripoint_bub_ms & )
{
    if( world == nullptr || !world->active_map_context() ) {
        return false;
    }
    const map &here = world->current_map();
    return ( here.get_abs_sub().z() > here.min_z() );
}

bool construct::check_dig_pit( const ccb::sim::WorldRuntime *const world, const tripoint_bub_ms &p )
{
    if( world == nullptr || !world->active_map_context() ) {
        return false;
    }
    return excavated_pit_floor( world->current_map(), p ).has_value();
}

bool construct::check_no_trap( const ccb::sim::WorldRuntime *const world, const tripoint_bub_ms &p )
{
    if( world == nullptr || !world->active_map_context() ) {
        return false;
    }
    return world->current_map().tr_at( p ).is_null();
}

bool construct::check_ramp_high( const ccb::sim::WorldRuntime *const world,
                                 const tripoint_bub_ms &p )
{
    if( world == nullptr || !world->active_map_context() ) {
        return false;
    }
    const map &here = world->current_map();
    for( const point &offset : four_adjacent_offsets ) {
        if( here.has_flag( ter_furn_flag::TFLAG_RAMP_DOWN, p + offset + tripoint::above ) ) {
            return true;
        }
    }
    return false;
}

bool construct::check_no_wiring( const ccb::sim::WorldRuntime *const world,
                                 const tripoint_bub_ms &p )
{
    if( world == nullptr || !world->active_map_context() ) {
        return false;
    }
    const optional_vpart_position vp = world->current_map().veh_at( p );
    if( !vp ) {
        return true;
    }

    const vehicle &veh_target = vp->vehicle();
    return !veh_target.has_tag( flag_WIRING );
}

bool construct::check_matching_down_above( const ccb::sim::WorldRuntime *const world,
        const tripoint_bub_ms &p )
{
    if( world == nullptr || !world->active_map_context() ) {
        return false;
    }
    const map &here = world->current_map();
    const std::string ter_here = here.ter( p ).id().str();
    const std::string ter_above = here.ter( p + tripoint::above ).id().str();
    const size_t separation = ter_here.find_last_of( '_' );
    return separation > 0 &&
           ter_here.substr( 0, separation + 1 ) + "down" == ter_above;
}

void construct::do_turn_deconstruct( const tripoint_bub_ms &p, Character &who )
{
    ccb::sim::WorldRuntime *const world = who.world();
    if( world == nullptr || !world->active_map_context() ) {
        return;
    }
    map &here = world->current_map();
    const std::optional<bool> owned_confirm =
        who.mind().activity.actor ?
        who.mind().activity.actor->owned_construction_confirmation( "deconstruct" ) :
        std::nullopt;
    // Only run once at the start of construction
    if( ccb::domains::maps::partial_con_at( here,  p )->counter == 0 &&
        ( &who == world->primary_character() || owned_confirm.has_value() ) &&
        options_manager::get_option<bool>( world->options(), "QUERY_DECONSTRUCT" ) ) {
        bool cancel_construction = false;
        bool pending_choice = false;

        auto deconstruct_query = [&]( const std::string & info ) {
            bool ok = false;
            if( owned_confirm.has_value() ) {
                ok = *owned_confirm;
            } else {
                const ccb::protocol::ChoiceAnswer *ans = ccb::sim::ChoiceSession::query_active( world,
                        ccb::protocol::ChoiceSpec::confirm(
                            "construction::deconstruct",
                            string_format( _( "%s\nConfirm deconstruct?" ), info ) ) );
                if( ans == nullptr ) {
                    const ccb::sim::ChoiceSession *const cs =
                        ccb::sim::active_choice_session( world );
                    if( cs != nullptr && cs->has_pending_choice() ) {
                        pending_choice = true;
                        return;
                    }
                }
                ok = ans != nullptr && ans->confirmed && !ans->cancelled;
            }
            cancel_construction = !ok;
        };

        std::string tname;
        if( here.has_furn( p ) ) {
            const furn_t &f = here.furn( p ).obj();
            if( f.deconstruct && !f.base_item.is_null() ) {
                deconstruct_query( f.deconstruct->potential_deconstruct_items( f, &who ) );
            }
        } else {
            const ter_t &t = here.ter( p ).obj();
            if( t.deconstruct && !t.base_item.is_null() ) {
                deconstruct_query( t.deconstruct->potential_deconstruct_items( t, &who ) );
            }
        }
        if( pending_choice ) {
            return;
        }
        if( cancel_construction ) {
            ccb::domains::maps::partial_con_remove( here,  p );
            who.cancel_activity();
        }
    }
}

void construct::do_turn_shovel( const tripoint_bub_ms &p, Character &who )
{
    sfx::play_activity_sound( who.world(), "tool", "shovel", sfx::get_heard_volume( who.world(), p ) );
    if( calendar::once_every( who.world(), 1_minutes ) ) {
        //~ Sound of a shovel digging a pit at work!
        sounds::sound( who.world(), p, 10, sounds::sound_t::activity, _( "hsh!" ) );
    }
    if( !ccb::domains::character::knows_trap( who, p ) && who.world() != nullptr &&
        who.world()->active_map_context() ) {
        map &here = who.world()->current_map();
        ccb::domains::maps::maybe_trigger_trap( here, p, who, true );
    }
}

void construct::do_turn_exhume( const tripoint_bub_ms &p, Character &who )
{
    do_turn_shovel( p, who );
    if( who.has_morale( morale_gravedigger ) ) {
        return;
    }
    if( who.has_trait( trait_SPIRITUAL ) && !who.has_flag( json_flag_PSYCHOPATH ) ) {
        const std::optional<bool> owned_confirm =
            who.mind().activity.actor ?
            who.mind().activity.actor->owned_construction_confirmation( "exhume" ) :
            std::nullopt;
        bool proceed = false;
        if( owned_confirm.has_value() ) {
            proceed = *owned_confirm;
        } else {
            const ccb::protocol::ChoiceAnswer *ans = ccb::sim::ChoiceSession::query_active(
                        who.world(),
                        ccb::protocol::ChoiceSpec::confirm(
                            "construction::exhume",
                            _( "Would you really touch the sacred resting place of the dead?" ) ) );
            if( ans == nullptr ) {
                const ccb::sim::ChoiceSession *const cs =
                    ccb::sim::active_choice_session( who.world() );
                if( cs != nullptr && cs->has_pending_choice() ) {
                    return;
                }
            }
            proceed = ans != nullptr && ans->confirmed && !ans->cancelled;
        }
        if( proceed ) {
            ccb::sim::messages::push( who.world(),  m_info,
                                      _( "Exhuming a grave is really against your beliefs." ) );
            who.add_morale( morale_gravedigger, -50, -100, 48_hours, 12_hours );
            if( ccb::sim::random::chance( who.world(),  3 ) ) {
                who.vomit();
            }
        } else {
            who.mind().activity.set_to_null();
        }
        return;
    }
    if( who.has_flag( json_flag_PSYCHOPATH ) ) {
        who.add_msg_if_player(
            m_good, _( "Exhuming a grave is fun now, when there is no one to object." ) );
        who.add_morale( morale_gravedigger, 25, 50, 2_hours, 1_hours );
    } else if( who.has_trait( trait_NUMB ) ) {
        who.add_msg_if_player( m_bad, _( "You wonder if you dig up anything useful." ) );
        who.add_morale( morale_gravedigger, -25, -50, 2_hours, 1_hours );
    } else if( !who.has_trait( trait_EATDEAD ) && !who.has_trait( trait_SAPROVORE ) ) {
        who.add_msg_if_player( m_bad, _( "Exhuming this grave is utterly disgusting!" ) );
        who.add_morale( morale_gravedigger, -25, -50, 2_hours, 1_hours );
        if( ccb::sim::random::chance( who.world(),  5 ) ) {
            who.vomit();
        }
    }
}

void construct::failure_standard( const ccb::sim::WorldRuntime *const world,
                                  const tripoint_bub_ms & )
{
    ccb::sim::messages::push( world, m_info, _( "You cannot build there!" ) );
}

void construct::failure_deconstruct( const ccb::sim::WorldRuntime *const world,
                                     const tripoint_bub_ms & )
{
    ccb::sim::messages::push( world, m_info, _( "You cannot deconstruct this!" ) );
}

} // namespace ccb::internal::crafting_split
