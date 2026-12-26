#include "activities/activity_actor.h"
#include "activities/activity_type.h"
#include <algorithm>
#include <functional>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>
#include "activities/actor_defs_common.h"
#include "activities/actor_defs_mining_daily.h"
#include "activities/actor_defs_study_loot.h"
#include "domains/character/avatar_action.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/enum_conversions.h"
#include "domains/items/fault.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/items/game_inventory.h"
#include "domains/map/gates.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/item_factory.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "sim/map/map_world_access.h"
#include "domains/map/mapdata.h"
#include "domains/character/martialarts.h"
#include "domains/systems/messages.h"
#include "domains/creatures/mtype.h"
#include "domains/npc/npctalk.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap.h"
#include "domains/systems/overmapbuffer.h"
#include "activities/player_activity.h"
#include "domains/character/player_control.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/veh_type.h"
#include "domains/worldgen/weather_type.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/character/character.h"

static const itype_id itype_efile_junk( "efile_junk" );
static const itype_id itype_efile_photos( "efile_photos" );
static const skill_id skill_computer( "computer" );

namespace io
{
template<>
std::string enum_to_string<efile_action>( efile_action data )
{
    return efile_activity_actor::efile_action_name( data );
}
template<>
std::string enum_to_string<efile_combo>( efile_combo data )
{
    switch( data ) {
            // *INDENT-OFF*
        case efile_combo::COMBO_MOVE_ONTO_BROWSE: return "COMBO_MOVE_ONTO_BROWSE";
        case efile_combo::COMBO_NONE: return "COMBO_NONE";
            // *INDENT-ON*
        default:
            cata_fatal( "Invalid based_on_type in enum_to_string" );
    }
}
} // namespace io

bool efile_activity_actor::processed_edevices_remain() const
{
    return target_edevices.empty();
}

bool  efile_activity_actor::processed_efiles_remain() const
{
    return currently_processed_efiles.empty();
}

item_location &efile_activity_actor::get_currently_processed_edevice()
{
    return target_edevices.back();
}

item_location &efile_activity_actor::get_currently_processed_efile()
{
    return currently_processed_efiles.back();
}
void efile_activity_actor::start( player_activity &act, Character &who )
{
    if( combo_type == COMBO_MOVE_ONTO_BROWSE ) {
        target_edevices_copy = target_edevices;
    }
    //handle combo move e-device (browsing may have included used e-device)
    if( action_type == EF_MOVE_ONTO_THIS ) {
        auto i = target_edevices.begin();
        while( i != target_edevices.end() ) {
            if( *i == used_edevice ) {
                i = target_edevices.erase( i );
                break;
            } else {
                i++;
            }
        }
    }
    for( item_location &i : target_edevices ) {
        if( !ccb::domains::items::has_pocket_type( *( i ),  pocket_type::E_FILE_STORAGE ) ) {
            debugmsg( "invalid item %s provided to efile activity; must have \"E_FILE_STORAGE\" pocket",
                      i->tname() );
        }
        add_msg_debug( debugmode::DF_ACT_EBOOK, "initialized with edevice %s with %d efiles",
                       i->display_name(), ccb::domains::items::efiles( *( i ) ).size() );
    }
    //only skip if loaded through deserialization
    if( !started_processing ) {
        started_processing = true;
        computer_low_skill = who.get_skill_level( skill_computer ) < 1;
    }

    if( !processed_edevices_remain() ) {
        const time_duration total_time = total_processing_time( used_edevice, target_edevices,
                                         selected_efiles, action_type, who, computer_low_skill );
        act.moves_total = to_moves<int>( total_time );
        target_edevices_count = target_edevices.size();
        add_msg_debug( debugmode::DF_ACT_EBOOK, "total processing moves: %d",
                       act.moves_total );
    } else {
        act.moves_total = 0;
        done_processing = true;
        add_msg_debug( debugmode::DF_ACT_EBOOK, "no e-devices found to process!" );
    }
    act.moves_left = act.moves_total;
}

void efile_activity_actor::do_turn( player_activity &act, Character &who )
{
    if( who.world() == nullptr ) {
        throw std::logic_error( "Activity character has no bound WorldRuntime" );
    }
    map &here = who.world()->current_map();

    auto edevice_reduce_charge = [&]( item_location & edevice ) {
        if( calendar::once_every( who.world() != nullptr ? who.world() : ccb::sim::map_world( here ),
                                  charge_time( action_type ) ) ) {
            if( !ccb::domains::items::ammo_sufficient( *( edevice ),  &who ) ) {
                add_msg_if_player_sees(
                    who, m_warning, string_format( _( "The %s ran out of batteries!" ),
                                                   edevice->display_name() ) );
                return false;
            }
            ccb::domains::items::consume_tool_uses( *( edevice ),  1, here, edevice.pos_bub( here ), &who );
            add_msg_debug( debugmode::DF_ACT_EBOOK, "%s power check", edevice->display_name() );
        }
        return true;
    };

    //check for zero devices selected, for combo call
    if( act.moves_left > 0 ) {
        //if an e-device was booted, make sure it still exists
        if( !!turns_left_on_current_edevice ) {
            if( !used_edevice || !edevice_reduce_charge( used_edevice ) ) {
                //if the used device runs out of power or is missing, fail all remaining devices
                do {
                    failed_processing_current_edevice();
                } while( !done_processing );
            } else {
                item_location next_edevice = get_currently_processed_edevice();
                if( !next_edevice || !edevice_reduce_charge( next_edevice ) ) {
                    failed_processing_current_edevice();
                }
            }
        }
    }
    //done check (handles return)
    if( done_processing ) {
        act.moves_left = 0;
        add_msg_debug( debugmode::DF_ACT_EBOOK, "efile_transfer completed through done_processing" );
        return;
    }
    //computer practice
    if( ccb::sim::random::chance( who.world(),  3 ) && computer_low_skill ) {
        if( who.practice( skill_computer, 1 ) ) {
            computer_low_skill = false;
        }
    }

    if( !next_edevice_booted ) {
        if( !turns_left_on_current_edevice ) {
            start_processing_next_edevice(); //only sets if device exists
        }
        ( *turns_left_on_current_edevice )--;
        if( turns_left_on_current_edevice == 0 ) {
            next_edevice_booted = true;
            start_processing_next_efile( act, who ); //sets turns_left_file if file exists
        }
    }
    if( next_edevice_booted ) { //should not be an "else" because files start processing in same turn
        //current file exists check
        if( !get_currently_processed_efile() ) {
            failed_processing_current_efile( act, who );
        } else if( turns_left_on_current_efile > 0 ) {
            turns_left_on_current_efile--;
        }
        if( turns_left_on_current_efile == 0 ) {
            completed_processing_current_efile( act, who );
            start_processing_next_efile( act, who );
        }

    }
}

void efile_activity_actor::start_processing_next_edevice()
{
    item_location &current_edevice = get_currently_processed_edevice();
    const time_duration process_time = device_bootup_time;
    bool ignore_filter = efile_action_is_from( action_type );
    if( current_edevice ) {
        turns_left_on_current_edevice = to_turns<int>( process_time );
        item_location &edevice_filter = ignore_filter ? used_edevice : current_edevice;
        currently_processed_efiles = ignore_filter ? selected_efiles :
                                     filter_edevice_efiles( edevice_filter, selected_efiles );
    }
    add_msg_debug( debugmode::DF_ACT_EBOOK, string_format( "started processing edevice %s",
                   current_edevice->display_name() ) );
}

void efile_activity_actor::start_processing_next_efile( player_activity &/*act*/, Character &who )
{
    if( !processed_efiles_remain() ) {
        //separate for easy debugging
        item_location &current_efile = get_currently_processed_efile();
        item_location &current_edevice = get_currently_processed_edevice();
        efile_transfer transfer( used_edevice, current_edevice );
        time_duration transfer_time = efile_processing_time( current_efile, transfer, action_type, who,
                                      computer_low_skill );
        turns_left_on_current_efile = to_turns<int>( transfer_time );
        add_msg_debug( debugmode::DF_ACT_EBOOK, string_format( "started processing efile %s",
                       current_efile->display_name() ) );
    } else {
        completed_processing_current_edevice();
    }
}

void efile_activity_actor::completed_processing_current_edevice()
{
    if( action_type == EF_BROWSE ) {
        ccb::domains::items::set_browsed( *( get_currently_processed_edevice() ),  true );
    }
    processed_edevices++;
    add_msg_debug( debugmode::DF_ACT_EBOOK, string_format( "completed processing edevice %s",
                   get_currently_processed_edevice()->display_name() ) );

    next_edevice_booted = false;
    turns_left_on_current_edevice.reset();
    target_edevices.pop_back();
    if( processed_edevices_remain() ) {
        done_processing = true;
    }
}

void efile_activity_actor::completed_processing_current_efile( player_activity &/*act*/,
        Character &who )
{
    item_location &current_edevice = get_currently_processed_edevice();
    item_location current_efile = get_currently_processed_efile();
    efile_transfer current_transfer( used_edevice, current_edevice );

    auto remove_efile = []( item_location & edevice, const item & efile_remove ) {
        edevice->get_contents().remove_items_if( [&efile_remove]( item & efile ) {
            return &efile == &efile_remove;
        } );
    };
    auto add_efile = [&current_transfer]( item_location & edevice,
    item & efile, bool copy ) {
        if( !efile_skip_copy( current_transfer, efile ) ) {
            item &added_efile = efile;
            if( copy ) {
                const item &new_efile = efile;
                added_efile = new_efile;
            }
            //instead of moving the recipe e-file, instead try to combine it with an existing one
            if( added_efile.typeId()->memory_card_data ) {
                item *edevice_recipe_catalog = ccb::domains::items::get_recipe_catalog( *( edevice ) );
                if( edevice_recipe_catalog != nullptr ) {
                    std::set<recipe_id> merged_catalogs = ccb::domains::items::get_saved_recipes( *
                                                          ( edevice_recipe_catalog ) );
                    for( const auto &recipe : ccb::domains::items::get_saved_recipes( added_efile ) ) {
                        merged_catalogs.emplace( recipe );
                    }
                    ccb::domains::items::set_saved_recipes( *( edevice_recipe_catalog ),  merged_catalogs );
                    return;
                }
            } else if( added_efile.typeId() == itype_efile_photos ) {
                const std::function<bool( const item &i )> filter = []( const item & i ) {
                    return i.typeId() == itype_efile_photos;
                };
                item *edevice_photos = edevice->get_contents().get_item_with( filter );
                if( edevice_photos != nullptr ) {
                    std::vector<item::extended_photo_def> extended_photos;
                    ccb::domains::items::read_extended_photos( *( edevice_photos ),  extended_photos,
                            "CAMERA_EXTENDED_PHOTOS", false );
                    ccb::domains::items::read_extended_photos( added_efile,  extended_photos, "CAMERA_EXTENDED_PHOTOS",
                            true );
                    ccb::domains::items::write_extended_photos( *( edevice_photos ),  extended_photos,
                            "CAMERA_EXTENDED_PHOTOS" );
                    return;
                }

            }
            edevice->get_contents().insert_item( added_efile, pocket_type::E_FILE_STORAGE );
        }
    };

    add_msg_if_player_sees( who, m_info, string_format( _( "%s %s %s." ),
                            who.disp_name( false, true ), efile_action_name( action_type, true, false ),
                            current_efile->display_name() ) );
    switch( action_type ) {
        case EF_BROWSE:
            if( current_efile->typeId() == itype_efile_junk ) {
                remove_efile( current_edevice, *current_efile );
                break;
            }
            if( ccb::domains::items::get_recipe_catalog( *( current_efile ) ) != nullptr ) {
                if( ccb::domains::items::get_saved_recipes( *( current_efile ) ).empty() ) {
                    ccb::domains::items::generate_recipes( *( current_efile ) );
                }
            }
            ccb::domains::items::set_browsed( *( current_efile ),  true );
            break;
        case EF_MOVE_ONTO_THIS:
            add_efile( used_edevice, *current_efile, false );
            remove_efile( current_edevice, *current_efile );
            break;
        case EF_MOVE_FROM_THIS:
            add_efile( current_edevice, *current_efile, false );
            remove_efile( used_edevice, *current_efile );
            break;
        case EF_COPY_ONTO_THIS:
            add_efile( used_edevice, *current_efile, true );
            break;
        case EF_COPY_FROM_THIS:
            add_efile( current_edevice, *current_efile, true );
            break;
        case EF_WIPE:
            remove_efile( current_edevice, *current_efile );
            break;
        default:
            break;
    }
    processed_efiles++;
    currently_processed_efiles.pop_back();
}

void efile_activity_actor::failed_processing_current_edevice()
{
    failed_edevices++;

    turns_left_on_current_edevice.reset();
    next_edevice_booted = false;
    target_edevices.pop_back();
    if( processed_edevices_remain() ) {
        done_processing = true;
    }
}

void efile_activity_actor::failed_processing_current_efile( player_activity &act,
        Character &who )
{
    turns_left_on_current_edevice.reset();
    start_processing_next_efile( act, who );
}

void efile_activity_actor::finish( player_activity &act, Character &who )
{
    act.set_to_null();
    std::string action_name = efile_action_name( action_type, true, true );
    int total_edevices = target_edevices_count;
    if( total_edevices == 0 && processed_edevices == 0 ) {
        add_msg_if_player_sees( who, m_info, _( "No devices needed to be processed." ) );
    } else if( processed_edevices == 0 ) {
        add_msg_if_player_sees( who, m_warning, _( "You failed to %s %d device(s)." ),
                                efile_action_name( action_type, false, true ), total_edevices );
    } else {
        add_msg_if_player_sees( who, m_good, _( "You successfully %s %d/%d device(s)." ),
                                action_name, processed_edevices, total_edevices );
    }
    combo_next_activity( who );
}

std::vector<item_location> efile_activity_actor::filter_edevice_efiles(
    const item_location &edevice, std::vector<item_location> &filter_files )
{
    std::vector<item_location> filtered_efiles;
    std::vector<item_location>::iterator it = filter_files.begin();
    while( it != filter_files.end() ) {
        if( it->parent_item() == edevice ) {
            filtered_efiles.emplace_back( *it );
            it = filter_files.erase( it );
        } else {
            ++it;
        }
    }
    return filtered_efiles;
}

item_location efile_activity_actor::find_external_transfer_estorage( Character &p,
        const item_location &efile, const item_location &ed1, const item_location &ed2 )
{
    item_location fastest_edevice;
    if( edevices_compatible( ed1, ed2 ) == ECOMPAT_FAST ) {
        return fastest_edevice;
    }
    units::ememory largest_efile_size = ccb::domains::items::ememory_size( *( efile ) );
    //search for fastest, large-enough, browsed, non-tool, estorage device in radius or on person
    units::ememory fastest_rate = 0_KB;
    const std::function<bool( const item *it, const item * )> func = [&]( const item * it,
    const item * ) {
        return ccb::domains::items::is_browsed( *( it ) ) &&
               !edevice_has_use( it ) && //is not a usable e-device (e.g. a USB drive)
               ccb::domains::items::is_estorage( *( it ) ) &&
               ccb::domains::items::remaining_ememory( *( it ) ) >= largest_efile_size &&
               it->is_tool();
    };
    std::vector<item_location> nearby_etds = ccb::domains::character::nearby( p,  func, pickup_range );
    for( item_location &loc : nearby_etds ) {
        if( loc->type->tool->etransfer_rate > fastest_rate ) {
            fastest_edevice = loc;
        }
    }
    return fastest_edevice;
}

bool efile_activity_actor::edevice_has_use( const item *edevice )
{
    return edevice->type->can_use( "E_FILE_DEVICE" );
}

efile_activity_actor::edevice_compatible efile_activity_actor::edevices_compatible(
    const item_location &ed1, const item_location &ed2 )
{
    return edevices_compatible( *ed1.get_item(), *ed2.get_item() );
}

efile_activity_actor::edevice_compatible efile_activity_actor::edevices_compatible(
    const item &ed1, const item &ed2 )
{
    if( !ed1.is_tool() || !ed2.is_tool() ) {
        return efile_activity_actor::ECOMPAT_NONE;
    }
    std::string &port1 = ed1.type->tool->e_port;
    std::string &port2 = ed2.type->tool->e_port;
    if( port1 == port2 ) {
        return efile_activity_actor::ECOMPAT_SLOW;
    }
    std::vector<std::string> &banned1 = ed1.type->tool->e_ports_banned;
    std::vector<std::string> &banned2 = ed2.type->tool->e_ports_banned;
    for( std::string &ban : banned1 ) {
        if( ban == port2 ) {
            return efile_activity_actor::ECOMPAT_NONE;
        }
    }
    for( std::string &ban : banned2 ) {
        if( ban == port1 ) {
            return efile_activity_actor::ECOMPAT_NONE;
        }
    }
    return efile_activity_actor::ECOMPAT_FAST;
}

void efile_activity_actor::combo_next_activity( Character &who )
{
    efile_combo new_combo = COMBO_NONE;
    efile_action new_action = EF_INVALID;
    std::vector<item_location> all_updated_files;

    if( combo_type == COMBO_MOVE_ONTO_BROWSE ) {
        for( item_location &edevice : target_edevices_copy ) {
            for( item *efile : ccb::domains::items::efiles( *( edevice ) ) ) {
                all_updated_files.emplace_back( edevice, efile );
            }
        }

        units::ememory total_ememory;
        for( item_location &edevice : target_edevices_copy ) {
            if( ccb::domains::items::is_browsed( *( edevice ) ) ) {
                for( item *efile : ccb::domains::items::efiles( *( edevice ) ) ) {
                    total_ememory += ccb::domains::items::ememory_size( *( efile ) );
                }
            }
        }
        if( total_ememory <= ccb::domains::items::remaining_ememory( *( used_edevice ) ) ) {
            new_action = EF_MOVE_ONTO_THIS;
        } else {
            add_msg_if_player_sees( who, m_warning,
                                    _( "File size exceeds available memory; canceling file move." ) );
        }
    }
    if( new_action != EF_INVALID ) {
        const efile_activity_actor new_activity( used_edevice, target_edevices_copy,
                all_updated_files, new_action, new_combo );
        who.assign_activity( player_activity( new_activity ) );
    }
}

time_duration efile_activity_actor::charge_time( efile_action action_type )
{
    if( action_type == EF_BROWSE ) {
        return charge_per_browse_time;
    }
    return charge_per_transfer_time;
}

void efile_activity_actor::canceled( player_activity &act, Character &who )
{
    if( who.world() != nullptr && &who == who.world()->primary_character() ) {
        ccb::sim::messages::push( who.world(),  m_info, _( "You stop processing the remaining devices." ) );
    } else {
        if( who.world() != nullptr && who.world()->controls() != nullptr ?
            who.world()->controls()->controlled( who ) : who.has_native_player_control() ) {
            who.add_msg_if_player( m_info, _( "You stop processing the remaining devices." ) );
        }
        add_msg_if_player_sees( who, _( "%s stops processing devices." ),
                                who.disp_name( false, true ) );
    }
    act.set_to_null();
}

void efile_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "used_edevice", used_edevice );
    jsout.member( "target_edevices", target_edevices );
    jsout.member( "target_edevices_copy", target_edevices_copy );
    jsout.member( "action_type", action_type );
    jsout.member( "combo_type", combo_type );
    jsout.member( "selected_efiles", selected_efiles );
    jsout.member( "currently_processed_efiles", currently_processed_efiles );
    jsout.member( "target_edevices_count", target_edevices_count );
    jsout.member( "processed_edevices", processed_edevices );
    jsout.member( "failed_edevices", failed_edevices );
    jsout.member( "processed_efiles", processed_efiles );
    jsout.member( "failed_efiles", failed_efiles );
    jsout.member( "started_processing", started_processing );
    jsout.member( "done_processing", done_processing );
    jsout.member( "next_edevice_booted", next_edevice_booted );
    jsout.member( "computer_low_skill", computer_low_skill );
    jsout.member( "turns_left_on_current_edevice", turns_left_on_current_edevice );
    jsout.member( "turns_left_on_current_efile", turns_left_on_current_efile );
    jsout.end_object();
}

std::unique_ptr<activity_actor> efile_activity_actor::deserialize( JsonValue &jsin )
{
    efile_activity_actor actor = efile_activity_actor();

    JsonObject data = jsin.get_object();
    data.read( "used_edevice", actor.used_edevice );
    data.read( "target_edevices", actor.target_edevices );
    data.read( "target_edevices_copy", actor.target_edevices_copy );
    data.read( "turns_left_on_current_edevice", actor.turns_left_on_current_edevice );
    data.read( "action_type", actor.action_type );
    data.read( "combo_type", actor.combo_type );
    data.read( "target_edevices_count", actor.target_edevices_count );
    data.read( "processed_edevices", actor.processed_edevices );
    data.read( "selected_efiles", actor.selected_efiles );
    data.read( "currently_processed_efiles", actor.currently_processed_efiles );
    data.read( "failed_edevices", actor.failed_edevices );
    data.read( "processed_efiles", actor.processed_efiles );
    data.read( "failed_efiles", actor.failed_efiles );
    data.read( "started_processing", actor.started_processing );
    data.read( "done_processing", actor.done_processing );
    data.read( "next_edevice_booted", actor.next_edevice_booted );
    data.read( "computer_low_skill", actor.computer_low_skill );
    data.read( "turns_left_on_current_efile", actor.turns_left_on_current_efile );
    return actor.clone();
}

time_duration efile_activity_actor::total_processing_time(
    const item_location &used_edevice, const std::vector<item_location> &currently_processed_edevices,
    const std::vector<item_location> &selected_efiles,
    efile_action action_type, Character &who, bool computer_low_skill )
{
    time_duration total_time = device_bootup_time * currently_processed_edevices.size();
    for( const item_location &edevice : currently_processed_edevices ) {
        for( const item_location &efile : selected_efiles ) {
            efile_transfer transfer( used_edevice, edevice );
            total_time += efile_processing_time( efile, transfer, action_type, who, computer_low_skill );
        }
    }

    return total_time;
}

time_duration efile_activity_actor::efile_processing_time( const item_location &efile,
        const efile_transfer &transfer, efile_action action_type, Character &who, bool computer_low_skill )
{
    time_duration processing_time;
    if( action_type == EF_BROWSE ) {
        processing_time = time_per_browsed_efile;
    } else if( action_type == EF_WIPE ) {
        processing_time = 1_seconds + ( ccb::domains::items::ememory_size( *( efile ) ) /
                                        local_etransfer_rate ) * 1_seconds;
    } else if( efile_skip_copy( transfer, *efile ) ) {
        return 1_seconds;
    } else {
        //otherwise, this is a basic file transfer
        processing_time = 1_seconds + ( ccb::domains::items::ememory_size( *( efile ) ) /
                                        current_etransfer_rate(
                                            who, transfer, efile ) ) * 1_seconds;
    }
    if( computer_low_skill ) {
        processing_time *= 3;
    }
    return processing_time;
}

units::ememory efile_activity_actor::current_etransfer_rate( Character &who,
        const efile_transfer &transfer, const item_location &efile )
{
    const item_location &target_edevice = transfer.target_edevice;
    const item_location &used_edevice = transfer.used_edevice;
    const item_location &external_transfer_edevice =
        find_external_transfer_estorage( who, efile, target_edevice, used_edevice );

    auto get_etransfer_rate = []( const item_location & loc ) {
        units::ememory rate = loc->type->tool->etransfer_rate;
        if( rate == 0_KB ) {
            debugmsg( "%s is candidate for transferring e-files but has no etransfer_rate", loc->tname() );
            rate = 1_KB;
        }
        return rate;
    };

    units::ememory used_rate = get_etransfer_rate( used_edevice );
    units::ememory target_rate = get_etransfer_rate( target_edevice );
    units::ememory external_transfer_rate = external_transfer_edevice ?
                                            get_etransfer_rate( external_transfer_edevice ) / 2 : 0_KB;
    units::ememory slow_transfer_rate = 1_MB; //bluetooth

    units::ememory final_rate = std::min( used_rate, target_rate );

    edevice_compatible compat = edevices_compatible( used_edevice, target_edevice );
    if( compat == ECOMPAT_FAST ) {
        //do nothing
    } else if( compat == ECOMPAT_SLOW ) {
        if( external_transfer_rate > slow_transfer_rate ) {
            final_rate = external_transfer_rate;
        } else {
            final_rate = slow_transfer_rate; //bluetooth
        }
    } else {
        debugmsg( "incompatible devices %s, %s provided to efile_activity_actor",
                  used_edevice->display_name(), target_edevice->display_name() );
    }
    return final_rate;
}

std::string efile_activity_actor::efile_action_name( efile_action action_type, bool past_tense,
        bool extended )
{
    std::vector<std::string> base_names = { _( "browse" ), _( "read" ), _( "move" ), _( "move" ), _( "copy" ), _( "copy" ), _( "wipe" ) };
    std::vector<std::string> past_names = { _( "browsed" ), _( "read" ), _( "moved" ), _( "moved" ), _( "copied" ), _( "copied" ), _( "wiped" ) };
    std::vector<std::string> extensions = { "", "", _( " files onto" ), _( " files off of" ), _( " files onto" ), _( " files off of" ), "" };
    const std::string name_output = ( past_tense ? past_names : base_names )[action_type];
    return extended ? name_output + extensions[action_type] : name_output;
}

bool efile_activity_actor::efile_action_exclude_used( efile_action action_type )
{
    return action_type == EF_MOVE_FROM_THIS || action_type == EF_COPY_FROM_THIS ||
           action_type == EF_MOVE_ONTO_THIS || action_type == EF_COPY_ONTO_THIS;
}

bool efile_activity_actor::efile_action_is_from( efile_action action_type )
{
    return action_type == EF_MOVE_FROM_THIS || action_type == EF_COPY_FROM_THIS;
}

bool efile_activity_actor::efile_skip_copy( const efile_transfer &transfer, const item &efile )
{
    auto check_for_file = [&efile]( const item_location & edevice ) {
        for( const item *i : ccb::domains::items::efiles( *( edevice ) ) ) {
            if( i->typeId() == efile.typeId() ) {
                return true;
            }
        }
        return false;
    };
    if( ccb::domains::items::is_ecopiable( efile ) && !efile.has_flag( flag_E_FILE_COLLECTION ) ) {
        return check_for_file( transfer.used_edevice ) && check_for_file( transfer.target_edevice );
    }
    return false;
}

