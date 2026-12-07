#include "domains/systems/cata_scope_helpers.h"
#include "domains/items/item_uid.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/safe_reference.h"
#include "activities/tool_activity_target.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <stdexcept>
#include <array>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

#include "activities/activity_actor_definitions.h"
#include "domains/items/ammo.h"
#include "domains/crafting/arc_furnace.h"
#include "domains/crafting/autoclave.h"
#include "domains/camp/basecamp.h"
#include "domains/character/bionic_activation.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/crafting/charcoal_kiln.h"
#include "domains/character/character.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/color.h"
#include "domains/dialogue/condition.h"
#include "domains/crafting/construction.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_command.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/crafting/crafting.h"
#include "domains/crafting/crafting_enums.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/map/deployed_furniture.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/character/effect.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/npc/faction.h"
#include "domains/crafting/farming.h"
#include "domains/crafting/fermentation_vessel.h"
#include "domains/map/field_type.h"
#include "domains/map/finite_water.h"
#include "domains/crafting/fireplace.h"
#include "domains/items/flag.h"
#include "domains/systems/flat_set.h" // IWYU pragma: keep
#include "domains/creatures/fungal_effects.h"
#include "domains/items/furniture_reload.h"
#include "domains/systems/game_constants.h"
#include "domains/items/game_inventory.h"
#include "domains/items/handle_liquid.h"
#include "domains/items/harvest.h"
#include "domains/iexamine/iexamine.h"
#include "domains/systems/input_enums.h"
#include "domains/items/inventory.h"
#include "domains/items/item_components.h"
#include "domains/items/item_consumption.h"
#include "domains/items/item_location.h"
#include "domains/items/item_source.h"
#include "domains/items/item_unload.h"
#include "domains/items/itype.h"
#include "activities/tool_activity_target.h"
#include "domains/iexamine/terrain_examine.h"
#include "domains/iuse/iuse.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/crafting/keg.h"
#include "domains/items/liquid_transfer.h"
#include "domains/systems/magic_teleporter_list.h"
#include "domains/map/map.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/messages.h"
#include "domains/crafting/mill.h"
#include "domains/missions/mission_companion.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/npc/npc_class.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/worldgen/overmap.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/map/point.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "domains/systems/safecracking.h"
#include "domains/crafting/smoking_rack.h"
#include "domains/systems/sounds.h"
#include "domains/crafting/stook.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"  // IWYU pragma: keep
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/map/tileray.h"
#include "domains/systems/timed_event.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/try_parse_integer.h"
#include "domains/systems/units.h"
#include "domains/systems/units_utility.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/movement/vertical_movement.h"
#include "domains/items/visitable.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_type.h"

#include "domains/iexamine/iexamine_internal.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/game/world_ops.h"
#include "domains/map/map_world_ops.h"
#include "protocol/command.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_session_hooks.h"
#include "sim/world/world_runtime.h"

namespace
{
map &target_map( const Character &who )
{
    if( who.world() != nullptr && who.world()->active_map_context() != nullptr ) {
        return who.world()->current_map();
    }
    throw std::logic_error( "iexamine character has no bound WorldRuntime map context" );
}

void collect_item_locs_recursive( const item_location &loc,
                                  const std::function<bool( const item_location & )> &filter,
                                  std::vector<item_location> &out,
                                  std::unordered_set<const item *> &seen )
{
    if( !loc ) {
        return;
    }
    item_location cur( loc );
    if( cur->is_null() ) {
        return;
    }
    const item *const ptr = &*cur;
    if( !seen.insert( ptr ).second ) {
        return;
    }
    if( !filter || filter( cur ) ) {
        out.push_back( cur );
    }
    for( item *child : cur->all_items_top() ) {
        if( child != nullptr && !child->is_null() ) {
            collect_item_locs_recursive( item_location( cur, child ), filter, out, seen );
        }
    }
}

std::vector<item_location> collect_nearby_item_locations(
    Character &you, map &here, int radius,
    const std::function<bool( const item_location & )> &filter,
    const std::vector<Character *> &extra_chars = {} )
{
    std::vector<item_location> out;
    std::unordered_set<const item *> seen;
    for( const item_location &loc : you.all_items_loc() ) {
        collect_item_locs_recursive( loc, filter, out, seen );
    }
    for( Character *extra : extra_chars ) {
        if( extra == nullptr || extra == &you ) {
            continue;
        }
        for( const item_location &loc : extra->all_items_loc() ) {
            collect_item_locs_recursive( loc, filter, out, seen );
        }
    }
    if( radius >= 0 ) {
        const tripoint_bub_ms origin = you.pos_bub( here );
        for( const map_cursor &mc : map_selector( here, origin, radius, true ) ) {
            for( item &it : here.i_at( mc.pos_bub() ) ) {
                collect_item_locs_recursive( item_location( mc, &it ), filter, out, seen );
            }
        }
        for( const vehicle_cursor &vc : vehicle_selector( here, origin, radius, true ) ) {
            for( item &it : vc.veh.get_items( vc.veh.part( vc.part ) ) ) {
                collect_item_locs_recursive( item_location( vc, &it ), filter, out, seen );
            }
        }
    }
    return out;
}
} // namespace

static const bionic_id bio_lighter( "bio_lighter" );
static const efftype_id effect_sleep( "sleep" );
static const itype_id itype_bot_broken_cyborg( "bot_broken_cyborg" );
static const itype_id itype_bot_prototype_cyborg( "bot_prototype_cyborg" );
static const itype_id itype_corpse( "corpse" );
static const itype_id itype_fire( "fire" );
static const mtype_id mon_broken_cyborg( "mon_broken_cyborg" );
static const mtype_id mon_prototype_cyborg( "mon_prototype_cyborg" );

namespace ccb::internal::iexamine_split
{

void submit_terrain_examine( Character &who, map &here,
                             const terrain_examine_selection &choice )
{
    if( !( who.world() != nullptr && &who == &who.world()->player() &&
           who.world()->mp_hooks() != nullptr ) ||
        !who.world()->mp_hooks()->client_terrain_examine( *who.world(), choice ) ) {
        execute_terrain_examine( who, here, choice );
    }
}

void submit_safe_interaction( Character &who, map &here, const safe_interaction &choice )
{
    if( !( who.world() != nullptr && &who == &who.world()->player() &&
           who.world()->mp_hooks() != nullptr ) ||
        !who.world()->mp_hooks()->client_safe_interaction( *who.world(), choice ) ) {
        execute_safe_interaction( who, here, choice, activity_execution::local );
    }
}

void submit_farming_choice( Character &who, const farming_command &command )
{
    if( who.world() != nullptr && &who == &who.world()->player() &&
        who.world()->mp_hooks() != nullptr &&
        who.world()->mp_hooks()->client_farming_command( *who.world(), command ) ) {
        return;
    }
    execute_farming_command( who, command );
}

bool query_pick( Character &who, const tripoint_bub_ms &target )
{
    if( !( who.world() != nullptr && &who == &who.world()->player() ) ) {
        // NPCs already decided to harvest via address_needs.
        return true;
    }

    map &here = target_map( who );
    const harvest_id harvest = ccb::domains::maps::get_harvest( here,  target );
    if( harvest.is_null() || harvest->empty() ) {
        who.add_msg_if_player( m_info,
                               _( "Nothing can be harvested from this plant in current season." ) );
        iexamine::none( who, target );
        return false;
    }

    std::string query_string;
    if( here.has_furn( target ) ) {
        query_string = string_format( _( "Pick %1$s?" ), here.furnname( target ) );
    } else {
        query_string = string_format( _( "Pick %1$s?" ), here.tername( target ) );
    }

    const std::optional<bool> pick_ans = query_confirm(
            who.world(), "iexamine::query_pick", query_string );
    if( !pick_ans ) {
        return false;
    }
    if( !*pick_ans ) {
        iexamine::none( who, target );
        return false;
    }

    return true;
}

void add_firestarter( item *it, std::multimap<int, safe_reference<item>> &firestarters,
                      Character &you, const tripoint_bub_ms &examp )
{
    const use_function *usef = it->type->get_use( "firestarter" );
    const iuse_actor *actor = usef ? usef->get_actor_ptr() : nullptr;
    if( actor && actor->is_firestarter() &&
        actor->can_use( you, *it, &target_map( you ), examp ).success() ) {
        firestarters.emplace( actor->firestarter_fast_moves(), it->get_safe_reference() );
    }
}


void submit_smoking_rack_choice( Character &who, map &here,
                                 const smoking_rack::command &command )
{
    if( !( who.world() != nullptr && &who == &who.world()->player() &&
           who.world()->mp_hooks() != nullptr ) ||
        !who.world()->mp_hooks()->client_smoking_rack_command( *who.world(), command ) ) {
        smoking_rack::execute( who, here, command );
    }
}

void pick_firestarter_and_fire( Character &you, const tripoint_bub_ms &examp,
                                firestarter_actor::start_type st )
{
    map &here = target_map( you );
    const character_action_guard lifetime( you );
    const auto context = here.get_context_reference();
    const tripoint_abs_ms origin = you.pos_abs();
    const auto observed = tool_activity_target::capture( here, here.get_abs( examp ) );
    const auto still_at_station = [&]() {
        return lifetime && context && you.pos_abs() == origin && observed.matches( here );
    };
    std::string f_name = here.furnname( examp );

    if( !you.has_charges( itype_fire, 1 ) ) {
        ccb::sim::messages::push( you.world(),
                                  _( "This %s is ready to be fired, but you have no fire source." ), f_name );
        return;
    } else {
        const std::string fire_prompt = string_format( _( "Fire the %s?" ), f_name );
        const std::optional<bool> fire_ans = query_confirm(
                you.world(), "iexamine::firestarter_fire", fire_prompt );
        if( !fire_ans || !*fire_ans || !still_at_station() ) {
            return;
        }
    }

    // Determine the fire starter to use.
    auto is_firestarter = []( const item & it ) {
        return it.has_flag( flag_FIRESTARTER ) || it.has_flag( flag_FIRE );
    };

    std::multimap<int, safe_reference<item>> firestarters;

    for( item *it : you.items_with( is_firestarter ) ) {
        add_firestarter( it, firestarters, you, examp );
    }

    const bool has_bionic_firestarter = you.has_bionic( bio_lighter ) &&
                                        ccb::domains::character::enough_power_for( you,  bio_lighter );

    bool use_cbm = false;

    // Query to use a CBM over another firestarter only if the firestarters list isn't empty.
    if( has_bionic_firestarter && !firestarters.empty() ) {
        const std::string cbm_prompt = _( "Use a CBM to start a fire" );
        const std::optional<bool> cbm_ans = query_confirm(
                you.world(), "iexamine::firestarter_cbm", cbm_prompt );
        if( !cbm_ans ) {
            return;
        }
        use_cbm = *cbm_ans;
    } else if( has_bionic_firestarter ) {
        use_cbm = true;
    }

    if( !still_at_station() ) {
        return;
    }
    // Try to start the smoking rack/kiln.
    if( !use_cbm ) {
        for( auto &firestarter : firestarters ) {
            item *it = firestarter.second.get();
            if( !it || !you.has_item( *it ) ) {
                continue;
            }
            const use_function *usef = it->type->get_use( "firestarter" );
            const iuse_actor *actor = usef ? usef->get_actor_ptr() : nullptr;
            if( !actor || !actor->is_firestarter() ) {
                continue;
            }
            you.add_msg_if_player( _( "You attempt to start a fire with your %s…" ), it->tname() );
            const ret_val<void> can_use = actor->can_use( you, *it, &here, examp );
            if( can_use.success() ) {
                std::string method = "firestarter";
                if( you.world() != nullptr && &you == &you.world()->player() &&
                    you.world()->mp_hooks() != nullptr &&
                    you.world()->mp_hooks()->is_client_mode( *you.world() ) ) {
                    you.world()->mp_hooks()->client_activate_item(
                        *you.world(), locate_cutting_tool( you, *it ), method,
                        ccb::protocol::world_coord{ observed.position.x(), observed.position.y(),
                                                    observed.position.z() },
                        nullptr );
                    return;
                }
                you.invoke_item( it, method, examp, you.get_moves() );
                return;
            } else {
                you.add_msg_if_player( m_bad, can_use.str() );
            }
        }
    } else if( st == firestarter_actor::start_type::KILN ) {
        const auto command = charcoal_kiln::capture( you, here, examp,
            charcoal_kiln::operation::fire_bionic );
        if( !( you.world() != nullptr && &you == &you.world()->player() &&
               you.world()->mp_hooks() != nullptr ) ||
            !you.world()->mp_hooks()->client_kiln_command( *you.world(), command ) ) {
            charcoal_kiln::execute( you, here, command );
        }
    } else {
        submit_smoking_rack_choice( you, here, smoking_rack::capture( you, here, examp,
                smoking_rack::operation::fire_bionic ) );
    }
}

Character &player_on_couch( Character &you, const tripoint_bub_ms &autodoc_loc,
                            Character &null_patient, bool &adjacent_couch, tripoint_bub_ms &couch_pos )
{
    map &here = target_map( you );
    const std::vector<npc *> allies = you.world() != nullptr ?
                                      ccb::domains::game::allies( *you.world() ) : std::vector<npc *>{};
    for( const tripoint_bub_ms &couch_loc : here.points_in_radius( autodoc_loc, 1 ) ) {
        if( here.has_flag_furn( ter_furn_flag::TFLAG_AUTODOC_COUCH, couch_loc ) ) {
            adjacent_couch = true;
            couch_pos = couch_loc;
            if( you.pos_bub() == couch_loc ) {
                return you;
            }
            for( npc *e : allies ) {
                if( e != nullptr && e->pos_bub() == couch_loc ) {
                    return *e;
                }
            }
        }
    }
    return null_patient;
}

Character &operator_present( Character &you, const tripoint_bub_ms &autodoc_loc,
                             Character &null_patient )
{
    map &here = target_map( you );
    const std::vector<npc *> allies = you.world() != nullptr ?
                                      ccb::domains::game::allies( *you.world() ) : std::vector<npc *>{};
    for( const tripoint_bub_ms &loc : here.points_in_radius( autodoc_loc, 1 ) ) {
        if( !here.has_flag_furn( ter_furn_flag::TFLAG_AUTODOC_COUCH, loc ) ) {
            if( you.pos_bub() == loc ) {
                return you;
            }
            for( npc *e : allies ) {
                if( e != nullptr && e->pos_bub() == loc ) {
                    return *e;
                }
            }
        }
    }
    return null_patient;
}

item &cyborg_on_couch( map &here, const tripoint_bub_ms &couch_pos, item &null_cyborg )
{
    for( item &it : here.i_at( couch_pos ) ) {
        if( it.typeId() == itype_bot_broken_cyborg || it.typeId() == itype_bot_prototype_cyborg ) {
            return it;
        }
        if( it.typeId() == itype_corpse ) {
            if( ccb::domains::items::get_mtype( it )->id == mon_broken_cyborg || ccb::domains::items::get_mtype( it )->id == mon_prototype_cyborg ) {
                return it;
            }
        }
    }
    return null_cyborg;
}

Character &best_installer( Character &you, Character &null_player, int difficulty )
{
    if( you.world() == nullptr ) {
        return you;
    }
    const std::vector<npc *> allies = ccb::domains::game::allies( *you.world() );
    std::vector< std::pair<int, int>> ally_chances;
    ally_chances.reserve( allies.size() );
    for( size_t i = 0; i < allies.size(); i++ ) {
        std::pair<int, int> ally_skill;
        npc *e = allies[i];
        Character &ally = *e;
        ally_skill.second = i;
        ally_skill.first = bionic_success_chance( true, -1, difficulty, ally );
        ally_chances.push_back( ally_skill );
    }
    std::sort( ally_chances.begin(), ally_chances.end(), [&]( const std::pair<int, int> &lhs,
    const std::pair<int, int> &rhs ) {
        return rhs.first < lhs.first;
    } );
    int player_cos = bionic_success_chance( true, -1, difficulty, you );
    Character &player_character = you.world()->player();
    for( size_t i = 0; i < allies.size(); i++ ) {
        if( ally_chances[i].first > player_cos ) {
            npc *e = allies[ally_chances[i].second];
            Character &ally = *e;
            if( e->has_effect( effect_sleep ) ) {
                const std::string sleep_prompt = string_format(
                                                     //~ %1$s is the name of the ally
                                                     _( "<color_white>%1$s is asleep, but has a <color_green>%2$d<color_white> chance of success compared to your <color_red>%3$d<color_white> chance of success.  Continue with a higher risk of failure?</color>" ),
                                                     ally.disp_name(), ally_chances[i].first, player_cos );
                const std::optional<bool> sleep_ans = query_actor_confirm(
                        player_character, "iexamine::autodoc_asleep_operator", sleep_prompt );
                if( !sleep_ans || !*sleep_ans ) {
                    return null_player;
                } else {
                    continue;
                }
            }
            //~ %1$s is the name of the ally
            ccb::sim::messages::push( you.world(),
                                      _( "%1$s will perform the operation with a %2$d chance of success." ), ally.disp_name(),
                                      ally_chances[i].first );
            return ally;
        } else {
            break;
        }
    }

    return you;
}

bool has_choice_answer( const ccb::sim::WorldRuntime *rt, std::string_view choice_id ) noexcept
{
    const ccb::sim::ChoiceSession *const session = ccb::sim::active_choice_session( rt );
    return session != nullptr && session->find_answer( choice_id ) != nullptr;
}

std::optional<bool> query_confirm( ccb::sim::WorldRuntime *rt, std::string choice_id,
                                   std::string prompt, bool cancelable )
{
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
            rt, ccb::protocol::ChoiceSpec::confirm(
                std::move( choice_id ), std::move( prompt ), cancelable ) );
    if( ans == nullptr || ans->cancelled ) {
        return std::nullopt;
    }
    return ans->confirmed;
}

std::optional<bool> query_actor_confirm( const Character &actor, std::string choice_id,
        std::string prompt, bool cancelable )
{
    ccb::sim::WorldRuntime *const rt = actor.world();
    if( rt == nullptr || rt->primary_character() != &actor ) {
        return false;
    }
    return query_confirm( rt, std::move( choice_id ), std::move( prompt ), cancelable );
}

int query_menu_index( ccb::sim::WorldRuntime *rt, std::string choice_id,
                      std::string prompt, std::vector<ccb::protocol::ChoiceOption> options,
                      bool cancelable )
{
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
            rt, ccb::protocol::ChoiceSpec::select_one(
                std::move( choice_id ), std::move( prompt ), options, cancelable ) );
    if( ans == nullptr || ans->cancelled ) {
        return -1;
    }
    if( ans->selected_index.has_value() ) {
        const int idx = *ans->selected_index;
        if( idx >= 0 && static_cast<size_t>( idx ) < options.size() && options[idx].enabled ) {
            return idx;
        }
    }
    if( !ans->selected_id.empty() ) {
        for( size_t i = 0; i < options.size(); ++i ) {
            if( options[i].id == ans->selected_id && options[i].enabled ) {
                return static_cast<int>( i );
            }
        }
    }
    return -1;
}

std::string query_menu_id( ccb::sim::WorldRuntime *rt, std::string choice_id,
                           std::string prompt, std::vector<ccb::protocol::ChoiceOption> options,
                           bool cancelable )
{
    const int idx = query_menu_index( rt, std::move( choice_id ), std::move( prompt ),
                                      std::move( options ), cancelable );
    return idx >= 0 ? options[idx].id : std::string();
}

item_location query_nearby_or_inv_item(
    Character &you, map &here, const std::string &choice_id, const std::string &title,
    int radius, const std::string &none_message,
    const std::function<bool( const item_location & )> &filter,
    bool auto_pick_single,
    const std::function<bool( const item_location & )> &enabled_filter,
    std::vector<Character *> extra_chars )
{
    const std::vector<item_location> candidates = collect_nearby_item_locations(
                you, here, radius, filter, extra_chars );
    if( candidates.empty() ) {
        if( !none_message.empty() ) {
            ccb::sim::messages::push( you.world(), m_info, "%s", none_message );
        }
        return {};
    }
    if( auto_pick_single && candidates.size() == 1 &&
        ( !enabled_filter || enabled_filter( candidates.front() ) ) ) {
        return candidates.front();
    }
    std::vector<ccb::protocol::ChoiceOption> options;
    options.reserve( candidates.size() );
    for( size_t i = 0; i < candidates.size(); ++i ) {
        const item_location &cand = candidates[i];
        const bool enabled = !enabled_filter || enabled_filter( cand );
        const std::string label = string_format( "%s (%s)", cand->tname(), cand.describe( &you ) );
        options.push_back( { std::to_string( i ), label, enabled } );
    }
    const int idx = query_menu_index( you.world(), choice_id, title, std::move( options ), true );
    if( idx < 0 || static_cast<size_t>( idx ) >= candidates.size() ) {
        return {};
    }
    return candidates[idx];
}

drop_locations query_nearby_or_inv_items_multi(
    Character &you, map &here, const std::string &choice_id, const std::string &title,
    int radius, const std::string &none_message,
    const std::function<bool( const item_location & )> &filter )
{
    const std::vector<item_location> candidates = collect_nearby_item_locations(
                you, here, radius, filter );
    if( candidates.empty() ) {
        if( !none_message.empty() ) {
            ccb::sim::messages::push( you.world(), m_info, "%s", none_message );
        }
        return {};
    }
    std::vector<ccb::protocol::ChoiceOption> options;
    options.reserve( candidates.size() );
    for( size_t i = 0; i < candidates.size(); ++i ) {
        const item_location &cand = candidates[i];
        const std::string label = string_format( "%s (%s)", cand->tname(), cand.describe( &you ) );
        options.push_back( { std::to_string( i ), label, true } );
    }
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
            you.world(), ccb::protocol::ChoiceSpec::select_many(
                choice_id, title, std::move( options ), true ) );
    if( ans == nullptr || ans->cancelled ) {
        return {};
    }
    drop_locations out;
    std::unordered_set<int> picked;
    for( const int idx : ans->selected_indices ) {
        if( idx < 0 || static_cast<size_t>( idx ) >= candidates.size() ) {
            continue;
        }
        if( !picked.insert( idx ).second ) {
            continue;
        }
        const item_location &cand = candidates[idx];
        const int qty = cand->count_by_charges() ? cand->count() : 1;
        out.emplace_back( cand, qty );
    }
    return out;
}

ccb::domains::items::ItemReloadOption query_select_ammo(
    Character &you, const item_location &target, const std::string &choice_id )
{
    std::vector<item::reload_option> ammo_list;
    you.list_ammo( target, ammo_list, false );
    if( ammo_list.empty() ) {
        ccb::sim::messages::push( you.world(), m_info, "%s",
                                  _( "You have nothing valid to reload with." ) );
        return {};
    }
    std::vector<ccb::protocol::ChoiceOption> options;
    options.reserve( ammo_list.size() );
    for( size_t i = 0; i < ammo_list.size(); ++i ) {
        const item::reload_option &opt = ammo_list[i];
        const std::string label = opt.ammo
                                  ? string_format( "%s (%s)", opt.ammo->tname(), opt.ammo.describe( &you ) )
                                  : std::string();
        options.push_back( { std::to_string( i ), label, static_cast<bool>( opt ) } );
    }
    const int idx = query_menu_index( you.world(), choice_id, _( "Reload with" ),
                                      std::move( options ), true );
    if( idx < 0 || static_cast<size_t>( idx ) >= ammo_list.size() ) {
        return {};
    }
    return ammo_list[idx];
}

} // namespace ccb::internal::iexamine_split
