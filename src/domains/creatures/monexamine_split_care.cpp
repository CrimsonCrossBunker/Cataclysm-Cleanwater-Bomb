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
#include "sim/world/choice_session.h"
#include "protocol/command.h"
#include "sim/world/world_runtime.h"
#include "domains/creatures/monexamine_split_internal.h"

static const efftype_id effect_harnessed( "harnessed" );
static const efftype_id effect_leashed( "leashed" );
static const efftype_id effect_led_by_leash( "led_by_leash" );
static const efftype_id effect_tied( "tied" );
static const flag_id json_flag_MECH_BAT( "MECH_BAT" );
static const flag_id json_flag_TIE_UP( "TIE_UP" );
static const pet_slot_id pet_slot_armor( "armor" );
static const quality_id qual_CUT( "CUT" );
static const quality_id qual_SHEAR( "SHEAR" );

namespace monexamine_detail
{
static item_location pet_armor_loc( monster &z )
{
    auto filter = [z]( const item & it ) {
        return z.type->bodytype == ccb::domains::items::get_pet_armor_bodytype( it ) &&
               z.get_volume() >= ccb::domains::items::get_pet_armor_min_vol( it ) &&
               z.get_volume() <= ccb::domains::items::get_pet_armor_max_vol( it );
    };

    ccb::sim::WorldRuntime *const rt = z.world();
    cata_assert( rt != nullptr && rt->primary_avatar() != nullptr );
    return pick_character_item_loc( rt, rt->u(), "monexamine::pet_armor", _( "Pet armor" ), filter );
}

bool add_armor( monster &z )
{
    std::string pet_name = z.get_name();
    item_location loc = pet_armor_loc( z );

    if( !loc ) {
        if( !is_choice_pending( z.world() ) ) {
            ccb::sim::messages::push( z.world(),  _( "Never mind." ) );
        }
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
                          z.world(),
                          "monexamine::add_leash",
                          string_format( _( "Select an item to leash your %s with." ), z.get_name() ),
                          entries,
                          1 );
    if( index <= 0 || index > static_cast<int>( rope_inv.size() ) ) {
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
                          z.world(),
                          "monexamine::insert_battery",
                          string_format( _( "Select an battery to insert into your %s." ), z.get_name() ),
                          entries,
                          1 );
    if( index <= 0 || index > static_cast<int>( bat_inv.size() ) ) {
        return;
    }
    item_location &bat_item = bat_inv[index - 1];
    z.battery_item = cata::make_value<item>( *bat_item );
    bat_item.remove_item();
}
} // namespace monexamine_detail
