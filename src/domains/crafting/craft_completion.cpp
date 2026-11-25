#include "crafting.h"

#include <item_wakeup.h>

#define MP_ENABLED
#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "activity_actor_definitions.h"
#include "activity_handlers.h"
#include "activity_liquid_handling.h"
#include "avatar.h"
#include "cached_options.h"
#include "calendar.h"
#include "cata_assert.h"
#include "cata_utility.h"
#include "character.h"
#include "mp_client_conn.h"
#include "character_action_guard.h"
#include "character_attire.h"
#include "character_id.h"
#include "color.h"
#include "coordinates.h"
#include "core/ui_prompt_hook.h"
#include "craft_command.h"
#include "craft_reservation.h"
#include "craft_reservation_search.h"
#include "crafting_enums.h"
#include "crafting_gui.h"
#include "creature.h"
#include "debug.h"
#include "disassembly.h"
#include "dialogue.h"
#include "effect_on_condition.h"
#include "enum_traits.h"
#include "enums.h"
#include "faction.h"
#include "finite_water.h"
#include "flag.h"
#include "flat_set.h" // IWYU pragma: keep
#include "game.h"
#include "game_constants.h"
#include "game_inventory.h"
#include "handle_liquid.h"
#include "input_popup.h"
#include "iexamine.h"
#include "inventory.h"
#include "item.h"
#include "item_components.h"
#include "item_contents.h"
#include "item_pocket.h"
#include "item_location.h"
#include "item_uid.h"
#include "itype.h"
#include "iuse.h"
#include "line.h"
#include "lua_platform_hooks.h"
#include "lua_platform_runtime.h"
#include "magic.h"
#include "magic_enchantment.h"
#include "magic_type.h"
#include "map.h"
#include "map_iterator.h"
#include "map_selector.h"
#include "mapdata.h"
#include "messages.h"
#include "mutation.h"
#include "npc.h"
#include "options.h"
#include "output.h"
#include "pimpl.h"
#include "player_activity.h"
#include "pocket_type.h"
#include "point.h"
#include "proficiency.h"
#include "recipe.h"
#include "safe_reference.h"
#include "item_unload.h"
#include "mp_inventory_activity.h"
#include "recipe_dictionary.h"
#include "requirements.h"
#include "ret_val.h"
#include "rng.h"
#include "skill.h"
#include "sounds.h"
#include "string_formatter.h"
#include "talker.h"
#include "temp_crafting_inventory.h"
#include "translation.h"
#include "translations.h"
#include "type_id.h"
#include "uilist.h"
#include "uistate.h"
#include "units.h"
#include "value_ptr.h"
#include "veh_type.h"
#include "vehicle.h"
#include "vehicle_selector.h"
#include "visitable.h"
#include "vitamin.h"
#include "vpart_position.h"
#include "weather.h"
#ifdef MP_ENABLED
    #include "mp_gamestate.h"
#endif

#include "domains/crafting/crafting_internal.h"

using ccb::internal::crafting_split::craft_loc_for_complete;
using ccb::internal::crafting_split::set_item_inventory;
using ccb::internal::crafting_split::set_item_map_copies;
using ccb::internal::crafting_split::set_item_map_or_vehicle;
using ccb::internal::crafting_split::wield_craft;

static constexpr double COOK_SALVAGE_THRESHOLD = 0.5;
static constexpr double COOK_ROT_MITIGATION = 0.85;

static void set_temp_rot( item &newit, const double relative_rot, const bool should_heat,
                          const double rot_mitigation )
{
    if( newit.has_temperature() ) {
        if( newit.goes_bad() ) {
            if( rot_mitigation < 1.0 && !newit.has_flag( flag_PROCESSING_RESULT ) ) {
                newit.set_relative_rot( relative_rot * rot_mitigation );
            } else {
                newit.set_relative_rot( relative_rot );
            }
        }
        if( should_heat ) {
            newit.heat_up();
        } else {
            // Really what we should be doing is averaging the temperatures
            // between the recipe components if we don't have a heat tool, but
            // that's kind of hard.  For now just set the item to 20 C
            // and reset the temperature.
            //
            // Temperature is not functional for non-foods
            newit.set_item_temperature( units::from_celsius( 20 ) );
        }
    }
}

static void prepare_craft_results( Character &guy, std::vector < item > &results,
                                   double relative_rot, bool should_heat, double rot_mitigation )
{
    for( item &it : results ) {
        // todo: set this up recursively, who knows what kinda crafts will need it
        if( !it.empty() ) {
            for( item *new_content : it.all_items_top() ) {
                set_temp_rot( *new_content, relative_rot, should_heat, rot_mitigation );
            }
        }
        set_temp_rot( it, relative_rot, should_heat, rot_mitigation );
        it.set_owner( guy.get_faction()->id );
    }

}

void place_craft_results( Character &guy, std::vector < item > &results,
                          const std::optional < tripoint_bub_ms > &loc, bool allow_wield )
{
    map &here = get_map();
    for( size_t i = 0; i < results.size(); ) {
        item &newit = results[i];

        if( newit.made_of( phase_id::LIQUID ) ) {
            liquid_handler::handle_all_or_npc_liquid( guy, newit, pickup_range );
            ++i;
            continue;
        }
        if( !loc && allow_wield && !guy.has_wield_conflicts( newit ) &&
            guy.can_wield( newit ).success() ) {
            wield_craft( guy, newit );
            ++i;
            continue;
        }
        if( !loc ) {
            set_item_inventory( guy, newit );
            ++i;
            continue;
        }

        // Map placement. Group consecutive identical non-charge results so a
        // single multi-copy add_item_or_charges call handles overflow and
        // per-tile cap once per group, instead of per-item closest_points_first
        // fanout. Skip grouping when the target tile is a vehicle cargo part
        // because veh add_item lacks a multi-copy entry point.
        const tripoint_bub_ms target = loc.value_or( guy.pos_bub() );
        const bool target_is_vehicle = here.veh_at( target ).cargo().has_value();
        if( !target_is_vehicle && !newit.count_by_charges() ) {
            size_t group_end = i + 1;
            while( group_end < results.size() &&
                   !results[group_end].made_of( phase_id::LIQUID ) &&
                   !results[group_end].count_by_charges() &&
                   static_cast < bool >( newit.stacks_with( results[group_end] ) ) ) {
                ++group_end;
            }
            const int copies = static_cast < int >( group_end - i );
            if( copies > 1 ) {
                if( here.has_furn( target ) ) {
                    const furn_t &workbench = here.furn( target ).obj();
                    guy.add_msg_player_or_npc(
                        //~ %1$s: name of item being placed, %2$s: vehicle part name
                        pgettext( "item, furniture", "You put the %1$s on the %2$s." ),
                        pgettext( "item, furniture", "<npcname> puts the %1$s on the %2$s." ),
                        newit.tname( copies ), workbench.name() );
                } else {
                    guy.add_msg_player_or_npc(
                        pgettext( "item", "You put the %s on the ground." ),
                        pgettext( "item", "<npcname> puts the %s on the ground." ),
                        newit.tname( copies ) );
                }
                set_item_map_copies( target, newit, copies );
                i = group_end;
                continue;
            }
        }

        set_item_map_or_vehicle( guy, target, newit );
        ++i;
    }
}

bool craft_has_pending_components( const item &craft )
{
    if( !craft.is_craft() || !craft.get_craft_results().components_pending ) {
        return false;
    }
    for( const auto &group : craft.components ) {
        for( const item &component : group.second ) {
            if( craft_command::safe_to_unload_comp( component ) ) {
                return true;
            }
        }
    }
    return false;
}

bool unload_craft_components( Character &who, item_location &workpiece )
{
    return unload_craft_components( who, workpiece, std::nullopt );
}

bool unload_craft_components( Character &who, item_location &workpiece,
                              const unload_liquid_choices &liquids )
{
    if( !workpiece || !workpiece->is_craft() ) {
        return false;
    }
    const safe_reference < Creature > lifetime = who.get_safe_reference();
    for( auto &group : workpiece->components ) {
        for( item &component : group.second ) {
            if( craft_command::safe_to_unload_comp( component ) ) {
                item_location component_location( who, &component );
                unload_activity_actor::unload( who, component_location, liquids );
                if( !lifetime || !workpiece ) {
                    return false;
                }
            }
        }
    }
    const bool pending = craft_has_pending_components( *workpiece );
    workpiece->get_craft_results().components_pending = pending;
    return !pending;
}

bool deliver_owned_craft( Character &who, item_location &workpiece,
                          const std::vector < unload_liquid_choice > &liquids )
{
    if( !workpiece || !workpiece->is_craft() || workpiece->item_counter < 10000000 ) {
        return false;
    }
    craft_result_state &pending = workpiece->get_craft_results();
    if( pending.stage == craft_completion_stage::not_started ) {
        pending.inventory_destination = workpiece.where_recursive() == item_location::type::character;
    }
    const auto destination = pending.inventory_destination ? std::nullopt :
                             craft_loc_for_complete( workpiece );
    const safe_reference < Creature > owner = who.get_safe_reference();
    // Keep native completion metadata alive if placing the primary result
    // replaces the wielded workpiece. Moving the output state preserves the
    // pending liquid identities that the owner selected in the previous reply.
    item completed = *workpiece;
    completed.get_craft_results() = std::move( workpiece->get_craft_results() );
    const unload_liquid_choices choices = liquids;
    const bool done = who.advance_craft_completion( completed,
    [&]( std::vector < item > &results, bool allow_wield ) {
        while( !results.empty() ) {
            item &result = results.front();
            if( result.made_of( phase_id::LIQUID ) ) {
                const item &excluded = workpiece ? *workpiece : completed;
                if( !receive_unloaded_item( who, result, excluded, &result, choices ) ) {
                    return false;
                }
                if( !owner ) {
                    return false;
                }
                results.erase( results.begin() );
                continue;
            }
            if( !destination && allow_wield && workpiece && who.is_wielding( *workpiece ) &&
                who.can_wield( result ).success() ) {
                // Reserve a recoverable home before freeing the hand. Liquid
                // byproducts may still need an owner decision after wielding.
                // A full map must not destroy that pending workpiece.
                if( can_place_craft( who, *workpiece, who.pos_bub(), true ) ) {
                    item_location parked = set_item_map_or_vehicle( who, who.pos_bub(), *workpiece );
                    if( parked ) {
                        workpiece.remove_item();
                        workpiece = parked;
                    }
                }
            }
            const auto end = std::find_if( results.begin(), results.end(), []( const item & it ) {
                return it.made_of( phase_id::LIQUID );
            } );
            const auto count = std::distance( results.begin(), end );
            std::vector < item > solid;
            solid.reserve( count );
            std::move( results.begin(), end, std::back_inserter( solid ) );
            place_craft_results( who, solid, destination, allow_wield );
            if( !owner ) {
                return false;
            }
            results.erase( results.begin(), results.begin() + count );
        }
        return true;
    } );
    if( !owner ) {
        return false;
    }
    if( done ) {
        if( workpiece ) {
            workpiece.remove_item();
        }
        workpiece = item_location::nowhere;
    } else if( workpiece ) {
        workpiece->get_craft_results() = std::move( completed.get_craft_results() );
    }
    return done;
}

void Character::complete_craft( item &craft, const std::optional < tripoint_bub_ms > &loc )
{
    const safe_reference < Creature > actor_lifetime = get_safe_reference();
    const safe_reference < item > craft_lifetime = craft.get_safe_reference();
    advance_craft_completion( craft, [&]( std::vector < item > &results, bool allow_wield ) {
        place_craft_results( *this, results, loc, allow_wield );
        if( !actor_lifetime || !craft_lifetime ) {
            return false;
        }
        results.clear();
        return true;
    } );
}

bool Character::advance_craft_completion( item &craft,
        const std::function < bool( std::vector < item> &, bool ) > &deliver )
{
    if( !craft.is_craft() ) {
        debugmsg( "complete_craft() called on non-craft '%s.'  Aborting.", craft.tname() );
        return false;
    }

    const recipe &making = craft.get_making();
    const int batch_size = craft.get_making_batch_size();
    item_components &used = craft.components;
    const double relative_rot = craft.get_relative_rot();
    const bool should_heat = making.hot_result();
    // Cooking makes marginally old components safer, but a component at or past
    // the salvage threshold is not recoverable (heat-stable toxins).
    double rot_mitigation = 1.0;
    if( should_heat && craft.max_components_relative_rot() < COOK_SALVAGE_THRESHOLD ) {
        rot_mitigation = COOK_ROT_MITIGATION;
    }
    const bool add_faults_to_results = craft.has_flag( flag_FAULT_ON_COMPLETION );
    craft_result_state &completion = craft.get_craft_results();
    if( completion.stage == craft_completion_stage::done ) {
        return true;
    }
    const safe_reference < Creature > actor_lifetime = get_safe_reference();
    const safe_reference < item > craft_lifetime = craft.get_safe_reference();
    if( completion.stage == craft_completion_stage::not_started ) {
        std::vector < item > &newits = completion.pending;

        if( making.is_practice() ) {
            add_msg( _( "You finish practicing %s." ), making.result_name() );
            // practice recipes don't produce a result item
        } else if( !making.result().is_null() ) {
            newits = making.create_results( batch_size, &used );
            if( add_faults_to_results ) {
                for( item &craft_result : newits ) {
                    craft_result.set_random_fault_of_type( "crafting_defect" );
                }
            }
            if( cata::lua_platform::has_native_hook(
                    "on_craft_result" ) ) {
                for( item &craft_result : newits ) {
                    cata::lua_platform::dispatch_native_hook(
                    "on_craft_result", {
                        {
                            "character",
                            static_cast < const Character * >( this )
                        },
                        {
                            "recipe",
                            cata::lua_platform::native_callback_id {
                                "recipe", making.ident().str()
                            }
                        },
                        {
                            "result",
                            static_cast < const item * >( &craft_result )
                        },
                        {
                            "batch",
                            static_cast < std::int64_t >( batch_size )
                        }
                    } );
                    if( !actor_lifetime || !craft_lifetime ) {
                        return false;
                    }
                }
            }
            // only wield crafted items if there's only one
            completion.allow_wield = newits.size() == 1;
        }
        completion.primary_had_results = !newits.empty();
        prepare_craft_results( *this, newits, relative_rot, should_heat, rot_mitigation );
        completion.stage = craft_completion_stage::primary_results;
    }

    if( completion.stage == craft_completion_stage::primary_results ) {
        if( !completion.pending.empty() ) {
            const bool placed = deliver( completion.pending, completion.allow_wield );
            if( !actor_lifetime || !craft_lifetime || !placed || !completion.pending.empty() ) {
                return false;
            }
        }
        // messages, learning of recipe
        if( !making.is_practice() && ( completion.primary_had_results || !making.result_eocs.empty() ||
                                       making.lua_platform_scripted_output ) ) {
            // TODO: reconsider recipe memorization
            if( knows_recipe( &making ) ) {
                if( is_avatar() ) {
                    add_msg( _( "You craft %s from memory." ), making.result_name() );
                } else {
                    add_msg( _( "%1s crafts %2s from memory." ), get_name(), making.result_name() );
                }
            } else {
                if( is_avatar() ) {
                    add_msg( _( "You craft %s using a reference." ), making.result_name() );
                } else {
                    add_msg( _( "%1s crafts %2s using a reference." ), get_name(), making.result_name() );
                }
                // If we made it, but we don't know it, we're using a book, device or NPC
                // as a reference and have a chance to learn it.
                // Base expected time to learn is 1000*(difficulty^4)/skill/int moves.
                // This means time to learn is greatly decreased with higher skill level,
                // but also keeps going up as difficulty goes up.
                // Worst case is lvl 10, which will typically take
                // 10^4/10 (1,000) minutes, or about 16 hours of crafting it to learn.
                int difficulty = making.difficulty;
                ///\EFFECT_INT increases chance to learn recipe when crafting from a book
                const double learning_speed =
                    std::max( get_skill_level( making.skill_used ), 1.0f ) *
                    std::max( get_int(), 1 );
                const double time_to_learn = 1000 * 8 * std::pow( difficulty, 4 ) / learning_speed;
                const crafting_cost_context ctx{ book_bonuses_nearby(), {} };
                if( x_in_y( making.time_to_craft_moves( *this, ctx ), time_to_learn ) ) {
                    learn_recipe( &making );
                    if( is_avatar() ) {
                        add_msg( m_good, _( "You memorized the recipe for %s!" ),
                                 making.result_name() );
                    } else {
                        add_msg_if_player_sees( pos_bub(), m_good, _( "%1s memorized the recipe for %2s!" ),
                                                get_name(), making.result_name() );
                    }
                }
            }
        }

        if( making.has_byproducts() ) {
            completion.pending = making.create_byproducts( batch_size );
            prepare_craft_results( *this, completion.pending, relative_rot, should_heat, rot_mitigation );
        }
        completion.allow_wield = false;
        completion.stage = craft_completion_stage::byproducts;
    }
    if( !completion.pending.empty() ) {
        const bool placed = deliver( completion.pending, false );
        if( !actor_lifetime || !craft_lifetime || !placed || !completion.pending.empty() ) {
            return false;
        }
    }
    completion.stage = craft_completion_stage::done;

    recoil = MAX_RECOIL;

    inv->restack( *this );
    // Positive morale bonuses only happen on completion, to avoid the player repeatedly re-crafting to spam morale
    making.apply_positive_morale_mods( *this );

    for( const effect_on_condition_id &eoc : making.result_eocs ) {
        dialogue d( get_talker_for( *this ), nullptr );
        for( int i = 0; i < batch_size; i++ ) {
            eoc->activate_activation_only( d, "a recipe", "crafting", "recipe" );
            if( !actor_lifetime || !craft_lifetime ) {
                return false;
            }
        }
    }
    cata::lua_platform::invoke_recipe_completion_handler(
        making.ident().str(), making.lua_platform_mod,
        making.lua_platform_result_handler, *this, batch_size );
    return true;
}
