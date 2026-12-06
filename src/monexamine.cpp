#include "monexamine.h"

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

#include "activity_actor_definitions.h"
#include "bodypart.h"
#include "calendar.h"
#include "cata_assert.h"
#include "cata_utility.h"
#include "character.h"
#include "coordinates.h"
#include "creature.h"
#include "debug.h"
#include "domains/character/player_session_state.h"
#include "enums.h"
#include "flag.h"
#include "game_inventory.h"
#include "handle_liquid.h"
#include "item.h"
#include "item_location.h"
#include "itype.h"
#include "iuse.h"
#include "iuse_actor.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "lua_platform_hooks.h"
#include "map.h"
#include "mapdata.h"
#include "messages.h"
#include "monster.h"
#include "mtype.h"
#include "output.h"
#include "pathfinding.h"
#include "sim/prompts/inventory_prompt_port.h"
#include "pet_slot.h"
#include "point.h"
#include "rng.h"
#include "string_formatter.h"
#include "talker.h"  // IWYU pragma: keep
#include "translations.h"
#include "type_id.h"
#include "units.h"
#include "value_ptr.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/game/world_ops.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "sim/prompts/prompt_port_registry.h"
#include "sim/world/world_runtime.h"

namespace
{
map &target_map( const Creature &who )
{
    cata_assert( who.world() != nullptr && who.world()->active_map_context() != nullptr );
    return who.world()->current_map();
}
} // namespace

static const efftype_id effect_bleed( "bleed" );
static const efftype_id effect_controlled( "controlled" );
static const efftype_id effect_harnessed( "harnessed" );
static const efftype_id effect_leashed( "leashed" );
static const efftype_id effect_led_by_leash( "led_by_leash" );
static const efftype_id effect_monster_saddled( "monster_saddled" );
static const efftype_id effect_paid( "paid" );
static const efftype_id effect_pet( "pet" );
static const efftype_id effect_ridden( "ridden" );
static const efftype_id effect_sheared( "sheared" );
static const efftype_id effect_tied( "tied" );


static const flag_id json_flag_MECH_BAT( "MECH_BAT" );
static const flag_id json_flag_TACK( "TACK" );
static const flag_id json_flag_TIE_UP( "TIE_UP" );

static const itype_id itype_cash_card( "cash_card" );
static const itype_id itype_id_military( "id_military" );

static const pet_slot_id pet_slot_armor( "armor" );
static const pet_slot_id pet_slot_saddle( "saddle" );
static const pet_slot_id pet_slot_storage( "storage" );

static const quality_id qual_CUT( "CUT" );
static const quality_id qual_SHEAR( "SHEAR" );


namespace
{

struct menu_entry_spec {
    int retval = -1;
    bool enabled = true;
    int hotkey = -1;
    std::string label;
};

int choose_monexamine_menu( const char *source, const std::string &title,
                            const std::vector<menu_entry_spec> &entries,
                            const int default_selected = 0 )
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

item_location tack_loc( const ccb::sim::WorldRuntime *world )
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

void dump_items( monster &z );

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

item_location pet_armor_loc( monster &z )
{
    auto filter = [z]( const item & it ) {
        return z.type->bodytype == ccb::domains::items::get_pet_armor_bodytype( it ) &&
               z.get_volume() >= ccb::domains::items::get_pet_armor_min_vol( it ) &&
               z.get_volume() <= ccb::domains::items::get_pet_armor_max_vol( it );
    };

    item_location selected;
    const ccb::sim::WorldRuntime *const rt = z.world();
    cata_assert( rt != nullptr && rt->primary_avatar() != nullptr );
    ccb::sim::prompts::inv_titled_filter_item_into( filter,
            rt->u(), _( "Pet armor" ), -1, {}, selected );
    return selected;
}

bool add_armor( monster &z )
{
    std::string pet_name = z.get_name();
    item_location loc = pet_armor_loc( z );

    if( !loc ) {
        ccb::sim::messages::push( z.world(),  _( "Never mind." ) );
        return true;
    }

    item &armor = *loc;
    units::mass max_weight = z.weight_capacity() - z.get_carried_weight();
    if( max_weight <= armor.weight() ) {
        ccb::sim::messages::push( z.world(),  pgettext( "pet armor",
                                  "Your %1$s is too heavy for your %2$s." ), armor.tname( 1 ),
                                  pet_name );
        return true;
    }

    if( !z.equip_pet_equipment( pet_slot_armor, armor ) ) {
        return true;
    }
    ccb::sim::messages::push( z.world(),  pgettext( "pet armor", "You put the %1$s on your %2$s." ),
                              armor.display_name(),
                              pet_name );
    loc.remove_item();
    // TODO: armoring a horse takes a lot longer than 2 seconds. This should be a long action.
    const ccb::sim::WorldRuntime *const rt = z.world();
    cata_assert( rt != nullptr && rt->primary_character() != nullptr );
    rt->player().mod_moves( -to_moves<int>( 2_seconds ) );
    return true;
}

void remove_harness( monster &z )
{
    z.remove_effect( effect_harnessed );
    ccb::sim::messages::push( z.world(),  m_info, _( "You unhitch %s from the vehicle." ),
                              z.get_name() );
}

void remove_armor( monster &z )
{
    std::string pet_name = z.get_name();
    if( z.armor_item ) {
        cata::value_ptr<item> removed = z.remove_pet_equipment( pet_slot_armor );
        target_map( z ).add_item_or_charges( z.pos_bub(), *removed );
        ccb::sim::messages::push( z.world(),  pgettext( "pet armor", "You remove the %1$s from %2$s." ),
                                  removed->display_name(),
                                  pet_name );
        // TODO: removing armor from a horse takes a lot longer than 2 seconds. This should be a long action.
        const ccb::sim::WorldRuntime *const rt = z.world();
        cata_assert( rt != nullptr && rt->primary_character() != nullptr );
        rt->player().mod_moves( -to_moves<int>( 2_seconds ) );
    } else {
        ccb::sim::messages::push( z.world(),  m_bad, _( "Your %1$s isn't wearing armor!" ), pet_name );
    }
}

void play_with( monster &z )
{
    std::string pet_name = z.get_name();
    const ccb::sim::WorldRuntime *const rt = z.world();
    cata_assert( rt != nullptr && rt->primary_character() != nullptr );
    Character &player_character = rt->player();
    const std::string &petstr = z.type->petfood.pet;
    player_character.assign_activity( play_with_pet_activity_actor( pet_name, petstr ) );
}

void cull( monster &z )
{
    const ccb::sim::WorldRuntime *const rt = z.world();
    cata_assert( rt != nullptr && rt->primary_character() != nullptr );
    Character &player_character = rt->player();
    if( !player_character.has_quality( qual_CUT ) ) {
        ccb::sim::messages::push( player_character.world(),  _( "You don't have a cutting tool." ) );
        return;
    }
    z.apply_damage( nullptr, bodypart_id( "torso" ), z.get_hp() );
}

void add_leash( monster &z )
{
    if( z.has_effect( effect_leashed ) ) {
        return;
    }
    const ccb::sim::WorldRuntime *const rt = z.world();
    cata_assert( rt != nullptr && rt->primary_character() != nullptr );
    Character &player_character = rt->player();
    std::vector<item_location> rope_inv = ccb::domains::character::cache_get_items_with(
            player_character,  json_flag_TIE_UP );
    if( rope_inv.empty() ) {
        return;
    }
    int i = 0;
    std::vector<menu_entry_spec> entries;
    entries.push_back( { i++, true, -1, _( "Cancel" ) } );
    for( const item_location &iter : rope_inv ) {
        entries.push_back( { i++, true, -1, string_format( _( "Use %s" ), iter->tname() ) } );
    }
    const int index = choose_monexamine_menu(
                          "monexamine::add_leash",
                          string_format( _( "Select an item to leash your %s with." ), z.get_name() ),
                          entries,
                          1 );
    if( index == 0 || index == ccb::sim::prompts::PROMPT_CANCEL || index < 0 ||
        index > static_cast<int>( rope_inv.size() ) ) {
        return;
    }
    item_location rope_item = rope_inv[index - 1];
    z.tied_item = cata::make_value<item>( *rope_item );
    rope_item.remove_item();
    z.add_effect( effect_leashed, 1_turns, true );
    ccb::sim::messages::push( player_character.world(),  _( "You add a leash to your %s." ),
                              z.get_name() );
}

void remove_leash( monster &z )
{
    if( !z.has_effect( effect_leashed ) ) {
        return;
    }
    z.remove_effect( effect_led_by_leash );
    z.remove_effect( effect_leashed );
    if( z.tied_item ) {
        const ccb::sim::WorldRuntime *const rt = z.world();
        cata_assert( rt != nullptr && rt->primary_character() != nullptr );
        rt->player().i_add( *z.tied_item );
        z.tied_item.reset();
    }
    ccb::sim::messages::push( z.world(),  _( "You remove the leash from your %s." ), z.get_name() );
}

void tie_pet( monster &z )
{
    if( z.has_effect( effect_tied ) ) {
        return;
    }
    z.add_effect( effect_tied, 1_turns, true );
    ccb::sim::messages::push( z.world(),  _( "You tie your %s." ), z.get_name() );
}

void untie_pet( monster &z )
{
    if( !z.has_effect( effect_tied ) ) {
        return;
    }
    z.remove_effect( effect_tied );
    if( !z.has_effect( effect_leashed ) && z.tied_item ) {
        // Restore a leash only when there is an actual rope to represent it.
        z.add_effect( effect_leashed, 1_turns, true );
    }
    ccb::sim::messages::push( z.world(),  _( "You untie your %s." ), z.get_name() );
}

void start_leading( monster &z )
{
    if( z.has_effect( effect_led_by_leash ) ) {
        return;
    }
    if( z.has_effect( effect_tied ) ) {
        untie_pet( z );
    }
    z.add_effect( effect_led_by_leash, 1_turns, true );
    z.unset_dest();
    ccb::sim::messages::push( z.world(),  _( "You take hold of the %s's leash to make it follow you." ),
                              z.get_name() );
}

void stop_leading( monster &z )
{
    if( !z.has_effect( effect_led_by_leash ) ) {
        return;
    }
    z.remove_effect( effect_led_by_leash );
    // The pet may or may not stop following so don't print that here
    ccb::sim::messages::push( z.world(),  _( "You release the %s's leash." ), z.get_name() );
}

/*
 * Manages the milking and milking cool down of monsters.
 * Milked item uses starting_ammo, where ammo type is the milked item
 * and amount the times per day you can milk the monster.
 */
void milk_source( monster &source_mon )
{
    map &here = target_map( source_mon );

    itype_id milked_item = source_mon.type->starting_ammo.begin()->first;
    auto milkable_ammo = source_mon.ammo.find( milked_item );
    if( milkable_ammo == source_mon.ammo.end() ) {
        debugmsg( "The %s has no milkable %s.", source_mon.get_name(), milked_item.str() );
        return;
    }

    else if( milkable_ammo->second > 0 ) {
        // This could be expanded upon by taking species and actor skills into consideration.
        const int moves_per_unit = to_moves<int>( time_duration::from_minutes( 1.0 / 2 ) );
        int moves = milkable_ammo->second * moves_per_unit;
        tripoint_abs_ms coords;
        const ccb::sim::WorldRuntime *const rt = source_mon.world();
        cata_assert( rt != nullptr && rt->primary_character() != nullptr );
        Character &player_character = rt->player();
        coords = source_mon.pos_abs();
        // pin the cow in place if it isn't already
        bool temp_tie = !source_mon.has_effect( effect_tied );

        item milk( milked_item, calendar::now( source_mon.world() ), milkable_ammo->second );
        liquid_dest_opt liquid_target = liquid_handler::select_liquid_target( player_character, milk, 1 );

        if( liquid_target.dest_opt == LD_NULL ) {
            return;
        }

        units::volume target_volume;

        switch( liquid_target.dest_opt ) {
            case LD_ITEM:
                target_volume = ccb::domains::items::max_containable_volume( *(liquid_target.item_loc.get_item()) ) -
                                ccb::domains::items::get_contents_volume( *(liquid_target.item_loc.get_item()) );

                if( target_volume < milk.volume() ) {
                    const item single_unit( milked_item, calendar::now( source_mon.world() ), 1 );
                    int target_units = target_volume / single_unit.volume();
                    moves = target_units * moves_per_unit;
                }
                break;

            case LD_KEG:
                target_volume = here.furn( liquid_target.pos ).obj().keg_capacity;

                if( target_volume < milk.volume() ) {
                    const item single_unit( milked_item, calendar::now( source_mon.world() ), 1 );
                    int target_units = target_volume / single_unit.volume();
                    moves = target_units * moves_per_unit;
                }
                break;

            // None of these should happen
            case LD_NULL:
            case LD_CONSUME:
            case LD_GROUND:
            case LD_VEH:
                break;
        }

        if( temp_tie ) {
            source_mon.add_effect( effect_tied, 1_turns, true );
        }
        player_character.assign_activity( milk_activity_actor( moves, moves_per_unit, coords, liquid_target,
                temp_tie ) );

        ccb::sim::messages::push( player_character.world(),  _( "You milk the %s." ),
                                  source_mon.get_name() );
    } else {
        ccb::sim::messages::push( source_mon.world(),  _( "The %s has no more milk." ),
                                  source_mon.get_name() );
    }
}

void shear_animal( monster &z )
{
    const ccb::sim::WorldRuntime *const rt = z.world();
    cata_assert( rt != nullptr && rt->primary_character() != nullptr );
    Character &guy = rt->player();
    if( !guy.has_quality( qual_SHEAR ) ) {
        ccb::sim::messages::push( guy.world(),  _( "You don't have a shearing tool." ) );
    }

    // was monster already tied before shearing
    const bool monster_tied = z.has_effect( effect_tied );

    // tie the critter so it doesn't move while being sheared
    if( !monster_tied ) {
        z.add_effect( effect_tied, 1_turns, true );
    }

    guy.assign_activity( shearing_activity_actor( z.pos_bub(), !monster_tied ) );
}

void remove_battery( monster &z )
{
    const ccb::sim::WorldRuntime *const rt = z.world();
    cata_assert( rt != nullptr && rt->primary_character() != nullptr );
    target_map( z ).add_item_or_charges( rt->player().pos_bub(), *z.battery_item );
    z.battery_item.reset();
}

void insert_battery( monster &z )
{
    if( z.battery_item ) {
        // already has a battery, shouldn't be called with one, but just in case.
        return;
    }
    const ccb::sim::WorldRuntime *const rt = z.world();
    cata_assert( rt != nullptr && rt->primary_character() != nullptr );
    Character &player_character = rt->player();
    std::vector<item_location> bat_inv = ccb::domains::character::cache_get_items_with(
            player_character,  json_flag_MECH_BAT );
    if( bat_inv.empty() ) {
        return;
    }
    int i = 0;
    std::vector<menu_entry_spec> entries;
    entries.push_back( { i++, true, -1, _( "Cancel" ) } );
    for( const item_location &iter : bat_inv ) {
        entries.push_back( { i++, true, -1, string_format( _( "Use %s" ), iter->tname() ) } );
    }
    const int index = choose_monexamine_menu(
                          "monexamine::insert_battery",
                          string_format( _( "Select an battery to insert into your %s." ), z.get_name() ),
                          entries,
                          1 );
    if( index == 0 || index == ccb::sim::prompts::PROMPT_CANCEL || index < 0 ||
        index > static_cast<int>( bat_inv.size() ) ) {
        return;
    }
    item_location &bat_item = bat_inv[index - 1];
    z.battery_item = cata::make_value<item>( *bat_item );
    bat_item.remove_item();
}

} // namespace

bool Character::can_mount( const monster &critter ) const
{
    auto route = ccb::domains::maps::route( target_map( *this ), *this,
                                            pathfinding_target::point( critter.pos_bub() ) );
    if( route.empty() ) {
        return false;
    }
    return critter.has_flag( mon_flag_PET_MOUNTABLE ) && critter.friendly == -1 &&
           !critter.has_effect( effect_controlled ) && !critter.has_effect( effect_ridden ) &&
           critter.get_size() >= ( get_size() + 1 ) &&
           get_weight() <= critter.get_weight() * critter.get_mountable_weight_ratio();
}

namespace
{

enum class pet_menu_choice : int {
    swap_pos = 0,
    push_monster,
    lead,
    stop_lead,
    rename,
    manage_equipment,
    transfer_items,
    attach_bag,
    remove_bag,
    drop_all,
    give_items,
    mon_armor_add,
    mon_harness_remove,
    mon_armor_remove,
    leash,
    unleash,
    play_with_pet,
    cull_pet,
    milk,
    shear,
    pay,
    attach_saddle,
    remove_saddle,
    mount,
    tie,
    untie,
    remove_bat,
    insert_bat,
    check_bat,
    attack,
    talk_to,
    stop_bleeding
};

void append_pet_core_and_care_entries( monster &z, Character &player_character,
                                       const std::string &pet_name,
                                       std::vector<menu_entry_spec> &entries )
{
    const auto add_entry = [&]( const pet_menu_choice retval, const bool enabled, const int key,
    const std::string & label ) {
        entries.push_back( { static_cast<int>( retval ), enabled, key, label } );
    };

    add_entry( pet_menu_choice::swap_pos, true, 's', _( "Swap positions" ) );
    add_entry( pet_menu_choice::push_monster, true, 'p', string_format( _( "Push the %s" ),
               pet_name ) );
    if( z.has_effect( effect_leashed ) ) {
        if( z.has_effect( effect_led_by_leash ) ) {
            add_entry( pet_menu_choice::stop_lead, true, 'l',
                       string_format( _( "Stop leading the %s" ), pet_name ) );
        } else {
            add_entry( pet_menu_choice::lead, true, 'l',
                       string_format( _( "Lead the %s by the leash" ), pet_name ) );
        }
    }
    add_entry( pet_menu_choice::rename, true, 'e', _( "Rename" ) );
    if( !z.has_flag( mon_flag_RIDEABLE_MECH ) ) {
        add_entry( pet_menu_choice::manage_equipment, true, 'E', _( "Manage animal equipment" ) );
        add_entry( pet_menu_choice::transfer_items, z.get_pet_storage() != nullptr, 'I',
                   z.get_pet_storage() != nullptr ? _( "Transfer items" ) :
                   _( "Transfer items (equip storage first)" ) );
    }
    add_entry( pet_menu_choice::attack, true, 'A', _( "Attack" ) );
    if( z.has_effect( effect_harnessed ) ) {
        add_entry( pet_menu_choice::mon_harness_remove, true, 'H',
                   string_format( _( "Remove the vehicle harness from the %s" ), pet_name ) );
    }
    if( z.has_effect( effect_tied ) ) {
        add_entry( pet_menu_choice::untie, true, 't', _( "Untie" ) );
    }
    if( z.has_effect( effect_leashed ) && !z.has_effect( effect_tied ) ) {
        add_entry( pet_menu_choice::tie, true, 't', _( "Tie" ) );
        add_entry( pet_menu_choice::unleash, true, 'L',
                   string_format( _( "Remove the leash from the %s" ), pet_name ) );
    }
    if( !z.has_effect( effect_leashed ) && !z.has_flag( mon_flag_RIDEABLE_MECH ) ) {
        if( player_character.cache_has_item_with( json_flag_TIE_UP ) ) {
            add_entry( pet_menu_choice::leash, true, 't',
                       string_format( _( "Attach a leash to the %s" ), pet_name ) );
        } else {
            add_entry( pet_menu_choice::leash, false, 't',
                       string_format( _( "You need any type of rope to leash the %s" ), pet_name ) );
        }
    }

    if( z.has_flag( mon_flag_CANPLAY ) ) {
        add_entry( pet_menu_choice::play_with_pet, true, 'y',
                   string_format( _( "Play with the %s" ), pet_name ) );
    }
    if( z.has_flag( mon_flag_CAN_BE_CULLED ) ) {
        add_entry( pet_menu_choice::cull_pet, true, 'k',
                   string_format( _( "Cull the %s" ), pet_name ) );
    }
    if( z.has_flag( mon_flag_MILKABLE ) ) {
        add_entry( pet_menu_choice::milk, true, 'm',
                   string_format( _( "Milk the %s" ), pet_name ) );
    }
    if( z.shearable() ) {
        bool available = true;
        if( season_of_year( z.world(), calendar::now( z.world() ) ) == WINTER ) {
            add_entry( pet_menu_choice::shear, false, 'S',
                       _( "This animal would freeze if you shear it during the winter." ) );
            available = false;
        } else if( z.has_effect( effect_sheared ) ) {
            add_entry( pet_menu_choice::shear, false, 'S',
                       _( "This animal is not ready to be sheared again yet." ) );
            available = false;
        }
        if( available ) {
            if( player_character.has_quality( qual_SHEAR, 1 ) ) {
                add_entry( pet_menu_choice::shear, true, 'S',
                           string_format( _( "Shear the %s." ), pet_name ) );
            } else {
                add_entry( pet_menu_choice::shear, false, 'S',
                           _( "You cannot shear this animal without a shearing tool." ) );
            }
        }
    }
    if( z.has_flag( mon_flag_PAY_BOT ) ) {
        add_entry( pet_menu_choice::pay, true, 'f',
                   string_format( _( "Manage your friendship with the %s" ), pet_name ) );
    }
    if( !z.type->chat_topics.empty() ) {
        add_entry( pet_menu_choice::talk_to, true, 'c',
                   string_format( _( "Talk to the %s" ), pet_name ) );
    }
    if( z.has_effect( effect_bleed ) ) {
        add_entry( pet_menu_choice::stop_bleeding, true, 'B',
                   string_format( _( "Treat the %s's bleeding" ), pet_name ) );
    }
}

void append_pet_mount_and_mech_entries( monster &z, Character &player_character,
                                        const std::string &pet_name,
                                        std::vector<menu_entry_spec> &entries )
{
    const auto add_entry = [&]( const pet_menu_choice retval, const bool enabled, const int key,
    const std::string & label ) {
        entries.push_back( { static_cast<int>( retval ), enabled, key, label } );
    };

    if( !z.has_flag( mon_flag_RIDEABLE_MECH ) ) {
        if( z.has_flag( mon_flag_PET_MOUNTABLE ) && player_character.can_mount( z ) ) {
            add_entry( pet_menu_choice::mount, true, 'r',
                       string_format( _( "Mount the %s" ), pet_name ) );
        } else if( !z.has_flag( mon_flag_PET_MOUNTABLE ) ) {
            add_entry( pet_menu_choice::mount, false, 'r',
                       string_format( _( "The %s cannot be mounted" ), pet_name ) );
        } else if( z.get_size() <= player_character.get_size() ) {
            add_entry( pet_menu_choice::mount, false, 'r',
                       string_format( _( "The %s is too small to carry your weight" ), pet_name ) );
        } else if( player_character.get_weight() >= z.get_weight() * z.get_mountable_weight_ratio() ) {
            add_entry( pet_menu_choice::mount, false, 'r',
                       string_format( _( "You are too heavy to mount the %s" ), pet_name ) );
        }
        return;
    }

    const itype &type = *item::find_type( z.type->mech_battery );
    int max_charge = type.magazine->capacity;
    float charge_percent;
    if( z.battery_item ) {
        charge_percent = static_cast<float>( z.battery_item->ammo_remaining( ) ) / max_charge * 100;
    } else {
        charge_percent = 0.0;
    }
    add_entry( pet_menu_choice::check_bat, false, 'c',
               string_format( _( "%s battery level is %d%%" ), z.get_name(),
                              static_cast<int>( charge_percent ) ) );
    if( !player_character.get_wielded_item() && z.battery_item ) {
        add_entry( pet_menu_choice::mount, true, 'r', _( "Climb into the mech and take control" ) );
    } else if( player_character.get_wielded_item() ) {
        add_entry( pet_menu_choice::mount, false, 'r',
                   _( "You cannot pilot the mech whilst wielding something" ) );
    } else if( !z.battery_item ) {
        add_entry( pet_menu_choice::mount, false, 'r',
                   _( "This mech has a dead battery and won't turn on" ) );
    }
    if( z.battery_item ) {
        add_entry( pet_menu_choice::remove_bat, true, 'x', _( "Remove the mech's battery pack" ) );
    } else if( player_character.has_amount( z.type->mech_battery, 1 ) ) {
        add_entry( pet_menu_choice::insert_bat, true, 'x', _( "Insert a new battery pack" ) );
    } else {
        add_entry( pet_menu_choice::insert_bat, false, 'x',
                   string_format( _( "You need a %s to power this mech" ), type.nname( 1 ) ) );
    }
}

void notify_pet_menu_entry( const cata::lua_platform::native_callback_arguments &menu_payload,
                            const std::string &entry )
{
    cata::lua_platform::native_callback_arguments payload = menu_payload;
    payload.push_back( { "entry", entry } );
    cata::lua_platform::dispatch_native_hook(
        "on_monster_examine_menu_entry", payload );
}

bool try_handle_pet_equipment_or_movement_choice(
    monster &z, int choice, const cata::lua_platform::native_callback_arguments &menu_payload,
    bool &out_result, std::string &selected_entry )
{
    out_result = true;
    switch( static_cast<pet_menu_choice>( choice ) ) {
        case pet_menu_choice::swap_pos:
            selected_entry = "swap_pos";
            swap( z );
            return true;
        case pet_menu_choice::push_monster:
            selected_entry = "push_monster";
            push( z );
            return true;
        case pet_menu_choice::lead:
            selected_entry = "lead";
            start_leading( z );
            return true;
        case pet_menu_choice::stop_lead:
            selected_entry = "stop_lead";
            stop_leading( z );
            return true;
        case pet_menu_choice::rename:
            selected_entry = "rename";
            rename_pet( z );
            return true;
        case pet_menu_choice::manage_equipment:
            selected_entry = "manage_equipment";
            ccb::sim::prompts::show_pet_equipment( z );
            return true;
        case pet_menu_choice::transfer_items:
            selected_entry = "transfer_items";
            ccb::sim::prompts::show_pet_transfer( z );
            return true;
        case pet_menu_choice::attach_bag:
            selected_entry = "attach_bag";
            attach_bag_to( z );
            return true;
        case pet_menu_choice::remove_bag:
            selected_entry = "remove_bag";
            remove_bag_from( z );
            return true;
        case pet_menu_choice::drop_all:
            selected_entry = "drop_all";
            dump_items( z );
            return true;
        case pet_menu_choice::give_items: {
            out_result = give_items_to( z );
            notify_pet_menu_entry( menu_payload, "give_items" );
            return true;
        }
        case pet_menu_choice::mon_armor_add: {
            out_result = add_armor( z );
            notify_pet_menu_entry( menu_payload, "mon_armor_add" );
            return true;
        }
        case pet_menu_choice::mon_harness_remove:
            selected_entry = "mon_harness_remove";
            remove_harness( z );
            return true;
        case pet_menu_choice::mon_armor_remove:
            selected_entry = "mon_armor_remove";
            remove_armor( z );
            return true;
        case pet_menu_choice::attach_saddle:
            selected_entry = "attach_saddle";
            attach_saddle_to( z );
            return true;
        case pet_menu_choice::remove_saddle:
            selected_entry = "remove_saddle";
            remove_saddle_from( z );
            return true;
        default:
            return false;
    }
}

void handle_pet_care_or_combat_choice(
    monster &z, int choice, const std::string &pet_name,
    const std::map<int, std::string> &script_entry_ids,
    const cata::lua_platform::native_callback_arguments &menu_payload,
    std::string &selected_entry )
{
    switch( static_cast<pet_menu_choice>( choice ) ) {
        case pet_menu_choice::play_with_pet:
            if( ccb::sim::prompts::confirm_gameplay_yn(
                    "monexamine::play_with_pet",
                    string_format( _( "Spend a few minutes to play with your %s?" ), pet_name ) ) ) {
                selected_entry = "play_with_pet";
                play_with( z );
            }
            break;
        case pet_menu_choice::cull_pet:
            if( ccb::sim::prompts::confirm_gameplay_yn(
                    "monexamine::cull_pet",
                    string_format( _( "Really slaughter your %s?" ), pet_name ) ) ) {
                notify_pet_menu_entry( menu_payload, "cull_pet" );
                cull( z );
            }
            break;
        case pet_menu_choice::leash:
            selected_entry = "leash";
            add_leash( z );
            break;
        case pet_menu_choice::unleash:
            selected_entry = "unleash";
            remove_leash( z );
            break;
        case pet_menu_choice::tie:
            selected_entry = "tie";
            tie_pet( z );
            break;
        case pet_menu_choice::untie:
            selected_entry = "untie";
            untie_pet( z );
            break;
        case pet_menu_choice::mount:
            selected_entry = "mount";
            mount_pet( z );
            break;
        case pet_menu_choice::milk:
            selected_entry = "milk";
            milk_source( z );
            break;
        case pet_menu_choice::shear:
            selected_entry = "shear";
            shear_animal( z );
            break;
        case pet_menu_choice::pay:
            selected_entry = "pay";
            monexamine::pay_bot( z );
            break;
        case pet_menu_choice::remove_bat:
            selected_entry = "remove_bat";
            remove_battery( z );
            break;
        case pet_menu_choice::insert_bat:
            selected_entry = "insert_bat";
            insert_battery( z );
            break;
        case pet_menu_choice::check_bat:
            selected_entry = "check_bat";
            break;
        case pet_menu_choice::attack:
            if( ccb::sim::prompts::confirm_gameplay_yn(
                    "monexamine::pet_attack",
                    _( "You may be attacked!  Proceed?" ) ) ) {
                notify_pet_menu_entry( menu_payload, "attack" );
                const ccb::sim::WorldRuntime *const rt = z.world();
                cata_assert( rt != nullptr && rt->primary_character() != nullptr );
                rt->player().melee_attack( z, true );
            }
            break;
        case pet_menu_choice::talk_to:
            selected_entry = "talk_to";
            {
                const ccb::sim::WorldRuntime *const rt = z.world();
                cata_assert( rt != nullptr && rt->primary_avatar() != nullptr );
                ccb::domains::character::talk_to( rt->u(), talker::create( z ) );
            }
            break;
        case pet_menu_choice::stop_bleeding:
            selected_entry = "stop_bleeding";
            bandage_animal( z );
            break;
        default: {
            const auto script_entry = script_entry_ids.find( choice );
            if( script_entry != script_entry_ids.end() ) {
                selected_entry = script_entry->second;
            }
            break;
        }
    }
}

} // namespace

bool monexamine::pet_menu( monster &z )
{
    std::vector<menu_entry_spec> entries;
    std::string pet_name = z.get_name();

    std::string menu_text = string_format( _( "What to do with your %s?" ), pet_name );
    if( z.has_flag( mon_flag_EATS ) ) {
        menu_text = string_format( _( "What to do with your %s?\n" ), pet_name );
    }
    const ccb::sim::WorldRuntime *const rt = z.world();
    cata_assert( rt != nullptr && rt->primary_character() != nullptr );
    Character &player_character = rt->player();
    append_pet_core_and_care_entries( z, player_character, pet_name, entries );
    append_pet_mount_and_mech_entries( z, player_character, pet_name, entries );

    const cata::lua_platform::native_callback_arguments menu_payload = {
        {
            "character",
            static_cast<const Character *>( &player_character )
        },
        { "monster", static_cast<const Creature *>( &z ) },
        {
            "monster_type", cata::lua_platform::native_callback_id {
                "monster", z.type->id.str()
            }
        }
    };
    std::vector<cata::lua_platform::native_menu_entry> script_entries =
        cata::lua_platform::collect_native_hook_menu_entries(
            "on_monster_get_examine_menu_entries", menu_payload );

    std::map<int, std::string> script_entry_ids;
    std::set<std::string> seen_script_entry_ids;
    int next_script_choice = static_cast<int>( pet_menu_choice::stop_bleeding ) + 1;
    for( const cata::lua_platform::native_menu_entry &entry : script_entries ) {
        if( !seen_script_entry_ids.insert( entry.id ).second ) {
            continue;
        }
        script_entry_ids.emplace( next_script_choice, entry.id );
        entries.push_back( { next_script_choice, entry.enabled, -1, entry.label } );
        ++next_script_choice;
    }

    int choice = choose_monexamine_menu( "monexamine::pet_menu", menu_text, entries );
    std::string selected_entry;
    bool result = true;
    if( !try_handle_pet_equipment_or_movement_choice(
            z, choice, menu_payload, result, selected_entry ) ) {
        handle_pet_care_or_combat_choice(
            z, choice, pet_name, script_entry_ids, menu_payload, selected_entry );
    }
    if( !selected_entry.empty() ) {
        notify_pet_menu_entry( menu_payload, selected_entry );
    }
    return result;
}

bool monexamine::mech_hack( monster &z )
{
    const ccb::sim::WorldRuntime *const rt = z.world();
    cata_assert( rt != nullptr && rt->primary_character() != nullptr );
    Character &player_character = rt->player();
    itype_id card_type = itype_id_military;
    if( player_character.has_amount( card_type, 1 ) ) {
        if( ccb::sim::prompts::confirm_gameplay_yn(
                "monexamine::mech_hack",
                _( "Swipe your ID card into the mech's security port?" ) ) ) {
            player_character.mod_moves( -100 );
            z.make_pet( player_character );
            ccb::sim::messages::push( player_character.world(),  m_good,
                                      _( "The %s whirs into life and opens its restraints to accept a pilot." ),
                                      z.get_name() );
            player_character.use_amount( card_type, 1 );
            return true;
        }
    } else {
        ccb::sim::messages::push( player_character.world(),  m_info,
                                  _( "You do not have the required ID card to activate this mech." ) );
    }
    return false;
}

static int prompt_for_amount( const char *const msg, const int max )
{
    if( const std::optional<int> val = ccb::sim::prompts::prompt_gameplay_int(
            "monexamine::prompt_for_amount", string_format( msg, max ), max ) ) {
        return clamp( *val, 0, max );
    }
    return 0;
}

bool monexamine::pay_bot( monster &z )
{
    const ccb::sim::WorldRuntime *const rt = z.world();
    cata_assert( rt != nullptr && rt->primary_character() != nullptr );
    Character &player_character = rt->player();
    time_duration friend_time = z.get_effect_dur( effect_pet );
    const int charge_count = player_character.charges_of( itype_cash_card );

    int amount = 0;
    const std::string menu_text = string_format(
                                      _( "Welcome to the %s Friendship Interface.  What would you like to do?\n"
                                         "Your current friendship will last: %s" ), z.get_name(), to_string( rt, friend_time ) );
    std::vector<menu_entry_spec> entries;
    if( charge_count > 0 ) {
        entries.push_back( { 1, true, 'b', _( "Get more friendship.  10 cents/min" ) } );
    } else {
        entries.push_back( {
            2, true, 'q',
            _( "Sadly you're not currently able to extend your friendship.  - Quit menu" )
        } );
    }
    const int bot_ret = choose_monexamine_menu( "monexamine::pay_bot", menu_text, entries );
    switch( bot_ret ) {
        case 1:
            amount = prompt_for_amount(
                         n_gettext( "How much friendship do you get?  Max: %d minute.  (0 to cancel)",
                                    "How much friendship do you get?  Max: %d minutes.", charge_count / 10 ), charge_count / 10 );
            if( amount > 0 ) {
                time_duration time_bought = time_duration::from_minutes( amount );
                player_character.use_charges( itype_cash_card, amount * 10 );
                z.add_effect( effect_pet, time_bought );
                z.add_effect( effect_paid, time_bought, true );
                z.friendly = -1;
                const std::string msg = string_format(
                    _( "Your friendship grows stronger!\n This %s will follow you for %s." ),
                    z.get_name(), to_string( rt, z.get_effect_dur( effect_pet ) ) );
                if( ccb::sim::prompts::notify_gameplay_popup( "monexamine::pay_bot", msg ) ) {
                    ccb::sim::messages::push( player_character.world(),  m_info, "%s", msg );
                }
                return true;
            }
            break;
        case 2:
            break;
    }

    return false;
}

bool monexamine::mfriend_menu( monster &z )
{
    enum choices {
        swap_pos = 0,
        push_monster,
        rename,
        attack,
        talk_to,
        stop_bleeding
    };

    const std::string pet_name = z.get_name();

    std::string menu_text = string_format( _( "What to do with your %s?" ), pet_name );
    if( z.has_flag( mon_flag_EATS ) ) {
        menu_text = string_format( _( "What to do with your %s?\n" ), pet_name );
    }
    std::vector<menu_entry_spec> entries = {
        { swap_pos, true, 's', _( "Swap positions" ) },
        { push_monster, true, 'p', string_format( _( "Push %s" ), pet_name ) },
        { rename, true, 'e', _( "Rename" ) },
        { attack, true, 'a', _( "Attack" ) }
    };
    if( !z.type->chat_topics.empty() ) {
        entries.push_back( { talk_to, true, 'c', string_format( _( "Talk to %s" ), pet_name ) } );
    }
    const int choice = choose_monexamine_menu( "monexamine::mfriend_menu", menu_text, entries );

    switch( choice ) {
        case swap_pos:
            swap( z );
            break;
        case push_monster:
            push( z );
            break;
        case rename:
            rename_pet( z );
            break;
        case attack:
            if( ccb::sim::prompts::confirm_gameplay_yn(
                    "monexamine::mfriend_attack",
                    _( "You may be attacked!  Proceed?" ) ) ) {
                const ccb::sim::WorldRuntime *const rt = z.world();
                cata_assert( rt != nullptr && rt->primary_character() != nullptr );
                rt->player().melee_attack( z, true );
            }
            break;
        case talk_to:
            {
                const ccb::sim::WorldRuntime *const rt = z.world();
                cata_assert( rt != nullptr && rt->primary_avatar() != nullptr );
                ccb::domains::character::talk_to( rt->u(), talker::create( z ) );
            }
            break;
        case stop_bleeding:
            bandage_animal( z );
            break;
        default:
            break;
    }

    return true;
}
