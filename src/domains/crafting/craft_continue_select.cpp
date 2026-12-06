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
#include "domains/character/character.h"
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
#include "sim/world/choice_session.h"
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
#include "domains/character/player_control.h"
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
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_pockets_ops.h"

static const trait_id trait_DEBUG_HS( "DEBUG_HS" );

bool ccb::domains::character::can_continue_craft( Character &char_self,  item &craft )
{
    if( !craft.is_craft() ) {
        debugmsg( "complete_craft() called on non-craft '%s.'  Aborting.", craft.tname() );
        return false;
    }

    return ccb::domains::character::can_continue_craft( char_self,  craft, ccb::domains::items::get_continue_reqs( craft ) );
}

struct ccb::domains::character::craft_resume_access {
    static bool select_continue_components(
        Character &char_self, const recipe &rec, const requirement_data &continue_reqs,
        craft_resume_selection *prepared, craft_resume_selection &selection ) {
        auto std_filter = [&rec]( const item & it ) {
            return rec.get_component_filter()( it ) && ( ccb::domains::items::is_container_empty( it ) ||
                    !ccb::domains::items::is_watertight_container( it ) );
        };
        const std::function<bool( const item & )> no_rotten_filter =
            rec.get_component_filter( recipe_filter_flags::no_rotten );
        const std::function<bool( const item & )> no_favorite_filter =
            rec.get_component_filter( recipe_filter_flags::no_favorite );
        bool use_rotten_filter = true;
        bool use_favorite_filter = true;
        const int batch_size = 1;

        if( !continue_reqs.can_make_with_inventory( &char_self, char_self.crafting_inventory(), std_filter, batch_size ) ) {
            if( char_self.world() != nullptr && char_self.world()->controls() != nullptr ?
                char_self.world()->controls()->controlled( char_self ) :
                char_self.has_native_player_control() ) {
                std::string buffer = _( "You don't have the required components to continue crafting!" );
                buffer += "\n" + continue_reqs.list_missing();
                char_self.add_msg_if_player( m_info, "%s", buffer );
            } else {
                char_self.add_msg_if_npc( _( "<npcname> don't have the required components to continue crafting!" ) );
            }
            return false;
        }
        {
            const std::string buffer = _( "Consume the missing components and continue crafting?" ) +
                                       std::string( "\n" ) + continue_reqs.list_all();
            const ccb::protocol::ChoiceAnswer *ans = ccb::sim::ChoiceSession::query_active(
                char_self.world(),
                ccb::protocol::ChoiceSpec::confirm( "crafting::continue_consume_components", buffer ) );
            if( ans == nullptr || !ans->confirmed || ans->cancelled ) {
                return false;
            }
        }
        if( !continue_reqs.can_make_with_inventory( &char_self, char_self.crafting_inventory(),
                no_rotten_filter, batch_size ) ) {
            const ccb::protocol::ChoiceAnswer *ans = ccb::sim::ChoiceSession::query_active(
                char_self.world(),
                ccb::protocol::ChoiceSpec::confirm( "crafting::continue_rotten_components",
                                                    _( "Some components required to continue are rotten.\nContinue crafting anyway?" ) ) );
            if( ans == nullptr || !ans->confirmed || ans->cancelled ) {
                return false;
            }
            use_rotten_filter = false;
        }
        if( !continue_reqs.can_make_with_inventory( &char_self, char_self.crafting_inventory(),
                no_favorite_filter, batch_size ) ) {
            const ccb::protocol::ChoiceAnswer *ans = ccb::sim::ChoiceSession::query_active(
                char_self.world(),
                ccb::protocol::ChoiceSpec::confirm( "crafting::continue_favorite_components",
                                                    _( "Some components required to continue are favorite.\nContinue crafting anyway?" ) ) );
            if( ans == nullptr || !ans->confirmed || ans->cancelled ) {
                return false;
            }
            use_favorite_filter = false;
        }

        temp_crafting_inventory map_inv;
        map_inv.form_from_map( char_self.pos_bub(), pickup_range, &char_self );
        auto filter = [&]( const item & it ) {
            return std_filter( it ) &&
                   ( !use_rotten_filter || no_rotten_filter( it ) ) &&
                   ( !use_favorite_filter || no_favorite_filter( it ) );
        };
        std::vector<comp_selection<item_comp>> item_selections;
        for( const auto &it : continue_reqs.get_components() ) {
            comp_selection<item_comp> is = ccb::domains::character::select_item_component(
                                               char_self, it, batch_size, map_inv, true, filter,
                                               true, false, &rec );
            if( is.use_from == usage_from::cancel ) {
                if( !prepared ) {
                    char_self.cancel_activity();
                }
                if( char_self.world() != nullptr && &char_self == &char_self.world()->player() ) {
                    ccb::sim::messages::push( char_self.world(),  _( "You stop crafting." ) );
                } else {
                    add_msg_if_player_sees( char_self.world(), char_self.pos_bub(), _( "%s stops crafting." ),
                                            char_self.get_name() );
                }
                return false;
            }
            item_selections.push_back( is );
        }
        selection.components = std::move( item_selections );
        if( use_rotten_filter ) {
            selection.flags |= recipe_filter_flags::no_rotten;
        }
        if( use_favorite_filter ) {
            selection.flags |= recipe_filter_flags::no_favorite;
        }
        return true;
    }

    static bool select_continue_tools(
        Character &char_self, item &craft, const recipe &rec,
        craft_resume_selection &selection ) {
        const int batch_size = ccb::domains::items::get_making_batch_size( craft );
        std::vector<std::vector<tool_comp>> tool_reqs;
        if( rec.has_steps() ) {
            const int cur = std::clamp( ccb::domains::items::get_current_step( craft ), 0,
                                        static_cast<int>( rec.steps().size() ) - 1 );
            tool_reqs = rec.steps()[cur].requirements.get_tools();
            const std::vector<std::vector<tool_comp>> &root_tools = rec.root_requirements().get_tools();
            tool_reqs.insert( tool_reqs.end(), root_tools.begin(), root_tools.end() );
        } else {
            tool_reqs = rec.simple_requirements().get_tools();
        }
        std::vector<std::vector<tool_comp>> adjusted_tool_reqs;
        for( const std::vector<tool_comp> &alternatives : tool_reqs ) {
            std::vector<tool_comp> adjusted_alternatives;
            for( const tool_comp &alternative : alternatives ) {
                tool_comp adjusted_alternative = alternative;
                if( adjusted_alternative.count > 0 ) {
                    adjusted_alternative.count *= batch_size;
                    adjusted_alternative.count = std::max( adjusted_alternative.count / 20, 1 );
                }
                adjusted_alternatives.push_back( adjusted_alternative );
            }
            adjusted_tool_reqs.push_back( adjusted_alternatives );
        }
        const requirement_data tool_continue_reqs( adjusted_tool_reqs, {}, {} );
        if( !tool_continue_reqs.can_make_with_inventory( &char_self, char_self.crafting_inventory(), return_true<item> ) ) {
            if( char_self.world() != nullptr && char_self.world()->controls() != nullptr ?
                char_self.world()->controls()->controlled( char_self ) :
                char_self.has_native_player_control() ) {
                std::string buffer = _( "You don't have the necessary tools to continue crafting!" );
                buffer += "\n" + tool_continue_reqs.list_missing();
                char_self.add_msg_if_player( m_info, "%s", buffer );
            } else {
                char_self.add_msg_if_npc( _( "<npcname> doesn't have the necessary tools to continue crafting!" ) );
            }
            return false;
        }
        temp_crafting_inventory map_inv;
        map_inv.form_from_map( char_self.pos_bub(), pickup_range, &char_self );
        if( rec.has_steps() ) {
            const std::vector<std::vector<step_tool_alloc>> &prior = ccb::domains::items::get_step_tool_allocs( craft );
            const int cur = std::clamp( ccb::domains::items::get_current_step( craft ), 0,
                                        static_cast<int>( rec.steps().size() ) - 1 );
            const bool prior_full = prior.size() == rec.steps().size();
            bool cancelled = false;
            std::vector<std::vector<step_tool_alloc>> fresh =
                select_step_tool_allocs( char_self, rec, batch_size, map_inv, cancelled,
                                         prior_full ? cur : -1, &selection.tools );
            if( cancelled ) {
                return false;
            }
            selection.allocations = craft_resume_selection::retain_paid_tools( craft, std::move( fresh ) );
        } else {
            std::vector<comp_selection<tool_comp>> new_tool_selections;
            for( const std::vector<tool_comp> &alternatives : tool_reqs ) {
                comp_selection<tool_comp> sel = ccb::domains::character::select_tool_component(
                                                    char_self, alternatives, batch_size, map_inv, true, true, false,
                []( int charges ) {
                    return charges / 20;
                } );
                if( sel.use_from == usage_from::cancel ) {
                    return false;
                }
                new_tool_selections.push_back( sel );
            }
            std::vector<step_tool_alloc> step0;
            step0.reserve( new_tool_selections.size() );
            for( const comp_selection<tool_comp> &sel : new_tool_selections ) {
                step_tool_alloc alloc;
                alloc.sel = sel;
                alloc.step_count_units = std::max( 0, sel.comp.count ) * std::max( batch_size, 1 );
                step0.push_back( alloc );
            }
            selection.tools = std::move( new_tool_selections );
            selection.allocations = craft_resume_selection::retain_paid_tools( craft, { step0 } );
        }
        selection.replaces_tools = true;
        return true;
    }

    static bool run( Character &char_self, item &craft, const requirement_data &continue_reqs,
                     craft_resume_selection *prepared ) {
        const recipe &rec = ccb::domains::items::get_making( craft );
        if( !rec.character_has_required_proficiencies( char_self ) ) {
            return false;
        }
        craft_resume_selection selection( craft );
        if( !continue_reqs.is_empty() &&
            !select_continue_components( char_self, rec, continue_reqs, prepared, selection ) ) {
            return false;
        }
        if( !ccb::domains::items::has_tools_to_continue( craft ) &&
            !select_continue_tools( char_self, craft, rec, selection ) ) {
            return false;
        }
        if( prepared ) {
            *prepared = std::move( selection );
            return true;
        }
        return selection.apply( char_self, craft );
    }
};

bool ccb::domains::character::can_continue_craft( Character &char_self,  item &craft, const requirement_data &continue_reqs,
                                    craft_resume_selection *prepared )
{
    return craft_resume_access::run( char_self, craft, continue_reqs, prepared );
}
const requirement_data *ccb::domains::character::select_requirements( const Character &char_self, 
    const std::vector < const requirement_data * > &alternatives, int batch,
    const temp_crafting_inventory &inv,
    const std::function < bool( const item & ) > &filter )
{
    cata_assert( !alternatives.empty() );
    if( alternatives.size() == 1 ||
        !( char_self.world() != nullptr && &char_self == &char_self.world()->player() ) ) {
        return alternatives.front();
    }

    const std::string title = _( "Use which selection of components?" );
    std::vector<ccb::protocol::ChoiceOption> options;
    options.reserve( alternatives.size() );
    for( size_t i = 0; i < alternatives.size(); ++i ) {
        const requirement_data *req = alternatives[i];
        std::vector < std::string > component_lines =
            req->get_folded_components_list( (&char_self), 76, c_light_gray, inv, filter, batch, "",
                                             requirement_display_flags::no_unavailable );
        options.push_back( {
            std::to_string( i ), string_join( component_lines, "\n" ), true
        } );
    }
    const ccb::protocol::ChoiceAnswer *ans = ccb::sim::ChoiceSession::query_active(
        char_self.world(),
        ccb::protocol::ChoiceSpec::select_one(
            "crafting::select_requirements", title, std::move( options ) ) );
    if( ans == nullptr || ans->cancelled || !ans->selected_index ||
        *ans->selected_index < 0 ||
        static_cast < size_t>( *ans->selected_index ) >= alternatives.size() ) {
        return nullptr;
    }

    return alternatives[*ans->selected_index];
}

namespace
{

using comp_color_entry = std::pair<item_comp, std::optional<nc_color>>;

struct component_source_buckets {
    std::vector<comp_color_entry> player_has;
    std::vector<comp_color_entry> map_has;
    std::vector<comp_color_entry> mixed;
    std::optional<comp_selection<item_comp>> infinite_override;
};

component_source_buckets classify_item_component_sources(
    Character &char_self, const std::vector<item_comp> &components, int batch,
    temp_crafting_inventory &map_inv, const std::function<bool( const item & )> &filter,
    const bool player_inv )
{
    component_source_buckets out;
    const std::function<bool( const item & )> preferred_component_filter =
    [&char_self, &filter]( const item & it ) {
        return is_preferred_component( it, char_self ) && filter( it );
    };

    for( const item_comp &component : components ) {
        const itype_id type = component.type;
        const int count = ( component.count > 0 ) ? component.count * batch : std::abs( component.count );

        if( item::count_by_charges( type ) && count > 0 ) {
            int map_charges = map_inv.charges_of( type, INT_MAX, preferred_component_filter );
            if( map_charges == item::INFINITE_CHARGES ) {
                comp_selection<item_comp> selected;
                selected.use_from = usage_from::map;
                selected.comp = component;
                out.infinite_override = selected;
                return out;
            }
            if( player_inv ) {
                int player_charges = char_self.charges_of( type, INT_MAX, preferred_component_filter );
                if( player_charges >= count ) {
                    out.player_has.emplace_back( component, std::nullopt );
                } else if( map_charges >= count ) {
                    out.map_has.emplace_back( component, std::nullopt );
                } else if( player_charges + map_charges >= count ) {
                    out.mixed.emplace_back( component, std::nullopt );
                } else {
                    bool found = false;
                    player_charges = char_self.charges_of( type, INT_MAX, filter );
                    if( player_charges >= count ) {
                        out.player_has.emplace_back( component, std::nullopt );
                        found = true;
                    } else {
                        map_charges = map_inv.charges_of( type, INT_MAX, filter );
                        if( map_charges >= count ) {
                            out.map_has.emplace_back( component, std::nullopt );
                            found = true;
                        }
                    }
                    if( !found && player_charges + map_charges >= count ) {
                        out.mixed.emplace_back( component, std::nullopt );
                    }
                }
            } else if( map_inv.charges_of( type, INT_MAX, filter ) >= count ) {
                out.map_has.emplace_back( component, std::nullopt );
            }
        } else if( player_inv ) {
            const item item_sought( type );
            if( ( ccb::domains::items::is_software( item_sought ) &&
                  ccb::domains::character::count_softwares( char_self, type ) > 0 ) ||
                char_self.has_amount( type, count, false, preferred_component_filter ) ) {
                out.player_has.emplace_back( component, std::nullopt );
            } else if( map_inv.has_components( type, count, preferred_component_filter ) ) {
                out.map_has.emplace_back( component, std::nullopt );
            } else if( char_self.amount_of( type, false, std::numeric_limits<int>::max(),
                                            preferred_component_filter ) +
                       map_inv.amount_of( type, false, std::numeric_limits<int>::max(),
                                          preferred_component_filter ) >= count ) {
                out.mixed.emplace_back( component, std::nullopt );
            } else if( char_self.has_amount( type, count, false, filter ) ) {
                out.player_has.emplace_back( component, c_magenta );
            } else if( map_inv.has_components( type, count, filter ) ) {
                out.map_has.emplace_back( component, c_magenta );
            } else if( char_self.amount_of( type, false, std::numeric_limits<int>::max(), filter ) +
                       map_inv.amount_of( type, false, std::numeric_limits<int>::max(), filter ) >= count ) {
                out.mixed.emplace_back( component, c_magenta );
            }
        } else if( map_inv.has_components( type, count, filter ) ) {
            std::optional<nc_color> colr = std::nullopt;
            if( !map_inv.has_components( type, count, [&filter]( const item & it ) {
            return filter( it ) && ( ccb::domains::items::is_container_empty( it ) ||
                                     !ccb::domains::items::is_watertight_container( it ) );
            } ) ) {
                colr = c_magenta;
            }
            out.map_has.emplace_back( component, colr );
        }
    }
    return out;
}

enum class ingredient_inventory_source : int {
    SELF = 0,
    MAP,
    BOTH
};

std::string format_ingredient_choice_label(
    Character &player_character, const temp_crafting_inventory &map_inv,
    const std::function<bool( const item & )> &filter,
    const bool is_food, const bool remove_raw,
    const ingredient_inventory_source inv_source,
    const itype_id &ingredient_type, const int count )
{
    std::string text;
    int available = 0;
    const item ingredient( ingredient_type );
    std::pair<int, int> kcal_values{ 0, 0 };

    switch( inv_source ) {
        case ingredient_inventory_source::MAP:
            text = _( "%s (%d/%d nearby)" );
            kcal_values = map_inv.kcal_range( ingredient_type, filter, player_character );
            available = item::count_by_charges( ingredient_type )
                        ? map_inv.charges_of( ingredient_type, INT_MAX, filter )
                        : map_inv.amount_of( ingredient_type, false, INT_MAX, filter );
            break;
        case ingredient_inventory_source::SELF:
            text = _( "%s (%d/%d on person)" );
            kcal_values = ccb::domains::character::kcal_range( player_character, ingredient_type, filter, player_character );
            available = item::count_by_charges( ingredient_type )
                        ? player_character.charges_of( ingredient_type, INT_MAX, filter )
                        : player_character.amount_of( ingredient_type, false, INT_MAX, filter );
            break;
        case ingredient_inventory_source::BOTH: {
            text = _( "%s (%d/%d nearby & on person)" );
            kcal_values = map_inv.kcal_range( ingredient_type, filter, player_character );
            const std::pair<int, int> kcal_tmp =
                ccb::domains::character::kcal_range( player_character, ingredient_type, filter, player_character );
            kcal_values.first = std::min( kcal_values.first, kcal_tmp.first );
            kcal_values.second = std::max( kcal_values.second, kcal_tmp.second );
            available = item::count_by_charges( ingredient_type )
                        ? map_inv.charges_of( ingredient_type, INT_MAX, filter ) +
                          player_character.charges_of( ingredient_type, INT_MAX, filter )
                        : map_inv.amount_of( ingredient_type, false, INT_MAX, filter ) +
                          player_character.amount_of( ingredient_type, false, INT_MAX, filter );
            break;
        }
    }

    if( is_food && ingredient.is_food() ) {
        text += kcal_values.first == kcal_values.second ? _( " %d kcal" ) : _( " %d-%d kcal" );
        if( ingredient.has_flag( flag_RAW ) && remove_raw ) {
            kcal_values.first /= 0.75f;
            kcal_values.second /= 0.75f;
            text += _( " <color_brown> (will be processed)</color>" );
        }
    }
    return string_format( text, item::nname( ingredient_type ), count, available,
                          kcal_values.first * count, kcal_values.second * count );
}

} // namespace

/* selection of component if a recipe requirement has multiple options (e.g. 'duct tap' or 'welder') */
comp_selection<item_comp> ccb::domains::character::select_item_component(
    Character &char_self, const std::vector<item_comp> &components,
    int batch, temp_crafting_inventory &map_inv, bool can_cancel,
    const std::function<bool( const item & )> &filter, bool player_inv, bool npc_query,
    const recipe *rec, bool automatic )
{
    component_source_buckets buckets =
        classify_item_component_sources( char_self, components, batch, map_inv, filter, player_inv );
    if( buckets.infinite_override ) {
        return *buckets.infinite_override;
    }

    comp_selection<item_comp> selected;
    const size_t total = buckets.player_has.size() + buckets.map_has.size() + buckets.mixed.size();
    if( total == 1 || automatic ||
        ( !npc_query && !( char_self.world() != nullptr && &char_self == &char_self.world()->player() ) ) ) {
        if( !buckets.player_has.empty() ) {
            selected.use_from = usage_from::player;
            selected.comp = buckets.player_has[0].first;
        } else if( !buckets.map_has.empty() ) {
            selected.use_from = usage_from::map;
            selected.comp = buckets.map_has[0].first;
        } else if( !buckets.mixed.empty() ) {
            selected.use_from = usage_from::both;
            selected.comp = buckets.mixed[0].first;
        } else {
            debugmsg( "Attempted a recipe with no available components!" );
            selected.use_from = usage_from::cancel;
        }
        return selected;
    }

    if( total == 0 ) {
        if( player_inv && char_self.has_trait( trait_DEBUG_HS ) ) {
            selected.use_from = usage_from::player;
            return selected;
        }
        debugmsg( "Attempted a recipe with no available components!" );
        selected.use_from = usage_from::cancel;
        return selected;
    }

    Character &player_character = char_self.world() != nullptr ? char_self.world()->player() :
                                  char_self;
    const bool is_food = rec != nullptr && static_cast<bool>( rec->result()->comestible );
    const bool remove_raw = rec != nullptr && ( rec->hot_result() || rec->removes_raw() );

    std::vector<ccb::protocol::ChoiceOption> options;
    options.reserve( total );
    const auto append_entries = [&]( const std::vector<comp_color_entry> &source_list,
                                     const ingredient_inventory_source inv_src ) {
        for( const comp_color_entry &elem : source_list ) {
            options.push_back( {
                elem.first.type.str(),
                format_ingredient_choice_label(
                    player_character, map_inv, filter, is_food, remove_raw,
                    inv_src, elem.first.type, elem.first.count * batch ),
                true
            } );
        }
    };
    append_entries( buckets.map_has, ingredient_inventory_source::MAP );
    append_entries( buckets.player_has, ingredient_inventory_source::SELF );
    append_entries( buckets.mixed, ingredient_inventory_source::BOTH );

    const ccb::protocol::ChoiceAnswer *ans = ccb::sim::ChoiceSession::query_active(
        char_self.world(),
        ccb::protocol::ChoiceSpec::select_one(
            "crafting::select_item_component", _( "Use which component?" ),
            std::move( options ), can_cancel ) );
    const int chosen_ret = ( ans != nullptr && !ans->cancelled && ans->selected_index )
                           ? *ans->selected_index : -1;
    if( chosen_ret < 0 || static_cast<size_t>( chosen_ret ) >= total ) {
        selected.use_from = usage_from::cancel;
        return selected;
    }

    size_t uselection = static_cast<size_t>( chosen_ret );
    if( uselection < buckets.map_has.size() ) {
        selected.use_from = usage_from::map;
        selected.comp = buckets.map_has[uselection].first;
    } else if( uselection < buckets.map_has.size() + buckets.player_has.size() ) {
        selected.use_from = usage_from::player;
        selected.comp = buckets.player_has[uselection - buckets.map_has.size()].first;
    } else {
        selected.use_from = usage_from::both;
        selected.comp = buckets.mixed[uselection - buckets.map_has.size() - buckets.player_has.size()].first;
    }
    return selected;
}
