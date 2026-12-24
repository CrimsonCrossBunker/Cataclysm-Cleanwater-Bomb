#include "domains/items/game_inventory.h"
#include "domains/items/game_inventory_ammo.h"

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
                bool is_ammo_container = ccb::domains::items::is_ammo_container( *( loc ) );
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
                const itype *ammo = ccb::domains::items::is_ammo_container( *( loc ) ) ?
                                    ccb::domains::items::ammo_data( ccb::domains::items::first_ammo( *( loc ) ) ) :
                                    ccb::domains::items::ammo_data( *( loc ) );
                if( ammo ) {
                    const damage_instance &dam = ammo->ammo->damage;
                    return std::to_string( static_cast<int>( dam.total_damage() ) );
                }
                return std::string();
            }, _( "DAMAGE" ) );

            append_cell( []( const item_location & loc ) {
                const itype *ammo = ccb::domains::items::is_ammo_container( *( loc ) ) ?
                                    ccb::domains::items::ammo_data( ccb::domains::items::first_ammo( *( loc ) ) ) :
                                    ccb::domains::items::ammo_data( *( loc ) );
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

            if( ccb::domains::items::is_frozen_liquid( *( loc ) ) ) {
                return false;
            }

            if( !empty && loc->is_magazine() && !loc->ammo_remaining( ) ) {
                return false;
            }

            const std::vector<reload_target> targets = get_possible_reload_targets( target );
            for( const reload_target &rt : targets ) {
                // Speedloader compatibility is queried on the owner gun, not
                // on a specific well pocket.
                if( loc->has_flag( flag_SPEEDLOADER ) &&
                    ccb::domains::items::allows_speedloader( *( rt.target ),  loc->typeId() ) &&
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


namespace
{

std::string format_well_target_label( const reload_target &rt, int wells_on_owner,
                                      std::map<const item *, int> &well_counters )
{
    int idx = 0;
    std::string well_desc;
    for( const item_pocket *p : ccb::domains::items::get_pockets( *rt.owner,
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
    std::string label = string_format( _( "%s: %s" ), rt.owner->tname(), well_desc );
    if( wells_on_owner > 1 ) {
        const int n = ++well_counters[rt.owner.get_item()];
        //~ %1$s is owner+well description, %2$d is 1-indexed well number on that owner
        label = string_format( _( "%1$s (well %2$d)" ), label, n );
    }
    return label;
}

std::string format_integral_mag_label( const reload_target &rt )
{
    int idx = 0;
    std::string mag_desc;
    for( const item_pocket *p : ccb::domains::items::get_pockets( *rt.owner,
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
    return mag_desc.empty()
           ? string_format( _( "%s: integral magazine" ), rt.owner->tname() )
           : string_format( _( "%s: %s" ), rt.owner->tname(), mag_desc );
}

std::string format_reload_target_label(
    const reload_target &rt,
    std::map<const item *, int> &wells_per_owner,
    std::map<std::pair<const item *, itype_id>, int> &mags_per_owner_type,
    std::map<const item *, int> &well_counters,
    std::map<std::pair<const item *, itype_id>, int> &mag_counters )
{
    if( rt.kind == reload_target::kind::well ) {
        return format_well_target_label( rt, wells_per_owner[rt.owner.get_item()], well_counters );
    }
    if( rt.kind == reload_target::kind::integral_magazine ) {
        return format_integral_mag_label( rt );
    }
    //~ %1$s is the gun or gunmod that holds the magazine, %2$s is the magazine's tname
    std::string label = string_format( _( "%1$s: top up %2$s" ), rt.owner->tname(),
                                       rt.target->tname() );
    const std::pair<const item *, itype_id> key { rt.owner.get_item(), rt.target->typeId() };
    if( mags_per_owner_type[key] > 1 ) {
        const int n = ++mag_counters[key];
        //~ %1$s is "<owner>: top up <mag name>", %2$d is 1-indexed well number on that owner
        label = string_format( _( "%1$s (well %2$d)" ), label, n );
    }
    return label;
}

const reload_target *disambiguate_reload_target(
    const item_location &loc,
    const std::vector<const reload_target *> &matches )
{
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
    menu.text = string_format( _( "Reload which destination on %s?" ), loc->display_name() );
    for( size_t i = 0; i < matches.size(); ++i ) {
        const std::string label = format_reload_target_label(
                                      *matches[i], wells_per_owner, mags_per_owner_type, well_counters, mag_counters );
        menu.addentry( static_cast<int>( i ), true, MENU_AUTOASSIGN, label );
    }
    menu.query();
    if( menu.ret < 0 || menu.ret >= static_cast<int>( matches.size() ) ) {
        return nullptr;
    }
    return matches[menu.ret];
}

} // namespace

item::reload_option game_menus::inv::select_ammo( Character &you, const item_location &loc,
        bool prompt, bool empty )
{
    const select_ammo_inventory_preset preset( you, loc, empty );
    ammo_inventory_selector inv_s( you, loc, preset );

    inv_s.set_title( string_format( ccb::domains::items::is_watertight_container(
                                        *loc ) ? _( "Refill %s" ) :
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
        match = disambiguate_reload_target( loc, matches );
        if( match == nullptr ) {
            return item::reload_option();
        }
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
