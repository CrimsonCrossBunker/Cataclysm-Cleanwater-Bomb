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

#include "legacy_frontends/menus/game_inventory_internal.h"

using ccb::legacy_frontends::menus::game_inv_detail::good_bad_none;
using ccb::legacy_frontends::menus::game_inv_detail::highlight_good_bad_none;
using ccb::legacy_frontends::menus::game_inv_detail::inv_internal;
using ccb::legacy_frontends::menus::game_inv_detail::inv_internal_multi;
using ccb::legacy_frontends::menus::game_inv_detail::pickup_inventory_preset;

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

            if( !ccb::domains::character::meets_requirements( you,  gunmod, *loc ) ) {
                return string_format( _( "requires at least %s" ),
                                      ccb::domains::character::enumerate_unmet_requirements( you,  gunmod, *loc ) );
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
                if( !ccb::domains::character::meets_requirements( this->you,  *loc.get_item(), this->gun ) ) {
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
    const time_duration reading_work = ccb::domains::character::time_to_read( you,  book, reader );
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

