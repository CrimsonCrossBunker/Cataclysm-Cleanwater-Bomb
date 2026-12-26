#include "domains/vehicles/radio_car_control.h"
#include "sim/world/choice_session.h"
#include "domains/dialogue/talker.h"
#include "domains/dialogue/dialogue.h"
#include "domains/iuse/iuse.h"
#include "domains/vehicles/vehicle_heating.h"

#include "domains/items/item_activation.h"
#include "activities/tool_activity_target.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <initializer_list>
#include <iterator>
#include <list>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/game/action.h"
#include "activities/actor_defs_common.h"
#include "activities/actor_defs_mining_daily.h"
#include "activities/actor_defs_study_loot.h"
#include "domains/character/avatar_action.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/character_id.h"
#include "domains/character/character_martial_arts.h"
#include "domains/worldgen/city.h"
#include "domains/systems/color.h"
#include "domains/crafting/construction.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/crafting.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/character/effect.h" // for weed_msg
#include "domains/systems/enums.h"
#include "domains/systems/event_bus.h"
#include "domains/combat/explosion.h"
#include "domains/map/field.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/systems/flat_set.h" // IWYU pragma: keep
#include "domains/systems/flexbuffer_json.h"
#include "activities/hacksaw_activity.h"
#include "domains/vehicles/vehicle_tool_use.h"
#include "domains/items/game_inventory.h"
#include "domains/items/handle_liquid.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/inventory.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_transformation.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "sim/behaviors/behavior_primitives.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/character/martialarts.h"
#include "domains/systems/messages.h"
#include "domains/systems/output_text.h"
#include "sim/session/sim_ui_marshal_port.h"
#include "domains/creatures/mongroup.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/options.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/map/point.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "domains/systems/sounds.h"
#include "domains/dialogue/speech.h"
#include "domains/character/stomach.h"
#include "domains/systems/string_formatter.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/text_snippets.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/type_id.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/game/viewer.h"
#include "domains/character/vitamin.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_gen.h"
#include "domains/worldgen/weather_type.h"

#include "domains/iuse/iuse_internal.h"
#include "domains/character/char_movement_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_reload.h"
#include "sim/world/world_runtime.h"
#include "domains/character/player_control.h"
#include "domains/character/character.h"
#include "domains/map/map.h"

static const efftype_id effect_contacts( "contacts" );
static const efftype_id effect_transition_contacts( "transition_contacts" );
static const itype_id itype_efile_map( "efile_map" );
static const json_character_flag json_flag_CANNOT_USE_COMPUTERS( "CANNOT_USE_COMPUTERS" );
static const json_character_flag json_flag_ENHANCED_VISION( "ENHANCED_VISION" );
static const json_character_flag json_flag_HYPEROPIC( "HYPEROPIC" );
static const trait_id trait_ILLITERATE( "ILLITERATE" );

using namespace ccb::internal::iuse_split;

void ccb::domains::items::ItemExtendedPhotoDef::deserialize( const JsonObject &obj )
{
    quality = obj.get_int( "quality" );
    name = obj.get_string( "name" );
    description = obj.get_string( "description" );
}

void ccb::domains::items::ItemExtendedPhotoDef::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "quality", quality );
    jsout.member( "name", name );
    jsout.member( "description", description );
    jsout.end_object();
}

namespace
{

void notify_efile_popup_or_msg( const ccb::sim::WorldRuntime *const world,
                                const char *const source, const std::string &msg )
{
    if( world != nullptr && world->can_invoke_interactive_choice() ) {
        ( void )world->invoke_interactive_choice(
            ccb::protocol::ChoiceSpec::notice( source, msg, msg, static_cast<int>( PF_GET_KEY ) ) );
        return;
    }
    ccb::sim::messages::push( world, m_info, "%s", msg );
}

drop_locations pick_efile_devices( Character *p, const item_location &used_edevice,
                                   const std::string &choice_id, const bool browse_equals,
                                   const bool auto_include_used, const bool unusable_only,
                                   const efile_action action )
{
    drop_locations out;
    if( p == nullptr || p->world() == nullptr || p->world()->active_map_context() == nullptr ) {
        throw std::logic_error( "pick_efile_devices requires bound WorldRuntime map context" );
    }
    map &here = p->world()->current_map();
    std::vector<item_location> candidates;
    std::vector<ccb::protocol::ChoiceOption> opts;
    const auto check_dev = [&]( const item_location & loc ) {
        if( !loc || !ccb::domains::items::is_estorage( *loc ) ||
            !loc->is_owned_by( *p, true ) || !p->sees( here, loc.pos_bub( here ) ) ) {
            return;
        }
        for( const pocket_data &pocket : loc->type->pockets ) {
            if( pocket.type == pocket_type::E_FILE_STORAGE && pocket.forbidden ) {
                return;
            }
        }
        if( loc->is_tool() && !ccb::domains::items::ammo_sufficient( *loc, p ) ) {
            return;
        }
        if( !auto_include_used && loc == used_edevice ) {
            return;
        }
        if( unusable_only && efile_activity_actor::edevice_has_use( loc.get_item() ) ) {
            return;
        }
        if( browse_equals != ccb::domains::items::is_browsed( *loc ) ) {
            return;
        }
        const efile_activity_actor::edevice_compatible compat =
            efile_activity_actor::edevices_compatible( used_edevice, loc );
        const bool fast_transfer =
            compat == efile_activity_actor::edevice_compatible::ECOMPAT_FAST;
        const bool compatible_check =
            ( action == efile_action::EF_BROWSE && browse_equals ) ||
            ( action == efile_action::EF_READ && fast_transfer ) ||
            compat != efile_activity_actor::edevice_compatible::ECOMPAT_NONE;
        if( !compatible_check ) {
            return;
        }
        if( ( action == efile_action::EF_MOVE_ONTO_THIS ||
              action == efile_action::EF_COPY_ONTO_THIS ) &&
            ( !ccb::domains::items::is_browsed( *loc ) ||
              ccb::domains::items::efiles( *loc ).empty() ) ) {
            return;
        }
        opts.push_back( { std::to_string( candidates.size() ), loc->tname(), true } );
        candidates.push_back( loc );
    };
    for( const item_location &cand : p->all_items_loc() ) {
        check_dev( cand );
    }
    for( const tripoint_bub_ms &pos : here.points_in_radius( p->pos_bub( here ), pickup_range ) ) {
        for( item &map_it : here.i_at( pos ) ) {
            check_dev( item_location( map_cursor( here, pos ), &map_it ) );
        }
    }
    if( candidates.empty() ) {
        const std::string action_name = efile_activity_actor::efile_action_name( action, false, true );
        notify_efile_popup_or_msg(
            p->world(), "iuse::efile_no_devices",
            string_format( _( "You have no eligible devices to %s." ), action_name ) );
        return out;
    }
    const bool single_select = action == efile_action::EF_READ ||
                               efile_activity_actor::efile_action_is_from( action );
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                p->world(),
                single_select
                ? ccb::protocol::ChoiceSpec::select_one(
                    choice_id, _( "Select storage device:" ), std::move( opts ) )
                : ccb::protocol::ChoiceSpec::select_many(
                    choice_id, _( "Select storage devices:" ), std::move( opts ) ) );
    if( ans && !ans->cancelled ) {
        if( single_select ) {
            if( ans->selected_index && *ans->selected_index >= 0 &&
                static_cast<std::size_t>( *ans->selected_index ) < candidates.size() ) {
                out.emplace_back( candidates[*ans->selected_index], 1 );
            }
        } else {
            for( const int idx : ans->selected_indices ) {
                if( idx >= 0 && static_cast<std::size_t>( idx ) < candidates.size() ) {
                    out.emplace_back( candidates[idx], 1 );
                }
            }
        }
    }
    return out;
}

drop_locations pick_efile_items( const Character *p, const std::string &choice_id,
                                 const std::vector<item_location> &sources,
                                 const efile_action action )
{
    drop_locations out;
    const bool copying = action == efile_action::EF_COPY_FROM_THIS ||
                         action == efile_action::EF_COPY_ONTO_THIS;
    std::vector<item_location> candidates;
    std::vector<ccb::protocol::ChoiceOption> opts;
    for( item_location dev : sources ) {
        if( !dev ) {
            continue;
        }
        for( item *ef : ccb::domains::items::efiles( *dev ) ) {
            if( ef != nullptr && ( !copying || ccb::domains::items::is_ecopiable( *ef ) ) ) {
                opts.push_back( { std::to_string( candidates.size() ), ef->tname(), true } );
                candidates.emplace_back( dev, ef );
            }
        }
    }
    if( candidates.empty() ) {
        const std::string action_name = efile_activity_actor::efile_action_name( action, false, true );
        notify_efile_popup_or_msg(
            p != nullptr ? p->world() : nullptr, "iuse::efile_no_files",
            string_format( _( "You have no files to %s." ), action_name ) );
        return out;
    }
    ccb::sim::WorldRuntime *const world = p != nullptr ? p->world() : nullptr;
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                world,
                ccb::protocol::ChoiceSpec::select_many(
                    choice_id, _( "Select files:" ), std::move( opts ) ) );
    if( ans && !ans->cancelled ) {
        for( const int idx : ans->selected_indices ) {
            if( idx >= 0 && static_cast<std::size_t>( idx ) < candidates.size() ) {
                out.emplace_back( candidates[idx], 1 );
            }
        }
    }
    return out;
}

void read_efile_from_device( Character *p, const item_location &used_edevice,
                             const bool edevice_selection )
{
    item_location edevice = used_edevice;
    if( !( p != nullptr && p->world() != nullptr && p == &p->world()->player() ) ) {
        if( p == nullptr || !( p->world() != nullptr &&
                               p->world()->controls() != nullptr ? p->world()->controls()->controlled(
                                   *p ) : p->has_native_player_control() ) ) {
            debugmsg( "NPC attempted to read e-file; not yet supported" );
        }
        return;
    }
    if( edevice_selection ) {
        drop_locations edevices = pick_efile_devices(
                                      p, used_edevice, "iuse::manage_efiles_read_dev", true, false, true,
                                      efile_action::EF_READ );
        if( edevices.empty() ) {
            return;
        }
        edevice = edevices.front().first;
    }
    drop_locations efiles = pick_efile_items(
                                p, "iuse::manage_efiles_read_file", { edevice }, efile_action::EF_READ );
    if( !efiles.empty() ) {
        item_location current_efile = efiles.back().first;
        p->use( current_efile );
    } else {
        ccb::sim::messages::push( ( p != nullptr ? p->world() : nullptr ),  m_info,
                                  _( "This device has no files!" ) );
    }
}

enum efile_menu_choice {
    efd_invalid, efd_browse, efd_read_this, efd_read_external, efd_move_off_this,
    efd_move_onto_this, efd_combo_bm, efd_copy_onto_this, efd_copy_from_this,
    efd_wipe, efd_read_all_map_caches
};

int query_efile_operation( const Character *p, const item_location &used_edevice )
{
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
    if( ccb::domains::items::is_browsed( *( used_edevice ) ) ) {
        const std::vector<const item *> device_efiles = ccb::domains::items::efiles( *( used_edevice ) );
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

    std::vector<ccb::protocol::ChoiceOption> efile_options;
    efile_options.reserve( menu_opts.size() );
    for( const efile_menu_opt &opt : menu_opts ) {
        efile_options.push_back( { std::to_string( opt.retval ), opt.label, opt.enabled } );
    }
    ccb::sim::WorldRuntime *const world = p != nullptr ? p->world() : nullptr;
    const ccb::protocol::ChoiceAnswer *const op_ans = ccb::sim::ChoiceSession::query_active(
                world,
                ccb::protocol::ChoiceSpec::select_one(
                    "iuse::manage_efiles", _( "Select operation:" ), std::move( efile_options ) ) );
    if( op_ans && !op_ans->cancelled && op_ans->selected_index && *op_ans->selected_index >= 0 &&
        static_cast<std::size_t>( *op_ans->selected_index ) < menu_opts.size() &&
        menu_opts[*op_ans->selected_index].enabled ) {
        return menu_opts[*op_ans->selected_index].retval;
    }
    return -1;
}

bool dispatch_efile_menu_choice( Character *p, item_location &used_edevice,
                                 const int choice, efile_action &new_action, efile_combo &new_combo )
{
    switch( choice ) {
        case efd_combo_bm:
            new_action = efile_action::EF_BROWSE;
            new_combo = efile_combo::COMBO_MOVE_ONTO_BROWSE;
            return true;
        case efd_browse:
            new_action = efile_action::EF_BROWSE;
            return true;
        case efd_read_this:
            read_efile_from_device( p, used_edevice, false );
            return false;
        case efd_read_external:
            read_efile_from_device( p, used_edevice, true );
            return false;
        case efd_read_all_map_caches:
            if( ( p->world() != nullptr &&
                  p->world()->controls() != nullptr ? p->world()->controls()->controlled(
                      *p ) : p->has_native_player_control() ) ) {
                for( item *efile : ccb::domains::items::efiles( *( used_edevice ) ) ) {
                    if( efile->typeId() == itype_efile_map && efile->get_var( "map_cache" ) != "read" ) {
                        p->use( item_location( used_edevice, efile ) );
                    }
                }
            } else {
                debugmsg( "NPC attempted to read e-file; not yet supported" );
            }
            return false;
        case efd_move_onto_this:
            new_action = efile_action::EF_MOVE_ONTO_THIS;
            return true;
        case efd_move_off_this:
            new_action = efile_action::EF_MOVE_FROM_THIS;
            return true;
        case efd_copy_onto_this:
            new_action = efile_action::EF_COPY_ONTO_THIS;
            return true;
        case efd_copy_from_this:
            new_action = efile_action::EF_COPY_FROM_THIS;
            return true;
        case efd_wipe:
            new_action = efile_action::EF_WIPE;
            return true;
        default:
            return false;
    }
}

} // namespace

std::optional<int> iuse::efiledevice( Character *p, item *it, const tripoint_bub_ms & )
{
    if( !( p != nullptr && p->world() != nullptr && p == &p->world()->player() ) ||
        ccb::domains::character::cant_do_mounted( *( p ) ) ||
        p->cant_do_underwater() ) {
        return std::nullopt;
    }
    if( p->has_flag( json_flag_CANNOT_USE_COMPUTERS ) ) {
        p->add_msg_if_player( m_info,
                              _( "You push some buttons but have no idea how to get it to work." ) );
        return std::nullopt;
    }
    ccb::sim::behaviors::AppliancePreflightInput pf;
    pf.illiterate = p->has_trait( trait_ILLITERATE );
    pf.farsighted_uncorrected = p->has_flag( json_flag_HYPEROPIC ) &&
                                !p->worn_with_flag( flag_FIX_FARSIGHT ) &&
                                !p->has_effect( effect_contacts ) &&
                                !p->has_effect( effect_transition_contacts ) &&
                                !p->has_flag( json_flag_ENHANCED_VISION );
    const ccb::sim::behaviors::ApplianceRejectReason pf_res =
        ccb::sim::behaviors::evaluate_appliance_preflight( pf );
    if( pf_res == ccb::sim::behaviors::ApplianceRejectReason::illiterate ) {
        p->add_msg_if_player( m_info, _( "You can't read a computer screen." ) );
        return std::nullopt;
    }
    if( pf_res == ccb::sim::behaviors::ApplianceRejectReason::vision_impaired ) {
        p->add_msg_if_player( m_info,
                              _( "You'll need to put on reading glasses before you can see the screen." ) );
        return std::nullopt;
    }

    const ccb::sim::session::ScopedModalUiSession modal_ui_guard;
    item_location used_edevice( *p, it );
    const int choice = query_efile_operation( p, used_edevice );
    efile_action new_action = efile_action::EF_INVALID;
    efile_combo new_combo = efile_combo::COMBO_NONE;

    if( !dispatch_efile_menu_choice( p, used_edevice, choice, new_action, new_combo ) ) {
        return std::nullopt;
    }

    const bool auto_include_used_device = !efile_activity_actor::efile_action_exclude_used(
            new_action );
    const bool not_browsing = new_action != efile_action::EF_BROWSE;
    drop_locations processed_devices = pick_efile_devices(
                                           p, used_edevice, "iuse::manage_efiles_devs",
                                           not_browsing, auto_include_used_device, false, new_action );
    if( processed_devices.empty() ) {
        return std::nullopt;
    }

    std::vector<item_location> processed_edevices_locs;
    for( const drop_location &drop : processed_devices ) {
        for( int i = 0; i < drop.second; i++ ) {
            processed_edevices_locs.emplace_back( drop.first );
        }
    }

    std::vector<item_location> selected_efiles;
    if( not_browsing ) {
        const std::vector<item_location> &file_sources =
            efile_activity_actor::efile_action_is_from( new_action )
            ? std::vector<item_location> { used_edevice }
            :
            processed_edevices_locs;
        drop_locations efiles = pick_efile_items( p, "iuse::manage_efiles_files", file_sources,
                                new_action );
        if( efiles.empty() ) {
            return std::nullopt;
        }
        for( const drop_location &drop : efiles ) {
            selected_efiles.emplace_back( drop.first );
        }
    } else {
        for( item_location edevice : processed_edevices_locs ) {
            for( item *efile : ccb::domains::items::efiles( *( edevice ) ) ) {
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
bool ccb::domains::items::read_extended_photos( const item &item_self,
        std::vector<item::extended_photo_def> &extended_photos,
        std::string_view var_name, bool insert_at_begin )
{
    bool result = false;
    std::optional<JsonValue> json_opt = json_loader::from_string_opt( item_self.get_var( var_name ) );
    if( !json_opt.has_value() ) {
        return result;
    }
    JsonValue &json = *json_opt;
    if( insert_at_begin ) {
        std::vector<item::extended_photo_def> temp_vec;
        result = json.read( temp_vec );
        extended_photos.insert( std::begin( extended_photos ), std::begin( temp_vec ),
                                std::end( temp_vec ) );
    } else {
        result = json.read( extended_photos );
    }
    return result;
}

// throws exception
void ccb::domains::items::write_extended_photos( item &item_self,
        const std::vector<item::extended_photo_def> &extended_photos,
        const std::string &var_name )
{
    std::ostringstream extended_photos_data;
    JsonOut json( extended_photos_data );
    json.write( extended_photos );
    item_self.set_var( var_name, extended_photos_data.str() );
    item_self.set_var( var_name + "_count", static_cast<int>( extended_photos.size() ) );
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
        ccb::domains::items::read_extended_photos( it,  extended_photos, var_name, false );
    } catch( const JsonError &e ) {
        debugmsg( "Error reading photos: %s", e.c_str() );
    }
    try { // if there is old photos format, append them; delete old and save new
        if( ccb::domains::items::read_extended_photos( it,  extended_photos, "CAMERA_NPC_PHOTOS", true ) ) {
            it.erase_var( "CAMERA_NPC_PHOTOS" );
            ccb::domains::items::write_extended_photos( it,  extended_photos, var_name );
        }
    } catch( const JsonError &e ) {
        debugmsg( "Error migrating old photo format: %s", e.c_str() );
    }

    for( const item::extended_photo_def &extended_photo : extended_photos ) {
        std::string menu_str = extended_photo.name;

        size_t index = menu_str.find( p.identity().name );
        if( index != std::string::npos ) {
            menu_str.replace( index, p.identity().name.length(), _( "You" ) );
        }

        descriptions.push_back( extended_photo.description );
        menu_str += " [" + photo_quality_name( extended_photo.quality ) + "]";
        menu_labels.push_back( std::move( menu_str ) );
    }

    std::vector<ccb::protocol::ChoiceOption> photo_opts;
    photo_opts.reserve( menu_labels.size() );
    for( std::size_t i = 0; i < menu_labels.size(); ++i ) {
        photo_opts.push_back( { std::to_string( i ), menu_labels[i], true } );
    }
    const ccb::protocol::ChoiceAnswer *const photo_ans = ccb::sim::ChoiceSession::query_active(
                p.world(),
                ccb::protocol::ChoiceSpec::select_one(
                    "iuse::show_photo_selection", _( "Photos saved on camera:" ),
                    std::move( photo_opts ) ) );
    if( photo_ans && !photo_ans->cancelled && photo_ans->selected_index &&
        *photo_ans->selected_index >= 0 &&
        static_cast<std::size_t>( *photo_ans->selected_index ) < descriptions.size() ) {
        p.add_msg_if_player( m_info, "%s", descriptions[*photo_ans->selected_index] );
    }
    return true;
}

std::optional<int> iuse::view_photos( Character *p, item *it, const tripoint_bub_ms & )
{
    enum { c_photos, c_monsters };

    std::vector<ccb::protocol::ChoiceOption> view_options = {
        { "general", _( "General" ), true },
        { "monsters", _( "Monsters" ), true },
    };
    ccb::sim::WorldRuntime *const world = p != nullptr ? p->world() : nullptr;
    const ccb::protocol::ChoiceAnswer *const view_ans = ccb::sim::ChoiceSession::query_active(
                world,
                ccb::protocol::ChoiceSpec::select_one(
                    "iuse::view_photos", _( "View which photos?" ), std::move( view_options ) ) );
    const int choice = ( view_ans && !view_ans->cancelled && view_ans->selected_index )
                       ? *view_ans->selected_index : -1;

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

        std::vector<ccb::protocol::ChoiceOption> mon_opts;
        mon_opts.reserve( menu_labels.size() );
        for( std::size_t i = 0; i < menu_labels.size(); ++i ) {
            mon_opts.push_back( { std::to_string( i ), menu_labels[i], true } );
        }
        const ccb::protocol::ChoiceAnswer *const mon_ans = ccb::sim::ChoiceSession::query_active(
                    world,
                    ccb::protocol::ChoiceSpec::select_one(
                        "iuse::view_monster_photos", _( "Your collection of monsters:" ),
                        std::move( mon_opts ) ) );
        if( mon_ans && !mon_ans->cancelled && mon_ans->selected_index &&
            *mon_ans->selected_index >= 0 &&
            static_cast<std::size_t>( *mon_ans->selected_index ) < descriptions.size() ) {
            p->add_msg_if_player( m_info, "%s", descriptions[*mon_ans->selected_index] );
        }
        return std::nullopt;
    }
    return std::nullopt;
}

