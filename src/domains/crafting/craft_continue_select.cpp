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
#include "legacy_frontends/menus/crafting_prompts.h"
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
    static bool run( Character &char_self, item &craft, const requirement_data &continue_reqs,
                     craft_resume_selection *prepared ) {
        const recipe &rec = ccb::domains::items::get_making( craft );
        if( !rec.character_has_required_proficiencies( char_self ) ) {
            return false;
        }

        craft_resume_selection selection( craft );

        // Avoid building an inventory from the map if we don't have to, as it is expensive
        if( !continue_reqs.is_empty() ) {

            auto std_filter = [&rec]( const item & it ) {
                return rec.get_component_filter()( it ) && ( ccb::domains::items::is_container_empty( it ) ||
                    !ccb::domains::items::is_watertight_container( it ) );
            };
            const std::function < bool( const item & ) > no_rotten_filter =
                rec.get_component_filter( recipe_filter_flags::no_rotten );
            const std::function < bool( const item & ) > no_favorite_filter =
                rec.get_component_filter( recipe_filter_flags::no_favorite );
            bool use_rotten_filter = true;
            bool use_favorite_filter = true;
            // continue_reqs are for all batches at once
            const int batch_size = 1;

            if( !continue_reqs.can_make_with_inventory( (&char_self), char_self.crafting_inventory(), std_filter, batch_size ) ) {
                if( char_self.capabilities().requires_prompts ) {
                    std::string buffer = _( "You don't have the required components to continue crafting!" );
                    buffer += "\n";
                    buffer += continue_reqs.list_missing();
                    ccb::legacy_frontends::menus::notify_crafting_popup(
                        "crafting::continue_missing_components", buffer, true );
                } else {
                    char_self.add_msg_if_npc( _( "<npcname> don't have the required components to continue crafting!" ) );
                }
                return false;
            }

            std::string buffer = _( "Consume the missing components and continue crafting?" );
            buffer += "\n";
            buffer += continue_reqs.list_all();
            if( !ccb::legacy_frontends::menus::confirm_crafting_yn(
                    "crafting::continue_consume_components", buffer ) ) {
                return false;
            }

            if( !continue_reqs.can_make_with_inventory( (&char_self), char_self.crafting_inventory(), no_rotten_filter,
                    batch_size ) ) {
                const std::string msg = _( "Some components required to continue are rotten.\n"
                                           "Continue crafting anyway?" );
                if( !ccb::legacy_frontends::menus::confirm_crafting_yn(
                        "crafting::continue_rotten_components", msg ) ) {
                    return false;
                }
                use_rotten_filter = false;
            }

            if( !continue_reqs.can_make_with_inventory( (&char_self), char_self.crafting_inventory(), no_favorite_filter,
                    batch_size ) ) {
                const std::string msg = _( "Some components required to continue are favorite.\n"
                                           "Continue crafting anyway?" );
                if( !ccb::legacy_frontends::menus::confirm_crafting_yn(
                        "crafting::continue_favorite_components", msg ) ) {
                    return false;
                }
                use_favorite_filter = false;
            }

            temp_crafting_inventory map_inv;
            map_inv.form_from_map( char_self.pos_bub(), pickup_range, (&char_self) );

            auto filter = [&]( const item & it ) {
                return std_filter( it ) &&
                       ( !use_rotten_filter || no_rotten_filter( it ) ) &&
                       ( !use_favorite_filter || no_favorite_filter( it ) );
            };

            std::vector < comp_selection < item_comp>> item_selections;
            for( const auto &it : continue_reqs.get_components() ) {
                // NPC always picks the first candidate
                comp_selection < item_comp > is = ccb::domains::character::select_item_component( char_self,  it, batch_size, map_inv, true, filter,
                    true,
                    false, &rec );
                if( is.use_from == usage_from::cancel ) {
                    if( !prepared ) {
                        char_self.cancel_activity();
                    }
                    if( char_self.capabilities().requires_prompts ) {
                        add_msg( _( "You stop crafting." ) );
                    } else {
                        add_msg_if_player_sees( char_self.pos_bub(), _( "%s stops crafting." ), char_self.get_name() );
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
        }

        if( !ccb::domains::items::has_tools_to_continue( craft ) ) {

            const int batch_size = ccb::domains::items::get_making_batch_size( craft );
            // Step recipes meter tools per step; preflight only the current step's
            // tools plus the recipe-root tools, not the whole recipe, so a later
            // step's tool cannot block resuming the current one.
            std::vector < std::vector < tool_comp>> tool_reqs;
            if( rec.has_steps() ) {
                const int cur = std::clamp( ccb::domains::items::get_current_step( craft ), 0,
                                            static_cast < int >( rec.steps().size() ) - 1 );
                tool_reqs = rec.steps()[cur].requirements.get_tools();
                const std::vector < std::vector < tool_comp>> &root_tools = rec.root_requirements().get_tools();
                tool_reqs.insert( tool_reqs.end(), root_tools.begin(), root_tools.end() );
            } else {
                tool_reqs = rec.simple_requirements().get_tools();
            }

            std::vector < std::vector < tool_comp>> adjusted_tool_reqs;
            for( const std::vector < tool_comp > &alternatives : tool_reqs ) {
                std::vector < tool_comp > adjusted_alternatives;
                for( const tool_comp &alternative : alternatives ) {
                    tool_comp adjusted_alternative = alternative;
                    if( adjusted_alternative.count > 0 ) {
                        adjusted_alternative.count *= batch_size;
                        // Only for the next 5% progress
                        adjusted_alternative.count = std::max( adjusted_alternative.count / 20, 1 );
                    }
                    adjusted_alternatives.push_back( adjusted_alternative );
                }
                adjusted_tool_reqs.push_back( adjusted_alternatives );
            }

            const requirement_data tool_continue_reqs( adjusted_tool_reqs,
                    std::vector < std::vector < quality_requirement>>(),
                    std::vector < std::vector < item_comp>>() );

            if( !tool_continue_reqs.can_make_with_inventory( (&char_self), char_self.crafting_inventory(),
                    return_true < item > ) ) {
                if( char_self.capabilities().requires_prompts ) {
                    std::string buffer = _( "You don't have the necessary tools to continue crafting!" );
                    buffer += "\n";
                    buffer += tool_continue_reqs.list_missing();
                    ccb::legacy_frontends::menus::notify_crafting_popup(
                        "crafting::continue_missing_tools", buffer, true );
                } else {
                    char_self.add_msg_if_npc( _( "<npcname> doesn't have the necessary tools to continue crafting!" ) );
                }
                return false;
            }

            temp_crafting_inventory map_inv;
            map_inv.form_from_map( char_self.pos_bub(), pickup_range, (&char_self) );

            if( rec.has_steps() ) {
                const std::vector < std::vector < step_tool_alloc>> &prior = ccb::domains::items::get_step_tool_allocs( craft );
                const int cur = std::clamp( ccb::domains::items::get_current_step( craft ), 0,
                                            static_cast < int >( rec.steps().size() ) - 1 );
                // With a full prior shape, reselect only the current step's own tools
                // (root is still redistributed across all steps) and keep future steps'
                // prior selections, so an absent later-step tool does not block the
                // resume.  When prior was cleared (stale save), rebuild every step.
                const bool prior_full = prior.size() == rec.steps().size();
                bool cancelled = false;
                std::vector < std::vector < step_tool_alloc>> fresh =
                    select_step_tool_allocs( char_self, rec, batch_size, map_inv, cancelled,
                                             prior_full ? cur : -1, &selection.tools );
                if( cancelled ) {
                    return false;
                }
                selection.allocations = craft_resume_selection::retain_paid_tools( craft, std::move( fresh ) );
            } else {
                std::vector < comp_selection < tool_comp>> new_tool_selections;
                for( const std::vector < tool_comp > &alternatives : tool_reqs ) {
                    // NPC always picks the first candidate
                    comp_selection < tool_comp > selection = ccb::domains::character::select_tool_component( char_self,  alternatives, batch_size,
                    map_inv, true, true, false, []( int charges ) {
                        return charges / 20;
                    } );
                    if( selection.use_from == usage_from::cancel ) {
                        return false;
                    }
                    new_tool_selections.push_back( selection );
                }

                std::vector < step_tool_alloc > step0;
                step0.reserve( new_tool_selections.size() );
                for( const comp_selection < tool_comp > &sel : new_tool_selections ) {
                    step_tool_alloc alloc;
                    alloc.sel = sel;
                    alloc.step_count_units = std::max( 0, sel.comp.count ) * std::max( batch_size, 1 );
                    step0.push_back( alloc );
                }
                selection.tools = std::move( new_tool_selections );
                selection.allocations = craft_resume_selection::retain_paid_tools( craft, { step0 } );
            }
            selection.replaces_tools = true;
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
    if( alternatives.size() == 1 || !char_self.capabilities().requires_prompts ) {
        return alternatives.front();
    }

    const std::string title = _( "Use which selection of components?" );
    std::vector<ccb::legacy_frontends::menus::crafting_menu_option> options;
    options.reserve( alternatives.size() );
    for( size_t i = 0; i < alternatives.size(); ++i ) {
        const requirement_data *req = alternatives[i];
        std::vector < std::string > component_lines =
            req->get_folded_components_list( (&char_self), TERMX - 4, c_light_gray, inv, filter, batch, "",
                                             requirement_display_flags::no_unavailable );
        options.emplace_back(
            static_cast<int>( i ),
            std::to_string( i ),
            std::string{},
            true,
            -1,
            string_join( component_lines, "\n" ) );
    }
    ccb::legacy_frontends::menus::crafting_menu_config menu_cfg;
    menu_cfg.title = title;
    menu_cfg.desc_enabled = true;
    menu_cfg.allow_cancel = true;
    const int chosen_ret = ccb::legacy_frontends::menus::choose_crafting_menu(
                               "crafting::select_requirements", menu_cfg, options );

    if( chosen_ret < 0 || static_cast < size_t>( chosen_ret ) >= alternatives.size() ) {
        return nullptr;
    }

    return alternatives[chosen_ret];
}

/* selection of component if a recipe requirement has multiple options (e.g. 'duct tap' or 'welder') */
comp_selection < item_comp > ccb::domains::character::select_item_component( Character &char_self,  const std::vector < item_comp >
        &components,
        int batch, temp_crafting_inventory &map_inv, bool can_cancel,
        const std::function < bool( const item & ) > &filter, bool player_inv, bool npc_query,
        const recipe *rec, bool automatic )
{
    std::function < bool( const item & ) > preferred_component_filter = [&char_self,
        &filter]( const item & it ) {
        return is_preferred_component( it, char_self ) && filter( it );
    };

    Character &player_character = get_player_character();
    std::vector < std::pair < item_comp, std::optional<nc_color>>> player_has;
    std::vector < std::pair < item_comp, std::optional<nc_color>>> map_has;
    std::vector < std::pair < item_comp, std::optional<nc_color>>> mixed;

    comp_selection < item_comp > selected;

    for( const item_comp &component : components ) {
        itype_id type = component.type;
        int count = ( component.count > 0 ) ? component.count * batch : std::abs( component.count );

        if( item::count_by_charges( type ) && count > 0 ) {
            int map_charges = map_inv.charges_of( type, INT_MAX, preferred_component_filter );

            // If map has infinite charges, just use them
            if( map_charges == item::INFINITE_CHARGES ) {
                selected.use_from = usage_from::map;
                selected.comp = component;
                return selected;
            }
            if( player_inv ) {
                int player_charges = char_self.charges_of( type, INT_MAX, preferred_component_filter );
                if( player_charges >= count ) {
                    player_has.emplace_back( component, std::nullopt );
                } else if( map_charges >= count ) {
                    map_has.emplace_back( component, std::nullopt );
                } else {
                    if( player_charges + map_charges >= count ) {
                        mixed.emplace_back( component, std::nullopt );
                    } else {
                        bool found = false;
                        player_charges = char_self.charges_of( type, INT_MAX, filter );

                        if( player_charges >= count ) {
                            player_has.emplace_back( component, std::nullopt );
                            found = true;
                        } else {
                            map_charges = map_inv.charges_of( type, INT_MAX, filter );

                            if( map_charges >= count ) {
                                map_has.emplace_back( component, std::nullopt );
                                found = true;
                            }
                        }

                        if( !found && player_charges + map_charges >= count ) {
                            mixed.emplace_back( component, std::nullopt );
                        }
                    }
                }

            } else {
                map_charges = map_inv.charges_of( type, INT_MAX, filter );

                if( map_charges >= count ) {
                    map_has.emplace_back( component, std::nullopt );
                }
            }
        } else { // Counting by units, not charges

            // Can't use pseudo items as components
            if( player_inv ) {
                const item item_sought( type );
                if( ( ccb::domains::items::is_software( item_sought ) && ccb::domains::character::count_softwares( char_self,  type ) > 0 ) ||
                    char_self.has_amount( type, count, false, preferred_component_filter ) ) {
                    player_has.emplace_back( component, std::nullopt );
                } else if( map_inv.has_components( type, count, preferred_component_filter ) ) {
                    map_has.emplace_back( component, std::nullopt );
                } else if( char_self.amount_of( type, false, std::numeric_limits < int >::max(),
                                      preferred_component_filter ) +
                           map_inv.amount_of( type, false, std::numeric_limits < int >::max(),
                                              preferred_component_filter ) >= count ) {
                    mixed.emplace_back( component, std::nullopt );
                } else if( char_self.has_amount( type, count, false, filter ) ) {
                    player_has.emplace_back( component, c_magenta );
                } else if( map_inv.has_components( type, count, filter ) ) {
                    map_has.emplace_back( component, c_magenta );
                } else if( char_self.amount_of( type, false, std::numeric_limits < int >::max(), filter ) +
                           map_inv.amount_of( type, false, std::numeric_limits < int >::max(), filter ) >= count ) {
                    mixed.emplace_back( component, c_magenta );
                }
            } else {
                if( map_inv.has_components( type, count, filter ) ) {
                    std::optional < nc_color > colr = std::nullopt;
                    if( !map_inv.has_components( type, count, [&filter]( const item & it ) {
                    return filter( it ) && ( ccb::domains::items::is_container_empty( it ) || !ccb::domains::items::is_watertight_container( it ) );
                    } ) ) {
                        colr = c_magenta;
                    }
                    map_has.emplace_back( component, colr );
                }
            }
        }
    }

    /* select 1 component to use */
    if( player_has.size() + map_has.size() + mixed.size() == 1 ) { // Only 1 choice
        if( player_has.size() == 1 ) {
            selected.use_from = usage_from::player;
            selected.comp = player_has[0].first;
        } else if( map_has.size() == 1 ) {
            selected.use_from = usage_from::map;
            selected.comp = map_has[0].first;
        } else {
            selected.use_from = usage_from::both;
            selected.comp = mixed[0].first;
        }
    } else if( automatic || ( !npc_query && !char_self.capabilities().requires_prompts ) ) {
        if( !player_has.empty() ) {
            selected.use_from = usage_from::player;
            selected.comp = player_has[0].first;
        } else if( !map_has.empty() ) {
            selected.use_from = usage_from::map;
            selected.comp = map_has[0].first;
        } else if( !mixed.empty() ) {
            selected.use_from = usage_from::both;
            selected.comp = mixed[0].first;
        } else {
            debugmsg( "Attempted a recipe with no available components!" );
            selected.use_from = usage_from::cancel;
            return selected;
        }
    } else { // Let the player pick which component they want to use
        bool is_food = false;
        bool remove_raw = false;
        if( rec ) {
            is_food = !!rec->result()->comestible;
            remove_raw = rec->hot_result() || rec->removes_raw();
        }
        enum class inventory_source : int {
            SELF = 0,
            MAP,
            BOTH
        };
        auto get_ingredient_description = [&player_character, &map_inv, &filter,
                                           &is_food, &remove_raw]( const inventory_source & inv_source,
        const itype_id & ingredient_type, const int &count ) {
            std::string text;
            int available = 0;
            const item ingredient = item( ingredient_type );
            std::pair < int, int > kcal_values{ 0, 0 };

            switch( inv_source ) {
                case inventory_source::MAP:
                    text = _( "%s (%d/%d nearby)" );
                    kcal_values = map_inv.kcal_range( ingredient_type, filter, player_character );
                    available = item::count_by_charges( ingredient_type ) ?
                                map_inv.charges_of( ingredient_type, INT_MAX, filter ) :
                                map_inv.amount_of( ingredient_type, false, INT_MAX, filter );
                    break;
                case inventory_source::SELF:
                    text = _( "%s (%d/%d on person)" );
                    kcal_values = ccb::domains::character::kcal_range( player_character,  ingredient_type, filter, player_character );
                    available = item::count_by_charges( ingredient_type ) ?
                                player_character.charges_of( ingredient_type, INT_MAX, filter ) :
                                player_character.amount_of( ingredient_type, false, INT_MAX, filter );
                    break;
                case inventory_source::BOTH:
                    text = _( "%s (%d/%d nearby & on person)" );
                    kcal_values = map_inv.kcal_range( ingredient_type, filter, player_character );
                    const std::pair < int, int > kcal_values_tmp = ccb::domains::character::kcal_range( player_character,  ingredient_type, filter,
                        player_character );
                    kcal_values.first = std::min( kcal_values.first, kcal_values_tmp.first );
                    kcal_values.second = std::max( kcal_values.second, kcal_values_tmp.second );
                    available = item::count_by_charges( ingredient_type ) ?
                                map_inv.charges_of( ingredient_type, INT_MAX, filter ) +
                                player_character.charges_of( ingredient_type, INT_MAX, filter ) :
                                map_inv.amount_of( ingredient_type, false, INT_MAX, filter ) +
                                player_character.amount_of( ingredient_type, false, INT_MAX, filter );
                    break;
            }

            if( is_food && ingredient.is_food() ) {
                text += kcal_values.first == kcal_values.second ? _( " %d kcal" ) : _( " %d-%d kcal" );
                if( ingredient.has_flag( flag_RAW ) && remove_raw ) {
                    //Multiplier for RAW food digestion
                    kcal_values.first /= 0.75f;
                    kcal_values.second /= 0.75f;
                    text += _( " <color_brown> (will be processed)</color>" );
                }
            }
            return string_format( text,
                                  item::nname( ingredient_type ),
                                  count,
                                  available,
                                  kcal_values.first * count,
                                  kcal_values.second * count
                                );
        };
        struct component_choice_entry {
            std::string id;
            std::string label;
            std::optional<nc_color> color;
        };
        std::vector<component_choice_entry> entries;
        entries.reserve( map_has.size() + player_has.size() + mixed.size() );
        auto append_entries = [&]( const auto & source_list, const inventory_source inv_src ) {
            for( const auto &elem : source_list ) {
                entries.push_back( {
                    elem.first.type.str(),
                    get_ingredient_description( inv_src, elem.first.type, elem.first.count * batch ),
                    elem.second
                } );
            }
        };
        // Populate options with the names of the items:
        // Index 0-(map_has.size()-1)
        append_entries( map_has, inventory_source::MAP );
        // Index map_has.size()-(map_has.size()+player_has.size()-1)
        append_entries( player_has, inventory_source::SELF );
        // Index map_has.size()+player_has.size()-(map_has.size()+player_has.size()+mixed.size()-1)
        append_entries( mixed, inventory_source::BOTH );

        // Unlike with tools, it's a bad thing if there aren't any components available
        if( entries.empty() ) {
            if( player_inv ) {
                if( char_self.has_trait( trait_DEBUG_HS ) ) {
                    selected.use_from = usage_from::player;
                    return selected;
                }
            }
            debugmsg( "Attempted a recipe with no available components!" );
            selected.use_from = usage_from::cancel;
            return selected;
        }

        const std::string prompt_title = _( "Use which component?" );
        std::vector<ccb::legacy_frontends::menus::crafting_menu_option> options;
        options.reserve( entries.size() );
        for( size_t i = 0; i < entries.size(); ++i ) {
            options.emplace_back(
                static_cast<int>( i ),
                entries[i].id,
                entries[i].label,
                true,
                -1,
                std::string{},
                std::string{},
                entries[i].color.has_value()
                ? ccb::legacy_frontends::menus::crafting_entry_color::magenta
                : ccb::legacy_frontends::menus::crafting_entry_color::none );
        }
        ccb::legacy_frontends::menus::crafting_menu_config menu_cfg;
        menu_cfg.title = prompt_title;
        menu_cfg.allow_cancel = can_cancel;
        const int chosen_ret = ccb::legacy_frontends::menus::choose_crafting_menu(
                                   "crafting::select_item_component", menu_cfg, options );

        if( chosen_ret < 0 ||
            static_cast < size_t >( chosen_ret ) >= map_has.size() + player_has.size() + mixed.size() ) {
            selected.use_from = usage_from::cancel;
            return selected;
        }

        size_t uselection = static_cast < size_t >( chosen_ret );
        if( uselection < map_has.size() ) {
            selected.use_from = usage_from::map;
            selected.comp = map_has[uselection].first;
        } else if( uselection < map_has.size() + player_has.size() ) {
            uselection -= map_has.size();
            selected.use_from = usage_from::player;
            selected.comp = player_has[uselection].first;
        } else {
            uselection -= map_has.size() + player_has.size();
            selected.use_from = usage_from::both;
            selected.comp = mixed[uselection].first;
        }
    }

    return selected;
}
