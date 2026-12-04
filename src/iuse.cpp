#include "radio_car_control.h"
#include "talker.h"
#include "dialogue.h"
#include "iuse.h"
#include "vehicle_heating.h"

#include "item_activation.h"
#include "remote_vehicle_activity.h"
#include "tool_activity_target.h"

#include <clone_ptr.h>
#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <exception>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <list>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "action.h"
#include "activity_actor_definitions.h"
#include "avatar.h"
#include "avatar_action.h"
#include "bionics.h"
#include "bodypart.h"
#include "cached_options.h"
#include "calendar.h"
#include "cata_assert.h"
#include "cata_utility.h"
#include "catacharset.h"
#include "character.h"
#include "chopping_activity.h"
#include "character_action_guard.h"
#include "character_id.h"
#include "character_martial_arts.h"
#include "city.h"
#include "color.h"
#include "construction.h"
#include "coordinates.h"
#include "crafting.h"
#include "mp_client_conn.h"
#include "mp_inventory_activity.h"
#include "crafting_enums.h"
#include "creature.h"
#include "creature_tracker.h"
#include "cuboid_rectangle.h"
#include "damage.h"
#include "debug.h"
#include "effect.h" // for weed_msg
#include "enums.h"
#include "event.h"
#include "event_bus.h"
#include "explosion.h"
#include "field.h"
#include "field_type.h"
#include "flag.h"
#include "flat_set.h" // IWYU pragma: keep
#include "flexbuffer_json.h"
#include "game.h"
#include "hacksaw_activity.h"
#include "vehicle_tool_use.h"
#include "game_constants.h"
#include "game_inventory.h"
#include "handle_liquid.h"
#include "iexamine.h"
#include "input_enums.h"
#include "inventory.h"
#include "item.h"
#include "item_contents.h"
#include "item_location.h"
#include "item_pocket.h"
#include "item_transformation.h"
#include "iteminfo_query.h"
#include "itype.h"
#include "json.h"
#include "json_loader.h"
#include "sim/prompts/item_prompt_port.h"
#include "line.h"
#include "lua_platform_runtime.h"
#include "magic_enchantment.h"
#include "map.h"
#include "map_iterator.h"
#include "map_scale_constants.h"
#include "map_selector.h"
#include "mapdata.h"
#include "martialarts.h"
#include "memory_fast.h"
#include "messages.h"
#include "mongroup.h"
#include "monster.h"
#include "mtype.h"
#include "music.h"
#include "mutation.h"
#include "omdata.h"
#include "options.h"
#include "output.h"
#include "overmap.h"
#include "overmap_ui.h"
#include "overmapbuffer.h"
#include "pimpl.h"
#include "player_activity.h"
#include "pocket_type.h"
#include "point.h"
#include "proficiency.h"
#include "recipe.h"
#include "recipe_dictionary.h"
#include "requirements.h"
#include "ret_val.h"
#include "rng.h"
#include "safe_reference.h"
#include "sounds.h"
#include "speech.h"
#include "stomach.h"
#include "string_formatter.h"
#include "teleport.h"
#include "temp_crafting_inventory.h"
#include "text_snippets.h"
#include "translation.h"
#include "translations.h"
#include "trap.h"
#include "try_parse_integer.h"
#include "sim/prompts/item_prompt_port.h"
#include "type_id.h"
#include "units.h"
#include "units_utility.h"
#include "value_ptr.h"
#include "vehicle_control.h"
#include "viewer.h"
#include "vitamin.h"
#include "vpart_position.h"
#include "vpart_range.h"
#include "weather.h"
#include "weather_gen.h"
#include "weather_type.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/map/map_world_ops.h"
#include "sim/prompts/vehicle_map_prompt_port.h"
#include "sim/world/world_runtime.h"

namespace
{
map &target_map( const Character *who )
{
    ccb::sim::WorldRuntime *const wr = who != nullptr ? who->world() : nullptr;
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    return wr->current_map();
}
} // namespace

static const flag_id json_flag_NO_MANUAL_ACTIVATION( "NO_MANUAL_ACTIVATION" );
static const ter_str_id ter_t_grave_new( "t_grave_new" );

std::optional<int> iuse::manage_exosuit( Character *p, item *it, const tripoint_bub_ms & )
{
    ccb::sim::WorldRuntime *const wr = p != nullptr ? p->world() : nullptr;
    if( p == nullptr || wr == nullptr || wr->primary_avatar() == nullptr || p != &wr->u() ) {
        return std::nullopt;
    }
    if( ccb::domains::items::get_container_pockets( *( it ) ).empty() ) {
        ccb::sim::messages::push( ( p != nullptr ? p->world() : nullptr ),  m_warning,
                                  _( "Your %s does not have any pockets to contain modules." ), it->tname() );
        return std::nullopt;
    }
    p->mod_moves( -ccb::sim::prompts::run_exosuit_interact_ui( it ) );
    return 0;
}

std::optional<int> iuse::spray_can( Character *p, item *it, const tripoint_bub_ms & )
{
    map &here = target_map( p );

    const std::optional<ccb::protocol::world_coord> dest_ =
        ccb::sim::prompts::choose_adjacent_tile( _( "Spray where?" ) );
    if( !dest_ ) {
        return std::nullopt;
    }

    if( !ccb::domains::items::activation_success( *( it ), ( p != nullptr ? p->world() : nullptr ) ) ) {
        p->add_msg_if_player( m_bad,
                              _( "Your attempt to perform a test spray with your %s is unsuccessful.  Nothing happens." ),
                              it->tname() );
        return std::nullopt;
    }

    return handle_ground_graffiti( *p, it, _( "Spray what?" ), &here, tripoint_bub_ms( dest_->x, dest_->y, dest_->z ) );
}

std::optional<int> iuse::handle_ground_graffiti( Character &p, item *it, const std::string &prefix,
        map *here, const tripoint_bub_ms &where )
{
    const std::string default_text = ccb::domains::maps::has_graffiti_at( *(here),  where ) ? ccb::domains::maps::graffiti_at( *(here), 
                                         where ) : std::string();
    const std::optional<std::string> input = ccb::sim::prompts::prompt_item_text(
            "iuse::graffiti", 50, default_text, {},
            prefix + " " + _( "(To delete, clear the text and confirm)" ), "graffiti" );
    if( !input ) {
        return std::nullopt;
    }
    const std::string &message = *input;

    bool grave = here->ter( where ) == ter_t_grave_new;
    int move_cost;
    if( message.empty() ) {
        if( ccb::domains::maps::has_graffiti_at( *(here),  where ) ) {
            move_cost = 3 * ccb::domains::maps::graffiti_at( *(here),  where ).length();
            here->delete_graffiti( where );
            if( grave ) {
                p.add_msg_if_player( m_info, _( "You blur the inscription on the grave." ) );
            } else {
                p.add_msg_if_player( m_info, _( "You manage to get rid of the message on the surface." ) );
            }
        } else {
            return std::nullopt;
        }
    } else {
        here->set_graffiti( where, message );
        if( grave ) {
            p.add_msg_if_player( m_info, _( "You carve an inscription on the grave." ) );
        } else {
            p.add_msg_if_player( m_info, _( "You write a message on the surface." ) );
        }
        move_cost = 2 * message.length();
    }
    p.mod_moves( -move_cost );
    if( it != nullptr ) {
        return 1;
    } else {
        return 0;
    }
}

void use_function::dump_info( const item &it, std::vector<iteminfo> &dump,
                              const Character *who ) const
{
    if( actor != nullptr ) {
        actor->info_for_character( it, dump, who );
    }
}

ret_val<void> use_function::can_call( const Character &p, const item &it,
                                      const tripoint_bub_ms &pos ) const
{
    return use_function::can_call( p, it, &target_map( &p ), pos );
}

ret_val<void> use_function::can_call( const Character &p, const item &it,
                                      map *here, const tripoint_bub_ms &pos ) const
{
    if( actor == nullptr ) {
        return ret_val<void>::make_failure( _( "You can't do anything interesting with your %s." ),
                                            it.tname() );
    } else if( it.is_broken() ) {
        return ret_val<void>::make_failure( _( "Your %s is broken and won't activate." ),
                                            it.tname() );
    } else if( it.has_flag( json_flag_NO_MANUAL_ACTIVATION ) ) {
        return ret_val<void>::make_failure( _( "You can't do anything interesting with your %s." ),
                                            it.tname() );
    }
    return actor->can_use( p, it, here, pos );
}

std::optional<int> use_function::call( Character *p, item &it,
                                       const tripoint_bub_ms &pos ) const
{
    return use_function::call( p, it, &target_map( p ), pos );
}

bool iuse_actor::query_activation_choices( ccb::sim::WorldRuntime *,
        item_activation_choices &choices ) const
{
    choices = {};
    return supports_owned_activation();
}

bool iuse_actor::valid_activation_choices( const item_activation_choices &choices,
        const time_point & ) const
{
    return supports_owned_activation() && choices.empty();
}

std::optional<int> iuse_actor::use_with_choices( Character *p, item &it, map *here,
        const tripoint_bub_ms &pos, const item_activation_choices &choices ) const
{
    const time_point now = calendar::now(
                               p != nullptr &&
                               p->world() != nullptr ? p->world() : ( here != nullptr ? here->world() : nullptr ) );
    return valid_activation_choices( choices, now ) ? use( p, it, here, pos ) : std::nullopt;
}

std::optional<int> use_function::call( Character *p, item &it,
                                       map *here, const tripoint_bub_ms &pos,
                                       const item_activation_choices *choices ) const
{
    return choices ? actor->use_with_choices( p, it, here, pos, *choices ) :
           actor->use( p, it, here, pos );
}

