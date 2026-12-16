#include "domains/crafting/construction.h"

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "activities/player_activity.h"
#include "domains/character/character.h"
#include "domains/crafting/crafting_internal.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/map.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/mapdata.h"
#include "domains/map/point.h"
#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/systems/messages.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"

static const itype_id itype_2x4( "2x4" );
static const itype_id itype_rope_30( "rope_30" );
static const ter_str_id ter_t_ladder_up( "t_ladder_up" );
static const ter_str_id ter_t_lava( "t_lava" );
static const ter_str_id ter_t_open_air( "t_open_air" );
static const ter_str_id ter_t_pit( "t_pit" );
static const ter_str_id ter_t_ramp_down_high( "t_ramp_down_high" );
static const ter_str_id ter_t_ramp_down_low( "t_ramp_down_low" );
static const ter_str_id ter_t_rock_floor( "t_rock_floor" );
static const ter_str_id ter_t_stairs_down( "t_stairs_down" );
static const ter_str_id ter_t_stairs_up( "t_stairs_up" );
static const ter_str_id ter_t_wood_stairs_down( "t_wood_stairs_down" );
static const trait_id trait_PAINRESIST_TROGLO( "PAINRESIST_TROGLO" );
static const trait_id trait_STOCKY_TROGLO( "STOCKY_TROGLO" );

namespace ccb::internal::crafting_split
{

static void unroll_digging( map &here, const int numer_of_2x4s, const Character &builder )
{
    // refund components!
    item rope( itype_rope_30 );
    tripoint_bub_ms avatar_pos = builder.pos_bub();
    here.add_item_or_charges( avatar_pos, rope );
    // presuming 2x4 to conserve lumber.
    here.spawn_item( avatar_pos, itype_2x4, numer_of_2x4s );
}

void construct::done_digormine_stair( const tripoint_bub_ms &p, bool dig,
                                      Character &player_character )
{
    complete_digormine_stair( p, dig, player_character, std::nullopt );
}

void construct::complete_digormine_stair( const tripoint_bub_ms &p, bool dig,
        Character &player_character, std::optional<bool> proceed )
{
    if( player_character.world() == nullptr || !player_character.world()->active_map_context() ) {
        return;
    }
    map &here = player_character.world()->current_map();
    const tripoint_bub_ms p_below = p + tripoint::below;

    const bool has_lava_below = here.ter( p_below ) == ter_t_lava;
    bool lava_ok = false;
    if( has_lava_below ) {
        if( proceed ) {
            lava_ok = *proceed;
        } else {
            const ccb::protocol::ChoiceAnswer *ans = ccb::sim::ChoiceSession::query_active(
                    player_character.world(),
                    ccb::protocol::ChoiceSpec::confirm(
                        "construction::dig_lava",
                        _( "The rock feels much warmer than normal.  Proceed?" ) ) );
            if( ans == nullptr ) {
                return;
            }
            lava_ok = ans->confirmed && !ans->cancelled;
        }
    }

    bool dig_muts = player_character.has_trait( trait_PAINRESIST_TROGLO ) ||
                    player_character.has_trait( trait_STOCKY_TROGLO );

    int no_mut_penalty = dig_muts ? 10 : 0;
    int mine_penalty = dig ? 0 : 10;
    player_character.mod_stored_kcal( -43 - 9 * mine_penalty - 9 * no_mut_penalty );
    player_character.mod_thirst( 5 + mine_penalty + no_mut_penalty );
    player_character.mod_sleepiness( 10 + mine_penalty + no_mut_penalty );

    if( has_lava_below ) {
        if( !lava_ok ) {
            here.ter_set( p, ter_t_pit ); // You dug down a bit before detecting the problem
            unroll_digging( here, dig ? 8 : 12, player_character );
        } else {
            ccb::sim::messages::push( player_character.world(), m_warning,
                                      _( "You just tunneled into lava!" ) );
            if( here.world() != nullptr && here.world()->events() != nullptr ) {
                here.world()->events()->send<event_type::digs_into_lava>();
            }
            here.ter_set( p, ter_t_open_air );
        }

        return;
    }

    bool impassable = here.impassable( p_below );
    if( !impassable ) {
        ccb::sim::messages::push( player_character.world(),
                                  _( "You dig into a preexisting space, and improvise a ladder." ) );
    } else if( dig ) {
        ccb::sim::messages::push( player_character.world(),
                                  _( "You dig a stairway, adding sturdy timbers and a rope for safety." ) );
    } else {
        ccb::sim::messages::push( player_character.world(),
                                  _( "You drill out a passage, heading deeper underground." ) );
    }
    here.ter_set( p, ter_t_stairs_down ); // There's the top half
    here.ter_set( p_below, impassable ? ter_t_stairs_up :
                  ter_t_ladder_up ); // and there's the bottom half.
}

void construct::done_dig_stair( const tripoint_bub_ms &p, Character &who )
{
    done_digormine_stair( p, true, who );
}

void construct::done_mine_downstair( const tripoint_bub_ms &p, Character &who )
{
    done_digormine_stair( p, false, who );
}

void construct::done_mine_upstair( const tripoint_bub_ms &p, Character &player_character )
{
    if( player_character.world() == nullptr || !player_character.world()->active_map_context() ) {
        return;
    }
    map &here = player_character.world()->current_map();
    const tripoint_bub_ms p_above = p + tripoint::above;

    if( here.ter( p_above ) == ter_t_lava ) {
        here.ter_set( p, ter_t_rock_floor ); // You dug a bit before discovering the problem
        ccb::sim::messages::push( player_character.world(), m_warning,
                                  _( "The rock overhead feels hot.  You decide *not* to mine magma." ) );
        unroll_digging( here, 12, player_character );
        return;
    }

    if( here.has_flag_ter( ter_furn_flag::TFLAG_SHALLOW_WATER, p_above ) ||
        here.has_flag_ter( ter_furn_flag::TFLAG_DEEP_WATER, p_above ) ) {
        here.ter_set( p, ter_t_rock_floor ); // You dug a bit before discovering the problem
        ccb::sim::messages::push( player_character.world(), m_warning,
                                  _( "The rock above is rather damp.  You decide *not* to mine water." ) );
        unroll_digging( here, 12, player_character );
        return;
    }

    bool dig_muts = player_character.has_trait( trait_PAINRESIST_TROGLO ) ||
                    player_character.has_trait( trait_STOCKY_TROGLO );

    int no_mut_penalty = dig_muts ? 15 : 0;
    player_character.mod_stored_kcal( -174 - 9 * no_mut_penalty );
    player_character.mod_thirst( 20 + no_mut_penalty );
    player_character.mod_sleepiness( 25 + no_mut_penalty );

    ccb::sim::messages::push( player_character.world(),
                              _( "You drill out a passage, heading for the surface." ) );
    here.ter_set( p, ter_t_stairs_up ); // There's the bottom half
    here.ter_set( p_above, ter_t_stairs_down ); // and there's the top half.
}

void construct::done_wood_stairs( const tripoint_bub_ms &p, Character &who )
{
    const tripoint_bub_ms top = p + tripoint::above;
    if( who.world() == nullptr || !who.world()->active_map_context() ) {
        return;
    }
    map &here = who.world()->current_map();
    here.ter_set( top, ter_t_wood_stairs_down );
}

void construct::done_ramp_low( const tripoint_bub_ms &p, Character &who )
{
    const tripoint_bub_ms top = p + tripoint::above;
    if( who.world() == nullptr || !who.world()->active_map_context() ) {
        return;
    }
    map &here = who.world()->current_map();
    here.ter_set( top, ter_t_ramp_down_low );
}

void construct::done_ramp_high( const tripoint_bub_ms &p, Character &who )
{
    const tripoint_bub_ms top = p + tripoint::above;
    if( who.world() == nullptr || !who.world()->active_map_context() ) {
        return;
    }
    map &here = who.world()->current_map();
    here.ter_set( top, ter_t_ramp_down_high );
}

void construct::add_matching_down_above( const tripoint_bub_ms &p, Character &who )
{
    if( who.world() == nullptr || !who.world()->active_map_context() ) {
        return;
    }
    map &here = who.world()->current_map();
    const std::string ter_here = here.ter( p ).id().str();
    const std::string ter_above = here.ter( p + tripoint::above ).id().str();
    const size_t separation = ter_here.find_last_of( '_' );
    if( separation > 0 ) {
        here.ter_set( p + tripoint::above, ter_id( ter_here.substr( 0, separation + 1 ) + "down" ) );
    }
}

void construct::remove_above( const tripoint_bub_ms &p, Character &who )
{
    if( who.world() == nullptr || !who.world()->active_map_context() ) {
        return;
    }
    map &here = who.world()->current_map();
    here.ter_set( p + tripoint::above, ter_t_open_air );
}

void construct::add_roof( const tripoint_bub_ms &p, Character &who )
{
    if( who.world() == nullptr || !who.world()->active_map_context() ) {
        return;
    }
    map &here = who.world()->current_map();
    if( p.z() >= here.max_z() ) {
        return;
    }
    const tripoint_bub_ms above = p + tripoint::above;
    if( !here.inbounds( above ) || here.ter( above ) != ter_t_open_air || here.veh_at( above ) ) {
        return;
    }
    const ter_id &t = here.ter( p );
    const ter_id &roof = t.obj().roof;
    if( !roof ) {
        debugmsg( "add_roof post_ter called on terrain lacking roof definition, %s.",
                  t.id().c_str() );
        return;
    }
    here.ter_set( above, roof );
}

} // namespace ccb::internal::crafting_split
