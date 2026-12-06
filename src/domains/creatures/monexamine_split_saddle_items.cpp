#include "domains/creatures/monexamine.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "activities/activity_actor_definitions.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/systems/debug.h"
#include "domains/character/player_session_state.h"
#include "domains/systems/enums.h"
#include "domains/items/flag.h"
#include "domains/items/game_inventory.h"
#include "domains/items/handle_liquid.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/iuse/iuse_actor.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/systems/output_text.h"
#include "domains/map/pathfinding.h"
#include "sim/prompts/inventory_prompt_port.h"
#include "domains/creatures/pet_slot.h"
#include "domains/map/point.h"
#include "domains/systems/rng.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"  // IWYU pragma: keep
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/game/world_ops.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "sim/prompts/prompt_port_registry.h"
#include "sim/world/world_runtime.h"
#include "domains/creatures/monexamine_split_internal.h"

static const efftype_id effect_bleed( "bleed" );
static const efftype_id effect_controlled( "controlled" );
static const efftype_id effect_monster_saddled( "monster_saddled" );
static const efftype_id effect_tied( "tied" );
static const flag_id json_flag_TACK( "TACK" );
static const pet_slot_id pet_slot_saddle( "saddle" );
static const pet_slot_id pet_slot_storage( "storage" );

namespace monexamine_detail
{
int choose_monexamine_menu( const char *source, const std::string &title,
                            const std::vector<menu_entry_spec> &entries,
                            const int default_selected )
{
    std::vector<ccb::sim::prompts::PromptMenuOption> options;
    options.reserve( entries.size() );
    for( size_t i = 0; i < entries.size(); ++i ) {
        const int effective_retval = ( entries[i].enabled && entries[i].retval == -1 )
                                     ? static_cast<int>( i )
                                     : entries[i].retval;
        options.emplace_back(
            effective_retval,
            std::to_string( effective_retval ),
            entries[i].label,
            entries[i].enabled,
            entries[i].hotkey );
    }
    ccb::sim::prompts::PromptMenuConfig cfg;
    cfg.text = title;
    cfg.initial_selected = default_selected;
    return ccb::sim::prompts::choose_gameplay_menu( source, cfg, options );
}

static item_location tack_loc( const ccb::sim::WorldRuntime *world )
{
    cata_assert( world != nullptr && world->primary_avatar() != nullptr );
    auto filter = []( const item & it ) {
        return it.has_flag( json_flag_TACK );
    };

    item_location selected;
    ccb::sim::prompts::inv_titled_filter_item_into( filter, world->u(), _( "Tack" ), -1, {},
            selected );
    return selected;
}

void attach_saddle_to( monster &z )
{
    if( z.has_effect( effect_monster_saddled ) ) {
        return;
    }
    item_location loc = tack_loc( z.world() );
    if( !loc ) {
        ccb::sim::messages::push( z.world(),  _( "Never mind." ) );
        return;
    }
    if( z.equip_pet_equipment( pet_slot_saddle, *loc.get_item() ) ) {
        loc.remove_item();
    }
}

void bandage_animal( monster &z )
{
    if( !z.has_effect( effect_bleed ) ) {
        return;
    }
    const ccb::sim::WorldRuntime *const rt = z.world();
    cata_assert( rt != nullptr && rt->primary_character() != nullptr );
    item_location wieldede_item = rt->player().get_wielded_item();
    if( !wieldede_item ) {
        ccb::sim::messages::push( z.world(),  _( "You need to wield something to stop the %s's bleeding." ),
                                  z.name() );
        return;
    }
    const use_function *usage = wieldede_item.get_item()->type->get_use( "heal" );
    if( usage == nullptr ) {
        //~ %1$s - item name, %2$s - animal name
        ccb::sim::messages::push( z.world(),  _( "This %1$s won't help you stop the %2$s's bleeding." ),
                 wieldede_item.get_item()->display_name(), z.name() );
        return;
    }
    const iuse_actor *actor = usage->get_actor_ptr();
    if( actor != nullptr && actor->healing_bleed_level() ) {
        z.remove_effect( effect_bleed );
        wieldede_item.remove_item();
        ccb::sim::messages::push( z.world(),  _( "You stop the %s's bleeding." ), z.name() );

    } else {
        //~ %1$s - item name, %2$s - animal name
        ccb::sim::messages::push( z.world(),  _( "This %1$s won't help you stop the %2$s's bleeding." ),
                 wieldede_item.get_item()->display_name(), z.name() );
    }
}

void remove_saddle_from( monster &z )
{
    if( !z.has_effect( effect_monster_saddled ) ) {
        return;
    }
    cata::value_ptr<item> removed = z.remove_pet_equipment( pet_slot_saddle );
    if( removed ) {
        const ccb::sim::WorldRuntime *const rt = z.world();
        cata_assert( rt != nullptr && rt->primary_character() != nullptr );
        rt->player().i_add( *removed );
    } else {
        ccb::sim::messages::push( z.world(),  m_bad, _( "Remove the saddle's attached equipment first." ) );
    }
}

void mount_pet( monster &z )
{
    const ccb::sim::WorldRuntime *const rt = z.world();
    cata_assert( rt != nullptr && rt->primary_character() != nullptr );
    ccb::domains::character::try_mount_creature( rt->player(), z );
}

void swap( monster &z )
{
    std::string pet_name = z.get_name();
    ccb::sim::WorldRuntime *const rt = z.world();
    cata_assert( rt != nullptr && rt->primary_character() != nullptr );
    Character &player_character = rt->player();
    player_character.mod_moves( -to_moves<int>( 1_seconds ) * 1.5 );

    ///\EFFECT_STR increases chance to successfully swap positions with your pet
    ///\EFFECT_DEX increases chance to successfully swap positions with your pet
    if( !ccb::sim::random::chance( player_character.world(),
                                   ( player_character.get_str() + player_character.get_dex() ) / 6 ) ) {
        bool t = z.has_effect( effect_tied );
        if( t ) {
            z.remove_effect( effect_tied );
        }

        ccb::domains::game::swap_critters( *rt, player_character, z );

        if( t ) {
            z.add_effect( effect_tied, 1_turns, true );
        }
        ccb::sim::messages::push( player_character.world(),  _( "You swap positions with your %s." ),
                                  pet_name );
    } else {
        ccb::sim::messages::push( player_character.world(),  _( "You fail to budge your %s!" ), pet_name );
    }
}

void push( monster &z )
{
    std::string pet_name = z.get_name();
    const ccb::sim::WorldRuntime *const rt = z.world();
    cata_assert( rt != nullptr && rt->primary_character() != nullptr );
    Character &player_character = rt->player();
    player_character.mod_moves( -to_moves<int>( 1_seconds ) * 0.3 );

    ///\EFFECT_STR increases chance to successfully push your pet
    if( ccb::sim::random::chance( player_character.world(),  player_character.get_str() ) ) {
        ccb::sim::messages::push( player_character.world(),  _( "You pushed the %s, but it resisted." ),
                                  pet_name );
        return;
    }

    // Attempt to double the vector between the player and monster
    const tripoint_rel_ms delta = z.pos_bub() - player_character.pos_bub();
    if( z.move_to( z.pos_bub() + delta.xy() ) ) {
        ccb::sim::messages::push( player_character.world(),  _( "You pushed the %s." ), pet_name );
    } else {
        ccb::sim::messages::push( player_character.world(),  _( "You pushed the %s, but it resisted." ),
                                  pet_name );
        return;
    }
}

void rename_pet( monster &z )
{
    if( const std::optional<std::string> unique_name =
            ccb::sim::prompts::prompt_gameplay_text_imgui(
                "monexamine::rename_pet", 55, z.unique_name, _( "Enter new pet name:" ) ) ) {
        z.unique_name = *unique_name;
    }
}

void attach_bag_to( monster &z )
{
    std::string pet_name = z.get_name();

    auto filter = []( const item & it ) {
        return it.is_armor() && ccb::domains::items::get_volume_capacity( it ) > 0_ml && !it.has_flag( flag_INTEGRATED );
    };

    const ccb::sim::WorldRuntime *const rt = z.world();
    cata_assert( rt != nullptr && rt->primary_avatar() != nullptr );
    Character &player_character = rt->u();
    item_location loc;
    ccb::sim::prompts::inv_titled_filter_item_into( filter, player_character, _( "Bag item" ), -1, {}, loc );

    if( !loc ) {
        ccb::sim::messages::push( player_character.world(),  _( "Never mind." ) );
        return;
    }

    item &it = *loc;
    if( it.weight() > z.weight_capacity() ) {
        ccb::sim::messages::push( player_character.world(),
                                  _( "The %1$s is too heavy for the %2$s to carry." ), it.tname(), pet_name );
        return;
    }
    if( !ccb::domains::items::is_container_empty( it ) ) {
        for( item *top_item : it.all_items_top() ) {
            item &i = *top_item;
            z.add_item( i );
            it.remove_item( i );
        }
    }
    if( !z.equip_pet_equipment( pet_slot_storage, it ) ) {
        return;
    }
    ccb::sim::messages::push( player_character.world(),  _( "You mount the %1$s on your %2$s." ),
                              it.display_name(), pet_name );
    player_character.i_rem( &it );
    // Update encumbrance in case we were wearing it
    ccb::domains::character::flag_encumbrance( player_character );
    player_character.mod_moves( -to_moves<int>( 2_seconds ) );
}

void dump_items( monster &z )
{
    std::string pet_name = z.get_name();
    const ccb::sim::WorldRuntime *const rt = z.world();
    cata_assert( rt != nullptr && rt->primary_character() != nullptr );
    Character &player_character = rt->player();
    map &here = target_map( z );
    for( item &it : z.inv ) {
        if( it.has_var( "DESTROY_ITEM_ON_MON_DEATH" ) ) {
            continue;
        }
        here.add_item_or_charges( player_character.pos_bub(), it );
    }
    z.inv.clear();
    ccb::sim::messages::push( player_character.world(),
                              _( "You dump the contents of the %s's bag on the ground." ), pet_name );
    player_character.mod_moves( -to_moves<int>( 2_seconds ) );
}

void remove_bag_from( monster &z )
{
    std::string pet_name = z.get_name();
    const std::optional<pet_slot_id> storage_slot = z.get_pet_storage_slot();
    if( storage_slot ) {
        if( !z.inv.empty() ) {
            dump_items( z );
        }
        const ccb::sim::WorldRuntime *const rt = z.world();
        cata_assert( rt != nullptr && rt->primary_character() != nullptr );
        Character &player_character = rt->player();
        cata::value_ptr<item> removed = z.remove_pet_equipment( *storage_slot );
        if( !removed ) {
            ccb::sim::messages::push( player_character.world(),  m_bad,
                                      _( "Remove dependent equipment first." ) );
            return;
        }
        target_map( z ).add_item_or_charges( player_character.pos_bub(), *removed );
        ccb::sim::messages::push( player_character.world(),  _( "You remove the %1$s from %2$s." ),
                                  removed->display_name(), pet_name );
        player_character.mod_moves( -to_moves<int>( 2_seconds ) );
    } else {
        ccb::sim::messages::push( z.world(),  m_bad, _( "Your %1$s doesn't have a bag!" ), pet_name );
    }
}

bool give_items_to( monster &z )
{
    std::string pet_name = z.get_name();
    item *storage_ptr = z.get_pet_storage();
    if( storage_ptr == nullptr ) {
        ccb::sim::messages::push( z.world(),  _( "There is no container on your %s to put things in!" ),
                                  pet_name );
        return true;
    }

    item &storage = *storage_ptr;
    units::mass max_weight = z.weight_capacity() - z.get_carried_weight();
    units::volume max_volume = ccb::domains::items::get_volume_capacity( storage ) - z.get_carried_volume();
    units::length max_length = ccb::domains::items::max_containable_length( storage );
    const ccb::sim::WorldRuntime *const rt = z.world();
    cata_assert( rt != nullptr && rt->primary_avatar() != nullptr );
    Character &player_character = rt->u();
    drop_locations items;
    ccb::sim::prompts::inv_multidrop_into( player_character, [&items]( const item_location & loc, const int qty ) { items.emplace_back( loc, qty ); } );
    drop_locations to_move;
    for( const drop_location &itq : items ) {
        const item &it = *itq.first;
        units::volume item_volume = it.volume() * itq.second;
        units::mass item_weight = it.weight() * itq.second;
        units::length item_length = it.length();
        if( max_weight < item_weight ) {
            ccb::sim::messages::push( player_character.world(),
                                      _( "The %1$s is too heavy for the %2$s to carry." ), it.tname(), pet_name );
            continue;
        } else if( max_volume < item_volume ) {
            ccb::sim::messages::push( player_character.world(),  _( "The %1$s is too big to fit in the %2$s." ),
                                      it.tname(), storage.tname() );
            continue;
        } else if( max_length < item_length ) {
            ccb::sim::messages::push( player_character.world(),
                                      _( "The %1$s is too long to fit in the %2$s." ), it.tname(), storage.tname() );
            continue;
        } else {
            max_weight -= item_weight;
            max_volume -= item_volume;
            to_move.insert( to_move.end(), itq );
        }
    }
    // Quit if there is nothing to add
    if( to_move.empty() ) {
        ccb::sim::messages::push( player_character.world(),  _( "Never mind." ) );
        return true;
    }
    z.add_effect( effect_controlled, 5_turns );
    player_character.drop( to_move, z.pos_bub(), true );
    // Print an appropriate message for the inserted item or items
    if( to_move.size() > 1 ) {
        ccb::sim::messages::push( player_character.world(),
                                  _( "You put %1$s items in the %2$s on your %3$s." ), to_move.size(), storage.tname(),
                                  pet_name );
    } else {
        item_location loc = to_move.front().first;
        item &it = *loc;
        //~ %1$s - item name, %2$s - storage item name, %3$s - pet name
        ccb::sim::messages::push( player_character.world(),
                                  _( "You put the %1$s in the %2$s on your %3$s." ), it.tname(), storage.tname(), pet_name );
    }
    // Return success if all items were inserted
    return to_move.size() == items.size();
}
} // namespace monexamine_detail
