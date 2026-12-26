#include "domains/game/game_internal.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "domains/game/action.h"
#include "activities/activity_item_handling.h"
#include "activities/p2_shatter_frozen.h"
#include "domains/items/auto_pickup.h"
#include "domains/character/avatar_action.h"
#include "domains/camp/basecamp.h"
#include "domains/crafting/butchery.h"
#include "domains/crafting/butchery_submenu.h"
#include "domains/crafting/butchery_requirements.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_martial_arts.h"
#include "domains/map/clzones.h"
#include "domains/computer/computer.h"
#include "domains/crafting/construction.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/current_map.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/game/world_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/enums.h"
#include "domains/systems/event_bus.h"
#include "domains/npc/faction.h"
#include "domains/items/fault.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/items/game_inventory.h"
#include "domains/map/gates.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/inventory.h"
#include "sim/session/viewport_presentation_port.h"
#include "domains/items/item_activation.h"
#include "domains/items/item_category.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_disposition.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_search.h"
#include "domains/items/item_stack.h"
#include "domains/items/item_wakeup.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/systems/json.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_selector.h"
#include "domains/map/map_viewpoint.h"
#include "domains/map/mapbuffer.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/missions/mission.h"
#include "domains/creatures/monstergenerator.h"
#include "sim/world/world_session_hooks.h"
#include "domains/creatures/mtype.h"
#include "domains/npc/npctrade.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/options.h"
#include "domains/systems/path_info.h"
#include "domains/map/pathfinding.h"
#include "domains/items/pickup.h"
#include "domains/systems/profession.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/systems/rng.h"
#include "domains/creatures/scent_map.h"
#include "domains/systems/sounds.h"
#include "domains/worldgen/start_location.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "activities/tool_activity_target.h"
#include "protocol/command.h"
#include "sim/world/choice_session.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_appliance.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/movement/vertical_movement.h"
#include "domains/game/viewer.h"
#include "domains/items/visitable.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/movement/walking.h"
#include "domains/combat/weakpoint.h"
#include "domains/worldgen/weather.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/map/map_items_ops.h"
#include "domains/game/sim_world.h"
#include "domains/character/character.h"
#include "domains/map/map.h"

static const damage_type_id damage_acid( "acid" );
static const damage_type_id damage_bash( "bash" );
static const damage_type_id damage_cut( "cut" );
static const damage_type_id damage_stab( "stab" );
static const itype_id itype_disassembly( "disassembly" );
static const quality_id qual_BUTCHER( "BUTCHER" );
static const quality_id qual_CUT_FINE( "CUT_FINE" );
static const quality_id qual_PRY( "PRY" );
static const skill_id skill_firstaid( "firstaid" );
static const skill_id skill_survival( "survival" );
static const skill_id skill_swimming( "swimming" );

static bool should_use_butcher_hotkey( const size_t menu_index )
{
    return menu_index == 0 &&
           ccb::sim::session::default_mode_has_bound_keys( action_ident( ACTION_BUTCHER ) );
}

static std::vector<std::pair<map_stack::iterator, int>> generate_butcher_stack_display(
            const std::vector<map_stack::iterator> &its )
{
    std::vector<std::pair<map_stack::iterator, int>> result;
    std::vector<std::string> result_strings;
    result.reserve( its.size() );
    result_strings.reserve( its.size() );
    for( const map_stack::iterator &it : its ) {
        const std::string tname = it->tname();
        size_t s = 0;
        for( ; s < result_strings.size(); ++s ) {
            if( result_strings[s] == tname ) {
                break;
            }
        }
        if( s == result_strings.size() ) {
            result.emplace_back( it, 0 );
            result_strings.push_back( tname );
        }
        result[s].second += it->count_by_charges() ? it->charges : 1;
    }
    return result;
}

namespace
{
struct butcher_menu_entry {
    int retval = 0;
    int char_hotkey = -1;
    bool use_butcher_hotkey = false;
    std::string label;
    std::string col;
};
} // namespace

// Corpses are always individual items
// Just add them individually to the menu
static void add_corpses( std::vector<butcher_menu_entry> &entries,
                         const std::vector<map_stack::iterator> &its,
                         size_t &menu_index )
{
    bool hotkey = should_use_butcher_hotkey( menu_index );

    for( const map_stack::iterator &it : its ) {
        entries.push_back( { static_cast<int>( menu_index++ ), -1, hotkey, ccb::domains::items::get_mtype( *( it ) )->nname(), std::string() } );
        hotkey = false;
    }
}

// Salvagables stack so we need to pass in a stack vector rather than an item index vector
static void add_salvagables( std::vector<butcher_menu_entry> &entries,
                             const ccb::sim::WorldRuntime *const world,
                             const std::vector<std::pair<map_stack::iterator, int>> &stacks,
                             size_t &menu_index, const iuse_actor &salvage_iuse )
{
    if( !stacks.empty() ) {
        bool hotkey = should_use_butcher_hotkey( menu_index );

        for( const auto &stack : stacks ) {
            const item &it = *stack.first;

            //~ Name and number of items listed for cutting up
            const std::string &msg = string_format( pgettext( "butchery menu", "Cut up %s (%d)" ),
                                                    it.tname(), stack.second );
            entries.push_back( {
                static_cast<int>( menu_index++ ), -1, hotkey, msg,
                to_string_clipped( world, time_duration::from_turns( salvage_iuse.time_to_cut_up( it ) / 100 ) )
            } );
            hotkey = false;
        }
    }
}

// Disassemblables stack so we need to pass in a stack vector rather than an item index vector
static void add_disassemblables( std::vector<butcher_menu_entry> &entries,
                                 const Character &u,
                                 const std::vector<std::pair<map_stack::iterator, int>> &stacks, size_t &menu_index )
{
    if( !stacks.empty() ) {
        bool hotkey = should_use_butcher_hotkey( menu_index );

        for( const auto &stack : stacks ) {
            const item &it = *stack.first;

            //~ Name, number of items and time to complete disassembling
            const std::string &msg = string_format( pgettext( "butchery menu", "Disassemble %s (%d)" ),
                                                    it.tname(), stack.second );
            recipe uncraft_recipe;
            if( it.typeId() == itype_disassembly ) {
                uncraft_recipe = ccb::domains::items::get_making( it );
            } else {
                uncraft_recipe = recipe_dictionary::get_uncraft( it.typeId() );
            }
            entries.push_back( {
                static_cast<int>( menu_index++ ), -1, hotkey, msg,
                to_string_clipped( u.world(), uncraft_recipe.time_to_craft( u,
                {}, recipe_time_flag::ignore_proficiencies ) )
            } );
            hotkey = false;
        }
    }
}

namespace
{

enum class butcher_menu_kind {
    corpse,
    disassemble,
    salvage,
    other
};

struct butcher_tile_candidates {
    std::vector<map_stack::iterator> corpses;
    std::vector<map_stack::iterator> disassembles;
    std::vector<map_stack::iterator> salvageables;
    item_location salvage_source;
    const salvage_actor *salvage_iuse = nullptr;
    const item *first_item_without_tools = nullptr;
};

struct butcher_menu_choice {
    butcher_menu_kind kind = butcher_menu_kind::corpse;
    int index = 0;
};

butcher_tile_candidates collect_butcher_candidates(
    Character &u, map &here, const tripoint_bub_ms &pos,
    const int factor, const int factorD )
{
    static const std::string salvage_string = "salvage";
    butcher_tile_candidates out;
    map_stack items = here.i_at( pos );
    const temp_crafting_inventory &crafting_inv = u.crafting_inventory();

    const auto salvage_filter = []( const item & it ) {
        return ccb::domains::items::get_usable_item( it, salvage_string ) != nullptr;
    };
    std::vector<item *> salvage_tools = u.items_with( salvage_filter );
    if( !salvage_tools.empty() ) {
        item *usable = ccb::domains::items::get_usable_item( *salvage_tools.front(), salvage_string );
        out.salvage_source = locate_cutting_tool( u, *usable );
        const use_function *salvage_use = usable->get_use( salvage_string );
        const iuse_actor *salvage_raw = salvage_use ? salvage_use->get_actor_ptr() : nullptr;
        out.salvage_iuse = salvage_raw ? salvage_raw->get_salvage_actor() : nullptr;
    }

    out.corpses.reserve( items.size() );
    out.salvageables.reserve( items.size() );
    out.disassembles.reserve( items.size() );

    for( map_stack::iterator it = items.begin(); it != items.end(); ++it ) {
        if( it->is_corpse() ) {
            out.corpses.push_back( it );
        } else {
            if( out.salvage_source && out.salvage_iuse && out.salvage_iuse->valid_to_cut_up( nullptr, *it ) ) {
                out.salvageables.push_back( it );
            }
            if( ccb::domains::character::can_disassemble( u, *it, crafting_inv ).success() ) {
                out.disassembles.push_back( it );
            } else if( !out.first_item_without_tools ) {
                out.first_item_without_tools = &*it;
            }
        }
    }
    if( factor == INT_MIN && factorD == INT_MIN ) {
        out.corpses.clear();
    }
    return out;
}

std::optional<butcher_menu_choice> prompt_butcher_menu_choice(
    Character &u,
    const butcher_tile_candidates &cand,
    const std::vector<std::pair<map_stack::iterator, int>> &disassembly_stacks,
    const std::vector<std::pair<map_stack::iterator, int>> &salvage_stacks,
    const std::vector<std::pair<std::int64_t, std::string>> &frozen_targets )
{
    const int MAX_ITEM = max_item_in_square;
    const int MULTISALVAGE = MAX_ITEM + 1;
    const int MULTIBUTCHER = MAX_ITEM + 2;
    const int MULTIDISASSEMBLE_ONE = MAX_ITEM + 3;
    const int MULTIDISASSEMBLE_ALL = MAX_ITEM + 4;
    const int SHATTER_FROZEN = MAX_ITEM + 5;
    const int NUM_BUTCHER_ACTIONS = MAX_ITEM + 6;

    std::vector<butcher_menu_entry> entries;
    std::string menu_prompt = _( "Choose corpse to butcher / item to disassemble" );
    if( std::any_of( cand.corpses.begin(), cand.corpses.end(),
    []( const map_stack::iterator & corpse ) {
    return corpse->has_flag( flag_FROZEN );
    } ) ) {
        menu_prompt += "\n";
        menu_prompt += _( "Frozen corpses need a metal saw and take longer to cut apart.  "
                          "Thaw them before bleeding, field dressing, skinning or dissection." );
    }
    if( !frozen_targets.empty() ) {
        entries.push_back( { SHATTER_FROZEN, 'f', false,
                             _( "Smash a nearby frozen creature (wield a hammer, ice axe, pickaxe or heavy bludgeon)" ), {} } );
    }
    size_t i = 0;
    add_corpses( entries, cand.corpses, i );
    add_disassemblables( entries, u, disassembly_stacks, i );
    if( cand.salvage_iuse && !cand.salvageables.empty() ) {
        add_salvagables( entries, u.world(), salvage_stacks, i, *cand.salvage_iuse );
    }
    if( cand.corpses.size() > 1 ) {
        entries.push_back( { MULTIBUTCHER, 'b', false, _( "Butcher everything" ), std::string() } );
    }
    if( disassembly_stacks.size() > 1 ||
        ( disassembly_stacks.size() == 1 && disassembly_stacks.front().second > 1 ) ) {
        int time_to_disassemble_once = 0;
        int time_to_disassemble_recursive = 0;
        for( const auto &stack : disassembly_stacks ) {
            const recipe uncraft_recipe = stack.first->typeId() == itype_disassembly
                                          ? ccb::domains::items::get_making( *stack.first )
                                          : recipe_dictionary::get_uncraft( stack.first->typeId() );
            time_to_disassemble_once += uncraft_recipe.time_to_craft_moves(
                                            u, {}, recipe_time_flag::ignore_proficiencies ) * stack.second;
            item tmp_disassembly( uncraft_recipe.result(), calendar::now( u.world() ), 1 );
            const item &recursive_item = stack.first->typeId() == itype_disassembly
                                         ? tmp_disassembly : *stack.first;
            time_to_disassemble_recursive += ccb::domains::items::get_recursive_disassemble_moves(
                                                 recursive_item, u ) * stack.second;
        }
        entries.push_back( { MULTIDISASSEMBLE_ONE, 'D', false, _( "Disassemble everything once" ),
                             to_string_clipped( u.world(), time_duration::from_moves( time_to_disassemble_once ) ) } );
        entries.push_back( { MULTIDISASSEMBLE_ALL, 'd', false, _( "Disassemble everything recursively" ),
                             to_string_clipped( u.world(), time_duration::from_moves( time_to_disassemble_recursive ) ) } );
    }
    if( cand.salvage_iuse && cand.salvageables.size() > 1 ) {
        int time_to_salvage = 0;
        for( const auto &stack : salvage_stacks ) {
            time_to_salvage += cand.salvage_iuse->time_to_cut_up( *stack.first ) * stack.second;
        }
        entries.push_back( { MULTISALVAGE, 'z', false, _( "Cut up everything" ),
                             to_string_clipped( u.world(), time_duration::from_moves( time_to_salvage ) ) } );
    }

    std::vector<ccb::protocol::ChoiceOption> options;
    options.reserve( entries.size() );
    for( const butcher_menu_entry &entry : entries ) {
        options.push_back( { std::to_string( entry.retval ), entry.label, true } );
    }
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                u.world(),
                ccb::protocol::ChoiceSpec::select_one(
                    "game::butcher", menu_prompt, std::move( options ) ) );
    int chosen_ret = -1;
    if( ans != nullptr && !ans->cancelled ) {
        if( ans->selected_index && *ans->selected_index >= 0 &&
            static_cast<size_t>( *ans->selected_index ) < entries.size() ) {
            chosen_ret = entries[*ans->selected_index].retval;
        } else if( !ans->selected_id.empty() ) {
            for( const butcher_menu_entry &entry : entries ) {
                if( std::to_string( entry.retval ) == ans->selected_id ) {
                    chosen_ret = entry.retval;
                    break;
                }
            }
        }
    }
    if( chosen_ret < 0 || chosen_ret >= NUM_BUTCHER_ACTIONS ) {
        return std::nullopt;
    }

    const size_t ret = static_cast<size_t>( chosen_ret );
    if( ret >= static_cast<size_t>( MULTISALVAGE ) &&
        ret < static_cast<size_t>( NUM_BUTCHER_ACTIONS ) ) {
        return butcher_menu_choice{ butcher_menu_kind::other, static_cast<int>( ret ) };
    }
    if( ret < cand.corpses.size() ) {
        return butcher_menu_choice{ butcher_menu_kind::corpse, static_cast<int>( ret ) };
    }
    if( ret < cand.corpses.size() + disassembly_stacks.size() ) {
        return butcher_menu_choice{ butcher_menu_kind::disassemble, static_cast<int>( ret - cand.corpses.size() ) };
    }
    if( ret < cand.corpses.size() + disassembly_stacks.size() + salvage_stacks.size() ) {
        return butcher_menu_choice{
            butcher_menu_kind::salvage,
            static_cast<int>( ret - cand.corpses.size() - disassembly_stacks.size() )
        };
    }
    debugmsg( "Invalid butchery index: %d", ret );
    return std::nullopt;
}

void execute_butcher_choice(
    Character &u, map &here, const tripoint_bub_ms &pos,
    butcher_tile_candidates &cand,
    const std::vector<std::pair<map_stack::iterator, int>> &disassembly_stacks,
    const std::vector<std::pair<map_stack::iterator, int>> &salvage_stacks,
    const std::vector<std::pair<std::int64_t, std::string>> &frozen_targets,
    const butcher_menu_choice &choice )
{
    const int MAX_ITEM = max_item_in_square;
    const int MULTISALVAGE = MAX_ITEM + 1;
    const int MULTIBUTCHER = MAX_ITEM + 2;
    const int MULTIDISASSEMBLE_ONE = MAX_ITEM + 3;
    const int MULTIDISASSEMBLE_ALL = MAX_ITEM + 4;
    const int SHATTER_FROZEN = MAX_ITEM + 5;

    const auto butcher_selected = [&]( const std::vector<item_location> &targets,
    butcher_type action ) {
        std::vector<butchery_selection> selected;
        if( query_butchery_selection( u, targets, action, selected ) &&
            !( u.world() != nullptr && u.world()->mp_hooks() != nullptr &&
               u.world()->mp_hooks()->client_start_butchery( *u.world(), selected ) ) ) {
            start_owned_butchery( u, selected );
        }
    };
    const auto salvage_selected = [&]( const std::vector<item_location> &targets, bool bulk ) {
        if( !cand.salvage_iuse || !cand.salvage_source ) {
            return;
        }
        item_activation_choices choices;
        if( !cand.salvage_iuse->confirm_salvage_choices( u, *cand.salvage_source, targets, bulk,
                choices ) ||
            !cand.salvage_source ) {
            return;
        }
        std::string method = "salvage";
        if( !( cand.salvage_source.world() != nullptr &&
               cand.salvage_source.world()->mp_hooks() != nullptr &&
               cand.salvage_source.world()->mp_hooks()->client_activate_item(
                   *cand.salvage_source.world(), cand.salvage_source,
                   method, std::nullopt, &choices ) ) ) {
            u.invoke_item( cand.salvage_source.get_item(), method, u.pos_bub(), u.get_moves(), &choices );
        }
    };

    switch( choice.kind ) {
        case butcher_menu_kind::other:
            if( choice.index == MULTISALVAGE ) {
                std::vector<item_location> targets;
                targets.reserve( cand.salvageables.size() );
                for( const map_stack::iterator &target : cand.salvageables ) {
                    targets.emplace_back( map_cursor( here, pos ), &*target );
                }
                salvage_selected( targets, true );
            } else if( choice.index == MULTIBUTCHER ) {
                if( const std::optional<butcher_type> bt = butcher_submenu( u, cand.corpses );
                    bt.has_value() ) {
                    std::vector<item_location> targets;
                    targets.reserve( cand.corpses.size() );
                    for( const map_stack::iterator &it : cand.corpses ) {
                        targets.emplace_back( map_cursor( here, pos ), &*it );
                    }
                    butcher_selected( targets, *bt );
                }
            } else if( choice.index == MULTIDISASSEMBLE_ONE ) {
                ccb::domains::character::disassemble_all( u, true );
            } else if( choice.index == MULTIDISASSEMBLE_ALL ) {
                ccb::domains::character::disassemble_all( u, false );
            } else if( choice.index == SHATTER_FROZEN ) {
                ccb::activities::shatter_frozen::prompt_and_start( u, frozen_targets );
            } else {
                debugmsg( "Invalid butchery type: %d", choice.index );
            }
            break;
        case butcher_menu_kind::corpse:
            if( const std::optional<butcher_type> bt = butcher_submenu( u, cand.corpses, choice.index );
                bt.has_value() ) {
                butcher_selected( { item_location( map_cursor( here, pos ), &*cand.corpses[choice.index] ) }, *bt );
            }
            break;
        case butcher_menu_kind::disassemble: {
            item *const target = &*disassembly_stacks[choice.index].first;
            ccb::domains::character::disassemble( u, item_location( map_cursor( here, pos ), target ), true );
            break;
        }
        case butcher_menu_kind::salvage: {
            item *const target = &*salvage_stacks[choice.index].first;
            salvage_selected( { item_location( map_cursor( here, pos ), target ) }, false );
            break;
        }
    }
}

} // namespace

namespace ccb::domains::game
{

void butcher( ccb::sim::WorldRuntime &wr, const std::optional<tripoint_bub_ms> &p )
{
    map &here = wr.current_map();
    Character &u = ccb::internal::game_split::sim_world_ref( wr ).u;
    if( u.body_state().controlling_vehicle ) {
        ccb::sim::messages::push( u.world(),  m_info, _( "You can't butcher while driving!" ) );
        return;
    }

    const tripoint_bub_ms pos = p.value_or( u.pos_bub() );
    const int factor = u.max_quality( qual_BUTCHER, pickup_range );
    const int factorD = u.max_quality( qual_CUT_FINE, pickup_range );
    const std::string no_knife_msg = _( "You don't have a butchering tool." );
    const std::string no_corpse_msg = _( "There are no corpses here to butcher." );

    if( here.has_flag( ter_furn_flag::TFLAG_SEALED, pos ) ) {
        if( ccb::domains::maps::sees_some_items( here, pos, u ) ) {
            ccb::sim::messages::push( u.world(),  m_info, _( "You can't access the items here." ) );
        } else {
            ccb::sim::messages::push( u.world(),  m_info, ( factor > INT_MIN ||
                                      factorD > INT_MIN ) ? no_corpse_msg : no_knife_msg );
        }
        return;
    }

    butcher_tile_candidates cand = collect_butcher_candidates( u, here, pos, factor, factorD );
    const std::vector<std::pair<std::int64_t, std::string>> frozen_targets =
                ccb::activities::shatter_frozen::collect_targets( u, here );
    if( cand.corpses.empty() && cand.disassembles.empty() && cand.salvageables.empty() &&
        frozen_targets.empty() ) {
        ccb::sim::messages::push( u.world(),  m_info, ( factor > INT_MIN ||
                                  factorD > INT_MIN ) ? no_corpse_msg : no_knife_msg );
        if( cand.first_item_without_tools ) {
            ccb::sim::messages::push( u.world(),  m_info,
                                      _( "You don't have the necessary tools to disassemble any items here." ) );
            const auto ret = ccb::domains::character::can_disassemble(
                                 u, *cand.first_item_without_tools, u.crafting_inventory() );
            if( !ret.success() ) {
                ccb::sim::messages::push( u.world(),  m_info, "%s", ret.c_str() );
            }
        }
        return;
    }

    if( Creature *hostile_critter = is_hostile_very_close( wr, true ); hostile_critter != nullptr ) {
        const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                    &wr,
                    ccb::protocol::ChoiceSpec::confirm(
                        "game::butcher_hostile",
                        string_format( _( "You see %s nearby!  Start butchering anyway?" ),
                                       hostile_critter->disp_name() ),
                        false ) );
        if( ans == nullptr || ans->cancelled || !ans->confirmed ) {
            return;
        }
    }

    const auto disassembly_stacks = generate_butcher_stack_display( cand.disassembles );
    const auto salvage_stacks = generate_butcher_stack_display( cand.salvageables );
    if( !frozen_targets.empty() && cand.corpses.empty() && disassembly_stacks.empty() &&
        salvage_stacks.empty() && !shatter_frozen_activity_actor::has_tool( u ) ) {
        ccb::activities::shatter_frozen::report_tool_failure( u );
        return;
    }
    const std::optional<butcher_menu_choice> choice =
        prompt_butcher_menu_choice( u, cand, disassembly_stacks, salvage_stacks, frozen_targets );
    if( !choice ) {
        return;
    }

    const int MULTIBUTCHER = max_item_in_square + 2;
    if( !ccb::domains::character::has_morale_to_craft( u ) ) {
        if( choice->kind == butcher_menu_kind::corpse ||
            ( choice->kind == butcher_menu_kind::other && choice->index == MULTIBUTCHER ) ) {
            ccb::sim::messages::push( u.world(),  m_info,
                                      _( "You are not in the mood and the prospect of guts and blood on your hands convinces you to turn away." ) );
        } else {
            ccb::sim::messages::push( u.world(),  m_info,
                                      _( "You are not in the mood and the prospect of work stops you before you begin." ) );
        }
        return;
    }

    const std::vector<Character *> helpers = ccb::domains::character::get_crafting_helpers( u );
    for( std::size_t i = 0; i < helpers.size() && i < 3; i++ ) {
        ccb::sim::messages::push( u.world(),  m_info, _( "%s helps with this task…" ),
                                  helpers[i]->get_name() );
    }
    execute_butcher_choice( u, here, pos, cand, disassembly_stacks, salvage_stacks, frozen_targets,
                            *choice );
}
pulp_data calculate_character_ability_to_pulp( ccb::sim::WorldRuntime &wr, const Character &you )
{
    pulp_data pd{};

    double pulp_power_bash = 1;

    // the idea was that roll_damage() gonna handle melee skills, but it doesn't care for skill, apparently?
    const std::pair<float, item> pair_bash = ccb::domains::character::get_best_weapon_by_damage_type(
                you,  damage_bash );
    pulp_power_bash = pair_bash.first;
    pd.bash_tool = item::nname( pair_bash.second.typeId() );

    if( pair_bash.second.has_flag( flag_MESSY ) || pair_bash.first > 40 ) {
        pd.mess_radius = 2;
    }

    // bash is good, but the rest physical damages can be useful also
    damage_instance di;
    ccb::domains::character::roll_damage( you,  damage_cut, false, di, true, pair_bash.second,
                                          attack_vector_id::NULL_ID(),
                                          sub_bodypart_str_id::NULL_ID(), 1.f, 0.f );

    ccb::domains::character::roll_damage( you,  damage_stab, false, di, true, pair_bash.second,
                                          attack_vector_id::NULL_ID(),
                                          sub_bodypart_str_id::NULL_ID(), 1.f, 0.f );

    for( const damage_unit &du : di ) {
        // potentially move it to json, if someone find necrotic mace +3 should pulp faster for some reason
        if( du.type == damage_cut ) {
            pulp_power_bash += du.amount / 3;
        } else if( du.type == damage_stab ) {
            pulp_power_bash += du.amount / 6;
        }
    }

    const double weight_factor = units::to_kilogram( you.get_weight() ) / 10;
    const double athletic_factor = std::min( 9.0f, you.get_skill_level( skill_swimming ) + 3 );
    const int strength_factor = you.get_str() / 2;
    // stomp deliver about 5000-13000 N of force, beginner boxer deal 2500 N of force in it's punch
    // ballpark of 13 damage for untrained human vs 30+ for highly trained person of average weight
    const double pulp_power_stomps = athletic_factor + weight_factor + strength_factor;

    // if no tool is bashy enough, use only stomps
    // if stomps are too weak, use only bash
    // if roughly same, use both
    float bash_factor = 0.0;
    if( pulp_power_bash < pulp_power_stomps * 0.5 ) {
        bash_factor = pulp_power_stomps;
        pd.stomps_only = true;
    } else if( pulp_power_stomps < pulp_power_bash * 0.5 ) {
        bash_factor = pulp_power_bash;
        pd.weapon_only = true;
    } else {
        bash_factor = std::max( pulp_power_stomps, pulp_power_bash );
    }

    add_msg_debug( debugmode::DF_ACTIVITY,
                   "you: %s\nbash weapon: %s\nfinal pulp_power_bash: %s\npulp_power_stomps: %s\n",
                   you.identity().name.c_str(), pair_bash.second.type->id.c_str(), pair_bash.first, pulp_power_bash,
                   pulp_power_stomps, bash_factor );

    bash_factor = std::pow( bash_factor, 1.8f );

    const item &best_cut = ccb::domains::character::best_item_with_quality( you,  qual_BUTCHER );
    if( ccb::domains::items::get_quality( best_cut,  qual_BUTCHER ) > 5 ) {
        pd.can_cut_precisely = true;
        pd.cut_tool = item::nname( best_cut.typeId() );
    }

    const item &best_pry = ccb::domains::character::best_item_with_quality( you,  qual_PRY );
    if( ccb::domains::items::get_quality( best_pry,  qual_PRY ) > 0 ) {
        pd.can_pry_armor = true;
        pd.pry_tool = item::nname( best_pry.typeId() );
    }

    add_msg_debug( debugmode::DF_ACTIVITY,
                   "final bash factor: %s, butcher tool name: %s, prying tool name (if used): %s",
                   bash_factor, pd.cut_tool, pd.pry_tool );

    const float skill_factor = std::sqrt( 2 + std::max(
            you.get_skill_level( skill_survival ),
            you.get_skill_level( skill_firstaid ) ) );

    pd.nominal_pulp_power = bash_factor * skill_factor * ( pd.can_cut_precisely ? 1 : 0.85 );

    add_msg_debug( debugmode::DF_ACTIVITY, "final pulp_power: %s", pd.nominal_pulp_power );

    // since we are trying to depict pulping as more involved than you Isaac Clarke the corpse 100% of time,
    // we would assume there is some time between attacks, where you try to reach some sweet spot,
    // cut the part with a knife, or plain rest because you are not athletic enough
    // REGEN_RATE + 1 purely to prevent you regening all of your stamina in the process + apply muscle strain when it be implemented
    pd.pulp_effort = options_manager::get_option<float>( wr.options(),
                     "PLAYER_BASE_STAMINA_REGEN_RATE" ) + 1;

    return pd;
}

pulp_data calculate_pulpability( ccb::sim::WorldRuntime &wr, const Character &you,
                                 const mtype &corpse_mtype )
{
    pulp_data pd = calculate_character_ability_to_pulp( wr, you );

    return calculate_pulpability( wr, you, corpse_mtype, pd );
}

pulp_data calculate_pulpability( ccb::sim::WorldRuntime & /*wr*/, const Character &you,
                                 const mtype &corpse_mtype, pulp_data pd )
{
    // potentially make a new var and stash all this calculations in corpse

    double pow_factor;
    if( corpse_mtype.size == creature_size::huge ) {
        pow_factor = 1.2;
    } else if( corpse_mtype.size == creature_size::large ) {
        pow_factor = 1.1;
    } else {
        pow_factor = 1;
    }

    float corpse_volume = units::to_liter( corpse_mtype.volume );
    // in seconds
    int time_to_pulp = std::max( 1.0, ( std::pow( corpse_volume,
                                        pow_factor ) * 100 ) / pd.nominal_pulp_power );
    // in seconds also
    // 30 seconds for human body volume of 62.5L, scale from this
    int min_time_to_pulp = std::max( 1.0, 10 * corpse_volume / 62.5 );

    if( corpse_mtype.has_flag( mon_flag_PULP_PRYING ) ) {
        time_to_pulp *= pd.can_pry_armor ? 1.25 : 1.7;
    }
    pd.pulp_power = ( std::pow( corpse_volume, pow_factor ) * 100 ) / time_to_pulp;

    if( !corpse_mtype.families.families.empty() ) {
        float wp_known = 0;
        for( const weakpoint_family &wf : corpse_mtype.families.families ) {
            if( you.has_proficiency( wf.proficiency ) ) {
                ++wp_known;
            } else if( !pd.unknown_prof.has_value() ) {
                pd.unknown_prof = wf.proficiency;
            }
        }
        time_to_pulp *= 1.25 - 0.5 * wp_known / corpse_mtype.families.families.size();
    }

    if( time_to_pulp < min_time_to_pulp ) {
        pd.time_to_pulp = min_time_to_pulp;
        pd.pulp_power = pd.time_to_pulp / ( std::pow( corpse_volume, pow_factor ) * 100 );
    } else {
        pd.time_to_pulp = time_to_pulp;
    }

    return pd;
}

bool can_pulp_corpse( ccb::sim::WorldRuntime &wr, const Character &you, const mtype &corpse_mtype )
{
    return can_pulp_corpse( wr, calculate_pulpability( wr, you, corpse_mtype ) );
}

bool can_pulp_corpse( ccb::sim::WorldRuntime & /*wr*/, const pulp_data &pd )
{
    return pd.time_to_pulp < 3600;
}

bool can_pulp_acid_corpse( ccb::sim::WorldRuntime &wr, const Character &you,
                           const mtype &corpse_mtype )
{
    if( &you == &ccb::internal::game_split::sim_world_ref( wr ).u &&
        !options_manager::get_option<bool>( wr.options(), "ACID_DANGER_WARNING" ) ) {
        return true;
    }
    const bool acid_immune = you.is_immune_damage( damage_acid ) ||
                             you.is_immune_field( fd_acid );
    return !( corpse_mtype.bloodType().obj().has_acid && !acid_immune );
}

} // namespace ccb::domains::game
