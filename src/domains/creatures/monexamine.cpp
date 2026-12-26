#include "domains/creatures/monexamine.h"

#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "activities/p2_pet_transfer.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/creatures/creature.h"
#include "domains/systems/debug.h"
#include "domains/character/player_session_state.h"
#include "domains/systems/enums.h"
#include "domains/items/game_inventory.h"
#include "domains/items/handle_liquid.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "sim/scripting/domain_script_port.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/map/pathfinding.h"
#include "sim/prompts/inventory_prompt_port.h"
#include "domains/creatures/pet_slot.h"
#include "domains/systems/rng.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"  // IWYU pragma: keep
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/game/world_ops.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "sim/world/choice_session.h"
#include "protocol/command.h"
#include "sim/world/world_runtime.h"
#include "domains/creatures/monexamine_internal.h"
#include "domains/creatures/monster_ops.h"
#include "domains/creatures/monster_pet_ops.h"
#include "domains/character/character.h"

static const efftype_id effect_bleed( "bleed" );
static const efftype_id effect_controlled( "controlled" );
static const efftype_id effect_harnessed( "harnessed" );
static const efftype_id effect_leashed( "leashed" );
static const efftype_id effect_led_by_leash( "led_by_leash" );
static const efftype_id effect_paid( "paid" );
static const efftype_id effect_pet( "pet" );
static const efftype_id effect_ridden( "ridden" );
static const efftype_id effect_sheared( "sheared" );
static const efftype_id effect_tied( "tied" );
static const flag_id json_flag_TIE_UP( "TIE_UP" );
static const itype_id itype_cash_card( "cash_card" );
static const itype_id itype_id_military( "id_military" );
static const quality_id qual_SHEAR( "SHEAR" );

using namespace monexamine_detail;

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
           ccb::domains::creatures::get_load_weight( critter,  this ) <= critter.weight_capacity();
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
    toggle_tracking,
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
    if( z.has_flag( mon_flag_PET_MOUNTABLE ) ) {
        add_entry( pet_menu_choice::toggle_tracking, true, 'M',
                   z.get_value( "hide_overmap_marker" ).str() == "yes" ?
                   _( "Show on the overmap" ) : _( "Hide from the overmap" ) );
    }
    if( !z.has_flag( mon_flag_RIDEABLE_MECH ) ) {
        add_entry( pet_menu_choice::manage_equipment, true, 'E', _( "Manage animal equipment" ) );
        add_entry( pet_menu_choice::transfer_items,
                   ccb::domains::creatures::get_pet_storage( z ) != nullptr, 'I',
                   ccb::domains::creatures::get_pet_storage( z ) != nullptr ? _( "Transfer items" ) :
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
    if( ccb::domains::creatures::shearable( z ) ) {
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
        } else if( ccb::domains::creatures::get_load_weight( z,
                   &player_character ) > z.weight_capacity() ) {
            add_entry( pet_menu_choice::mount, false, 'r',
                       string_format( _( "You and the equipment are too heavy for the %s" ),
                                      pet_name ) );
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

void notify_pet_menu_entry( const ccb::sim::WorldRuntime *const wr,
                            const ccb::sim::scripting::DomainCallbackArgs &menu_payload,
                            const std::string &entry )
{
    ccb::sim::scripting::DomainCallbackArgs payload = menu_payload;
    payload.push_back( { "entry", entry } );
    ccb::sim::scripting::active_domain_script_port( wr ).dispatch_native_hook(
        "on_monster_examine_menu_entry", payload );
}

bool try_handle_pet_equipment_or_movement_choice(
    monster &z, int choice, const ccb::sim::scripting::DomainCallbackArgs &menu_payload,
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
            if( z.world() != nullptr && z.world()->overmaps() != nullptr &&
                z.world()->primary_character() != nullptr ) {
                z.world()->overmaps()->update_tracked_pet( z, z.world()->player() );
            }
            return true;
        case pet_menu_choice::toggle_tracking:
            selected_entry = "toggle_tracking";
            z.set_value( "hide_overmap_marker",
                         z.get_value( "hide_overmap_marker" ).str() == "yes" ? "no" : "yes" );
            if( z.world() != nullptr && z.world()->overmaps() != nullptr &&
                z.world()->primary_character() != nullptr ) {
                z.world()->overmaps()->update_tracked_pet( z, z.world()->player() );
            }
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
            if( !is_choice_pending( z.world() ) ) {
                notify_pet_menu_entry( z.world(), menu_payload, "give_items" );
            }
            return true;
        }
        case pet_menu_choice::mon_armor_add: {
            out_result = add_armor( z );
            if( !is_choice_pending( z.world() ) ) {
                notify_pet_menu_entry( z.world(), menu_payload, "mon_armor_add" );
            }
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
    const ccb::sim::scripting::DomainCallbackArgs &menu_payload,
    std::string &selected_entry )
{
    switch( static_cast<pet_menu_choice>( choice ) ) {
        case pet_menu_choice::play_with_pet: {
            const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                        z.world(),
                        ccb::protocol::ChoiceSpec::confirm(
                            "monexamine::play_with_pet",
                            string_format( _( "Spend a few minutes to play with your %s?" ), pet_name ),
                            false ) );
            if( ans != nullptr && !ans->cancelled && ans->confirmed ) {
                selected_entry = "play_with_pet";
                play_with( z );
            }
            break;
        }
        case pet_menu_choice::cull_pet: {
            const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                        z.world(),
                        ccb::protocol::ChoiceSpec::confirm(
                            "monexamine::cull_pet",
                            string_format( _( "Really slaughter your %s?" ), pet_name ),
                            false ) );
            if( ans != nullptr && !ans->cancelled && ans->confirmed ) {
                notify_pet_menu_entry( z.world(), menu_payload, "cull_pet" );
                cull( z );
            }
            break;
        }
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
        case pet_menu_choice::attack: {
            const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                        z.world(),
                        ccb::protocol::ChoiceSpec::confirm(
                            "monexamine::pet_attack",
                            _( "You may be attacked!  Proceed?" ), false ) );
            if( ans != nullptr && !ans->cancelled && ans->confirmed ) {
                notify_pet_menu_entry( z.world(), menu_payload, "attack" );
                const ccb::sim::WorldRuntime *const rt = z.world();
                cata_assert( rt != nullptr && rt->primary_character() != nullptr );
                rt->player().melee_attack( z, true );
            }
            break;
        }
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
    ccb::sim::WorldRuntime *const rt = z.world();
    cata_assert( rt != nullptr && rt->primary_character() != nullptr );
    Character &player_character = rt->player();
    if( z.has_flag( mon_flag_PET_MOUNTABLE ) ) {
        menu_text += "\n" + pet_inventory_ui::load_summary( z, player_character );
    }
    append_pet_core_and_care_entries( z, player_character, pet_name, entries );
    append_pet_mount_and_mech_entries( z, player_character, pet_name, entries );

    const ccb::sim::scripting::DomainCallbackArgs menu_payload = {
        {
            "character",
            static_cast<const Character *>( &player_character )
        },
        { "monster", static_cast<const Creature *>( &z ) },
        {
            "monster_type", ccb::sim::scripting::DomainCallbackId {
                "monster", z.type->id.str()
            }
        }
    };
    std::vector<ccb::sim::scripting::NativeMenuEntry> script_entries =
        ccb::sim::scripting::active_domain_script_port( rt ).collect_native_hook_menu_entries(
            "on_monster_get_examine_menu_entries", menu_payload );

    std::map<int, std::string> script_entry_ids;
    std::set<std::string> seen_script_entry_ids;
    int next_script_choice = static_cast<int>( pet_menu_choice::stop_bleeding ) + 1;
    for( const ccb::sim::scripting::NativeMenuEntry &entry : script_entries ) {
        if( !seen_script_entry_ids.insert( entry.id ).second ) {
            continue;
        }
        script_entry_ids.emplace( next_script_choice, entry.id );
        entries.push_back( { next_script_choice, entry.enabled, -1, entry.label } );
        ++next_script_choice;
    }

    int choice = choose_monexamine_menu( rt, "monexamine::pet_menu", menu_text, entries );
    std::string selected_entry;
    bool result = true;
    if( !try_handle_pet_equipment_or_movement_choice(
            z, choice, menu_payload, result, selected_entry ) ) {
        handle_pet_care_or_combat_choice(
            z, choice, pet_name, script_entry_ids, menu_payload, selected_entry );
    }
    if( !selected_entry.empty() && !is_choice_pending( rt ) ) {
        notify_pet_menu_entry( rt, menu_payload, selected_entry );
    }
    return result;
}

bool monexamine::mech_hack( monster &z )
{
    ccb::sim::WorldRuntime *const rt = z.world();
    cata_assert( rt != nullptr && rt->primary_character() != nullptr );
    Character &player_character = rt->player();
    itype_id card_type = itype_id_military;
    if( player_character.has_amount( card_type, 1 ) ) {
        const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                    rt,
                    ccb::protocol::ChoiceSpec::confirm(
                        "monexamine::mech_hack",
                        _( "Swipe your ID card into the mech's security port?" ), false ) );
        if( ans != nullptr && !ans->cancelled && ans->confirmed ) {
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

static int prompt_for_amount( ccb::sim::WorldRuntime *const world, const char *const msg,
                              const int max )
{
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                world,
                ccb::protocol::ChoiceSpec::integer_input(
                    "monexamine::prompt_for_amount", string_format( msg, max ), true, max ) );
    if( ans != nullptr && !ans->cancelled && ans->int_value ) {
        return clamp( *ans->int_value, 0, max );
    }
    return 0;
}

bool monexamine::pay_bot( monster &z )
{
    ccb::sim::WorldRuntime *const rt = z.world();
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
    const int bot_ret = choose_monexamine_menu( rt, "monexamine::pay_bot", menu_text, entries );
    switch( bot_ret ) {
        case 1:
            amount = prompt_for_amount(
                         rt,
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
                ccb::sim::messages::push( player_character.world(),  m_info, "%s", msg );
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
    const int choice = choose_monexamine_menu( z.world(), "monexamine::mfriend_menu", menu_text,
                       entries );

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
        case attack: {
            const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                        z.world(),
                        ccb::protocol::ChoiceSpec::confirm(
                            "monexamine::mfriend_attack",
                            _( "You may be attacked!  Proceed?" ), false ) );
            if( ans != nullptr && !ans->cancelled && ans->confirmed ) {
                const ccb::sim::WorldRuntime *const rt = z.world();
                cata_assert( rt != nullptr && rt->primary_character() != nullptr );
                rt->player().melee_attack( z, true );
            }
            break;
        }
        case talk_to: {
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
