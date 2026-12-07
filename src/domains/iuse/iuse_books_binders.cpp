#include "domains/vehicles/radio_car_control.h"
#include "sim/world/choice_session.h"
#include "domains/dialogue/talker.h"
#include "domains/dialogue/dialogue.h"
#include "domains/iuse/iuse.h"
#include "domains/vehicles/vehicle_heating.h"

#include "domains/items/item_activation.h"
#include "activities/remote_vehicle_activity.h"
#include "activities/tool_activity_target.h"

#include "domains/systems/clone_ptr.h"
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
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/game/action.h"
#include "activities/activity_actor_definitions.h"
#include "domains/character/avatar_action.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "activities/chopping_activity.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/character_id.h"
#include "domains/character/character_martial_arts.h"
#include "domains/worldgen/city.h"
#include "domains/systems/color.h"
#include "domains/crafting/construction.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/crafting.h"
#include "domains/crafting/crafting_enums.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/cuboid_rectangle.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/character/effect.h" // for weed_msg
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/combat/explosion.h"
#include "domains/map/field.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/systems/flat_set.h" // IWYU pragma: keep
#include "domains/systems/flexbuffer_json.h"
#include "activities/hacksaw_activity.h"
#include "domains/vehicles/vehicle_tool_use.h"
#include "domains/systems/game_constants.h"
#include "domains/items/game_inventory.h"
#include "domains/items/handle_liquid.h"
#include "domains/iexamine/iexamine.h"
#include "domains/systems/input_enums.h"
#include "domains/items/inventory.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_transformation.h"
#include "domains/items/iteminfo_query.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/map/line.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/character/martialarts.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/messages.h"
#include "domains/creatures/mongroup.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/systems/safe_reference.h"
#include "domains/systems/sounds.h"
#include "domains/dialogue/speech.h"
#include "domains/character/stomach.h"
#include "domains/systems/string_formatter.h"
#include "domains/combat/teleport.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/text_snippets.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/try_parse_integer.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/units_utility.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/game/viewer.h"
#include "domains/character/vitamin.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_gen.h"
#include "domains/worldgen/weather_type.h"

#include "domains/iuse/iuse_internal.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/character/character.h"

static const efftype_id effect_contacts( "contacts" );
static const efftype_id effect_transition_contacts( "transition_contacts" );
static const itype_id itype_paper( "paper" );
static const json_character_flag json_flag_CANNOT_USE_COMPUTERS( "CANNOT_USE_COMPUTERS" );
static const json_character_flag json_flag_ENHANCED_VISION( "ENHANCED_VISION" );
static const json_character_flag json_flag_HYPEROPIC( "HYPEROPIC" );


std::optional<int> iuse::ma_manual( Character *p, item *it, const tripoint_bub_ms & )
{
    // [CR] - should NPCs just be allowed to learn this stuff? Just like that?

    const matype_id style_to_learn = martial_art_learned_from( *it->type );

    if( !style_to_learn.is_valid() ) {
        debugmsg( "ERROR: Invalid martial art" );
        return std::nullopt;
    }

    p->progression().martial_arts_data->learn_style( style_to_learn,
            p != nullptr && p->world() != nullptr && p == &p->world()->player(),
            p->world() );

    return 1;
}

std::optional<int> iuse::view_recipes( Character *p, item *it, const tripoint_bub_ms & )
{
    const std::set<recipe_id> &saved = ccb::domains::items::get_saved_recipes( *(it) );
    std::vector<ccb::protocol::ChoiceOption> options;
    options.reserve( saved.size() );
    for( const recipe_id &rid : saved ) {
        options.push_back( { rid.str(), rid->result_name( /* decorated = */ true, p != nullptr ? p->world() : nullptr ), true } );
    }
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
        p != nullptr ? p->world() : nullptr,
        ccb::protocol::ChoiceSpec::select_one(
            "iuse::view_recipes", _( "Recipe list:" ), std::move( options ) ) );
    if( ans == nullptr ) {
        return std::nullopt;
    }
    p->mod_moves( -to_moves<int>( 1_seconds ) * 0.5 );
    return std::nullopt;
}

std::optional<int> iuse::ebooksave( Character *p, item *it, const tripoint_bub_ms & )
{
    if( p->has_flag( json_flag_CANNOT_USE_COMPUTERS ) ) {
        p->add_msg_if_player( m_info, _( "You push some buttons but it's all meaningless to you." ) );
        return std::nullopt;
    }
    if( !p ) {
        debugmsg( "%s called action ebooksave that requires character but no character is present",
                  it->typeId().str() );
        return std::nullopt;
    }
    if( !ccb::domains::items::is_estorage( *(it) ) ) {
        debugmsg( "EBOOKSAVE iuse called on item without ESTORAGE pocket_type" );
        return std::nullopt;
    }

    if( !( p != nullptr && p->world() != nullptr && p == &p->world()->player() ) ) {
        return std::nullopt;
    }

    if( p->is_underwater() ) {
        p->add_msg_if_player( m_info, _( "Unfortunately your device is not waterproof." ) );
        return std::nullopt;
    }

    if( p->has_flag( json_flag_HYPEROPIC ) && !p->worn_with_flag( flag_FIX_FARSIGHT ) &&
        !p->has_effect( effect_contacts ) && !p->has_effect( effect_transition_contacts ) &&
        !p->has_flag( json_flag_ENHANCED_VISION ) ) {
        p->add_msg_if_player( m_info,
                              _( "You'll need to put on reading glasses before you can see the screen." ) );
        return std::nullopt;
    }


    if( p->fine_detail_vision_mod() > 4 ) {
        p->add_msg_if_player( m_info, _( "You can't see to do that!" ) );
        return std::nullopt;
    }
    item_location ereader = item_location( *p, it );
    drop_locations to_scan;
    {
        std::set<itype_id> already_saved;
        for( const item *efile : ccb::domains::items::efiles( *ereader ) ) {
            if( ccb::domains::items::is_estorable( *efile ) && ccb::domains::items::is_ecopiable( *efile ) ) {
                already_saved.insert( efile->typeId() );
            }
        }
        std::vector<item_location> candidates;
        std::vector<ccb::protocol::ChoiceOption> book_opts;
        const auto maybe_add = [&]( const item_location &cand ) {
            if( cand && cand->is_owned_by( *p, true ) && ccb::domains::items::is_estorable( *cand ) &&
                ccb::domains::items::is_ecopiable( *cand ) && !already_saved.count( cand->typeId() ) ) {
                book_opts.push_back( { std::to_string( candidates.size() ), cand->tname(), true } );
                candidates.push_back( cand );
            }
        };
        for( const item_location &cand : p->all_items_loc() ) {
            maybe_add( cand );
        }
        if( p->world() == nullptr || p->world()->active_map_context() == nullptr ) {
            throw std::logic_error( "iuse::ebooksave requires bound WorldRuntime map context" );
        }
        map &here = p->world()->current_map();
        for( const tripoint_bub_ms &pos : here.points_in_radius( p->pos_bub( here ), pickup_range ) ) {
            for( item &map_it : here.i_at( pos ) ) {
                maybe_add( item_location( map_cursor( here, pos ), &map_it ) );
            }
        }
        if( !candidates.empty() ) {
            const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                p->world(),
                ccb::protocol::ChoiceSpec::select_many(
                    "iuse::ebooksave", _( "Select books to scan:" ), std::move( book_opts ) ) );
            if( ans && !ans->cancelled ) {
                for( const int idx : ans->selected_indices ) {
                    if( idx >= 0 && static_cast<std::size_t>( idx ) < candidates.size() ) {
                        to_scan.emplace_back( candidates[idx], 1 );
                    }
                }
            }
        }
    }
    if( to_scan.empty() ) {
        return std::nullopt;
    }
    std::vector<item_location> books;
    books.reserve( to_scan.size() );
    for( const auto &pair : to_scan ) {
        books.push_back( pair.first );
    }
    p->assign_activity( ebooksave_activity_actor( books, ereader ) );
    return std::nullopt;
}

std::optional<int> iuse::binder_add_recipe( Character *p, item *binder, const tripoint_bub_ms & )
{
    if( ccb::domains::character::cant_do_mounted( *(p) ) ) {
        return std::nullopt;
    }

    if( p->is_underwater() ) {
        p->add_msg_if_player( m_info, _( "You rethink trying to write underwater." ) );
        return std::nullopt;
    }

    const temp_crafting_inventory crafting_inv = p->crafting_inventory();
    const std::vector<const item *> writing_tools = crafting_inv.items_with( [&]( const item & it ) {
        return it.has_flag( flag_WRITE_MESSAGE ) && ccb::domains::items::ammo_sufficient( it,  p );
    } );

    if( writing_tools.empty() ) {
        p->add_msg_if_player( m_info, _( "You do not have anything to write with." ) );
        return std::nullopt;
    }

    if( p->fine_detail_vision_mod() > 4.0f ) {
        p->add_msg_if_player( m_info, _( "It's too dark to write!" ) );
        return std::nullopt;
    }

    const recipe_subset res = ccb::domains::character::get_recipes_from_books( *(p),  crafting_inv );
    const std::vector<const recipe *> recipes( res.begin(), res.end() );
    const auto enough_writing_tool_charges = [&writing_tools]( int pages ) {
        for( const item *it : writing_tools ) {
            if( !ccb::domains::items::needs_charges_to_use( *(it) ) ) {
                return true;
            }
            if( ccb::domains::items::uses_firing_requirements( *(it) ) ) {
                // Match the local-only crafting drain path so the precheck
                // doesn't count externals that the consume side ignores.
                pages -= ccb::domains::items::tool_uses_remaining_local( *(it) );
            } else {
                pages -= it->ammo_remaining( ) / ccb::domains::items::ammo_required( *(it) );
            }
            if( pages <= 0 ) {
                return true;
            }
        }
        return false;
    };

    struct binder_opt {
        bool enabled;
        std::string label;
        std::string pages_str;
        std::string desc;
    };
    std::vector<binder_opt> binder_opts;
    binder_opts.reserve( recipes.size() );
    for( const recipe *r : recipes ) {
        std::string desc;
        const int pages = bookbinder_copy_activity_actor::pages_for_recipe( *r );
        const std::string pages_str = string_format( n_gettext( "%1$d page", "%1$d pages", pages ), pages );

        if( !p->has_charges( itype_paper, pages ) ) {
            desc = _( "You do not have enough paper to copy this recipe." );
        } else if( ccb::domains::items::remaining_ammo_capacity( *(binder) ) <  pages ) {
            desc = _( "Your recipe book can not fit this recipe." );
        } else if( ccb::domains::items::get_saved_recipes( *(binder) ).count( r->ident() ) != 0 ) {
            desc = string_format( _( "Your recipe book already has a recipe for %s." ), r->result_name() );
        } else if( !enough_writing_tool_charges( pages ) ) {
            desc = _( "Your writing tools do not have enough charges." );
        }
        binder_opts.push_back( { desc.empty(), r->result_name(), pages_str, std::move( desc ) } );
    }
    if( binder_opts.empty() ) {
        p->add_msg_if_player( m_info, _( "You do not have any recipes you can copy." ) );
        return std::nullopt;
    }
    std::vector<ccb::protocol::ChoiceOption> copy_options;
    copy_options.reserve( binder_opts.size() );
    for( size_t i = 0; i < binder_opts.size(); ++i ) {
        copy_options.push_back( {
            recipes[i]->ident().str(),
            string_format( "%s (%s)", binder_opts[i].label, binder_opts[i].pages_str ),
            binder_opts[i].enabled
        } );
    }
    const ccb::protocol::ChoiceAnswer *const copy_ans = ccb::sim::ChoiceSession::query_active(
        p != nullptr ? p->world() : nullptr,
        ccb::protocol::ChoiceSpec::select_one(
            "iuse::binder_add_recipe", _( "Choose recipe to copy" ), std::move( copy_options ) ) );
    int selected_idx = ( copy_ans && !copy_ans->cancelled && copy_ans->selected_index )
                       ? *copy_ans->selected_index : -1;
    if( selected_idx < 0 || static_cast<size_t>( selected_idx ) >= recipes.size() ||
        !binder_opts[selected_idx].enabled ) {
        return std::nullopt;
    }

    bookbinder_copy_activity_actor act( item_location( *p, binder ), recipes[selected_idx]->ident() );
    p->assign_activity( act );

    return std::nullopt;
}

std::optional<int> iuse::binder_manage_recipe( Character *p, item *binder,
        const tripoint_bub_ms &ipos )
{
    if( p->is_underwater() ) {
        p->add_msg_if_player( m_info, _( "Doing that would ruin the %1$s." ), binder->tname() );
        return std::nullopt;
    }

    std::set<recipe_id> binder_recipes = ccb::domains::items::get_saved_recipes( *(binder) );
    const std::vector<recipe_id> recipes( binder_recipes.begin(), binder_recipes.end() );

    if( binder_recipes.empty() ) {
        p->add_msg_if_player( m_info, _( "You have no recipes to manage." ) );
        return std::nullopt;
    }

    std::vector<std::string> recipe_labels;
    std::vector<std::string> recipe_pages;
    recipe_labels.reserve( recipes.size() );
    recipe_pages.reserve( recipes.size() );

    for( const recipe_id &new_recipe : recipes ) {
        std::string recipe_name = new_recipe->result_name();
        if( p->knows_recipe( &new_recipe.obj() ) ) {
            recipe_name += _( " (KNOWN)" );
        }

        const int pages = bookbinder_copy_activity_actor::pages_for_recipe( *new_recipe );
        recipe_labels.push_back( std::move( recipe_name ) );
        recipe_pages.push_back( string_format( n_gettext( "%1$d page", "%1$d pages", pages ), pages ) );
    }

    std::vector<ccb::protocol::ChoiceOption> manage_options;
    manage_options.reserve( recipes.size() );
    for( size_t i = 0; i < recipes.size(); ++i ) {
        manage_options.push_back( {
            recipes[i].str(),
            string_format( "%s (%s)", recipe_labels[i], recipe_pages[i] ),
            true
        } );
    }
    const ccb::protocol::ChoiceAnswer *const manage_ans = ccb::sim::ChoiceSession::query_active(
        p != nullptr ? p->world() : nullptr,
        ccb::protocol::ChoiceSpec::select_one(
            "iuse::binder_manage_recipe", _( "Manage recipes" ), std::move( manage_options ) ) );
    const int selected_idx = ( manage_ans && !manage_ans->cancelled && manage_ans->selected_index )
                             ? *manage_ans->selected_index : -1;

    if( selected_idx < 0 || static_cast<size_t>( selected_idx ) >= recipes.size() ) {
        return std::nullopt;
    }
    const recipe_id &rec = recipes[selected_idx];
    const std::string remove_prompt = string_format( _( "Remove the recipe for %1$s?" ),
        rec->result_name() );
    const ccb::protocol::ChoiceAnswer *const rm_ans = ccb::sim::ChoiceSession::query_active(
        p != nullptr ? p->world() : nullptr,
        ccb::protocol::ChoiceSpec::confirm( "iuse::binder_remove_recipe", remove_prompt ) );
    if( !rm_ans || rm_ans->cancelled || !rm_ans->confirmed ) {
        return std::nullopt;
    }
    binder_recipes.erase( rec );
    ccb::domains::items::set_saved_recipes( *(binder),  binder_recipes );

    const int pages = bookbinder_copy_activity_actor::pages_for_recipe( *rec );
    map *const here = ( p != nullptr && p->world() != nullptr && p->world()->active_map_context() != nullptr )
                      ? &p->world()->current_map()
                      : nullptr;
    ccb::domains::items::ammo_consume( *binder, pages, here, ipos, p );

    return std::nullopt;
}

