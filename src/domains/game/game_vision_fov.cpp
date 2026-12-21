#include "domains/game/game_internal.h"
#include "sim/prompts/session_prompt_port.h"
#include "domains/game/sim_world.h"
#include "domains/game/world_ops.h"

#include <algorithm>
#include <limits>
#include <optional>
#include <string>
#include <vector>

#include "domains/game/action.h"
#include "activities/activity_item_handling.h"
#include "domains/items/auto_pickup.h"
#include "domains/character/avatar_action.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_martial_arts.h"
#include "domains/map/clzones.h"
#include "domains/systems/color.h"
#include "domains/computer/computer.h"
#include "domains/crafting/construction.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/current_map.h"
#include "sim/prompts/vehicle_map_prompt_port.h"
#include "protocol/command.h"
#include "sim/world/choice_session.h"
#include "domains/systems/enums.h"
#include "domains/systems/event_bus.h"
#include "domains/map/gates.h"
#include "domains/iexamine/iexamine.h"
#include "sim/world/world_runtime.h"
#include "domains/items/inventory.h"
#include "domains/items/item_activation.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_disposition.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_stack.h"
#include "domains/items/item_wakeup.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/map/lightmap.h"
#include "domains/systems/magic.h"
#include "domains/map/map.h"
#include "domains/map/map_selector.h"
#include "domains/map/map_viewpoint.h"
#include "domains/map/mapbuffer.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "sim/world/world_session_hooks.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/systems/path_info.h"
#include "domains/map/pathfinding.h"
#include "domains/items/pickup.h"
#include "domains/systems/rng.h"
#include "domains/creatures/scent_map.h"
#include "domains/worldgen/start_location.h"
#include "domains/dialogue/talker.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/timed_event.h"
#include "activities/tool_activity_target.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/vehicles/veh_appliance.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/movement/vertical_movement.h"
#include "domains/game/viewer.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/movement/walking.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/north_america_elevation.h"
#include "domains/map/map_vision_ops.h"
#include "domains/character/character.h"

namespace ccb::domains::game
{

float natural_light_level( const ccb::sim::WorldRuntime &wr, const int zlev )
{
    const ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    // ignore while underground or above limits
    if( zlev < 0 || ( zlev > OVERMAP_HEIGHT && !north_america::elevation_active( &wr ) ) ) {
        return LIGHT_AMBIENT_MINIMAL;
    }

    const int cache_level = std::min( zlev, OVERMAP_HEIGHT );
    if( sw.latest_lightlevels[cache_level] > std::numeric_limits<float>::lowest() ) {
        // Already found the light level for now?
        return sw.latest_lightlevels[cache_level];
    }

    float ret = LIGHT_AMBIENT_MINIMAL;

    // Sunlight/moonlight related stuff
    ret = sun_moon_light_at( wr, calendar::now( wr ) );
    ret *= wr.weather()->weather_id->light_multiplier;
    ret += wr.weather()->weather_id->light_modifier;

    // Artifact light level changes here. Even though some of these only have an effect
    // aboveground it is cheaper performance wise to simply iterate through the entire
    // list once instead of twice.
    float mod_ret = -1;
    // Each artifact change does std::max(mod_ret, new val) since a brighter end value
    // will trump a lower one.
    if( const timed_event *e = sw.timed_events.get( timed_event_type::DIM ) ) {
        // timed_event_type::DIM slowly dims the natural sky level, then relights it.
        const time_duration left = e->when - calendar::now( wr );
        // timed_event_type::DIM has an occurrence date of turn + 50, so the first 25 dim it,
        if( left > 25_turns ) {
            mod_ret = std::max( static_cast<double>( mod_ret ), ( ret * ( left - 25_turns ) ) / 25_turns );
            // and the last 25 scale back towards normal.
        } else {
            mod_ret = std::max( static_cast<double>( mod_ret ), ( ret * ( 25_turns - left ) ) / 25_turns );
        }
    }
    if( sw.timed_events.queued( timed_event_type::ARTIFACT_LIGHT ) ) {
        // timed_event_type::ARTIFACT_LIGHT causes everywhere to become as bright as day.
        mod_ret = std::max<float>( ret, default_daylight_level() );
    }
    if( const timed_event *e = sw.timed_events.get( timed_event_type::CUSTOM_LIGHT_LEVEL ) ) {
        mod_ret = e->strength;
    }
    // If we had a changed light level due to an artifact event then it overwrites
    // the natural light level.
    if( mod_ret > -1 ) {
        ret = mod_ret;
    }

    // Cap everything to our minimum light level
    ret = std::max<float>( LIGHT_AMBIENT_MINIMAL, ret );

    sw.latest_lightlevels[cache_level] = ret;

    return ret;
}

unsigned char light_level( const ccb::sim::WorldRuntime &wr, const int zlev )
{
    const float light = natural_light_level( wr, zlev );
    return LIGHT_RANGE( light );
}

void reset_light_level( ccb::sim::WorldRuntime &wr )
{
    for( float &lev : ccb::internal::game_split::sim_world_ref( wr ).latest_lightlevels ) {
        lev = std::numeric_limits<float>::lowest();
    }
}
bool is_empty( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &p )
{
    map &here = wr.current_map();

    return ( here.passable( p ) || here.has_flag( ter_furn_flag::TFLAG_LIQUID, p ) ) &&
           wr.creatures()->creature_at( p ) == nullptr;
}

bool is_empty( ccb::sim::WorldRuntime &wr, map *here, const tripoint_abs_ms &p )
{
    const tripoint_bub_ms pos = here->get_bub( p );
    return ( here->passable( pos ) || here->has_flag( ter_furn_flag::TFLAG_LIQUID, pos ) ) &&
           wr.creatures()->creature_at( p ) == nullptr;
}

bool is_in_sunlight( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &p )
{
    return !is_sheltered( wr, p ) &&
           incident_sun_irradiance( wr, wr.weather()->weather_id,
                                    calendar::now( wr ) ) > irradiance::minimal;
}

bool is_in_sunlight( ccb::sim::WorldRuntime &wr, map *here, const tripoint_bub_ms &p )
{
    ccb::sim::WorldRuntime *rt = here != nullptr &&
                                 here->world() != nullptr ? here->world() : &wr;
    const time_point now = calendar::now( rt );
    return !is_sheltered( wr, here, p ) &&
           incident_sun_irradiance( rt, current_weather( *rt->weather(), here->get_abs( p ), now ),
                                    now ) > irradiance::minimal;
}

bool is_sheltered( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &p )
{
    map &here = wr.current_map();

    return is_sheltered( wr, &here, p );
}

bool is_sheltered( ccb::sim::WorldRuntime & /*wr*/, map *here, const tripoint_bub_ms &p )
{
    const optional_vpart_position vp = here->veh_at( p );
    bool is_inside = vp && vp->is_inside();

    return !here->is_outside( p ) ||
           p.z() < 0 ||
           is_inside;
}
void peek( ccb::sim::WorldRuntime &wr )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    map &here = wr.current_map();
    const tripoint_abs_ms origin = sw.u.pos_abs();
    ccb::protocol::ChoiceSpec peek_spec = ccb::protocol::ChoiceSpec::target_coord(
                                              "game::peek_dir", _( "Peek where?" ) );
    peek_spec.prompt_key = "relative_dir";
    const ccb::protocol::ChoiceAnswer *const peek_ans = ccb::sim::ChoiceSession::query_active(
            &wr, std::move( peek_spec ) );
    if( peek_ans == nullptr || peek_ans->cancelled || !peek_ans->target_coord ||
        sw.u.pos_abs() != origin ) {
        return;
    }
    const std::optional<tripoint_rel_ms> p( tripoint_rel_ms(
            peek_ans->target_coord->x, peek_ans->target_coord->y, peek_ans->target_coord->z ) );
    if( p->z() != 0 ) {
        if( wr.mp_hooks() != nullptr &&
            wr.mp_hooks()->client_query_peek( wr, p->z() ) ) {
            return;
        }
        const vertical_move_prompt prompt = make_peek_prompt( sw.u, here, p->z() );
        if( const auto choice = prompt.query( sw.u ) ) {
            const auto current = peek_destinations( sw.u, here, p->z() );
            if( std::find( current.begin(), current.end(), choice->target ) != current.end() ) {
                peek( wr, here.get_bub( choice->target ) );
            }
        }
        return;
    }
    const auto target = sw.u.pos_bub( here ) + *p;
    if( ( wr.mp_hooks() != nullptr && wr.mp_hooks()->is_client_mode( wr ) ) ||
        ( here.inbounds( target ) && here.passable( target ) ) ) {
        peek( wr, target );
    }
}

look_around_result look_from( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &p,
                              bool standing, int z_range )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    map &here = wr.current_map();
    if( !here.inbounds( p ) ) {
        return {};
    }
    const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( here.world() ) );
    const scoped_map_viewpoint view( here, sw.u, here.get_abs( p ), standing, z_range );
    tripoint_bub_ms center = p;
    ccb::domains::maps::build_map_cache( here,  p.z() );
    here.update_visibility_cache( p.z() );
    ccb::sim::prompts::LookAroundRequest req;
    req.show_window = true;
    req.center_bub = { center.x(), center.y(), center.z() };
    req.start_point_bub = req.center_bub;
    req.has_first_point = false;
    req.select_zone = false;
    req.peeking = true;
    req.change_lv = true;
    ccb::sim::prompts::LookAroundResponse res;
    std::optional<view_action> selection;
    ccb::sim::prompts::look_around_ext_into( req, res, &selection );
    look_around_result out;
    if( res.position_bub.has_value() ) {
        out.position = tripoint_bub_ms( res.position_bub->x, res.position_bub->y, res.position_bub->z );
    }
    out.peek_action = res.peek_action;
    out.selection = selection;
    return out;
}

void peek( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &p )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    map &here = wr.current_map();
    const tripoint_abs_ms origin_abs = sw.u.pos_abs();
    const tripoint_abs_ms target_abs = here.get_abs( p );
    if( wr.mp_hooks() != nullptr &&
        wr.mp_hooks()->client_peek(
            wr,
            ccb::protocol::world_coord{ origin_abs.x(), origin_abs.y(), origin_abs.z() },
            ccb::protocol::world_coord{ target_abs.x(), target_abs.y(), target_abs.z() } ) ) {
        return;
    }
    if( !here.inbounds( p ) ) {
        return;
    }
    const tripoint_abs_ms origin = sw.u.pos_abs();
    const tripoint_abs_ms peek_position = here.get_abs( p );
    const bool standing = p == sw.u.pos_bub( here ) && sw.u.is_crouching();
    const look_around_result result = look_from( wr, p, standing );
    if( sw.u.pos_abs() != origin || !here.inbounds( peek_position ) ) {
        return;
    }
    if( result.selection ) {
        apply_view_action( wr, *result.selection );
    }
    if( result.peek_action ) {
        const scoped_map_viewpoint view( here, sw.u, peek_position, standing );
        const tripoint_bub_ms peek_bub = here.get_bub( peek_position );
        ccb::domains::maps::build_map_cache( here, peek_bub.z() );
        here.update_visibility_cache( peek_bub.z() );
        if( *result.peek_action == PA_BLIND_THROW ) {
            item_location loc;
            avatar_action::plthrow( sw.u, loc, peek_bub );
        } else if( *result.peek_action == PA_BLIND_THROW_WIELDED ) {
            avatar_action::plthrow_wielded( sw.u, peek_bub );
        }
    }
    const ccb::sim::ChoiceSession *const cs = ccb::sim::active_choice_session( &wr );
    if( cs == nullptr || !cs->has_pending_choice() ) {
        sw.u.mod_moves( -sw.u.get_speed() * 2 );
    }
}

////////////////////////////////////////////////////////////////////////////////////////////
std::optional<tripoint_bub_ms> look_debug( ccb::sim::WorldRuntime & /*wr*/ )
{
    ccb::sim::prompts::run_editmap_handle_action();
    return std::nullopt;
}
////////////////////////////////////////////////////////////////////////////////////////////

bool display_overlay_state( const ccb::sim::WorldRuntime &wr, const action_id action )
{
    const ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    return sw.displaying_overlays && *sw.displaying_overlays == action;
}

void display_toggle_overlay( ccb::sim::WorldRuntime &wr, const action_id action )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    if( display_overlay_state( wr, action ) ) {
        sw.displaying_overlays.reset();
    } else {
        sw.displaying_overlays = action;
    }
}

void display_visibility( ccb::sim::WorldRuntime &wr )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    if( display_overlay_state( wr, ACTION_DISPLAY_VISIBILITY ) ) {
        display_toggle_overlay( wr, ACTION_DISPLAY_VISIBILITY );
        return;
    }
    if( use_tiles ) {
        std::vector<tripoint_bub_ms> locations;
        std::vector<ccb::protocol::ChoiceOption> opts;
        opts.push_back( { "0", _( "You" ), true } );
        locations.emplace_back( sw.u.pos_bub() ); // add player first.
        for( const Creature &critter : all_creatures( wr ) ) {
            if( &critter == &sw.u ) {
                continue;
            }
            opts.push_back( { std::to_string( locations.size() ), critter.disp_name(), true } );
            locations.emplace_back( critter.pos_bub() );
        }

        const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                &wr,
                ccb::protocol::ChoiceSpec::select_one(
                    "game::display_visibility", _( "Display visibility" ), std::move( opts ) ) );
        if( ans == nullptr ) {
            return;
        }
        display_toggle_overlay( wr, ACTION_DISPLAY_VISIBILITY );
        if( !ans->cancelled && ans->selected_index && *ans->selected_index >= 0 &&
            static_cast<size_t>( *ans->selected_index ) < locations.size() ) {
            Creature *creature = wr.creatures()->creature_at<Creature>(
                                     locations[*ans->selected_index] );
            sw.displaying_visibility_creature = creature;
        }
    } else {
        display_toggle_overlay( wr, ACTION_DISPLAY_VISIBILITY );
        ccb::sim::messages::push( &wr, m_info, "%s", _( "No support for curses mode" ) );
        sw.displaying_visibility_creature = nullptr;
    }
}
void display_lighting( ccb::sim::WorldRuntime &wr )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    if( display_overlay_state( wr, ACTION_DISPLAY_LIGHTING ) ) {
        display_toggle_overlay( wr, ACTION_DISPLAY_LIGHTING );
        return;
    }
    if( use_tiles ) {
        std::vector<ccb::protocol::ChoiceOption> opts = {
            { "0", "Global lighting conditions", true }
        };
        const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                &wr,
                ccb::protocol::ChoiceSpec::select_one(
                    "game::display_lighting", _( "Display lighting" ), std::move( opts ), true ) );
        if( ans == nullptr ) {
            return;
        }
        display_toggle_overlay( wr, ACTION_DISPLAY_LIGHTING );
        if( !ans->cancelled && ans->selected_index && *ans->selected_index == 0 ) {
            sw.displaying_lighting_condition = 0;
        }
    } else {
        display_toggle_overlay( wr, ACTION_DISPLAY_LIGHTING );
        ccb::sim::messages::push( &wr, m_info, "%s", _( "No support for curses mode" ) );
    }
}

} // namespace ccb::domains::game
