#include "iuse_actor.h"

#include <cstdint>

#include "item_activation.h"
#include "item_source.h"
#include "inventory_ui.h"

#include <color.h>
#include <iuse.h>
#include <ret_val.h>
#include <translation.h>
#include <units.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <functional>
#include <iterator>
#include <limits>
#include <list>
#include <memory>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include "action.h"
#include "activity_actor_definitions.h"
#include "activity_handlers.h"
#include "avatar.h" // IWYU pragma: keep
#include "bionics.h"
#include "bodypart.h"
#include "calendar.h"
#include "character.h"
#include "character_action_guard.h"
#include "charcoal_kiln.h"
#include "smoking_rack.h"
#include "repair_activity.h"
#include "character_id.h"
#include "clothing_mod.h"
#include "clzones.h"
#include "condition.h"
#include "coordinates.h"
#include "core/ui_prompt_hook.h"
#include "crafting.h"
#include "creature.h"
#include "creature_tracker.h"
#include "damage.h"
#include "debug.h"
#include "dialogue.h"
#include "dialogue_helpers.h"
#include "effect.h"
#include "effect_on_condition.h"
#include "effect_source.h"
#include "enum_conversions.h"
#include "enums.h"
#include "explosion.h"
#include "explosion_light.h"
#include "field_type.h"
#include "flag.h"
#include "flexbuffer_json.h"
#include "game.h"
#include "game_inventory.h"
#include "generic_factory.h"
#include "hsv_color.h"
#include "iexamine.h"
#include "item.h"
#include "item_healing.h"
#include "item_components.h"
#include "item_contents.h"
#include "item_location.h"
#include "item_pocket.h"
#include "item_transformation.h"
#include "itype.h"
#include "localized_comparator.h"
#include "magic.h"
#include "magic_enchantment.h"
#include "map.h"
#include "north_america.h"
#include "mp_gamestate.h"
#include "mp_client_conn.h"
#include "map_iterator.h"
#include "map_scale_constants.h"
#include "map_selector.h"
#include "mapdata.h"
#include "material.h"
#include "memory_fast.h"
#include "messages.h"
#include "monster.h"
#include "mtype.h"
#include "music.h"
#include "mutation.h"
#include "npc.h"
#include "options.h"
#include "output.h"
#include "overmap.h"
#include "overmapbuffer.h"
#include "pimpl.h"
#include "player_activity.h"
#include "pocket_type.h"
#include "point.h"
#include "popup.h"
#include "projectile.h"
#include "recipe.h"
#include "recipe_dictionary.h"
#include "requirements.h"
#include "rng.h"
#include "safe_reference.h"
#include "sounds.h"
#include "string_formatter.h"
#include "talker.h"
#include "temp_crafting_inventory.h"
#include "translations.h"
#include "trap.h"
#include "type_id.h"
#include "uilist.h"
#include "units_utility.h"
#include "value_ptr.h"
#include "veh_appliance.h"
#include "veh_type.h"
#include "vehicle.h"
#include "vehicle_selector.h"
#include "vfx_emit.h"
#include "visitable.h"
#include "vitamin.h"
#include "vpart_position.h"
#include "weather.h"

#include "domains/iuse/iuse_internal.h"
#include "try_parse_integer.h"


template<typename T>
item_location form_loc_recursive( T &loc, item &it )
{
    item *parent = loc.find_parent( it );
    if( parent != nullptr ) {
        return item_location( form_loc_recursive( loc, *parent ), &it );
    }

    return item_location( loc, &it );
}

template<>
item_location form_loc_recursive( item_location &loc, item &it )
{
    item *parent = loc->find_parent( it );
    if( parent != nullptr ) {
        return item_location( form_loc_recursive( loc, *parent ), &it );
    }

    return item_location( loc, &it );
}

//explict template instantiation
template item_location form_loc_recursive<Character>( Character &loc, item &it );
template item_location form_loc_recursive<npc>( npc &loc, item &it );

namespace ccb::internal::iuse_split
{

// Helper to handle the logic of removing some random mutations.
void do_purify( Character &p )
{
    std::vector<trait_id> valid; // Which flags the player has
    for( const mutation_branch &traits_iter : mutation_branch::get_all() ) {
        if( p.has_trait( traits_iter.id ) && !p.has_base_trait( traits_iter.id ) ) {
            //Looks for active mutation
            valid.push_back( traits_iter.id );
        }
    }
    if( valid.empty() ) {
        p.add_msg_if_player( _( "You feel cleansed." ) );
        return;
    }
    int num_cured = rng( 1, valid.size() );
    num_cured = std::min( 4, num_cured );
    for( int i = 0; i < num_cured && !valid.empty(); i++ ) {
        const trait_id id = random_entry_removed( valid );
        if( p.purifiable( id ) ) {
            p.remove_mutation( id );
        } else {
            p.add_msg_if_player( m_warning, _( "You feel a slight itching inside, but it passes." ) );
        }
    }
}

int get_quality_from_string( std::string_view s )
{
    const ret_val<int> try_quality = try_parse_integer<int>( s, false );
    if( try_quality.success() ) {
        return try_quality.value();
    } else {
        debugmsg( "Error parsing photo quality: %s", try_quality.str() );
        return 0;
    }
}

std::string photo_quality_name( const int index )
{
    static const std::array<std::string, 6> names {
        {
            //~ photo quality adjective
            { translate_marker( "awful" ) }, { translate_marker( "bad" ) }, { translate_marker( "not bad" ) }, { translate_marker( "good" ) }, { translate_marker( "fine" ) }, { translate_marker( "exceptional" ) }
        }
    };
    return _( names[index] );
}

std::optional<item_location> try_form_loc( Character &you, map *here,
        const tripoint_bub_ms &p, item &it )
{
    if( you.has_item( it ) ) {
        return form_loc_recursive( you, it );
    }
    if( here ) {
        map_cursor mc( here, p );
        if( mc.has_item( it ) ) {
            return form_loc_recursive( mc, it );
        }
        const optional_vpart_position vp = here->veh_at( p );
        if( vp ) {
            vehicle_cursor vc( vp->vehicle(), vp->part_index() );
            if( vc.has_item( it ) ) {
                return form_loc_recursive( vc, it );
            }
        }
    }
    return std::nullopt;
}

item_location form_loc( Character &you, map *here, const tripoint_bub_ms &p, item &it )
{
    // Pseudo tools (e.g. one invoked from a vehicle tool station) are virtual
    // instances that aren't stored in any inventory or on the map, so there is
    // no real location to form.  Return a dummy location without complaining.
    if( it.has_flag( flag_PSEUDO ) ) {
        return item_location( you, &it );
    }
    if( std::optional<item_location> loc = try_form_loc( you, here, p, it ) ) {
        return *loc;
    }
    debugmsg( "Couldn't find item %s to form item_location, forming dummy location to ensure minimum functionality",
              it.display_name() );
    return item_location( you, &it );
}


} // namespace ccb::internal::iuse_split
