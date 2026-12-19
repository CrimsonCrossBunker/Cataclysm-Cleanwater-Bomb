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
static const ter_str_id ter_t_dirt( "t_dirt" );
static const ter_str_id ter_t_floor( "t_floor" );
static const ter_str_id ter_t_floor_noroof( "t_floor_noroof" );
static const ter_str_id ter_t_ladder_down( "t_ladder_down" );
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

namespace
{

enum class z_surface_kind {
    stair_or_ladder,
    wood_stair,
    slope_cave,
    ramp_base,
    ramp_top
};

struct z_transition_spec {
    std::string_view ter;
    std::string_view partner_a;
    std::string_view partner_b;
    std::string_view partner_c;
    bool partner_is_above;
    z_surface_kind here_kind;
    z_surface_kind paired_kind;
    std::string_view here_override;
};

constexpr std::array<z_transition_spec, 30> kZTransitionSpecs = { {
        // Downward / upward stairs and ladders
        { "t_stairs_down", "t_stairs_up", "t_wood_stairs_up", "t_ladder_up", false, z_surface_kind::stair_or_ladder, z_surface_kind::stair_or_ladder, "" },
        { "t_stairs_down_no_roof", "t_stairs_up", "t_wood_stairs_up", "t_ladder_up", false, z_surface_kind::stair_or_ladder, z_surface_kind::stair_or_ladder, "" },
        { "t_wood_stairs_down", "t_wood_stairs_up", "t_stairs_up", "t_ladder_up", false, z_surface_kind::wood_stair, z_surface_kind::stair_or_ladder, "" },
        { "t_stairs_up", "t_stairs_down", "t_stairs_down_no_roof", "t_wood_stairs_down", true, z_surface_kind::stair_or_ladder, z_surface_kind::stair_or_ladder, "" },
        { "t_wood_stairs_up", "t_wood_stairs_down", "t_stairs_down", "t_stairs_down_no_roof", true, z_surface_kind::wood_stair, z_surface_kind::stair_or_ladder, "" },
        { "t_ladder_down", "t_ladder_up", "t_stairs_up", "t_wood_stairs_up", false, z_surface_kind::stair_or_ladder, z_surface_kind::stair_or_ladder, "" },
        { "t_ladder_up", "t_ladder_down", "t_stairs_down", "t_stairs_down_no_roof", true, z_surface_kind::stair_or_ladder, z_surface_kind::stair_or_ladder, "" },
        { "t_ladder_up_down", "t_ladder_down", "t_stairs_down", "t_stairs_down_no_roof", true, z_surface_kind::stair_or_ladder, z_surface_kind::stair_or_ladder, "t_ladder_down" },
        // Natural cave slopes
        { "t_slope_down", "t_slope_up", "", "", false, z_surface_kind::slope_cave, z_surface_kind::slope_cave, "" },
        { "t_slope_up", "t_slope_down", "", "", true, z_surface_kind::slope_cave, z_surface_kind::slope_cave, "" },
        // Earth ramps
        { "t_earth_ramp_up_low", "t_earth_ramp_down_low", "", "", true, z_surface_kind::ramp_base, z_surface_kind::ramp_top, "" },
        { "t_earth_ramp_up_high", "t_earth_ramp_down_high", "", "", true, z_surface_kind::ramp_base, z_surface_kind::ramp_top, "" },
        { "t_earth_ramp_down_low", "t_earth_ramp_up_low", "", "", false, z_surface_kind::ramp_top, z_surface_kind::ramp_base, "" },
        { "t_earth_ramp_down_high", "t_earth_ramp_up_high", "", "", false, z_surface_kind::ramp_top, z_surface_kind::ramp_base, "" },
        // Concrete ramps
        { "t_concrete_ramp_up_low", "t_concrete_ramp_down_low", "", "", true, z_surface_kind::ramp_base, z_surface_kind::ramp_top, "" },
        { "t_concrete_ramp_up_high", "t_concrete_ramp_down_high", "", "", true, z_surface_kind::ramp_base, z_surface_kind::ramp_top, "" },
        { "t_concrete_ramp_down_low", "t_concrete_ramp_up_low", "", "", false, z_surface_kind::ramp_top, z_surface_kind::ramp_base, "" },
        { "t_concrete_ramp_down_high", "t_concrete_ramp_up_high", "", "", false, z_surface_kind::ramp_top, z_surface_kind::ramp_base, "" },
        // Asphalt road ramps
        { "t_ramp_up_low", "t_ramp_down_low", "", "", true, z_surface_kind::ramp_base, z_surface_kind::ramp_top, "" },
        { "t_ramp_up_high", "t_ramp_down_high", "", "", true, z_surface_kind::ramp_base, z_surface_kind::ramp_top, "" },
        { "t_ramp_down_low", "t_ramp_up_low", "", "", false, z_surface_kind::ramp_top, z_surface_kind::ramp_base, "" },
        { "t_ramp_down_high", "t_ramp_up_high", "", "", false, z_surface_kind::ramp_top, z_surface_kind::ramp_base, "" },
        // Sidewalk ramps
        { "t_sidewalk_ramp_up_low", "t_sidewalk_ramp_down_low", "", "", true, z_surface_kind::ramp_base, z_surface_kind::ramp_top, "" },
        { "t_sidewalk_ramp_up_high", "t_sidewalk_ramp_down_high", "", "", true, z_surface_kind::ramp_base, z_surface_kind::ramp_top, "" },
        { "t_sidewalk_ramp_down_low", "t_sidewalk_ramp_up_low", "", "", false, z_surface_kind::ramp_top, z_surface_kind::ramp_base, "" },
        { "t_sidewalk_ramp_down_high", "t_sidewalk_ramp_up_high", "", "", false, z_surface_kind::ramp_top, z_surface_kind::ramp_base, "" },
        // Railroad ramps
        { "t_railroad_ramp_up_low", "t_railroad_ramp_down_low", "", "", true, z_surface_kind::ramp_base, z_surface_kind::ramp_top, "" },
        { "t_railroad_ramp_up_high", "t_railroad_ramp_down_high", "", "", true, z_surface_kind::ramp_base, z_surface_kind::ramp_top, "" },
        { "t_railroad_ramp_down_low", "t_railroad_ramp_up_low", "", "", false, z_surface_kind::ramp_top, z_surface_kind::ramp_base, "" },
        { "t_railroad_ramp_down_high", "t_railroad_ramp_up_high", "", "", false, z_surface_kind::ramp_top, z_surface_kind::ramp_base, "" },
    }
};

constexpr z_transition_spec kLadderDownLegSpec = {
    "t_ladder_up_down", "t_ladder_up", "t_stairs_up", "t_wood_stairs_up",
    false, z_surface_kind::stair_or_ladder, z_surface_kind::stair_or_ladder, "t_ladder_up"
};

const z_transition_spec *find_z_transition_spec( const ter_id &t, const bool remove_downward_leg )
{
    const std::string &id_str = t.id().str();
    if( remove_downward_leg && id_str == kLadderDownLegSpec.ter ) {
        return &kLadderDownLegSpec;
    }
    for( const z_transition_spec &entry : kZTransitionSpecs ) {
        if( entry.ter == id_str ) {
            return &entry;
        }
    }
    return nullptr;
}

ter_id ter_for_z_surface( const map &here, const tripoint_bub_ms &pos,
                          const z_surface_kind kind )
{
    switch( kind ) {
        case z_surface_kind::ramp_top:
            return ter_t_open_air.id();
        case z_surface_kind::wood_stair:
            if( pos.z() > 0 && !ccb::domains::maps::is_roofed( here, pos, false ) ) {
                return ter_t_floor_noroof.id();
            }
            return ter_t_floor.id();
        case z_surface_kind::slope_cave:
            return pos.z() < 0 ? ter_t_rock_floor.id() : ter_t_dirt.id();
        case z_surface_kind::ramp_base:
            if( pos.z() < 0 ) {
                return ter_t_rock_floor.id();
            }
            if( pos.z() == 0 ) {
                return ter_t_dirt.id();
            }
            return ccb::domains::maps::is_roofed( here, pos,
                                                  false ) ? ter_t_floor.id() : ter_t_floor_noroof.id();
        case z_surface_kind::stair_or_ladder:
            if( pos.z() < 0 ) {
                return ter_t_rock_floor.id();
            }
            if( ccb::domains::maps::is_roofed( here, pos, false ) ) {
                return ter_t_floor.id();
            }
            return pos.z() > 0 ? ter_t_floor_noroof.id() : ter_t_dirt.id();
    }
    return ter_t_dirt.id();
}

bool matches_stair_or_ladder_partner( const std::string_view ter_name,
                                      const z_transition_spec &spec )
{
    if( ter_name == spec.partner_a ||
        ( !spec.partner_b.empty() && ter_name == spec.partner_b ) ||
        ( !spec.partner_c.empty() && ter_name == spec.partner_c ) ) {
        return true;
    }
    if( spec.here_kind == z_surface_kind::stair_or_ladder ||
        spec.here_kind == z_surface_kind::wood_stair ) {
        if( spec.partner_is_above ) {
            return ter_name == "t_ladder_down";
        }
        return ter_name == "t_ladder_up" || ter_name == "t_wood_stairs_up" || ter_name == "t_stairs_up";
    }
    return false;
}

struct paired_z_transition_target {
    tripoint_bub_ms pos;
    z_surface_kind kind;
    std::optional<ter_id> fixed_ter;
};

std::optional<paired_z_transition_target> resolve_paired_z_transition(
    const map &here, const tripoint_bub_ms &p, const z_transition_spec &spec )
{
    if( spec.partner_is_above ? p.z() >= here.max_z() : p.z() <= here.min_z() ) {
        return std::nullopt;
    }
    const tripoint_bub_ms paired = p + ( spec.partner_is_above ? tripoint::above : tripoint::below );
    if( !here.inbounds( paired ) ) {
        return std::nullopt;
    }
    const std::string &paired_str = here.ter( paired ).id().str();
    if( ( spec.here_kind == z_surface_kind::stair_or_ladder ||
          spec.here_kind == z_surface_kind::wood_stair ) &&
        paired_str == "t_ladder_up_down" ) {
        return paired_z_transition_target{
            paired, spec.paired_kind,
            spec.partner_is_above ? ter_t_ladder_up.id() : ter_t_ladder_down.id()
        };
    }
    if( !matches_stair_or_ladder_partner( paired_str, spec ) ) {
        return std::nullopt;
    }
    const z_surface_kind pk = ( paired_str == "t_wood_stairs_up" || paired_str == "t_wood_stairs_down" )
                              ? z_surface_kind::wood_stair
                              : spec.paired_kind;
    return paired_z_transition_target{ paired, pk, std::nullopt };
}

ter_id resolve_target_ter( const map &here, const tripoint_bub_ms &pos,
                           const z_surface_kind kind, const std::optional<ter_id> &fixed_ter )
{
    return fixed_ter ? *fixed_ter : ter_for_z_surface( here, pos, kind );
}

bool can_remove_z_transition_at( const ccb::sim::WorldRuntime *const world,
                                 const tripoint_bub_ms &p, const bool remove_downward_leg )
{
    if( world == nullptr || !world->active_map_context() ) {
        return false;
    }
    const map &here = world->current_map();
    if( here.has_furn( p ) || here.veh_at( p ) ) {
        return false;
    }
    if( world->creatures() != nullptr && world->creatures()->creature_at( p ) != nullptr ) {
        return false;
    }
    const z_transition_spec *const spec = find_z_transition_spec( here.ter( p ), remove_downward_leg );
    if( spec == nullptr ) {
        return false;
    }
    const std::optional<paired_z_transition_target> paired =
        resolve_paired_z_transition( here, p, *spec );
    if( paired && spec->partner_is_above ) {
        if( here.has_furn( paired->pos ) || here.veh_at( paired->pos ) ) {
            return false;
        }
        const ter_id paired_ter = resolve_target_ter( here, paired->pos, paired->kind,
            paired->fixed_ter );
        if( paired_ter == ter_t_open_air.id() &&
            world->creatures() != nullptr &&
            world->creatures()->creature_at( paired->pos ) != nullptr ) {
            return false;
        }
    }
    return true;
}

} // namespace

bool is_z_transition_removable_terrain( const ter_id &t )
{
    return find_z_transition_spec( t, false ) != nullptr;
}

bool try_remove_z_transition_pair( map &here, const tripoint_bub_ms &p, Character *const notify_who,
                                   const bool remove_downward_leg )
{
    const ter_id here_ter = here.ter( p );
    const z_transition_spec *const spec = find_z_transition_spec( here_ter, remove_downward_leg );
    if( spec == nullptr ) {
        return false;
    }
    const std::optional<paired_z_transition_target> paired =
        resolve_paired_z_transition( here, p, *spec );
    if( paired && spec->partner_is_above &&
        ( here.has_furn( paired->pos ) || here.veh_at( paired->pos ) ) ) {
        if( notify_who != nullptr ) {
            ccb::sim::messages::push( notify_who->world(),
                                      _( "That %s can not be disassembled, since there is furniture or a vehicle above it." ),
                                      here_ter->name() );
        }
        return false;
    }
    const std::optional<ter_id> fixed_here = !spec->here_override.empty()
        ? std::optional<ter_id>( ter_id( std::string( spec->here_override ) ) )
        : std::nullopt;
    // Update the upper tile before resolving the lower tile so overhead roof checks
    // see the final sealed or open state above the lower end.
    if( paired && spec->partner_is_above ) {
        here.ter_set( paired->pos, resolve_target_ter( here, paired->pos, paired->kind,
                paired->fixed_ter ) );
        here.ter_set( p, resolve_target_ter( here, p, spec->here_kind, fixed_here ) );
    } else {
        here.ter_set( p, resolve_target_ter( here, p, spec->here_kind, fixed_here ) );
        if( paired ) {
            here.ter_set( paired->pos, resolve_target_ter( here, paired->pos, paired->kind,
                    paired->fixed_ter ) );
        }
    }
    return true;
}

bool construct::check_z_transition_removable( const ccb::sim::WorldRuntime *const world,
        const tripoint_bub_ms &p )
{
    return can_remove_z_transition_at( world, p, false );
}

bool construct::check_z_transition_removable_down( const ccb::sim::WorldRuntime *const world,
        const tripoint_bub_ms &p )
{
    return can_remove_z_transition_at( world, p, true );
}

void construct::remove_z_transition( const tripoint_bub_ms &p, Character &who )
{
    if( who.world() == nullptr || !who.world()->active_map_context() ) {
        return;
    }
    try_remove_z_transition_pair( who.world()->current_map(), p, &who, false );
}

void construct::remove_z_transition_down( const tripoint_bub_ms &p, Character &who )
{
    if( who.world() == nullptr || !who.world()->active_map_context() ) {
        return;
    }
    try_remove_z_transition_pair( who.world()->current_map(), p, &who, true );
}

} // namespace ccb::internal::crafting_split
