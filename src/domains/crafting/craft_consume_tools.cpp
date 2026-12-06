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
#include "domains/items/item_crafting_ops.h"
#include "domains/map/map_items_ops.h"

static const trait_id trait_DEBUG_HS( "DEBUG_HS" );
class basecamp;

using ccb::internal::crafting_split::resolve_step_source;
using ccb::internal::crafting_split::step_buckets_for_fraction;

int ccb::domains::character::craft_character_resource_available( const Character &char_self,  const magic_energy_type resource )
{
    if( char_self.has_trait( trait_DEBUG_HS ) ) {
        return std::numeric_limits < int >::max();
    }
    switch( resource ) {
        case magic_energy_type::mana:
            return char_self.progression().magic->available_mana();
        case magic_energy_type::stamina:
            return char_self.get_stamina();
        default:
            return 0;
    }
}

int ccb::domains::character::craft_vitamin_available( const Character &char_self,  const vitamin_resource_cost &resource )
{
    if( char_self.has_trait( trait_DEBUG_HS ) ) {
        return std::numeric_limits < int >::max();
    }
    const int minimum = resource.safe_level.value_or( resource.vitamin.obj().min() );
    return std::max( 0, char_self.vitamin_get( resource.vitamin ) - minimum );
}

static int craft_resource_debit_for_progress( const item &craft, const std::string_view &var,
        const int base_cost, const int batch, const int target_progress )
{
    const int64_t total_cost = static_cast < int64_t >( base_cost ) * batch;
    const int64_t target_cost = total_cost * target_progress / 10000000;
    const int consumed = static_cast < int >( craft.get_var( var, 0.0 ) );
    return static_cast < int >( std::max < int64_t >( 0, target_cost - consumed ) );
}

bool ccb::domains::character::craft_consume_character_resources( Character &char_self,  item &craft, int target_progress, bool consume )
{
    if( char_self.has_trait( trait_DEBUG_HS ) ) {
        return true;
    }

    const character_resource_costs &resources = ccb::domains::items::get_making( craft ).get_character_resources();
    if( resources.empty() ) {
        return true;
    }

    const int batch = ccb::domains::items::get_making_batch_size( craft );
    target_progress = std::clamp( target_progress, 0, 10000000 );

    const auto process_resource = [&]( const int base_cost, const int available,
                                       const std::string & var,
    const std::string & resource_name, const bool apply, const auto & consume_resource ) {
        if( base_cost == 0 ) {
            return true;
        }

        const int debit = craft_resource_debit_for_progress( craft, var, base_cost, batch,
            target_progress );
        if( !apply ) {
            if( debit <= available ) {
                return true;
            }

            char_self.add_msg_player_or_npc(
                _( "You don't have enough %s to continue crafting." ),
                _( "<npcname> doesn't have enough %s to continue crafting." ),
                resource_name );
            return false;
        }

        if( debit > 0 ) {
            consume_resource( debit );
            const int consumed = static_cast < int >( craft.get_var( var, 0.0 ) );
            craft.set_var( var, consumed + debit );
        }
        return true;
    };

    const auto process_energy_resource = [&]( const int amount, const magic_energy_type resource,
    const char *resource_name, const bool apply, const auto & consume_resource ) {
        return process_resource( amount, ccb::domains::character::craft_character_resource_available( char_self,  resource ),
                                 "craft_resource_" + io::enum_to_string( resource ), resource_name, apply,
                                 consume_resource );
    };

    const auto process_resources = [&]( const bool apply ) {
        if( !process_energy_resource( resources.mana, magic_energy_type::mana, _( "mana" ), apply,
        [&]( const int debit ) {
        char_self.progression().magic->mod_mana( char_self, -debit );
        } ) ) {
            return false;
        }

        if( !process_energy_resource( resources.stamina, magic_energy_type::stamina, _( "stamina" ),
        apply, [&]( const int debit ) {
        char_self.mod_stamina( -debit );
        } ) ) {
            return false;
        }

        for( const vitamin_resource_cost &resource : resources.vitamins ) {
            if( !process_resource( resource.value, ccb::domains::character::craft_vitamin_available( char_self,  resource ),
                                   "craft_vitamin_" + resource.vitamin.str(),
            resource.vitamin.obj().name(), apply, [&]( const int debit ) {
            char_self.vitamin_mod( resource.vitamin, -debit );
            } ) ) {
                return false;
            }
        }

        return true;
    };

    if( !process_resources( false ) ) {
        return false;
    }

    return !consume || process_resources( true );
}

bool ccb::domains::character::craft_consume_step_tools( Character &char_self,  item &craft, const crafting_cost_context *cost_ctx )
{
    if( char_self.has_trait( trait_DEBUG_HS ) ) {
        return true;
    }
    const recipe &rec = ccb::domains::items::get_making( craft );
    // A stepless recipe meters as a single implicit step whose progress is the
    // whole-recipe item_counter.
    const int n_steps = rec.has_steps() ? static_cast < int >( rec.steps().size() ) : 1;
    const int batch = ccb::domains::items::get_making_batch_size( craft );
    const int cur_step = ccb::domains::items::get_current_step( craft );
    const double cur_progress = ccb::domains::items::get_step_progress( craft );
    const bool craft_done = craft.item_counter >= 10000000;
    // for_recipe rebuilds the nearby inventory and rescans qualities, too costly
    // to run every turn in a dense base; lean on the caller's cache when given.
    std::optional < crafting_cost_context > ctx_owned;
    if( cost_ctx == nullptr ) {
        ctx_owned = crafting_cost_context::for_recipe( char_self, rec );
    }
    const crafting_cost_context &ctx = cost_ctx != nullptr ? *cost_ctx : *ctx_owned;

    std::vector < int > targets( n_steps, 0 );
    for( int s = 0; s < n_steps; ++s ) {
        if( !rec.has_steps() ) {
            targets[s] = craft_done ? 20 : step_buckets_for_fraction(
                             static_cast < double >( craft.item_counter ) / 10000000.0 );
        } else if( s > cur_step ) {
            targets[s] = 0;
        } else if( s < cur_step || craft_done ) {
            targets[s] = 20;
        } else {
            const double budget = rec.step_budget_moves( char_self, s, batch, ctx );
            targets[s] = step_buckets_for_fraction( budget > 0.0 ? cur_progress / budget : 1.0 );
        }
    }
    return ccb::domains::character::consume_step_tool_targets( char_self,  craft, targets,
                                      char_self.pos_bub(), pickup_range, /*pin_to_map=*/false );
}

bool ccb::domains::character::craft_consume_passive_step_tools( Character &char_self,  item &craft, time_point now,
        const item_location &loc, bool report_shortfall )
{
    if( char_self.has_trait( trait_DEBUG_HS ) ) {
        return true;
    }
    const recipe &rec = ccb::domains::items::get_making( craft );
    if( !rec.has_steps() ) {
        return true;
    }
    const time_point start = ccb::domains::items::get_passive_started_at( craft );
    if( start == calendar::before_time_starts ) {
        return true;
    }
    // During an env pause ready_at is a polling cursor; the real deadline parks
    // in saved_ready_at.
    time_point ready = ccb::domains::items::get_ready_at( craft );
    if( ccb::domains::items::get_pause_started_at( craft ) != calendar::before_time_starts &&
        ccb::domains::items::get_saved_ready_at( craft ) != calendar::before_time_starts ) {
        ready = ccb::domains::items::get_saved_ready_at( craft );
    }
    const bool step_done = now >= ready;
    double f = 1.0;
    if( ready > start ) {
        f = std::clamp( to_turns < double > ( now - start ) / to_turns < double > ( ready - start ), 0.0,
                        1.0 );
    }

    const int n_steps = static_cast < int >( rec.steps().size() );
    const int cur_step = ccb::domains::items::get_current_step( craft );
    std::vector < int > targets( n_steps, 0 );
    for( int s = 0; s < n_steps; ++s ) {
        if( s > cur_step ) {
            targets[s] = 0;
        } else if( s < cur_step ) {
            targets[s] = 20;
        } else {
            targets[s] = step_done ? 20 : step_buckets_for_fraction( f );
        }
    }
    const step_source_context src = resolve_step_source( char_self.world(), craft, loc );
    return ccb::domains::character::consume_step_tool_targets( char_self,  craft, targets, src.origin, src.radius,
                                      /*pin_to_map=*/src.present_char == nullptr, report_shortfall );
}

void ccb::domains::character::consume_tools( Character &char_self,  const comp_selection < tool_comp > &tool, int batch )
{
    if( char_self.world() == nullptr || char_self.world()->active_map_context() == nullptr ) {
        return;
    }
    map &here = char_self.world()->current_map();
    ccb::domains::character::consume_tools( char_self,  here, tool, batch, char_self.pos_bub(),
                                            pickup_range );
}

/* we use this if we selected the tool earlier */
void ccb::domains::character::consume_tools( Character &char_self,  map &m, const comp_selection < tool_comp > &tool, int batch,
                               const tripoint_bub_ms &origin, int radius, basecamp *bcp )
{
    if( char_self.has_trait( trait_DEBUG_HS ) ) {
        return;
    }

    const itype *tmp = item::find_type( tool.comp.type );
    int quantity = tool.comp.count * batch * tmp->charge_factor();
    if( tool.use_from == usage_from::both ) {
        char_self.use_charges( tool.comp.type, quantity, radius, unreserved_filter );
    } else if( tool.use_from == usage_from::player ) {
        char_self.use_charges( tool.comp.type, quantity, unreserved_filter );
    } else if( tool.use_from == usage_from::map ) {
        m.use_charges( origin, radius, tool.comp.type, quantity, unreserved_filter, bcp );
        // Map::use_charges() does not handle UPS charges.
        if( quantity > 0 ) {
            char_self.use_charges( tool.comp.type, quantity, radius, unreserved_filter );
        }
    }

    // else, usage_from::none (or usage_from::cancel), so we don't use up any tools;
}

void ccb::domains::character::consume_tools( Character &char_self,  map &m, const comp_selection < tool_comp > &tool, int batch,
                               const std::vector < tripoint_bub_ms > &reachable_pts, basecamp *bcp )
{
    if( char_self.has_trait( trait_DEBUG_HS ) ) {
        return;
    }
    const itype *tmp = item::find_type( tool.comp.type );
    int quantity = tool.comp.count * batch * tmp->charge_factor();

    if( tool.use_from == usage_from::player || tool.use_from == usage_from::both ) {
        char_self.use_charges( tool.comp.type, quantity, unreserved_filter );
    }
    if( tool.use_from == usage_from::map || tool.use_from == usage_from::both ) {
        m.use_charges( reachable_pts, tool.comp.type, quantity, unreserved_filter, bcp );
        // Map::use_charges() does not handle UPS charges.
        if( quantity > 0 ) {
            ccb::domains::maps::consume_ups( m,  reachable_pts, units::from_kilojoule( static_cast < std::int64_t >( quantity ) ) );
        }
    }

    // else, usage_from::none (or usage_from::cancel), so we don't use up any tools;
}

/* This call is in-efficient when doing it for multiple items with the same map inventory.
In that case, consider using select_tool_component with 1 pre-created map inventory, and then passing the results
to consume_tools */
void ccb::domains::character::consume_tools( Character &char_self,  const std::vector < tool_comp > &tools, int batch )
{
    temp_crafting_inventory map_inv;
    map_inv.form_from_map( char_self.pos_bub(), pickup_range, (&char_self) );
    ccb::domains::character::consume_tools( char_self,  ccb::domains::character::select_tool_component( char_self,  tools, batch, map_inv ), batch );
}
