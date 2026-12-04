#include "vertical_movement.h"
#include "deployed_furniture.h"

#include <algorithm>
#include <array>
#include <cmath>

#include "action.h"
#include "activity_actor_definitions.h"
#include "avatar.h"
#include "cata_assert.h"
#include "creature_tracker.h"
#include "cata_scope_helpers.h"
#include "character_action_guard.h"
#include "climbing.h"
#include "domains/game/game_internal.h"
#include "flag.h"
#include "game.h"
#include "item_location.h"
#include "item_uid.h"
#include "json.h"
#include "sim/prompts/item_prompt_port.h"
#include "sim/prompts/movement_prompt_port.h"
#include "map.h"
#include "map_iterator.h"
#include "mapdata.h"
#include "monster.h"
#include "mtype.h"
#include "npc.h"
#include "output.h"
#include "player_control.h"
#include "line.h"
#include "string_formatter.h"
#include "rng.h"
#include "sim/world/world_runtime.h"
#include "translations.h"
#include "weather.h"
#include "vehicle.h"
#include "vehicle_uid.h"
#include "vpart_position.h"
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
        if( who.has_flag( json_character_flag( "WALL_CLING" ) ) && ccb::domains::maps::is_wall_adjacent( here,  above ) &&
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

    std::vector<ccb::sim::prompts::VerticalPromptOptionView> views;
    views.reserve( options.size() );
    for( const vertical_move_option &opt : options ) {
        views.push_back( {
            opt.label,
            opt.confirmation,
            opt.enabled,
            opt.one_way,
            opt.unwield,
            opt.blocker,
            opt.danger,
            opt.detach_vine,
            opt.drag
        } );
    }

    ccb::sim::prompts::VerticalPromptDecision decision;
    const auto char_confirm = [&]( const std::string & message ) {
        return ccb::sim::prompts::confirm_actor_yn_or_decline(
                   who, "vertical_movement::confirm", message );
    };
    std::optional<item_disposition> chosen_unwield;
    int64_t chosen_wielded_uid = 0;
    const auto unwield_fn = [&]() {
        const auto weapon = who.get_wielded_item();
        if( !weapon ) {
            return false;
        }
        chosen_unwield = query_item_disposition( who, weapon,
                         _( "Put your two-handed weapon away before climbing?" ) );
        chosen_wielded_uid = weapon->uid().get_value();
        return chosen_unwield.has_value();
    };
    if( !ccb::sim::prompts::query_vertical_move_options(
            title, views, unchanged, char_confirm, unwield_fn, decision ) ||
        decision.selected_index >= options.size() ) {
        return std::nullopt;
    }
    vertical_move_selection choice = options[decision.selected_index].selection;
    const auto &option = options[decision.selected_index];
    if( option.unwield ) {
        if( !chosen_unwield || chosen_wielded_uid != choice.choices.wielded_uid ) {
            return std::nullopt;
        }
        choice.choices.unwield = chosen_unwield;
    }
    if( decision.allow_one_way ) {
        choice.choices.allow_one_way = true;
    }
    if( decision.allow_blocker ) {
        choice.choices.allow_blocker = true;
    }
    if( decision.allow_danger ) {
        choice.choices.allow_danger = true;
    }
    if( option.detach_vine ) {
        choice.choices.detach_vine = decision.detach_vine;
    }
    if( option.drag && decision.drag_direction.has_value() ) {
        choice.choices.drag_direction = tripoint_rel_ms(
                                            decision.drag_direction->x,
                                            decision.drag_direction->y,
                                            decision.drag_direction->z );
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

static bool can_glide_from_ledge( const Character &who )
{
    return who.has_flag( json_character_flag( "GLIDE" ) ) ||
           who.has_flag( json_character_flag( "WING_GLIDE" ) ) ||
           ccb::domains::character::has_bodypart_with_flag( who,  json_character_flag( "WING_ARMS" ) );
}

std::optional<tripoint_abs_ms> ledge_peek_position( const Character &who, const map &here,
        const tripoint_abs_ms &ledge_position )
{
    if( !here.inbounds( ledge_position ) || !here.inbounds( who.pos_abs() ) ) {
        return std::nullopt;
    }
    const auto ledge = here.get_bub( ledge_position );
    const auto origin = who.pos_bub( here );
    if( ledge.z() != origin.z() || square_dist( ledge.xy(), origin.xy() ) != 1 ||
        !ccb::domains::maps::is_open_air( here,  ledge ) || !ccb::domains::maps::valid_move( here,  origin, ledge, false, true ) ) {
        return std::nullopt;
    }
    auto where = ledge;
    auto below = where + tripoint::below;
    while( here.inbounds( below ) && ccb::domains::maps::valid_move( here,  where, below, false, true ) ) {
        where = below;
        below += tripoint::below;
    }
    return where == ledge ? std::nullopt : std::make_optional( here.get_abs( where ) );
}

static bool is_yieldable_stair_occupant( const Creature &blocker )
{
    return blocker.yields_stairs_passage();
}

std::vector<tripoint_abs_ms> peek_destinations( const Character &who, const map &here,
        int direction )
{
    std::vector<tripoint_abs_ms> result;
    const auto origin = who.pos_bub( here );
    if( !here.inbounds( origin ) || direction < -1 || direction > 1 ) {
        return result;
    }
    const auto append = [&]( const tripoint_bub_ms & p ) {
        if( here.inbounds( p ) && here.passable( p ) ) {
            result.push_back( here.get_abs( p ) );
        }
    };
    if( direction == 0 ) {
        for( const auto &p : here.points_in_radius( origin, 1 ) ) {
            append( p );
        }
        return result;
    }
    const tripoint_bub_ms vertical( origin.xy(), origin.z() + direction );
    if( !here.inbounds( vertical ) || who.has_flag( json_character_flag( "CANNOT_MOVE" ) ) ||
        who.is_mounted() ) {
        return result;
    }
    if( const auto ladder = ccb::domains::maps::vehicle_ladder_destination( here,  origin, direction ) ) {
        append( *ladder );
        return result;
    }
    if( who.body_state().in_vehicle || ccb::domains::maps::has_vehicle_ladder_at( here,  origin ) ) {
        return result;
    }
    const auto stairs_flag = direction > 0 ? ter_furn_flag::TFLAG_GOES_UP :
                             ter_furn_flag::TFLAG_GOES_DOWN;
    if( here.has_flag( stairs_flag, origin ) ) {
        ccb::sim::WorldRuntime *const wr = who.world();
        cata_assert( wr != nullptr );
        if( const auto stairs = ccb::domains::game::find_stairs( *wr, here, vertical.z(), origin ) ) {
            const Creature *blocker = wr->creatures() != nullptr ?
                                      wr->creatures()->creature_at( *stairs ) :
                                      nullptr;
            if( !blocker || blocker == &who || is_yieldable_stair_occupant( *blocker ) ) {
                append( *stairs );
            }
        }
        return result;
    }
    if( here.has_flag( ter_furn_flag::TFLAG_SWIMMABLE, origin ) &&
        here.has_flag( ter_furn_flag::TFLAG_SWIMMABLE, vertical ) &&
        ccb::domains::maps::valid_move( here,  origin, vertical, false, true ) ) {
        append( vertical );
        return result;
    }
    if( direction < 0 || ccb::domains::maps::has_floor_or_support( here,  vertical ) ) {
        return result;
    }
    const bool flying = who.has_flag( json_character_flag( "CLIMB_FLYING" ) );
    const bool ladder = here.has_flag( ter_furn_flag::TFLAG_LADDER, origin );
    const auto weapon = who.get_wielded_item();
    if( !flying && !ladder && ( who.get_working_arm_count() < 1 ||
                                ( weapon && ccb::domains::items::is_two_handed( *(weapon),  who ) ) ) ) {
        return result;
    }
    bool adjacent_climb = false;
    for( const auto &p : here.points_in_radius( origin, 2 ) ) {
        adjacent_climb |= here.has_flag( ter_furn_flag::TFLAG_CLIMB_ADJACENT, p );
    }
    if( flying || adjacent_climb || ccb::domains::character::climbing_cost( who,  origin, vertical ) > 0 ||
        who.has_flag( json_character_flag( "CLIMB_NO_LADDER" ) ) ||
        who.has_flag( json_character_flag( "WALL_CLING" ) ) ) {
        for( const auto &p : climb_up_destinations( who, here, vertical ) ) {
            append( p );
        }
    }
    return result;
}

vertical_move_prompt make_peek_prompt( const Character &who, const map &here, int direction )
{
    vertical_move_prompt prompt;
    prompt.origin = who.pos_abs();
    prompt.title = _( "Peek where?" );
    for( const auto &p : peek_destinations( who, here, direction ) ) {
        vertical_move_option option;
        option.selection.origin = prompt.origin;
        option.selection.target = p;
        option.selection.direction = direction;
        option.selection.action = "peek";
        option.label = direction_name( direction_from( who.pos_bub( here ).xy(), here.get_bub( p ).xy() ) );
        prompt.options.push_back( std::move( option ) );
    }
    return prompt;
}

vertical_move_prompt make_ledge_move_prompt( Character &who, map &here,
        const tripoint_bub_ms &ledge )
{
    const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( who.world() ) );
    auto prompt = make_climb_down_prompt( who, here, ledge );
    prompt.title = _( "There is a ledge here.  What do you want to do?" );
    const auto pos = who.pos_bub( here );
    if( !here.inbounds( ledge ) || ledge.z() != pos.z() ||
        square_dist( ledge.xy(), pos.xy() ) != 1 || !ccb::domains::maps::is_open_air( here,  ledge ) ||
        !ccb::domains::maps::valid_move( here,  pos, ledge, false, true ) || who.body_state().in_vehicle || who.is_mounted() ) {
        prompt.options.clear();
        prompt.title = _( "You can't reach that ledge." );
        return prompt;
    }
    if( ledge_peek_position( who, here, here.get_abs( ledge ) ) ) {
        vertical_move_option peek;
        peek.selection.origin = prompt.origin;
        peek.selection.target = here.get_abs( ledge );
        peek.selection.action = "ledge_peek";
        peek.selection.direction = -1;
        peek.label = _( "Peek down." );
        prompt.options.push_back( std::move( peek ) );
    }
    const auto below = ledge + tripoint::below;
    if( here.inbounds( below ) ) {
        const deployed_furniture_selection furniture{ who.pos_abs(), here.get_abs( below ), here.furn( below ).id() };
        if( can_take_down_deployed_furniture( who, here, furniture ) ) {
            vertical_move_option reach;
            reach.selection.origin = prompt.origin;
            reach.selection.target = furniture.target;
            reach.selection.furniture = furniture.furniture;
            reach.selection.action = "ledge_reach";
            reach.selection.direction = -1;
            reach.label = string_format( _( "Reach for the %s below." ), furniture.furniture.obj().name() );
            reach.confirmation = string_format( _( "Pull up the %s?" ), furniture.furniture.obj().name() );
            prompt.options.push_back( std::move( reach ) );
        }
    }
    const auto heading = tripoint_rel_ms( sgn( ledge.x() - pos.x() ), sgn( ledge.y() - pos.y() ), 0 );
    const auto landing = pos + heading * 2;
    vertical_move_option entry;
    entry.selection.origin = who.pos_abs();
    entry.selection.target = here.get_abs( ledge );
    entry.selection.direction = -1;
    entry.selection.action = "ledge_jump";
    entry.selection.choices.landing = here.get_abs( landing );
    entry.enabled = here.inbounds( landing ) && !ccb::domains::maps::is_open_air( here,  landing );
    entry.label = entry.enabled ? _( "Jump across." ) : _( "Can't jump across (need a small gap)." );
    prompt.options.push_back( entry );
    entry.selection.action = "ledge_fall";
    entry.selection.choices.landing.reset();
    entry.label = _( "Fall down." );
    entry.enabled = true;
    entry.one_way = true;
    entry.confirmation = _( "Climbing might be safer.  Really fall from the ledge?" );
    prompt.options.push_back( entry );
    if( can_glide_from_ledge( who ) ) {
        entry.selection.action = "ledge_glide";
        entry.enabled = ccb::domains::character::can_glide( who );
        entry.label = entry.enabled ? _( "Glide away." ) : _( "You can't glide in your current state" );
        entry.one_way = false;
        entry.confirmation.clear();
        prompt.options.push_back( std::move( entry ) );
    }
    return prompt;
}

static bool execute_ledge_move( Character &who, map &here, const vertical_move_selection &choice )
{
    ccb::sim::WorldRuntime *const wr = who.world();
    cata_assert( wr != nullptr );
    const character_action_guard lifetime( who );
    const auto origin = who.pos_abs();
    const auto map_origin = here.get_abs_sub();
    const auto at_origin = [&]() {
        return lifetime && who.pos_abs() == origin && here.get_abs_sub() == map_origin;
    };
    const auto pos = who.pos_bub( here );
    const auto ledge = here.get_bub( choice.target );
    if( choice.direction != -1 || !here.inbounds( choice.target ) || ledge.z() != pos.z() ||
        square_dist( ledge.xy(), pos.xy() ) != 1 || !ccb::domains::maps::is_open_air( here,  ledge ) ||
        !ccb::domains::maps::valid_move( here,  pos, ledge, false, true ) || who.body_state().in_vehicle || who.is_mounted() ) {
        return false;
    }
    if( choice.action == "ledge_jump" ) {
        if( !who.move_effects( false ) ) {
            if( lifetime ) {
                who.mod_moves( -to_moves<int>( 1_seconds ) );
            }
            return false;
        }
        if( !at_origin() ) {
            return false;
        }
        const auto heading = tripoint_rel_ms( sgn( ledge.x() - pos.x() ), sgn( ledge.y() - pos.y() ), 0 );
        const auto landing = pos + heading * 2;
        if( who.get_str() < 4 ) {
            who.add_msg_if_player( m_warning, _( "You are too weak to jump over an obstacle." ) );
        } else if( who.weight_carried() * 100 > who.weight_capacity() * 25 ) {
            who.add_msg_if_player( m_warning, _( "You are too burdened to jump over an obstacle." ) );
        } else if( !here.inbounds( landing ) || !choice.choices.landing ||
                   *choice.choices.landing != here.get_abs( landing ) || !ccb::domains::maps::is_open_air( here,  ledge ) ||
                   !ccb::domains::maps::valid_move( here,  pos, ledge, false, true ) ||
                   !ccb::domains::maps::valid_move( here,  ledge, landing, false, true ) ) {
            who.add_msg_if_player( m_warning,
                                   _( "You cannot jump over an obstacle - something is blocking the way." ) );
        } else if( const Creature *blocker = wr->creatures() != nullptr ?
                                             wr->creatures()->creature_at( landing ) : nullptr ) {
            who.add_msg_if_player( m_warning,
                                   _( "You cannot jump over an obstacle - there is %s blocking the way." ), blocker->disp_name() );
        } else if( ccb::domains::maps::is_open_air( here,  landing ) ) {
            who.add_msg_if_player( m_warning,
                                   _( "You are not going to jump over an obstacle only to fall down." ) );
        } else {
            who.add_msg_if_player( m_info, _( "You jump over an obstacle." ) );
            ccb::domains::character::set_activity_level( who,  BRISK_EXERCISE );
            ccb::domains::game::place_character( *wr, who, landing );
            return true;
        }
        return false;
    }
    if( choice.action == "ledge_fall" ) {
        if( !choice.choices.allow_one_way ||
            ( wr->creatures() != nullptr && wr->creatures()->creature_at( ledge ) != nullptr ) ) {
            return false;
        }
        who.mod_moves( -to_moves<int>( 1_seconds ) );
        if( !who.move_effects( false ) || !at_origin() ) {
            return false;
        }
        if( !ccb::domains::maps::is_open_air( here,  ledge ) ||
            !ccb::domains::maps::valid_move( here,  pos, ledge, false, true ) ||
            ( wr->creatures() != nullptr && wr->creatures()->creature_at( ledge ) != nullptr ) ) {
            return false;
        }
        if( who.has_effect_with_flag( json_character_flag( "LEVITATION" ) ) ) {
            who.add_effect( efftype_id( "slow_descent" ), 1_seconds, false );
        }
        if( !at_origin() ) {
            return false;
        }
        who.setpos( here, here.get_bub( choice.target ) );
        if( lifetime && who.pos_abs() == choice.target ) {
            who.gravity_check();
        }
        return true;
    }
    if( choice.action != "ledge_glide" || !can_glide_from_ledge( who ) ||
        ( wr->creatures() != nullptr && wr->creatures()->creature_at( ledge ) != nullptr ) ) {
        return false;
    }
    if( !ccb::domains::character::can_fly( who ) ) {
        if( lifetime ) {
            who.mod_moves( -to_moves<int>( 1_seconds ) );
        }
        return false;
    }
    if( !at_origin() ) {
        return false;
    }
    static const std::array<tripoint_rel_ms, 8> headings = {{
            tripoint_rel_ms::south, tripoint_rel_ms::south_west, tripoint_rel_ms::west,
            tripoint_rel_ms::north_west, tripoint_rel_ms::north, tripoint_rel_ms::north_east,
            tripoint_rel_ms::east, tripoint_rel_ms::south_east
        }
    };
    const auto heading = tripoint_rel_ms( sgn( ledge.x() - pos.x() ), sgn( ledge.y() - pos.y() ), 0 );
    const auto found = std::find( headings.begin(), headings.end(), heading );
    if( found == headings.end() ) {
        return false;
    }
    const int direction = std::distance( headings.begin(), found );
    cata_assert( wr->weather() != nullptr );
    const weather_manager &weather = *wr->weather();
    int distance = 5;
    int difference = std::abs( weather.winddirection - direction * 45 );
    difference = std::min( difference, 360 - difference );
    if( difference <= 45 && weather.windspeed >= 12 ) {
        who.add_msg_if_player( m_warning, _( "Your glide is aided by a tailwind." ) );
        ++distance;
    } else if( difference >= 135 && weather.windspeed >= 12 ) {
        who.add_msg_if_player( m_warning, _( "Your glide is hindered by a headwind." ) );
        --distance;
    }
    if( direction % 2 != 0 ) {
        distance = std::round( 0.7 * distance );
    }
    who.assign_activity( glide_activity_actor( who, choice.target, direction, distance ) );
    if( lifetime && who.mind().activity.id() != activity_id( "ACT_GLIDE" ) &&
        who.has_effect( efftype_id( "gliding" ) ) ) {
        // The activity-start callback may replace the newly started flight.
        // Remove only its effect; never clear the callback's successor activity.
        who.remove_effect( efftype_id( "gliding" ) );
        if( lifetime && !who.has_effect( efftype_id( "gliding" ) ) ) {
            who.gravity_check();
        }
    }
    if( lifetime && who.mind().activity.id() == activity_id( "ACT_GLIDE" ) ) {
        who.add_msg_if_player( m_info, _( "You soar away from the ledge." ) );
        return true;
    }
    return false;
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
    if( who.has_flag( json_character_flag( "LEVITATION" ) ) && ccb::domains::maps::is_open_air( here, pos ) ) {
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
            option.blocker = blocker != &who && !is_yieldable_stair_occupant( *blocker );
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
        if( direction < 0 && !swimming && !phase &&
            !here.has_flag( ter_furn_flag::TFLAG_GOES_DOWN, pos ) ) {
            if( auto ledge_prompt = try_make_ledge_climb_down_prompt( who, here, pos, prompt.origin ) ) {
                return *ledge_prompt;
            }
        }
        const tripoint_bub_ms vertical( pos.xy(), pos.z() + direction );
        if( !here.inbounds( vertical ) ) {
            prompt.title = _( "The way is blocked off." );
            return prompt;
        }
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
        return execute_ledge_move( who, here, selection );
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
        const auto destination = ccb::domains::vehicles::topology::deck_transition( source->vehicle(),  here, pos, selection.direction );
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
        const auto destination = ccb::domains::maps::vehicle_ladder_destination( here,  pos, selection.direction );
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
