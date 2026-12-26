#include "domains/items/game_inventory.h"

#include "legacy_frontends/imgui/cata_imgui.h"
#include "domains/systems/coordinates.h"
#include <imgui/imgui.h>
#include <algorithm>
#include <array>
#include <bitset>
#include <climits>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <iterator>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "activities/actor_defs_common.h"
#include "activities/actor_defs_mining_daily.h"
#include "activities/actor_defs_study_loot.h"
#if defined(__ANDROID__)
    #include "legacy_frontends/menus/android_native_ui.h"
    #include "core/android_ui_mode.h"
    #include "legacy_frontends/menus/ui_profile.h" // IWYU pragma: keep
#endif
#include "domains/items/auto_pickup.h"
#include "avatar.h"
#include "domains/character/avatar_action.h"
#include "domains/camp/basecamp.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_id.h"
#include "domains/map/clzones.h"
#include "domains/systems/color.h"
#include "domains/items/contents_change_handler.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/cuboid_rectangle.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "legacy_frontends/frontend_lifecycle.h"
#include "legacy_frontends/game_windows.h"
#include "legacy_frontends/map_draw_ui.h"
#include "legacy_frontends/menus/creature_ui.h"
#include "legacy_frontends/menus/game_inventory_ui.h"
#include "legacy_frontends/menus/game_tile_info_ui.h"
#include "legacy_frontends/menus/legacy_prompt_helpers.h"
#include "legacy_frontends/ui_prompt_hook.h"
#include "legacy_frontends/zone_manager_ui.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/systems/display.h"
#include "domains/character/character_actions.h"
#include "domains/game/game_internal.h"
#include "domains/game/world_ops.h"
#include "domains/items/item_sub_internal.h"
#include "domains/systems/enums.h"
#include "domains/items/flag.h"
#include "domains/systems/flat_set.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/game/sim_world.h"
#include "game.h"
#include "legacy_frontends/menus/choice_spec_ui.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/game_constants.h"
#include "domains/items/gunmod_ui.h"
#include "legacy_frontends/input/input.h"
#include "legacy_frontends/input/input_context.h"
#include "domains/systems/input_enums.h"
#include "legacy_frontends/menus/input_popup.h"
#include "domains/items/inventory.h"
#include "legacy_frontends/menus/inventory_ui.h"
#include "item.h"
#include "domains/items/item_action.h"
#include "domains/items/item_category.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_insert.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/iteminfo_query.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/systems/json.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "session/multiplayer/mp_client_conn.h"
#include "session/multiplayer/mp_equipment.h"
#include "session/multiplayer/mp_gamestate.h"
#include "session/multiplayer/mp_inventory_activity.h"
#include "session/multiplayer/mp_unload.h"
#include "domains/creatures/mtype.h"
#include "domains/npc/npctrade.h"
#include "domains/systems/options.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/systems/overmapbuffer.h"
#include "legacy_frontends/menus/panels.h"
#include "domains/items/pickup.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "legacy_frontends/menus/popup.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "domains/character/skill.h"
#include "domains/systems/sounds.h"
#include "domains/character/stomach.h"
#include "domains/systems/string_formatter.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/text.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "legacy_frontends/menus/ui_extended_description.h"
#include "legacy_frontends/menus/ui_helpers.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/menus/uilist.h"
#include "legacy_frontends/uistate.h"
#include "domains/systems/units.h"
#include "domains/systems/units_utility.h"
#include "domains/systems/value_ptr.h"
#include "domains/game/view_action.h"
#include "domains/character/vitamin.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/world_ui_session.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_display_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_vision_ops.h"

#include "legacy_frontends/menus/game_inventory_internal.h"
static const skill_id skill_computer( "computer" );

using ccb::legacy_frontends::menus::game_inv_detail::good_bad_none;
using ccb::legacy_frontends::menus::game_inv_detail::highlight_good_bad_none;
using ccb::legacy_frontends::menus::game_inv_detail::inv_internal;
using ccb::legacy_frontends::menus::game_inv_detail::inv_internal_multi;
using ccb::legacy_frontends::menus::game_inv_detail::pickup_inventory_preset;

namespace
{
class read_inventory_preset: public pickup_inventory_preset
{
    public:
        explicit read_inventory_preset( const Character &you ) : pickup_inventory_preset( you ),
            you( you ) {
            std::string unknown = _( "<color_dark_gray>?</color>" );

            append_cell( [ this, &you, unknown ]( const item_location & loc ) -> std::string {
                if( loc->type->can_use( "MA_MANUAL" ) ) {
                    return _( "martial arts" );
                }
                if( !is_known( loc ) ) {
                    return unknown;
                }
                const islot_book &book = get_book( loc );
                if( book.skill ) {
                    const SkillLevel &skill = you.get_skill_level_object( book.skill );
                    if( skill.can_train() ) {
                        //~ %1$s: book skill name, %2$d: book skill level, %3$d: player skill level
                        return string_format( pgettext( "skill", "%1$s to %2$d (%3$d)" ), book.skill->name(), book.level,
                                              skill.knowledgeLevel() );
                    }
                }
                return std::string();
            }, _( "TRAINS (CURRENT)" ), unknown );

            append_cell( [ this, unknown ]( const item_location & loc ) -> std::string {
                if( !is_known( loc ) ) {
                    return unknown;
                }
                const islot_book &book = get_book( loc );
                const int unlearned = book.recipes.size() - get_known_recipes( book );

                return unlearned > 0 ? std::to_string( unlearned ) : std::string();
            }, _( "RECIPES" ), unknown );
            append_cell( [ this, &you, unknown ]( const item_location & loc ) -> std::string {
                if( !is_known( loc ) ) {
                    return unknown;
                }
                return good_bad_none( ccb::domains::character::book_fun_for( you,  *loc, you ) );
            }, _( "FUN" ), unknown );

            append_cell( [ this, &you, unknown ]( const item_location & loc ) -> std::string {
                if( !is_known( loc ) ) {
                    return unknown;
                }
                std::vector<std::string> dummy;

                const Character *reader = ccb::domains::character::get_book_reader( you,  *loc, dummy );
                if( reader == nullptr ) {
                    return std::string();  // Just to make sure
                }
                return game_menus::inv::read_chapter_time( you, *loc, *reader );
            }, _( "CHAPTER IN" ), unknown );
        }

        bool is_shown( const item_location &loc ) const override {
            const item_location p_loc = loc.parent_item();
            return ( loc->is_book() || loc->type->can_use( "learn_spell" ) ) &&
                   ( !p_loc || ( !ccb::domains::items::is_estorage( *( p_loc ) ) ||
                                 ccb::domains::items::is_estorage_usable( *( p_loc ),  you ) ) );
        }

        std::string get_denial( const item_location &loc ) const override {
            std::vector<std::string> denials;
            if( ( ccb::domains::character::get_book_reader( you,  *loc, denials ) == nullptr &&
                  !denials.empty() &&
                  !loc->type->can_use( "learn_spell" ) ) ) {
                return denials.front();
            }
            return pickup_inventory_preset::get_denial( loc.is_efile() ? loc.parent_item() : loc );
        }

        std::function<bool( const inventory_entry & )> get_filter( const std::string &filter ) const
        override {
            auto base_filter = pickup_inventory_preset::get_filter( filter );

            return [this, base_filter, filter]( const inventory_entry & e ) {
                if( base_filter( e ) ) {
                    return true;
                }

                if( !is_known( e.any_item() ) ) {
                    return false;
                }

                const islot_book &book = get_book( e.any_item() );
                if( book.skill && you.get_skill_level_object( book.skill ).can_train() ) {
                    return lcmatch( book.skill->name(), filter );
                }

                return false;
            };
        }

        bool sort_compare( const inventory_entry &lhs, const inventory_entry &rhs ) const override {
            const bool base_sort = inventory_selector_preset::sort_compare( lhs, rhs );

            const bool known_a = is_known( lhs.any_item() );
            const bool known_b = is_known( rhs.any_item() );

            if( !known_a || !known_b ) {
                return ( !known_a && !known_b ) ? base_sort : !known_a;
            }

            const islot_book &book_a = get_book( lhs.any_item() );
            const islot_book &book_b = get_book( rhs.any_item() );

            if( !book_a.skill && !book_b.skill ) {
                return ( book_a.fun == book_b.fun ) ? base_sort : book_a.fun > book_b.fun;
            } else if( !book_a.skill || !book_b.skill ) {
                return static_cast<bool>( book_a.skill );
            }

            const bool train_a = you.get_knowledge_level( book_a.skill ) < book_a.level;
            const bool train_b = you.get_knowledge_level( book_b.skill ) < book_b.level;

            if( !train_a || !train_b ) {
                return ( !train_a && !train_b ) ? base_sort : train_a;
            }

            return base_sort;
        }

        nc_color get_color( const inventory_entry &entry ) const override {
            return entry.is_item() ? ccb::domains::items::color_in_inventory( *( entry.any_item() ),
                    &you ) : c_magenta;
        }

    private:
        const islot_book &get_book( const item_location &loc ) const {
            return *loc->type->book;
        }

        bool is_known( const item_location &loc ) const {
            return get_avatar().has_identified( loc->typeId() );
        }

        int get_known_recipes( const islot_book &book ) const {
            int res = 0;
            for( const islot_book::recipe_with_description_t &elem : book.recipes ) {
                if( you.knows_recipe( elem.recipe ) ) {
                    ++res; // If the player knows it, they recognize it even if it's not clearly stated.
                }
            }
            return res;
        }

        const Character &you;
};

class ebookread_inventory_preset : public read_inventory_preset
{
    private:
        const Character &you;
    public:
        explicit ebookread_inventory_preset( const Character &you ) : read_inventory_preset( you ),
            you( you ) {
        }
        std::string get_denial( const item_location &loc ) const override {
            std::vector<std::string> denials;
            if( ccb::domains::character::get_book_reader( you,  *loc, denials ) == nullptr &&
                !denials.empty() &&
                !loc->type->can_use( "learn_spell" ) ) {
                return denials.front();
            }
            return std::string();
        }
};
} // namespace

item_location game_menus::inv::read( Character &you )
{
    const std::string msg = &you == &get_avatar() ?
                            string_format( _( "%1$s have nothing to read." ), you.disp_name( false, true ) ) :
                            string_format( _( "%1$s has nothing to read." ), you.disp_name( false, true ) );
    return inv_internal( you, read_inventory_preset( you ), _( "Read" ), 1, msg, "", item_location(),
                         true );
}

item_location game_menus::inv::ebookread( Character &you, item_location &ereader )
{
    const std::string none_message =
        &you == &get_avatar() ?
        string_format( _( "%1$s have nothing to read." ), you.disp_name( false, true ) ) :
        string_format( _( "%1$s has nothing to read." ), you.disp_name( false, true ) );

    const ebookread_inventory_preset preset( you );
    inventory_pick_selector inv_s( you, preset );

    inv_s.set_title( _( "Read" ) );
    inv_s.set_display_stats( false );

    inv_s.clear_items();
    inv_s.add_contained_ebooks( ereader );

    if( inv_s.empty() ) {
        popup( none_message, PF_GET_KEY );
        return item_location();
    }

    item_location location = inv_s.execute();

    return location;
}

drop_locations game_menus::inv::ebooksave( Character &who, item_location &ereader )
{
    std::set<itype_id> already_saved;
    for( const item *efile : ccb::domains::items::efiles( *( ereader ) ) ) {
        if(
            ccb::domains::items::is_estorable( *( efile ) ) &&
            ccb::domains::items::is_ecopiable( *( efile ) )
            //already_saved.find(ebook->typeId()) == already_saved.end()
        ) {
            already_saved.insert( efile->typeId() );
        }
    }

    const inventory_filter_preset preset( [&who, &already_saved]( const item_location & loc ) {

        return ( loc->is_owned_by( who, true ) &&
                 ccb::domains::items::is_estorable( *( loc ) ) &&
                 ccb::domains::items::is_ecopiable( *( loc ) ) &&
                 !already_saved.count( loc->typeId() ) );
    } );

    const int available_charges = ereader->ammo_remaining( );
    auto make_raw_stats = [&available_charges, &ereader](
                              const std::vector<std::pair<item_location, int>> &locs
    ) {
        std::vector<item_location> books;
        books.reserve( locs.size() );
        for( const auto &pair : locs ) {
            books.push_back( pair.first );
        }
        const int required_charges = ebooksave_activity_actor::required_charges( books, ereader );
        const time_duration required_time = ebooksave_activity_actor::required_time( books );
        auto int_to_str = []( int val ) -> std::string {
            return string_format( "%d", val );
        };
        const std::string charges = string_join( display_stat( "", required_charges,
                                    available_charges,
                                    int_to_str ), "" );
        const std::string time = colorize( to_string( required_time, true ),
                                           c_light_gray );
        using stats = inventory_selector::stats;
        return inventory_selector::convert_stats_to_header_stats( stats{{
                {{ _( "Charges" ), charges }},
                {{ _( "Estimated time" ), time }}
            }} );
    };

    inventory_multiselector inv_s( who, preset, _( "SELECT BOOKS TO SCAN" ),
                                   make_raw_stats, /*allow_select_contained=*/true );
    inv_s.add_character_items( who );
    inv_s.add_nearby_items( pickup_range );
    inv_s.remove_duplicate_itypes( true );
    inv_s.set_title( _( "Scan which books?" ) );
    if( inv_s.empty() ) {
        popup( std::string( _( "You have no books to scan." ) ), PF_GET_KEY );
        return drop_locations();
    }
    return inv_s.execute();
}

drop_locations game_menus::inv::edevice_select( Character &who, item_location &used_edevice,
        bool browse_equals, bool auto_include_used_edevice, bool unusable_only, efile_action action )
{
    const map &here = get_map();

    const inventory_filter_preset preset( [&]( const item_location & loc ) {
        //make sure this is an edevice before we make edevice calls
        if( ccb::domains::items::is_estorage( *( loc ) ) && loc->is_owned_by( who, true ) &&
            who.sees( here, loc.pos_bub( here ) ) ) {
            efile_activity_actor::edevice_compatible compat =
                efile_activity_actor::edevices_compatible( used_edevice, loc );
            bool is_tool_has_charge = !loc->is_tool() ||
                                      ccb::domains::items::ammo_sufficient( *( loc ),  &who );
            bool used_edevice_check = auto_include_used_edevice || loc != used_edevice;
            bool has_use_check = !unusable_only || !efile_activity_actor::edevice_has_use( loc.get_item() );
            bool browsed_equal_check = browse_equals == ccb::domains::items::is_browsed( *( loc ) );
            bool fast_transfer = compat == efile_activity_actor::edevice_compatible::ECOMPAT_FAST;
            bool no_files_check = !( action == EF_MOVE_ONTO_THIS || action == EF_COPY_ONTO_THIS )
                                  || ( ccb::domains::items::is_browsed( *( loc ) ) &&
                                       !ccb::domains::items::efiles( *( loc ) ).empty() );
            bool compatible_check = ( action == EF_BROWSE && browse_equals ) ||
                                    //if browsing, no compatibility check
                                    ( action == EF_READ && fast_transfer ) || //if reading, only fast-compatible edevices
                                    compat != efile_activity_actor::edevice_compatible::ECOMPAT_NONE; //otherwise, any compatible edevice
            bool is_not_forbidden = true;
            for( const pocket_data &pocket : loc->type->pockets ) {
                if( pocket.type == pocket_type::E_FILE_STORAGE && pocket.forbidden ) {
                    is_not_forbidden = false;
                }
            }

            bool preset_bool = is_tool_has_charge &&
                               used_edevice_check &&
                               has_use_check &&
                               browsed_equal_check &&
                               compatible_check &&
                               no_files_check &&
                               is_not_forbidden;
            if( preset_bool ) {
                add_msg_debug( debugmode::DF_ACT_EBOOK, string_format( "found edevice %s", loc->display_name() ) );
            }
            return preset_bool;
        }
        return false;
    } );

    const std::string action_name = efile_activity_actor::efile_action_name( action, false, true );
    const std::string used_device_name = efile_activity_actor::efile_action_exclude_used( action ) ?
                                         string_format( _( " (using %s)?" ), used_edevice->display_name() ) :
                                         "?";
    const std::string inv_title = action_name + _( " which device" ) + used_device_name;

    if( action == EF_READ || efile_activity_actor::efile_action_is_from( action ) ) {
        inventory_pick_selector select_one_edevice( who, preset );
        select_one_edevice.add_character_items( who );
        select_one_edevice.add_nearby_items( pickup_range );
        select_one_edevice.set_title( inv_title );
        if( select_one_edevice.empty() ) {
            popup( string_format( _( "You have no eligible devices to %s." ), action_name ), PF_GET_KEY );
            return drop_locations();
        }
        drop_locations returned_device;
        item_location selected_device = select_one_edevice.execute();
        if( selected_device ) {
            returned_device.emplace_back( selected_device, 1 );
        }
        return returned_device;
    } else {
        inventory_multiselector inv_s( who, preset, string_format( _( "Select devices to %s" ),
                                       action_name ) );
        inv_s.add_character_items( who );
        inv_s.add_nearby_items( pickup_range );
        inv_s.set_title( inv_title );
        if( inv_s.empty() ) {
            popup( string_format( _( "You have no eligible devices to %s." ), action_name ), PF_GET_KEY );
            return drop_locations();
        }
        return inv_s.execute();
    }
}

drop_locations game_menus::inv::efile_select( Character &who, item_location &used_edevice,
        const std::vector<item_location> &target_edevices, efile_action action, bool from_used_edevice )
{
    item_location to_edevice = used_edevice;
    std::vector<item_location> from_edevices = target_edevices;

    if( from_used_edevice ) {
        //swap targets if this is a "from" action
        to_edevice = target_edevices.front();
        from_edevices = { used_edevice };
    }

    item_location external_transfer_edevice;
    bool copying = action == EF_COPY_FROM_THIS || action == EF_COPY_ONTO_THIS;
    bool wiping = action == EF_WIPE;

    const inventory_filter_preset preset( [&copying]( const item_location & loc ) {
        return loc.is_efile() && ( !copying || ccb::domains::items::is_ecopiable( *( loc ) ) );
    } );

    const int available_charges = to_edevice->ammo_remaining( );
    auto make_raw_stats = [&]( const std::vector<std::pair<item_location, int>> &locs ) {
        std::vector<item_location> efiles;
        efiles.reserve( locs.size() );
        for( const auto &drop : locs ) {
            for( int i = 0; i < drop.second; i++ ) {
                efiles.emplace_back( drop.first );
            }
        }
        time_duration required_time = efile_activity_actor::total_processing_time( used_edevice,
                                      target_edevices, efiles,
                                      action, who, who.get_skill_level( skill_computer ) < 1 );
        units::ememory total_memory;
        bool edevice_slow_transfer = false;
        for( const item_location &efile : efiles ) {
            item_location efile_parent_device = efile.parent_item();
            if( !wiping ) {
                if( efile_activity_actor::edevices_compatible( to_edevice, efile_parent_device ) !=
                    efile_activity_actor::edevice_compatible::ECOMPAT_FAST ) {
                    if( !efile_activity_actor::find_external_transfer_estorage( who, efile,
                            to_edevice, efile_parent_device ) ) {
                        edevice_slow_transfer = true;
                    }
                }
            }
            efile_transfer transfer( to_edevice, efile_parent_device );
            required_time += efile_activity_actor::efile_processing_time( efile, transfer, action,
                             who, who.get_skill_level( skill_computer ) < 1 );
            total_memory += ccb::domains::items::ememory_size( *( efile ) );
        }
        const int required_charges = required_time / efile_activity_actor::charge_per_transfer_time;

        auto int_to_str = []( int val ) -> std::string {
            return string_format( "%d", val );
        };
        const units::ememory memory_max = wiping ? ccb::domains::items::total_ememory( *( to_edevice ) ) :
                                          ccb::domains::items::remaining_ememory( *( to_edevice ) );
        const bool over_memory_limit = total_memory > memory_max;
        std::string total_memory_str = units::display( total_memory );
        const std::string ememory = string_format( "%s / %s", over_memory_limit ?
                                    colorize( total_memory_str, c_red ) : total_memory_str, units::display( memory_max ) );
        const std::string charges = string_join( display_stat( "", required_charges,
                                    available_charges,
                                    int_to_str ), "" );
        const std::string time_label = !edevice_slow_transfer ?
                                       _( "Estimated time:" ) :
                                       colorize( _( "Estimated time (slow!):" ), c_yellow );
        const std::string time = colorize( to_string( required_time, true ),
                                           c_light_gray );
        return inventory_selector::convert_stats_to_header_stats( inventory_selector::stats{ {
                {{ _( "Processed / Available Memory: " ), ememory }},
                {{ _( "Charges" ), charges }},
                {{ time_label, time}}
            } } );
    };

    std::string action_name = efile_activity_actor::efile_action_name( action );

    if( action == EF_READ ) {
        inventory_pick_selector select_one_file( who, preset );
        select_one_file.add_contained_efiles( used_edevice );
        select_one_file.set_title( action_name + _( " which files?" ) );
        if( select_one_file.empty() ) {
            return drop_locations();
        }
        return { { select_one_file.execute(), 1 } };
    }
    inventory_multiselector select_multiple_efiles( who, preset, _( "Files selected:" ),
            make_raw_stats, /*allow_select_contained=*/true );
    if( !wiping ) {
        select_multiple_efiles.set_hint(
            _( "Using two devices without high-speed compatibility will result in longer transfer times.\nHaving an external storage device compatible with both devices can avoid this." ) );
    }
    for( item_location loc : from_edevices ) {
        select_multiple_efiles.add_contained_efiles( loc );
    }
    if( select_multiple_efiles.empty() ) {
        popup( string_format( _( "You have no files to %s." ), action_name ), PF_GET_KEY );
        return drop_locations();
    }
    select_multiple_efiles.set_title( string_format( _( "Select files to %s" ), action_name ) );
    bool done = false;
    drop_locations selected_efiles;
    while( !done ) {
        selected_efiles = select_multiple_efiles.execute();
        units::ememory total_ememory = 0_KB;
        for( drop_location &d : selected_efiles ) {
            total_ememory += ccb::domains::items::ememory_size( *( d.first ) );
        }
        if( wiping || ( total_ememory < ccb::domains::items::remaining_ememory( *( to_edevice ) ) ||
                        selected_efiles.empty() ) ) {
            done = true;
        } else {
            popup( std::string( _( "Selected file size exceeds available storage size." ) ), PF_GET_KEY );
        }
    }
    return selected_efiles;
}

namespace
{
class steal_inventory_preset : public pickup_inventory_preset
{
    public:
        explicit steal_inventory_preset( const Character &victim ) :
            pickup_inventory_preset( get_avatar() ), victim( victim ) {}

        bool is_shown( const item_location &loc ) const override {
            return !victim.is_worn( *loc ) && victim.get_wielded_item() != loc;
        }

    private:
        const Character &victim;
};
} // namespace

item_location game_menus::inv::steal( Character &victim )
{
    return inv_internal( victim, steal_inventory_preset( victim ),
                         string_format( _( "Steal from %s" ), victim.get_name() ), -1,
                         string_format( _( "%s's inventory is empty." ), victim.get_name() ) );
}
