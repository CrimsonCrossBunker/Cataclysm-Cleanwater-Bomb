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
#include "activity_liquid_handling.h"
#include "cached_options.h"
#include "calendar.h"
#include "cata_assert.h"
#include "cata_utility.h"
#include "mp_client_conn.h"
#include "character_action_guard.h"
#include "character_attire.h"
#include "character_id.h"
#include "color.h"
#include "coordinates.h"
#include "craft_command.h"
#include "craft_reservation.h"
#include "craft_reservation_search.h"
#include "crafting_enums.h"
#include "creature.h"
#include "debug.h"
#include "disassembly.h"
#include "dialogue.h"
#include "enum_traits.h"
#include "enums.h"
#include "faction.h"
#include "finite_water.h"
#include "flag.h"
#include "flat_set.h" // IWYU pragma: keep
#include "game_constants.h"
#include "game_inventory.h"
#include "handle_liquid.h"
#include "iexamine.h"
#include "inventory.h"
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
#include "map_iterator.h"
#include "map_selector.h"
#include "mapdata.h"
#include "messages.h"
#include "mutation.h"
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
#include "uistate.h"
#include "units.h"
#include "value_ptr.h"
#include "veh_type.h"
#include "vehicle_selector.h"
#include "visitable.h"
#include "vitamin.h"
#include "vpart_position.h"
#include "weather.h"
#ifdef MP_ENABLED
    #include "mp_gamestate.h"
#endif

#include "domains/crafting/crafting_internal.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_items_ops.h"

static const itype_id itype_disassembly( "disassembly" );
static const itype_id itype_plut_cell( "plut_cell" );
static const std::string flag_FULL_MAGAZINE( "FULL_MAGAZINE" );

using ccb::internal::crafting_split::deliver_immediate_disassembly_liquids;
using ccb::internal::crafting_split::disassembly_extra;
using ccb::internal::crafting_split::place_disassembly_result;
using ccb::internal::crafting_split::strip_disassembly_contents;

void ccb::domains::character::complete_disassemble( Character &char_self,  item_location target )
{
    if( !target || target->typeId() != itype_disassembly ) {
        return;
    }
    const recipe &rec = ccb::domains::items::get_making( *(target) );
    if( rec ) {
        ccb::domains::character::complete_disassemble( char_self,  target, rec );
    }
}

std::vector < item_location > ccb::domains::character::complete_disassemble( Character &char_self,  item_location &target,
        const recipe &dis,
        const std::vector < comp_selection < tool_comp>> *selected_tools )
{
    map &here = get_map();
    if( !target || target->typeId() != itype_disassembly || !accessible_disassembly( char_self, target ) ) {
        return {};
    }
    const character_action_guard lifetime( char_self );
    const auto context = here.get_context_reference();
    const auto generation = char_self.mind().activity.identity_generation();
    const auto origin = char_self.pos_abs();
    const auto continuing = [&]() {
        return lifetime && context && char_self.mind().activity.identity_generation() == generation && char_self.pos_abs() == origin;
    };
    // Workpieces never stack, even with an unchanged copy. Compare their saved
    // state instead, including the recipe, progress and original components.
    const std::string original_workpiece = ::serialize( *target );
    const item_source source = capture_item_source( char_self, target );
    const int quantity = ccb::domains::items::get_making_batch_size( *(target) );
    if( quantity <= 0 ) {
        return {};
    }

    // Get the proper recipe - the one for disassembly, not assembly
    const requirement_data dis_requirements = dis.disassembly_requirements();
    std::vector < comp_selection < tool_comp>> tools;
    if( selected_tools ) {
        tools = *selected_tools;
        const requirement_data tools_only( dis_requirements.get_tools(), dis_requirements.get_qualities(), {} );
        std::vector < comp_selection < item_comp>> no_materials;
        if( !target || !accessible_disassembly( char_self, target ) ||
            !validate_requirement_selection( char_self, tools_only, no_materials, tools ) ) {
            return {};
        }
    }
    if( !selected_tools ) {
        temp_crafting_inventory nearby;
        nearby.form_from_map( char_self.pos_bub(), pickup_range, (&char_self) );
        for( const auto &group : dis_requirements.get_tools() ) {
            const auto choice = ccb::domains::character::select_tool_component( char_self,  group, 1, nearby, true, true, char_self.capabilities().requires_prompts );
            if( choice.use_from == usage_from::cancel ) {
                return {};
            }
            tools.push_back( choice );
        }
    }
    const tripoint_bub_ms loc = target.pos_bub( here );

    // Get the item to disassemble, and make a copy to keep its data (damage/components)
    // after the original has been removed.
    item org_item = target.get_item()->components.only_item();
    item dis_item = org_item;

    // add the components to the map

    // If the components aren't empty, we want items exactly identical to them
    // Even if the best-fit recipe does not involve those items
    item_components components = dis_item.components;

    // If the components are empty, item is the default kind and made of default components
    if( components.empty() ) {
        for( const auto &altercomps : dis_requirements.get_components() ) {
            const item_comp &comp = altercomps.front();
            int compcount = comp.count;
            item newit( comp.type, calendar::turn );
            if( dis_item.count_by_charges() ) {
                const int64_t total = static_cast < int64_t >( compcount ) * quantity;
                if( total < 0 || total > INT_MAX ) {
                    return {};
                }
                compcount = static_cast < int >( total );
            }
            ccb::domains::items::compress_charges_or_liquid( newit,  compcount );

            // If the recipe has a `FULL_MAGAZINE` flag, spawn any magazines full of ammo
            if( newit.is_magazine() && dis.has_flag( flag_FULL_MAGAZINE ) ) {
                if( const std::optional < ammotype > at = ccb::domains::items::ammotype_of( newit.ammo_default() ) ) {
                    newit.ammo_set( newit.ammo_default(), ccb::domains::items::ammo_capacity( newit,  *at ) );
                }
            }

            for( ; compcount > 0; compcount-- ) {
                components.add( newit );
            }
        }
    }

    // Player skills should determine how many components are returned
    int skill_dice = 2 + round( char_self.get_skill_level( dis.skill_used ) * 4 );

    // Sides on dice is 16 plus your current intelligence
    ///\EFFECT_INT increases success rate for disassembling items
    int skill_sides = 16 + char_self.get_int();

    int diff_dice = dis.difficulty;
    int diff_sides = 24; // 16 + 8 (default intelligence)

    // Item damage_level (0-4) reduces chance of success (0.8^lvl =~ 100%, 80%, 64%, 51%, 41%)
    const float component_success_chance = std::pow( 0.8, dis_item.damage_level() );

    // Recovered component items to be dropped
    std::list < item > drop_items;

    // Recovered and destroyed item types and count of each
    std::map < itype_id, int > recover_tally;
    std::map < itype_id, int > destroy_tally;

    // Roll skill and damage checks for successful recovery of each component
    for( const item_components::type_vector_pair &tvp : components ) {
        for( const item &newit : tvp.second ) {
            if( newit.has_flag( flag_UNRECOVERABLE ) ) {
                continue;
            }
            // Use item type to index recover/destroy tallies
            const itype_id it_type_id = newit.typeId();
            // Charge-counted resources represent many independent components
            // in one item stack.  Roll recovery for every unit so converting a
            // resource to charges does not turn partial recovery into all-or-none.
            int recovered_count = 0;
            const int component_count = newit.count();
            for( int unit = 0; unit < component_count; ++unit ) {
                const bool comp_success = dis.difficulty == 0 ||
                                          dice( skill_dice, skill_sides ) > dice( diff_dice, diff_sides );
                const bool dmg_success = component_success_chance > rng_float( 0, 1 );
                if( comp_success && dmg_success ) {
                    recovered_count++;
                }
            }
            const int destroyed_count = component_count - recovered_count;

            if( destroyed_count > 0 ) {
                destroy_tally[it_type_id] += destroyed_count;
            }
            if( recovered_count == 0 ) {
                continue;
            }
            recover_tally[it_type_id] += recovered_count;

            // Use item from components list, or (if not contained)
            // use newit, the default constructed.
            item act_item = newit;

            if( ccb::domains::items::has_temperature( act_item ) ) {
                ccb::domains::items::set_item_temperature( act_item,  get_weather().get_temperature( loc ) );
            }

            // Refitted clothing disassembles into refitted components (when applicable)
            if( dis_item.has_flag( flag_FIT ) && act_item.has_flag( flag_VARSIZE ) ) {
                act_item.set_flag( flag_FIT );
            }

            // Filthy items yield filthy components
            if( dis_item.is_filthy() ) {
                act_item.set_flag( flag_FILTHY );
            }

            ccb::domains::items::set_relative_rot( act_item,  ccb::domains::items::get_relative_rot( dis_item ) );
            act_item.set_owner( char_self );

            ret_val < item > removed = dis_item.components.remove( newit.typeId() );
            if( removed.success() ) {
                act_item = removed.value();
            }
            if( act_item.count_by_charges() ) {
                act_item.charges = recovered_count;
            }

            drop_items.push_back( std::move( act_item ) );
        }
    }

    if( !continuing() || !target || resolve_item_source( char_self, here, source ) != target ||
        ::serialize( *target ) != original_workpiece ) {
        return {};
    }
    std::vector < item_location > solids;
    std::vector < item_location > liquids;
    for( item &value : drop_items ) {
        const bool liquid = value.made_of( phase_id::LIQUID );
        item &stored = ccb::domains::maps::add_item_unprocessed( here,  loc, std::move( value ), liquid );
        if( !stored.is_null() ) {
            ( liquid ? liquids : solids ).emplace_back( map_cursor( loc ), &stored );
        }
    }
    // All native yield rolls are committed once. Unwield/training/drop callbacks
    // cannot expose an unconsumed workpiece alongside delivered components.
    target.remove_item();
    if( !lifetime || !context ) {
        return liquids;
    }
    for( const auto &tool : tools ) {
        ccb::domains::character::consume_tools( char_self,  here, tool, 1, here.get_bub( origin ), pickup_range );
        if( !lifetime || !context ) {
            return liquids;
        }
    }
    // The dice above use the pre-training skill, as in the native algorithm.
    // Training is a consequence of the settled work, even if unwielding replaced
    // its activity. Further destination handling stops on that replacement.
    if( dis.skill_used ) {
        char_self.practice( dis.skill_used, dis.difficulty * 2, dis.difficulty );
        if( !lifetime || !context ) {
            return liquids;
        }
    }
    if( !continuing() ) {
        return liquids;
    }
    if( char_self.capabilities().requires_prompts ) {
        add_msg( _( "You disassemble the %s into its components." ), dis_item.tname() );
    } else {
        add_msg_if_player_sees( char_self, _( "%1s disassembles the %2s into its components." ),
                                char_self.disp_name( false, true ), dis_item.tname() );
    }

    // Log how many of each component failed to be recovered
    for( std::pair < itype_id, int > destroyed : destroy_tally ) {
        // Get name of item, pluralized for its quantity
        const std::string it_name = item( destroyed.first ).type_name( destroyed.second );
        if( char_self.capabilities().requires_prompts ) {
            //~ %1$d: quantity destroyed, %2$s: pluralized name of destroyed item
            add_msg( m_bad, _( "You fail to recover %1$d %2$s." ), destroyed.second, it_name );
        } else {
            //~ %1$s: NPC name, %2$d: quantity destroyed, %2$s: pluralized name of destroyed item
            add_msg_if_player_sees( char_self, m_bad, _( "%1$s fails to recover %2$d %3$s." ),
                                    char_self.disp_name( false, true ), destroyed.second, it_name );
        }
    }

    // Log how many of each component were recovered successfully
    for( std::pair < itype_id, int > recovered : recover_tally ) {
        // Get name of item, pluralized for its quantity
        const std::string it_name = item( recovered.first ).type_name( recovered.second );
        // Recovery successful; inform player
        if( char_self.capabilities().requires_prompts ) {
            //~ %1$d: quantity recovered, %2$s: pluralized name of recovered item
            add_msg( m_good, _( "You recover %1$d %2$s." ), recovered.second, it_name );
        } else {
            //~ %1$s: NPC name, %2$d: quantity recovered, %2$s: pluralized name of recovered item
            add_msg_if_player_sees( char_self, m_good, _( "%1$s recovers %2$d %3$s." ),
                                    char_self.disp_name( false, true ), recovered.second, it_name );
        }
    }

    for( const item_location &result : solids ) {
        if( !continuing() ) {
            return liquids;
        }
        place_disassembly_result( char_self, here, result, loc );
    }
    if( !continuing() ) {
        return liquids;
    }

    if( !dis.learn_by_disassembly.empty() && !char_self.knows_recipe( &dis ) ) {
        if( ccb::domains::character::can_decomp_learn( char_self,  dis ) ) {
            // TODO: make this depend on intelligence
            if( one_in( 4 ) ) {
                // TODO: change to forward an id or a reference
                char_self.learn_recipe( &dis.ident().obj() );
                if( !continuing() ) {
                    return liquids;
                }
                char_self.add_msg_if_player( m_good, _( "You learned a recipe for %s from disassembling it!" ),
                                   dis_item.tname() );
            } else {
                char_self.add_msg_if_player( m_info,
                                   _( "You might be able to learn a recipe for %s if you disassemble another." ),
                                   dis_item.tname() );
            }
        } else {
            char_self.add_msg_if_player( m_info, _( "If you had better skills, you might learn a recipe next time." ) );
        }
    }
    if( !selected_tools && continuing() ) {
        deliver_immediate_disassembly_liquids( char_self, liquids );
    }
    return liquids;
}

void remove_ammo( std::list < item > &dis_items, Character &p )
{
    for( item &dis_item : dis_items ) {
        remove_ammo( dis_item, p );
    }
}

void drop_or_handle( const item &newit, Character &p )
{
    item tmp( newit );
    if( newit.made_of( phase_id::LIQUID ) ) {
        liquid_handler::handle_all_or_npc_liquid( p, tmp, pickup_range );
    } else {
        p.i_add_or_drop( tmp );
    }
}

void remove_ammo( item &dis_item, Character &p )
{
    dis_item.remove_items_with( [&p]( const item & it ) {
        if( ccb::domains::items::is_irremovable( it ) || !( it.is_gunmod() || ccb::domains::items::is_toolmod( it ) || ( it.is_magazine() &&
                !it.is_tool() ) ) ) {
            return false;
        }
        drop_or_handle( it, p );
        return true;
    } );

    if( dis_item.has_flag( flag_NO_UNLOAD ) ) {
        return;
    }
    if( dis_item.is_gun() && !dis_item.ammo_current().is_null() ) {
        item ammodrop( dis_item.ammo_current(), calendar::turn );
        ammodrop.charges = dis_item.charges;
        drop_or_handle( ammodrop, p );
        dis_item.charges = 0;
    }
    if( dis_item.is_tool() && dis_item.charges > 0 && !dis_item.ammo_current().is_null() ) {
        item ammodrop( dis_item.ammo_current(), calendar::turn );
        ammodrop.charges = dis_item.charges;
        if( dis_item.ammo_current() == itype_plut_cell ) {
            ammodrop.charges /= PLUTONIUM_CHARGES;
        }
        drop_or_handle( ammodrop, p );
        dis_item.charges = 0;
    }
}
