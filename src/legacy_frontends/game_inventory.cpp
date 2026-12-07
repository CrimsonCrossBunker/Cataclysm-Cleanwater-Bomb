#define MP_ENABLED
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

#include "activities/activity_actor_definitions.h"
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
#include "domains/map/map.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "session/multiplayer/mp_client_conn.h"
#include "session/multiplayer/mp_equipment.h"
#include "session/multiplayer/mp_gamestate.h"
#include "session/multiplayer/mp_inventory_activity.h"
#include "session/multiplayer/mp_unload.h"
#include "domains/creatures/mtype.h"
#include "domains/npc/npc.h"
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

static const bionic_id bio_painkiller( "bio_painkiller" );

static const flag_id json_flag_CALORIES_INTAKE( "CALORIES_INTAKE" );
static const flag_id json_flag_CALORIE_BURN( "CALORIE_BURN" );

static const itype_id itype_water_clean( "water_clean" );

static const json_character_flag json_flag_MANUAL_CBM_INSTALLATION( "MANUAL_CBM_INSTALLATION" );
static const json_character_flag json_flag_PAIN_IMMUNE( "PAIN_IMMUNE" );

static const quality_id qual_ANESTHESIA( "ANESTHESIA" );

static const requirement_id requirement_data_anesthetic( "anesthetic" );

static const skill_id skill_computer( "computer" );

static const trait_id trait_DEBUG_BIONICS( "DEBUG_BIONICS" );
static const trait_id trait_NPC_STARTING_NPC( "NPC_STARTING_NPC" );
static const trait_id trait_NPC_STATIC_NPC( "NPC_STATIC_NPC" );
static const trait_id trait_SAPROPHAGE( "SAPROPHAGE" );
static const trait_id trait_SAPROVORE( "SAPROVORE" );

using item_filter = std::function<bool ( const item & )>;
using item_location_filter = std::function<bool ( const item_location & )>;

namespace
{

std::string good_bad_none( int value )
{
    if( value > 0 ) {
        return string_format( "<good>+%d</good>", value );
    } else if( value < 0 ) {
        return string_format( "<bad>%d</bad>", value );
    }
    return std::string();
}

std::string highlight_good_bad_none( int value )
{
    if( value > 0 ) {
        return string_format( "<color_yellow_green>+%d</color>", value );
    } else if( value < 0 ) {
        return string_format( "<color_yellow_red>%d</color>", value );
    }
    return string_format( "<color_yellow>%d</color>", value );
}

} // namespace

inventory_filter_preset::inventory_filter_preset( const item_location_filter &filter )
    : filter( filter )
{}

bool inventory_filter_preset::is_shown( const item_location &location ) const
{
    return filter( location );
}

static item_location_filter convert_filter( const item_filter &filter )
{
    return [ &filter ]( const item_location & loc ) {
        return filter( *loc );
    };
}

static item_location inv_internal( Character &u, const inventory_selector_preset &preset,
                                   const std::string &title, int radius,
                                   const std::string &none_message,
                                   const std::string &hint = std::string(),
                                   item_location container = item_location(),
                                   bool add_ebooks = false,
                                   bool using_consume_menu = false
                                 )
{
    inventory_pick_selector inv_s( u, preset );

    inv_s.set_title( title );
    inv_s.set_hint( hint );
    inv_s.set_display_stats( false );

    if( using_consume_menu && u.world() != nullptr ) {
        sync_consume_ui_from_world_runtime( *u.world() );
    }
    const consume_menu_uistate &cm_uistate = uistate.consume_uistate;

    u.inventory_state().inv->restack( u );

    inv_s.clear_items();

    if( container ) {
        // Only look inside the container.
        inv_s.add_contained_items( container );
    } else {
        // Default behavior.
        inv_s.add_character_items( u, add_ebooks );
        inv_s.add_nearby_items( radius, add_ebooks );
        if( using_consume_menu ) {
            inv_s.add_vehicle_tank_items();
        }
    }

    //input from global consume menu UI state
    if( using_consume_menu ) {
        const std::string consume_menu_filter = cm_uistate.consume_menu_filter;
        if( !consume_menu_filter.empty() ) {
            inv_s.set_filter( consume_menu_filter );
        }
        // Set position after filter to keep cursor at the right position
        const std::vector<item_location> &locs = cm_uistate.consume_menu_selected_items;
        const std::vector<uint64_t> &selections = cm_uistate.consume_menu_selections;
        bool position_set = false;
        if( !locs.empty() ) {
            bool const hidden = cm_uistate.collated;
            position_set = inv_s.highlight_one_of( locs, hidden );
            if( !position_set && hidden ) {
                position_set = inv_s.highlight_one_of( locs );
            }
        }
        if( !position_set && selections.size() == 2 ) {
            inv_s.highlight_position( { selections[0], selections[1] } );
        }
    }

    if( inv_s.empty() ) {
        const std::string msg = none_message.empty()
                                ? _( "You don't have the necessary item at hand." )
                                : none_message;
        popup( msg, PF_GET_KEY );
        return item_location();
    }

    item_location location = inv_s.execute();

    // If something was chosen output to global consume menu UI state
    if( using_consume_menu && location != item_location::nowhere ) {

        inventory_entry const &e = inv_s.get_highlighted();
        bool const collated = e.is_collation_entry();
        u.mind().activity.values.clear();
        const std::pair<size_t, size_t> &init_pair = inv_s.get_highlighted_position();
        consume_menu_uistate new_state{
            { init_pair.first, init_pair.second },
            collated ? std::vector<item_location> { location, inv_s.get_collation_next() }
:
            inv_s.get_highlighted().locations,
                 inv_s.get_filter(), collated, cm_uistate.consume_menu_comestype
        };
        uistate.consume_uistate = new_state;
        if( u.world() != nullptr ) {
            sync_consume_ui_to_world_runtime( *u.world() );
        }
    }

    return location;
}

static drop_locations inv_internal_multi( Character &u, const inventory_selector_preset &preset,
        const std::string &title, int radius,
        const std::string &none_message,
        const std::string &hint = std::string(),
        item_location container = item_location() )
{
    inventory_multiselector inv_s( u, preset );

    inv_s.set_title( title );
    inv_s.set_hint( hint );
    inv_s.set_display_stats( false );

    u.inventory_state().inv->restack( u );

    inv_s.clear_items();

    if( container ) {
        // Only look inside the container.
        inv_s.add_contained_items( container );
    } else {
        // Default behavior.
        inv_s.add_character_items( u );
        inv_s.add_nearby_items( radius );
    }

    if( inv_s.empty() ) {
        const std::string msg = none_message.empty()
                                ? _( "You don't have the necessary item at hand." )
                                : none_message;
        popup( msg, PF_GET_KEY );
        return drop_locations();
    }

    return inv_s.execute();
}

void game_menus::inv::common()
{
    avatar &you = get_avatar();
    // Return to inventory menu on those inputs
    static const std::set<int> loop_options = { { '\0', '=', 'f', '<', '>'}};

    inventory_selector_preset inv_s_p = default_preset;
    inv_s_p.save_state = &inventory_ui_default_state;
    inventory_pick_selector inv_s( you, inv_s_p );

    inv_s.set_title( _( "Inventory" ) );
    inv_s.set_hint( string_format(
                        _( "<color_yellow>%s</color> Wield  <color_yellow>%s</color> Wear  Item hotkeys assigned: <color_light_gray>%d</color>/<color_light_gray>%d</color>" ),
                        inv_s.key_desc( "WIELD" ),
                        inv_s.key_desc( "WEAR" ),
                        ccb::domains::character::allocated_invlets( you ).count(), inv_chars.size() ) );

    int res = 0;

    item_location location;
    std::string filter;
    do {
        you.inventory_state().inv->restack( you );
        inv_s.drag_enabled = true;
        inv_s.clear_items();
        inv_s.add_character_items( you );
        inv_s.set_filter( filter );
        if( location != item_location::nowhere ) {
            inv_s.highlight_one_of( { location } );
        }

        location = inv_s.execute();
        filter = inv_s.get_filter();

        if( location == item_location::nowhere ) {
            break;
        }

        res = g->inventory_item_menu( location );
    } while( loop_options.count( res ) != 0 );
}

void game_menus::inv::common( item_location &loc )
{
    avatar &you = get_avatar();
    // Return to inventory menu on those inputs
    static const std::set<int> loop_options = { { '\0', '=', 'f' } };

    container_inventory_selector inv_s( you, loc );

    inv_s.set_title( string_format( _( "Inventory of %s" ), loc->tname() ) );
    inv_s.set_hint( string_format(
                        _( "Item hotkeys assigned: <color_light_gray>%d</color>/<color_light_gray>%d</color>" ),
                        ccb::domains::character::allocated_invlets( you ).count(), inv_chars.size() ) );

    int res = 0;

    item_location location;
    std::string filter;
    do {
        inv_s.clear_items();
        inv_s.add_contained_items( loc );
        inv_s.set_filter( filter );
        if( location != item_location::nowhere ) {
            inv_s.highlight_one_of( { location } );
        }

        location = inv_s.execute();
        filter = inv_s.get_filter();

        if( location == item_location::nowhere ) {
            break;
        }

        res = g->inventory_item_menu( location );
    } while( loop_options.count( res ) != 0 );
}

item_location game_menus::inv::titled_filter_menu( const item_filter &filter, Character &you,
        const std::string &title, int radius, const std::string &none_message )
{
    return inv_internal( you, inventory_filter_preset( convert_filter( filter ) ),
                         title, radius, none_message );
}

item_location game_menus::inv::titled_filter_menu( const item_location_filter &filter,
        Character &you, const std::string &title, int radius, const std::string &none_message )
{
    return inv_internal( you, inventory_filter_preset( filter ), title, radius, none_message );
}

drop_locations game_menus::inv::titled_multi_filter_menu( const item_location_filter &filter,
        Character &you, const std::string &title, int radius, const std::string &none_message )
{
    return inv_internal_multi( you, inventory_filter_preset( filter ), title, radius, none_message );
}

item_location game_menus::inv::titled_menu( Character &you, const std::string &title,
        const std::string &none_message )
{
    const std::string msg = none_message.empty() ? _( "Your inventory is empty." ) : none_message;
    return inv_internal( you, inventory_selector_preset(), title, -1, msg );
}

namespace
{
class armor_inventory_preset: public inventory_selector_preset
{
    public:
        armor_inventory_preset( Character &pl, const std::string &color_in ) :
            you( pl ), color( color_in ) {
            append_cell( [ this ]( const item_location & loc ) {
                return get_number_string( ccb::domains::items::get_avg_encumber( *(loc),  you ) );
            }, _( "AVG ENCUMBRANCE" ) );

            append_cell( [ this ]( const item_location & loc ) {
                return string_format( "<%s>%d%%</color>", color, ccb::domains::items::get_avg_coverage( *( loc ), you ) );
            }, _( "AVG COVERAGE" ) );

            append_cell( [ this ]( const item_location & loc ) {
                return get_number_string( ccb::domains::items::get_warmth( *(loc) ) );
            }, _( "WARMTH" ) );

            for( const damage_type &dt : damage_type::get_all() ) {
                if( dt.no_resist ) {
                    continue;
                }
                const damage_type_id &dtid = dt.id;
                append_cell( [ this, dtid ]( const item_location & loc ) {
                    return get_decimal_string( ccb::domains::items::resist( *(loc),  dtid ) );
                }, to_upper_case( dt.name.translated() ) );
            }

            append_cell( [ this ]( const item_location & loc ) {
                return get_number_string( ccb::domains::items::get_env_resist( *(loc) ) );
            }, _( "ENV" ) );

            // Show total storage capacity in user's preferred volume units, to 2 decimal places
            append_cell( [ this ]( const item_location & loc ) {
                const int storage_ml = to_milliliter(
                                           ccb::domains::items::get_volume_capacity( *(loc),  item_pocket::ok_default_containers )
                                       );
                return get_decimal_string( round_up( convert_volume( storage_ml ), 2 ) );
            }, string_format( _( "STORAGE (%s)" ), volume_units_abbr() ) );
        }

    protected:
        Character &you;
    private:
        std::string get_number_string( int number ) const {
            return number ? string_format( "<%s>%d</color>", color, number ) : std::string();
        }
        std::string get_decimal_string( double number ) const {
            return number ? string_format( "<%s>%.2f</color>", color, number ) : std::string();
        }

        const std::string color;
};
} // namespace

namespace
{
class wear_inventory_preset: public armor_inventory_preset
{
    public:
        wear_inventory_preset( Character &you, const std::string &color, const bodypart_id &bp ) :
            armor_inventory_preset( you, color ), bp( bp )
        {}

        bool is_shown( const item_location &loc ) const override {
            return loc->is_armor() &&
                   ( !loc.has_parent() || !is_worn_ablative( loc.parent_item(), loc ) ) &&
                   !you.is_worn( *loc ) &&
                   ( bp != bodypart_str_id::NULL_ID() ? ccb::domains::items::covers( *(loc),  bp ) : true );
        }

        std::string get_denial( const item_location &loc ) const override {
            const auto ret = you.can_wear( *loc );

            if( !ret.success() ) {
                return trim_trailing_punctuations( ret.str() );
            }

            return std::string();
        }

    private:
        const bodypart_id &bp;

};
} // namespace

item_location game_menus::inv::wear( Character &you, const bodypart_id &bp )
{
    return inv_internal( you, wear_inventory_preset( you, "color_yellow", bp ), _( "Wear item" ), 1,
                         _( "You have nothing to wear." ) );
}

namespace
{
class take_off_inventory_preset: public armor_inventory_preset
{
    public:
        explicit take_off_inventory_preset( const std::string &color ) :
            armor_inventory_preset( get_avatar(), color )
        {}

        bool is_shown( const item_location &loc ) const override {
            return loc->is_armor() && you.is_worn( *loc );
        }

        std::string get_denial( const item_location &loc ) const override {
            const ret_val<void> ret = you.can_takeoff( *loc );

            if( !ret.success() ) {
                return trim_trailing_punctuations( ret.str() );
            }

            return std::string();
        }
};
} // namespace

item_location game_menus::inv::take_off()
{
    return inv_internal( get_avatar(), take_off_inventory_preset( "color_red" ), _( "Take off item" ),
                         1, _( "You're not wearing anything." ) );
}

item_location game::inv_map_splice( const item_filter &filter, const std::string &title, int radius,
                                    const std::string &none_message )
{
    return inv_internal( sim_world().u, inventory_filter_preset( convert_filter( filter ) ),
                         title, radius, none_message );
}

item_location game::inv_map_splice( const inventory_selector_preset &preset,
                                    const std::string &title,
                                    int radius, const std::string &none_message )
{
    return inv_internal( sim_world().u, preset, title, radius, none_message );
}

item_location game::inv_map_splice( const item_location_filter &filter, const std::string &title,
                                    int radius, const std::string &none_message )
{
    return inv_internal( sim_world().u, inventory_filter_preset( filter ),
                         title, radius, none_message );
}

namespace
{
class liquid_inventory_selector_preset : public inventory_selector_preset
{
    public:
        explicit liquid_inventory_selector_preset( const item &liquid,
                const item *const avoid ) : liquid( liquid ), avoid( avoid ) {

            append_cell( []( const item_location & loc ) {
                if( loc.get_item() ) {
                    return string_format( "%s %s", format_volume( ccb::domains::items::max_containable_volume( *(loc.get_item()) ) ),
                                          volume_units_abbr() );
                }
                return std::string();
            }, _( "Storage (L)" ) );
        }

        bool is_shown( const item_location &location ) const override {
            if( location.get_item() == avoid ) {
                return false;
            }
            Character *carrier = location.carrier();
            if( carrier != nullptr ) {
                return ccb::domains::items::get_remaining_capacity_for_liquid( *(location),  liquid, *carrier ) > 0;
            }
            const bool allow_buckets = location.where() == item_location::type::map;
            return ccb::domains::items::get_remaining_capacity_for_liquid( *(location),  liquid, allow_buckets ) > 0;
        }

    private:
        const item &liquid;
        const item *const avoid;
};
} // namespace

item_location game_menus::inv::container_for( Character &you, const item &liquid, int radius,
        const item *const avoid )
{
    return inv_internal( you, liquid_inventory_selector_preset( liquid, avoid ),
                         string_format( _( "Pour %s | %s %s into" ), liquid.display_name( liquid.charges ),
                                        format_volume( liquid.volume() ), volume_units_abbr() ), radius,
                         string_format( _( "You don't have a suitable container to pour %s into." ),
                                        liquid.tname() ) );
}

namespace
{
class pickup_inventory_preset : public inventory_selector_preset
{
    public:
        explicit pickup_inventory_preset( const Character &you,
                                          bool skip_wield_check = false, bool ignore_liquidcont = false ) : you( you ),
            skip_wield_check( skip_wield_check ), ignore_liquidcont( ignore_liquidcont ) {
            save_state = &pickup_sel_default_state;
            _pk_type = { pocket_type::LAST };
        }

        std::string get_denial( const item_location &loc ) const override {
            if( !you.has_item( *loc ) ) {
                if( loc->made_of_from_type( phase_id::GAS ) ) {
                    return _( "Can't pick up gasses." );
                }
                if( loc->made_of_from_type( phase_id::LIQUID ) && !ccb::domains::items::is_frozen_liquid( *(loc) ) ) {
                    if( loc.has_parent() ) {
                        return _( "Can't pick up liquids." );
                    } else {
                        return _( "Can't pick up spilt liquids." );
                    }
                } else if( ccb::domains::items::is_frozen_liquid( *(loc) ) ) {
                    ret_val<crush_tool_type> can_crush = ccb::domains::character::can_crush_frozen_liquid( you,  loc );

                    if( ccb::domains::character::can_pickVolume_partial( you,  *loc, false, nullptr, false, true ) ) {
                        if( loc->has_flag( flag_SHREDDED ) ) {// NOLINT(bugprone-branch-clone)
                            return std::string();
                        } else if( !can_crush.success() ) {
                            return can_crush.str();
                        }
                    } else {
                        item item_copy( *loc );
                        item_copy.charges = 1;
                        item_copy.set_flag( flag_SHREDDED );
                        std::pair<item_location, item_pocket *> pocke = ccb::domains::character::best_pocket( const_cast<Character &>( you ), 
                                item_copy, nullptr, false );

                        item_pocket *ip = pocke.second;
                        if( ip == nullptr ||
                            !ip->can_contain( item_copy ).success() ||
                            ( !ip->empty() &&
                              ( !ccb::domains::items::can_combine( ip->front(),  item_copy ) ||
                                item_copy.typeId() != ip->front().typeId() ) ) ) {
                            return _( "Does not have any pocket for frozen liquids!" );
                        } else {
                            return std::string();
                        }
                    }
                } else if( !ccb::domains::character::can_pickVolume_partial( you,  *loc, false, nullptr, false, true ) &&
                           ( skip_wield_check || you.has_wield_conflicts( *loc ) ) ) {
                    return _( "Does not fit in any pocket!" );
                } else if( !ccb::domains::character::can_pickWeight_partial( you,  *loc, false ) ) {
                    return _( "Too heavy to pick up!" );
                }
            }

            return std::string();
        }

        bool is_shown( const item_location &loc ) const override {
            if( ignore_liquidcont && loc.where() == item_location::type::map &&
                !loc->made_of( phase_id::SOLID ) ) {
                map &here = get_map();
                if( here.has_flag( ter_furn_flag::TFLAG_LIQUIDCONT, loc.pos_bub( here ) ) ) {
                    return false;
                }
            }
            return !( loc.has_parent() && ccb::domains::items::is_ammo_belt( *(loc.parent_item()) ) );
        }

    private:
        const Character &you;
        bool skip_wield_check;
        bool ignore_liquidcont;
};

class disassemble_inventory_preset : public inventory_selector_preset
{
    public:
        disassemble_inventory_preset( const Character &you,
                                      const temp_crafting_inventory &inv ) : you( you ),
            inv( inv ) {

            check_components = true;

            append_cell( [ this ]( const item_location & loc ) {
                const requirement_data &req = get_recipe( loc ).disassembly_requirements();
                if( req.is_empty() ) {
                    return std::string();
                }
                const item *i = loc.get_item();
                std::vector<item_comp> components = ccb::domains::items::get_uncraft_components( *(i) );
                std::sort( components.begin(), components.end() );
                auto it = components.begin();
                while( ( it = std::adjacent_find( it, components.end() ) ) != components.end() ) {
                    ++( it->count );
                    components.erase( std::next( it ) );
                }
                return enumerate_as_string( components.begin(), components.end(),
                []( const decltype( components )::value_type & comps ) {
                    return comps.to_string();
                } );
            }, _( "YIELD" ) );

            append_cell( [ this ]( const item_location & loc ) {
                return to_string_clipped( get_recipe( loc ).time_to_craft( get_player_character(),
                        {}, recipe_time_flag::ignore_proficiencies ) );
            }, _( "TIME" ) );
        }

        bool is_shown( const item_location &loc ) const override {
            return !get_recipe( loc ).is_null();
        }

        std::string get_denial( const item_location &loc ) const override {
            const auto ret = ccb::domains::character::can_disassemble( you,  *loc, inv );
            if( !ret.success() ) {
                return ret.str();
            }
            return std::string();
        }

    protected:
        const recipe &get_recipe( const item_location &loc ) const {
            return recipe_dictionary::get_uncraft( loc->typeId() );
        }

    private:
        const Character &you;
        const temp_crafting_inventory &inv;
};
} // namespace

item_location game_menus::inv::disassemble( Character &you )
{
    return inv_internal( you, disassemble_inventory_preset( you, you.crafting_inventory() ),
                         _( "Disassemble item" ), pickup_range,
                         _( "You don't have any items you could disassemble." ) );
}

namespace
{
class comestible_inventory_preset : public inventory_selector_preset
{
    public:
        explicit comestible_inventory_preset( const Character &you ) : you( you ) {

            _indent_entries = false;
            _collate_entries = true;

            append_cell( [&you]( const item_location & loc ) {
                const nutrients nutr = ccb::domains::character::compute_effective_nutrients( you,  *loc );
                return good_bad_none( nutr.kcal() );
            }, _( "CALORIES" ) );

            append_cell( []( const item_location & loc ) {
                return good_bad_none( loc->is_comestible() ? loc->get_comestible()->quench : 0 );
            }, _( "QUENCH" ) );

            append_cell( [&you]( const item_location & loc ) {
                int joy = ccb::domains::character::fun_for( you,  *loc ).first;
                std::string joy_str;
                if( loc->has_flag( flag_MUSHY ) ) {
                    joy_str = highlight_good_bad_none( joy );
                } else {
                    joy_str = good_bad_none( joy );
                }

                int max_joy = ccb::domains::character::fun_for( you,  *loc, true ).first;
                // max_joy should be 3 wide for alignment of '/'
                if( max_joy == 0 ) {
                    // this will not be an empty string when food's joy can go below 0 by consumption (very rare)
                    return joy_str;
                } else if( max_joy == joy ) {
                    return joy_str + std::string( joy > 0 ? "<good>/  =</good>" : "<bad>/  =</bad>" );
                } else {
                    return string_format( max_joy > 0 ? "%s/<good>%+3d</good>" : "%s/<bad>%3d</bad>",
                                          joy_str, max_joy );
                }
            }, _( "JOY/MAX" ) );

            append_cell( []( const item_location & loc ) {
                const int healthy = loc->is_comestible() ? loc->get_comestible()->healthy : 0;
                return healthy_bar( healthy );
            }, _( "HEALTH" ) );

            append_cell( []( const item_location & loc ) {
                const time_duration spoils = loc->is_comestible() ? loc->get_comestible()->spoils :
                                             calendar::INDEFINITELY_LONG_DURATION;
                if( spoils > 0_turns ) {
                    return to_string_clipped( spoils );
                }
                //~ Used for permafood shelf life in the Eat menu
                return std::string( _( "indefinite" ) );
            }, _( "SHELF LIFE" ) );

            append_cell( []( const item_location & loc ) {
                const item &it = *loc;

                int converted_volume_scale = 0;
                const int charges = std::max( it.charges, 1 );
                const double converted_volume = round_up( convert_volume( it.volume().value() / charges,
                    &converted_volume_scale ), 2 );

                //~ Eat menu Volume: <num><unit>
                return string_format( _( "%.2f%s" ), converted_volume, volume_units_abbr() );
            }, _( "VOLUME" ) );

            append_cell( [&you]( const item_location & loc ) {
                const item &it = *loc;
                // Quit prematurely if the item is not food.
                if( !it.type->comestible ) {
                    return std::string();
                }
                const int calories_per_effective_volume = ccb::domains::character::compute_calories_per_effective_volume( you,  it );
                // Show empty cell instead of 0.
                if( calories_per_effective_volume == 0 ) {
                    return std::string();
                }
                return satiety_bar( calories_per_effective_volume );
            }, _( "SATIETY" ) );

            Character &player_character = get_player_character();
            append_cell( [&player_character]( const item_location & loc ) {
                time_duration time = ccb::domains::character::get_consume_time( player_character,  *loc );
                return string_format( "%s", to_string( time, true ) );
            }, _( "CONSUME TIME" ) );

            append_cell( [this, &player_character]( const item_location & loc ) {
                std::string sealed;
                item_location temp = loc;
                // check if at least one parent container is sealed
                while( temp.has_parent() ) {
                    item_pocket *pocket = temp.parent_pocket();
                    if( pocket->sealed() ) {
                        sealed = _( "sealed" );
                        break;
                    }
                    temp = temp.parent_item();
                }
                if( ccb::domains::character::can_estimate_rot( player_character ) ) {
                    if( loc->is_comestible() && loc->get_comestible()->spoils > 0_turns ) {
                        return sealed + ( sealed.empty() ? "" : " " ) + get_freshness( loc );
                    }
                    return std::string( "---" );
                }
                return sealed;
            }, _( "FRESHNESS" ) );

            append_cell( [ this, &player_character ]( const item_location & loc ) {
                if( ccb::domains::character::can_estimate_rot( player_character ) ) {
                    if( loc->is_comestible() && loc->get_comestible()->spoils > 0_turns ) {
                        if( !ccb::domains::items::rotten( *(loc) ) ) {
                            return get_time_left_rounded( loc );
                        }
                    }
                    return std::string( "---" );
                }
                return std::string();
            }, _( "SPOILS IN" ) );

        }

        bool is_shown( const item_location &loc ) const override {
            return ( loc->is_comestible() && ccb::domains::character::can_consume_as_is( you,  *loc ) ) || ccb::domains::items::is_medical_tool( *(loc) );
        }

        std::string get_denial( const item_location &loc ) const override {
            map &here = get_map();

            const item &med = *loc;

            if(
                ( loc->made_of_from_type( phase_id::LIQUID ) &&
                  loc.where() != item_location::type::container ) &&
                !here.has_flag_furn( ter_furn_flag::TFLAG_LIQUIDCONT, loc.pos_bub( here ) ) ) {
                return _( "Can't drink spilt liquids." );
            }
            if(
                loc->made_of_from_type( phase_id::GAS ) &&
                loc.where() != item_location::type::container ) {
                return _( "Can't consume spilt gasses." );
            }

            if( med.is_medication() && !ccb::domains::character::can_use_heal_item( you,  med ) && !med.is_craft() ) {
                return _( "Your biology is not compatible with that item." );
            }

            const item &it = *loc;
            const ret_val<edible_rating> res =
                ccb::domains::items::is_medical_tool( it ) ? ret_val<edible_rating>::make_success() : ccb::domains::character::can_eat( you,  it );

            if( !res.success() ) {
                return res.str();
            }

            return inventory_selector_preset::get_denial( loc );
        }

        bool sort_compare( const inventory_entry &lhs, const inventory_entry &rhs ) const override {
            time_duration time_a = get_time_left( lhs.any_item() );
            time_duration time_b = get_time_left( rhs.any_item() );
            int order_a = get_order( lhs.any_item(), time_a );
            int order_b = get_order( rhs.any_item(), time_b );

            return order_a < order_b
                   || ( order_a == order_b && time_a < time_b )
                   || ( order_a == order_b && time_a == time_b &&
                        inventory_selector_preset::sort_compare( lhs, rhs ) );
        }

    protected:
        int get_order( const item_location &loc, const time_duration &time ) const {
            if( loc->typeId() == itype_water_clean ) {
                return 0;
            } else if( ccb::domains::items::rotten( *(loc) ) ) {
                if( you.has_trait( trait_SAPROPHAGE ) || you.has_trait( trait_SAPROVORE ) ) {
                    return 1;
                } else {
                    return 5;
                }
            } else if( time == 0_turns ) {
                return 4;
            } else if( loc.spoil_multiplier() == 0.0f ) {
                return 3;
            } else {
                return 2;
            }
        }

        const islot_comestible &get_edible_comestible( const item &it ) const {
            if( it.is_comestible() && ccb::domains::character::can_eat( you,  it ).success() ) {
                // Ok since can_eat() returns false if is_craft() is true
                return *it.type->comestible;
            }
            static const islot_comestible dummy {};
            return dummy;
        }

        time_duration get_time_left( const item_location &loc ) const {
            time_duration time_left = 0_turns;
            const time_duration shelf_life = loc->is_comestible() ? loc->get_comestible()->spoils :
                                             calendar::INDEFINITELY_LONG_DURATION;
            if( shelf_life > 0_turns ) {
                const item &it = *loc;
                const double relative_rot = ccb::domains::items::get_relative_rot( it );
                time_left = shelf_life - shelf_life * relative_rot;

                // Correct for an estimate that exceeds shelf life -- this happens especially with
                // fresh items.
                if( time_left > shelf_life ) {
                    time_left = shelf_life;
                }
            }

            return time_left;
        }

        std::string get_time_left_rounded( const item_location &loc ) const {
            const item &it = *loc;
            if( ccb::domains::items::is_going_bad( it ) ) {
                return _( "soon!" );
            }

            time_duration time_left = get_time_left( loc );
            return to_string_approx( time_left );
        }

        std::string get_freshness( const item_location &loc ) {
            const item &it = *loc;
            const double rot_progress = ccb::domains::items::get_relative_rot( it );
            if( ccb::domains::items::is_fresh( it ) ) {
                return _( "fresh" );
            } else if( rot_progress < 0.3 ) {
                return _( "quite fresh" );
            } else if( rot_progress < 0.5 ) {
                return _( "near midlife" );
            } else if( rot_progress < 0.7 ) {
                return _( "past midlife" );
            } else if( rot_progress < 0.9 ) {
                return _( "getting older" );
            } else if( !ccb::domains::items::rotten( it ) ) {
                return _( "old" );
            } else {
                return _( "rotten" );
            }
        }

    private:
        const Character &you;
};
} // namespace

static std::string get_consume_needs_hint( Character &you )
{
    std::string hint = std::string();
    auto desc = display::hunger_text_color( you );
    hint.append( string_format( "%s %s", _( "Food:" ), colorize( desc.first, desc.second ) ) );
    hint.append( string_format( " %s ", LINE_XOXO_S ) );
    desc = display::thirst_text_color( you );
    hint.append( string_format( "%s %s", pgettext( "inventory", "Drink:" ),
                                colorize( desc.first, desc.second ) ) );
    hint.append( string_format( " %s ", LINE_XOXO_S ) );
    desc = display::pain_text_color( you );
    hint.append( string_format( "%s %s", _( "Pain:" ), colorize( desc.first, desc.second ) ) );
    hint.append( string_format( " %s ", LINE_XOXO_S ) );
    desc = display::sleepiness_text_color( you );
    hint.append( string_format( "%s %s", _( "Rest:" ), colorize( desc.first, desc.second ) ) );
    hint.append( string_format( " %s ", LINE_XOXO_S ) );
    hint.append( string_format( "%s %s", _( "Weight:" ), display::weight_string( you ) ) );
    hint.append( string_format( " %s ", LINE_XOXO_S ) );

    int kcal_ingested_today = you.get_daily_ingested_kcal( false );
    int kcal_ingested_yesterday = you.get_daily_ingested_kcal( true );
    int kcal_spent_today = you.get_daily_spent_kcal( false );
    int kcal_spent_yesterday = you.get_daily_spent_kcal( true );
    bool has_fitness_band =  you.cache_has_item_with( json_flag_CALORIE_BURN ) ||
                             you.has_flag( json_flag_CALORIE_BURN );
    bool has_tracker = has_fitness_band || you.cache_has_item_with( json_flag_CALORIES_INTAKE ) ||
                       you.has_flag( json_flag_CALORIES_INTAKE );

    std::string kcal_estimated_intake;
    if( kcal_ingested_today == 0 ) {
        //~ kcal_estimated_intake
        kcal_estimated_intake = _( "none " );
    } else if( kcal_ingested_today < 0.2 * ccb::domains::character::base_bmr( you ) ) {
        //~ kcal_estimated_intake
        kcal_estimated_intake = _( "minimal " );
    } else if( kcal_ingested_today < 0.5 * ccb::domains::character::base_bmr( you ) ) {
        //~ kcal_estimated_intake
        kcal_estimated_intake = _( "low " );
    } else if( kcal_ingested_today < 1.0 * ccb::domains::character::base_bmr( you ) ) {
        //~ kcal_estimated_intake
        kcal_estimated_intake = _( "moderate " );
    } else if( kcal_ingested_today < 1.5 * ccb::domains::character::base_bmr( you ) ) {
        //~ kcal_estimated_intake
        kcal_estimated_intake = _( "high " );
    } else if( kcal_ingested_today < 2.0 * ccb::domains::character::base_bmr( you ) ) {
        //~ kcal_estimated_intake
        kcal_estimated_intake = _( "very high " );
    } else {
        //~ kcal_estimated_intake
        kcal_estimated_intake = _( "huge " );
    }

    hint.append( "\n" );
    if( has_tracker ) {
        hint.append( _( "Consumed: " ) );
        desc = std::make_pair( string_format( _( "%d kcal " ), kcal_ingested_today ), c_white );
        hint.append( string_format( "%s %s", _( "Today:" ), colorize( desc.first, desc.second ) ) );
        desc = std::make_pair( string_format( _( "%d kcal " ), kcal_ingested_yesterday ), c_white );
        hint.append( string_format( "%s %s", _( "Yesterday:" ), colorize( desc.first, desc.second ) ) );
    } else {
        hint.append( _( "Consumed today (kcal): " ) );
        hint.append( colorize( kcal_estimated_intake, c_white ) );
    }
    if( has_fitness_band ) {
        hint.append( string_format( " %s ", LINE_XOXO_S ) );
        hint.append( _( "Spent: " ) );
        desc = std::make_pair( string_format( _( "%d kcal " ), kcal_spent_today ), c_white );
        hint.append( string_format( "%s %s", _( "Today:" ), colorize( desc.first, desc.second ) ) );
        desc = std::make_pair( string_format( _( "%d kcal " ), kcal_spent_yesterday ), c_white );
        hint.append( string_format( "%s %s", _( "Yesterday:" ), colorize( desc.first, desc.second ) ) );
    }

    // add info about vitamins as well
    hint.append( _( "Vitamin Intake: " ) );

    for( const vitamin &v : vitamin::all() ) {
        if( v.type() != vitamin_type::VITAMIN || v.has_flag( "OBSOLETE" ) ) {
            //skip non vitamins
            continue;
        }

        const int &guessed_daily_vit_quantity = you.get_daily_vitamin( v.id, false );
        const int &vit_percent = ccb::domains::character::vitamin_RDA( you,  v.id, guessed_daily_vit_quantity );

        if( has_tracker ) {
            desc = std::make_pair( string_format( _( "%s: %d%%.  " ), v.name(), vit_percent ), c_white );
        } else {
            if( vit_percent >= 90 ) {
                desc = std::make_pair( string_format( _( "%s: %s.  " ), v.name(), _( "plenty" ) ), c_white );
            } else if( vit_percent >= 50 ) {
                desc = std::make_pair( string_format( _( "%s: %s.  " ), v.name(), _( "some" ) ), c_white );
            } else if( vit_percent > 0 ) {
                desc = std::make_pair( string_format( _( "%s: %s.  " ), v.name(), _( "little" ) ), c_white );
            } else {
                desc = std::make_pair( string_format( _( "%s: %s.  " ), v.name(), _( "none" ) ), c_white );
            }
        }
        hint.append( colorize( desc.first, desc.second ) );
    }
    return hint;
}

namespace
{
class comestible_filtered_inventory_preset : public comestible_inventory_preset
{
    public:
        explicit comestible_filtered_inventory_preset( const Character &you,
                const std::function<bool( const item &it )> &predicate ) :
            comestible_inventory_preset( you ), predicate( predicate ) {}

        bool is_shown( const item_location &loc ) const override {
            return comestible_inventory_preset::is_shown( loc ) &&
                   predicate( *loc );
        }
        void set_predicate( const std::function<bool( const item &it )> &new_predicate ) {
            predicate = new_predicate;
        }
    private:
        std::function<bool( const item &it )> predicate;
};
} // namespace


item_location game_menus::inv::consume( const std::string &comestible_type_filter,
                                        const item_location &loc )
{
    avatar &you = get_avatar();
    comestible_filtered_inventory_preset preset( you, []( const item & ) {
        return true;
    } );

    uistate.consume_uistate.consume_menu_comestype = comestible_type_filter;
    if( you.world() != nullptr ) {
        sync_consume_ui_to_world_runtime( *you.world() );
    }
    const std::string comestible_type = uistate.consume_uistate.consume_menu_comestype;
    if( comestible_type == "FOOD" ) {
        preset.set_predicate( []( const item & it ) {
            return ( it.is_comestible() && it.get_comestible()->comesttype == "FOOD" ) ||
                   it.has_flag( flag_USE_EAT_VERB );
        } );
    } else if( comestible_type == "DRINK" ) {
        preset.set_predicate( []( const item & it ) {
            return it.is_comestible() && it.get_comestible()->comesttype == "DRINK" &&
                   !it.has_flag( flag_USE_EAT_VERB );
        } );
    } else if( comestible_type == "MED" ) {
        preset.set_predicate( []( const item & it ) {
            return it.is_medication() || ccb::domains::items::is_medical_tool( it );
        } );
    }

    std::string none_message = you.mind().activity.str_values.size() == 2 ?
                               _( "You have nothing else to consume." ) : _( "You have nothing to consume." );
    item_location returned_location = inv_internal( you, preset,
        _( "Consume item" ), 1,
        none_message,
        get_consume_needs_hint( you ),
        loc, false, true );
    if( returned_location == item_location::nowhere ) {
        uistate.consume_uistate.clear();
        if( you.world() != nullptr ) {
            sync_consume_ui_to_world_runtime( *you.world() );
            ccb::domains::character::world_ui_session( *you.world() ).clear_consume_menu();
        }
    }
    return returned_location;
}

namespace
{
class activatable_inventory_preset : public pickup_inventory_preset
{
    public:
        explicit activatable_inventory_preset() : pickup_inventory_preset( get_avatar() ),
            you( get_avatar() ) {
            _collate_entries = true;
            _pk_type = { pocket_type::CONTAINER, pocket_type::MOD };
            if( get_option<bool>( "INV_USE_ACTION_NAMES" ) ) {
                append_cell( [ this ]( const item_location & loc ) {
                    return string_format( "<color_light_green>%s</color>", get_action_name( *loc ) );
                }, _( "ACTION" ) );
            }
        }

        bool is_shown( const item_location &loc ) const override {
            return ( ( loc->is_gun() && !loc->is_gunmod() ) || loc->is_craft() ||
                     ( ( loc->type->has_use() || ccb::domains::items::has_relic_activation( *(loc) ) ) &&
                       ( !loc->is_comestible() || loc->type->can_use( "PETFOOD" ) ) ) ) &&
                   !loc.is_invisible_installed_gunmod();
        }

        std::string get_denial( const item_location &loc ) const override {
            const item &it = *loc;
            const auto &uses = it.type->use_methods;

            if( it.is_gun() && !it.is_gunmod() ) {
                return pickup_inventory_preset::get_denial( loc );
            }

            if( ccb::domains::items::has_relic_activation( it ) && !ccb::domains::items::can_use_relic( it,  you ) ) {
                return string_format( _( "The %s can't be used like that." ), it.tname() );
            }

            const auto &comest = it.get_comestible();
            if( comest && !comest->tool.is_null() ) {
                const bool has = item::count_by_charges( comest->tool )
                                 ? you.has_charges( comest->tool, 1 )
                                 : you.has_amount( comest->tool, 1 );
                if( !has ) {
                    return string_format( _( "You need a %s to consume that!" ), item::nname( comest->tool ) );
                }
            }
            const use_function *consume_drug = it.type->get_use( "consume_drug" );
            if( consume_drug != nullptr ) { //its a drug)
                const consume_drug_iuse *consume_drug_use = dynamic_cast<const consume_drug_iuse *>
                    ( consume_drug->get_actor_ptr() );
                for( const auto &tool : consume_drug_use->tools_needed ) {
                    const bool has = item::count_by_charges( tool.first )
                                     ? you.has_charges( tool.first, ( tool.second == -1 ) ? 1 : tool.second )
                                     : you.has_amount( tool.first, 1 );
                    if( !has ) {
                        return string_format( _( "You need a %s to consume that!" ), item::nname( tool.first ) );
                    }
                }
            }

            const use_function *smoking = it.type->get_use( "SMOKING" );
            if( smoking != nullptr ) {
                std::optional<std::string> litcig = iuse::can_smoke( you );
                if( litcig.has_value() ) {
                    return _( litcig.value_or( "" ) );
                }
            }

            if( uses.size() == 1 ) {
                const auto ret = uses.begin()->second.can_call( you, it, you.pos_bub() );
                if( !ret.success() ) {
                    return trim_trailing_punctuations( ret.str() );
                }
            }

            if( it.is_medication() && !ccb::domains::character::can_use_heal_item( you,  it ) && !it.is_craft() ) {
                return _( "Your biology is not compatible with that item." );
            }

            if( it.is_broken() ) {
                return string_format( _( "Your %s was broken and won't turn on." ), it.tname() );
            }

            if( uses.size() == 1 &&
                !ccb::domains::items::ammo_sufficient( it,  &you, uses.begin()->first ) ) {
                if( ccb::domains::items::uses_firing_requirements( it ) ) {
                    return string_format( _( "Needs at least: %s." ),
                                          ccb::domains::items::format_consumption_requirements( it,  uses.begin()->first ) );
                }
                return string_format(
                           n_gettext( "Needs at least %d charge.",
                                      "Needs at least %d charges.", ccb::domains::items::ammo_required( *(loc) ) ),
                           ccb::domains::items::ammo_required( *(loc) ) );
            }

            if( ccb::domains::items::is_frozen_liquid( it ) && it.is_comestible() ) {
                return _( "You can't consume frozen liquids!" );
            }

            if( !it.has_flag( flag_ALLOWS_REMOTE_USE ) ) {
                return pickup_inventory_preset::get_denial( loc );
            }

            return std::string();
        }

    protected:
        std::string get_action_name( const item &it ) const {
            if( it.is_gun() && !it.is_gunmod() ) {
                return _( "Manage gun modifications" );
            }
            const auto &uses = it.type->use_methods;

            if( uses.size() == 1 ) {
                return uses.begin()->second.get_name();
            } else if( uses.size() == 2 ) {
                return string_format( _( "%1$s</color> <color_dark_gray>or</color> <color_light_green>%2$s" ),
                                      uses.begin()->second.get_name(), std::next( uses.begin() )->second.get_name() );
            } else if( uses.size() > 2 ) {
                return _( "…" );
            }

            return std::string();
        }

    private:
        const Character &you;
};
} // namespace

item_location game_menus::inv::use()
{
    return inv_internal( get_avatar(), activatable_inventory_preset(),
                         _( "Use item" ), 1,
                         _( "You don't have any items you can use." ) );
}

namespace
{
class gunmod_inventory_preset : public inventory_selector_preset
{
    public:
        gunmod_inventory_preset( const Character &you, const item &gunmod ) : you( you ), gunmod( gunmod ) {
            append_cell( [ this ]( const item_location & loc ) {
                const auto odds = get_odds( loc );

                if( odds.first >= 100 ) {
                    return string_format( "<color_light_green>%s</color>", _( "always" ) );
                }

                return string_format( "<color_light_green>%d%%</color>", odds.first );
            }, _( "SUCCESS CHANCE" ) );

            append_cell( [ this ]( const item_location & loc ) {
                return good_bad_none( get_odds( loc ).second );
            }, _( "DAMAGE RISK" ) );
        }

        bool is_shown( const item_location &loc ) const override {
            return loc->is_gun() && !loc->is_gunmod();
        }

        std::string get_denial( const item_location &loc ) const override {
            const auto ret = ccb::domains::items::is_gunmod_compatible( *(loc),  gunmod );

            if( !ret.success() ) {
                return ret.str();
            }

            if( !you.meets_requirements( gunmod, *loc ) ) {
                return string_format( _( "requires at least %s" ),
                                      you.enumerate_unmet_requirements( gunmod, *loc ) );
            }

            if( get_odds( loc ).first <= 0 ) {
                return _( "is too difficult for you to modify" );
            }

            return std::string();
        }

        bool sort_compare( const inventory_entry &lhs, const inventory_entry &rhs ) const override {
            const auto a = get_odds( lhs.any_item() );
            const auto b = get_odds( rhs.any_item() );

            if( a.first > b.first || ( a.first == b.first && a.second < b.second ) ) {
                return true;
            }

            return inventory_selector_preset::sort_compare( lhs, rhs );
        }

    protected:
        /** @return Odds for successful installation (pair.first) and gunmod damage (pair.second) */
        std::pair<int, int> get_odds( const item_location &gun ) const {
            return ccb::domains::character::gunmod_installation_odds( you,  gun, gunmod );
        }

    private:
        const Character &you;
        const item &gunmod;
};
} // namespace

item_location game_menus::inv::gun_to_modify( Character &you, const item &gunmod )
{
    return inv_internal( you, gunmod_inventory_preset( you, gunmod ),
                         _( "Select gun to modify" ), -1,
                         _( "You don't have any guns to modify." ) );
}

namespace
{
class gunmod_remove_inventory_preset : public inventory_selector_preset
{
    public:
        gunmod_remove_inventory_preset( const Character &you, const item &gun ) : you( you ), gun( gun ) {
            append_cell( [this]( const item_location & loc ) {
                if( !this->you.meets_requirements( *loc.get_item(), this->gun ) ) {
                    return string_format( "<color_yellow>%s</color>", _( "you lack the skills to reinstall" ) );
                }

                return string_format( "<color_light_green>%s</color>", _( "always" ) );
            }, _( "SUCCESS CHANCE" ) );
        }

        bool is_shown( const item_location &loc ) const override {
            return loc->is_gunmod() && !ccb::domains::items::is_irremovable( *(loc) );
        }

        // TODO: Need to represent gun mods with a tree structure
        // Right now, for example, if there is one sight mod location on a gun, and there
        // are two mods attached to the gun, both of which use a sight mod location, and add
        // a sight mod location, both are removable. Ideally one should not be removable, to
        // represent the mod that has the other mod attached to its added sight mod location.
        std::string get_denial( const item_location &loc ) const override {
            return gunmod_ui::removal_denial( gun, *loc );
        }

    private:
        const Character &you;
        const item &gun;
};
} // namespace

item_location game_menus::inv::gunmod_to_remove( Character &you, item &gun )
{
    const std::string none_message = _( "You don't have any mods to remove." );

    const gunmod_remove_inventory_preset preset( you, gun );
    inventory_pick_selector inv_s( you, preset );

    inv_s.set_title( _( "Remove which modification?" ) );
    inv_s.set_display_stats( false );

    inv_s.clear_items();
    inv_s.add_contained_gunmods( you, gun );

    if( inv_s.empty() ) {
        popup( none_message, PF_GET_KEY );
        return item_location();
    }

    item_location location = inv_s.execute();

    return location;
}

namespace
{
class ereader_inventory_preset : public pickup_inventory_preset
{
    public:
        explicit ereader_inventory_preset( const Character &you ) : pickup_inventory_preset( you ),
            you( you ) {
            _collate_entries = true;
            if( get_option<bool>( "INV_USE_ACTION_NAMES" ) ) {
                append_cell( [ this ]( const item_location & loc ) {
                    return string_format( "<color_light_green>%s</color>", get_action_name( *loc ) );
                }, _( "ACTION" ) );
            }
        }

        bool is_shown( const item_location &loc ) const override {
            return ccb::domains::items::is_estorage( *(loc) );
        }

        std::string get_denial( const item_location &loc ) const override {
            const item &it = *loc;

            if( it.is_broken() ) {
                return _( "E-reader is broken and won't turn on." );
            }

            if( !ccb::domains::items::ammo_sufficient( it,  &you, "EBOOKREAD" ) ) {
                if( ccb::domains::items::uses_firing_requirements( it ) ) {
                    return string_format( _( "Needs at least: %s." ),
                                          ccb::domains::items::format_consumption_requirements( it,  "EBOOKREAD" ) );
                }
                return string_format(
                           n_gettext( "Needs at least %d charge.",
                                      "Needs at least %d charges.", ccb::domains::items::ammo_required( *(loc) ) ),
                           ccb::domains::items::ammo_required( *(loc) ) );
            }

            if( !it.has_flag( flag_ALLOWS_REMOTE_USE ) ) {
                return pickup_inventory_preset::get_denial( loc );
            }

            return std::string();
        }

    protected:
        std::string get_action_name( const item &it ) const {
            return string_format( "Read on %s.", it.tname() );
        }
    private:
        const Character &you;
};
} // namespace

item_location game_menus::inv::ereader_to_use( Character &you )
{
    const std::string msg = _( "You don't have any e-readers you can use." );
    return inv_internal( you, ereader_inventory_preset( you ), _( "Select e-reader." ), 1, msg );
}

std::string game_menus::inv::read_chapter_time( const Character &you, const item &book,
        const Character &reader )
{
    const time_duration reading_work = you.time_to_read( book, reader );
    const time_duration normal_work = book.type->book->time * ccb::domains::character::read_speed( reader ) / 100;
    // ACT_READ consumes the activity owner's moves, even when someone else reads aloud.
    const time_duration estimate = time_duration::from_turns( divide_round_up(
            to_moves<int>( reading_work ), std::max( 1, you.get_speed() ) ) );
    const std::string duration = to_string_approx( estimate, false );

    if( reading_work > normal_work ) {
        return string_format( "<color_light_red>%s</color>", duration );
    }
    return duration;
}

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
                   ( !p_loc || ( !ccb::domains::items::is_estorage( *(p_loc) ) || ccb::domains::items::is_estorage_usable( *(p_loc),  you ) ) );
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
            return entry.is_item() ? ccb::domains::items::color_in_inventory( *(entry.any_item()),  &you ) : c_magenta;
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
            if( ccb::domains::character::get_book_reader( you,  *loc, denials ) == nullptr && !denials.empty() &&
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
    for( const item *efile : ccb::domains::items::efiles( *(ereader) ) ) {
        if(
            ccb::domains::items::is_estorable( *(efile) ) &&
            ccb::domains::items::is_ecopiable( *(efile) )
            //already_saved.find(ebook->typeId()) == already_saved.end()
        ) {
            already_saved.insert( efile->typeId() );
        }
    }

    const inventory_filter_preset preset( [&who, &already_saved]( const item_location & loc ) {

        return ( loc->is_owned_by( who, true ) &&
                 ccb::domains::items::is_estorable( *(loc) ) &&
                 ccb::domains::items::is_ecopiable( *(loc) ) &&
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
        if( ccb::domains::items::is_estorage( *(loc) ) && loc->is_owned_by( who, true ) && who.sees( here, loc.pos_bub( here ) ) ) {
            efile_activity_actor::edevice_compatible compat =
                efile_activity_actor::edevices_compatible( used_edevice, loc );
            bool is_tool_has_charge = !loc->is_tool() || ccb::domains::items::ammo_sufficient( *(loc),  &who );
            bool used_edevice_check = auto_include_used_edevice || loc != used_edevice;
            bool has_use_check = !unusable_only || !efile_activity_actor::edevice_has_use( loc.get_item() );
            bool browsed_equal_check = browse_equals == ccb::domains::items::is_browsed( *(loc) );
            bool fast_transfer = compat == efile_activity_actor::edevice_compatible::ECOMPAT_FAST;
            bool no_files_check = !( action == EF_MOVE_ONTO_THIS || action == EF_COPY_ONTO_THIS )
                                  || ( ccb::domains::items::is_browsed( *(loc) ) && !ccb::domains::items::efiles( *(loc) ).empty() );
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
        return loc.is_efile() && ( !copying || ccb::domains::items::is_ecopiable( *(loc) ) );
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
            total_memory += ccb::domains::items::ememory_size( *(efile) );
        }
        const int required_charges = required_time / efile_activity_actor::charge_per_transfer_time;

        auto int_to_str = []( int val ) -> std::string {
            return string_format( "%d", val );
        };
        const units::ememory memory_max = wiping ? ccb::domains::items::total_ememory( *(to_edevice) ) :
                                          ccb::domains::items::remaining_ememory( *(to_edevice) );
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
            total_ememory += ccb::domains::items::ememory_size( *(d.first) );
        }
        if( wiping || ( total_ememory < ccb::domains::items::remaining_ememory( *(to_edevice) ) || selected_efiles.empty() ) ) {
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

namespace
{
class weapon_inventory_preset: public inventory_selector_preset
{
    public:
        explicit weapon_inventory_preset( const Character &you ) : you( you ) {
            append_cell( [ this ]( const item_location & loc ) {
                if( !loc->is_gun() ) {
                    return std::string();
                }

                const int total_damage = ccb::domains::items::gun_damage( *(loc),  true ).total_damage();

                if( ccb::domains::items::has_ammo( *(loc) ) ) {
                    const int basic_damage = ccb::domains::items::gun_damage( *(loc),  false ).total_damage();
                    const damage_instance &damage = ccb::domains::items::ammo_data( *(loc) )->ammo->damage;
                    if( !damage.empty() ) {
                        const float ammo_mult = damage.damage_units.front().unconditional_damage_mult;
                        if( ammo_mult != 1.0f ) {
                            return string_format( "%s<color_light_gray>*</color>%s <color_light_gray>=</color> %s",
                                                  get_damage_string( basic_damage, true ),
                                                  get_damage_string( ammo_mult, true ),
                                                  get_damage_string( total_damage, true )
                                                );
                        }
                    }

                    int ammo_damage;
                    if( ccb::domains::items::barrel_length( *(loc) ).value() > 0 ) {
                        ammo_damage = damage.di_considering_length( ccb::domains::items::barrel_length( *(loc) ) ).total_damage();
                    } else {
                        ammo_damage = damage.total_damage();
                    }

                    return string_format( "%s<color_light_gray>+</color>%s <color_light_gray>=</color> %s",
                                          get_damage_string( basic_damage, true ),
                                          get_damage_string( ammo_damage, true ),
                                          get_damage_string( total_damage, true )
                                        );
                } else {
                    return get_damage_string( total_damage );
                }
            }, pgettext( "Shot as damage", "SHOT" ) );

            for( const damage_type &dt : damage_type::get_all() ) {
                if( !dt.melee_only ) {
                    continue;
                }
                const damage_type_id &dtid = dt.id;
                append_cell( [ this, dtid ]( const item_location & loc ) {
                    return get_damage_string( ccb::domains::items::damage_melee( *(loc),  dtid ) );
                }, to_upper_case( dt.name.translated() ) );
            }

            append_cell( [ this ]( const item_location & loc ) {
                if( deals_melee_damage( *loc ) ) {
                    return good_bad_none( ccb::domains::items::get_to_hit( *(loc) ) );
                }
                return std::string();
            }, _( "MELEE" ) );

            append_cell( [ this ]( const item_location & loc ) {
                if( deals_melee_damage( *loc ) ) {
                    return string_format( "<color_yellow>%d</color>", this->you.attack_speed( *loc ) );
                }
                return std::string();
            }, _( "MOVES" ) );

            append_cell( [this]( const item_location & loc ) {
                return string_format( "<color_yellow>%d</color>",
                                      loc.obtain_cost( this->you ) + ( this->you.is_wielding( *loc.get_item() ) ? 0 :
                                              ccb::domains::items::on_wield_cost( ( *loc.get_item() ),  this->you ) ) );
            }, _( "WIELD COST" ) );
        }

        bool is_shown( const item_location &loc ) const override {
            return loc->made_of( phase_id::SOLID );
        }

        std::string get_denial( const item_location &loc ) const override {
            const auto ret = you.can_wield( *loc );

            if( !ret.success() ) {
                return trim_trailing_punctuations( ret.str() );
            }

            return std::string();
        }

    private:
        bool deals_melee_damage( const item &it ) const {
            for( const damage_type &dt : damage_type::get_all() ) {
                if( ccb::domains::items::damage_melee( it,  dt.id ) ) {
                    return true;
                }
            }
            return false;
        }

        std::string get_damage_string( float damage, bool display_zeroes = false ) const {
            return ( damage || display_zeroes ) ?
                   string_format( "<color_yellow>%g</color>", damage ) : std::string();
        }

        const Character &you;
};
} // namespace

item_location game_menus::inv::wield()
{
    return inv_internal( get_avatar(), weapon_inventory_preset( get_avatar() ), _( "Wield item" ), 1,
                         _( "You have nothing to wield." ) );
}

drop_locations game_menus::inv::holster( const item_location &holster )
{
    avatar &you = get_avatar();
    const std::string holster_name = holster->tname( 1, false );
    const use_function *use = holster->type->get_use( "holster" );
    const holster_actor *actor = use == nullptr ? nullptr : dynamic_cast<const holster_actor *>
                                 ( use->get_actor_ptr() );

    const std::string title = ( actor ? actor->holster_prompt.empty() : true )
                              ? string_format( _( "Put item into %s" ), holster->tname() )
                              : actor->holster_prompt.translated();
    const std::string hint = string_format( _( "Choose an item to put into your %s" ),
                                            holster_name );

    inventory_holster_preset holster_preset( holster, &get_avatar() );

    inventory_insert_selector insert_menu( you, holster_preset, _( "ITEMS TO INSERT" ),
                                           /*warn_liquid=*/false );
    insert_menu.add_character_items( you );
    insert_menu.add_nearby_items( 1 );
    insert_menu.set_display_stats( true );

    insert_menu.set_title( title );
    insert_menu.set_hint( hint );

    return insert_menu.execute();
}

void game_menus::inv::insert_items( item_location &holster )
{
    avatar &you = get_avatar();
    if( ccb::domains::items::will_spill_if_unsealed( *(holster) )
        && holster.where() != item_location::type::map
        && !you.is_wielding( *holster ) ) {

        you.add_msg_if_player( m_info, _( "The %s would spill unless it's on the ground or wielded." ),
                               holster->type_name() );
        return;
    }
    drop_locations holstered_list = game_menus::inv::holster( holster );

    if( !holstered_list.empty() ) {
        start_item_insert( you, holster, holstered_list );
    }
}

static bool valid_unload_container( const item_location &container )
{
    return
        // Item must be a container.
        container->is_container()
        // Item must be able to be unloaded
        && !container->has_flag( flag_NO_UNLOAD )
        // Container must contain at least one item
        && !ccb::domains::items::empty_container( *(container) )
        // Not all contents should not be liquid, gas or plasma
        && !ccb::domains::items::contains_no_solids( *(container) );
}

drop_locations game_menus::inv::unload_container()
{
    avatar &you = get_avatar();
    inventory_filter_preset unload_preset( valid_unload_container );

    inventory_drop_selector insert_menu( you, unload_preset, _( "CONTAINERS TO UNLOAD" ),
                                         /*warn_liquid=*/false );
    insert_menu.add_character_items( you );
    insert_menu.add_nearby_items( 1 );
    insert_menu.set_display_stats( false );

    insert_menu.set_title( _( "Select containers to unload" ) );

    drop_locations dropped;
    for( drop_location &droplc : insert_menu.execute() ) {
        for( item *it : droplc.first->all_items_top( pocket_type::CONTAINER, true ) ) {
            // no liquids and no items marked as favorite
            if( ( !it->made_of( phase_id::LIQUID ) || ( it->made_of( phase_id::LIQUID ) &&
                    ccb::domains::items::is_frozen_liquid( *(it) ) ) ) && !it->is_favorite ) {
                dropped.emplace_back( item_location( droplc.first, it ), it->count() );
            }
        }
    }
    return dropped;
}

namespace
{
class saw_barrel_inventory_preset: public weapon_inventory_preset
{
    public:
        saw_barrel_inventory_preset( const Character &you, const item &tool,
                                     const saw_barrel_actor &actor ) :
            weapon_inventory_preset( you ), you( you ), tool( tool ), actor( actor ) {
        }

        bool is_shown( const item_location &loc ) const override {
            return loc->is_gun();
        }

        std::string get_denial( const item_location &loc ) const override {
            const auto ret = actor.can_use_on( you, tool, *loc );

            if( !ret.success() ) {
                return trim_trailing_punctuations( ret.str() );
            }

            return std::string();
        }

    private:
        const Character &you;
        const item &tool;
        const saw_barrel_actor &actor;
};

class saw_stock_inventory_preset : public weapon_inventory_preset
{
    public:
        saw_stock_inventory_preset( const Character &you, const item &tool,
                                    const saw_stock_actor &actor ) :
            weapon_inventory_preset( you ), you( you ), tool( tool ), actor( actor ) {
        }

        bool is_shown( const item_location &loc ) const override {
            return loc->is_gun();
        }

        std::string get_denial( const item_location &loc ) const override {
            const auto ret = actor.can_use_on( you, tool, *loc );

            if( !ret.success() ) {
                return trim_trailing_punctuations( ret.str() );
            }

            return std::string();
        }

    private:
        const Character &you;
        const item &tool;
        const saw_stock_actor &actor;
};
} // namespace

namespace
{
class target_practice_inventory_preset: public weapon_inventory_preset
{
    public:
        explicit target_practice_inventory_preset( const Character &you ) :
            weapon_inventory_preset( you ) {
        }

        bool is_shown( const item_location &loc ) const override {
            return loc->is_gun();
        }

    private:
};

class attach_molle_inventory_preset : public inventory_selector_preset
{
    public:
        attach_molle_inventory_preset( const molle_attach_actor *actor, const item *vest ) :
            actor( actor ), vest( vest ) {
        }

        bool is_shown( const item_location &loc ) const override {
            return ccb::domains::items::can_attach_as_pocket( *(loc) );
        }

        std::string get_denial( const item_location &loc ) const override {

            if( actor->size - vest->get_contents().get_additional_space_used() < ccb::domains::items::get_pocket_size( *(loc) ) ) {
                return "not enough space left on the vest.";
            }

            {
                return std::string();
            }
        }

    private:
        const molle_attach_actor *actor;
        const item *vest;
};

class attach_veh_tool_inventory_preset : public inventory_selector_preset
{
    public:
        explicit attach_veh_tool_inventory_preset( const std::set<itype_id> &allowed_types )
            : allowed_types( allowed_types ) { }

        bool is_shown( const item_location &loc ) const override {
            return allowed_types.count( loc->typeId() );
        }

        std::string get_denial( const item_location &loc ) const override {
            const item &it = *loc.get_item();

            if( !it.empty() || !ccb::domains::items::toolmods( it ).empty() ) {
                return "item needs to be empty.";
            }

            return std::string();
        }

    private:
        const std::set<itype_id> allowed_types;
};
} // namespace

namespace
{
class salvage_inventory_preset: public inventory_selector_preset
{
    public:
        explicit salvage_inventory_preset( const salvage_actor *actor ) :
            actor( actor ) {

            append_cell( [ actor ]( const item_location & loc ) {
                return to_string_clipped( time_duration::from_turns( actor->time_to_cut_up(
                            *loc.get_item() ) / 100 ) );
            }, _( "TIME" ) );
        }

        bool is_shown( const item_location &loc ) const override {
            return actor->valid_to_cut_up( nullptr, *loc.get_item() );
        }

    private:
        const salvage_actor *actor;
};
} // namespace

item_location game_menus::inv::salvage( Character &you, const salvage_actor *actor )
{
    return inv_internal( you, salvage_inventory_preset( actor ),
                         _( "Cut up what?" ), 1,
                         _( "You have nothing to cut up." ) );
}

namespace
{
class repair_inventory_preset: public inventory_selector_preset
{
    public:
        repair_inventory_preset( const repair_item_actor *actor, const item *main_tool, Character &you ) :
            actor( actor ), main_tool( main_tool ), character( you ) {

            _indent_entries = false;

            append_cell( [actor, &you]( const item_location & loc ) {
                const int comp_needed = std::max<int>( 1,
                                                       std::ceil( ccb::domains::items::base_volume( *(loc) ) * actor->cost_scaling / 250_ml ) );
                const temp_crafting_inventory &crafting_inv = you.crafting_inventory();
                std::function<bool( const item & )> filter;
                if( loc->is_filthy() ) {
                    filter = []( const item & component ) {
                        return ccb::domains::items::allow_crafting_component( component );
                    };
                } else {
                    filter = is_crafting_component;
                }
                std::vector<std::string> material_list;
                for( const itype_id &component_id : actor->get_valid_repair_materials( *loc ) ) {
                    if( item::count_by_charges( component_id ) ) {
                        if( crafting_inv.has_charges( component_id, 1 ) ) {
                            const int num_comp = crafting_inv.charges_of( component_id );
                            material_list.push_back( colorize( string_format( _( "%s (%d)" ), item::nname( component_id ),
                                    num_comp ), num_comp < comp_needed ? c_red : c_unset ) );
                        }
                    } else if( crafting_inv.has_amount( component_id, 1, false, filter ) ) {
                        const int num_comp = crafting_inv.amount_of( component_id, false );
                        material_list.push_back( colorize( string_format( _( "%s (%d)" ), item::nname( component_id ),
                                num_comp ), num_comp < comp_needed ? c_red : c_unset ) );
                    }
                }
                std::string ret = string_join( material_list, ", " );
                if( ret.empty() ) {
                    ret = _( "<color_red>NONE</color>" );
                }
                return ret;
            },
            _( "MATERIALS AVAILABLE" ) );

            append_cell( [actor, &you]( const item_location & loc ) {
                const int level = you.get_skill_level( actor->used_skill );
                const repair_item_actor::repair_type action_type = actor->default_action( you, *loc, level );
                const std::pair<float, float> chance = actor->repair_chance( you, *loc, action_type );
                return colorize( string_format( "%0.1f%%", 100.0f * chance.first ),
                                 chance.first == 0 ? c_yellow : ( chance.second == 0 ? c_light_green : c_unset ) );
            },
            _( "SUCCESS CHANCE" ) );

            append_cell( [actor, &you]( const item_location & loc ) {
                const int level = you.get_skill_level( actor->used_skill );
                const repair_item_actor::repair_type action_type = actor->default_action( you, *loc, level );
                const std::pair<float, float> chance = actor->repair_chance( you, *loc, action_type );
                return colorize( string_format( "%0.1f%%", 100.0f * chance.second ),
                                 chance.second > chance.first ? c_yellow : ( chance.second == 0 &&
                                         chance.first > 0 ? c_light_green : c_unset ) );
            },
            _( "DAMAGE CHANCE" ) );

            append_cell( [actor, &you]( const item_location & loc ) {
                const int difficulty = actor->repair_recipe_difficulty( *loc );
                return colorize( string_format( "%d", difficulty ),
                                 difficulty > you.get_skill_level( actor->used_skill ) ? c_red : c_unset );
            },
            _( "DIFFICULTY" ) );
        }

        bool is_shown( const item_location &loc ) const override {
            return actor->can_repair_target( character, *loc, false, false ) && ( &*loc != main_tool );
        }

    private:
        const repair_item_actor *actor;
        const item *main_tool;
        Character &character;
};
} // namespace

static std::string get_repair_hint( const Character &you, const repair_item_actor *actor,
                                    const item *main_tool )
{
    std::string hint = std::string();
    hint.append( string_format( _( "Tool: <color_cyan>%s</color>" ), main_tool->display_name() ) );
    hint.append( string_format( " | " ) );
    hint.append( string_format( _( "Skill used: <color_cyan>%s (%d)</color>" ),
                                actor->used_skill.obj().name(), static_cast<int>( you.get_skill_level( actor->used_skill ) ) ) );
    return hint;
}

item_location game_menus::inv::repair( Character &you, const repair_item_actor *actor,
                                       const item *main_tool )
{
    return inv_internal( you, repair_inventory_preset( actor, main_tool, you ),
                         _( "Repair what?" ), 1,
                         string_format( _( "You have no items that could be repaired with a %s." ),
                                        main_tool->type_name( 1 ) ), get_repair_hint( you, actor, main_tool ) );
}

item_location game_menus::inv::saw_barrel( Character &you, item &tool )
{
    const saw_barrel_actor *actor = dynamic_cast<const saw_barrel_actor *>
                                    ( tool.type->get_use( "saw_barrel" )->get_actor_ptr() );

    if( !actor ) {
        debugmsg( "Tried to use a wrong item." );
        return item_location();
    }

    return inv_internal( you, saw_barrel_inventory_preset( you, tool, *actor ),
                         _( "Saw barrel" ), 1,
                         _( "You don't have any guns." ),
                         string_format( _( "Choose a weapon to use your %s on" ),
                                        tool.tname( 1, false )
                                      )
                       );
}

item_location game_menus::inv::saw_stock( Character &you, item &tool )
{
    const saw_stock_actor *actor = dynamic_cast<const saw_stock_actor *>
                                   ( tool.type->get_use( "saw_stock" )->get_actor_ptr() );

    if( !actor ) {
        debugmsg( "Tried to use a wrong item." );
        return item_location();
    }

    return inv_internal( you, saw_stock_inventory_preset( you, tool, *actor ),
                         _( "Saw stock" ), 1,
                         _( "You don't have any guns." ),
                         string_format( _( "Choose a weapon to use your %s on" ),
                                        tool.tname( 1, false )
                                      )
                       );
}

item_location game_menus::inv::pick_target_practice_gun( Character &you )
{
    return inv_internal( you, target_practice_inventory_preset( you ),
                         _( "Pick a gun to practice with" ), 1,
                         _( "You don't have any gun to practice with." ),
                         _( "Choose a weapon to practice with" )
                       );
}

item_location game_menus::inv::molle_attach( Character &you, item &tool )
{
    const molle_attach_actor *actor = dynamic_cast<const molle_attach_actor *>
                                      ( tool.type->get_use( "attach_molle" )->get_actor_ptr() );

    if( !actor ) {
        debugmsg( "Tried to use a wrong item." );
        return item_location();
    }

    const int vacancies = actor->size - tool.get_contents().get_additional_space_used();

    return inv_internal( you, attach_molle_inventory_preset( actor, &tool ),
                         _( "Attach an item to the vest" ), 1,
                         _( "You don't have any MOLLE compatible items." ),
                         string_format( "%s\n%s",
                                        string_format( _( "Choose an accessory to attach to your %s" ),
                                                tool.tname( 1, false ) ),
                                        string_format( n_gettext( "There is space for %d small item",
                                                "There is space for %d small items",
                                                vacancies ), vacancies )
                                      )
                       );
}

item_location game_menus::inv::veh_tool_attach( Character &you, const std::string &vp_name,
        const std::set<itype_id> &allowed_types )
{
    return inv_internal( you, attach_veh_tool_inventory_preset( allowed_types ),
                         string_format( _( "Attach an item to the %s" ), vp_name ), 1,
                         string_format( _( "You don't have any items compatible with %s.\n\nAllowed equipment:\n%s" ),
    vp_name, enumerate_as_string( allowed_types, []( const itype_id & it ) {
        return it->nname( 1 );
    } ) ),
    string_format( _( "Choose a tool to attach to %s" ), vp_name ) );
}

drop_locations game_menus::inv::multidrop( Character &you )
{
    you.inventory_state().inv->restack( you );

    const inventory_filter_preset preset( [ &you ]( const item_location & location ) {
        return you.can_drop( *location ).success() &&
               ( !ccb::domains::items::is_frozen_liquid( *(location.get_item()) ) || !location.has_parent() ||
                 location.get_item()->has_flag( flag_SHREDDED ) );
    } );

    inventory_drop_selector inv_s( you, preset );

    inv_s.add_character_items( you );
    inv_s.set_title( _( "Multidrop" ) );
    inv_s.set_hint( _( "To drop x items, type a number before selecting." ) );

    if( inv_s.empty() ) {
        popup( std::string( _( "You have nothing to drop." ) ), PF_GET_KEY );
        return drop_locations();
    }

    return inv_s.execute();
}

drop_locations game_menus::inv::pickup( const std::set<tripoint_bub_ms> &targets )
{
    return pickup( targets, {} );
}

drop_locations game_menus::inv::pickup( const std::set<tripoint_bub_ms> &targets,
                                        const std::vector<drop_location> &selection )
{
    Pickup::pick_info pickup_info = Pickup::pick_info();
    return pickup( targets, selection, pickup_info );
}

drop_locations game_menus::inv::pickup( const std::set<tripoint_bub_ms> &targets,
                                        const std::vector<drop_location> &selection,
                                        Pickup::pick_info &info )
{
    avatar &you = get_avatar();
    pickup_inventory_preset preset( you, /*skip_wield_check=*/true, /*ignore_liquidcont=*/true );
    preset.save_state = &pickup_ui_default_state;

    pickup_selector pick_s( you, preset, _( "ITEMS TO PICK UP" ), targets );

    // Add items from the selected tile, or from current and all surrounding tiles
    if( !targets.empty() ) {
        for( tripoint_bub_ms target : targets ) {
            pick_s.add_vehicle_items( target );
            pick_s.add_map_items( target );
        }
    } else {
        pick_s.add_nearby_items();
    }
    pick_s.set_title( _( "Pickup" ) );

    if( pick_s.empty() ) {
        if( !targets.empty() ) {
            add_msg( _( "There is nothing to pick up." ) );
        } else {
            add_msg( _( "There is nothing to pick up nearby." ) );
        }
        return drop_locations();
    }

    if( !selection.empty() ) {
        pick_s.apply_selection( selection );
    }

    if( info.max_volume != -1_ml ) {
        pick_s.overriden_volume = info.max_volume;
    }
    if( info.max_mass != -1_gram ) {
        pick_s.overriden_mass = info.max_mass;
    }

    if( info.highlight ) {
        // Use `highlight_one_of` instead of `highlight` because
        // `highlight` doesn't `prepare_layout`, which causes items
        // to change visual positions after the highlight.
        pick_s.highlight_one_of( { info.highlight } );
    }

    return pick_s.execute();
}

namespace
{
class smokable_selector_preset : public inventory_selector_preset
{
    public:
        bool is_shown( const item_location &location ) const override {
            return !ccb::domains::items::rotten( *(location) ) && ccb::domains::items::is_smokable( *(location) );
        }
};
} // namespace

drop_locations game_menus::inv::smoke_food( Character &you, units::volume total_capacity,
        units::volume used_capacity )
{
    const smokable_selector_preset preset;

    auto make_raw_stats = [ &total_capacity, &used_capacity ]
    ( const std::vector<std::pair<item_location, int>> &locs ) {
        units::volume added_volume = 0_ml;
        for( std::pair<item_location, int> loc : locs ) {
            added_volume += loc.first->volume() * loc.second / loc.first->count();
        }
        std::string volume_caption = string_format( _( "Volume (%s):" ), volume_units_abbr() );
        return inventory_selector::convert_stats_to_header_stats( inventory_selector::stats{
            {
                display_stat( volume_caption,
                              units::to_milliliter( used_capacity + added_volume ),
                              units::to_milliliter( total_capacity ), []( int v )
                {
                    return format_volume( units::from_milliliter( v ) );
                } )
            }
        } );
    };

    inventory_multiselector smoke_s( you, preset, _( "FOOD TO SMOKE" ), make_raw_stats );

    smoke_s.add_nearby_items( pickup_range );
    smoke_s.add_character_items( you );

    smoke_s.set_title( _( "Insert food into smoking rack" ) );
    smoke_s.set_hint( _( "To select items, type a number before selecting." ) );
    smoke_s.set_invlet_type( inventory_selector::selector_invlet_type::SELECTOR_INVLET_ALPHA );

    if( smoke_s.empty() ) {
        popup( std::string( _( "You don't have any food that can be smoked." ) ), PF_GET_KEY );
        return drop_locations();
    }

    return smoke_s.execute();
}

namespace game_menus::inv
{

class compare_item_menu : public cataimgui::window
{
    public:
        compare_item_menu( const item &first, const item &second, const std::string &confirm_message = "" );
        bool show();

    protected:
        void draw_controls() override;
        cataimgui::bounds get_bounds() override;

    private:
        item first;
        item second;
        const std::string confirm_message;
        input_context ctxt;
        std::vector<iteminfo> first_info;
        std::vector<iteminfo> second_info;
        cataimgui::scroll s = cataimgui::scroll::none;
};

} // namespace game_menus::inv

game_menus::inv::compare_item_menu::compare_item_menu( const item &first, const item &second,
        const std::string &confirm_message ) :
    cataimgui::window( "compare", ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                       ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoNavInputs ),
    first( first ),
    second( second ),
    confirm_message( confirm_message )
{
    ctxt.register_action( "HELP_KEYBINDINGS" );
    if( !confirm_message.empty() ) {
        ctxt.register_action( "CONFIRM" );
    }
    ctxt.register_action( "QUIT" );
    ctxt.register_navigate_ui_list();
    ctxt.set_timeout( 10 );

    // todo: regen info when toggling language?
    const ccb::sim::WorldRuntime *const wr = g != nullptr ? &g->runtime() : nullptr;
    ccb::domains::items::info( first, true, first_info, wr );
    ccb::domains::items::info( second, true, second_info, wr );
}

static void draw_column( const std::string &label, const ImVec2 &size, const item &it,
                         std::vector<iteminfo> &first, std::vector<iteminfo> &second, cataimgui::scroll &s )
{
    if( ImGui::BeginChild( label.c_str(), size ) ) {
        cataimgui::TextColoredParagraph( c_light_gray, it.tname() );
        ImGui::NewLine();
        if( it.tname().find( it.type_name() ) == std::string::npos ) {
            cataimgui::TextColoredParagraph( c_light_gray, it.type_name() );
            ImGui::NewLine();
        }
        ImGui::NewLine();
        cataimgui::set_scroll( s );
        display_item_info( first, second );
    }
    ImGui::EndChild();
}

void game_menus::inv::compare_item_menu::draw_controls()
{
    float half_width = ImGui::GetContentRegionAvail().x / 2;
    float height = ImGui::GetContentRegionAvail().y;
    ImGuiStyle &style = ImGui::GetStyle();
    float spacing_x = style.ItemSpacing.x;
    float top_y = ImGui::GetCursorPosY();
    float confirm_height = confirm_message.empty() ? 0.f : ImGui::GetFrameHeightWithSpacing();

    // cataimgui::set_scroll resets scroll, so we need a copy for parallel scrolling
    // not ideal, but this is such a special use case it's probably not worth changing
    // todo: also synchronize scrolling when using mouse wheel/dragging scroll bar?
    cataimgui::scroll s_copy = s;

    draw_column( "compare_left", ImVec2( half_width - spacing_x, height - confirm_height ), first,
                 first_info, second_info, s );
    ImGui::SetCursorPos( { half_width + spacing_x, top_y } );
    draw_column( "compare_right", ImVec2( half_width - spacing_x, height - confirm_height ), second,
                 second_info, first_info, s_copy );

    if( !confirm_message.empty() ) {
        ImGui::AlignTextToFramePadding();
        cataimgui::TextColoredParagraph( c_white, confirm_message );
        // todo: spacing should be part of paragraph so it behaves the same as other elements
        ImGui::Spacing();
        ImGui::SameLine();
        action_button( "CONFIRM", ctxt.get_button_text( "CONFIRM" ) );
        ImGui::SameLine();
        action_button( "QUIT", ctxt.get_button_text( "QUIT" ) );
    }
}

cataimgui::bounds game_menus::inv::compare_item_menu::get_bounds()
{
    return { 0.f, 0.f, ImGui::GetMainViewport()->Size.x, ImGui::GetMainViewport()->Size.y };
}

bool game_menus::inv::compare_item_menu::show()
{
    while( true ) {
        ui_manager::redraw();

        std::string action = has_button_action() ? get_button_action() : ctxt.handle_input();

        if( action == "UP" ) {
            s = cataimgui::scroll::line_up;
        } else if( action == "DOWN" ) {
            s = cataimgui::scroll::line_down;
        } else if( action == "PAGE_UP" ) {
            s = cataimgui::scroll::page_up;
        } else if( action == "PAGE_DOWN" ) {
            s = cataimgui::scroll::page_down;
        } else if( action == "HOME" ) {
            s = cataimgui::scroll::begin;
        } else if( action == "END" ) {
            s = cataimgui::scroll::end;
        } else if( action == "CONFIRM" ) {
            return true;
        } else if( action == "QUIT" ) {
            return false;
        }
    }

    return false;
}

bool game_menus::inv::confirm_compare_items( const item &first, const item &second,
        const std::string &confirm_message )
{
    return compare_item_menu( first, second, confirm_message ).show();
}

void game_menus::inv::compare( const std::optional<tripoint_rel_ms> &offset )
{
    avatar &you = get_avatar();
    you.inventory_state().inv->restack( you );

    inventory_compare_selector inv_s( you );

    inv_s.add_character_items( you );
    inv_s.set_title( _( "Compare" ) );
    inv_s.set_hint( _( "Select two items to compare them." ) );

    if( offset ) {
        inv_s.add_map_items( you.pos_bub() + *offset );
        inv_s.add_vehicle_items( you.pos_bub() + *offset );
    } else {
        inv_s.add_nearby_items();
    }

    if( inv_s.empty() ) {
        popup( std::string( _( "There are no items to compare." ) ), PF_GET_KEY );
        return;
    }

    do {
        const auto to_compare = inv_s.execute();

        if( to_compare.first == nullptr || to_compare.second == nullptr ) {
            break;
        }

        compare_item_menu menu( *to_compare.first, *to_compare.second );
        menu.show();
    } while( true );
}

void game_menus::inv::reassign_letter( item &it )
{
    avatar &you = get_avatar();
    while( true ) {
        const int invlet = popup_getkey(
                               _( "Enter new letter.  Press SPACE to clear a manually-assigned letter, ESCAPE to cancel." ) );

        if( invlet == KEY_ESCAPE ) {
            break;
        } else if( invlet == ' ' ) {
            ccb::domains::character::reassign_item( you,  it, 0 );
            const std::string auto_setting = get_option<std::string>( "AUTO_INV_ASSIGN" );
            if( auto_setting == "enabled" || ( auto_setting == "favorites" && it.is_favorite ) ) {
                popup_getkey(
                    _( "Note: The Auto Inventory Letters setting might still reassign a letter to this item.\n"
                       "If this is undesired, you may wish to change the setting in Options." ) );
            }
            break;
        } else if( inv_chars.valid( invlet ) ) {
            ccb::domains::character::reassign_item( you,  it, invlet );
            break;
        }
    }
}

void game_menus::inv::swap_letters()
{
    avatar &you = get_avatar();
    you.inventory_state().inv->restack( you );

    inventory_pick_selector inv_s( you );

    inv_s.add_character_items( you );
    inv_s.set_title( _( "Swap Inventory Letters" ) );
    inv_s.set_display_stats( false );

    if( inv_s.empty() ) {
        popup( std::string( _( "Your inventory is empty." ) ), PF_GET_KEY );
        return;
    }

    while( true ) {
        const std::string invlets = colorize_symbols( inv_chars.get_allowed_chars(),
        [ &you ]( const std::string::value_type & elem ) {
            if( you.inventory_state().inv->assigned_invlet.count( elem ) ) {
                return c_yellow;
            } else if( ccb::domains::character::invlet_to_item( you,  elem ) != nullptr ) {
                return c_white;
            } else {
                return c_dark_gray;
            }
        } );

        inv_s.set_hint( invlets );

        item_location loc = inv_s.execute();

        if( !loc ) {
            break;
        }

        reassign_letter( *loc );
    }
}

static item_location autodoc_internal( Character &you, Character &patient,
                                       const inventory_selector_preset &preset, int radius, bool surgeon = false )
{
    inventory_pick_selector inv_s( you, preset );
    std::string hint;
    int drug_count = 0;

    if( !surgeon ) { //surgeon use their own anesthetic, player just need money
        if( patient.has_flag( json_flag_PAIN_IMMUNE ) ) {
            hint = _( "<color_yellow>Patient has deadened nerves.  Anesthesia unneeded.</color>" );
        } else if( patient.has_bionic( bio_painkiller ) ) {
            hint = _( "<color_yellow>Patient has Sensory Dulling CBM installed.  Anesthesia unneeded.</color>" );
        } else {
            const temp_crafting_inventory &crafting_inv = you.crafting_inventory();
            std::vector<const item *> a_filter = crafting_inv.items_with( []( const item & it ) {
                return it.has_quality( qual_ANESTHESIA );
            } );
            for( const item *anesthesia_item : a_filter ) {
                if( anesthesia_item->ammo_remaining( ) >= 1 ) {
                    drug_count += anesthesia_item->ammo_remaining( );
                }
            }
            hint = string_format( _( "<color_yellow>Available anesthetic: %i mL</color>" ), drug_count );
        }
    }

    std::vector<const item *> install_programs = patient.crafting_inventory().items_with( [](
            const item & it ) -> bool { return it.has_flag( flag_BIONIC_INSTALLATION_DATA ); } );

    if( !install_programs.empty() ) {
        hint += string_format(
                    _( "\n<color_light_green>Found bionic installation data.  Affected CBMs are marked with an asterisk.</color>" ) );
    }

    inv_s.set_title( string_format( _( "Bionic installation patient: %s" ), patient.get_name() ) );

    inv_s.set_hint( hint );
    inv_s.set_display_stats( false );

    do {
        you.inventory_state().inv->restack( you );

        inv_s.clear_items();
        inv_s.add_character_items( you );
        if( you.getID() != patient.getID() ) {
            inv_s.add_character_items( patient );
        }
        inv_s.add_nearby_items( radius );

        if( inv_s.empty() ) {
            popup( _( "You don't have any bionics to install." ), PF_GET_KEY );
            return item_location();
        }

        item_location location = inv_s.execute();

        return location;

    } while( true );
}

namespace
{
// Menu used by Autodoc when installing a bionic
class bionic_install_preset: public inventory_selector_preset
{
    public:
        bionic_install_preset( Character &you, Character &patient ) :
            you( you ), pa( patient ) {
            append_cell( [ this ]( const item_location & loc ) {
                return get_failure_chance( loc );
            }, _( "FAILURE CHANCE" ) );

            append_cell( [ this ]( const item_location & loc ) {
                return get_operation_duration( loc );
            }, _( "OPERATION DURATION" ) );

            append_cell( [this]( const item_location & loc ) {
                return get_anesth_amount( loc );
            }, _( "ANESTHETIC REQUIRED" ) );
        }

        bool is_shown( const item_location &loc ) const override {
            return ccb::domains::items::is_bionic( *(loc) );
        }

        std::string get_denial( const item_location &loc ) const override {

            const ret_val<void> installable = ccb::domains::character::is_installable( pa,  loc.get_item(), true );
            if( installable.success() && !ccb::domains::character::has_enough_anesth( you,  *loc.get_item()->type, pa ) ) {
                const int weight = units::to_kilogram( ccb::domains::character::bodyweight( pa ) ) / 10;
                const int duration = loc.get_item()->type->bionic->difficulty * 2;
                const requirement_data req_anesth = *requirement_data_anesthetic *
                                                    duration * weight;
                return string_format( _( "%i mL" ), req_anesth.get_tools().front().front().count );
            } else if( !installable.success() ) {
                return installable.str();
            }

            return std::string();
        }

    protected:
        Character &you;
        Character &pa;

    private:
        // Returns a formatted string of how long the operation will take.
        std::string get_operation_duration( const item_location &loc ) {
            const int difficulty = loc.get_item()->type->bionic->difficulty;
            // 20 minutes per bionic difficulty.
            return to_string( time_duration::from_minutes( difficulty * 20 ) );
        }

        // Failure chance for bionic install. Combines multiple other functions together.
        std::string get_failure_chance( const item_location &loc ) {

            const int difficulty = loc.get_item()->type->bionic->difficulty;
            int chance_of_failure = 100;
            Character &installer = you;

            std::vector<const item *> install_programs = you.crafting_inventory().items_with( [loc](
                    const item & it ) -> bool { return it.typeId() == loc.get_item()->type->bionic->installation_data; } );

            const bool has_install_program = !install_programs.empty();

            if( get_player_character().has_trait( trait_DEBUG_BIONICS ) ||
                get_player_character().has_flag( json_flag_MANUAL_CBM_INSTALLATION ) ) {
                chance_of_failure = 0;
            } else {
                chance_of_failure = 100 - bionic_success_chance( true, has_install_program ? 10 : -1, difficulty,
                    installer );
            }

            return string_format( has_install_program ? _( "<color_white>*</color> %i%%" ) : _( "%i%%" ),
                                  chance_of_failure );
        }

        std::string get_anesth_amount( const item_location &loc ) {

            const int weight = units::to_kilogram( ccb::domains::character::bodyweight( pa ) ) / 10;
            const int duration = loc.get_item()->type->bionic->difficulty * 2;
            const requirement_data req_anesth = *requirement_data_anesthetic *
                                                duration * weight;
            int count = 0;
            if( !req_anesth.get_tools().empty() && !req_anesth.get_tools().front().empty() ) {
                count = req_anesth.get_tools().front().front().count;
            }
            return string_format( _( "%i mL" ), count );
        }
};

// Menu used by surgeon when installing a bionic
class bionic_install_surgeon_preset : public inventory_selector_preset
{
    public:
        bionic_install_surgeon_preset( Character &you, Character &patient ) :
            you( you ), pa( patient ) {
            append_cell( [this]( const item_location & loc ) {
                return get_failure_chance( loc );
            }, _( "FAILURE CHANCE" ) );

            append_cell( [this]( const item_location & loc ) {
                return get_operation_duration( loc );
            }, _( "OPERATION DURATION" ) );

            append_cell( [this]( const item_location & loc ) {
                return get_money_amount( loc );
            }, _( "PRICE" ) );
        }

        bool is_shown( const item_location &loc ) const override {
            return ( loc->is_owned_by( you ) || loc->is_owned_by( pa ) ) && ccb::domains::items::is_bionic( *(loc) );
        }

        std::string get_denial( const item_location &loc ) const override {
            if( you.is_npc() ) {
                int const price = npc_trading::bionic_install_price( you, pa, loc );
                ret_val<void> const refusal =
                    you.as_npc()->wants_to_sell( loc, price );
                if( !refusal.success() ) {
                    std::string refused_text = refusal.str();
                    parse_tags( refused_text, you, pa );
                    return refused_text;
                }
            }
            const ret_val<void> installable = ccb::domains::character::is_installable( pa,  loc.get_item(), false );
            return installable.str();
        }

    protected:
        Character &you;
        Character &pa;

    private:
        // Returns a formatted string of how long the operation will take.
        std::string get_operation_duration( const item_location &loc ) {
            const int difficulty = loc.get_item()->type->bionic->difficulty;
            // 20 minutes per bionic difficulty.
            return to_string( time_duration::from_minutes( difficulty * 20 ) );
        }

        // Failure chance for bionic install. Combines multiple other functions together.
        std::string get_failure_chance( const item_location &loc ) {

            const int difficulty = loc.get_item()->type->bionic->difficulty;
            int chance_of_failure = 100;
            Character &installer = you;

            if( get_player_character().has_trait( trait_DEBUG_BIONICS ) ||
                get_player_character().has_flag( json_flag_MANUAL_CBM_INSTALLATION ) ) {
                chance_of_failure = 0;
            } else {
                chance_of_failure = 100 - bionic_success_chance( true, 20, difficulty, installer );
            }

            return string_format( _( "%i%%" ), chance_of_failure );
        }

        std::string get_money_amount( const item_location &loc ) {
            return format_money( npc_trading::bionic_install_price( you, pa, loc ) );
        }
};
} // namespace

item_location game_menus::inv::install_bionic( Character &installer, Character &patron,
        Character &patient, bool surgeon )
{
    if( surgeon ) {
        return autodoc_internal( patron, patient, bionic_install_surgeon_preset( installer, patient ), 5,
                                 surgeon );
    } else {
        return autodoc_internal( patron, patient, bionic_install_preset( installer, patient ), 5 );
    }

}

namespace
{
class change_sprite_inventory_preset: public inventory_selector_preset
{
    public:
        explicit change_sprite_inventory_preset( Character &pl ) :
            you( pl ) {
            append_cell( []( const item_location & loc ) -> std::string {
                if( loc->has_var( "sprite_override" ) ) {
                const itype_id sprite_override( std::string( loc->get_var( "sprite_override" ) ) );
                    const std::string variant = loc->get_var( "sprite_override_variant" );
                    if( !item::type_is_defined( sprite_override ) ) {
                        return _( "Unknown" );
                    }
                    item tmp( sprite_override );
                    ccb::domains::items::set_itype_variant( tmp,  variant );
                    return tmp.tname();
                }
                return _( "Default" );
            }, _( "Shown as" ) );
        }

        bool is_shown( const item_location &loc ) const override {
            return loc->is_armor();
        }

    protected:
        Character &you;
};
} // namespace

item_location game_menus::inv::change_sprite( Character &you )
{
    return inv_internal( you, change_sprite_inventory_preset( you ),
                         _( "Change appearance of your armor:" ), -1,
                         _( "You have nothing to wear." ) );
}

namespace
{
class unload_selector_preset : public inventory_selector_preset
{
    public:
        explicit unload_selector_preset() : you( get_avatar() ) {
            _pk_type = { pocket_type::CONTAINER, pocket_type::MOD };
        }
        bool is_shown( const item_location &location ) const override {
            return !location.is_invisible_installed_gunmod( ) &&
                   ccb::domains::character::rate_action_unload( you,  *location ) == hint_rating::good;
        }
    private:
        const Character &you;
};
} // namespace

std::pair<item_location, bool> game_menus::inv::unload( Character &you )
{
    const unload_selector_preset preset;
    unload_selector inv_s( you, preset );

    inv_s.set_title( _( "Unload item" ) );
    inv_s.set_display_stats( false );

    you.inventory_state().inv->restack( you );

    inv_s.clear_items();

    inv_s.add_character_items( you );
    inv_s.add_nearby_items( 1 );

    if( inv_s.empty() ) {
        popup( _( "You have nothing to unload." ), PF_GET_KEY );
        return std::make_pair( item_location(), false );
    }

    return inv_s.execute();
}

namespace
{
class select_ammo_inventory_preset : public inventory_selector_preset
{
    public:
        select_ammo_inventory_preset( Character &you, const item_location &target,
                                      bool empty ) : you( you ),
            target( target ), empty( empty ) {
            _indent_entries = false;
            _collate_entries = true;

            append_cell( [&you]( const item_location & loc ) {
                bool is_ammo_container = ccb::domains::items::is_ammo_container( *(loc) );
                Character &player_character = get_player_character();
                if( is_ammo_container || loc->is_container() ) {
                    if( is_ammo_container && you.is_worn( *loc ) ) {
                        return loc->type_name();
                    }
                    return string_format( _( "%s, %s" ), loc->type_name(), loc.describe( &player_character ) );
                }
                return loc.describe( &player_character );
            }, _( "LOCATION" ) );

            append_cell( [&you, target]( const item_location & loc ) {
                const std::vector<reload_target> targets = get_possible_reload_targets( target );
                const reload_target *match = find_matching_reload_target( targets, loc );
                if( match == nullptr ) {
                    return std::string();
                }
                if( match->target == target ) {
                    return std::string();
                }
                return string_format( _( "%s, %s" ), match->target->type_name(),
                                      match->target.describe( &you ) );
            }, _( "DESTINATION" ) );

            append_cell( []( const inventory_entry & entry ) {
                if( entry.any_item()->is_ammo() ) {
                    return std::to_string( entry.chosen_count );
                }
                return std::string();
            }, _( "AMOUNT" ) );

            append_cell( [&you, &target]( const item_location & loc ) {
                item::reload_option opt( &you, target, loc,
                                         item::reload_option::POCKET_FALLBACK );
                // propagate entry.chosen_count here somehow?
                return std::to_string( opt.moves() );
            }, _( "MOVES" ) );

            append_cell( []( const item_location & loc ) {
                const itype *ammo = ccb::domains::items::is_ammo_container( *(loc) ) ? ccb::domains::items::ammo_data( ccb::domains::items::first_ammo( *(loc) ) ) :
                                    ccb::domains::items::ammo_data( *(loc) );
                if( ammo ) {
                    const damage_instance &dam = ammo->ammo->damage;
                    return std::to_string( static_cast<int>( dam.total_damage() ) );
                }
                return std::string();
            }, _( "DAMAGE" ) );

            append_cell( []( const item_location & loc ) {
                const itype *ammo = ccb::domains::items::is_ammo_container( *(loc) ) ? ccb::domains::items::ammo_data( ccb::domains::items::first_ammo( *(loc) ) ) :
                                    ccb::domains::items::ammo_data( *(loc) );
                if( ammo ) {
                    const damage_instance &dam = ammo->ammo->damage;
                    return std::to_string( static_cast<int>( dam.empty() ? 0.0f : ( *dam.begin() ).res_pen ) );
                }
                return std::string();
            }, _( "PIERCE" ) );
        }

        bool is_shown( const item_location &loc ) const override {
            // todo: allow to reload a magazine/magazine well from a container pocket on the same item
            map &here = get_map();

            if( loc.parent_item() == target ) {
                return false;
            }

            if( loc->made_of( phase_id::LIQUID ) && loc.where() == item_location::type::map ) {
                if( !here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_LIQUIDCONT, loc.pos_bub( here ) ) ) {
                    return false;
                }
            }

            if( ccb::domains::items::is_frozen_liquid( *(loc) ) ) {
                return false;
            }

            if( !empty && loc->is_magazine() && !loc->ammo_remaining( ) ) {
                return false;
            }

            const std::vector<reload_target> targets = get_possible_reload_targets( target );
            for( const reload_target &rt : targets ) {
                // Speedloader compatibility is queried on the owner gun, not
                // on a specific well pocket.
                if( loc->has_flag( flag_SPEEDLOADER ) && ccb::domains::items::allows_speedloader( *(rt.target),  loc->typeId() ) &&
                    loc->ammo_remaining() > 1 && rt.target->ammo_remaining() < 1 &&
                    rt.target.can_reload_with( loc, true ) ) {
                    return true;
                }
            }
            return find_matching_reload_target( targets, loc ) != nullptr;
        }

        // sort in order of move cost (ascending), then remaining ammo (descending) with empty magazines always last
        bool sort_compare( const inventory_entry &lhs, const inventory_entry &rhs ) const override {
            const item_location &left = lhs.any_item();
            const item_location &right = rhs.any_item();

            if( left->ammo_remaining( ) == 0 || right->ammo_remaining( ) == 0 ) {
                return ( left->ammo_remaining( ) != 0 ) > ( right->ammo_remaining( ) != 0 );
            }

            if( left.obtain_cost( you ) != right.obtain_cost( you ) ) {
                return left.obtain_cost( you ) < right.obtain_cost( you );
            }

            if( left->ammo_remaining( ) != right->ammo_remaining( ) ) {
                return left->ammo_remaining( ) > right->ammo_remaining( );
            }

            return inventory_selector_preset::sort_compare( lhs, rhs );
        }

    private:
        Character &you;
        const item_location target;
        bool empty;
};
} // namespace

item::reload_option game_menus::inv::select_ammo( Character &you, const item_location &loc,
        bool prompt, bool empty )
{
    const select_ammo_inventory_preset preset( you, loc, empty );
    ammo_inventory_selector inv_s( you, loc, preset );

    inv_s.set_title( string_format( ccb::domains::items::is_watertight_container( *(loc) ) ? _( "Refill %s" ) :
                                    loc->has_flag( flag_RELOAD_AND_SHOOT ) ? _( "Select ammo for %s" ) : _( "Reload %s" ),
                                    loc->display_name() ) );
    inv_s.set_hint( _( "Choose ammo to reload" ) );
    inv_s.set_display_stats( false );

    inv_s.clear_items();
    inv_s.add_character_items( you );
    inv_s.add_nearby_items( 1 );
    inv_s.set_all_entries_chosen_count();

    if( inv_s.empty() ) {
        popup( _( "You have nothing to reload." ), PF_GET_KEY );
        return item::reload_option();
    }

    drop_location selected;
    if( !prompt && inv_s.item_entry_count() == 1 ) {
        selected = inv_s.get_only_choice();
    } else {
        selected = inv_s.execute();
    }

    if( !selected.first ) {
        return item::reload_option();
    }

    // The selector lists one entry per ammo source. When the picked source
    // matches multiple reload targets (sibling wells, multiple loaded mags
    // of the same type), disambiguate via a follow-up uilist instead of
    // duplicating selector entries per (source, target) pair.
    const std::vector<reload_target> targets = get_possible_reload_targets( loc );
    const std::vector<const reload_target *> matches =
        find_all_matching_reload_targets( targets, selected.first );
    if( matches.empty() ) {
        return item::reload_option();
    }

    const reload_target *match = matches.front();
    bool disambiguated = false;
    if( matches.size() > 1 ) {
        // Disambiguate: prompt the player, suffixing labels with (well N) when
        // labels would otherwise collide on the same owner.
        std::map<const item *, int> wells_per_owner;
        std::map<std::pair<const item *, itype_id>, int> mags_per_owner_type;
        for( const reload_target *rt : matches ) {
            if( rt->kind == reload_target::kind::well ) {
                wells_per_owner[rt->owner.get_item()]++;
            } else {
                mags_per_owner_type[ {rt->owner.get_item(), rt->target->typeId()}]++;
            }
        }
        std::map<const item *, int> well_counters;
        std::map<std::pair<const item *, itype_id>, int> mag_counters;
        uilist menu;
        menu.text = string_format( _( "Reload which destination on %s?" ),
                                   loc->display_name() );
        for( size_t i = 0; i < matches.size(); ++i ) {
            const reload_target &rt = *matches[i];
            std::string label;
            if( rt.kind == reload_target::kind::well ) {
                int idx = 0;
                std::string well_desc;
                for( const item_pocket *p : ccb::domains::items::get_pockets( *(rt.owner), 
                []( const item_pocket & ) {
                return true;
            } ) ) {
                    if( idx == rt.pocket_index && p->is_type( pocket_type::MAGAZINE_WELL ) ) {
                        const pocket_data *pd = p->get_pocket_data();
                        const std::string display = pd ? pd->pocket_name.translated() : std::string();
                        const itype_id default_mag = p->magazine_default();
                        if( !display.empty() ) {
                            well_desc = display;
                        } else if( !default_mag.is_null() ) {
                            well_desc = item::find_type( default_mag )->nname( 1 );
                        } else {
                            well_desc = string_format( _( "magazine well %d" ), rt.ui_well_index + 1 );
                        }
                        break;
                    }
                    ++idx;
                }
                label = string_format( _( "%s: %s" ), rt.owner->tname(), well_desc );
                if( wells_per_owner[rt.owner.get_item()] > 1 ) {
                    const int n = ++well_counters[rt.owner.get_item()];
                    //~ %1$s is owner+well description, %2$d is 1-indexed well number on that owner
                    label = string_format( _( "%1$s (well %2$d)" ), label, n );
                }
            } else if( rt.kind == reload_target::kind::integral_magazine ) {
                int idx = 0;
                std::string mag_desc;
                for( const item_pocket *p : ccb::domains::items::get_pockets( *(rt.owner), 
                []( const item_pocket & ) {
                return true;
            } ) ) {
                    if( idx == rt.pocket_index && p->is_type( pocket_type::MAGAZINE ) ) {
                        const pocket_data *pd = p->get_pocket_data();
                        const std::string display = pd ? pd->pocket_name.translated() : std::string();
                        if( !display.empty() ) {
                            mag_desc = display;
                        }
                        break;
                    }
                    ++idx;
                }
                label = mag_desc.empty()
                        ? string_format( _( "%s: integral magazine" ), rt.owner->tname() )
                        : string_format( _( "%s: %s" ), rt.owner->tname(), mag_desc );
            } else {
                //~ %1$s is the gun or gunmod that holds the magazine, %2$s is the magazine's tname
                label = string_format( _( "%1$s: top up %2$s" ), rt.owner->tname(),
                                       rt.target->tname() );
                const std::pair<const item *, itype_id> key { rt.owner.get_item(), rt.target->typeId() };
                if( mags_per_owner_type[key] > 1 ) {
                    const int n = ++mag_counters[key];
                    //~ %1$s is "<owner>: top up <mag name>", %2$d is 1-indexed well number on that owner
                    label = string_format( _( "%1$s (well %2$d)" ), label, n );
                }
            }
            menu.addentry( static_cast<int>( i ), true, MENU_AUTOASSIGN, label );
        }
        menu.query();
        if( menu.ret < 0 || menu.ret >= static_cast<int>( matches.size() ) ) {
            return item::reload_option();
        }
        match = matches[menu.ret];
        disambiguated = true;
    }

    item::reload_option opt( &you, match->target, selected.first, match->pocket_index );
    if( disambiguated && !inv_s.last_choice_count_player_adjusted() ) {
        // Refill to the chosen target's own capacity when the seeded count
        // (from a sibling match) came back unmodified.
        opt.qty( INT_MAX );
    } else {
        opt.qty( selected.second );
    }

    return opt;
}

namespace
{

int resolve_pocket_headless_choice( const std::optional<int> &chosen,
                                    const std::vector<ccb::core::ui_prompt_option> &options )
{
    if( !chosen.has_value() ) {
        return UILIST_CANCEL;
    }
    const bool valid = std::any_of( options.begin(), options.end(),
    [&chosen]( const ccb::core::ui_prompt_option & opt ) {
        return opt.enabled && opt.retval == *chosen;
    } );
    return valid ? *chosen : UILIST_CANCEL;
}

void collect_pocket_prompt_options( item_location il, const std::string &depth,
                                    std::vector<ccb::core::ui_prompt_option> &options,
                                    int &next_idx )
{
    item &i = *il;
    if( ccb::domains::items::get_container_pockets( i ).empty() ) {
        return;
    }
    options.push_back( { -1, "", string_format( "%s%s", depth, i.display_name() ), false } );
    int pocket_num = 1;
    for( item_pocket *it_pocket : ccb::domains::items::get_container_pockets( i ) ) {
        const std::string temp = string_format( "%d -", pocket_num );
        options.push_back( {
            next_idx,
            string_format( "pocket_%d", next_idx ),
            string_format( "%s%s %s/%s",
            depth,
            temp,
            vol_to_info( "", "", it_pocket->contents_volume() ).sValue,
            vol_to_info( "", "", it_pocket->volume_capacity() ).sValue ),
            true
        } );
        ++next_idx;
        ++pocket_num;
        for( item *it : it_pocket->all_items_top() ) {
            collect_pocket_prompt_options( item_location( il, it ), depth + "  ", options, next_idx );
        }
    }
}

class pocket_favorite_callback : public uilist_callback
{
    private:
        std::vector<std::tuple<item_pocket *, int, uilist_entry *, item_location>> saved_pockets;
        bool whitelist = true;
        std::pair<item *, item_pocket *> item_to_move = { nullptr, nullptr };
        bool needs_to_refresh = false;
        std::string uilist_text;
        std::vector<item_location> to_organize;

        void move_item( uilist *menu, item_pocket *selected_pocket );
        void refresh_columns( uilist *menu );
        void add_pockets( item_location il, uilist &pocket_selector, const std::string &depth );
    public:
        explicit pocket_favorite_callback( const std::string &uilist_text,
                                           const std::vector<item_location> &to_organize,
                                           uilist &pocket_selector );
        void refresh( uilist *menu ) override;
        float desired_extra_space_right( ) override {
            return std::max( ImGui::GetMainViewport()->Size.x / 2,
                             ImGui::GetMainViewport()->Size.x - ( 50 * ImGui::CalcTextSize( "X" ).x ) );
        }
        bool key( const input_context &, const input_event &event, int entnum, uilist *menu ) override;
};

void pocket_favorite_callback::refresh( uilist *menu )
{
    if( needs_to_refresh ) {
        refresh_columns( menu );
        needs_to_refresh = false;
    }

    item_pocket *selected_pocket = nullptr;
    int i = 0;
    int pocket_num = 0;
    for( std::tuple<item_pocket *, int, uilist_entry *, item_location> &pocket_val : saved_pockets ) {
        item_pocket *pocket = std::get<0>( pocket_val );
        if( pocket == nullptr || ( pocket->get_pocket_data() &&
                                   !pocket->is_type( pocket_type::CONTAINER ) ) ) {
            ++i;
            continue;
        }

        if( i == menu->previewing ) {
            selected_pocket = pocket;
            pocket_num = std::get<1>( pocket_val ) + 1;
            break;
        }
        ++i;
    }

    if( selected_pocket != nullptr && !selected_pocket->is_forbidden() ) {
        std::vector<iteminfo> info;

        ImGui::TableSetColumnIndex( 2 );
        ImGui::PushStyleColor( ImGuiCol_Text, c_light_gray );
        ImGui::TextWrapped( "%s", _( "Currently modifying " ) );
        ImGui::SameLine( 0.0, 0.0 );
        ImGui::PushStyleColor( ImGuiCol_Text, c_light_blue );
        ImGui::TextWrapped( "%s", whitelist ? _( "whitelist" ) : _( "blacklist" ) );
        ImGui::PopStyleColor();
        ImGui::PopStyleColor();
        ImGui::NewLine();
        ImGui::NewLine();

        ccb::sim::WorldRuntime *const wr = g != nullptr ? &g->runtime() : nullptr;
        const Character *const viewer = wr != nullptr ? &wr->player() : nullptr;
        selected_pocket->general_info( info, pocket_num, true, viewer );
        cataimgui::draw_colored_text( format_item_info( info, {} ) );
        info.clear();

        selected_pocket->favorite_info( info, wr );
        cataimgui::draw_colored_text( format_item_info( info, {} ) );
        info.clear();

        selected_pocket->contents_info( info, pocket_num, true, viewer );
        cataimgui::draw_colored_text( format_item_info( info, {} ) );
    }
}

pocket_favorite_callback::pocket_favorite_callback( const std::string &uilist_text,
        const std::vector<item_location> &to_organize, uilist &pocket_selector )
    : uilist_text( uilist_text ), to_organize( to_organize )
{
    for( const item_location &il : to_organize ) {
        add_pockets( il, pocket_selector, "" );
    }
}

void pocket_favorite_callback::add_pockets( item_location il,
        uilist &pocket_selector,
        const std::string &depth )
{
    item &i = *il;
    if( ccb::domains::items::get_container_pockets( i ).empty() ) {
        return;
    }

    pocket_selector.addentry( -1, false, '\0', string_format( "%s%s", depth, i.display_name() ) );
    saved_pockets.emplace_back( nullptr, 0, nullptr, item_location() );

    uilist_entry *item_entry = &pocket_selector.entries.back();
    int pocket_num = 1;
    for( item_pocket *it_pocket : ccb::domains::items::get_container_pockets( i ) ) {
        std::string temp = string_format( "%d -", pocket_num );

        pocket_selector.addentry( 0, true, '\0', string_format( "%s%s %s/%s",
                depth,
                temp,
                vol_to_info( "", "", it_pocket->contents_volume() ).sValue,
                vol_to_info( "", "", it_pocket->volume_capacity() ).sValue ) );
        saved_pockets.emplace_back( it_pocket, pocket_num - 1, item_entry, il );
        pocket_num++;

        for( item *it : it_pocket->all_items_top() ) {
            add_pockets( item_location( il, it ), pocket_selector, depth + "  " );
        }
    }
}

void pocket_favorite_callback::refresh_columns( uilist *menu )
{
    menu->entries.clear();
    saved_pockets.clear();
    for( const item_location &il : to_organize ) {
        add_pockets( il, *menu, "" );
    }
    menu->setup();
}

void pocket_favorite_callback::move_item( uilist *menu, item_pocket *selected_pocket )
{
    if( item_to_move.second == nullptr ) {
        const std::string prompt_title = _( "Select an item from the pocket" );
        std::vector<item *> item_list;
        for( item *it_in : selected_pocket->all_items_top() ) {
            item_list.emplace_back( it_in );
        }

        std::sort( item_list.begin(), item_list.end() );

        int selected_ret = UILIST_CANCEL;
        if( item_list.empty() ) {
            const std::string msg = _( "No items in the pocket." );
            if( ccb::core::try_headless_notify_popup( "item_contents::move_item", msg ) ) {
                add_msg( m_info, "%s", msg );
            } else {
                popup( msg, PF_GET_KEY );
            }
        } else if( ccb::core::has_active_ui_prompt_hook() ) {
            std::vector<ccb::core::ui_prompt_option> options;
            options.reserve( item_list.size() );
            for( size_t idx = 0; idx < item_list.size(); ++idx ) {
                options.push_back( {
                    static_cast<int>( idx ),
                    std::to_string( idx ),
                    item_list[idx]->display_name(),
                    true
                } );
            }
            selected_ret = resolve_pocket_headless_choice(
                               ccb::core::try_headless_choose(
                                   "item_contents::move_item", prompt_title, options, true ),
                               options );
        } else {
            uilist selector_menu;
            selector_menu.title = prompt_title;
            for( const item *it : item_list ) {
                selector_menu.addentry( it->display_name() );
            }
            selector_menu.query();
            selected_ret = selector_menu.ret;
        }

        if( selected_pocket->get_pocket_data()->_no_unload ) {
            const std::string msg = _( "Can't unload that." );
            if( ccb::core::try_headless_notify_popup( "item_contents::move_item", msg ) ) {
                add_msg( m_info, "%s", msg );
            } else {
                popup( msg, PF_GET_KEY );
            }
            selected_ret = -1;
            item_to_move = { nullptr, nullptr };
            refresh_columns( menu );
        }

        if( selected_ret >= 0 && static_cast<size_t>( selected_ret ) < item_list.size() ) {
            item_to_move = { item_list[selected_ret], selected_pocket };
        }

        if( item_to_move.first != nullptr ) {
            menu->settext( string_format( "%s: %s", _( "Moving" ), item_to_move.first->display_name() ) );
            refresh_columns( menu );

            auto itt = saved_pockets.begin();
            for( uilist_entry &entry : menu->entries ) {
                if( entry.enabled && !std::get<0>( *itt )->can_contain( *item_to_move.first ).success() ) {
                    entry.enabled = false;
                }

                if( entry.enabled && ccb::internal::item_sub_split::is_pocket_in_item( item_to_move.first,
                        std::get<0>( *itt ) ) ) {
                    entry.enabled = false;
                }

                if( entry.enabled
                    && !std::get<3>( *itt ).parents_can_contain_recursive( item_to_move.first ).success()
                  ) {
                    entry.enabled = false;
                }

                ++itt;
            }
        }
    } else {
        ret_val<item_pocket::contain_code> contain = selected_pocket->can_contain( *item_to_move.first );

        bool cant_reload = false;
        std::string reload_fail;
        if( selected_pocket->get_pocket_data()->_no_reload ) {
            cant_reload = true;
            reload_fail = _( "destination container can't be reloaded." );
        }

        if( contain.success() && !cant_reload ) {
            get_avatar().as_character()->store( selected_pocket, *item_to_move.first );
        } else {
            const std::string base_string = _( "Cannot put item in pocket because %s" );
            const std::string msg = string_format( base_string, cant_reload ? reload_fail : contain.str() );
            if( ccb::core::try_headless_notify_popup( "item_contents::move_item", msg ) ) {
                add_msg( m_info, "%s", msg );
            } else {
                popup( msg );
            }
        }
        item_to_move = { nullptr, nullptr };

        menu->settext( uilist_text );

        refresh_columns( menu );
    }
}

bool pocket_favorite_callback::key( const input_context &ctxt, const input_event &event, int,
                                    uilist *menu )
{
    item_pocket *selected_pocket = nullptr;
    int i = 0;
    int pocket_num = 0;
    for( std::tuple<item_pocket *, int, uilist_entry *, item_location> &pocket_val : saved_pockets ) {
        item_pocket *pocket = std::get<0>( pocket_val );
        if( pocket == nullptr || ( pocket->get_pocket_data() &&
                                   !pocket->is_type( pocket_type::CONTAINER ) ) ) {
            ++i;
            continue;
        }

        if( i == menu->selected ) {
            selected_pocket = pocket;
            pocket_num = std::get<1>( pocket_val ) + 1;
            break;
        }
        ++i;
    }
    if( selected_pocket == nullptr ) {
        return false;
    }

    const std::string remove_prefix = "<color_light_red>-</color> ";
    const std::string add_prefix = "<color_green>+</color> ";
    const std::string &action = ctxt.input_to_action( event );
    if( action == "FAV_WHITELIST" ) {
        whitelist = true;
        return true;
    } else if( action == "FAV_BLACKLIST" ) {
        whitelist = false;
        return true;
    } else if( action == "FAV_PRIORITY" ) {
        const std::string prompt_title = _( "Enter Priority" );
        if( ccb::core::has_active_ui_prompt_hook() ) {
            if( const std::optional<double> val = ccb::core::try_headless_number_input(
                    "item_contents::fav_priority", prompt_title,
                    static_cast<double>( selected_pocket->settings.priority() ) ) ) {
                selected_pocket->settings.set_priority( static_cast<int>( *val ) );
                selected_pocket->settings.set_was_edited();
            }
        } else {
            number_input_popup<int> popup( 34, selected_pocket->settings.priority(), prompt_title );
            const int ret = popup.query();
            if( !popup.cancelled() ) {
                selected_pocket->settings.set_priority( ret );
                selected_pocket->settings.set_was_edited();
            }
        }
        return true;
    } else if( action == "FAV_AUTO_PICKUP" ) {
        selected_pocket->settings.set_disabled(
            !selected_pocket->settings.is_disabled( g != nullptr ? &g->runtime() : nullptr ) );
        selected_pocket->settings.set_was_edited();
        return true;
    } else if( action == "FAV_AUTO_UNLOAD" ) {
        selected_pocket->settings.set_unloadable( !selected_pocket->settings.is_unloadable() );
        selected_pocket->settings.set_was_edited();
        return true;
    } else if( action == "FAV_MOVE_ITEM" ) {
        move_item( menu, selected_pocket );
        selected_pocket->settings.set_was_edited();
        return true;
    } else if( action == "FAV_ITEM" ) {
        const cata::flat_set<itype_id> &listed_itypes = whitelist
            ? selected_pocket->settings.get_item_whitelist()
            : selected_pocket->settings.get_item_blacklist();
        const std::string prompt_title = _( "Select an item from nearby" );
        std::vector<std::pair<itype_id, std::string>> listed_names;
        std::vector<std::pair<itype_id, std::string>> nearby_names;
        ccb::internal::item_sub_split::collect_nearby_pocket_item_names(
            selected_pocket, listed_itypes, listed_names, nearby_names, get_player_character() );
        int selected = UILIST_CANCEL;
        if( listed_names.empty() && nearby_names.empty() ) {
            const std::string msg = _( "No nearby items would fit here." );
            if( ccb::core::try_headless_notify_popup( "item_contents::fav_item", msg ) ) {
                add_msg( m_info, "%s", msg );
            } else {
                popup( msg, PF_GET_KEY );
            }
        } else if( ccb::core::has_active_ui_prompt_hook() ) {
            std::vector<ccb::core::ui_prompt_option> options;
            options.reserve( listed_names.size() + nearby_names.size() );
            int idx = 0;
            for( const std::pair<itype_id, std::string> &it : listed_names ) {
                options.push_back( { idx++, it.first.str(), remove_prefix + it.second, true } );
            }
            for( const std::pair<itype_id, std::string> &it : nearby_names ) {
                options.push_back( { idx++, it.first.str(), add_prefix + it.second, true } );
            }
            selected = resolve_pocket_headless_choice(
                           ccb::core::try_headless_choose(
                               "item_contents::fav_item", prompt_title, options, true ),
                           options );
        } else {
            uilist selector_menu;
            selector_menu.title = prompt_title;
            for( const std::pair<itype_id, std::string> &it : listed_names ) {
                selector_menu.addentry( remove_prefix + it.second );
            }
            for( const std::pair<itype_id, std::string> &it : nearby_names ) {
                selector_menu.addentry( add_prefix + it.second );
            }
            selector_menu.query();
            selected = selector_menu.ret;
        }

        itype_id selected_id = itype_id::NULL_ID();
        if( selected >= 0 ) {
            size_t idx = selected;
            const std::vector<std::pair<itype_id, std::string>> *names = nullptr;
            if( idx < listed_names.size() ) {
                names = &listed_names;
            } else {
                idx -= listed_names.size();
            }
            if( !names && idx < nearby_names.size() ) {
                names = &nearby_names;
            }
            if( names ) {
                selected_id = ( *names )[idx].first;
            }
        }

        if( !selected_id.is_null() ) {
            if( whitelist ) {
                selected_pocket->settings.whitelist_item( selected_id );
            } else {
                selected_pocket->settings.blacklist_item( selected_id );
            }
            selected_pocket->settings.set_was_edited();
        }

        return true;
    } else if( action == "FAV_CATEGORY" ) {
        const cata::flat_set<item_category_id> &listed_cat = whitelist
            ? selected_pocket->settings.get_category_whitelist()
            : selected_pocket->settings.get_category_blacklist();
        const std::vector<item_category> all_cat =
            ccb::internal::item_sub_split::sorted_pocket_categories( listed_cat );
        int selected_ret = UILIST_CANCEL;
        if( ccb::core::has_active_ui_prompt_hook() ) {
            std::vector<ccb::core::ui_prompt_option> options;
            options.reserve( all_cat.size() );
            for( size_t idx = 0; idx < all_cat.size(); ++idx ) {
                const item_category &cat = all_cat[idx];
                const bool in_list = listed_cat.count( cat.get_id() );
                const std::string &prefix = in_list ? remove_prefix : add_prefix;
                options.push_back( {
                    static_cast<int>( idx ),
                    cat.get_id().str(),
                    prefix + cat.name_header(),
                    true
                } );
            }
            selected_ret = resolve_pocket_headless_choice(
                               ccb::core::try_headless_choose(
                                   "item_contents::fav_category", std::string(), options, true ),
                               options );
        } else {
            uilist selector_menu;
            for( const item_category &cat : all_cat ) {
                const bool in_list = listed_cat.count( cat.get_id() );
                const std::string &prefix = in_list ? remove_prefix : add_prefix;
                selector_menu.addentry( prefix + cat.name_header() );
            }
            selector_menu.query();
            selected_ret = selector_menu.ret;
        }

        if( selected_ret >= 0 && static_cast<size_t>( selected_ret ) < all_cat.size() ) {
            const item_category_id id( all_cat.at( selected_ret ).get_id() );
            if( whitelist ) {
                selected_pocket->settings.whitelist_category( id );
            } else {
                selected_pocket->settings.blacklist_category( id );
            }
            selected_pocket->settings.set_was_edited();
        }
        return true;
    } else if( action == "FAV_SAVE_PRESET" ) {
        const std::string prompt_title = _( "Enter a preset name:" );
        const std::string default_name = selected_pocket->settings.get_preset_name().value_or( "" );
        std::optional<std::string> entered_name;
        if( ccb::core::has_active_ui_prompt_hook() ) {
            entered_name = ccb::core::try_headless_text_input(
                               "item_contents::fav_save_preset", prompt_title, default_name );
        } else {
            string_input_popup_imgui popup( 34, default_name, prompt_title );
            const std::string &rval = popup.query();
            if( !popup.cancelled() ) {
                entered_name = rval;
            }
        }
        if( entered_name.has_value() ) {
            const std::string &rval = *entered_name;
            item_pocket::load_presets();
            if( item_pocket::has_preset( rval ) ) {
                const std::string overwrite_msg = _( "Preset already exists, overwrite?" );
                const std::optional<bool> ans = ccb::core::try_headless_confirm_yn(
                                                    "item_contents::fav_save_preset_overwrite", overwrite_msg );
                if( ans ? *ans : query_yn( overwrite_msg ) ) {
                    item_pocket::delete_preset( item_pocket::find_preset( rval ) );
                    selected_pocket->settings.set_preset_name( rval );
                    item_pocket::add_preset( selected_pocket->settings );
                }
            } else {
                selected_pocket->settings.set_preset_name( rval );
                item_pocket::add_preset( selected_pocket->settings );
            }
        }
        return true;
    } else if( action == "FAV_APPLY_PRESET" ) {
        item_pocket::load_presets();
        const std::string prompt_title = _( "Select a preset" );
        int selected_ret = UILIST_CANCEL;
        if( ccb::core::has_active_ui_prompt_hook() ) {
            std::vector<ccb::core::ui_prompt_option> options;
            options.reserve( item_pocket::pocket_presets.size() );
            for( size_t idx = 0; idx < item_pocket::pocket_presets.size(); ++idx ) {
                const std::string &name = item_pocket::pocket_presets[idx].get_preset_name().value();
                options.push_back( { static_cast<int>( idx ), name, name, true } );
            }
            selected_ret = resolve_pocket_headless_choice(
                               ccb::core::try_headless_choose(
                                   "item_contents::fav_apply_preset", prompt_title, options, true ),
                               options );
        } else {
            uilist selector_menu;
            selector_menu.title = prompt_title;
            for( const item_pocket::favorite_settings &preset : item_pocket::pocket_presets ) {
                selector_menu.addentry( preset.get_preset_name().value() );
            }
            selector_menu.query();
            selected_ret = selector_menu.ret;
        }

        if( selected_ret >= 0 &&
            static_cast<size_t>( selected_ret ) < item_pocket::pocket_presets.size() ) {
            selected_pocket->settings = item_pocket::pocket_presets[selected_ret];
        }
        return true;
    } else if( action == "FAV_DEL_PRESET" ) {
        item_pocket::load_presets();
        int selected_ret = UILIST_CANCEL;
        if( ccb::core::has_active_ui_prompt_hook() ) {
            std::vector<ccb::core::ui_prompt_option> options;
            options.reserve( item_pocket::pocket_presets.size() );
            for( size_t idx = 0; idx < item_pocket::pocket_presets.size(); ++idx ) {
                const std::string &name = item_pocket::pocket_presets[idx].get_preset_name().value();
                options.push_back( { static_cast<int>( idx ), name, name, true } );
            }
            selected_ret = resolve_pocket_headless_choice(
                               ccb::core::try_headless_choose(
                                   "item_contents::fav_del_preset", std::string(), options, true ),
                               options );
        } else {
            uilist selector_menu;
            for( const item_pocket::favorite_settings &preset : item_pocket::pocket_presets ) {
                selector_menu.addentry( preset.get_preset_name().value() );
            }
            selector_menu.query();
            selected_ret = selector_menu.ret;
        }

        if( selected_ret >= 0 &&
            static_cast<size_t>( selected_ret ) < item_pocket::pocket_presets.size() ) {
            const std::string msg = string_format(
                                        _( "Are you sure you wish to delete preset %s?" ),
                                        item_pocket::pocket_presets[selected_ret].get_preset_name().value() );
            const std::optional<bool> ans = ccb::core::try_headless_confirm_yn(
                                                "item_contents::fav_del_preset_confirm", msg );
            if( ans ? *ans : query_yn( msg ) ) {
                item_pocket::delete_preset( item_pocket::pocket_presets.begin() + selected_ret );
            }
        }
        return true;
    } else if( action == "FAV_WHITELIST_CONTENTS" ) {
        ccb::internal::item_sub_split::whitelist_pocket_contents( selected_pocket );
        return true;
    } else if( action == "FAV_CLEAR" ) {
        const std::string msg = string_format(
                                    _( "Are you sure you want to clear settings for pocket %d?" ), pocket_num );
        const std::optional<bool> ans = ccb::core::try_headless_confirm_yn(
                                            "item_contents::fav_clear", msg );
        if( ans ? *ans : query_yn( msg ) ) {
            selected_pocket->settings.clear();
            selected_pocket->settings.set_was_edited();
        }
        return true;
    } else if( action == "FAV_CONTEXT_MENU" ) {
        static const std::array<std::string, 13> fav_actions = {
            "FAV_MOVE_ITEM",
            "FAV_ITEM",
            "FAV_CATEGORY",
            "FAV_WHITELIST",
            "FAV_BLACKLIST",
            "FAV_PRIORITY",
            "FAV_AUTO_PICKUP",
            "FAV_AUTO_UNLOAD",
            "FAV_SAVE_PRESET",
            "FAV_APPLY_PRESET",
            "FAV_DEL_PRESET",
            "FAV_WHITELIST_CONTENTS",
            "FAV_CLEAR"
        };
        const std::string prompt_title = _( "Action to take on this pocket" );
        int cmenu_ret = UILIST_CANCEL;
        if( ccb::core::has_active_ui_prompt_hook() ) {
            std::vector<ccb::core::ui_prompt_option> options;
            options.reserve( fav_actions.size() );
            for( size_t idx = 0; idx < fav_actions.size(); ++idx ) {
                options.push_back( {
                    static_cast<int>( idx ),
                    fav_actions[idx],
                    ctxt.get_action_name( fav_actions[idx] ),
                    true
                } );
            }
            cmenu_ret = resolve_pocket_headless_choice(
                            ccb::core::try_headless_choose(
                                "item_contents::fav_context_menu", prompt_title, options, true ),
                            options );
        } else {
            uilist cmenu( prompt_title, {} );
            for( size_t idx = 0; idx < fav_actions.size(); ++idx ) {
                cmenu.addentry( static_cast<int>( idx ), true,
                                inp_mngr.get_first_char_for_action( fav_actions[idx], "INVENTORY" ),
                                ctxt.get_action_name( fav_actions[idx] ) );
            }
            cmenu.query();
            cmenu_ret = cmenu.ret;
        }

        std::string ev;
        if( cmenu_ret >= 0 && static_cast<size_t>( cmenu_ret ) < fav_actions.size() ) {
            ev = fav_actions[cmenu_ret];
        }
        const std::vector<input_event> evlist = inp_mngr.get_input_for_action( ev, "INVENTORY" );
        if( cmenu_ret >= 0 && static_cast<size_t>( cmenu_ret ) < fav_actions.size() && !evlist.empty() ) {
            return key( ctxt, evlist.front(), -1, menu );
        }
        return true;
    }

    return false;
}

} // namespace

void item_contents::favorite_settings_menu( item_location il )
{
    std::vector<item_location> to_organize;
    to_organize.push_back( il );
    pocket_management_menu( remove_color_tags( il->display_name() ), to_organize );
}

void pocket_management_menu( const std::string &title,
                             const std::vector<item_location> &to_organize )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        std::vector<ccb::core::ui_prompt_option> options;
        int next_idx = 0;
        for( const item_location &il : to_organize ) {
            collect_pocket_prompt_options( il, "", options, next_idx );
        }
        resolve_pocket_headless_choice(
            ccb::core::try_headless_choose(
                "item_contents::pocket_management_menu", title, options, true ),
            options );
        return;
    }

    static const std::string input_category = "INVENTORY";
    input_context ctxt( input_category );
    const std::string uilist_text = string_format(
                                        _( "Modify pocket settings and move items between pockets.  [<color_yellow>%s</color>] Context menu" ),
                                        ctxt.get_desc( "FAV_CONTEXT_MENU", 1 ) );
    uilist pocket_selector;
    pocket_favorite_callback cb( uilist_text, to_organize, pocket_selector );
    pocket_selector.title = title;
    pocket_selector.text = uilist_text;
    pocket_selector.callback = &cb;
    pocket_selector.desired_bounds = { -1.0, -1.0, 1.0, 1.0 };
    pocket_selector.input_category = input_category;
    pocket_selector.additional_actions = {
        { "FAV_PRIORITY", translation() },
        { "FAV_AUTO_PICKUP", translation() },
        { "FAV_AUTO_UNLOAD", translation() },
        { "FAV_ITEM", translation() },
        { "FAV_CATEGORY", translation() },
        { "FAV_WHITELIST", translation() },
        { "FAV_BLACKLIST", translation() },
        { "FAV_CLEAR", translation() },
        { "FAV_MOVE_ITEM", translation() },
        { "FAV_CONTEXT_MENU", translation() },
        { "FAV_SAVE_PRESET", translation() },
        { "FAV_APPLY_PRESET", translation() },
        { "FAV_DEL_PRESET", translation() },
        { "FAV_WHITELIST_CONTENTS", translation() }
    };
    pocket_selector.allow_confirm = false;
    pocket_selector.allow_additional = true;

    pocket_selector.query();
}

namespace
{

const skill_id skill_gun( "gun" );

hint_rating rate_action_change_side( const avatar &you, const item &it )
{
    if( !ccb::domains::items::is_sided( it ) ) {
        return hint_rating::cant;
    }

    return you.is_worn( it ) ? hint_rating::good : hint_rating::iffy;
}

hint_rating rate_action_disassemble( avatar &you, const item &it )
{
    if( ccb::domains::character::can_disassemble( you,  it, you.crafting_inventory() ).success() ) {
        // Possible right now
        return hint_rating::good;
    } else if( ccb::domains::items::is_disassemblable( it ) ) {
        // Potentially possible, but we currently lack requirements
        return hint_rating::iffy;
    } else {
        // Never possible
        return hint_rating::cant;
    }
}

hint_rating rate_action_view_recipe( avatar &you, const item &it )
{
    if( it.is_craft() ) {
        const recipe &craft_recipe = ccb::domains::items::get_making( it );
        if( craft_recipe.is_null() || !craft_recipe.ident().is_valid() ) {
            return hint_rating::cant;
        } else if( ccb::domains::character::get_group_available_recipes( you ).contains( &craft_recipe ) ) {
            return hint_rating::good;
        }
    } else {
        itype_id item = it.typeId();
        bool is_byproduct = false;  // product or byproduct
        bool can_craft = false;
        // Does a recipe for the item exist?
        for( const auto &[_, r] : recipe_dict ) {
            if( !r.obsolete && ( item == r.result() || r.in_byproducts( item ) ) ) {
                is_byproduct = true;
                // If a recipe exists, does my group know it?
                if( ccb::domains::character::get_group_available_recipes( you ).contains( &r ) ) {
                    can_craft = true;
                    break;
                }
            }
        }
        if( !is_byproduct ) {
            return hint_rating::cant;
        } else if( can_craft ) {
            return hint_rating::good;
        }
    }
    return hint_rating::iffy;
}

void view_recipe_crafting_menu( const item &it )
{
    avatar &you = get_avatar();
    std::string itname;
    if( it.is_craft() ) {
        recipe_id id = ccb::domains::items::get_making( it ).ident();
        if( !ccb::domains::character::get_group_available_recipes( you ).contains( &id.obj() ) ) {
            add_msg( m_info, _( "You don't know how to craft the %s!" ), id->result_name() );
            return;
        }
        ccb::legacy_frontends::menus::run_with_interactive_choices( you.world() != nullptr ? *you.world() : g->runtime(), [&]() {
            ccb::domains::character::craft( you, std::nullopt, id );
        } );
        return;
    }
    itype_id item = it.typeId();
    itname = item->nname( 1U );

    bool is_byproduct = false;  // product or byproduct
    bool can_craft = false;
    // Does a recipe for the item exist?
    for( const auto &[_, r] : recipe_dict ) {
        if( !r.obsolete && ( item == r.result() || r.in_byproducts( item ) ) ) {
            is_byproduct = true;
            // If a recipe exists, does my group know it?
            if( ccb::domains::character::get_group_available_recipes( you ).contains( &r ) ) {
                can_craft = true;
                break;
            }
        }
    }
    if( !is_byproduct ) {
        add_msg( m_info, _( "You wonder if it's even possible to craft the %s…" ), itname );
        return;
    } else if( !can_craft ) {
        add_msg( m_info, _( "You don't know how to craft the %s!" ), itname );
        return;
    }

    std::string filterstring = string_format( "r:%s", itname );
    ccb::legacy_frontends::menus::run_with_interactive_choices( you.world() != nullptr ? *you.world() : g->runtime(), [&]() {
        ccb::domains::character::craft( you, std::nullopt, recipe_id(), filterstring );
    } );
}

hint_rating rate_action_eat( const avatar &you, const item &it )
{
    if( it.is_container() ) {
        hint_rating best_rate = hint_rating::cant;
        it.visit_items( [&you, &best_rate]( item * node, item * ) {
            if( ccb::domains::character::can_consume_as_is( you,  *node ) )  {
                ret_val<edible_rating> rate = ccb::domains::character::will_eat( you,  *node );
                if( rate.success() ) {
                    best_rate = hint_rating::good;
                    return VisitResponse::ABORT;
                } else if( rate.value() != INEDIBLE && rate.value() != INEDIBLE_MUTATION ) {
                    best_rate = hint_rating::iffy;
                }
            }
            return VisitResponse::NEXT;
        } );
        return best_rate;
    }

    if( !ccb::domains::character::can_consume_as_is( you,  it ) ) {
        return hint_rating::cant;
    }

    const auto rating = ccb::domains::character::will_eat( you,  it );
    if( rating.success() ) {
        return hint_rating::good;
    } else if( rating.value() == INEDIBLE || rating.value() == INEDIBLE_MUTATION ) {
        return hint_rating::cant;
    }

    return hint_rating::iffy;
}

hint_rating rate_action_collapse( const item &it )
{
    for( const item_pocket *pocket : ccb::domains::items::get_standard_pockets( it ) ) {
        if( !pocket->settings.is_collapsed() ) {
            return hint_rating::good;
        }
    }
    return hint_rating::cant;
}

hint_rating rate_action_expand( const item &it )
{
    for( const item_pocket *pocket : ccb::domains::items::get_standard_pockets( it ) ) {
        if( pocket->settings.is_collapsed() ) {
            return hint_rating::good;
        }
    }
    return hint_rating::cant;
}

hint_rating rate_action_mend( const avatar &, const item &it )
{
    // TODO: check also if item damage could be repaired via a tool
    if( !it.faults.empty() ) {
        return hint_rating::good;
    }
    return ccb::domains::items::faults_potential( it ).empty() ? hint_rating::cant : hint_rating::iffy;
}

hint_rating rate_action_read( const avatar &you, const item &it )
{
    if( !it.is_book() ) {
        return hint_rating::cant;
    }

    std::vector<std::string> dummy;
    return ccb::domains::character::get_book_reader( you,  it, dummy ) ? hint_rating::good : hint_rating::iffy;
}

hint_rating rate_action_take_off( const avatar &you, const item &it )
{
    if( !it.is_armor() || it.has_flag( flag_NO_TAKEOFF ) || it.has_flag( flag_INTEGRATED ) ) {
        return hint_rating::cant;
    }

    if( you.is_worn( it ) ) {
        return hint_rating::good;
    }

    return hint_rating::iffy;
}

hint_rating rate_action_use( const avatar &you, const item &it )
{
    if( it.is_container() && ccb::domains::items::item_has_uses_recursive( it ) ) {
        return hint_rating::good;
    }
    if( it.is_broken() ) {
        return hint_rating::iffy;
    } else if( it.is_tool() ) {
        return ccb::domains::items::ammo_sufficient( it,  &you ) ? hint_rating::good : hint_rating::iffy;
    } else if( it.is_gunmod() ) {
        /** @EFFECT_GUN >0 allows rating estimates for gun modifications */
        if( static_cast<int>( you.get_skill_level( skill_gun ) ) == 0 ) {
            return hint_rating::iffy;
        } else {
            return hint_rating::good;
        }
    } else if( it.is_food() || it.is_medication() || it.is_book() || it.is_armor() ) {
        if( it.is_medication() && !ccb::domains::character::can_use_heal_item( you,  it ) ) {
            return hint_rating::cant;
        }
        if( it.is_comestible() && ccb::domains::items::is_frozen_liquid( it ) ) {
            return hint_rating::cant;
        }
        // The rating is subjective, could be argued as hint_rating::cant or hint_rating::good as well
        return hint_rating::iffy;
    } else if( it.type->has_use() ) {
        return hint_rating::good;
    }

    return hint_rating::cant;
}

hint_rating rate_action_wear( const avatar &you, const item &it )
{
    if( !it.is_armor() ) {
        return hint_rating::cant;
    }

    if( you.is_worn( it ) ) {
        return hint_rating::iffy;
    }

    return you.can_wear( it ).success() ? hint_rating::good : hint_rating::iffy;
}

hint_rating rate_action_wield( const avatar &you, const item &it )
{
    return you.can_wield( it ).success() ? hint_rating::good : hint_rating::iffy;
}

} // namespace

/* item submenu for 'i' and '/'
* It use draw_item_info to draw item info and action menu
*
* @param locThisItem the item
* @param iStartX Left coordinate of the item info window
* @param iWidth width of the item info window (height = height of terminal)
* @return getch
*/
int game::inventory_item_menu( item_location locThisItem,
                               const std::function<int()> &iStartX,
                               const std::function<int()> &iWidth,
                               const inventory_item_menu_position position )
{
    avatar &u = sim_world().u;
    int cMenu = static_cast<int>( '+' );

    item &oThisItem = *locThisItem;
    // u.has_item(oThisItem) do not include mod pockets, where mounted flashlights are
    if( /* u.has_item(oThisItem) */ true ) {
#if defined(__ANDROID__)
        if( get_option<bool>( "ANDROID_INVENTORY_AUTOADD" ) ) {
            add_key_to_quick_shortcuts( oThisItem.invlet, "INVENTORY", false );
        }
#endif
        const bool bHPR = get_auto_pickup().has_rule( &oThisItem );
        std::vector<iteminfo> vThisItem;
        std::vector<iteminfo> vDummy;
        item_info_data data;
        int iScrollPos = 0;
        int iScrollHeight = 0;
        std::unique_ptr<ui_adaptor> ui;
        shared_ptr_fast<uilist_impl> ui_impl;

        struct inv_menu_entry {
            char key;
            std::string text;
            hint_rating hint;
        };
        const auto build_menu_entries = [&]() {
            std::vector<inv_menu_entry> entries;
            const hint_rating rate_drop_item = u.get_wielded_item() &&
                                               u.get_wielded_item()->has_flag( flag_NO_UNWIELD ) ?
                                               hint_rating::cant : hint_rating::good;
            const auto addentry = [&]( const char key, const std::string & text, const hint_rating hint ) {
                entries.push_back( { key, text, hint } );
            };
            addentry( 'a', pgettext( "action", "activate" ), rate_action_use( u, oThisItem ) );
            addentry( 'R', pgettext( "action", "read" ), rate_action_read( u, oThisItem ) );
            addentry( 'E', pgettext( "action", "eat" ), rate_action_eat( u, oThisItem ) );
            addentry( 'W', pgettext( "action", "wear" ), rate_action_wear( u, oThisItem ) );
            addentry( 'w', pgettext( "action", "wield" ), rate_action_wield( u, oThisItem ) );
            addentry( 't', pgettext( "action", "throw" ), rate_action_wield( u, oThisItem ) );
            addentry( 'c', pgettext( "action", "change side" ), rate_action_change_side( u, oThisItem ) );
            addentry( 'T', pgettext( "action", "take off" ), rate_action_take_off( u, oThisItem ) );
            addentry( 'd', pgettext( "action", "drop" ), rate_drop_item );
            addentry( 'U', pgettext( "action", "unload" ), ccb::domains::character::rate_action_unload( u,  oThisItem ) );
            addentry( 'r', pgettext( "action", "reload" ), ccb::domains::character::rate_action_reload( u,  oThisItem ) );
            addentry( 'p', pgettext( "action", "part reload" ), ccb::domains::character::rate_action_reload( u,  oThisItem ) );
            addentry( 'm', pgettext( "action", "mend" ), rate_action_mend( u, oThisItem ) );
            addentry( 'D', pgettext( "action", "disassemble" ), rate_action_disassemble( u, oThisItem ) );
            if( oThisItem.is_container() && !oThisItem.is_corpse() ) {
                addentry( 'i', pgettext( "action", "insert" ),
                          ccb::internal::game_split::rate_action_insert( u, locThisItem ) );
                if( ccb::domains::items::num_item_stacks( oThisItem ) > 0 ) {
                    addentry( 'o', pgettext( "action", "open" ), hint_rating::good );
                }
                addentry( 'v', pgettext( "action", "pocket settings" ), hint_rating::good );
            }
            addentry( 'f', oThisItem.is_favorite ? pgettext( "action", "unfavorite" ) : pgettext( "action",
                    "favorite" ),
                      hint_rating::good );
            addentry( 'V', pgettext( "action", "view recipe" ), rate_action_view_recipe( u, oThisItem ) );
            addentry( '>', pgettext( "action", "hide contents" ), rate_action_collapse( oThisItem ) );
            addentry( '<', pgettext( "action", "show contents" ), rate_action_expand( oThisItem ) );
            addentry( '=', pgettext( "action", "reassign" ), hint_rating::good );

            if( bHPR ) {
                addentry( '-', _( "Auto pickup" ), hint_rating::iffy );
            } else {
                addentry( '+', _( "Auto pickup" ), hint_rating::good );
            }
            return entries;
        };

        const auto execute_menu_action = [&]( const int chosen_menu ) {
            switch( chosen_menu ) {
                case 'a': {
                    contents_change_handler handler;
                    handler.unseal_pocket_containing( locThisItem );
                    if( ( locThisItem->is_gun() && !locThisItem->is_gunmod() ) ||
                        ( locThisItem.get_item()->type->has_use() &&
                          !ccb::domains::items::item_has_uses_recursive( *(locThisItem.get_item()),  true ) ) ) { // NOLINT(bugprone-branch-clone)
                        avatar_action::use_item( u, locThisItem );
                    } else if( ccb::domains::items::item_has_uses_recursive( *(locThisItem.get_item()) ) ) {
                        game::item_action_menu( locThisItem );
                    } else if( ccb::domains::items::has_relic_activation( *(locThisItem.get_item()) ) &&
                               ccb::domains::items::can_use_relic( *(locThisItem.get_item()),  u ) ) {
                        avatar_action::use_item( u, locThisItem );
                    } else {
                        add_msg( m_info, _( "You can't use a %s there." ), locThisItem->tname() );
                        break;
                    }
                    handler.handle_by( u );
                    break;
                }
                case 'E':
                    if( !locThisItem.get_item()->is_container() ) {
                        ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
                            avatar_action::eat( u, locThisItem );
                        } );
                    } else {
                        uistate.open_menu = [locThisItem = locThisItem]() {
                            const item_location consume_loc =
                                game_menus::inv::consume( std::string(), locThisItem );
                            ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
                                avatar_action::eat_or_use( get_avatar(), consume_loc );
                            } );
                        };
                    }
                    break;
                case 'W': {
#ifdef MP_ENABLED
                    if( cata_mp::is_client_mode() ) {
                        cata_mp::client_select_equipment( "wear", locThisItem, true );
                        break;
                    }
#endif
                    contents_change_handler handler;
                    handler.unseal_pocket_containing( locThisItem );
                    u.wear( locThisItem );
                    handler.handle_by( u );
                    break;
                }
                case 'w':
#ifdef MP_ENABLED
                    if( cata_mp::is_client_mode() ) {
                        cata_mp::client_select_equipment( "wield", locThisItem, true );
                        break;
                    }
#endif
                    if( u.can_wield( *locThisItem ).success() ) {
                        contents_change_handler handler;
                        handler.unseal_pocket_containing( locThisItem );
                        u.wield( locThisItem );
                        handler.handle_by( u );
                    } else {
                        add_msg( m_info, "%s", u.can_wield( *locThisItem ).c_str() );
                    }
                    break;
                case 't': {
                    ui_impl.reset();
                    contents_change_handler handler;
                    handler.unseal_pocket_containing( locThisItem );
                    avatar_action::plthrow( u, locThisItem );
                    handler.handle_by( u );
                    break;
                }
                case 'c':
                    ccb::domains::character::change_side( u,  locThisItem );
                    break;
                case 'T':
#ifdef MP_ENABLED
                    if( cata_mp::is_client_mode() ) {
                        cata_mp::client_select_equipment( "takeoff", locThisItem );
                        break;
                    }
#endif
                    u.takeoff( locThisItem.obtain( u ) );
                    break;
                case 'd':
                    ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
                        u.drop( locThisItem, u.pos_bub() );
                    } );
                    break;
                case 'U':
#ifdef MP_ENABLED
                    if( cata_mp::is_client_mode() ) {
                        ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
                            cata_mp::client_select_unload( locThisItem );
                        } );
                        break;
                    }
#endif
                    ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
                        ccb::domains::character::unload( u, locThisItem );
                    } );
                    break;
                case 'r':
                    ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
                        reload( locThisItem );
                    } );
                    break;
                case 'p':
                    ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
                        reload( locThisItem, true );
                    } );
                    break;
                case 'm':
                    ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
                        avatar_action::mend( u, locThisItem );
                    } );
                    break;
                case 'R':
                    ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
                        ccb::domains::character::read_book( u, locThisItem );
                    } );
                    break;
                case 'D':
                    ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
                        ccb::domains::character::disassemble( u, locThisItem, false );
                    } );
                    break;
                case 'f':
                    oThisItem.is_favorite = !oThisItem.is_favorite;
                    if( locThisItem.has_parent() ) {
                        item_location parent = locThisItem.parent_item();
                        item_pocket *const pocket = locThisItem.parent_pocket();
                        if( pocket ) {
                            pocket->restack();
                        } else {
                            debugmsg( "parent container does not contain item" );
                        }
                    }
                    break;
                case 'v':
                    if( oThisItem.is_container() ) {
                        ui_impl.reset();
                        locThisItem->get_contents().favorite_settings_menu( locThisItem );
                    }
                    break;
                case 'V': {
                    ui_impl.reset();
                    view_recipe_crafting_menu( oThisItem );
                    break;
                }
                case 'i':
                    if( oThisItem.is_container() ) {
                        ui_impl.reset();
                        game_menus::inv::insert_items( locThisItem );
                    }
                    break;
                case 'o':
                    if( oThisItem.is_container() && ccb::domains::items::num_item_stacks( oThisItem ) > 0 ) {
                        ui_impl.reset();
                        game_menus::inv::common( locThisItem );
                    }
                    break;
                case '=':
                    game_menus::inv::reassign_letter( oThisItem );
                    break;
                case KEY_PPAGE:
                    iScrollPos -= iScrollHeight;
                    if( ui ) {
                        ui->invalidate_ui();
                    }
                    break;
                case KEY_NPAGE:
                    iScrollPos += iScrollHeight;
                    if( ui ) {
                        ui->invalidate_ui();
                    }
                    break;
                case '+':
                    if( !bHPR ) {
                        get_auto_pickup().add_rule( &oThisItem, true );
                        if( !get_options().get_option( "AUTO_PICKUP" ).value_as<bool>() &&
                            query_yn( _( "Auto pickup is not enabled in the options.  Enable it now?" ) ) ) {
                            get_options().get_option( "AUTO_PICKUP" ).setNext();
                            get_options().save();
                        }
                        add_msg( m_info, _( "'%s' added to character pickup rules." ), oThisItem.tname( 1,
                                false ) );
                    }
                    break;
                case '-':
                    if( bHPR ) {
                        get_auto_pickup().remove_rule( &oThisItem );
                        add_msg( m_info, _( "'%s' removed from character pickup rules." ), oThisItem.tname( 1,
                                false ) );
                    }
                    break;
                case '<':
                case '>':
                    for( item_pocket *pocket : ccb::domains::items::get_standard_pockets( oThisItem ) ) {
                        pocket->settings.set_collapse( chosen_menu == '>' );
                    }
                    break;
                default:
                    break;
            }
        };

        if( ccb::core::has_active_ui_prompt_hook() ) {
            const std::vector<inv_menu_entry> entries = build_menu_entries();
            std::vector<ccb::core::ui_prompt_option> options;
            options.reserve( entries.size() );
            for( const inv_menu_entry &entry : entries ) {
                options.push_back( {
                    static_cast<int>( entry.key ), std::string( 1, entry.key ), entry.text, true
                } );
            }
            if( const std::optional<int> chosen = ccb::core::try_headless_choose(
                    "game::inventory_item_menu", oThisItem.tname(), options, true ) ) {
                const bool valid = std::any_of( options.begin(), options.end(),
                [&chosen]( const ccb::core::ui_prompt_option & opt ) {
                    return opt.enabled && opt.retval == *chosen;
                } );
                if( valid ) {
                    cMenu = *chosen;
                    execute_menu_action( cMenu );
                    return cMenu;
                }
            }
            return 0;
        }

        uilist action_menu;

        bool exit = false;
        bool first_execution = true;
        static int lang_version = detail::get_current_language_version();
        catacurses::window w_info;
        do {
            //lang check here is needed to redraw the menu when using "Toggle language to English" option
            if( first_execution || lang_version != detail::get_current_language_version() ) {
                action_menu.reset();
                action_menu.allow_anykey = true;
                float popup_width = 0.0;
                for( const inv_menu_entry &menu_item : build_menu_entries() ) {
                    popup_width = std::max( popup_width,
                                            ccb::internal::game_split::calc_imgui_text_width( menu_item.text.c_str() ) );
                    // The char is used as retval from the uilist *and* as hotkey.
                    action_menu.addentry( menu_item.key, true, menu_item.key, menu_item.text );
                    auto &entry = action_menu.entries.back();
                    switch( menu_item.hint ) {
                        case hint_rating::cant:
                            entry.text_color = c_light_gray;
                            break;
                        case hint_rating::iffy:
                            entry.text_color = c_light_red;
                            break;
                        case hint_rating::good:
                            entry.text_color = c_light_green;
                            break;
                    }
                }

                ccb::domains::items::info( oThisItem, true, vThisItem, &runtime() );

                popup_width += ccb::internal::game_split::calc_imgui_menu_padding_width();
                // Filtering isn't needed, the number of entries is manageable.
                action_menu.filtering = false;
                // Default menu border color is different, this matches the border of the item info window.
                action_menu.border_color = BORDER_COLOR;

                data = item_info_data( oThisItem.tname(), oThisItem.type_name(), vThisItem, vDummy, iScrollPos );
                data.without_getch = true;

                ui = std::make_unique<ui_adaptor>();
                float x = 0.0;
                ui->on_screen_resize( [&]( ui_adaptor & ui ) {
                    w_info = catacurses::newwin( TERMY, iWidth(), point( iStartX(), 0 ) );
                    iScrollHeight = TERMY - 2;
                    ui.position_from_window( w_info );

                    switch( position ) {
                        default:
                        case RIGHT_TERMINAL_EDGE:
                            x = 0.0;
                            break;
                        case LEFT_OF_INFO:
                            x = ( iStartX() * ccb::internal::game_split::calc_imgui_text_width( "X" ) ) - popup_width;
                            break;
                        case RIGHT_OF_INFO:
                            x = ( iStartX() + iWidth() ) * ccb::internal::game_split::calc_imgui_text_width( "X" );
                            break;
                        case LEFT_TERMINAL_EDGE:
                            x = ccb::internal::game_split::calc_imgui_viewport_width() - popup_width;
                            break;
                    }
                    action_menu.desired_bounds = { x, 0.0, popup_width, -1.0 };
                    action_menu.reposition();
                } );
                ui->mark_resize();

                ui->on_redraw( [&]( const ui_adaptor & ) {
                    draw_item_info( w_info, data );
                } );

                action_menu.additional_actions = {
                    { "RIGHT", translation() },
                    { "SCROLL_ITEM_INFO_UP", translation() },
                    { "SCROLL_ITEM_INFO_DOWN", translation() }
                };

                lang_version = detail::get_current_language_version();
                first_execution = false;
            }

            const int prev_selected = action_menu.selected;
            ui_impl = action_menu.query( false );
            if( action_menu.ret >= 0 ) {
                cMenu = action_menu.ret; /* Remember: hotkey == retval, see addentry above. */
            } else if( action_menu.ret == UILIST_UNBOUND && action_menu.ret_act == "RIGHT" ) {
                // Simulate KEY_RIGHT == '\n' (confirm currently selected entry) for compatibility with old version.
                // TODO: ideally this should be done in the uilist, maybe via a callback.
                cMenu = action_menu.ret = action_menu.entries[action_menu.selected].retval;
            } else if( action_menu.ret_act == "PAGE_UP" || action_menu.ret_act == "PAGE_DOWN" ) {
                cMenu = action_menu.ret_act == "PAGE_UP" ? KEY_PPAGE : KEY_NPAGE;
                // Prevent the menu from scrolling with this key. TODO: Ideally the menu
                // could be instructed to ignore these two keys instead of scrolling.
                action_menu.selected = prev_selected;
                action_menu.fselected = prev_selected;
            } else if( action_menu.ret_act == "SCROLL_ITEM_INFO_UP" ||
                       action_menu.ret_act == "SCROLL_ITEM_INFO_DOWN" ) {
                cMenu = action_menu.ret_act == "SCROLL_ITEM_INFO_UP" ? KEY_PPAGE : KEY_NPAGE;
            } else {
                cMenu = 0;
            }

            if( action_menu.ret != UILIST_WAIT_INPUT && action_menu.ret != UILIST_UNBOUND ) {
                exit = true;
                ui = nullptr;
            }

#if defined(TILES)
            action_menu.set_hide( true );
#endif
            execute_menu_action( cMenu );
#if defined(TILES)
            action_menu.set_hide( false );
#endif
        } while( !exit );
    }
    return cMenu;
}

namespace
{
const std::string item_action_errstring( "ERROR" );

std::optional<input_event> key_bound_to( const input_context &ctxt,
        const item_action_id &act )
{
    const std::vector<input_event> keys = ctxt.keys_bound_to( act, /*maximum_modifier_count=*/1 );
    if( keys.empty() ) {
        return std::nullopt;
    } else {
        return keys.front();
    }
}

class actmenu_cb : public uilist_callback
{
    private:
        const action_map am;
    public:
        explicit actmenu_cb( const action_map &acm ) : am( acm ) { }
        ~actmenu_cb() override = default;

        bool key( const input_context &ctxt, const input_event &event, int /*idx*/,
                  uilist * /*menu*/ ) override {
            const std::string &action = ctxt.input_to_action( event );
            const auto itemless_action = am.find( action );
            if( itemless_action != am.end() ) {
                popup( _( "You do not have an item that can perform this action." ) );
                return true;
            }
            return false;
        }
};
} // namespace

void ccb::legacy_frontends::menus::open_item_action_menu( avatar &u, item_location loc )
{
    const item_action_generator &gen = item_action_generator::generator();
    const action_map &item_actions = gen.get_item_action_map();
    std::vector<item *> pseudos;
    bool use_player_inventory = false;
    if( !loc ) {
        use_player_inventory = true;
        std::vector<const item *> pseudo_items = ccb::domains::character::get_pseudo_items( get_player_character() );
        pseudos.reserve( pseudo_items.size() );
        for( const item *pseudo : pseudo_items ) {
            pseudos.push_back( const_cast<item *>( pseudo ) );
        }
    } else {
        if( loc.get_item()->type->has_use() ) {
            pseudos.push_back( const_cast< item * >( loc.get_item() ) );
        }
        ccb::domains::items::visit_contents( *(loc.get_item()),  [&pseudos]( item * node, item * ) {
            if( node->type->use_methods.empty() ) {
                return VisitResponse::NEXT;
            }
            pseudos.push_back( const_cast<item *>( node ) );
            return VisitResponse::NEXT;
        } );
    }
    item_action_map iactions = gen.map_actions_to_items( u, pseudos, use_player_inventory );
    if( iactions.empty() ) {
        popup( _( "You don't have any items with registered uses" ) );
    }

    uilist kmenu;
    kmenu.desc_enabled = true;
    kmenu.text = _( "Execute which action?" );
    kmenu.input_category = "ITEM_ACTIONS";
    input_context ctxt( "ITEM_ACTIONS", keyboard_mode::keycode );
    for( const std::pair<const item_action_id, item_action> &id : item_actions ) {
        ctxt.register_action( id.first, id.second.name );
        kmenu.additional_actions.emplace_back( id.first, id.second.name );
    }
    actmenu_cb callback( item_actions );
    kmenu.callback = &callback;
    int num = 0;

    const auto assigned_action = [&iactions]( const item_action_id & action ) {
        return iactions.find( action ) != iactions.end();
    };

    std::vector<std::tuple<item_action_id, std::string, std::string, std::string>> menu_items;
    using Iter = decltype( menu_items )::iterator;
    const auto sort_menu = []( Iter from, Iter to ) {
        std::sort( from, to, []( const auto & lhs, const auto & rhs ) {
            return std::get<1>( lhs ).compare( std::get<1>( rhs ) ) < 0;
        } );
    };
    std::transform( iactions.begin(), iactions.end(), std::back_inserter( menu_items ),
    []( const std::pair<item_action_id, item *> &elem ) {
        std::string ss = elem.second->display_name();
        if( ccb::domains::items::uses_firing_requirements( *(elem.second) ) ) {
            ss += "(" + ccb::domains::items::format_consumption_requirements( *(elem.second),  elem.first ) + ")";
        } else if( ccb::domains::items::ammo_required( *(elem.second) ) ) {
            if( elem.second->has_flag( flag_USES_BIONIC_POWER ) ) {
                ss += string_format( "(%d kJ)", ccb::domains::items::ammo_required( *(elem.second) ) );
            } else {
                auto iter = elem.second->type->ammo_scale.find( elem.first );
                ss += string_format( "(-%d)", ccb::domains::items::ammo_required( *(elem.second) ) * ( iter ==
                    elem.second->type->ammo_scale.end() ? 1 : iter->second ) );
            }
        }

        const use_function *method = elem.second->get_use( elem.first );
        if( method ) {
            return std::make_tuple( method->get_type(), method->get_name(), ss, method->get_description() );
        } else {
            return std::make_tuple( item_action_errstring, std::string( "NO USE FUNCTION" ), ss,
                                    std::string() );
        }
    } );
    sort_menu( menu_items.begin(), menu_items.end() );
    if( !loc ) {
        for( const auto &elem : item_actions ) {
            if( key_bound_to( ctxt, elem.first ).has_value() && !assigned_action( elem.first ) ) {
                menu_items.emplace_back( elem.first, gen.get_action_name( elem.first ), "-", std::string() );
            }
        }
    }
    auto iter = menu_items.begin();
    std::advance( iter, iactions.size() );
    sort_menu( iter, menu_items.end() );
    for( const auto &elem : menu_items ) {
        std::string ss;
        ss += std::get<1>( elem );

        std::string ss_ctxt;
        ss_ctxt += std::get<2>( elem );

        const std::optional<input_event> bind = key_bound_to( ctxt, std::get<0>( elem ) );
        const bool enabled = assigned_action( std::get<0>( elem ) );
        const std::string desc =  std::get<3>( elem ) ;

        kmenu.addentry_desc( num, enabled, bind, ss, desc );
        kmenu.entries[num].ctxt = ss_ctxt;
        num++;
    }

    kmenu.footer_text = string_format( _( "[<color_yellow>%s</color>] keybindings" ),
                                       ctxt.get_desc( "HELP_KEYBINDINGS" ) );

    kmenu.query();
    if( kmenu.ret < 0 || kmenu.ret >= static_cast<int>( iactions.size() ) ) {
        return;
    }

    const item_action_id action = std::get<0>( menu_items[kmenu.ret] );
    item *it = iactions[action];

    std::string method = action;
    if( it && u.has_item( *it ) &&
        ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
            return cata_mp::client_activate_item( form_loc_recursive<Character>( u, *it ), method );
        } ) ) {
        return;
    }
    ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
        u.invoke_item( it, method );
    } );

    u.inventory_state().inv->restack( u );
    u.inventory_state().inv->unsort();
}

void game::item_action_menu( item_location loc )
{
    ccb::legacy_frontends::menus::open_item_action_menu( sim_world().u, std::move( loc ) );
}

namespace
{

auto make_basecamp_equipment_stats( units::volume &total_volume, units::mass &total_mass )
{
    return [&total_volume, &total_mass]( const std::vector<std::pair<item_location, int>> &locs ) {
        total_volume = 0_ml;
        for( const auto &pair : locs ) {
            total_volume += pair.first->volume( false, true, pair.second );
        }

        total_mass = 0_gram;
        for( const auto &pair : locs ) {
            total_mass += pair.first->weight();
        }

        auto to_string = []( int val ) -> std::string {
            if( val == INT_MAX )
            {
                return pgettext( "short for infinity", "inf" );
            }
            return string_format( "%3d", val );
        };
        using stats = inventory_selector::stats;
        return inventory_selector::convert_stats_to_header_stats( stats{ {
                display_stat( _( "Volume (L)" ), total_volume.value() / 1000, INT_MAX, to_string ),
                display_stat( _( "Weight (kg)" ), total_mass.value() / 1000000, INT_MAX, to_string )
            } } );
    };
}

class reload_selector_preset : public inventory_selector_preset
{
    public:
        explicit reload_selector_preset() : you( get_avatar() ) {
            _pk_type = { pocket_type::CONTAINER, pocket_type::MOD };
        }
        bool is_shown( const item_location &location ) const override {
            return !location.is_invisible_installed_gunmod() &&
                   ccb::domains::character::rate_action_reload( you,  *location ) == hint_rating::good;
        }
    private:
        const Character &you;
};

struct npc_dist_to_player {
    const tripoint_abs_omt ppos{};
    npc_dist_to_player() : ppos( get_player_character().pos_abs_omt() ) { }
    bool operator()( const shared_ptr_fast<npc> &a,
                     const shared_ptr_fast<npc> &b ) const {
        const tripoint_abs_omt apos = a->pos_abs_omt();
        const tripoint_abs_omt bpos = b->pos_abs_omt();
        return square_dist( ppos.xy(), apos.xy() ) <
               square_dist( ppos.xy(), bpos.xy() );
    }
};

void draw_footsteps( const catacurses::window &window, const tripoint_rel_ms &offset )
{
    wattron( window, c_yellow );
    for( const tripoint_bub_ms &footstep : sounds::get_footstep_markers() ) {
        char glyph = '?';
        if( footstep.z() != offset.z() ) {
            glyph = footstep.z() > offset.z() ? '^' : 'v';
        }
        mvwaddch( window, footstep.raw().xy() + offset.raw().xy(), glyph );
    }
    wattroff( window, c_yellow );
}

} // namespace

drop_locations basecamp::give_basecamp_equipment( inventory_filter_preset &preset,
        const std::string &title, const std::string &column_title, const std::string &msg_empty ) const
{
    inventory_multiselector inv_s( get_player_character(), preset, column_title );

    inv_s.add_basecamp_items( *this );
    inv_s.set_title( title );

    if( inv_s.empty() ) {
        ccb::legacy_frontends::menus::notify_popup(
            "basecamp::give_basecamp_equipment", msg_empty, static_cast<int>( PF_GET_KEY ) );
        return {};
    }
    return inv_s.execute();
}

drop_locations basecamp::give_equipment( Character *pc, const inventory_filter_preset &preset,
        const std::string &msg, const std::string &title, units::volume &total_volume,
        units::mass &total_mass )
{
    inventory_multiselector inv_s( *pc, preset, msg,
                                   make_basecamp_equipment_stats( total_volume, total_mass ),
                                   /*allow_select_contained =*/ true );

    inv_s.add_character_items( *pc );
    inv_s.add_nearby_items( pickup_range );
    inv_s.set_title( title );
    inv_s.set_hint( _( "To select items, type a number before selecting." ) );

    if( inv_s.empty() ) {
        ccb::legacy_frontends::menus::notify_popup(
            "basecamp::give_equipment", _( "You have nothing to send." ),
            static_cast<int>( PF_GET_KEY ) );
        return {};
    }
    return inv_s.execute();
}

drop_locations basecamp::get_equipment( tinymap *target_bay, const tripoint_omt_ms &target,
                                        Character *pc,
                                        const inventory_filter_preset &preset,
                                        const std::string &msg, const std::string &title, units::volume &total_volume,
                                        units::mass &total_mass )
{
    inventory_multiselector inv_s( *pc, preset, msg,
                                   make_basecamp_equipment_stats( total_volume, total_mass ),
                                   /*allow_select_contained =*/ true );

    inv_s.add_remote_map_items( target_bay, target );
    inv_s.set_title( title );
    inv_s.set_hint( _( "To select items, type a number before selecting." ) );

    if( inv_s.empty() ) {
        ccb::legacy_frontends::menus::notify_popup(
            "basecamp::get_equipment", _( "You have nothing to retrieve." ),
            static_cast<int>( PF_GET_KEY ) );
        return {};
    }
    return inv_s.execute();
}

namespace ccb::legacy_frontends::menus
{

drop_locations select_basecamp_equipment(
    const basecamp &camp,
    const std::function<bool( const item_location & )> &filter,
    const std::string &title,
    const std::string &column_title,
    const std::string &msg_empty )
{
    inventory_filter_preset preset( filter );
    return camp.give_basecamp_equipment( preset, title, column_title, msg_empty );
}

drop_locations select_give_basecamp_equipment(
    basecamp &camp,
    Character *pc,
    const std::function<bool( const item_location & )> &filter,
    const std::string &msg,
    const std::string &title,
    units::volume &total_volume,
    units::mass &total_mass )
{
    const inventory_filter_preset preset( filter );
    return camp.give_equipment( pc, preset, msg, title, total_volume, total_mass );
}

drop_locations select_get_basecamp_equipment(
    basecamp &camp,
    tinymap *target_bay,
    const tripoint_omt_ms &target,
    Character *pc,
    const std::function<bool( const item_location & )> &filter,
    const std::string &msg,
    const std::string &title,
    units::volume &total_volume,
    units::mass &total_mass )
{
    const inventory_filter_preset preset( filter );
    return camp.get_equipment( target_bay, target, pc, preset, msg, title,
                               total_volume, total_mass );
}

} // namespace ccb::legacy_frontends::menus

void game::reload_item()
{
    const reload_selector_preset preset;
    item_location item_loc = inv_map_splice( preset,
        _( "Reload item" ), 1, _( "You have nothing to reload." ) );

    if( !item_loc ) {
        add_msg( _( "Never mind." ) );
        return;
    }

    reload( item_loc );
}

void game::disp_NPCs()
{
    avatar &u = sim_world().u;
    map &here = get_map();

    const tripoint_abs_omt ppos = u.pos_abs_omt();
    const tripoint_bub_ms lpos = u.pos_bub();
    const int scan_range = 120;
    std::vector<shared_ptr_fast<npc>> npcs = overmap_buffer.get_npcs_near_player( scan_range );
    std::sort( npcs.begin(), npcs.end(), npc_dist_to_player() );

    if( ccb::legacy_frontends::menus::is_prompt_headless() ) {
        ccb::legacy_frontends::menus::notify_popup(
            "game::disp_NPCs",
            string_format(
                _( "Your overmap position: %s\nYour local position: %s\nTotal NPCs within %d OMTs: %d." ),
                ppos.to_string(), lpos.to_string(), scan_range, npcs.size() ) );
        return;
    }

    catacurses::window w;
    ui_adaptor ui;
    ui.on_screen_resize( [&]( ui_adaptor & ui ) {
        ui_helpers::full_screen_window( ui, &w );
    } );
    ui.mark_resize();
    ui.on_redraw( [&]( const ui_adaptor & ) {
        werase( w );
        mvwprintz( w, point::zero, c_white, _( "Your overmap position: %s" ), ppos.to_string() );
        // NOLINTNEXTLINE(cata-use-named-point-constants)
        mvwprintz( w, point( 0, 1 ), c_white, _( "Your local position: %s" ), lpos.to_string() );
        size_t i;
        int static_npc_count = 0;
        for( i = 0; i < npcs.size(); i++ ) {
            if( npcs[i]->has_trait( trait_NPC_STARTING_NPC ) ||
                npcs[i]->has_trait( trait_NPC_STATIC_NPC ) ) {
                static_npc_count++;
            }
        }
        mvwprintz( w, point( 0, 2 ), c_white, _( "Total NPCs within %d OMTs: %d.  %d are static NPCs." ),
                   scan_range, npcs.size(), static_npc_count );
        for( i = 0; i < 20 && i < npcs.size(); i++ ) {
            const tripoint_abs_omt apos = npcs[i]->pos_abs_omt();
            mvwprintz( w, point( 0, i + 4 ), c_white, "%s: %s", npcs[i]->get_name(),
                       apos.to_string() );
        }
        wattron( w, c_white );
        for( const monster &m : all_monsters() ) {
            const tripoint_bub_ms m_pos = m.pos_bub( here );
            mvwprintw( w, point( 0, i + 4 ), "%s: %d, %d, %d", m.name(),
                       m_pos.x(), m_pos.y(), m.posz() );
            ++i;
        }
        wattroff( w, c_white );
        wnoutrefresh( w );
    } );

    input_context ctxt( "DISP_NPCS" );
    ctxt.register_action( "CONFIRM" );
    ctxt.register_action( "QUIT" );
    ctxt.register_action( "HELP_KEYBINDINGS" );
    bool stop = false;
    while( !stop ) {
        ui_manager::redraw();
        const std::string action = ctxt.handle_input();
        if( action == "CONFIRM" || action == "QUIT" ) {
            stop = true;
        }
    }
}

std::optional<tripoint_bub_ms> game::look_around()
{
    avatar &u = sim_world().u;
    tripoint_bub_ms center = u.pos_bub() + u.mind().view_offset;
    look_around_result result = look_around( /*show_window=*/true, center, center, false, false,
        false );
    return result.position;
}

look_around_result game::look_around(
    const bool show_window, tripoint_bub_ms &center, const tripoint_bub_ms &start_point,
    bool has_first_point,
    bool select_zone, bool peeking, bool is_moving_zone, const tripoint_bub_ms &end_point,
    bool change_lv )
{
    if( ccb::legacy_frontends::menus::is_prompt_headless() ) {
        return look_around_result{};
    }
    avatar &u = sim_world().u;
    map &here = get_map();
    const int view_z_range = ccb::domains::maps::observer_z_range( here,  u );

    bVMonsterLookFire = false;

    temp_exit_fullscreen();

    tripoint_bub_ms lp( is_moving_zone ? ( tripoint_bub_ms( ( start_point.raw() + end_point.raw() ) /
            2 ) ) : start_point ); // cursor
    int &lx = lp.x();
    int &ly = lp.y();
    int &lz = lp.z();

    int soffset = get_option<int>( "FAST_SCROLL_OFFSET" );
    static bool fast_scroll = false;

    std::unique_ptr<ui_adaptor> ui;
    catacurses::window w_info;
    if( show_window ) {
        ui = std::make_unique<ui_adaptor>();
        ui->on_screen_resize( [&]( ui_adaptor & ui ) {
            int panel_width = panel_manager::get_manager().get_current_layout().panels().begin()->get_width();
            int height = pixel_minimap_option ? TERMY - getmaxy( game_windows( *this ).w_pixel_minimap ) :
                         TERMY;

            if( height < panel_width / 2 ) {
                height = panel_width / 2;
            }

            int la_y = 0;
            int la_x = TERMX - panel_width;
            std::string position = get_option<std::string>( "LOOKAROUND_POSITION" );
            if( position == "left" ) {
                if( get_option<std::string>( "SIDEBAR_POSITION" ) == "right" ) {
                    la_x = panel_manager::get_manager().get_width_left();
                } else {
                    la_x = panel_manager::get_manager().get_width_left() - panel_width;
                }
            }
            int la_h = height;
            int la_w = panel_width;
            w_info = catacurses::newwin( la_h, la_w, point( la_x, la_y ) );

            ui.position_from_window( w_info );
        } );
        ui->mark_resize();
    }

    DebugLog( D_PEDANTIC_INFO, D_GAME ) << __FILE__ << ":" << __LINE__ << ": : calling handle_input()";

    std::string action;
    input_context ctxt( "LOOK" );
#if defined(__ANDROID__)
    if( android_ui_mode::is_new_ui_build() ) {
        ctxt.set_hud_scene( "gameplay.look", _( "Look around" ) );
    }
#endif
    ctxt.set_iso( true );
    ctxt.register_directions();
    ctxt.register_action( "COORDINATE" );
    if( change_lv && view_z_range > 0 ) {
        ctxt.register_action( "LEVEL_UP" );
        ctxt.register_action( "LEVEL_DOWN" );
    }
    ctxt.register_action( "TOGGLE_FAST_SCROLL" );
    if( !has_first_point && !select_zone && !peeking && !is_moving_zone ) {
        ctxt.register_action( "map" );
    }
    ctxt.register_action( "CHANGE_MONSTER_NAME" );
    ctxt.register_action( "EXTENDED_DESCRIPTION" );
    ctxt.register_action( "SELECT" );
    if( peeking ) {
        ctxt.register_action( "throw_blind" );
        ctxt.register_action( "throw_blind_wielded" );
    }
    if( !select_zone ) {
        ctxt.register_action( "TRAVEL_TO" );
        ctxt.register_action( "LIST_ITEMS" );
    }
    ctxt.register_action( "MOUSE_MOVE" );
    ctxt.register_action( "CENTER" );

    ctxt.register_action( "debug_scent" );
    ctxt.register_action( "debug_scent_type" );
    ctxt.register_action( "debug_temp" );
    ctxt.register_action( "debug_visibility" );
    ctxt.register_action( "debug_lighting" );
    ctxt.register_action( "debug_radiation" );
    ctxt.register_action( "debug_hour_timer" );
    ctxt.register_action( "CONFIRM" );
    ctxt.register_action( "QUIT" );
    ctxt.register_action( "HELP_KEYBINDINGS" );
    ctxt.register_action( "zoom_out" );
    ctxt.register_action( "zoom_in" );
    ctxt.register_action( "toggle_pixel_minimap" );

    const int old_levz = peeking ? ccb::domains::maps::observer_position( here,  u ).z() : here.get_abs_sub().z();
    const int min_levz = std::max( old_levz - view_z_range, -OVERMAP_DEPTH );
    const int max_levz = std::min( old_levz + view_z_range, OVERMAP_HEIGHT );

    here.update_visibility_cache( old_levz );
    const visibility_variables &cache = here.get_visibility_variables_cache();

    bool blink = true;
    look_around_result result;

    shared_ptr_fast<draw_callback_t> ter_indicator_cb;

    if( show_window && ui ) {
        ui->on_redraw( [&]( const ui_adaptor & ) {
            werase( w_info );
            draw_border( w_info );

            center_print( w_info, 0, c_white, string_format( _( "< <color_green>Look around</color> >" ) ) );

            creature_tracker &creatures = get_creature_tracker();
            monster *const mon = creatures.creature_at<monster>( lp, true );
            if( mon && u.sees( here, *mon ) ) {
                std::string mon_name_text = string_format( _( "%s - %s" ),
                    ctxt.get_desc( "CHANGE_MONSTER_NAME" ),
                    ctxt.get_action_name( "CHANGE_MONSTER_NAME" ) );
                mvwprintz( w_info, point( 1, getmaxy( w_info ) - 4 ), c_red, mon_name_text );
            }

            std::string extended_description_text = string_format( _( "%s - %s" ),
                ctxt.get_desc( "EXTENDED_DESCRIPTION" ),
                ctxt.get_action_name( "EXTENDED_DESCRIPTION" ) );
            mvwprintz( w_info, point( 1, getmaxy( w_info ) - 3 ), c_light_green, extended_description_text );

            std::string fast_scroll_text = string_format( _( "%s - %s" ),
                ctxt.get_desc( "TOGGLE_FAST_SCROLL" ),
                ctxt.get_action_name( "TOGGLE_FAST_SCROLL" ) );
            mvwprintz( w_info, point( 1, getmaxy( w_info ) - 2 ), fast_scroll ? c_light_green : c_green,
                       fast_scroll_text );

            if( !ctxt.keys_bound_to( "toggle_pixel_minimap" ).empty() ) {
                std::string pixel_minimap_text = string_format( _( "%s - %s" ),
                    ctxt.get_desc( "toggle_pixel_minimap" ),
                    ctxt.get_action_name( "toggle_pixel_minimap" ) );
                right_print( w_info, getmaxy( w_info ) - 2, 1, pixel_minimap_option ? c_light_green : c_green,
                             pixel_minimap_text );
            }

            int first_line = 1;
            const int last_line = getmaxy( w_info ) - 4;
            game_tile_info_ui::pre_print_all_tile_info( *this, lp, w_info, first_line, last_line, cache );

            wnoutrefresh( w_info );
        } );
        ter_indicator_cb = make_shared_fast<draw_callback_t>( [&]() {
            draw_look_around_cursor( lp, cache );
        } );
        add_draw_callback( ter_indicator_cb );
    }

    std::optional<tripoint_bub_ms> zone_start;
    std::optional<tripoint_bub_ms> zone_end;
    bool zone_blink = false;
    bool zone_cursor = true;
    shared_ptr_fast<draw_callback_t> zone_cb = zone_manager_ui::create_zone_callback( zone_start,
        zone_end, zone_blink,
        zone_cursor, is_moving_zone );
    add_draw_callback( zone_cb );

    is_looking = true;
    const tripoint_rel_ms prev_offset = u.mind().view_offset;
#if defined(TILES)
    const int prev_tileset_zoom = uistate.tileset_zoom;
    while( is_moving_zone && square_dist( start_point, end_point ) > 256 / get_zoom() &&
           get_zoom() != 4 ) {
        zoom_out();
    }
    mark_main_ui_adaptor_resize();
#endif
    do {
        u.mind().view_offset = center - u.pos_bub();
        if( select_zone ) {
            if( has_first_point ) {
                zone_start = start_point;
                zone_end = lp;
            } else {
                zone_start = lp;
                zone_end = std::nullopt;
            }
            //NOLINTNEXTLINE(clang-analyzer-deadcode.DeadStores)
            zone_blink = blink;
        }

        if( is_moving_zone ) {
            zone_start = lp - ( start_point.raw() + end_point.raw() ) / 2 + start_point.raw();
            zone_end = lp - ( start_point.raw() + end_point.raw() ) / 2 + end_point.raw();
            //NOLINTNEXTLINE(clang-analyzer-deadcode.DeadStores)
            zone_blink = blink;
        }
        ccb::internal::game_split::mark_tileset_draw_cache_dirty();
        invalidate_main_ui_adaptor();
        ui_manager::redraw();

        if( ( select_zone && has_first_point ) || is_moving_zone ) {
            ctxt.set_timeout( get_option<int>( "BLINK_SPEED" ) );
        }

        const tripoint_rel_ms edge_scroll = mouse_edge_scrolling_terrain( ctxt );
        const int scroll_timeout = get_option<int>( "EDGE_SCROLL" );
        const bool edge_scrolling = edge_scroll != tripoint_rel_ms::zero && scroll_timeout >= 0;
        if( edge_scrolling ) {
            action = ctxt.handle_input( scroll_timeout );
        } else {
            action = ctxt.handle_input();
        }
        if( ( action == "LEVEL_UP" || action == "LEVEL_DOWN" || action == "MOUSE_MOVE" ||
              ctxt.get_direction_rel_ms( action ) ) && ( ( select_zone && has_first_point ) ||
                      is_moving_zone ) ) {
            blink = true;
        } else if( action == "TIMEOUT" ) {
            blink = !blink;
        }
        if( action == "LIST_ITEMS" ) {
            result.selection = ccb::domains::game::list_surroundings( runtime(), peeking );
            if( result.selection ) {
                break;
            }
        } else if( action == "TOGGLE_FAST_SCROLL" ) {
            fast_scroll = !fast_scroll;
        } else if( action == "map" ) {
            uistate.open_menu = [center, &here]() {
                ui::omap::look_around_map( here.get_abs( center ) );
            };
            break;
        } else if( action == "toggle_pixel_minimap" ) {
            toggle_pixel_minimap();

            if( show_window && ui ) {
                ui->mark_resize();
            }
        } else if( action == "LEVEL_UP" || action == "LEVEL_DOWN" ) {
            const int dz = action == "LEVEL_UP" ? 1 : -1;
            lz = clamp( lz + dz, min_levz, max_levz );
            center.z() = clamp( center.z() + dz, min_levz, max_levz );

            add_msg_debug( debugmode::DF_GAME, "levx: %d, levy: %d, levz: %d",
                           here.get_abs_sub().x(), here.get_abs_sub().y(), center.z() );
            u.mind().view_offset.z() = center.z() - u.posz();
            here.invalidate_map_cache( center.z() );
            ccb::domains::maps::build_map_cache( here,  ccb::domains::maps::observer_position( here,  u ).z() );
            here.invalidate_visibility_cache();
        } else if( action == "TRAVEL_TO" && peeking ) {
            result.selection = select_view_action( view_action::kind::travel, u, here, lp );
            break;
        } else if( action == "TRAVEL_TO" ) {
            const std::optional<std::vector<tripoint_bub_ms>> try_route = safe_route_to( u, lp,
            0, []( const std::string & msg ) {
                add_msg( msg );
            } );
            if( try_route.has_value() ) {
                ccb::domains::character::set_destination( u,  *try_route );
                continue;
            }
        } else if( action == "debug_hour_timer" ) {
            toggle_debug_hour_timer();
        } else if( action == "EXTENDED_DESCRIPTION" ) {
            extended_description_window ext_desc( lp );
            ext_desc.show();
        } else if( action == "CHANGE_MONSTER_NAME" ) {
            creature_tracker &creatures = get_creature_tracker();
            monster *const mon = creatures.creature_at<monster>( lp, true );
            if( mon && u.sees( here, *mon ) ) {
                view_action selected = select_view_action( view_action::kind::rename, u, here, lp, mon );
                if( const std::optional<std::string> input =
                        ccb::legacy_frontends::menus::prompt_text_imgui(
                            "game::rename_monster", 50, mon->nickname, _( "Nickname:" ) ) ) {
                    selected.name = *input;
                }
                if( peeking ) {
                    result.selection = std::move( selected );
                    break;
                }
                apply_view_action( selected );
            }
        } else if( action == "CENTER" ) {
            center = peeking ? ccb::domains::maps::observer_position( here,  u ) : u.pos_bub();
            lp = center;
            u.mind().view_offset.z() = center.z() - u.posz();
        } else if( action == "MOUSE_MOVE" || action == "TIMEOUT" ) {
            if( edge_scrolling ) {
                center += action == "MOUSE_MOVE" ? edge_scroll * 2 : edge_scroll;
            } else if( action == "MOUSE_MOVE" ) {
                const std::optional<tripoint_bub_ms> mouse_pos = ctxt.get_coordinates( game_windows(
                        *this ).w_terrain,
                    ter_view_p.raw().xy(),
                    true );
                if( mouse_pos ) {
                    lx = mouse_pos->x();
                    ly = mouse_pos->y();
                }
            }
        } else if( std::optional<tripoint_rel_ms> vec = ctxt.get_direction_rel_ms( action ) ) {
            if( fast_scroll ) {
                vec->x() *= soffset;
                vec->y() *= soffset;
            }

            lx = lx + vec->x();
            ly = ly + vec->y();
            center.x() = center.x() + vec->x();
            center.y() = center.y() + vec->y();
        } else if( action == "throw_blind" ) {
            result.peek_action = PA_BLIND_THROW;
        } else if( action == "throw_blind_wielded" ) {
            result.peek_action = PA_BLIND_THROW_WIELDED;
        } else if( action == "CONFIRM" && peeking ) {
            result.peek_action = PA_MOVE;
        } else if( action == "zoom_in" ) {
            center.xy() = lp.xy();
            zoom_in();
            mark_main_ui_adaptor_resize();
        } else if( action == "zoom_out" ) {
            center.xy() = lp.xy();
            zoom_out();
            mark_main_ui_adaptor_resize();
        }
    } while( action != "QUIT" && action != "CONFIRM" && action != "SELECT" && action != "TRAVEL_TO" &&
             action != "throw_blind" && action != "throw_blind_wielded" );

    if( center.z() != old_levz ) {
        here.invalidate_map_cache( old_levz );
        ccb::domains::maps::build_map_cache( here,  old_levz );
        u.mind().view_offset.z() = 0;
    }

    ctxt.reset_timeout();
    u.mind().view_offset = prev_offset;
    zone_cb = nullptr;
    is_looking = false;

    reenter_fullscreen();
    bVMonsterLookFire = true;

    if( action == "CONFIRM" || action == "SELECT" ) {
        result.position = is_moving_zone ? zone_start.value() : lp;
    }

#if defined(TILES)
    if( is_moving_zone && get_zoom() != prev_tileset_zoom ) {
        set_zoom( prev_tileset_zoom );
        mark_main_ui_adaptor_resize();
    }
#endif

    return result;
}

look_around_result game::look_around( look_around_params looka_params )
{
    return look_around( looka_params.show_window, looka_params.center, looka_params.start_point,
                        looka_params.has_first_point, looka_params.select_zone, looka_params.peeking, false,
                        tripoint_bub_ms::zero,
                        looka_params.change_lv );
}

void game::draw_panels( bool force_draw )
{
    static int previous_turn = -1;
    const int current_turn = to_turns<int>( calendar::turn - calendar::turn_zero );
    const bool draw_this_turn = current_turn > previous_turn || force_draw;
    panel_manager &mgr = panel_manager::get_manager();
    int y = 0;
    const bool sidebar_right = get_option<std::string>( "SIDEBAR_POSITION" ) == "right";
    int spacer = get_option<bool>( "SIDEBAR_SPACERS" ) ? 1 : 0;
    int log_height = 0;
    for( const window_panel &panel : mgr.get_current_layout().panels() ) {
        if( !panel.toggle || !panel.render() ) {
            continue;
        }
        const int p_height = panel.get_height();
        if( p_height != -2 ) {
            log_height += p_height + spacer;
        }
    }
    log_height = std::max( TERMY - log_height, 3 );
    for( const window_panel &panel : mgr.get_current_layout().panels() ) {
        if( panel.render() ) {
            int h = std::min( panel.get_height(), TERMY - y );
            if( h == -2 ) {
                h = log_height;
            }
            h += spacer;
            if( panel.toggle && panel.render() && h > 0 ) {
                if( panel.always_draw || draw_this_turn ) {
                    catacurses::window w = catacurses::newwin( h, panel.get_width(),
                        point( sidebar_right ? TERMX - panel.get_width() : 0, y ) );
                    int tmp_h = panel.draw( { sim_world().u, w, panel.get_widget() } );
                    h += tmp_h;
                    if( tmp_h < 0 ) {
                        y += h;
                        log_height -= tmp_h;
                        continue;
                    }
                }
                if( show_panel_adm ) {
                    const std::string panel_name = panel.get_name();
                    const int panel_name_width = utf8_width( panel_name );
                    catacurses::window label = catacurses::newwin( 1, panel_name_width, point( sidebar_right ?
                        TERMX - panel.get_width() - panel_name_width - 1 : panel.get_width() + 1, y ) );
                    werase( label );
                    mvwprintz( label, point::zero, c_light_red, panel_name );
                    wnoutrefresh( label );
                    label = catacurses::newwin( h, 1,
                                                point( sidebar_right ? TERMX - panel.get_width() - 1 : panel.get_width(), y ) );
                    werase( label );
                    wattron( label, c_light_red );
                    if( h == 1 ) {
                        mvwaddch( label, point::zero, LINE_OXOX );
                    } else {
                        mvwaddch( label, point::zero, LINE_OXXX );
                        // NOLINTNEXTLINE(cata-use-named-point-constants)
                        mvwvline( label, point( 0, 1 ), LINE_XOXO, h - 2 );
                        mvwaddch( label, point( 0, h - 1 ), sidebar_right ? LINE_XXOO : LINE_XOOX );
                    }
                    wattroff( label, c_light_red );
                    wnoutrefresh( label );
                }
                y += h;
            }
        }
    }
    previous_turn = current_turn;
}

void game::draw_ter( const bool draw_sounds )
{
    avatar &u = sim_world().u;
    map &here = get_map();

    draw_ter( u.pos_bub( here ) + u.mind().view_offset, is_looking,
              draw_sounds );
}

void game::draw_ter( const tripoint_bub_ms &center, const bool looking, const bool draw_sounds )
{
    avatar &u = sim_world().u;
    map &here = get_map();
    const tripoint_bub_ms pos = u.pos_bub();

    ter_view_p = center;

    map_draw_ui::draw( here, game_windows( *this ).w_terrain, tripoint_bub_ms( center ) );

    if( draw_sounds ) {
        draw_footsteps( game_windows( *this ).w_terrain, tripoint_rel_ms( -center.x(), -center.y(),
                center.z() ) + point( POSX,
                                      POSY ) );
    }

    for( Creature &critter : all_creatures() ) {
        draw_critter( critter, center );
    }

    if( !destination_preview.empty() && u.mind().view_offset.z() == 0 ) {
        const tripoint_bub_ms &final_destination = destination_preview.back();
        tripoint_bub_ms line_center = pos + u.mind().view_offset;
        draw_line( final_destination, line_center, destination_preview, true );
        mvwputch( game_windows( *this ).w_terrain,
                  final_destination.xy().raw() - u.mind().view_offset.xy().raw() +
                  point( POSX - pos.x(), POSY - pos.y() ), c_white, 'X' );
    }

#ifdef MP_ENABLED
    if( ( u.body_state().controlling_vehicle || cata_mp::client_ctrl_veh() ) && !looking ) {
#else
    if( u.controlling_vehicle && !looking ) {
#endif
        draw_veh_dir_indicator( false );
        draw_veh_dir_indicator( true );
    }
}

namespace ccb::legacy_frontends::menus
{

item_location pick_mortar_projectile(
    Character &you, const int pickup_range, const std::vector<ammotype> &ammo_types )
{
    inventory_filter_preset preset( [ammo_types]( const item_location & loc ) {
        for( const ammotype &desired_ammo : ammo_types ) {
            if( desired_ammo == loc->ammo_type() ) {
                return true;
            }
        }
        return false;
    } );
    inventory_pick_selector inv_s( you, preset );
    inv_s.add_nearby_items( pickup_range );
    inv_s.add_character_items( you );
    inv_s.set_title( _( "Pick a projectile to be used." ) );

    if( inv_s.empty() || inv_s.item_entry_count() == 0 ) {
        add_msg( _( "You have no rounds to use the mortar." ) );
        return {};
    }
    if( inv_s.item_entry_count() == 1 ) {
        return inv_s.get_only_choice().first;
    }
    return inv_s.execute();
}

} // namespace ccb::legacy_frontends::menus

void creature_ui::draw( const Creature &c, const catacurses::window &w,
                        const point_bub_ms &origin, bool inverted )
{
    draw( c, w, tripoint_bub_ms( origin, c.posz() ), inverted );
}

void creature_ui::draw( const Creature &c, const catacurses::window &w,
                        const tripoint_bub_ms &origin, bool inverted )
{
    map &here = get_map();
    const tripoint_bub_ms pos = c.pos_bub( here );

    if( is_draw_tiles_mode() ) {
        return;
    }

    point draw( point( getmaxx( w ) / 2 + pos.x(), getmaxy( w ) / 2 + pos.y() ) - origin.xy().raw() );
    if( inverted ) {
        mvwputch_inv( w, draw, c.basic_symbol_color(), c.symbol() );
    } else if( c.is_symbol_highlighted() ) {
        mvwputch_hi( w, draw, c.basic_symbol_color(), c.symbol() );
    } else {
        mvwputch( w, draw, c.symbol_color(), c.symbol() );
    }
}

int creature_ui::print_info( const Creature &c, const catacurses::window &w, int vStart,
                             int vLines, int column )
{
    if( const Character *ch = c.as_character() ) {
        if( ch == &get_avatar() ) {
            return print_avatar_info( *ch, w, vStart, vLines, column );
        }
    }
    if( const npc *n = c.as_npc() ) {
        return print_npc_info( *n, w, vStart, vLines, column );
    }
    if( const monster *m = c.as_monster() ) {
        return print_monster_info( *m, w, vStart, vLines, column );
    }
    return vStart;
}

int creature_ui::print_avatar_info( const Character &a, const catacurses::window &w, int vStart, int,
                                    int column )
{
    return vStart + fold_and_print( w, point( column, vStart ), getmaxx( w ) - column - 1, c_dark_gray,
                                    _( "You (%s)" ),
                                    a.get_name() ) - 1;
}

int creature_ui::print_npc_info( const npc &n, const catacurses::window &w, int line, int vLines,
                                 int column )
{
    const map &here = get_map();

    const int last_line = line + vLines;
    const int iWidth = getmaxx( w ) - 1 - column;

    // Header.
    mvwprintz( w, point( column, line++ ), c_light_blue, _( "-----CHARACTER-----" ) );

    // Print health bar and NPC name on the first line.
    std::pair<std::string, nc_color> bar = get_hp_bar( n.hp_percentage(), 100 );
    mvwprintz( w, point( column, line ), bar.second, bar.first );
    const int bar_max_width = 5;
    const int bar_width = utf8_width( bar.first );
    mvwhline( w, point( column + 3, line ), c_white, '.', bar_max_width - bar_width );
    line += fold_and_print( w, point( column + bar_max_width + 1, line ),
                            iWidth - bar_max_width - 1, n.basic_symbol_color(), n.get_name() );

    Character &player_character = get_player_character();
    // Hostility and current attitude indicator on the second line.
    Creature::Attitude att = n.attitude_to( player_character );
    const std::pair<translation, nc_color> res = Creature::get_attitude_ui_data( att );
    mvwprintz( w, point( column, line++ ), res.second, res.first.translated() );
    wprintz( w, c_light_gray, ";" );
    wprintz( w, n.symbol_color(), " %s", npc_attitude_name( n.get_attitude() ) );

    // Awareness indicator on the third line.
    std::string senses_str = n.sees( here, player_character ) ? _( "Aware of your presence" ) :
                             _( "Unaware of you" );
    line += fold_and_print( w, point( column, line ), iWidth,
                            n.sees( here, player_character ) ? c_yellow : c_green,
                            senses_str );

    // Print what item the NPC is holding if any on the fourth line.
    if( n.is_armed() ) {
        line += fold_and_print( w, point( column, line ), iWidth, c_red,
                                std::string( "<color_light_gray>" ) + _( "Wielding: " ) + std::string( "</color>" ) +
                                n.get_wielded_item()->tname() );
    }

    // Worn gear list on following lines.
    const std::list<item_location> visible_worn_items = ccb::domains::character::get_visible_worn_items( n );
    const std::string worn_str = enumerate_as_string( visible_worn_items.begin(),
    visible_worn_items.end(), []( const item_location & it ) {
        return it.get_item()->tname();
    } );
    if( !worn_str.empty() ) {
        std::vector<std::string> worn_lines = foldstring( _( "Wearing: " ) + worn_str, iWidth );
        int worn_numlines = worn_lines.size();
        for( int i = 0; i < worn_numlines && line < last_line; i++ ) {
            if( line + 1 == last_line ) {
                worn_lines[i].append( "…" );
            }
            trim_and_print( w, point( column, line++ ), iWidth, c_light_gray, worn_lines[i] );
        }
    }

    if( line == last_line ) {
        return line;
    }

    int visibility_cap = player_character.get_mutation_visibility_cap( &n );
    const std::string trait_str = ccb::domains::character::visible_mutations( n,  visibility_cap );
    if( !trait_str.empty() ) {
        std::vector<std::string> trait_lines = foldstring( _( "Traits: " ) + trait_str, iWidth );
        int trait_numlines = trait_lines.size();
        for( int i = 0; i < trait_numlines && line < last_line; i++ ) {
            if( line + 1 == last_line ) {
                trait_lines[i].append( "…" );
            }
            trim_and_print( w, point( column, line++ ), iWidth, c_light_gray, trait_lines[i] );
        }
    }

    return line;
}

namespace
{

void add_dialogue_map_items_in_radius( inventory_selector &inv_s, const tripoint_bub_ms &center,
                                       int min_radius, int max_radius, bool accessible )
{
    for( const tripoint_bub_ms &pos : get_map().points_in_radius( center, max_radius ) ) {
        if( rl_dist( center, pos ) >= min_radius ) {
            if( accessible ) {
                inv_s.add_map_items( pos );
            } else {
                inv_s.add_inaccessible_map_items( pos );
            }
        }
    }
}

} // namespace

class exosuit_interact
{
    public:
        static int run( item *it ) {
            exosuit_interact menu( it );
            menu.interact_loop();
            return menu.moves;
        }

    private:
        explicit exosuit_interact( item *it ) : suit( it ), ctxt( "", keyboard_mode::keycode ) {
            ctxt.register_navigate_ui_list();
            ctxt.register_leftright();
            ctxt.register_action( "SCROLL_INFOBOX_UP" );
            ctxt.register_action( "SCROLL_INFOBOX_DOWN" );
            ctxt.register_action( "CONFIRM" );
            ctxt.register_action( "QUIT" );
            // mouse selection
            ctxt.register_action( "SELECT" );
            ctxt.register_action( "SEC_SELECT" );
            ctxt.register_action( "MOUSE_MOVE" );
            ctxt.register_action( "SCROLL_UP" );
            ctxt.register_action( "SCROLL_DOWN" );
            pocket_count = ccb::domains::items::get_container_pockets( *(it) ).size();
            height = std::max( pocket_count, height_default ) + 2;
            width_menu = 30;
            for( const item_pocket *pkt : ccb::domains::items::get_container_pockets( *(it) ) ) {
                int tmp = utf8_width( get_pocket_name( pkt ) );
                if( tmp > width_menu ) {
                    width_menu = tmp;
                }
            }
            width_menu = std::min( width_menu, 50 );
            width_info = 80 - width_menu;
            moves = 0;
        }
        ~exosuit_interact() = default;

        item *suit;
        weak_ptr_fast<ui_adaptor> ui;
        input_context ctxt;
        catacurses::window w_border;
        catacurses::window w_info;
        catacurses::window w_menu;
        std::map<int, inclusive_rectangle<point>> pkt_map;
        int moves = 0;
        int pocket_count = 0;
        int cur_pocket = 0;
        int scroll_pos = 0;
        int height = 0;
        const int height_default = 20;
        int width_info = 30;
        int width_menu = 30;
        int sel_frame = 0;

        static std::string get_pocket_name( const item_pocket *pkt ) {
            if( !pkt->get_pocket_data()->pocket_name.empty() ) {
                return pkt->get_pocket_data()->pocket_name.translated();
            }
            const pocket_data::FlagsSetType &flags = pkt->get_pocket_data()->get_flag_restrictions();
            return enumerate_as_string( flags, []( const flag_id & fid ) {
                if( fid->name().empty() ) {
                    return fid.str();
                }
                return fid->name();
            } );
        }

        void init_windows() {
            const point topleft( TERMX / 2 - ( width_info + width_menu + 3 ) / 2, TERMY / 2 - height / 2 );
            //NOLINTNEXTLINE(cata-use-named-point-constants)
            w_menu = catacurses::newwin( height - 2, width_menu, topleft + point( 1, 1 ) );
            w_info = catacurses::newwin( height - 2, width_info, topleft + point( 2 + width_menu, 1 ) );
            w_border = catacurses::newwin( height, width_info + width_menu + 3, topleft );
        }

        void draw_menu() {
            pkt_map.clear();
            // info box
            pkt_map.emplace( -1, inclusive_rectangle<point>( point( 2 + width_menu, 1 ),
                    point( 2 + width_menu + width_info, height - 2 ) ) );
            werase( w_menu );
            int row = 0;
            for( const item_pocket *pkt : ccb::domains::items::get_container_pockets( *(suit) ) ) {
                nc_color colr = row == cur_pocket ? h_white : c_white;
                std::string txt = get_pocket_name( pkt );
                int remaining = width_menu - utf8_width( txt, true );
                if( remaining > 0 ) {
                    txt.append( remaining, ' ' );
                }
                trim_and_print( w_menu, point( 0, row ), width_menu, colr, txt );
                pkt_map.emplace( row, inclusive_rectangle<point>( point( 0, row ), point( width_menu, row ) ) );
                row++;
            }
            wnoutrefresh( w_menu );
        }

        void draw_iteminfo() {
            std::vector<iteminfo> dummy;
            std::vector<iteminfo> suitinfo;
            item_pocket *pkt = ccb::domains::items::get_container_pockets( *(suit) )[cur_pocket];
            const Character *const viewer = g != nullptr ? &g->runtime().player() : nullptr;
            pkt->general_info( suitinfo, cur_pocket, true, viewer );
            pkt->contents_info( suitinfo, cur_pocket, true, viewer );
            item_info_data data( suit->tname(), suit->type_name(), suitinfo, dummy, scroll_pos );
            data.without_getch = true;
            data.without_border = true;
            data.scrollbar_left = false;
            data.use_full_win = true;
            data.padding = 0;
            draw_item_info( w_info, data );
        }

        shared_ptr_fast<ui_adaptor> create_or_get_ui_adaptor() {
            shared_ptr_fast<ui_adaptor> current_ui = ui.lock();
            if( !current_ui ) {
                ui = current_ui = make_shared_fast<ui_adaptor>();
                current_ui->on_screen_resize( [this]( ui_adaptor & cui ) {
                    init_windows();
                    cui.position_from_window( w_border );
                } );
                current_ui->mark_resize();
                current_ui->on_redraw( [this]( const ui_adaptor & ) {
                    draw_border( w_border, c_white, suit->tname(), c_light_green );
                    wattron( w_border, c_white );
                    mvwvline( w_border, point( width_menu + 1, 1 ), LINE_XOXO, height - 2 );
                    mvwaddch( w_border, point( width_menu + 1, height - 1 ), LINE_XXOX );
                    wattroff( w_border, c_white );
                    wnoutrefresh( w_border );
                    draw_menu();
                    draw_iteminfo();
                } );
            }
            return current_ui;
        }

        void interact_loop() {
            bool done = false;
            shared_ptr_fast<ui_adaptor> current_ui = create_or_get_ui_adaptor();
            while( !done ) {
                ui_manager::redraw();
                std::string action = ctxt.handle_input();
                if( action == "MOUSE_MOVE" || action == "SELECT" ) {
                    std::optional<point> coord = ctxt.get_coordinates_text( w_border );
                    if( !!coord ) {
                        int tmp_frame = 0;
                        run_for_point_in<int, point>( pkt_map, *coord,
                        [&tmp_frame]( const std::pair<int, inclusive_rectangle<point>> &p ) {
                            if( p.first == -1 ) {
                                tmp_frame = 1;
                            }
                        } );
                        sel_frame = tmp_frame;
                    }
                    coord = ctxt.get_coordinates_text( w_menu );
                    if( !!coord ) {
                        int tmp_pocket = cur_pocket;
                        run_for_point_in<int, point>( pkt_map, *coord,
                        [&tmp_pocket, &action]( const std::pair<int, inclusive_rectangle<point>> &p ) {
                            if( p.first >= 0 ) {
                                tmp_pocket = p.first;
                                if( action == "SELECT" ) {
                                    action = "CONFIRM";
                                }
                            }
                        } );
                        cur_pocket = tmp_pocket;
                    }
                } else if( action == "SCROLL_UP" || action == "SCROLL_DOWN" ) {
                    if( sel_frame == 0 ) {
                        action = action == "SCROLL_UP" ? "UP" : "DOWN";
                    } else {
                        action = action == "SCROLL_UP" ? "SCROLL_INFOBOX_UP" : "SCROLL_INFOBOX_DOWN";
                    }
                }
                if( action == "QUIT" || action == "SEC_SELECT" ) {
                    scroll_pos = 0;
                    done = true;
                } else if( action == "CONFIRM" ) {
                    scroll_pos = 0;
                    int nmoves = insert_replace_activate_mod(
                                     ccb::domains::items::get_container_pockets( *(suit) )[cur_pocket], suit );
                    moves = moves > nmoves ? moves : nmoves;
                    if( !get_player_character().mind().activity.is_null() ) {
                        done = true;
                    }
                } else if( navigate_ui_list( action, cur_pocket, 5, pocket_count, true ) ) {
                    scroll_pos = 0;
                    sel_frame = 0;
                } else if( action == "SCROLL_INFOBOX_UP" ) {
                    scroll_pos--;
                    sel_frame = 1;
                } else if( action == "SCROLL_INFOBOX_DOWN" ) {
                    scroll_pos++;
                    sel_frame = 1;
                }
            }
        }

        int insert_replace_activate_mod( item_pocket *pkt, item *it ) {
            Character &c = get_player_character();
            map &here = get_map();
            const pocket_data::FlagsSetType &flags = pkt->get_pocket_data()->get_flag_restrictions();
            if( flags.empty() ) {
                //~ Modular exoskeletons require pocket restrictions to insert modules. %s = pocket name.
                const std::string msg = string_format( _( "%s doesn't define any restrictions for modules!" ),
                                                       get_pocket_name( pkt ) );
                if( ccb::legacy_frontends::menus::notify_popup(
                        "iuse::exosuit_no_restrictions", msg ) ) {
                    add_msg( m_info, msg );
                }
                return 0;
            }

            // If pocket already contains a module, ask to unload or replace
            const bool not_empty = !pkt->empty();
            if( not_empty ) {
                item *mod_it = pkt->all_items_top().front();
                std::string mod_name = mod_it->tname();
                //~ Prompt the player to handle the module inside the modular exoskeleton
                const std::string menu_title = _( "What to do with the existing module?" );
                const bool can_activate = ( ccb::domains::items::has_relic_activation( *(mod_it) ) && ccb::domains::items::can_use_relic( *(mod_it),  c ) ) ||
                                          mod_it->type->has_use();
                const bool can_reload_mod = ccb::domains::items::is_reloadable( *(mod_it) ) && ccb::domains::character::can_reload( c,  *mod_it );
                const bool can_unload_mod = !ccb::domains::items::is_container_empty( *(mod_it) );
                const std::string opt0 = string_format( _( "Unload everything from this %s" ),
                                                        get_pocket_name( pkt ) );
                const std::string opt1 = string_format( _( "Replace the %s" ), mod_name );
                const std::string opt2 = string_format(
                                             mod_it->active ? _( "Deactivate the %s" ) : _( "Activate the %s" ), mod_name );
                const std::string opt3 = string_format( _( "Reload the %s" ), mod_name );
                const std::string opt4 = string_format( _( "Unload the %s" ), mod_name );
                ccb::sim::prompts::PromptMenuConfig cfg;
                cfg.title = menu_title;
                cfg.text = menu_title;
                const std::vector<ccb::sim::prompts::PromptMenuOption> options = {
                    { 0, "unload_all", opt0, true },
                    { 1, "replace", opt1, true },
                    { 2, "toggle_activate", opt2, can_activate },
                    { 3, "reload", opt3, can_reload_mod },
                    { 4, "unload_mod", opt4, can_unload_mod },
                };
                int ret = ccb::legacy_frontends::menus::choose_menu(
                              "iuse::exosuit_existing_mod", cfg, options,
                              nullptr, nullptr, nullptr, false, false );
                if( ret >= 0 && ( ret >= static_cast<int>( options.size() ) || !options[ret].enabled ) ) {
                    ret = ccb::sim::prompts::PROMPT_CANCEL;
                }
                item_location loc_it;
                item_location held = c.get_wielded_item();
                if( !!held && held->has_item( *mod_it ) ) {
                    loc_it = item_location( held, mod_it );
                } else {
                    for( const item_location &loc : ccb::domains::character::top_items_loc( c ) ) {
                        if( loc->has_item( *mod_it ) ) {
                            loc_it = item_location( loc, mod_it );
                            break;
                        }
                    }
                }
                if( ret < 0 || ret > 4 ) {
                    return 0;
                } else if( ret == 0 ) {
                    // Unload existing module
                    pkt->remove_items_if( [&c, &here]( const item & i ) {
                        here.add_item_or_charges( c.pos_bub(), i );
                        return true;
                    } );
                    return to_moves<int>( 5_seconds );
                } else if( ret == 2 ) {
                    if( !!loc_it ) {
                        ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
                            avatar_action::use_item( get_avatar(), loc_it );
                        } );
                    }
                    return 0;
                } else if( ret == 3 ) {
                    if( !!loc_it ) {
                        ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
                            g->reload( loc_it );
                        } );
                    }
                    return 0;
                } else if( ret == 4 ) {
                    if( !!loc_it ) {
                        ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
                            ccb::domains::character::unload( c, loc_it );
                        } );
                    }
                    return 0;
                }
            }

            const item_filter filter = [&flags, pkt, it]( const item & i ) {
                return i.has_any_flag( flags ) && ( pkt->empty() || !it->has_item( i ) ) &&
                       pkt->can_contain( i ).success();
            };

            std::vector<item_location> candidates;
            for( item *i : c.items_with( filter ) ) {
                candidates.emplace_back( c, i );
            }
            for( const tripoint_bub_ms &p : here.points_in_radius( c.pos_bub(),
                    pickup_range ) ) {
                for( item &i : here.i_at( p ) ) {
                    if( filter( i ) ) {
                        candidates.emplace_back( map_cursor( here, p ), &i );
                    }
                }
            }
            if( candidates.empty() ) {
                //~ The player has nothing that fits in the modular exoskeleton's pocket
                const std::string msg = _( "You don't have anything compatible with this module!" );
                if( ccb::legacy_frontends::menus::notify_popup(
                        "iuse::exosuit_no_compatible_modules", msg ) ) {
                    add_msg( m_info, msg );
                }
                return 0;
            }

            //~ Prompt the player to select an item to attach to the modular exoskeleton's pocket (%s)
            const std::string attach_title = string_format( _( "Which module to attach to the %s?" ),
                get_pocket_name( pkt ) );
            std::vector<std::string> candidate_labels;
            candidate_labels.reserve( candidates.size() );
            for( const item_location &i : candidates ) {
                candidate_labels.push_back( i->tname() );
            }
            const int ret = ccb::legacy_frontends::menus::choose_label(
                                "iuse::exosuit_attach_module", attach_title, candidate_labels, {}, true );
            if( ret < 0 || static_cast<size_t>( ret ) >= candidates.size() ) {
                // Cancelled
                return 0;
            }

            int moves = 0;

            // Unload existing module
            if( not_empty ) {
                pkt->remove_items_if( [&c, &here]( const item & i ) {
                    here.add_item_or_charges( c.pos_bub(), i );
                    return true;
                } );
                moves += to_moves<int>( 5_seconds );
            }
            ret_val<item *> rval = pkt->insert_item( *candidates[ret] );
            if( rval.success() ) {
                candidates[ret].remove_item();
                moves += to_moves<int>( 5_seconds );
                return moves;
            }
            debugmsg( "Could not insert item \"%s\" into pocket \"%s\": %s",
                      candidates[ret]->type_name(), get_pocket_name( pkt ), rval.str() );
            return moves;
        }
};

namespace
{

#if defined(__ANDROID__)
struct adaptive_auto_pickup_row {
    int index = 0;
    std::string rule;
    bool active = true;
    bool exclude = false;
};

struct adaptive_auto_pickup_snapshot {
    std::string title;
    std::vector<std::string> tabs;
    std::vector<adaptive_auto_pickup_row> rows;
    int selected_tab = 0;
    int selected_row = 0;
    bool enabled = false;
    bool can_swap = false;
};

enum class adaptive_auto_pickup_action_type : int {
    select_tab,
    select_row,
    toggle_enabled,
    toggle_active,
    toggle_exclude,
    add,
    edit,
    remove,
    copy,
    move_up,
    move_down,
    swap_tab,
    close,
};

struct adaptive_auto_pickup_action {
    adaptive_auto_pickup_action_type type;
    int index = 0;
};

class adaptive_auto_pickup_ui : public cataimgui::window
{
    public:
        adaptive_auto_pickup_ui() : cataimgui::window(
                "Adaptive auto pickup",
                ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse |
                ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                ImGuiWindowFlags_NoSavedSettings ) {}

        void set_snapshot( adaptive_auto_pickup_snapshot next ) {
            snapshot = std::move( next );
        }

        std::optional<adaptive_auto_pickup_action> take_action() {
            if( actions.empty() ) {
                return std::nullopt;
            }
            adaptive_auto_pickup_action result = actions.front();
            actions.pop_front();
            return result;
        }

    protected:
        cataimgui::bounds get_bounds() override {
            const cata::ui::profile profile = cata::ui::current_profile();
            return profile.is_touch() ? cataimgui::bounds{ 0.0F, 0.0F, 1.0F, 1.0F } :
                   cataimgui::bounds{ -1.0F, -1.0F, profile.page_width, profile.page_height };
        }

        void draw_controls() override {
            const ImVec2 window_pos = ImGui::GetWindowPos();
            const ImVec2 window_size = ImGui::GetWindowSize();
            const cata::ui::profile profile = cata::ui::current_profile();
            const float edge_padding = std::max( profile.frame_padding_x,
                                                 profile.item_spacing_x * 1.5F );
            const float footer_height = profile.row_wide;
            ImGui::GetWindowDrawList()->AddRectFilled(
                window_pos, ImVec2( window_pos.x + window_size.x, window_pos.y + window_size.y ),
                IM_COL32( 6, 9, 12, 255 ) );
            const bool scaled_font = profile.text_scale != 1.0F;
            if( scaled_font ) {
                cataimgui::PushGuiFontScaled( profile.text_scale );
            }
            ImGui::PushStyleVar( ImGuiStyleVar_FrameRounding, profile.corner_radius );
            ImGui::PushStyleVar(
                ImGuiStyleVar_FramePadding,
                ImVec2( profile.frame_padding_x, profile.frame_padding_y ) );
            ImGui::PushStyleVar(
                ImGuiStyleVar_ItemSpacing,
                ImVec2( profile.item_spacing_x, profile.item_spacing_y ) );
            ImGui::PushStyleVar(
                ImGuiStyleVar_WindowPadding,
                ImVec2( edge_padding, profile.frame_padding_y * 1.5F ) );
            ImGui::PushStyleColor( ImGuiCol_ChildBg, ImVec4( 0.035F, 0.050F, 0.062F, 1.0F ) );
            ImGui::PushStyleColor( ImGuiCol_Border, ImVec4( 0.22F, 0.36F, 0.40F, 0.78F ) );
            ImGui::PushStyleColor( ImGuiCol_Button, ImVec4( 0.065F, 0.085F, 0.105F, 1.0F ) );
            ImGui::PushStyleColor( ImGuiCol_ButtonHovered, ImVec4( 0.10F, 0.28F, 0.31F, 1.0F ) );
            ImGui::PushStyleColor( ImGuiCol_ButtonActive, ImVec4( 0.13F, 0.39F, 0.42F, 1.0F ) );
            ImGui::PushStyleColor( ImGuiCol_Text, ImVec4( 0.90F, 0.94F, 0.95F, 1.0F ) );

            ImGui::TextUnformatted( snapshot.title.c_str() );
            ImGui::SameLine();
            const char *enabled_text = snapshot.enabled ? _( "Enabled" ) : _( "Disabled" );
            if( ImGui::Button( enabled_text,
                               ImVec2( profile.width_compact, profile.row_compact ) ) ) {
                actions.push_back( { adaptive_auto_pickup_action_type::toggle_enabled, 0 } );
            }
            draw_tabs();
            ImGui::Separator();
            draw_rows( footer_height );
            ImGui::Separator();
            draw_toolbar();

            ImGui::PopStyleColor( 6 );
            ImGui::PopStyleVar( 4 );
            if( scaled_font ) {
                cataimgui::PopGuiFontScaled();
            }
        }

    private:
        adaptive_auto_pickup_snapshot snapshot;
        std::deque<adaptive_auto_pickup_action> actions;
        bool dragging = false;
        ImVec2 drag_start;

        void draw_tabs() {
            const cata::ui::profile profile = cata::ui::current_profile();
            for( size_t index = 0; index < snapshot.tabs.size(); ++index ) {
                if( index > 0 ) {
                    ImGui::SameLine();
                }
                const bool selected = static_cast<int>( index ) == snapshot.selected_tab;
                if( selected ) {
                    ImGui::PushStyleColor( ImGuiCol_Button, ImVec4( 0.08F, 0.30F, 0.34F, 1.0F ) );
                    ImGui::PushStyleColor( ImGuiCol_Border, ImVec4( 0.32F, 0.72F, 0.75F, 1.0F ) );
                }
                const std::string label = remove_color_tags( snapshot.tabs[index] ) +
                                          "###adaptive_auto_tab_" + std::to_string( index );
                if( ImGui::Button(
                        label.c_str(),
                        ImVec2( profile.width_normal, profile.row_compact ) ) && !selected ) {
                    actions.push_back( { adaptive_auto_pickup_action_type::select_tab,
                                         static_cast<int>( index ) } );
                }
                if( selected ) {
                    ImGui::PopStyleColor( 2 );
                }
            }
        }

        bool handle_drag() {
            const cata::ui::profile profile = cata::ui::current_profile();
            if( !profile.allow_swipe ) {
                return false;
            }
            ImGuiIO &io = ImGui::GetIO();
            if( ImGui::IsWindowHovered( ImGuiHoveredFlags_AllowWhenBlockedByActiveItem ) &&
                ImGui::IsMouseClicked( ImGuiMouseButton_Left ) ) {
                dragging = true;
                drag_start = io.MousePos;
            }
            if( !dragging ) {
                return false;
            }
            const ImVec2 distance( io.MousePos.x - drag_start.x, io.MousePos.y - drag_start.y );
            const bool moved = std::hypot( distance.x, distance.y ) >
                               profile.frame_padding_x;
            if( ImGui::IsMouseDown( ImGuiMouseButton_Left ) &&
                std::abs( distance.y ) > std::abs( distance.x ) ) {
                ImGui::SetScrollY( ImGui::GetScrollY() - io.MouseDelta.y );
            }
            if( ImGui::IsMouseReleased( ImGuiMouseButton_Left ) ) {
                dragging = false;
            }
            return moved;
        }

        void draw_rows( float footer_height ) {
            const cata::ui::profile profile = cata::ui::current_profile();
            if( ImGui::BeginChild( "##adaptive_auto_rows", ImVec2( 0.0F, -footer_height ),
                                   ImGuiChildFlags_Borders,
                                   ImGuiWindowFlags_AlwaysVerticalScrollbar ) ) {
                const bool suppress_click = handle_drag();
                if( ImGui::BeginTable( "##adaptive_auto_table", 4,
                                       ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV |
                                       ImGuiTableFlags_SizingStretchProp ) ) {
                    ImGui::TableSetupColumn( "#", ImGuiTableColumnFlags_WidthFixed,
                                             profile.minimum_target );
                    ImGui::TableSetupColumn( _( "Rules" ), ImGuiTableColumnFlags_WidthStretch, 0.62F );
                    ImGui::TableSetupColumn( _( "Active" ), ImGuiTableColumnFlags_WidthStretch, 0.18F );
                    ImGui::TableSetupColumn( _( "Inc/Exc" ), ImGuiTableColumnFlags_WidthStretch, 0.20F );
                    ImGui::TableHeadersRow();
                    for( const adaptive_auto_pickup_row &row : snapshot.rows ) {
                        ImGui::PushID( row.index );
                        ImGui::TableNextRow( ImGuiTableRowFlags_None, profile.row_normal );
                        ImGui::TableSetColumnIndex( 0 );
                        ImGui::Text( "%d", row.index + 1 );
                        ImGui::TableSetColumnIndex( 1 );
                        const bool selected = row.index == snapshot.selected_row;
                        const std::string rule_label = ( row.rule.empty() ? _( "<empty rule>" ) : row.rule ) +
                                                       "###adaptive_auto_rule";
                        if( ImGui::Selectable( rule_label.c_str(), selected,
                                               ImGuiSelectableFlags_None,
                                               ImVec2( 0.0F, profile.row_compact ) ) &&
                            !suppress_click ) {
                            actions.push_back( { adaptive_auto_pickup_action_type::select_row, row.index } );
                        }
                        ImGui::TableSetColumnIndex( 2 );
                        if( ImGui::Button( row.active ? _( "Enabled" ) : _( "Disabled" ),
                                           ImVec2( -1.0F, profile.row_compact ) ) &&
                            !suppress_click ) {
                            actions.push_back( { adaptive_auto_pickup_action_type::toggle_active, row.index } );
                        }
                        ImGui::TableSetColumnIndex( 3 );
                        if( ImGui::Button( row.exclude ? _( "Exclude" ) : _( "Include" ),
                                           ImVec2( -1.0F, profile.row_compact ) ) &&
                            !suppress_click ) {
                            actions.push_back( { adaptive_auto_pickup_action_type::toggle_exclude, row.index } );
                        }
                        ImGui::PopID();
                    }
                    ImGui::EndTable();
                }
            }
            ImGui::EndChild();
        }

        void draw_toolbar() {
            const cata::ui::profile profile = cata::ui::current_profile();
            const std::array<std::pair<adaptive_auto_pickup_action_type, const char *>, 8> buttons = {{
                    { adaptive_auto_pickup_action_type::add, _( "Add" ) },
                    { adaptive_auto_pickup_action_type::edit, _( "Edit" ) },
                    { adaptive_auto_pickup_action_type::remove, _( "Remove" ) },
                    { adaptive_auto_pickup_action_type::copy, _( "Copy" ) },
                    { adaptive_auto_pickup_action_type::move_up, _( "Up" ) },
                    { adaptive_auto_pickup_action_type::move_down, _( "Down" ) },
                    { adaptive_auto_pickup_action_type::swap_tab, _( "Move" ) },
                    { adaptive_auto_pickup_action_type::close, _( "Back" ) },
                }
            };
            const float width = std::max(
                                    1.0F,
                                    ( ImGui::GetContentRegionAvail().x -
                                      profile.item_spacing_x * ( buttons.size() - 1 ) ) /
                                    buttons.size() );
            for( size_t index = 0; index < buttons.size(); ++index ) {
                if( index > 0 ) {
                    ImGui::SameLine();
                }
                const bool disabled = snapshot.rows.empty() &&
                                      buttons[index].first != adaptive_auto_pickup_action_type::add &&
                                      buttons[index].first != adaptive_auto_pickup_action_type::close;
                if( disabled || ( buttons[index].first == adaptive_auto_pickup_action_type::swap_tab &&
                                  !snapshot.can_swap ) ) {
                    ImGui::BeginDisabled();
                }
                if( ImGui::Button( buttons[index].second,
                                   ImVec2( width, profile.row_normal ) ) ) {
                    actions.push_back( { buttons[index].first, snapshot.selected_row } );
                }
                if( disabled || ( buttons[index].first == adaptive_auto_pickup_action_type::swap_tab &&
                                  !snapshot.can_swap ) ) {
                    ImGui::EndDisabled();
                }
            }
        }
};
#endif

} // namespace

namespace ccb::legacy_frontends::menus
{

item_location pick_dialogue_map_item(
    Character &guy,
    const std::string &title,
    const tripoint_bub_ms &center,
    int min_radius,
    int max_radius,
    bool accessible,
    const std::function<bool( const item_location & )> &filter )
{
    inventory_filter_preset preset( filter );
    inventory_pick_selector inv_s( guy, preset );
    inv_s.set_title( title );
    inv_s.set_display_stats( false );
    inv_s.clear_items();
    add_dialogue_map_items_in_radius( inv_s, center, min_radius, max_radius, accessible );
    if( inv_s.empty() ) {
        notify_popup( "npctalk::run_inv_eocs",
                      _( "You don't have the necessary item at hand." ),
                      static_cast<int>( PF_GET_KEY ) );
        return item_location();
    }
    if( is_prompt_headless() ) {
        return item_location();
    }
    return inv_s.execute();
}

drop_locations multipick_dialogue_map_items(
    Character &guy,
    const std::string &title,
    const tripoint_bub_ms &center,
    int min_radius,
    int max_radius,
    bool accessible,
    const std::function<bool( const item_location & )> &filter )
{
    inventory_filter_preset preset( filter );
    inventory_multiselector inv_s( guy, preset );
    inv_s.set_title( title );
    inv_s.set_display_stats( false );
    inv_s.clear_items();
    add_dialogue_map_items_in_radius( inv_s, center, min_radius, max_radius, accessible );
    if( inv_s.empty() ) {
        notify_popup( "npctalk::run_inv_eocs",
                      _( "You don't have the necessary item at hand." ),
                      static_cast<int>( PF_GET_KEY ) );
        return drop_locations();
    }
    if( is_prompt_headless() ) {
        return drop_locations();
    }
    return inv_s.execute();
}

item_location prompt_item_pick_nearby(
    Character &who,
    const std::function<bool( const item_location & )> &filter,
    const std::string &title,
    const int radius )
{
    const inventory_filter_preset preset( filter );
    inventory_pick_selector selector( who, preset );
    selector.add_nearby_items( radius );
    selector.add_character_items( who );
    selector.set_title( title );
    return selector.empty() ? item_location() : selector.execute();
}

drop_locations prompt_item_multiselect_nearby(
    Character &who,
    const std::function<bool( const item_location & )> &filter,
    const std::function<std::vector<std::pair<std::string, std::string>>(
        const std::vector<std::pair<item_location, int>> & )> &make_stats,
    const std::string &column_title,
    const std::string &title,
    const std::string &hint,
    const char *const empty_hook_source,
    const std::string &empty_msg,
    const int radius )
{
    const inventory_filter_preset preset( filter );
    auto wrapped_stats = [&make_stats]( const std::vector<std::pair<item_location, int>> &locs ) {
        const std::vector<std::pair<std::string, std::string>> rows = make_stats( locs );
        inventory_selector::stats formatted{};
        for( size_t i = 0; i < rows.size() && i < formatted.size(); ++i ) {
            formatted[i] = { rows[i].first, rows[i].second };
        }
        return inventory_selector::convert_stats_to_header_stats( formatted );
    };
    inventory_multiselector inv_s( who, preset, column_title, wrapped_stats,
                                   /*allow_select_contained=*/true );
    inv_s.add_character_items( who );
    inv_s.add_nearby_items( radius );
    inv_s.set_title( title );
    inv_s.set_hint( hint );
    if( inv_s.empty() ) {
        if( notify_popup( empty_hook_source, empty_msg, static_cast<int>( PF_GET_KEY ) ) ) {
            who.add_msg_if_player( m_info, empty_msg );
        }
        return {};
    }
    return inv_s.execute();
}

drop_locations prompt_haul_items(
    Character &who,
    const tripoint_bub_ms &pos,
    std::vector<item_location> &current_selection,
    const std::string &title,
    const std::string &hint )
{
    inventory_haul_selector selector( who );
    selector.add_map_items( pos );
    selector.apply_selection( current_selection );
    selector.set_title( title );
    selector.set_hint( hint );
    return selector.execute( true );
}

bool is_inventory_key_bound_for_avatar( const char ch )
{
    return inventory_selector( get_avatar() ).action_bound_to_key( ch ) != "ERROR";
}

int run_exosuit_interact_ui( item *it )
{
    return exosuit_interact::run( it );
}

void show_auto_pickup_rule_matches_ui(
    const std::string &rule_str,
    const std::vector<std::string> &matching_items )
{
    int iStartPos = 0;
    int iContentHeight = 0;
    int iContentWidth = 0;

    catacurses::window w_test_rule_border;
    catacurses::window w_test_rule_content;

    ui_adaptor ui;

    const auto init_windows = [&]( ui_adaptor & ui ) {
        const point iOffset( 15 + ( TERMX > FULL_SCREEN_WIDTH ? ( TERMX - FULL_SCREEN_WIDTH ) / 2 : 0 ),
                             5 + ( TERMY > FULL_SCREEN_HEIGHT ? ( TERMY - FULL_SCREEN_HEIGHT ) / 2 :
                                   0 ) );
        iContentHeight = FULL_SCREEN_HEIGHT - 8;
        iContentWidth = FULL_SCREEN_WIDTH - 30;

        w_test_rule_border = catacurses::newwin( iContentHeight + 2, iContentWidth,
            iOffset );
        w_test_rule_content = catacurses::newwin( iContentHeight,
            iContentWidth - 2,
            iOffset + point::south_east );

        ui.position_from_window( w_test_rule_border );
    };
    init_windows( ui );
    ui.on_screen_resize( init_windows );

    int nmatch = matching_items.size();
    const std::string buf = string_format( n_gettext( "%1$d item matches: %2$s",
        "%1$d items match: %2$s",
        nmatch ), nmatch, rule_str );

    int iLine = 0;

    input_context ctxt( "AUTO_PICKUP_TEST" );
    ctxt.register_navigate_ui_list();
    ctxt.register_action( "QUIT" );
    ctxt.register_action( "HELP_KEYBINDINGS" );

    ui.on_redraw( [&]( const ui_adaptor & ) {
        draw_border( w_test_rule_border, BORDER_COLOR, buf, hilite( c_white ) );
        center_print( w_test_rule_border, iContentHeight + 1, red_background( c_white ),
                      _( "Won't display content or suffix matches" ) );
        wnoutrefresh( w_test_rule_border );

        // Clear the lines
        mvwrectf( w_test_rule_content, point::zero, c_black, ' ', 79, iContentHeight );

        calcStartPos( iStartPos, iLine, iContentHeight, matching_items.size() );

        // display auto pickup
        for( int i = iStartPos; i < static_cast<int>( matching_items.size() ); i++ ) {
            if( i >= iStartPos &&
                i < iStartPos + std::min<int>( iContentHeight, matching_items.size() ) ) {
                nc_color cLineColor = c_white;

                mvwprintz( w_test_rule_content, point( 0, i - iStartPos ), cLineColor, "%d", i + 1 );
                mvwprintz( w_test_rule_content, point( 4, i - iStartPos ), cLineColor, "" );

                if( iLine == i ) {
                    wprintz( w_test_rule_content, c_yellow, ">> " );
                } else {
                    wprintz( w_test_rule_content, c_yellow, "   " );
                }

                wprintz( w_test_rule_content, iLine == i ? hilite( cLineColor ) : cLineColor, matching_items[i] );
            }
        }

        wnoutrefresh( w_test_rule_content );
    } );

    while( true ) {
        ui_manager::redraw();

        const int recmax = static_cast<int>( matching_items.size() );
        const int scroll_rate = recmax > 20 ? 10 : 3;
        const std::string action = ctxt.handle_input();
        if( navigate_ui_list( action, iLine, scroll_rate, recmax, true ) ) {
        } else if( action == "QUIT" ) {
            break;
        }
    }
}

} // namespace ccb::legacy_frontends::menus

namespace auto_pickup
{

void user_interface::show()
{
    if( tabs.empty() ) {
        return;
    }

    if( ccb::legacy_frontends::menus::is_prompt_headless() ) {
        ccb::legacy_frontends::menus::notify_popup( "auto_pickup::user_interface", title );
        return;
    }

#if defined(__ANDROID__)
    if( android_ui_mode::is_new_ui_build() ) {
        show_imgui();
        return;
    }
#endif

    const int iHeaderHeight = 4;
    int iContentHeight = 0;

    catacurses::window w_border;
    catacurses::window w_header;
    catacurses::window w;

    ui_adaptor ui;

    const auto init_windows = [&]( ui_adaptor & ui ) {
        ui_helpers::full_screen_window( ui, &w, &w_border, &w_header, nullptr,
                                        &iContentHeight, 1, iHeaderHeight, 0 );
    };
    init_windows( ui );
    ui.on_screen_resize( init_windows );

    size_t iTab = 0;
    int iLine = 0;
    bool bLeftColumn = true;
    int iStartPos = 0;
    Character &player_character = get_player_character();
    bStuffChanged = false;
    input_context ctxt( "AUTO_PICKUP" );
    ctxt.register_navigate_ui_list();
    ctxt.register_leftright();
    ctxt.register_action( "CONFIRM" );
    ctxt.register_action( "QUIT" );
    if( tabs.size() > 1 ) {
        ctxt.register_action( "NEXT_TAB" );
        ctxt.register_action( "PREV_TAB" );
    }
    ctxt.register_action( "ADD_RULE" );
    ctxt.register_action( "REMOVE_RULE" );
    ctxt.register_action( "COPY_RULE" );
    ctxt.register_action( "ENABLE_RULE" );
    ctxt.register_action( "DISABLE_RULE" );
    ctxt.register_action( "MOVE_RULE_UP" );
    ctxt.register_action( "MOVE_RULE_DOWN" );
    ctxt.register_action( "TEST_RULE" );
    ctxt.register_action( "HELP_KEYBINDINGS" );
    ctxt.register_action( "SWITCH_AUTO_PICKUP_OPTION" );
    const bool allow_swapping = tabs.size() == 2;
    if( allow_swapping ) {
        ctxt.register_action( "SWAP_RULE_GLOBAL_CHAR" );
    }

    ui.on_redraw( [&]( const ui_adaptor & ) {
        // Redraw the border
        draw_border( w_border, BORDER_COLOR, title );

        wattron( w, c_light_gray );
        // |-
        mvwaddch( w_border, point( 0, 3 ), LINE_XXXO );
        // -|
        mvwaddch( w_border, point( 79, 3 ), LINE_XOXX );
        // _|_
        mvwaddch( w_border, point( 5, FULL_SCREEN_HEIGHT - 1 ), LINE_XXOX );
        mvwaddch( w_border, point( 51, FULL_SCREEN_HEIGHT - 1 ), LINE_XXOX );
        mvwaddch( w_border, point( 61, FULL_SCREEN_HEIGHT - 1 ), LINE_XXOX );
        wattroff( w, c_light_gray );
        wnoutrefresh( w_border );

        // Redraw the header
        // NOLINTNEXTLINE(cata-use-named-point-constants)
        mvwhline( w_header, point( 0, 0 ), ' ', FULL_SCREEN_WIDTH - 2 );  // clear the line
        const bool enabled = get_option<bool>( "AUTO_PICKUP" );
        nc_color color = c_white;
        // NOLINTNEXTLINE(cata-use-named-point-constants)
        print_colored_text( w_header, point( 1, 0 ), color, c_white, string_format( "%s %s",
                ctxt.get_desc( "SWITCH_AUTO_PICKUP_OPTION", _( "Auto pickup enabled:" ) ),
                colorize( enabled ? _( "True" ) : _( "False" ),
                          enabled ? c_light_green : c_light_red ) ) );
        // NOLINTNEXTLINE(cata-use-named-point-constants)
        print_colored_text( w_header, point( 1, 1 ), color, c_white,
                            ctxt.get_desc( "HELP_KEYBINDINGS", _( "Display keybindings" ) ) );

        wattron( w_header, c_light_gray );
        mvwhline( w_header, point( 0,  2 ), LINE_OXOX, 78 );
        for( int x : {
                 4, 50, 60
             } ) {
            mvwaddch( w_header, point( x, 2 ), LINE_OXXX );
            mvwaddch( w_header, point( x, 3 ), LINE_XOXO );
        }
        wattroff( w_header, c_light_gray );
        mvwprintz( w_header, point( 1, 3 ), c_white, "#" );
        mvwprintz( w_header, point( 8, 3 ), c_white, _( "Rules" ) );
        mvwprintz( w_header, point( 52, 3 ), c_white, _( "Inc/Exc" ) );

        rule_list &cur_rules = tabs[iTab].new_rules;
        int locx = 17;
        for( size_t i = 0; i < tabs.size(); i++ ) {
            const nc_color color = iTab == i ? hilite( c_white ) : c_white;
            locx += shortcut_print( w_header, point( locx, 2 ), c_white, color, tabs[i].title ) + 1;
        }

        wnoutrefresh( w_header );

        // Clear the lines
        mvwrectf( w, point::zero, c_black, ' ', 79, iContentHeight );
        for( int x : {
                 4, 50, 60
             } ) {
            mvwvline( w, point( x, 0 ), c_light_gray, LINE_XOXO, iContentHeight );
        }

        draw_scrollbar( w_border, iLine, iContentHeight, cur_rules.size(), point( 0, 5 ) );
        wnoutrefresh( w_border );

        calcStartPos( iStartPos, iLine, iContentHeight, cur_rules.size() );

        // display auto pickup
        for( int i = iStartPos; i < static_cast<int>( cur_rules.size() ); i++ ) {
            if( i >= iStartPos &&
                i < iStartPos + std::min<int>( iContentHeight, cur_rules.size() ) ) {
                nc_color cLineColor = cur_rules[i].bActive ? c_white : c_light_gray;

                mvwprintz( w, point( 1, i - iStartPos ), cLineColor, "%d", i + 1 );
                mvwprintz( w, point( 5, i - iStartPos ), cLineColor, "" );

                if( iLine == i ) {
                    wprintz( w, c_yellow, ">> " );
                } else {
                    wprintz( w, c_yellow, "   " );
                }

                wprintz( w, iLine == i && bLeftColumn ? hilite( cLineColor ) : cLineColor, "%s",
                         cur_rules[i].sRule.empty() ? _( "<empty rule>" ) : cur_rules[i].sRule );

                mvwprintz( w, point( 52, i - iStartPos ), iLine == i && !bLeftColumn ?
                           hilite( cLineColor ) : cLineColor, "%s",
                           cur_rules[i].bExclude ? _( "Exclude" ) :  _( "Include" ) );
            }
        }

        wnoutrefresh( w );
    } );

    while( true ) {
        rule_list &cur_rules = tabs[iTab].new_rules;

        const bool currentPageNonEmpty = !cur_rules.empty();

        ui_manager::redraw();

        const int recmax = static_cast<int>( cur_rules.size() );
        const int scroll_rate = recmax > 20 ? 10 : 3;
        const std::string action = ctxt.handle_input();

        if( action == "NEXT_TAB" || action == "PREV_TAB" ) {
            iTab = inc_clamp_wrap( iTab, action == "NEXT_TAB", tabs.size() );
            iLine = 0;
        } else if( action == "QUIT" ) {
            break;
        } else if( navigate_ui_list( action, iLine, scroll_rate, recmax, true ) ) {
        } else if( action == "REMOVE_RULE" && currentPageNonEmpty ) {
            bStuffChanged = true;
            cur_rules.erase( cur_rules.begin() + iLine );
            // after erase, recmax - 2 is the last valid index
            iLine = std::clamp( iLine, 0, recmax - 2 );
        } else if( action == "COPY_RULE" && currentPageNonEmpty ) {
            bStuffChanged = true;
            cur_rules.push_back( cur_rules[iLine] );
            iLine = cur_rules.size() - 1;
        } else if( allow_swapping && action == "SWAP_RULE_GLOBAL_CHAR" && currentPageNonEmpty ) {
            const size_t other_iTab = ( iTab + 1 ) % 2;
            rule_list &other_rules = tabs[other_iTab].new_rules;
            bStuffChanged = true;
            //copy over
            other_rules.push_back( cur_rules[iLine] );
            //remove old
            cur_rules.erase( cur_rules.begin() + iLine );
            iTab = other_iTab;
            iLine = other_rules.size() - 1;
        } else if( action == "ADD_RULE" || ( action == "CONFIRM" && currentPageNonEmpty ) ) {
            const int old_iLine = iLine;
            if( action == "ADD_RULE" ) {
                cur_rules.push_back( rule( "", true, false ) );
                iLine = cur_rules.size() - 1;
            }
            ui_manager::redraw();

            if( bLeftColumn || action == "ADD_RULE" ) {
                std::string r;
                const std::string description = _(
                                                    "* is used as a Wildcard.  A few Examples:\n"
                                                    "\n"
                                                    "wooden arrow    matches the itemname exactly\n"
                                                    "wooden ar*      matches items beginning with wood ar\n"
                                                    "*rrow           matches items ending with rrow\n"
                                                    "*avy fle*fi*arrow     multiple * are allowed\n"
                                                    "heAVY*woOD*arrOW      case insensitive search\n"
                                                    "\n"
                                                    "Pickup based on item materials:\n"
                                                    "m:kevlar        matches items made of Kevlar\n"
                                                    "M:copper        matches items made purely of copper\n"
                                                    "M:steel,iron    multiple materials allowed (OR search)"
                                                );
                if( const std::optional<std::string> input =
                        ccb::legacy_frontends::menus::prompt_text_imgui(
                            "auto_pickup::edit_rule", 60, cur_rules[iLine].sRule,
                            _( "Pickup Rule:" ), description, {}, 0, false, true ) ) {
                    r = *input;
                }
                // If r is empty, then either (1) The player ESC'ed from the window (changed their mind), or
                // (2) Explicitly entered an empty rule- which isn't allowed since "*" should be used
                // to include/exclude everything
                if( !r.empty() ) {
                    cur_rules[iLine].sRule = wildcard_trim_rule( r );
                    bStuffChanged = true;
                } else if( action == "ADD_RULE" ) {
                    cur_rules.pop_back();
                    iLine = old_iLine;
                }
            } else if( !bLeftColumn ) {
                bStuffChanged = true;
                cur_rules[iLine].bExclude = !cur_rules[iLine].bExclude;
            }
        } else if( action == "ENABLE_RULE" && currentPageNonEmpty ) {
            bStuffChanged = true;
            cur_rules[iLine].bActive = true;
        } else if( action == "DISABLE_RULE" && currentPageNonEmpty ) {
            bStuffChanged = true;
            cur_rules[iLine].bActive = false;
        } else if( action == "LEFT" || action == "RIGHT" ) {
            bLeftColumn = !bLeftColumn;
        } else if( action == "MOVE_RULE_UP" && currentPageNonEmpty ) {
            bStuffChanged = true;
            if( iLine < recmax - 1 ) {
                std::swap( cur_rules[iLine], cur_rules[iLine + 1] );
                iLine++;
            }
        } else if( action == "MOVE_RULE_DOWN" && currentPageNonEmpty ) {
            bStuffChanged = true;
            if( iLine > 0 ) {
                std::swap( cur_rules[iLine], cur_rules[iLine - 1] );
                iLine--;
            }
        } else if( action == "TEST_RULE" && currentPageNonEmpty && !player_character.identity().name.empty() ) {
            ccb::legacy_frontends::menus::show_auto_pickup_rule_matches_ui(
                cur_rules[iLine].sRule, cur_rules[iLine].matching_item_names() );
        } else if( action == "SWITCH_AUTO_PICKUP_OPTION" ) {
            get_options().get_option( "AUTO_PICKUP" ).setNext();
            get_options().save();
        }
    }

    if( !bStuffChanged ) {
        return;
    }

    const std::string save_msg = _( "Save changes?" );
    if( !ccb::legacy_frontends::menus::confirm_yn( "auto_pickup::save_changes", save_msg ) ) {
        return;
    }

    for( tab &t : tabs ) {
        t.rules.get() = t.new_rules;
    }
}

#if defined(__ANDROID__)
void user_interface::show_imgui()
{
    if( ccb::legacy_frontends::menus::is_prompt_headless() ) {
        ccb::legacy_frontends::menus::notify_popup(
            "auto_pickup::user_interface_imgui", title );
        return;
    }
    size_t selected_tab = 0;
    int selected_row = 0;
    bStuffChanged = false;
    adaptive_auto_pickup_ui viewer;
    input_context ctxt( "AUTO_PICKUP" );
    ctxt.register_action( "QUIT" );
    ctxt.register_action( "SELECT" );
    ctxt.register_action( "MOUSE_MOVE" );

    const auto edit_rule = [&]( rule & target ) {
        std::optional<std::string> value;
        if( ccb::legacy_frontends::menus::is_prompt_headless() ) {
            value = ccb::legacy_frontends::menus::prompt_text_imgui(
                        "auto_pickup::edit_rule_imgui", 60, target.sRule,
                        _( "Pickup Rule:" ), {}, {}, 120 );
        } else {
            value = android_native_ui::text_input(
                        _( "Pickup Rule:" ), target.sRule, 120 );
        }
        if( value && !value->empty() ) {
            target.sRule = wildcard_trim_rule( *value );
            bStuffChanged = true;
        }
    };

    while( true ) {
        rule_list &rules = tabs[selected_tab].new_rules;
        if( rules.empty() ) {
            selected_row = 0;
        } else {
            selected_row = std::clamp( selected_row, 0, static_cast<int>( rules.size() ) - 1 );
        }

        adaptive_auto_pickup_snapshot snapshot;
        snapshot.title = title;
        snapshot.selected_tab = static_cast<int>( selected_tab );
        snapshot.selected_row = selected_row;
        snapshot.enabled = get_option<bool>( "AUTO_PICKUP" );
        snapshot.can_swap = tabs.size() == 2 && !rules.empty();
        for( const tab &entry : tabs ) {
            snapshot.tabs.push_back( entry.title );
        }
        for( size_t index = 0; index < rules.size(); ++index ) {
            snapshot.rows.push_back( { static_cast<int>( index ), rules[index].sRule,
                                       rules[index].bActive, rules[index].bExclude } );
        }
        viewer.set_snapshot( std::move( snapshot ) );
        ui_manager::redraw();

        const std::optional<adaptive_auto_pickup_action> ui_action = viewer.take_action();
        if( !ui_action ) {
            if( ctxt.handle_input() == "QUIT" ) {
                break;
            }
            continue;
        }

        switch( ui_action->type ) {
            case adaptive_auto_pickup_action_type::select_tab:
                selected_tab = std::clamp( ui_action->index, 0,
                                           static_cast<int>( tabs.size() ) - 1 );
                selected_row = 0;
                break;
            case adaptive_auto_pickup_action_type::select_row:
                selected_row = ui_action->index;
                break;
            case adaptive_auto_pickup_action_type::toggle_enabled:
                get_options().get_option( "AUTO_PICKUP" ).setNext();
                get_options().save();
                break;
            case adaptive_auto_pickup_action_type::toggle_active:
                if( ui_action->index >= 0 && ui_action->index < static_cast<int>( rules.size() ) ) {
                    rules[ui_action->index].bActive = !rules[ui_action->index].bActive;
                    bStuffChanged = true;
                }
                break;
            case adaptive_auto_pickup_action_type::toggle_exclude:
                if( ui_action->index >= 0 && ui_action->index < static_cast<int>( rules.size() ) ) {
                    rules[ui_action->index].bExclude = !rules[ui_action->index].bExclude;
                    bStuffChanged = true;
                }
                break;
            case adaptive_auto_pickup_action_type::add: {
                rule new_rule( "", true, false );
                edit_rule( new_rule );
                if( !new_rule.sRule.empty() ) {
                    rules.push_back( std::move( new_rule ) );
                    selected_row = static_cast<int>( rules.size() ) - 1;
                }
                break;
            }
            case adaptive_auto_pickup_action_type::edit:
                if( !rules.empty() ) {
                    edit_rule( rules[selected_row] );
                }
                break;
            case adaptive_auto_pickup_action_type::remove:
                if( !rules.empty() ) {
                    rules.erase( rules.begin() + selected_row );
                    selected_row = std::max( 0, selected_row - 1 );
                    bStuffChanged = true;
                }
                break;
            case adaptive_auto_pickup_action_type::copy:
                if( !rules.empty() ) {
                    rules.push_back( rules[selected_row] );
                    selected_row = static_cast<int>( rules.size() ) - 1;
                    bStuffChanged = true;
                }
                break;
            case adaptive_auto_pickup_action_type::move_up:
                if( selected_row > 0 ) {
                    std::swap( rules[selected_row], rules[selected_row - 1] );
                    --selected_row;
                    bStuffChanged = true;
                }
                break;
            case adaptive_auto_pickup_action_type::move_down:
                if( selected_row + 1 < static_cast<int>( rules.size() ) ) {
                    std::swap( rules[selected_row], rules[selected_row + 1] );
                    ++selected_row;
                    bStuffChanged = true;
                }
                break;
            case adaptive_auto_pickup_action_type::swap_tab:
                if( tabs.size() == 2 && !rules.empty() ) {
                    const size_t destination = ( selected_tab + 1 ) % 2;
                    tabs[destination].new_rules.push_back( rules[selected_row] );
                    rules.erase( rules.begin() + selected_row );
                    selected_tab = destination;
                    selected_row = static_cast<int>( tabs[selected_tab].new_rules.size() ) - 1;
                    bStuffChanged = true;
                }
                break;
            case adaptive_auto_pickup_action_type::close:
                goto finish;
        }
    }

finish:
    if( !bStuffChanged ) {
        return;
    }
    const std::string save_msg = _( "Save changes?" );
    if( !ccb::legacy_frontends::menus::confirm_yn(
            "auto_pickup::save_changes_imgui", save_msg ) ) {
        bStuffChanged = false;
        return;
    }
    for( tab &entry : tabs ) {
        entry.rules.get() = entry.new_rules;
    }
}
#endif

void player_settings::show()
{
    user_interface ui;

    Character &player_character = get_player_character();
    ui.title = _( "Auto pickup manager" );
    ui.tabs.emplace_back( _( "[<Global>]" ), global_rules );
    if( !player_character.identity().name.empty() ) {
        ui.tabs.emplace_back( _( "[<Character>]" ), character_rules );
    }

    ui.show();

    if( !ui.bStuffChanged ) {
        return;
    }

    save_global();
    if( !player_character.identity().name.empty() ) {
        save_character( player_character.world() );
    }
    invalidate();
}

void npc_settings::show( const std::string &name )
{
    user_interface ui;
    ui.title = string_format( _( "Pickup rules for %s" ), name );
    ui.tabs.emplace_back( name, rules );
    ui.show();
    // Don't need to save the rules here, it will be save along with the NPC object itself.
    if( !ui.bStuffChanged ) {
        return;
    }
    invalidate();
}

} // namespace auto_pickup
