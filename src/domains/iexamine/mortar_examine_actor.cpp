#include "domains/iexamine/iexamine_actors.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <vector>

#include "domains/character/character.h"
#include "domains/combat/explosion.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/dialogue/talker.h"
#include "domains/iexamine/iexamine_internal.h"
#include "domains/items/ammo_effect.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "domains/map/line.h"
#include "domains/map/map.h"
#include "domains/map/map_scale_constants.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "domains/systems/messages.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/rng.h"
#include "domains/systems/timed_event.h"
#include "domains/systems/translations.h"
#include "protocol/command.h"
#include "sim/prompts/vehicle_map_prompt_port.h"
#include "sim/scripting/domain_script_port.h"
#include "sim/world/world_runtime.h"

namespace
{
map &mortar_target_map( const Character &who )
{
    if( who.world() != nullptr && who.world()->active_map_context() != nullptr ) {
        return who.world()->current_map();
    }
    throw std::logic_error( "iexamine actor requires Character bound to an active WorldRuntime map" );
}
} // namespace

static const activity_id ACT_MORTAR_AIMING( "ACT_MORTAR_AIMING" );

void mortar_examine_actor::call( Character &you, const tripoint_bub_ms &examp ) const
{
    map &here = mortar_target_map( you );

    dialogue d( talker::create( you ), nullptr );

    if( has_condition && !condition( d ) ) {
        ccb::sim::messages::push( you.world(), condition_fail_msg.translated() );
        return;
    }

    item_location loc = ccb::internal::iexamine_split::query_nearby_or_inv_item(
            you, here, "iexamine_actors::mortar_projectile", _( "Fire what?" ),
            pickup_range, _( "You have no valid ammunition to fire!" ),
    [&]( const item_location & cand ) {
        return cand->is_ammo() &&
               std::find( ammo_type.begin(), ammo_type.end(), cand->ammo_type() ) != ammo_type.end();
    },
    true );
    if( !loc ) {
        return;
    }

    if( loc == item_location::nowhere ) {
        return;
    }

    const int aim_range = range / 24;
    const tripoint_abs_omt pos_omt = project_to<coords::omt>( here.get_abs( examp ) );
    const std::optional<ccb::protocol::world_coord> target_wc =
        ccb::sim::prompts::omap_choose_point_from(
            "Pick a target.", { pos_omt.x(), pos_omt.y(), pos_omt.z() }, false, aim_range );
    if( !target_wc ) {
        return;
    }
    const tripoint_abs_omt target( target_wc->x, target_wc->y, target_wc->z );

    if( rl_dist( you.pos_abs_omt(), target ) <=
        std::ceil( static_cast<float>( MAX_VIEW_DISTANCE ) / ( 2 * SEEX ) ) ) {
        ccb::sim::messages::push( you.world(), _( "Target is too close." ) );
        return;
    }
    time_duration aim_dur = aim_duration.evaluate( d );
    you.assign_activity( ACT_MORTAR_AIMING, to_moves<int>( aim_dur ) );

    tripoint_abs_ms target_abs_ms = project_to<coords::ms>( target );

    const int deviation = ( aim_deviation.evaluate( d ) * rl_dist( you.pos_abs(), target_abs_ms ) / 2 );
    target_abs_ms.x() += rng_float( you.world(), 12 + deviation, 12 - deviation );
    target_abs_ms.y() += rng_float( you.world(), 12 + deviation, 12 - deviation );
    if( you.world() != nullptr && you.world()->overmaps() != nullptr ) {
        target_abs_ms.z() = you.world()->overmaps()->highest_omt_point(
                                project_to<coords::omt>( target_abs_ms ) );
    }

    for( ammo_effect_str_id ammo_eff : ccb::domains::items::ammo_data( *
            ( loc.get_item() ) )->ammo->ammo_effects ) {
        if( ammo_eff.obj().aoe_explosion_data.power > 0 ) {
            ccb::sim::WorldRuntime *const rt = you.world() != nullptr ? you.world() : here.world();
            if( rt != nullptr && rt->timed_events() != nullptr ) {
                rt->timed_events()->add(
                    timed_event_type::EXPLOSION,
                    calendar::now( *rt ) + flight_time.evaluate( d ) + aim_dur,
                    target_abs_ms, ammo_eff.obj().aoe_explosion_data );
            }
        }
    }

    const std::string ammunition_id = loc->typeId().str();
    loc->charges--;
    if( loc->charges <= 0 ) {
        loc.remove_item();
    }

    const tripoint_abs_ms source_abs_ms = here.get_abs( examp );
    ccb::sim::scripting::active_domain_script_port( you.world() ).dispatch_native_hook(
    "on_mortar_fired", {
        { "character", static_cast<const Character *>( &you ) },
        {
            "source", ccb::sim::scripting::DomainCallbackPoint( "abs_ms", source_abs_ms )
        },
        {
            "target", ccb::sim::scripting::DomainCallbackPoint( "abs_ms", target_abs_ms )
        },
        {
            "furniture", ccb::sim::scripting::DomainCallbackId {
                "furniture", here.furn( examp ).id().str()
            }
        },
        {
            "ammunition", ccb::sim::scripting::DomainCallbackId {
                "item", ammunition_id
            }
        }
    } );
}

void mortar_examine_actor::load( const JsonObject &jo, const std::string &src )
{
    mandatory( jo, false, "ammo", ammo_type );
    mandatory( jo, false, "range", range );
    if( jo.has_member( "condition" ) ) {
        jo.throw_error_at( "condition", "Mortar JSON conditions are retired; use Lua mortar callbacks" );
    }
    optional( jo, false, "condition_fail_msg", condition_fail_msg,
              to_translation( "You can't use this mortar." ) );

    optional( jo, false, "aim_deviation", aim_deviation, 0.0f );
    optional( jo, false, "aim_duration", aim_duration, 0_seconds );
    optional( jo, false, "flight_time", flight_time, 0_seconds );

    if( const auto marker = jo.get_member_opt( "//ccb_lua_mortar" ) ) {
        if( marker->has_source_file() ) {
            marker->throw_error( "mortar callbacks are reserved for ordered Lua definitions" );
        }
        const JsonObject callbacks = jo.get_object( "//ccb_lua_mortar" );
        if( callbacks.has_string( "condition" ) ) {
            condition = [owner = src, handler = callbacks.get_string( "condition" )](
            const const_dialogue & d ) {
                return ccb::sim::scripting::active_domain_script_port( d.world() )
                       .invoke_mortar_condition_handler( owner, handler, d ).value_or( false );
            };
            has_condition = true;
        }
        if( callbacks.has_string( "aim_duration" ) ) {
            aim_duration.min.val = runtime_duration_provider{
                [owner = src, handler = callbacks.get_string( "aim_duration" )](
                    const const_dialogue & d )
                {
                    const double turns = ccb::sim::scripting::active_domain_script_port( d.world() )
                                         .invoke_mortar_number_handler( owner, handler, d ).value_or( 0.0 );
                    return time_duration::from_turns( std::lround( std::max( 0.0, turns ) ) );
                }
            };
        }
        if( callbacks.has_string( "aim_deviation" ) ) {
            aim_deviation.min.val = runtime_dbl_provider{
                [owner = src, handler = callbacks.get_string( "aim_deviation" )](
                    const const_dialogue & d )
                {
                    return ccb::sim::scripting::active_domain_script_port( d.world() )
                           .invoke_mortar_number_handler( owner, handler, d ).value_or( 0.0 );
                }
            };
        }
    }
}

void mortar_examine_actor::finalize() const
{
    for( ammotype ammo : ammo_type ) {
        if( !ammo.is_valid() ) {
            debugmsg( "Invalid ammo type: %s", ammo.str() );
        }
    }
}

std::unique_ptr<iexamine_actor> mortar_examine_actor::clone() const
{
    return std::make_unique<mortar_examine_actor>( *this );
}
