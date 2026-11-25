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
#include "core/ui_prompt_hook.h"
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
#include "input_context.h"
#include "input_enums.h"
#include "inventory.h"
#include "inventory_ui.h"
#include "item.h"
#include "item_contents.h"
#include "item_location.h"
#include "item_pocket.h"
#include "item_transformation.h"
#include "iteminfo_query.h"
#include "itype.h"
#include "json.h"
#include "json_loader.h"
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
#include "npc.h"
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
#include "popup.h" // For play_game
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
#include "type_id.h"
#include "uilist.h"
#include "units.h"
#include "units_utility.h"
#include "value_ptr.h"
#include "veh_interact.h"
#include "vehicle.h"
#include "vehicle_control.h"
#include "viewer.h"
#include "vitamin.h"
#include "vpart_position.h"
#include "vpart_range.h"
#include "weather.h"
#include "weather_gen.h"
#include "weather_type.h"

#include "domains/iuse/iuse_internal.h"

static const efftype_id effect_contacts( "contacts" );
static const efftype_id effect_transition_contacts( "transition_contacts" );
static const itype_id itype_efile_map( "efile_map" );
static const json_character_flag json_flag_CANNOT_USE_COMPUTERS( "CANNOT_USE_COMPUTERS" );
static const json_character_flag json_flag_ENHANCED_VISION( "ENHANCED_VISION" );
static const json_character_flag json_flag_HYPEROPIC( "HYPEROPIC" );
static const trait_id trait_ILLITERATE( "ILLITERATE" );

using namespace ccb::internal::iuse_split;

void item::extended_photo_def::deserialize( const JsonObject &obj )
{
    quality = obj.get_int( "quality" );
    name = obj.get_string( "name" );
    description = obj.get_string( "description" );
}

void item::extended_photo_def::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "quality", quality );
    jsout.member( "name", name );
    jsout.member( "description", description );
    jsout.end_object();
}

std::optional<int> iuse::efiledevice( Character *p, item *it, const tripoint_bub_ms & )
{
    //restrictions
    if( p->is_npc() ) {
        return std::nullopt;
    }
    if( p->cant_do_mounted() ) {
        return std::nullopt;
    }
    if( p->cant_do_underwater() ) {
        return std::nullopt;
    }
    if( p->has_flag( json_flag_CANNOT_USE_COMPUTERS ) ) {
        p->add_msg_if_player( m_info,
                              _( "You push some buttons but have no idea how to get it to work." ) );
        return std::nullopt;
    }
    if( p->has_trait( trait_ILLITERATE ) ) {
        p->add_msg_if_player( m_info, _( "You can't read a computer screen." ) );
        return std::nullopt;
    }
    if( p->has_flag( json_flag_HYPEROPIC ) && !p->worn_with_flag( flag_FIX_FARSIGHT ) &&
        !p->has_effect( effect_contacts ) && !p->has_effect( effect_transition_contacts ) &&
        !p->has_flag( json_flag_ENHANCED_VISION ) ) {
        p->add_msg_if_player( m_info,
                              _( "You'll need to put on reading glasses before you can see the screen." ) );
        return std::nullopt;
    }

    item_location used_edevice( *p, it );
    auto read_edevice = [&p, &used_edevice]( bool edevice_selection ) {
        avatar *a = p->as_avatar();
        item_location edevice = used_edevice;
        if( a ) {
            if( edevice_selection ) {
                drop_locations edevices = game_menus::inv::edevice_select( *p, used_edevice, true, false, true,
                    efile_action::EF_READ );
                if( edevices.empty() ) {
                    return;
                }
                edevice = edevices.front().first;
            }
            const drop_locations &efiles = game_menus::inv::efile_select( *p, edevice, {},
                efile_action::EF_READ, false );
            if( !efiles.empty() ) {
                item_location current_efile = efiles.back().first;
                a->use( current_efile );
            } else {
                const std::string msg = _( "This device has no files!" );
                if( !ccb::core::try_headless_notify_popup( "iuse::manage_efiles_empty", msg ) ) {
                    popup( msg );
                } else {
                    add_msg( m_info, msg );
                }
            }
        } else {
            debugmsg( "NPC attempted to read e-file; not yet supported" );
        }
    };

    auto read_all_map_caches = [&p, &used_edevice]() {
        avatar *a = p->as_avatar();
        if( a ) {
            const std::vector<item *> efiles_snapshot = used_edevice->efiles();
            for( item *efile : efiles_snapshot ) {
                if( efile->typeId() == itype_efile_map && efile->get_var( "map_cache" ) != "read" ) {
                    a->use( item_location( used_edevice, efile ) );
                }
            }
        } else {
            debugmsg( "NPC attempted to read e-file; not yet supported" );
        }
    };

    enum {
        efd_invalid, efd_browse, efd_read_this, efd_read_external, efd_move_off_this, efd_move_onto_this, efd_combo_bm, efd_copy_onto_this, efd_copy_from_this, efd_wipe, efd_read_all_map_caches
    };

    struct efile_menu_opt {
        int retval;
        bool enabled;
        int hotkey;
        std::string label;
    };
    std::vector<efile_menu_opt> menu_opts = {
        { efd_combo_bm, true, 'a', _( "Browse + move files from all devices" ) },
        { efd_browse, true, 'b', _( "Browse devices" ) },
    };
    if( used_edevice->is_browsed() ) {
        const std::vector<item *> device_efiles = used_edevice->efiles();
        const bool has_files = !device_efiles.empty();
        menu_opts.push_back( { efd_read_this, has_files, 'r', _( "Read files on this device" ) } );
        menu_opts.push_back( { efd_read_external, true, 'e', _( "Read files on external devices" ) } );
        menu_opts.push_back( { efd_move_onto_this, true, 'm', _( "Move files onto this device" ) } );
        menu_opts.push_back( { efd_copy_onto_this, true, 'c', _( "Copy files onto this device" ) } );
        menu_opts.push_back( { efd_move_off_this, has_files, 'o', _( "Move files off of this device" ) } );
        menu_opts.push_back( { efd_copy_from_this, has_files, 'f', _( "Copy files off of this device" ) } );
        const int unread_map_caches = std::count_if( device_efiles.begin(),
            device_efiles.end(),
        []( const item * efile ) {
            return efile->typeId() == itype_efile_map && efile->get_var( "map_cache" ) != "read";
        } );
        menu_opts.push_back( {
            efd_read_all_map_caches, unread_map_caches > 0, 'p',
            string_format( _( "Process all map caches on this device (%d)" ), unread_map_caches )
        } );
        menu_opts.push_back( { efd_wipe, true, 'W', _( "Wipe files from devices" ) } );
    }

    int choice = UILIST_CANCEL;
    const std::string menu_title = _( "Select operation:" );
    if( ccb::core::has_active_ui_prompt_hook() ) {
        std::vector<ccb::core::ui_prompt_option> options;
        options.reserve( menu_opts.size() );
        for( const efile_menu_opt &opt : menu_opts ) {
            options.push_back( { opt.retval, std::to_string( opt.retval ), opt.label, opt.enabled } );
        }
        if( const std::optional<int> chosen = ccb::core::try_headless_choose(
                "iuse::manage_efiles", menu_title, options, true ) ) {
            for( const efile_menu_opt &opt : menu_opts ) {
                if( opt.enabled && opt.retval == *chosen ) {
                    choice = *chosen;
                    break;
                }
            }
        }
    } else {
        uilist amenu;
        amenu.text = menu_title;
        for( const efile_menu_opt &opt : menu_opts ) {
            amenu.addentry( opt.retval, opt.enabled, opt.hotkey, opt.label );
        }
        amenu.query();
        choice = amenu.ret;
    }

    efile_action new_action = efile_action::EF_INVALID;
    efile_combo new_combo = efile_combo::COMBO_NONE;

    switch( choice ) {
        case efd_combo_bm:
            new_action = efile_action::EF_BROWSE;
            new_combo = efile_combo::COMBO_MOVE_ONTO_BROWSE;
            break;
        case efd_browse:
            new_action = efile_action::EF_BROWSE;
            break;
        case efd_read_this:
            read_edevice( false );
            return std::nullopt;
            break;
        case efd_read_external:
            read_edevice( true );
            return std::nullopt;
            break;
        case efd_read_all_map_caches:
            read_all_map_caches();
            return std::nullopt;
            break;
        case efd_move_onto_this:
            new_action = efile_action::EF_MOVE_ONTO_THIS;
            break;
        case efd_move_off_this:
            new_action = efile_action::EF_MOVE_FROM_THIS;
            break;
        case efd_copy_onto_this:
            new_action = efile_action::EF_COPY_ONTO_THIS;
            break;
        case efd_copy_from_this:
            new_action = efile_action::EF_COPY_FROM_THIS;
            break;
        case efd_wipe:
            new_action = efile_action::EF_WIPE;
            break;
        default:
            return std::nullopt;
            break;
    }
    bool auto_include_used_device = !efile_activity_actor::efile_action_exclude_used( new_action );
    bool not_browsing = new_action != efile_action::EF_BROWSE;

    //gets nearby storage devices
    const drop_locations &processed_devices = game_menus::inv::edevice_select( *p, used_edevice,
        not_browsing, auto_include_used_device, false, new_action );
    if( processed_devices.empty() ) {
        return std::nullopt;
    }

    //convert drop_locations to item_location
    std::vector<item_location> processed_edevices_locs;
    for( const drop_location &drop : processed_devices ) {
        for( int i = 0; i < drop.second; i++ ) {
            processed_edevices_locs.emplace_back( drop.first );
        }
    }
    //build selected files list
    std::vector<item_location> selected_efiles;
    item_location external_transfer_edevice;
    if( not_browsing ) {
        drop_locations efiles = game_menus::inv::efile_select( *p, used_edevice, processed_edevices_locs,
            new_action, efile_activity_actor::efile_action_is_from( new_action ) );
        if( efiles.empty() ) {
            return std::nullopt;
        }
        for( const drop_location &drop : efiles ) {
            selected_efiles.emplace_back( drop.first );
        }
    } else {
        for( item_location edevice : processed_edevices_locs ) {
            std::vector<item *> efile_ptrs = edevice->efiles();
            for( item *efile : efile_ptrs ) {
                selected_efiles.emplace_back( edevice, efile );
            }
        }
    }

    const efile_activity_actor actor( used_edevice, processed_edevices_locs, selected_efiles,
                                      new_action, new_combo );
    p->assign_activity( player_activity( actor ) );
    return std::nullopt;
}

// throws exception
bool item::read_extended_photos( std::vector<extended_photo_def> &extended_photos,
                                 std::string_view var_name, bool insert_at_begin ) const
{
    bool result = false;
    std::optional<JsonValue> json_opt = json_loader::from_string_opt( get_var( var_name ) );
    if( !json_opt.has_value() ) {
        return result;
    }
    JsonValue &json = *json_opt;
    if( insert_at_begin ) {
        std::vector<extended_photo_def> temp_vec;
        result = json.read( temp_vec );
        extended_photos.insert( std::begin( extended_photos ), std::begin( temp_vec ),
                                std::end( temp_vec ) );
    } else {
        result = json.read( extended_photos );
    }
    return result;
}

// throws exception
void item::write_extended_photos( const std::vector<extended_photo_def> &extended_photos,
                                  const std::string &var_name )
{
    std::ostringstream extended_photos_data;
    JsonOut json( extended_photos_data );
    json.write( extended_photos );
    set_var( var_name, extended_photos_data.str() );
    set_var( var_name + "_count", static_cast<int>( extended_photos.size() ) );
}

static bool show_photo_selection( Character &p, item &it, const std::string &var_name )
{
    if( p.is_blind() ) {
        p.add_msg_if_player( _( "You can't see the camera screen, you're blind." ) );
        return false;
    }

    std::vector<std::string> menu_labels;
    std::vector<std::string> descriptions;
    std::vector<item::extended_photo_def> extended_photos;

    try {
        it.read_extended_photos( extended_photos, var_name, false );
    } catch( const JsonError &e ) {
        debugmsg( "Error reading photos: %s", e.c_str() );
    }
    try { // if there is old photos format, append them; delete old and save new
        if( it.read_extended_photos( extended_photos, "CAMERA_NPC_PHOTOS", true ) ) {
            it.erase_var( "CAMERA_NPC_PHOTOS" );
            it.write_extended_photos( extended_photos, var_name );
        }
    } catch( const JsonError &e ) {
        debugmsg( "Error migrating old photo format: %s", e.c_str() );
    }

    for( const item::extended_photo_def &extended_photo : extended_photos ) {
        std::string menu_str = extended_photo.name;

        size_t index = menu_str.find( p.name );
        if( index != std::string::npos ) {
            menu_str.replace( index, p.name.length(), _( "You" ) );
        }

        descriptions.push_back( extended_photo.description );
        menu_str += " [" + photo_quality_name( extended_photo.quality ) + "]";
        menu_labels.push_back( std::move( menu_str ) );
    }

    const std::string menu_title = _( "Photos saved on camera:" );
    if( ccb::core::has_active_ui_prompt_hook() ) {
        std::vector<ccb::core::ui_prompt_option> options;
        options.reserve( menu_labels.size() );
        for( size_t i = 0; i < menu_labels.size(); ++i ) {
            options.push_back( { static_cast<int>( i ), std::to_string( i ), menu_labels[i], true } );
        }
        if( const std::optional<int> chosen = ccb::core::try_headless_choose(
                "iuse::show_photo_selection", menu_title, options, true ) ) {
            if( *chosen >= 0 && static_cast<size_t>( *chosen ) < descriptions.size() ) {
                const std::string &desc = descriptions[*chosen];
                ccb::core::try_headless_notify_popup( "iuse::show_photo_selection_desc", desc );
                add_msg( m_info, "%s", desc );
            }
        }
        return true;
    }

    uilist pmenu;
    pmenu.text = menu_title;
    for( size_t i = 0; i < menu_labels.size(); ++i ) {
        pmenu.addentry( static_cast<int>( i ), true, -1, menu_labels[i].c_str() );
    }

    int choice;
    do {
        pmenu.query();
        choice = pmenu.ret;

        if( choice < 0 ) {
            break;
        }
        popup( "%s", descriptions[choice].c_str() );

    } while( true );
    return true;
}

std::optional<int> iuse::view_photos( Character *p, item *it, const tripoint_bub_ms & )
{
    enum { c_photos, c_monsters };

    int choice = UILIST_CANCEL;
    const std::string view_title = _( "View which photos?" );
    if( ccb::core::has_active_ui_prompt_hook() ) {
        const std::vector<ccb::core::ui_prompt_option> options = {
            { c_photos, "general", _( "General" ), true },
            { c_monsters, "monsters", _( "Monsters" ), true },
        };
        if( const std::optional<int> chosen = ccb::core::try_headless_choose(
                "iuse::view_photos", view_title, options, true ) ) {
            choice = *chosen;
        }
    } else {
        uilist amenu;
        amenu.text = view_title;
        amenu.addentry( c_photos, true, 'g', _( "General" ) );
        amenu.addentry( c_monsters, true, 'm', _( "Monsters" ) );
        amenu.query();
        choice = amenu.ret;
    }

    if( c_photos == choice ) {
        show_photo_selection( *p, *it, "CAMERA_EXTENDED_PHOTOS" );
        return std::nullopt;
    } else if( c_monsters == choice ) {
        if( p->is_blind() ) {
            p->add_msg_if_player( _( "You can't see the camera screen, you're blind." ) );
            return 0;
        }

        std::vector<mtype_id> monster_photos;
        std::vector<std::string> menu_labels;
        std::vector<std::string> descriptions;

        std::istringstream f_mon( it->get_var( "CAMERA_MONSTER_PHOTOS" ) );
        std::string s;
        while( getline( f_mon, s, ',' ) ) {

            if( s.empty() ) {
                continue;
            }

            monster_photos.emplace_back( s );

            std::string menu_str;

            const monster dummy( monster_photos.back() );
            menu_str = dummy.name();
            descriptions.push_back( dummy.type->get_description() );

            getline( f_mon, s, ',' );
            const int quality = get_quality_from_string( s );

            menu_str += " [" + photo_quality_name( quality ) + "]";
            menu_labels.push_back( std::move( menu_str ) );
        }

        const std::string mon_title = _( "Your collection of monsters:" );
        if( ccb::core::has_active_ui_prompt_hook() ) {
            std::vector<ccb::core::ui_prompt_option> options;
            options.reserve( menu_labels.size() );
            for( size_t i = 0; i < menu_labels.size(); ++i ) {
                options.push_back( { static_cast<int>( i ), std::to_string( i ), menu_labels[i], true } );
            }
            if( const std::optional<int> chosen = ccb::core::try_headless_choose(
                    "iuse::view_monster_photos", mon_title, options, true ) ) {
                if( *chosen >= 0 && static_cast<size_t>( *chosen ) < descriptions.size() ) {
                    const std::string &desc = descriptions[*chosen];
                    ccb::core::try_headless_notify_popup( "iuse::view_monster_photo_desc", desc );
                    add_msg( m_info, "%s", desc );
                }
            }
            return std::nullopt;
        }

        uilist pmenu;
        pmenu.text = mon_title;
        for( size_t i = 0; i < menu_labels.size(); ++i ) {
            pmenu.addentry( static_cast<int>( i ), true, -1, menu_labels[i].c_str() );
        }

        int mon_choice;
        do {
            pmenu.query();
            mon_choice = pmenu.ret;

            if( mon_choice < 0 ) {
                break;
            }

            popup( "%s", descriptions[mon_choice].c_str() );

        } while( true );
        return std::nullopt;
    }
    return std::nullopt;
}

