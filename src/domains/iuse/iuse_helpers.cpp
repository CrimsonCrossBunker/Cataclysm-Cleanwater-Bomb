#include "domains/iuse/iuse_actor.h"


#include "domains/items/item_activation.h"
#include "domains/items/item_source.h"

#include "domains/iuse/iuse.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/translation.h"
#include <algorithm>
#include <array>

#include "domains/game/action.h"
#include "activities/activity_actor_definitions.h"
#include "domains/character/bionics.h"
#include "domains/character/character_action_guard.h"
#include "domains/crafting/charcoal_kiln.h"
#include "domains/crafting/smoking_rack.h"
#include "activities/repair_activity.h"
#include "domains/crafting/clothing_mod.h"
#include "domains/map/clzones.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/crafting.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/character/effect.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enums.h"
#include "domains/combat/explosion.h"
#include "domains/items/flag.h"
#include "domains/items/game_inventory.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/item_healing.h"
#include "domains/items/item_components.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_transformation.h"
#include "domains/items/itype.h"
#include "domains/systems/localized_comparator.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/creatures/monster.h"
#include "domains/character/mutation.h"
#include "domains/worldgen/overmap.h"
#include "domains/systems/overmapbuffer.h"
#include "activities/player_activity.h"
#include "domains/combat/projectile.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "domains/systems/sounds.h"
#include "domains/dialogue/talker.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/veh_appliance.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/combat/vfx_emit.h"
#include "domains/items/visitable.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"

#include "domains/iuse/iuse_internal.h"
#include "domains/systems/try_parse_integer.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/character/character.h"
#include "domains/map/map.h"
#include "domains/npc/npc.h"
#include "domains/vehicles/vehicle.h"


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
    int num_cured = ccb::sim::random::range( p.world(),  1, valid.size() );
    num_cured = std::min( 4, num_cured );
    for( int i = 0; i < num_cured && !valid.empty(); i++ ) {
        const trait_id id = random_entry_removed( p.world(),  valid );
        if( p.purifiable( id ) ) {
            ccb::domains::character::remove_mutation( p,  id );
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
    if( !here ) {
        return std::nullopt;
    }
    map_cursor mc( here, p );
    if( mc.has_item( it ) ) {
        return form_loc_recursive( mc, it );
    }
    const optional_vpart_position vp = here->veh_at( p );
    if( !vp ) {
        return std::nullopt;
    }
    vehicle &veh = vp->vehicle();
    vehicle_cursor vc( veh, vp->part_index() );
    if( vc.has_item( it ) ) {
        return form_loc_recursive( vc, it );
    }
    if( !veh.is_subtile() ) {
        return std::nullopt;
    }
    for( const int part_idx : veh.parts_at_world_tile( veh.part( vp->part_index() ).precalc[0] ) ) {
        if( part_idx == static_cast<int>( vp->part_index() ) ) {
            continue;
        }
        vehicle_cursor sub_vc( veh, part_idx );
        if( sub_vc.has_item( it ) ) {
            return form_loc_recursive( sub_vc, it );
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
