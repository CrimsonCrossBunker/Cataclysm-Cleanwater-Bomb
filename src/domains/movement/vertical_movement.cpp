#include "domains/movement/vertical_movement.h"
#include "domains/map/deployed_furniture.h"
#include "domains/map/map_lazy_z.h"

#include <algorithm>

#include "domains/game/action.h"
#include "domains/systems/cata_assert.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/character/character_action_guard.h"
#include "domains/movement/climbing.h"
#include "domains/game/game_internal.h"
#include "domains/items/flag.h"
#include "domains/items/item_location.h"
#include "domains/items/item_uid.h"
#include "protocol/command.h"
#include "sim/world/choice_session.h"
#include "domains/map/mapdata.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/character/player_control.h"
#include "domains/map/line.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/rng.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/translations.h"
#include "domains/worldgen/weather.h"
#include "domains/vehicles/vehicle_uid.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/game/world_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "domains/movement/movement_system.h"
#include "domains/movement/walking.h"
#include "domains/worldgen/north_america_elevation.h"

#include "domains/movement/vertical_movement_internal.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/character/character.h"
#include "domains/vehicles/vehicle.h"
#include "domains/map/map.h"

void vertical_move_choices::serialize( JsonOut &out ) const
{
    out.start_object();
    out.member( "landing", landing );
    out.member( "drag_direction", drag_direction );
    out.member( "wielded_uid", wielded_uid );
    if( unwield ) {
        out.member( "unwield" );
        out.start_object();
        out.member( "action", unwield->action );
        out.member( "container", unwield->container );
        out.member( "pocket", unwield->pocket );
        out.end_object();
    }
    out.member( "allow_danger", allow_danger );
    out.member( "allow_blocker", allow_blocker );
    out.member( "allow_one_way", allow_one_way );
    out.member( "drop_aid", drop_aid );
    out.member( "detach_vine", detach_vine );
    out.end_object();
}

void vertical_move_choices::deserialize( const JsonObject &data )
{
    data.read( "landing", landing );
    data.read( "drag_direction", drag_direction );
    data.read( "wielded_uid", wielded_uid );
    if( data.has_object( "unwield" ) ) {
        const auto selection = data.get_object( "unwield" );
        unwield = item_disposition{ selection.get_string( "action" ),
                                    selection.has_member( "container" ) ? selection.get_int64( "container" ) : 0, selection.has_member( "pocket" ) ? selection.get_int64( "pocket" ) : 0 };
    }
    data.read( "allow_danger", allow_danger );
    data.read( "allow_blocker", allow_blocker );
    data.read( "allow_one_way", allow_one_way );
    data.read( "drop_aid", drop_aid );
    data.read( "detach_vine", detach_vine );
}

void vertical_move_selection::serialize( JsonOut &out ) const
{
    out.start_object();
    out.member( "origin", origin );
    out.member( "target", target );
    out.member( "action", action );
    out.member( "direction", direction );
    out.member( "vehicle", vehicle );
    out.member( "part", part );
    out.member( "aid", aid );
    out.member( "furniture", furniture );
    out.member( "choices", choices );
    out.end_object();
}

void vertical_move_selection::deserialize( const JsonObject &data )
{
    data.read( "origin", origin, true );
    data.read( "target", target, true );
    data.read( "action", action, true );
    data.read( "direction", direction, true );
    data.read( "vehicle", vehicle );
    data.read( "part", part );
    data.read( "aid", aid );
    data.read( "furniture", furniture );
    data.read( "choices", choices, true );
}

std::vector<tripoint_bub_ms> climb_up_destinations( const Character &who, const map &here,
        const tripoint_bub_ms &above )
{
    std::vector<tripoint_bub_ms> points;
    if( !here.inbounds( above ) ) {
        return points;
    }
    if( who.has_flag( json_character_flag( "CLIMB_FLYING" ) ) ) {
        points.push_back( above );
    } else {
        for( const auto &p : here.points_in_radius( above, 1 ) ) {
            if( here.passable_through( p ) ) {
                points.push_back( p );
            }
        }
        if( who.has_flag( json_character_flag( "WALL_CLING" ) ) &&
            ccb::domains::maps::is_wall_adjacent( here,  above ) &&
            std::find( points.begin(), points.end(), above ) == points.end() ) {
            points.push_back( above );
        }
    }
    return points;
}

void vertical_move_option::serialize( JsonOut &out ) const
{
    out.start_object();
    out.member( "selection", selection );
    out.member( "label", label );
    out.member( "confirmation", confirmation );
    out.member( "enabled", enabled );
    out.member( "unwield", unwield );
    out.member( "blocker", blocker );
    out.member( "danger", danger );
    out.member( "one_way", one_way );
    out.member( "detach_vine", detach_vine );
    out.member( "drag", drag );
    out.end_object();
}

void vertical_move_option::deserialize( const JsonObject &data )
{
    data.read( "selection", selection, true );
    data.read( "label", label, true );
    data.read( "confirmation", confirmation );
    data.read( "enabled", enabled );
    data.read( "unwield", unwield );
    data.read( "blocker", blocker );
    data.read( "danger", danger );
    data.read( "one_way", one_way );
    data.read( "detach_vine", detach_vine );
    data.read( "drag", drag );
}

void vertical_move_prompt::serialize( JsonOut &out ) const
{
    out.start_object();
    out.member( "origin", origin );
    out.member( "title", title );
    out.member( "options", options );
    out.end_object();
}

void vertical_move_prompt::deserialize( const JsonObject &data )
{
    data.read( "origin", origin, true );
    data.read( "title", title, true );
    data.read( "options", options, true );
}

std::optional<vertical_move_selection> vertical_move_prompt::query( Character &who ) const
{
    const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( who.world() ) );
    const character_action_guard lifetime( who );
    const auto unchanged = [&]() {
        return lifetime && who.pos_abs() == origin;
    };
    ccb::sim::WorldRuntime *const wr = who.world();
    if( !unchanged() || wr == nullptr || wr->primary_avatar() == nullptr ||
        &who != &wr->u() ) {
        return std::nullopt;
    }
    if( options.empty() ) {
        who.add_msg_if_player( title );
        return std::nullopt;
    }

    size_t selected = 0;
    if( options.size() != 1 || !options.front().enabled ) {
        std::vector<ccb::protocol::ChoiceOption> choice_opts;
        choice_opts.reserve( options.size() );
        for( size_t i = 0; i < options.size(); ++i ) {
            choice_opts.push_back( {
                std::to_string( i ),
                options[i].label,
                options[i].enabled
            } );
        }
        const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                    wr, ccb::protocol::ChoiceSpec::select_one(
                        "vertical_move::option", title, std::move( choice_opts ), true ) );
        if( ans == nullptr || !unchanged() || ans->cancelled || !ans->selected_index ||
            *ans->selected_index < 0 || static_cast<size_t>( *ans->selected_index ) >= options.size() ) {
            return std::nullopt;
        }
        selected = static_cast<size_t>( *ans->selected_index );
    }
    const vertical_move_option &option = options[selected];
    if( !option.enabled ) {
        return std::nullopt;
    }
    const auto confirm_choice = [&]( const char *const choice_id, const std::string & message ) {
        const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                    wr, ccb::protocol::ChoiceSpec::confirm( choice_id, message, false ) );
        return ans != nullptr && ans->confirmed && unchanged();
    };
    if( !option.confirmation.empty() &&
        !confirm_choice( "vertical_move::confirm_option", option.confirmation ) ) {
        return std::nullopt;
    }
    vertical_move_selection choice = option.selection;
    if( option.one_way ) {
        choice.choices.allow_one_way = true;
    }
    if( option.unwield ) {
        const auto weapon = who.get_wielded_item();
        if( !weapon ) {
            return std::nullopt;
        }
        const int64_t chosen_wielded_uid = weapon->uid().get_value();
        const std::optional<item_disposition> chosen_unwield = query_item_disposition(
                    who, weapon, _( "Put your two-handed weapon away before climbing?" ) );
        if( !chosen_unwield || !unchanged() || chosen_wielded_uid != choice.choices.wielded_uid ) {
            return std::nullopt;
        }
        choice.choices.unwield = chosen_unwield;
    }
    if( option.blocker ) {
        if( !confirm_choice( "vertical_move::confirm_blocker",
                             _( "There is someone on the stairs.  Attempt to push past?" ) ) ) {
            return std::nullopt;
        }
        choice.choices.allow_blocker = true;
    }
    if( option.danger ) {
        if( !confirm_choice( "vertical_move::confirm_danger",
                             _( "There appears to be a dangerous field at your destination.  Continue?" ) ) ) {
            return std::nullopt;
        }
        choice.choices.allow_danger = true;
    }
    if( option.detach_vine ) {
        const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                    wr, ccb::protocol::ChoiceSpec::confirm(
                        "vertical_move::detach_vine",
                        _( "Detach a vine?  It'll hurt, but you'll be able to climb back up…" ), true ) );
        if( ans == nullptr ) {
            if( ccb::sim::active_choice_session( wr ) != nullptr ) {
                return std::nullopt;
            }
            choice.choices.detach_vine = false;
        } else if( ans->cancelled || !unchanged() ) {
            return std::nullopt;
        } else {
            choice.choices.detach_vine = ans->confirmed;
        }
    }
    if( option.drag ) {
        ccb::protocol::ChoiceSpec spec = ccb::protocol::ChoiceSpec::target_coord(
                                             "vertical_move::push_dir",
                                             _( "Select a direction to push grabbed object towards." ), {}, true );
        spec.prompt_key = "relative_dir";
        const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                    wr, std::move( spec ) );
        if( ans == nullptr ) {
            if( ccb::sim::active_choice_session( wr ) != nullptr ) {
                return std::nullopt;
            }
        } else if( !ans->cancelled && ans->confirmed && ans->target_coord.has_value() ) {
            choice.choices.drag_direction = tripoint_rel_ms(
                                                ans->target_coord->x,
                                                ans->target_coord->y,
                                                ans->target_coord->z );
        }
    }
    return unchanged() ? std::make_optional( choice ) : std::nullopt;
}

vertical_move_prompt make_climb_down_prompt( Character &who, map &here,
        const tripoint_bub_ms &ledge )
{
    const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( who.world() ) );
    vertical_move_prompt prompt;
    prompt.origin = who.pos_abs();
    prompt.title = _( "How would you prefer to climb down?" );
    if( !here.inbounds( ledge ) || who.posz() != ledge.z() ||
        square_dist( who.pos_bub( here ).xy(), ledge.xy() ) > 1 ) {
        return prompt;
    }
    ccb::sim::WorldRuntime *const wr = who.world();
    cata_assert( wr != nullptr );
    for( const auto &entry : ccb::internal::game_split::collect_climb_down_options( who, ledge ) ) {
        const int_id<climbing_aid> aid( entry.encoded_id - 0x1000 );
        if( !aid.is_valid() ) {
            continue;
        }
        vertical_move_option option;
        auto &choice = option.selection;
        choice.origin = prompt.origin;
        choice.target = here.get_abs( ledge );
        choice.direction = -1;
        choice.action = "climb";
        choice.aid = aid.id();
        option.label = entry.text;
        const auto risk = ccb::domains::game::climb_down_prompt( *wr, who, ledge, choice.aid );
        option.enabled = entry.enabled && risk.has_value();
        if( risk ) {
            option.confirmation = *risk;
        }
        prompt.options.push_back( std::move( option ) );
    }
    return prompt;
}

bool Character::is_blocking_other_player_stairs( const Character &who ) const
{
    return this != &who &&
           ( world() != nullptr && world()->controls() != nullptr ?
             world()->controls()->controlled( *this ) : has_native_player_control() );
}

namespace
{

std::optional<vertical_move_prompt> try_make_ledge_climb_down_prompt( Character &who, map &here,
        const tripoint_bub_ms &pos, const tripoint_abs_ms &origin )
{
    std::vector<tripoint_bub_ms> ledges;
    if( who.has_flag( json_character_flag( "LEVITATION" ) ) &&
        ccb::domains::maps::is_open_air( here, pos ) ) {
        ledges.push_back( pos );
    } else {
        for( const auto &p : here.points_in_radius( pos, 1 ) ) {
            if( ccb::domains::maps::is_open_air( here, p ) ) {
                ledges.push_back( p );
            }
        }
    }
    if( ledges.empty() ) {
        return std::nullopt;
    }
    vertical_move_prompt prompt;
    prompt.origin = origin;
    prompt.title = _( "Climb where?" );
    for( const auto &ledge : ledges ) {
        auto climb = make_climb_down_prompt( who, here, ledge );
        for( auto &entry : climb.options ) {
            entry.label = string_format( "%s: %s", direction_name( direction_from( pos.xy(), ledge.xy() ) ),
                                         entry.label );
            prompt.options.push_back( std::move( entry ) );
        }
    }
    return prompt;
}

template<typename AppendLandingsFn>
bool populate_vertical_terrain_option( Character &who, const map &here, int direction,
                                       const tripoint_bub_ms &pos, const tripoint_bub_ms &vertical,
                                       bool swimming, bool phase, vertical_move_prompt &prompt,
                                       vertical_move_option &option,
                                       const AppendLandingsFn &append_landings )
{
    auto &choices = option.selection.choices;
    if( swimming || phase ) {
        choices.landing = here.get_abs( vertical );
    } else if( direction > 0 && !here.has_flag( ter_furn_flag::TFLAG_GOES_UP, pos ) ) {
        if( !ccb::domains::maps::has_floor_or_support( here, vertical ) ) {
            const auto weapon = who.get_wielded_item();
            if( !who.has_flag( json_character_flag( "CLIMB_FLYING" ) ) &&
                !here.has_flag( ter_furn_flag::TFLAG_LADDER, pos ) && weapon &&
                ccb::domains::items::is_two_handed( *weapon, who ) ) {
                choices.wielded_uid = weapon->uid().get_value();
                option.unwield = true;
            }
            append_landings( climb_up_destinations( who, here, vertical ) );
            if( prompt.options.empty() ) {
                prompt.title =
                    _( "You can't climb here - there is no terrain above you that would support your weight." );
            }
            return true;
        }
    } else if( ccb::sim::WorldRuntime *const wr = who.world();
               wr != nullptr && ccb::domains::game::find_stairs( *wr, here, vertical.z(), pos ).has_value() ) {
        const auto stairs = ccb::domains::game::find_stairs( *wr, here, vertical.z(), pos );
        choices.landing = here.get_abs( *stairs );
        if( const Creature *blocker = wr->creatures() != nullptr ?
                                      wr->creatures()->creature_at( *stairs ) : nullptr ) {
            if( blocker->is_blocking_other_player_stairs( who ) ) {
                prompt.title = _( "Another player is blocking the stairs." );
                return true;
            }
            option.blocker = blocker != &who &&
                             !ccb::internal::vertical_movement_split::is_yieldable_stair_occupant( *blocker );
        }
    } else {
        choices.landing = here.get_abs( vertical );
        if( direction > 0 && !ccb::domains::maps::has_floor_or_support( here, vertical ) ) {
            std::vector<tripoint_bub_ms> points;
            for( const auto &p : here.points_in_radius( vertical, 1 ) ) {
                if( here.passable_through( p ) ) {
                    points.push_back( p );
                }
            }
            append_landings( points );
            return true;
        }
        if( direction > 0 || here.ter( vertical ) == ter_id( "t_lava" ) ) {
            option.one_way = true;
            option.confirmation = _( "The stairs do not connect safely.  Continue even if you cannot return?" );
        } else {
            if( who.has_flag( json_character_flag( "WEB_RAPPEL" ) ) ) {
                choices.drop_aid = "web";
            } else if( who.has_trait( trait_id( "VINES2" ) ) || who.has_trait( trait_id( "VINES3" ) ) ) {
                choices.drop_aid = "vines";
                option.detach_vine = who.has_trait( trait_id( "VINES2" ) );
            } else if( who.has_amount( itype_id( "grapnel" ), 1 ) ) {
                choices.drop_aid = "grapnel";
            } else if( who.has_amount( itype_id( "rope_30" ), 1 ) ) {
                choices.drop_aid = "rope";
            } else {
                choices.drop_aid = "jump";
            }
            option.confirmation = choices.drop_aid == "jump" ?
                                  _( "There is a sheer drop halfway down.  Jump?" ) :
                                  _( "There is a sheer drop halfway down.  Use your climbing aid to descend?" );
        }
    }
    return false;
}

std::optional<tripoint_bub_ms> slope_climb_landing( const Character &who, const map &here )
{
    const tripoint_bub_ms pos = who.pos_bub( here );
    if( !north_america::elevation_active( here.world() ) || pos.z() != 0 || !here.is_outside( pos ) ||
        who.is_mounted() || who.is_underwater() || who.get_grab_type() != object_type::NONE ||
        ccb::domains::character::get_working_arm_count( who ) < 2 || here.veh_at( pos ) ||
        here.has_flag( ter_furn_flag::TFLAG_GOES_UP, pos ) ) {
        return std::nullopt;
    }
    const auto weapon = who.get_wielded_item();
    if( weapon && ccb::domains::items::is_two_handed( *weapon, who ) ) {
        return std::nullopt;
    }
    // Standing reach includes the arm above shoulder height. Character height is in cm.
    double best_rise = who.height() * 0.014;
    std::optional<tripoint_bub_ms> landing;
    const double altitude = north_america::altitude_at( here, pos );
    const creature_tracker *const creatures =
        who.world() != nullptr ? who.world()->creatures() : nullptr;
    for( const tripoint_bub_ms &p : here.points_in_radius( pos, 1 ) ) {
        if( !north_america::sheer_slope( here, pos, p ) || !here.is_outside( p ) ||
            !here.passable( p ) || !ccb::domains::maps::has_floor_or_support( here, p ) ||
            here.veh_at( p ) ||
            ( creatures != nullptr && creatures->creature_at( p ) != nullptr ) ) {
            continue;
        }
        const double rise = north_america::altitude_at( here, p ) - altitude;
        if( rise > 0 && rise <= best_rise ) {
            best_rise = rise;
            landing = p;
        }
    }
    return landing;
}
} // namespace

vertical_move_prompt make_vertical_move_prompt( Character &who, map &here, int direction )
{
    const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( who.world() ) );
    vertical_move_prompt prompt;
    prompt.origin = who.pos_abs();
    prompt.title = _( "Move where?" );
    if( direction != -1 && direction != 1 ) {
        return prompt;
    }
    const auto pos = who.pos_bub( here );
    if( who.is_mounted() && !who.body_state().mounted_creature->has_flag( mon_flag_RIDEABLE_MECH ) ) {
        prompt.title = _( "You can't go up or down stairs while you're riding." );
        return prompt;
    }
    vertical_move_option option;
    auto &selection = option.selection;
    selection.origin = prompt.origin;
    selection.target = prompt.origin;
    selection.direction = direction;
    option.label = direction > 0 ? _( "Go up." ) : _( "Go down." );
    option.drag = who.body_state().grab_point != tripoint_rel_ms::zero;
    auto &choices = selection.choices;
    const auto append = [&]( vertical_move_option entry ) {
        if( entry.selection.choices.landing ) {
            entry.danger = here.dangerous_field_at( here.get_bub( *entry.selection.choices.landing ) );
        }
        prompt.options.push_back( std::move( entry ) );
    };
    const auto append_landings = [&]( const std::vector<tripoint_bub_ms> &points ) {
        for( const auto &p : points ) {
            auto entry = option;
            entry.selection.choices.landing = here.get_abs( p );
            entry.label = string_format( _( "Climb up %s" ), direction_name( direction_from( pos.xy(),
                                         p.xy() ) ) );
            append( std::move( entry ) );
        }
    };
    if( const auto source = here.veh_at( pos ) ) {
        if( const auto destination = ccb::domains::vehicles::topology::deck_transition( source->vehicle(),
                                     here, pos, direction ) ) {
            ccb::sim::WorldRuntime *const wr = who.world();
            if( who.is_mounted() ||
                ( wr != nullptr && wr->creatures() != nullptr &&
                  wr->creatures()->creature_at( *destination ) != nullptr ) ) {
                prompt.title = _( "The vehicle stairs are blocked." );
                return prompt;
            }
            selection.action = "vehicle_deck";
            selection.target = here.get_abs( *destination );
            selection.vehicle = source->vehicle().uid().get_value();
            choices.landing = selection.target;
            append( std::move( option ) );
            return prompt;
        }
    }
    if( const auto destination = ccb::domains::maps::vehicle_ladder_destination( here, pos,
                                 direction ) ) {
        const auto ladder = here.vehicle_ladder_at( pos );
        if( !ladder ) {
            return prompt;
        }
        selection.action = "ladder";
        selection.target = here.get_abs( *destination );
        selection.vehicle = ladder->vehicle().uid().get_value();
        selection.part = ladder->part().get_base().uid().get_value();
        choices.landing = selection.target;
        if( ccb::domains::maps::is_open_air( here, *destination ) && !here.veh_at( *destination ) ) {
            option.one_way = true;
            option.confirmation =
                _( "The vehicle ladder does not reach a safe landing.  If you climb down, you will fall from the end of it.  Continue?" );
        }
    } else {
        if( ccb::domains::maps::has_vehicle_ladder_at( here, pos ) ) {
            prompt.title = _( "You can't climb any farther from here." );
            return prompt;
        }
        if( who.body_state().in_vehicle ) {
            prompt.title = _( "You can't climb from here." );
            return prompt;
        }
        const bool swimming = here.has_flag( ter_furn_flag::TFLAG_SWIMMABLE, pos );
        const bool phase = who.has_flag( json_character_flag( "PHASE_MOVEMENT" ) );
        if( direction > 0 && !swimming && !phase ) {
            if( const auto landing = slope_climb_landing( who, here ) ) {
                selection.action = "climb_slope";
                selection.target = here.get_abs( *landing );
                choices.landing = selection.target;
                option.label = _( "Climb the slope." );
                append( std::move( option ) );
                return prompt;
            }
        }
        if( direction < 0 && !swimming && !phase &&
            !here.has_flag( ter_furn_flag::TFLAG_GOES_DOWN, pos ) ) {
            if( auto ledge_prompt = try_make_ledge_climb_down_prompt( who, here, pos, prompt.origin ) ) {
                return *ledge_prompt;
            }
            prompt.title = _( "You can't go down here!" );
            return prompt;
        }
        const tripoint_bub_ms vertical( pos.xy(), pos.z() + direction );
        if( !here.inbounds( vertical ) ) {
            prompt.title = _( "The way is blocked off." );
            return prompt;
        }
        ccb::domains::maps::materialize_deferred_at_bub( here, vertical );
        if( populate_vertical_terrain_option( who, here, direction, pos, vertical, swimming, phase,
                                              prompt, option, append_landings ) ) {
            return prompt;
        }
    }
    append( std::move( option ) );
    return prompt;
}

std::optional<vertical_move_selection> query_vertical_move( Character &who, map &here,
        int direction )
{
    ccb::sim::WorldRuntime *const wr = who.world();
    if( wr == nullptr || wr->primary_avatar() == nullptr || &who != &wr->u() ||
        !ccb::domains::game::check_safe_mode_allowed( *wr ) ) {
        return std::nullopt;
    }
    return make_vertical_move_prompt( who, here, direction ).query( who );
}

std::optional<vertical_move_selection> query_climb_down( Character &who, map &here,
        const tripoint_bub_ms &ledge )
{
    return make_climb_down_prompt( who, here, ledge ).query( who );
}

bool execute_vertical_move( Character &who, map &here, const vertical_move_selection &selection )
{
    ccb::sim::WorldRuntime *const wr = who.world();
    cata_assert( wr != nullptr );
    const character_action_guard lifetime( who );
    if( !lifetime || who.pos_abs() != selection.origin ||
        ( selection.direction != -1 && selection.direction != 1 ) ||
        who.has_flag( json_character_flag( "CANNOT_MOVE" ) ) ||
        ( who.is_mounted() && !who.body_state().mounted_creature->has_flag( mon_flag_RIDEABLE_MECH ) ) ) {
        return false;
    }
    if( selection.action == "ledge_jump" || selection.action == "ledge_fall" ||
        selection.action == "ledge_glide" ) {
        return ccb::internal::vertical_movement_split::execute_ledge_move( who, here, selection );
    }
    if( selection.action == "climb_slope" ) {
        const auto landing = slope_climb_landing( who, here );
        if( selection.direction != 1 || !landing || here.get_abs( *landing ) != selection.target ||
            !who.move_effects( false ) || !lifetime || who.pos_abs() != selection.origin ) {
            return false;
        }
        walk_move_choices choices;
        choices.destination = selection.target;
        choices.allow_danger = selection.choices.allow_danger;
        return ccb::domains::movement::default_movement_system().execute_walk(
                   who, *landing, false, false, &choices, nullptr, true );
    }
    if( selection.action == "climb" ) {
        if( selection.direction != -1 || !here.inbounds( selection.target ) ||
            !ccb::domains::game::can_climb_down_using(
                *wr, who, here.get_bub( selection.target ), selection.aid ) ) {
            return false;
        }
        ccb::domains::game::climb_down_using(
            *wr, who, here.get_bub( selection.target ), selection.aid, true, true );
        return true;
    }
    if( selection.action == "vehicle_deck" ) {
        const auto pos = who.pos_bub( here );
        const auto source = here.veh_at( pos );
        if( !source || source->vehicle().uid().get_value() != selection.vehicle || who.is_mounted() ) {
            return false;
        }
        const auto destination = ccb::domains::vehicles::topology::deck_transition( source->vehicle(),
                                 here, pos, selection.direction );
        if( !destination || here.get_abs( *destination ) != selection.target ||
            ( wr->creatures() != nullptr && wr->creatures()->creature_at( *destination ) != nullptr ) ||
            ( here.dangerous_field_at( *destination ) && !selection.choices.allow_danger ) ) {
            return false;
        }
        ccb::domains::game::vertical_move(
            *wr, who, selection.direction, false, false, &selection.choices );
        return lifetime && who.pos_abs() == selection.target;
    }
    if( selection.action == "ladder" ) {
        const auto pos = who.pos_bub( here );
        const auto ladder = here.vehicle_ladder_at( pos );
        const auto destination = ccb::domains::maps::vehicle_ladder_destination( here,  pos,
                                 selection.direction );
        if( !ladder || !destination || ladder->vehicle().uid().get_value() != selection.vehicle ||
            ladder->part().get_base().uid().get_value() != selection.part ||
            here.get_abs( *destination ) != selection.target ||
            ( ccb::domains::maps::is_open_air( here,  *destination ) && !here.veh_at( *destination ) &&
              !selection.choices.allow_one_way ) ||
            ( here.dangerous_field_at( *destination ) && !selection.choices.allow_danger ) ) {
            return false;
        }
        if( who.body_state().in_vehicle ) {
            ccb::domains::maps::unboard_vehicle( here,  pos );
        }
        if( !lifetime || who.pos_abs() != selection.origin ) {
            return false;
        }
        ccb::domains::game::vertical_move(
            *wr, who, destination->z() - pos.z(), true, false, &selection.choices );
        if( lifetime && !who.body_state().in_vehicle &&
            here.veh_at( who.pos_bub() ).part_with_feature( "BOARDABLE", true ) ) {
            ccb::domains::maps::board_vehicle( here,  who.pos_bub(), &who );
        }
        return true;
    }
    if( selection.action != "stairs" || who.body_state().in_vehicle ) {
        return false;
    }
    ccb::domains::game::vertical_move( *wr, who, selection.direction,
                                       who.has_flag( json_character_flag( "PHASE_MOVEMENT" ) ),
                                       false, &selection.choices );
    return true;
}
