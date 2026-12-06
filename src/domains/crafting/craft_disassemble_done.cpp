#include "domains/crafting/crafting.h"

#include "domains/items/item_wakeup.h"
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

#include "activities/activity_actor_definitions.h"
#include "activities/activity_liquid_handling.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_id.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_command.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/crafting/craft_reservation_search.h"
#include "domains/crafting/crafting_enums.h"
#include "domains/creatures/creature.h"
#include "domains/systems/debug.h"
#include "domains/crafting/disassembly.h"
#include "domains/dialogue/dialogue.h"
#include "domains/systems/enum_traits.h"
#include "domains/systems/enums.h"
#include "domains/npc/faction.h"
#include "domains/map/finite_water.h"
#include "domains/items/flag.h"
#include "domains/systems/flat_set.h" // IWYU pragma: keep
#include "domains/systems/game_constants.h"
#include "domains/items/game_inventory.h"
#include "domains/items/handle_liquid.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/inventory.h"
#include "domains/items/item_components.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_location.h"
#include "domains/items/item_uid.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/map/line.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/systems/magic_type.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/character/mutation.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe.h"
#include "domains/systems/safe_reference.h"
#include "domains/items/item_unload.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/character/skill.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/items/visitable.h"
#include "domains/character/vitamin.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "sim/world/world_runtime.h"

#include "domains/crafting/crafting_internal.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_items_ops.h"
#include "sim/items/inventory_transaction.h"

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

namespace
{

struct disassembly_roll_output {
    std::list<item> drop_items;
    std::map<itype_id, int> recover_tally;
    std::map<itype_id, int> destroy_tally;
};

bool populate_default_disassembly_components(
    const recipe &dis, const requirement_data &dis_requirements,
    const item &dis_item, const int quantity, item_components &components,
    const time_point &now, const ccb::sim::WorldRuntime *const world )
{
    if( !components.empty() ) {
        return true;
    }
    for( const auto &altercomps : dis_requirements.get_components() ) {
        const item_comp &comp = altercomps.front();
        int compcount = comp.count;
        item newit( comp.type, now );
        if( dis_item.count_by_charges() ) {
            const int64_t total = static_cast<int64_t>( compcount ) * quantity;
            if( total < 0 || total > INT_MAX ) {
                return false;
            }
            compcount = static_cast<int>( total );
        }
        ccb::domains::items::compress_charges_or_liquid( newit, compcount );
        if( newit.is_magazine() && dis.has_flag( flag_FULL_MAGAZINE ) ) {
            if( const std::optional<ammotype> at = ccb::domains::items::ammotype_of( newit.ammo_default() ) ) {
                newit.ammo_set( newit.ammo_default(),
                                ccb::domains::items::ammo_capacity( newit, *at, false, world ) );
            }
        }
        for( ; compcount > 0; compcount-- ) {
            components.add( newit );
        }
    }
    return true;
}

disassembly_roll_output roll_disassembly_recovery(
    Character &char_self, const recipe &dis, item &dis_item,
    const item_components &components, const tripoint_bub_ms &loc )
{
    disassembly_roll_output out;
    const int skill_dice = 2 + round( char_self.get_skill_level( dis.skill_used ) * 4 );
    const int skill_sides = 16 + char_self.get_int();
    const int diff_dice = dis.difficulty;
    const int diff_sides = 24;
    const float component_success_chance = std::pow( 0.8, dis_item.damage_level() );

    for( const item_components::type_vector_pair &tvp : components ) {
        for( const item &newit : tvp.second ) {
            if( newit.has_flag( flag_UNRECOVERABLE ) ) {
                continue;
            }
            const itype_id it_type_id = newit.typeId();
            int recovered_count = 0;
            const int component_count = newit.count();
            for( int unit = 0; unit < component_count; ++unit ) {
                const bool comp_success = dis.difficulty == 0 ||
                                          dice( char_self.world(),  skill_dice, skill_sides ) > dice( char_self.world(),  diff_dice,
                                                  diff_sides );
                const bool dmg_success = component_success_chance > rng_float( char_self.world(),  0, 1 );
                if( comp_success && dmg_success ) {
                    recovered_count++;
                }
            }
            const int destroyed_count = component_count - recovered_count;
            if( destroyed_count > 0 ) {
                out.destroy_tally[it_type_id] += destroyed_count;
            }
            if( recovered_count == 0 ) {
                continue;
            }
            out.recover_tally[it_type_id] += recovered_count;

            item act_item = newit;
            if( ccb::domains::items::has_temperature( act_item ) && char_self.world() != nullptr &&
                char_self.world()->weather() != nullptr ) {
                ccb::domains::items::set_item_temperature( act_item,
                        char_self.world()->weather()->get_temperature( loc ) );
            }
            if( dis_item.has_flag( flag_FIT ) && act_item.has_flag( flag_VARSIZE ) ) {
                act_item.set_flag( flag_FIT );
            }
            if( dis_item.is_filthy() ) {
                act_item.set_flag( flag_FILTHY );
            }
            ccb::domains::items::set_relative_rot( act_item, ccb::domains::items::get_relative_rot( dis_item ),
                                                   calendar::now( char_self.world() ) );
            act_item.set_owner( char_self );
            if( ret_val<item> removed = dis_item.components.remove( newit.typeId() ); removed.success() ) {
                act_item = removed.value();
            }
            if( act_item.count_by_charges() ) {
                act_item.charges = recovered_count;
            }
            out.drop_items.push_back( std::move( act_item ) );
        }
    }
    return out;
}

void report_disassembly_outcome(
    Character &char_self, const item &dis_item,
    const disassembly_roll_output &rolled )
{
    if( char_self.world() != nullptr && &char_self == &char_self.world()->player() ) {
        ccb::sim::messages::push( char_self.world(),  _( "You disassemble the %s into its components." ),
                                  dis_item.tname() );
    } else {
        add_msg_if_player_sees( char_self, _( "%1s disassembles the %2s into its components." ),
                                char_self.disp_name( false, true ), dis_item.tname() );
    }
    for( const std::pair<const itype_id, int> &destroyed : rolled.destroy_tally ) {
        const std::string it_name = item( destroyed.first ).type_name( destroyed.second );
        if( char_self.world() != nullptr && &char_self == &char_self.world()->player() ) {
            ccb::sim::messages::push( char_self.world(),  m_bad, _( "You fail to recover %1$d %2$s." ),
                                      destroyed.second, it_name );
        } else {
            add_msg_if_player_sees( char_self, m_bad, _( "%1$s fails to recover %2$d %3$s." ),
                                    char_self.disp_name( false, true ), destroyed.second, it_name );
        }
    }
    for( const std::pair<const itype_id, int> &recovered : rolled.recover_tally ) {
        const std::string it_name = item( recovered.first ).type_name( recovered.second );
        if( char_self.world() != nullptr && &char_self == &char_self.world()->player() ) {
            ccb::sim::messages::push( char_self.world(),  m_good, _( "You recover %1$d %2$s." ),
                                      recovered.second, it_name );
        } else {
            add_msg_if_player_sees( char_self, m_good, _( "%1$s recovers %2$d %3$s." ),
                                    char_self.disp_name( false, true ), recovered.second, it_name );
        }
    }
}

} // namespace

std::vector<item_location> ccb::domains::character::complete_disassemble(
    Character &char_self, item_location &target, const recipe &dis,
    const std::vector<comp_selection<tool_comp>> *selected_tools )
{
    if( char_self.world() == nullptr || char_self.world()->active_map_context() == nullptr ) {
        return {};
    }
    map &here = char_self.world()->current_map();
    if( !target || target->typeId() != itype_disassembly || !accessible_disassembly( char_self, target ) ) {
        return {};
    }
    const character_action_guard lifetime( char_self );
    const auto context = here.get_context_reference();
    const auto generation = char_self.mind().activity.identity_generation();
    const auto origin = char_self.pos_abs();
    const auto continuing = [&]() {
        return lifetime && context && char_self.mind().activity.identity_generation() == generation &&
               char_self.pos_abs() == origin;
    };
    const std::string original_workpiece = ::serialize( *target );
    const item_source source = capture_item_source( char_self, target );
    const int quantity = ccb::domains::items::get_making_batch_size( *target );
    if( quantity <= 0 ) {
        return {};
    }

    const requirement_data dis_requirements = dis.disassembly_requirements();
    std::vector<comp_selection<tool_comp>> tools;
    if( selected_tools ) {
        tools = *selected_tools;
        const requirement_data tools_only( dis_requirements.get_tools(), dis_requirements.get_qualities(), {} );
        std::vector<comp_selection<item_comp>> no_materials;
        if( !target || !accessible_disassembly( char_self, target ) ||
            !validate_requirement_selection( char_self, tools_only, no_materials, tools ) ) {
            return {};
        }
    } else {
        temp_crafting_inventory nearby;
        nearby.form_from_map( char_self.pos_bub(), pickup_range, &char_self );
        for( const auto &group : dis_requirements.get_tools() ) {
            const auto choice = ccb::domains::character::select_tool_component(
                                    char_self, group, 1, nearby, true, true,
                                    char_self.world() != nullptr && &char_self == &char_self.world()->player() );
            if( choice.use_from == usage_from::cancel ) {
                return {};
            }
            tools.push_back( choice );
        }
    }

    const tripoint_bub_ms loc = target.pos_bub( here );
    item dis_item = target.get_item()->components.only_item();
    item_components components = dis_item.components;
    const time_point now = calendar::now( char_self.world() );
    if( !populate_default_disassembly_components( dis, dis_requirements, dis_item, quantity,
            components, now, char_self.world() ) ) {
        return {};
    }

    disassembly_roll_output rolled = roll_disassembly_recovery( char_self, dis, dis_item, components, loc );
    std::vector<item_location> solids;
    std::vector<item_location> liquids;

    ccb::sim::items::InventoryTransaction tx;
    tx.add_precheck( "workpiece_unchanged", [&]() {
        return continuing() && target && resolve_item_source( char_self, here, source ) == target &&
               ::serialize( *target ) == original_workpiece;
    } );
    tx.add_commit_step( "commit_disassembly_drops", [&]() {
        for( item &value : rolled.drop_items ) {
            const bool liquid = value.made_of( phase_id::LIQUID );
            item &stored = ccb::domains::maps::add_item_unprocessed( here, loc, std::move( value ), liquid );
            if( !stored.is_null() ) {
                ( liquid ? liquids : solids ).emplace_back( map_cursor( here, loc ), &stored );
            }
        }
        target.remove_item();
        return true;
    }, nullptr );

    if( !tx.commit().ok ) {
        return {};
    }
    if( !lifetime || !context ) {
        return liquids;
    }
    for( const auto &tool : tools ) {
        ccb::domains::character::consume_tools( char_self, here, tool, 1, here.get_bub( origin ), pickup_range );
        if( !lifetime || !context ) {
            return liquids;
        }
    }
    if( dis.skill_used ) {
        char_self.practice( dis.skill_used, dis.difficulty * 2, dis.difficulty );
        if( !lifetime || !context ) {
            return liquids;
        }
    }
    if( !continuing() ) {
        return liquids;
    }

    report_disassembly_outcome( char_self, dis_item, rolled );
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
        if( ccb::domains::character::can_decomp_learn( char_self, dis ) ) {
            if( ccb::sim::random::chance( char_self.world(),  4 ) ) {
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
        item ammodrop( dis_item.ammo_current(), calendar::now( p.world() ) );
        ammodrop.charges = dis_item.charges;
        drop_or_handle( ammodrop, p );
        dis_item.charges = 0;
    }
    if( dis_item.is_tool() && dis_item.charges > 0 && !dis_item.ammo_current().is_null() ) {
        item ammodrop( dis_item.ammo_current(), calendar::now( p.world() ) );
        ammodrop.charges = dis_item.charges;
        if( dis_item.ammo_current() == itype_plut_cell ) {
            ammodrop.charges /= PLUTONIUM_CHARGES;
        }
        drop_or_handle( ammodrop, p );
        dis_item.charges = 0;
    }
}
