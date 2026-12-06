#include "domains/vehicles/radio_car_control.h"
#include "domains/dialogue/talker.h"
#include "domains/dialogue/dialogue.h"
#include "domains/iuse/iuse.h"
#include "domains/vehicles/vehicle_heating.h"

#include "domains/items/item_activation.h"
#include "activities/remote_vehicle_activity.h"
#include "activities/tool_activity_target.h"

#include "domains/systems/clone_ptr.h"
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

#include "domains/game/action.h"
#include "activities/activity_actor_definitions.h"
#include "domains/character/avatar_action.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "domains/character/character.h"
#include "activities/chopping_activity.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/character_id.h"
#include "domains/character/character_martial_arts.h"
#include "domains/worldgen/city.h"
#include "domains/systems/color.h"
#include "domains/crafting/construction.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/crafting.h"
#include "domains/crafting/crafting_enums.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/cuboid_rectangle.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/character/effect.h" // for weed_msg
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/combat/explosion.h"
#include "domains/map/field.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/systems/flat_set.h" // IWYU pragma: keep
#include "domains/systems/flexbuffer_json.h"
#include "activities/hacksaw_activity.h"
#include "domains/vehicles/vehicle_tool_use.h"
#include "domains/systems/game_constants.h"
#include "domains/items/game_inventory.h"
#include "domains/items/handle_liquid.h"
#include "domains/iexamine/iexamine.h"
#include "domains/systems/input_enums.h"
#include "domains/items/inventory.h"
#include "item.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_transformation.h"
#include "domains/items/iteminfo_query.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "sim/prompts/item_prompt_port.h"
#include "domains/map/line.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/character/martialarts.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/messages.h"
#include "domains/creatures/mongroup.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/systems/safe_reference.h"
#include "domains/systems/sounds.h"
#include "domains/dialogue/speech.h"
#include "domains/character/stomach.h"
#include "domains/systems/string_formatter.h"
#include "domains/combat/teleport.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/text_snippets.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/try_parse_integer.h"
#include "sim/prompts/item_prompt_port.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/units_utility.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/game/viewer.h"
#include "domains/character/vitamin.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_gen.h"
#include "domains/worldgen/weather_type.h"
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

