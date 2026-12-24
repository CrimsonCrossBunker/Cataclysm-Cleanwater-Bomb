#include "domains/crafting/craft_command.h"

#include "domains/systems/coordinates.h"
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/crafting/crafting.h"
#include "domains/crafting/crafting_enums.h"
#include "domains/systems/debug.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/enum_traits.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/items/item_components.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/itype.h"
#include "domains/systems/messages.h"
#include "protocol/command.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"
#include "core/map_fwd.h"
#include "sim/world/world_session_hooks.h"
#include "domains/systems/output_text.h"
#include "domains/items/pocket_type.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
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

static const itype_id itype_candle( "candle" );

template<typename CompType>
std::string comp_selection<CompType>::nname() const
{
    switch( use_from ) {
        case usage_from::map:
            return item::nname( comp.type, comp.count ) + _( " (nearby)" );
        case usage_from::both:
            return item::nname( comp.type, comp.count ) + _( " (person & nearby)" );
        case usage_from::player:
        // Is the same as the default return;
        case usage_from::none:
        case usage_from::cancel:
        case usage_from::num_usages_from:
            break;
    }

    return item::nname( comp.type, comp.count );
}

namespace io
{

template<>
std::string enum_to_string<usage_from>( usage_from data )
{
    switch( data ) {
        // *INDENT-OFF*
        case usage_from::map: return "map";
        case usage_from::player: return "player";
        case usage_from::both: return "both";
        case usage_from::none: return "none";
        case usage_from::cancel: return "cancel";
        // *INDENT-ON*
        case usage_from::num_usages_from:
            break;
    }
    cata_fatal( "Invalid usage" );
}

} // namespace io

template<typename CompType>
void comp_selection<CompType>::serialize( JsonOut &jsout ) const
{
    jsout.start_object();

    jsout.member( "use_from", io::enum_to_string( use_from ) );
    jsout.member( "type", comp.type );
    jsout.member( "count", comp.count );

    jsout.end_object();
}

template<typename CompType>
void comp_selection<CompType>::deserialize( const JsonObject &data )
{
    std::string use_from_str;
    data.read( "use_from", use_from_str );
    use_from = io::string_to_enum<usage_from>( use_from_str );
    data.read( "type", comp.type );
    data.read( "count", comp.count );
}

template void comp_selection<tool_comp>::serialize( JsonOut &jsout ) const;
template void comp_selection<item_comp>::serialize( JsonOut &jsout ) const;
template void comp_selection<tool_comp>::deserialize( const JsonObject &data );
template void comp_selection<item_comp>::deserialize( const JsonObject &data );

void step_tool_alloc::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "sel", sel );
    jsout.member( "step_count_units", step_count_units );
    jsout.member( "consumed_buckets", consumed_buckets );
    jsout.member( "root_derived", root_derived );
    jsout.end_object();
}

void step_tool_alloc::deserialize( const JsonObject &data )
{
    data.read( "sel", sel );
    data.read( "step_count_units", step_count_units );
    data.read( "consumed_buckets", consumed_buckets );
    data.read( "root_derived", root_derived );
}

void craft_command::execute( const std::optional<tripoint_bub_ms> &new_loc )
{
    loc = new_loc;
    execute();
}

namespace
{

bool resolve_craft_filter_flags( Character &crafter, const recipe *rec, int batch_size,
                                 recipe_filter_flags &flags )
{
    if( !crafter.can_make( rec, batch_size ) ) {
        if( ccb::domains::character::can_start_craft( crafter,  rec, recipe_filter_flags::none,
                batch_size ) ) {
            const ccb::protocol::ChoiceAnswer *const charges_ans = ccb::sim::ChoiceSession::query_active(
                        crafter.world(),
                        ccb::protocol::ChoiceSpec::confirm(
                            "craft_command::insufficient_charges",
                            string_format( _( "You don't have enough charges to complete the %s.\n"
                                              "Start crafting anyway?" ), rec->result_name() ) ) );
            if( !charges_ans || charges_ans->cancelled || !charges_ans->confirmed ) {
                return false;
            }
        } else if( !rec->character_has_required_proficiencies( crafter ) ) {
            ccb::sim::messages::push(
                crafter.world(), m_info, "%s",
                _( "You don't have the required proficiencies to craft this!" ) );
            return false;
        } else {
            debugmsg( "Tried to start craft without sufficient charges" );
            return false;
        }
    }

    flags = recipe_filter_flags::no_rotten;

    if( !ccb::domains::character::can_start_craft( crafter,  rec, flags, batch_size ) ) {
        const ccb::protocol::ChoiceAnswer *const rotten_ans = ccb::sim::ChoiceSession::query_active(
                    crafter.world(),
                    ccb::protocol::ChoiceSpec::confirm(
                        "craft_command::rotten_components",
                        _( "This craft will use rotten components.\n"
                           "Start crafting anyway?" ) ) );
        if( !rotten_ans || rotten_ans->cancelled || !rotten_ans->confirmed ) {
            return false;
        }
        flags = recipe_filter_flags::none;
    }

    flags |= recipe_filter_flags::no_favorite;
    if( !ccb::domains::character::can_start_craft( crafter,  rec, flags, batch_size ) ) {
        const ccb::protocol::ChoiceAnswer *const fav_ans = ccb::sim::ChoiceSession::query_active(
                    crafter.world(),
                    ccb::protocol::ChoiceSpec::confirm(
                        "craft_command::favorite_components",
                        _( "This craft will use favorited components.\n"
                           "Start crafting anyway?" ) ) );
        if( !fav_ans || fav_ans->cancelled || !fav_ans->confirmed ) {
            return false;
        }
        flags = flags & recipe_filter_flags::no_rotten ? recipe_filter_flags::no_rotten :
                recipe_filter_flags::none;
    }
    return true;
}

} // namespace

bool craft_command::select_components( bool only_cache_comps )
{
    if( empty() ) {
        return false;
    }

    bool need_selections = true;
    temp_crafting_inventory map_inv;
    map_inv.form_from_map( crafter->pos_bub(), pickup_range, crafter );

    if( has_cached_selections() ) {
        std::vector<comp_selection<item_comp>> missing_items = check_item_components_missing( map_inv );
        std::vector<comp_selection<tool_comp>> missing_tools = check_tool_components_missing( map_inv );

        if( missing_items.empty() && missing_tools.empty() ) {
            // All items we used previously are still there, so we don't need to do selection.
            need_selections = false;
        } else if( !only_cache_comps && !query_continue( missing_items, missing_tools ) ) {
            return false;
        }
    }

    if( need_selections ) {
        if( !resolve_craft_filter_flags( *crafter, rec, batch_size, flags ) ) {
            return false;
        }

        item_selections.clear();
        const auto filter = rec->get_component_filter( flags );
        const requirement_data *needs = rec->deduped_requirements().select_alternative(
                                            *crafter, filter, batch_size, craft_flags::start_only );
        if( !needs ) {
            return false;
        }

        for( const auto &it : needs->get_components() ) {
            comp_selection<item_comp> is =
                ccb::domains::character::select_item_component( *( crafter ),  it, batch_size, map_inv, true,
                        filter, true, true, rec );
            if( is.use_from == usage_from::cancel ) {
                return false;
            }
            item_selections.push_back( is );
        }

        // Step recipes select their tools per step, so only stepless recipes
        // select from the flattened whole-recipe tool list here; doing both would
        // prompt for the same tools twice.
        tool_selections.clear();
        if( !rec->has_steps() ) {
            for( const auto &it : needs->get_tools() ) {
                comp_selection<tool_comp> ts = ccb::domains::character::select_tool_component( *( crafter ),
                it, batch_size, map_inv, true, true, true, []( int charges ) {
                    return charges / 20 + charges % 20;
                } );
                if( ts.use_from == usage_from::cancel ) {
                    return false;
                }
                tool_selections.push_back( ts );
            }
        }
    }

    if( only_cache_comps ) {
        return true;
    }

    // Only (re)select per-step tools when fresh selection is needed; a cached
    // repeat craft whose tools are all still present reuses the stored
    // allocations rather than reselecting and reprompting.
    if( rec->has_steps() && ( need_selections || step_tool_allocs.size() != rec->steps().size() ) ) {
        bool cancelled = false;
        step_tool_choices.clear();
        step_tool_allocs = select_step_tool_allocs( *crafter, *rec, batch_size, map_inv, cancelled,
                           -1, &step_tool_choices );
        if( cancelled ) {
            step_tool_allocs.clear();
            return false;
        }
    }

    plans.clear();
    ccb::sim::WorldRuntime *const wr = crafter != nullptr ? crafter->world() : nullptr;
    if( rec->has_attention_steps() && wr != nullptr && wr->primary_avatar() != nullptr &&
        crafter == &wr->u() ) {
        std::optional<std::vector<attention_plan>> chosen =
                show_craft_planning_modal( *rec, *crafter, batch_size, /*from_step=*/0, {} );
        if( !chosen ) {
            return false;
        }
        plans = std::move( *chosen );
    }
    return true;
}

bool craft_command::prepare()
{
    return select_components( false );
}

item craft_command::preview_start() const
{
    if( empty() ) {
        return item();
    }
    const restore_on_out_of_scope restore_rng( ccb::sim::random::engine(
                crafter != nullptr ? crafter->world() : nullptr ) );
    const auto components = ccb::domains::character::preview_crafting_components( *( crafter ),
                            item_selections, batch_size,
                            rec->get_component_filter( flags ) );
    const time_point now = calendar::now( crafter != nullptr ? crafter->world() : nullptr );
    return components ? item( rec, batch_size, *components, std::vector<item_comp> {}, false,
                              now ) : item();
}

const char *craft_command::spoilage_warning( const item &preview ) const
{
    if( !ccb::domains::items::goes_bad( preview ) ||
        rec->get_rot_inherit() == rot_inherit_mode::FRESH ) {
        return nullptr;
    }
    const time_duration duration = time_duration::from_moves(
                                       ccb::domains::character::expected_time_to_craft( *( crafter ),  *rec, batch_size ) );
    ccb::sim::WorldRuntime *const wr = crafter != nullptr ? crafter->world() : nullptr;
    if( wr == nullptr || wr->weather() == nullptr ) {
        return nullptr;
    }
    const double rot = ccb::domains::items::get_relative_rot_after( preview,
                       wr->weather()->get_temperature( crafter->pos_bub() ), 1.0f, duration );
    if( rot >= 1.0 ) {
        return _( "The selected ingredients may be rotten before this craft "
                  "finishes.\nStart crafting anyway?" );
    }
    if( ccb::domains::items::get_shelf_life( preview ) - ccb::domains::items::get_shelf_life(
            preview ) * rot <= 3_hours ) {
        return _( "The finished item may only have one to three hour or less of shelf life "
                  "left.\nStart crafting anyway?" );
    }
    return nullptr;
}

namespace
{
bool is_local_choice_player( const Character *const crafter, ccb::sim::WorldRuntime *const wr )
{
    return crafter != nullptr && wr != nullptr && wr->primary_avatar() != nullptr &&
           crafter == &wr->u() && ccb::sim::active_choice_session( wr ) != nullptr;
}
} // namespace

bool craft_command::prepare_start_choices( const bool remote_owned )
{
    placement.reset();
    disposition.reset();
    start_weapon = {};
    allow_nonempty = allow_spoilage = false;
    owned_start = false;
    item preview = preview_start();
    if( preview.is_null() ) {
        return false;
    }
    const auto filter = rec->get_component_filter( flags );
    if( !continue_prompt_liquids( filter, true ) ) {
        if( !continue_prompt_liquids( filter ) ) {
            return false;
        }
        allow_nonempty = true;
    }
    if( const char *warning = spoilage_warning( preview ) ) {
        const ccb::protocol::ChoiceAnswer *const spoilage_ans = ccb::sim::ChoiceSession::query_active(
                    crafter != nullptr ? crafter->world() : nullptr,
                    ccb::protocol::ChoiceSpec::confirm( "craft_command::spoilage", warning ) );
        if( !spoilage_ans || spoilage_ans->cancelled || !spoilage_ans->confirmed ) {
            return false;
        }
        allow_spoilage = true;
    }
    placement = query_craft_placement( *crafter, preview, loc, always_start_on_ground() );
    if( !placement ) {
        return false;
    }
    if( *placement == craft_placement::wield && crafter->has_wield_conflicts( preview ) ) {
        start_weapon = capture_item_source( *crafter, crafter->get_wielded_item() );
        disposition = query_item_disposition( *crafter, crafter->get_wielded_item() );
        if( !disposition ) {
            return false;
        }
    }
    if( !validate_owned_start() ) {
        return false;
    }
    owned_start = remote_owned;
    return true;
}

bool craft_command::prepare_owned_start()
{
    return prepare_start_choices( true );
}

bool craft_command::prepare_local_start()
{
    return prepare_start_choices( false );
}

bool craft_command::validate_owned_start() const
{
    if( !placement || empty() || crafter->is_dead_state() ) {
        return false;
    }
    const item preview = preview_start();
    if( preview.is_null() ||
        !can_place_selected_craft( *crafter, preview, loc, always_start_on_ground(), *placement ) ||
        ( !allow_nonempty && !continue_prompt_liquids( rec->get_component_filter( flags ), true ) ) ||
        ( !allow_spoilage && spoilage_warning( preview ) ) ) {
        return false;
    }
    if( *placement == craft_placement::wield && crafter->has_wield_conflicts( preview ) ) {
        ccb::sim::WorldRuntime *const wr = crafter->world();
        if( wr == nullptr || wr->active_map_context() == nullptr ) {
            return false;
        }
        map &here = wr->current_map();
        const item_location weapon = resolve_item_source( *crafter, here, start_weapon );
        return disposition && weapon && weapon == crafter->get_wielded_item() &&
               ccb::domains::character::can_unwield( *crafter,  *weapon ).success();
    }
    return !disposition;
}

void craft_command::execute( bool only_cache_comps )
{
    ccb::sim::WorldRuntime *const wr = crafter != nullptr ? crafter->world() : nullptr;
    if( crafter && wr != nullptr && wr->mp_hooks() != nullptr &&
        wr->mp_hooks()->is_client_mode( *wr ) &&
        wr->primary_avatar() != nullptr && crafter == &wr->u() ) {
        const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( wr ) );
        if( select_components( only_cache_comps ) && !only_cache_comps && prepare_owned_start() ) {
            wr->mp_hooks()->client_start_craft( *wr, *this );
            record_selection();
        }
        return;
    }
    if( !select_components( only_cache_comps ) || only_cache_comps ) {
        return;
    }
    if( is_local_choice_player( crafter, wr ) && !prepare_local_start() ) {
        return;
    }
    execute_prepared();
}

void craft_command::execute_prepared()
{
    if( placement ) {
        if( !validate_owned_start() ) {
            return;
        }
    }
    ccb::domains::character::start_craft( *( crafter ),  *this, loc, std::move( plans ) );
    record_selection();
}

void craft_command::record_selection()
{
    crafter->inventory_state().last_batch = batch_size;
    crafter->inventory_state().lastrecipe = rec->ident();

    ccb::sim::WorldRuntime *const wr = crafter != nullptr ? crafter->world() : nullptr;
    if( wr == nullptr || wr->primary_avatar() == nullptr || crafter != &wr->u() ) {
        return;
    }

    auto &recent_recipes = ccb::domains::character::world_ui_session( *wr ).recent_recipes;
    const auto iter = std::find( recent_recipes.begin(), recent_recipes.end(),
                                 rec->ident() );
    if( iter != recent_recipes.end() ) {
        recent_recipes.erase( iter );
    }

    recent_recipes.push_back( rec->ident() );

    if( recent_recipes.size() > 20 ) {
        recent_recipes.erase( recent_recipes.begin() );
    }
}

/** Does a string join with ', ' of the components in the passed vector and inserts into 'str' */
template<typename T>
static std::string component_list_string( const std::vector<comp_selection<T>> &components )
{
    return enumerate_as_string( components.begin(), components.end(),
    []( const comp_selection<T> &comp ) {
        return comp.nname();
    } );
}

bool craft_command::query_continue( const std::vector<comp_selection<item_comp>> &missing_items,
                                    const std::vector<comp_selection<tool_comp>> &missing_tools )
{
    std::string ss = _( "Some components used previously are missing.  Continue?" );

    if( !missing_items.empty() ) {
        ss += "\n";
        ss += _( "Item(s): " );
        ss += component_list_string( missing_items );
    }

    if( !missing_tools.empty() ) {
        ss += "\n";
        ss += _( "Tool(s): " );
        ss += component_list_string( missing_tools );
    }

    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                crafter != nullptr ? crafter->world() : nullptr,
                ccb::protocol::ChoiceSpec::confirm( "craft_command::query_continue", ss ) );
    return ans != nullptr && !ans->cancelled && ans->confirmed;
}

bool craft_command::continue_prompt_liquids( const std::function<bool( const item & )> &filter,
        bool no_prompt ) const
{
    std::vector<comp_selection<item_comp>> containers;
    for( const comp_selection<item_comp> &selection : item_selections ) {
        if( item::count_by_charges( selection.comp.type ) && selection.comp.count > 0 ) {
            continue;
        }
        const std::vector<pocket_data> &pockets = selection.comp.type->pockets;
        if( std::any_of( pockets.begin(), pockets.end(), []( const pocket_data & p ) {
        return p.type == pocket_type::CONTAINER && p.watertight;
    } ) ) {
            containers.push_back( selection );
        }
    }
    const std::optional<item_components> preview = ccb::domains::character::preview_crafting_components(
                *( crafter ),
                containers, batch_size, filter );
    if( !preview ) {
        return false;
    }
    size_t container_idx = 0;
    for( const item_components::type_vector_pair &group : *preview ) {
        for( const item &container : group.second ) {
            if( !ccb::domains::items::empty_container( container ) ) {
                if( no_prompt ) {
                    return false;
                }
                const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                            crafter != nullptr ? crafter->world() : nullptr,
                            ccb::protocol::ChoiceSpec::confirm(
                                "craft_command::nonempty_liquid_container#" +
                                std::to_string( container_idx++ ),
                                string_format( _( "%1$s is not empty.  Continue anyway?" ),
                                               container.tname( 1U, true ) ) ) );
                if( !ans || ans->cancelled || !ans->confirmed ) {
                    return false;
                }
            }
        }
    }
    return true;
}

bool craft_command::safe_to_unload_comp( const item &it )
{
    // Candle wax from candles should be consumed with the candle
    if( ( ccb::domains::items::is_container_empty( it ) &&
          !ccb::domains::items::has_chamber_round( it ) &&
          !ccb::domains::items::has_spent_chamber_casing( it ) ) ||
        it.typeId() == itype_candle ) {
        return false;
    }

    // Return true if item contains anything "real"
    const std::function<bool( const item &i )> filter = []( const item & i ) {
        return !i.has_flag( flag_ZERO_WEIGHT ) && !i.has_flag( flag_NO_DROP );
    };
    const bool valid = it.get_contents().has_any_with( filter, pocket_type::CONTAINER ) ||
                       it.get_contents().has_any_with( filter, pocket_type::MAGAZINE ) ||
                       it.get_contents().has_any_with( filter, pocket_type::MAGAZINE_WELL );
    if( valid ) {
        return true;
    }

    // Don't try to unload items that shouldn't be outside their container
    const itype *adata = ccb::domains::items::ammo_data( it );
    itype_id ammo = adata ? adata->get_id() : ccb::domains::items::loaded_ammo( it ).typeId();
    if( ammo.is_null() && it.is_gun() ) {
        ammo = ccb::domains::items::chambered_ammo_id( it );
    }
    if( ammo.is_null() ) {
        return !ccb::domains::items::empty_container( it ) ||
               ccb::domains::items::has_spent_chamber_casing( it );
    } else if( ammo->has_flag( flag_ZERO_WEIGHT ) ||
               ammo->has_flag( flag_NO_DROP ) ) {
        return false;
    }

    return true;
}

namespace ccb::internal::craft_command_split
{
std::vector<std::vector<step_tool_alloc>> allocate_step_tools(
        Character &crafter, const recipe &rec, int batch,
        const std::function<comp_selection<tool_comp>( const std::vector<tool_comp> & ) > &select_group,
        bool &cancelled, int reselect_step )
{
    cancelled = false;
    const std::vector<recipe_step> &steps = rec.steps();
    std::vector<std::vector<step_tool_alloc>> allocs( steps.size() );

    for( size_t i = 0; i < steps.size(); ++i ) {
        // On resume only the current step's own tools are reselected; other
        // steps keep their prior selections (filled in by the caller).
        if( reselect_step >= 0 && static_cast<int>( i ) != reselect_step ) {
            continue;
        }
        for( const std::vector<tool_comp> &group : steps[i].requirements.get_tools() ) {
            comp_selection<tool_comp> ts = select_group( group );
            if( ts.use_from == usage_from::cancel ) {
                cancelled = true;
                return allocs;
            }
            step_tool_alloc alloc;
            alloc.sel = ts;
            alloc.step_count_units = std::max( 0, ts.comp.count ) * std::max( batch, 1 );
            allocs[i].push_back( alloc );
        }
    }

    // Recipe-root tools belong to the whole craft.  Distribute their charges
    // across all timed steps pro-rata by each step's move budget (so per-step
    // time, proficiency, and tool-speed modifiers are reflected); the last
    // weighted step takes the rounding remainder so the shares sum exactly.
    const std::vector<std::vector<tool_comp>> &root_groups = rec.root_requirements().get_tools();
    if( root_groups.empty() ) {
        return allocs;
    }
    const crafting_cost_context ctx = crafting_cost_context::for_recipe( crafter, rec );
    std::vector<int64_t> step_budget( steps.size(), 0 );
    int64_t total_budget = 0;
    int last_weighted = -1;
    for( size_t i = 0; i < steps.size(); ++i ) {
        step_budget[i] = std::max<int64_t>(
                             static_cast<int64_t>( rec.step_budget_moves( crafter, i, batch, ctx ) ), 0 );
        total_budget += step_budget[i];
        if( step_budget[i] > 0 ) {
            last_weighted = static_cast<int>( i );
        }
    }
    if( total_budget <= 0 ) {
        return allocs;
    }
    for( const std::vector<tool_comp> &group : root_groups ) {
        comp_selection<tool_comp> ts = select_group( group );
        if( ts.use_from == usage_from::cancel ) {
            cancelled = true;
            return allocs;
        }
        const int total_units = std::max( 0, ts.comp.count ) * std::max( batch, 1 );
        int assigned = 0;
        for( size_t i = 0; i < steps.size(); ++i ) {
            if( step_budget[i] <= 0 ) {
                continue;
            }
            const int share = static_cast<int>( i ) == last_weighted
                              ? total_units - assigned
                              : static_cast<int>( total_units * step_budget[i] / total_budget );
            assigned += share;
            step_tool_alloc alloc;
            alloc.sel = ts;
            alloc.step_count_units = share;
            alloc.root_derived = true;
            allocs[i].push_back( alloc );
        }
    }
    return allocs;
}
} // namespace ccb::internal::craft_command_split

std::vector<std::vector<step_tool_alloc>> select_step_tool_allocs(
        Character &crafter, const recipe &rec, int batch, temp_crafting_inventory &map_inv,
        bool &cancelled, int reselect_step,
        std::vector<comp_selection<tool_comp>> *choices )
{
    const auto start_charges = []( int charges ) {
        return charges / 20 + charges % 20;
    };

    // Replay a tool group's selection across groups with the same options and
    // counts, so a group shared between steps prompts the crafter only once.
    std::vector<std::pair<std::string, comp_selection<tool_comp>>> replay;
    const auto group_key = []( const std::vector<tool_comp> &group ) -> std::string {
        std::vector<std::string> parts;
        parts.reserve( group.size() );
        for( const tool_comp &tc : group )
        {
            parts.push_back( tc.type.str() + ":" + std::to_string( tc.count ) );
        }
        std::sort( parts.begin(), parts.end() );
        std::string key;
        for( const std::string &p : parts )
        {
            key += p;
            key += ',';
        }
        return key;
    };
    const auto select_group = [&]( const std::vector<tool_comp> &group ) -> comp_selection<tool_comp> {
        const std::string key = group_key( group );
        for( const std::pair<std::string, comp_selection<tool_comp>> &r : replay )
        {
            if( r.first == key ) {
                return r.second;
            }
        }
        comp_selection<tool_comp> ts = ccb::domains::character::select_tool_component( crafter,
                                       group, batch, map_inv, true, true, true, start_charges );
        if( ts.use_from != usage_from::cancel )
        {
            replay.emplace_back( key, ts );
        }
        return ts;
    };

    const auto remember = [&]( const std::vector<tool_comp> &group ) {
        comp_selection<tool_comp> selected = select_group( group );
        if( choices ) {
            choices->push_back( selected );
        }
        return selected;
    };
    return ccb::internal::craft_command_split::allocate_step_tools( crafter, rec, batch, remember,
            cancelled, reselect_step );
}
