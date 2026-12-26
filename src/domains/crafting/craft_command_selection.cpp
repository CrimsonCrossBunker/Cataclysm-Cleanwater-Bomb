#include "domains/crafting/craft_command.h"

#include "domains/systems/coordinates.h"
#include <algorithm>
#include <climits>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <map>
#include <optional>
#include <utility>
#include <vector>

#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/crafting/crafting.h"
#include "domains/crafting/crafting_enums.h"
#include "domains/systems/debug.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/items/item_components.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/itype.h"
#include "sim/world/world_runtime.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/character/world_ui_session.h"
#include "domains/items/visitable.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/crafting/craft_command_internal.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/character.h"
#include "domains/map/map.h"

static const trait_id trait_DEBUG_HS( "DEBUG_HS" );

namespace
{
template<typename Comp>
bool canonical_selection( comp_selection<Comp> &selected, const std::vector<Comp> &options,
                          int batch, bool tool )
{
    const auto found = std::find_if( options.begin(), options.end(), [&]( const Comp & candidate ) {
        return candidate.type == selected.comp.type && candidate.count == selected.comp.count;
    } );
    if( found == options.end() || !found->type.is_valid() ) {
        return false;
    }
    const int64_t count = found->count > 0 ? static_cast<int64_t>( found->count ) * batch :
                          -static_cast<int64_t>( found->count );
    const int64_t factor = tool && found->count > 0 ? found->type->charge_factor() : 1;
    if( count > INT_MAX || factor < 1 || count > INT_MAX / factor ) {
        return false;
    }
    if( tool && found->count <= 0 ) {
        if( selected.use_from != usage_from::none ) {
            return false;
        }
    } else if( selected.use_from != usage_from::map && selected.use_from != usage_from::player &&
               selected.use_from != usage_from::both ) {
        return false;
    }
    // Recoverability and all other component properties come from the recipe.
    selected.comp = *found;
    return true;
}

template<typename Comp>
bool canonical_selections( std::vector<comp_selection<Comp>> &selected,
                           const std::vector<std::vector<Comp>> &groups, int batch, bool tool )
{
    if( selected.size() != groups.size() ) {
        return false;
    }
    for( size_t i = 0; i < groups.size(); ++i ) {
        if( !canonical_selection( selected[i], groups[i], batch, tool ) ) {
            return false;
        }
    }
    return true;
}
bool selected_tools_available( Character &who,
                               const std::vector<comp_selection<tool_comp>> &tools, int batch,
                               bool with_remainder )
{
    if( tools.empty() ) {
        return true;
    }
    temp_crafting_inventory map_inv;
    map_inv.form_from_map( who.pos_bub(), pickup_range, &who );
    return std::all_of( tools.begin(), tools.end(), [&]( const comp_selection<tool_comp> &selected ) {
        const itype_id type = selected.comp.type;
        if( selected.comp.count <= 0 ) {
            return who.has_amount( type, 1 ) || map_inv.has_tools( type, 1 );
        }
        const int full = type->charge_factor() * selected.comp.count * batch;
        const int debit = std::max( full / 20 + ( with_remainder ? full % 20 : 0 ), 1 );
        if( selected.use_from == usage_from::map ) {
            return map_inv.has_charges( type, debit );
        }
        if( selected.use_from == usage_from::player ) {
            return who.crafting_inventory( who.pos_bub(), -1 ).has_charges( type, debit );
        }
        return who.crafting_inventory().has_charges( type, debit );
    } );
}
} // namespace

bool validate_requirement_selection( Character &who, const requirement_data &requirements,
                                     std::vector<comp_selection<item_comp>> &components,
                                     std::vector<comp_selection<tool_comp>> &tools )
{
    return validate_requirement_selection( who, requirements, components, tools,
                                           pickup_range, is_crafting_component );
}

bool validate_requirement_selection( Character &who, const requirement_data &requirements,
                                     std::vector<comp_selection<item_comp>> &components,
                                     std::vector<comp_selection<tool_comp>> &tools, int radius,
                                     const std::function<bool( const item & )> &filter, bool clear_path )
{
    if( !canonical_selections( components, requirements.get_components(), 1, false ) ||
        !canonical_selections( tools, requirements.get_tools(), 1, true ) ||
        !requirements.can_make_with_inventory( &who, who.crafting_inventory( who.pos_bub(), radius,
                clear_path ),
                filter, 1, craft_flags::none, false ) ||
        !ccb::domains::character::preview_crafting_components( who,  components, 1, filter, radius ) ) {
        return false;
    }
    temp_crafting_inventory nearby;
    nearby.form_from_map( who.pos_bub(), radius, &who, clear_path );
    struct charge_budget {
        int64_t map = 0;
        int64_t player = 0;
        int64_t total = 0;
    };
    std::map<itype_id, charge_budget> charges;
    for( const auto &selected : tools ) {
        const itype_id type = selected.comp.type;
        if( selected.comp.count <= 0 ) {
            if( !who.has_amount( type, 1 ) && !nearby.has_tools( type, 1 ) ) {
                return false;
            }
            continue;
        }
        const int64_t cost = static_cast<int64_t>( selected.comp.count ) * type->charge_factor();
        auto &budget = charges[type];
        budget.total += cost;
        if( selected.use_from == usage_from::map ) {
            budget.map += cost;
        } else if( selected.use_from == usage_from::player ) {
            budget.player += cost;
        }
        if( budget.total > INT_MAX ) {
            return false;
        }
    }
    for( const auto &[type, budget] : charges ) {
        if( ( budget.map && !nearby.has_charges( type, budget.map ) ) ||
            ( budget.player &&
              !who.crafting_inventory( who.pos_bub(), -1 ).has_charges( type, budget.player ) ) ||
            !who.crafting_inventory( who.pos_bub(), radius, clear_path ).has_charges( type, budget.total ) ) {
            return false;
        }
    }
    return true;
}

void write_craft_plans( JsonOut &out, const std::vector<attention_plan> &plans )
{
    out.start_array();
    for( const attention_plan &plan : plans ) {
        out.start_object();
        out.member( "choice", static_cast<int>( plan.choice ) );
        out.member( "alarm", plan.alarm_offset );
        out.end_object();
    }
    out.end_array();
}

std::optional<std::vector<attention_plan>> read_craft_plans( const Character &who,
                                        const recipe &rec, int batch, const JsonArray &data, const item *current )
{
    std::vector<attention_plan> plans;
    std::optional<crafting_cost_context> context;
    for( const JsonObject entry : data ) {
        const size_t index = plans.size();
        const int choice = entry.get_int( "choice" );
        if( index >= rec.steps().size() || choice < 0 || choice > 2 ) {
            return std::nullopt;
        }
        attention_plan plan;
        plan.choice = static_cast<step_choice>( choice );
        entry.read( "alarm", plan.alarm_offset, true );
        if( current && static_cast<int>( index ) < ccb::domains::items::get_current_step( *( current ) ) ) {
            const auto &old = ccb::domains::items::get_step_plans( *( current ) );
            const attention_plan previous = index < old.size() ? old[index] : attention_plan{};
            if( plan.choice != previous.choice || plan.alarm_offset != previous.alarm_offset ) {
                return std::nullopt;
            }
        } else if( plan.choice == step_choice::set_timer ) {
            if( rec.steps()[index].attention != step_attention::unattended ||
                !( ccb::domains::character::has_watch( who ) || ccb::domains::character::has_alarm_clock( who ) ) ||
                !plan.alarm_offset ) {
                return std::nullopt;
            }
            const bool inflight = current &&
                                  static_cast<int>( index ) == ccb::domains::items::get_current_step( *( current ) ) &&
                                  ccb::domains::items::get_passive_started_at( *( current ) ) != calendar::before_time_starts;
            if( inflight ) {
                const bool paused = ccb::domains::items::get_saved_ready_at( *( current ) ) !=
                                    calendar::before_time_starts;
                const auto allowed = compute_inflight_alarm_choices( ccb::domains::items::get_passive_started_at( *
                                     ( current ) ),
                                     paused ? ccb::domains::items::get_saved_ready_at( *( current ) ) :
                                     ccb::domains::items::get_ready_at( *( current ) ),
                                     paused ? ccb::domains::items::get_pause_started_at( *( current ) ) : calendar::now( who.world() ) );
                if( plan.alarm_offset != allowed.finish_offset &&
                    plan.alarm_offset != allowed.five_before_offset ) {
                    return std::nullopt;
                }
            } else {
                if( !context ) {
                    context = crafting_cost_context::for_recipe( who, rec );
                }
                const auto duration = time_duration::from_moves( rec.step_budget_moves(
                                          who, index, batch, *context, recipe_time_flag::ignore_proficiencies ) );
                if( *plan.alarm_offset < 0_seconds ||
                    ( *plan.alarm_offset != duration && *plan.alarm_offset != duration - 5_minutes ) ) {
                    return std::nullopt;
                }
            }
        } else if( plan.alarm_offset || ( plan.choice == step_choice::do_something &&
                                          rec.steps()[index].attention != step_attention::unattended ) ) {
            return std::nullopt;
        }
        plans.push_back( plan );
    }
    if( !plans.empty() && plans.size() != rec.steps().size() ) {
        return std::nullopt;
    }
    return plans;
}

void craft_command::serialize_selection( JsonOut &out ) const
{
    out.start_object();
    out.member( "recipe", rec->ident() );
    out.member( "batch", batch_size );
    out.member( "long", longcraft );
    out.member( "flags", static_cast<int>( flags ) );
    if( loc ) {
        ccb::sim::WorldRuntime *const wr = crafter != nullptr ? crafter->world() : nullptr;
        cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
        out.member( "location", wr->current_map().get_abs( *loc ) );
    }
    out.member( "components", item_selections );
    out.member( "tools", tool_selections );
    out.member( "step_tools", step_tool_choices );
    out.member( "plans" );
    write_craft_plans( out, plans );
    if( placement ) {
        out.member( "start" );
        out.start_object();
        out.member( "placement", static_cast<int>( *placement ) );
        out.member( "allow_nonempty", allow_nonempty );
        out.member( "allow_spoilage", allow_spoilage );
        out.member( "weapon", start_weapon );
        if( disposition ) {
            out.member( "disposition" );
            out.start_object();
            out.member( "action", disposition->action );
            out.member( "container", disposition->container );
            out.member( "pocket", disposition->pocket );
            out.end_object();
        }
        out.end_object();
    }
    out.end_object();
}

std::optional<craft_command> craft_command::from_selection( Character &who, const JsonObject &data )
{
    const recipe_id id( data.get_string( "recipe" ) );
    const int batch = data.get_int( "batch" );
    const int filter_flags = data.get_int( "flags" );
    if( !id.is_valid() || batch <= 0 || batch > crafting_batch_input_max ||
        filter_flags < 0 || filter_flags > 3 || !who.has_recipe( &*id ) ||
        !crafting_allowed( who, *id ) ) {
        return std::nullopt;
    }
    std::optional<tripoint_bub_ms> target;
    if( data.has_member( "location" ) ) {
        tripoint_abs_ms absolute;
        data.read( "location", absolute, true );
        ccb::sim::WorldRuntime *const wr = who.world();
        if( wr == nullptr || wr->active_map_context() == nullptr ) {
            return std::nullopt;
        }
        const map &here = wr->current_map();
        if( absolute.z() != who.pos_abs().z() || square_dist( absolute, who.pos_abs() ) > 1 ||
            !here.inbounds( absolute ) ) {
            return std::nullopt;
        }
        target = here.get_bub( absolute );
    }
    craft_command command( &*id, batch, data.get_bool( "long" ), &who, target );
    command.flags = static_cast<recipe_filter_flags>( filter_flags );
    data.read( "components", command.item_selections, true );
    data.read( "tools", command.tool_selections, true );
    data.read( "step_tools", command.step_tool_choices, true );
    bool matched = false;
    for( const requirement_data &alternative : id->deduped_requirements().alternatives() ) {
        auto items = command.item_selections;
        auto tools = command.tool_selections;
        if( canonical_selections( items, alternative.get_components(), batch, false ) &&
            ( id->has_steps() ? tools.empty() :
              canonical_selections( tools, alternative.get_tools(), batch, true ) ) ) {
            command.item_selections = std::move( items );
            command.tool_selections = std::move( tools );
            matched = true;
            break;
        }
    }
    if( !matched || !ccb::domains::character::can_start_craft( who,  &*id, command.flags, batch ) ) {
        return std::nullopt;
    }
    if( id->has_steps() ) {
        size_t index = 0;
        bool cancelled = false;
        const auto select = [&]( const std::vector<tool_comp> &group ) {
            comp_selection<tool_comp> choice;
            choice.use_from = usage_from::cancel;
            if( index < command.step_tool_choices.size() ) {
                choice = command.step_tool_choices[index++];
                if( !canonical_selection( choice, group, batch, true ) ) {
                    choice.use_from = usage_from::cancel;
                }
            }
            return choice;
        };
        command.step_tool_allocs = ccb::internal::craft_command_split::allocate_step_tools( who, *id, batch,
                                   select, cancelled, -1 );
        if( cancelled || index != command.step_tool_choices.size() ) {
            return std::nullopt;
        }
    } else if( !command.step_tool_choices.empty() ) {
        return std::nullopt;
    }
    if( !selected_tools_available( who, command.tool_selections, batch, true ) ||
        !selected_tools_available( who, command.step_tool_choices, batch, true ) ) {
        return std::nullopt;
    }
    auto plans = read_craft_plans( who, *id, batch, data.get_array( "plans" ) );
    if( !plans ) {
        return std::nullopt;
    }
    command.plans = std::move( *plans );
    const auto filter = id->get_component_filter( command.flags );
    if( !ccb::domains::character::preview_crafting_components( who,  command.item_selections, batch,
            filter ) ) {
        return std::nullopt;
    }
    if( data.has_object( "start" ) ) {
        const JsonObject start = data.get_object( "start" );
        const int selected = start.get_int( "placement" );
        if( selected < static_cast<int>( craft_placement::automatic ) ||
            selected > static_cast<int>( craft_placement::drop ) ) {
            return std::nullopt;
        }
        command.placement = static_cast<craft_placement>( selected );
        command.owned_start = true;
        command.allow_nonempty = start.get_bool( "allow_nonempty", false );
        command.allow_spoilage = start.get_bool( "allow_spoilage", false );
        start.read( "weapon", command.start_weapon );
        if( start.has_object( "disposition" ) ) {
            const JsonObject selected = start.get_object( "disposition" );
            command.disposition = item_disposition{ selected.get_string( "action" ),
                                                    selected.get_int64( "container" ), selected.get_int64( "pocket" ) };
        }
        if( !command.validate_owned_start() ) {
            return std::nullopt;
        }
    }
    return command;
}

craft_resume_selection::craft_resume_selection( const item &craft ) :
    recipe( ccb::domains::items::get_making( craft ).ident() ),
    batch( ccb::domains::items::get_making_batch_size( craft ) ),
    progress( craft.item_counter ), step( ccb::domains::items::get_current_step( craft ) ),
    replaces_tools( !ccb::domains::items::has_tools_to_continue( craft ) )
{
}

bool craft_resume_selection::matches( const item &craft ) const
{
    return craft.is_craft() && recipe == ccb::domains::items::get_making( craft ).ident() &&
           batch == ccb::domains::items::get_making_batch_size( craft ) && progress == craft.item_counter &&
           step == ccb::domains::items::get_current_step( craft ) &&
           replaces_tools == !ccb::domains::items::has_tools_to_continue( craft );
}

std::optional<craft_resume_selection> craft_resume_selection::prepare( Character &who, item &craft )
{
    if( !craft.is_craft() ) {
        return std::nullopt;
    }
    craft_resume_selection selected( craft );
    if( !ccb::domains::character::can_continue_craft( who,  craft,
            ccb::domains::items::get_continue_reqs( craft ), &selected ) ) {
        return std::nullopt;
    }
    return selected;
}

std::vector<std::vector<step_tool_alloc>> craft_resume_selection::retain_paid_tools(
        const item &craft, std::vector<std::vector<step_tool_alloc>> fresh )
{
    const auto &prior = ccb::domains::items::get_step_tool_allocs( craft );
    const auto &steps = ccb::domains::items::get_making( craft ).steps();
    if( ccb::domains::items::get_making( craft ).has_steps() && prior.size() == steps.size() ) {
        const int current = std::clamp( ccb::domains::items::get_current_step( craft ), 0,
                                        static_cast<int>( steps.size() ) - 1 );
        for( size_t s = 0; s < fresh.size(); ++s ) {
            if( static_cast<int>( s ) == current ) {
                continue;
            }
            std::vector<step_tool_alloc> merged;
            for( const step_tool_alloc &allocation : prior[s] ) {
                if( !allocation.root_derived ) {
                    merged.push_back( allocation );
                }
            }
            merged.insert( merged.end(), fresh[s].begin(), fresh[s].end() );
            fresh[s] = std::move( merged );
        }
    }
    // Selection is in recipe order. Never charge a previously paid bucket again,
    // even when the chosen tool changed at that position.
    for( size_t s = 0; s < fresh.size() && s < prior.size(); ++s ) {
        for( size_t a = 0; a < fresh[s].size() && a < prior[s].size(); ++a ) {
            fresh[s][a].consumed_buckets = std::max( fresh[s][a].consumed_buckets,
                                           prior[s][a].consumed_buckets );
        }
    }
    return fresh;
}

void craft_resume_selection::serialize( JsonOut &out ) const
{
    out.start_object();
    out.member( "recipe", recipe );
    out.member( "batch", batch );
    out.member( "progress", progress );
    out.member( "step", step );
    out.member( "replace_tools", replaces_tools );
    out.member( "flags", static_cast<int>( flags ) );
    out.member( "components", components );
    out.member( "tools", tools );
    out.end_object();
}

std::optional<craft_resume_selection> craft_resume_selection::from_selection(
    Character &who, item &craft, const JsonObject &data )
{
    if( !craft.is_craft() ) {
        return std::nullopt;
    }
    craft_resume_selection selected( craft );
    data.read( "recipe", selected.recipe, true );
    data.read( "batch", selected.batch, true );
    data.read( "progress", selected.progress, true );
    data.read( "step", selected.step, true );
    data.read( "replace_tools", selected.replaces_tools, true );
    const int filter_flags = data.get_int( "flags" );
    if( !selected.matches( craft ) || selected.batch <= 0 || filter_flags < 0 || filter_flags > 3 ) {
        return std::nullopt;
    }
    selected.flags = static_cast<recipe_filter_flags>( filter_flags );
    data.read( "components", selected.components, true );
    data.read( "tools", selected.tools, true );
    const requirement_data requirements = ccb::domains::items::get_continue_reqs( craft );
    const bool debug_hs = who.has_trait( trait_DEBUG_HS );
    if( !( debug_hs && selected.components.empty() ) &&
        !canonical_selections( selected.components, requirements.get_components(), 1, false ) ) {
        return std::nullopt;
    }
    const ::recipe &rec = ccb::domains::items::get_making( craft );
    if( !rec.character_has_required_proficiencies( who ) ) {
        return std::nullopt;
    }
    if( selected.replaces_tools ) {
        if( debug_hs && selected.tools.empty() ) {
            selected.allocations.clear();
        } else if( rec.has_steps() ) {
            size_t index = 0;
            bool cancelled = false;
            const auto choose = [&]( const std::vector<tool_comp> &group ) {
                comp_selection<tool_comp> choice;
                choice.use_from = usage_from::cancel;
                if( index < selected.tools.size() ) {
                    choice = selected.tools[index++];
                    if( !canonical_selection( choice, group, selected.batch, true ) ) {
                        choice.use_from = usage_from::cancel;
                    }
                }
                return choice;
            };
            const bool prior_full = ccb::domains::items::get_step_tool_allocs( craft ).size() ==
                                    rec.steps().size();
            const int current = std::clamp( selected.step, 0,
                                            static_cast<int>( rec.steps().size() ) - 1 );
            auto fresh = ccb::internal::craft_command_split::allocate_step_tools( who, rec, selected.batch,
                         choose, cancelled,
                         prior_full ? current : -1 );
            if( cancelled || index != selected.tools.size() ) {
                return std::nullopt;
            }
            selected.allocations = retain_paid_tools( craft, std::move( fresh ) );
        } else {
            if( !canonical_selections( selected.tools, rec.simple_requirements().get_tools(),
                                       selected.batch, true ) ) {
                return std::nullopt;
            }
            std::vector<step_tool_alloc> step0;
            for( const auto &choice : selected.tools ) {
                step_tool_alloc allocation;
                allocation.sel = choice;
                allocation.step_count_units = std::max( 0, choice.comp.count ) * selected.batch;
                step0.push_back( allocation );
            }
            selected.allocations = retain_paid_tools( craft, { step0 } );
        }
        if( !( debug_hs && selected.tools.empty() ) &&
            !selected_tools_available( who, selected.tools, selected.batch, rec.has_steps() ) ) {
            return std::nullopt;
        }
    } else if( !selected.tools.empty() ) {
        return std::nullopt;
    }
    const auto base_filter = rec.get_component_filter( selected.flags );
    const auto filter = [&]( const item & component ) {
        return base_filter( component ) &&
               ( ccb::domains::items::is_container_empty( component ) ||
                 !ccb::domains::items::is_watertight_container( component ) );
    };
    if( !selected.components.empty() &&
        !ccb::domains::character::preview_crafting_components( who,  selected.components, 1, filter ) ) {
        return std::nullopt;
    }
    return selected;
}

bool craft_resume_selection::apply( Character &who, item &craft ) const
{
    if( !matches( craft ) ) {
        return false;
    }
    const auto base_filter = ccb::domains::items::get_making( craft ).get_component_filter( flags );
    const auto filter = [&]( const item & component ) {
        return base_filter( component ) &&
               ( ccb::domains::items::is_container_empty( component ) ||
                 !ccb::domains::items::is_watertight_container( component ) );
    };
    auto validated = components;
    if( !components.empty() &&
        ( !canonical_selections( validated,
                                 ccb::domains::items::get_continue_reqs( craft ).get_components(), 1, false ) ||
          !ccb::domains::character::preview_crafting_components( who,  components, 1, filter ) ) ) {
        return false;
    }
    if( replaces_tools && !( who.has_trait( trait_DEBUG_HS ) && tools.empty() ) &&
        !selected_tools_available( who, tools, batch,
                                   ccb::domains::items::get_making( craft ).has_steps() ) ) {
        return false;
    }
    for( const auto &selection : components ) {
        for( item &component : who.consume_items( selection, 1, filter ) ) {
            craft.components.add( component );
        }
    }
    if( replaces_tools ) {
        ccb::domains::items::set_step_tool_allocs( craft,  allocations );
        ccb::domains::items::set_tools_to_continue( craft,  true );
    }
    return true;
}
