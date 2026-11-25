#include <cata_scope_helpers.h>
#include <item_uid.h>
#include <ret_val.h>
#include <safe_reference.h>
#include <tool_activity_target.h>
#include <type_id.h>
#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>

#include "activity_actor_definitions.h"
#include "activity_handlers.h"
#include "ammo.h"
#include "arc_furnace.h"
#include "autoclave.h"
#include "avatar.h"
#include "basecamp.h"
#include "bionic_activation.h"
#include "bionics.h"
#include "bodypart.h"
#include "cached_options.h"
#include "calendar.h"
#include "cata_utility.h"
#include "charcoal_kiln.h"
#include "character.h"
#include "character_action_guard.h"
#include "color.h"
#include "condition.h"
#include "construction.h"
#include "coordinates.h"
#include "core/ui_prompt_hook.h"
#include "craft_command.h"
#include "craft_reservation.h"
#include "crafting.h"
#include "crafting_enums.h"
#include "creature.h"
#include "creature_tracker.h"
#include "damage.h"
#include "debug.h"
#include "deployed_furniture.h"
#include "dialogue.h"
#include "dialogue_helpers.h"
#include "effect.h"
#include "effect_on_condition.h"
#include "enums.h"
#include "event.h"
#include "event_bus.h"
#include "faction.h"
#include "farming.h"
#include "fermentation_vessel.h"
#include "field_type.h"
#include "finite_water.h"
#include "fireplace.h"
#include "flag.h"
#include "flat_set.h" // IWYU pragma: keep
#include "fungal_effects.h"
#include "furniture_reload.h"
#include "game.h"
#include "game_constants.h"
#include "game_inventory.h"
#include "handle_liquid.h"
#include "harvest.h"
#include "iexamine.h"
#include "input_context.h"
#include "input_enums.h"
#include "input_popup.h"
#include "inventory.h"
#include "item.h"
#include "item_components.h"
#include "item_consumption.h"
#include "item_location.h"
#include "item_source.h"
#include "item_unload.h"
#include "itype.h"
#include "tool_activity_target.h"
#include "terrain_examine.h"
#include "iuse.h"
#include "iuse_actor.h"
#include "keg.h"
#include "liquid_transfer.h"
#include "lua_platform_hooks.h"
#include "lua_platform_runtime.h"
#include "magic_teleporter_list.h"
#include "map.h"
#include "map_iterator.h"
#include "map_scale_constants.h"
#include "map_selector.h"
#include "mapdata.h"
#include "memory_fast.h"
#include "messages.h"
#include "mill.h"
#include "mission_companion.h"
#include "mp_client_conn.h"
#include "mp_inventory_activity.h"
#include "mtype.h"
#include "mutation.h"
#include "npc.h"
#include "npc_class.h"
#include "omdata.h"
#include "options.h"
#include "output.h"
#include "overmap.h"
#include "overmap_ui.h"
#include "overmapbuffer.h"
#include "pimpl.h"
#include "player_activity.h"
#include "point.h"
#include "recipe.h"
#include "requirements.h"
#include "rng.h"
#include "safecracking.h"
#include "smoking_rack.h"
#include "sounds.h"
#include "stook.h"
#include "string_formatter.h"
#include "talker.h"  // IWYU pragma: keep
#include "temp_crafting_inventory.h"
#include "tileray.h"
#include "timed_event.h"
#include "translation.h"
#include "translations.h"
#include "trap.h"
#include "try_parse_integer.h"
#include "ui_manager.h"
#include "uilist.h"
#include "uistate.h"
#include "units.h"
#include "units_utility.h"
#include "value_ptr.h"
#include "vehicle.h"
#include "vehicle_selector.h"
#include "vertical_movement.h"
#include "visitable.h"
#include "vpart_position.h"
#include "vpart_range.h"
#include "weather.h"
#include "weather_type.h"

#include "domains/iexamine/iexamine_internal.h"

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
    if( !who.is_avatar() || !cata_mp::client_terrain_examine( choice ) ) {
        execute_terrain_examine( who, here, choice );
    }
}

void submit_safe_interaction( Character &who, map &here, const safe_interaction &choice )
{
    if( !who.is_avatar() || !cata_mp::client_safe_interaction( choice ) ) {
        execute_safe_interaction( who, here, choice, activity_execution::local );
    }
}

void submit_farming_choice( Character &who, const farming_command &command )
{
    if( who.is_avatar() && cata_mp::client_farming_command( command ) ) {
        return;
    }
    execute_farming_command( who, command );
}

bool query_pick( Character &who, const tripoint_bub_ms &target )
{
    if( !who.is_avatar() ) {
        // NPCs already decided to harvest via address_needs.
        return true;
    }

    map &here = get_map();
    const harvest_id harvest = here.get_harvest( target );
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

    if( who.is_avatar() ) {
        const std::optional<bool> ans = ccb::core::try_headless_confirm_yn(
                                            "iexamine::query_pick", query_string );
        if( ans ? !*ans : !query_yn( query_string ) ) {
            iexamine::none( who, target );
            return false;
        }
    }

    return true;
}

void add_firestarter( item *it, std::multimap<int, safe_reference<item>> &firestarters,
                      Character &you, const tripoint_bub_ms &examp )
{
    const use_function *usef = it->type->get_use( "firestarter" );
    const auto *actor = usef ? dynamic_cast<const firestarter_actor *>( usef->get_actor_ptr() ) :
                        nullptr;
    if( actor && actor->can_use( you, *it, &get_map(), examp ).success() ) {
        firestarters.emplace( actor->moves_cost_fast, it->get_safe_reference() );
    }
}


void submit_smoking_rack_choice( Character &who, map &here,
                                 const smoking_rack::command &command )
{
    if( !who.is_avatar() || !cata_mp::client_smoking_rack_command( command ) ) {
        smoking_rack::execute( who, here, command );
    }
}

void pick_firestarter_and_fire( Character &you, const tripoint_bub_ms &examp,
                                firestarter_actor::start_type st )
{
    map &here = get_map();
    const character_action_guard lifetime( you );
    const auto context = here.get_context_reference();
    const tripoint_abs_ms origin = you.pos_abs();
    const auto observed = tool_activity_target::capture( here, here.get_abs( examp ) );
    const auto still_at_station = [&]() {
        return lifetime && context && you.pos_abs() == origin && observed.matches( here );
    };
    std::string f_name = here.furnname( examp );

    if( !you.has_charges( itype_fire, 1 ) ) {
        add_msg( _( "This %s is ready to be fired, but you have no fire source." ), f_name );
        return;
    } else {
        const std::string fire_prompt = string_format( _( "Fire the %s?" ), f_name );
        const std::optional<bool> fire_ans = ccb::core::try_headless_confirm_yn(
                "iexamine::firestarter_fire", fire_prompt );
        if( ( fire_ans ? !*fire_ans : !query_yn( fire_prompt ) ) || !still_at_station() ) {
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
                                        you.enough_power_for( bio_lighter );

    bool use_cbm = false;

    // Query to use a CBM over another firestarter only if the firestarters list isn't empty.
    if( has_bionic_firestarter && !firestarters.empty() ) {
        const std::string cbm_prompt = _( "Use a CBM to start a fire" );
        const std::optional<bool> cbm_ans = ccb::core::try_headless_confirm_yn(
                                                "iexamine::firestarter_cbm", cbm_prompt );
        use_cbm = cbm_ans ? *cbm_ans : query_yn( cbm_prompt );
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
            const auto *actor = usef ? dynamic_cast<const firestarter_actor *>( usef->get_actor_ptr() ) :
                                nullptr;
            if( !actor ) {
                continue;
            }
            you.add_msg_if_player( _( "You attempt to start a fire with your %s…" ), it->tname() );
            const ret_val<void> can_use = actor->can_use( you, *it, &get_map(), examp );
            if( can_use.success() ) {
                std::string method = "firestarter";
                if( you.is_avatar() && cata_mp::is_client_mode() ) {
                    cata_mp::client_activate_item( locate_cutting_tool( you, *it ), method, observed.position );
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
        if( !you.is_avatar() || !cata_mp::client_kiln_command( command ) ) {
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
    map &here = get_map();
    for( const tripoint_bub_ms &couch_loc : here.points_in_radius( autodoc_loc, 1 ) ) {
        if( here.has_flag_furn( ter_furn_flag::TFLAG_AUTODOC_COUCH, couch_loc ) ) {
            adjacent_couch = true;
            couch_pos = couch_loc;
            if( you.pos_bub() == couch_loc ) {
                return you;
            }
            for( const npc *e : g->allies() ) {
                if( e->pos_bub() == couch_loc ) {
                    return  *g->critter_by_id<Character>( e->getID() );
                }
            }
        }
    }
    return null_patient;
}

Character &operator_present( Character &you, const tripoint_bub_ms &autodoc_loc,
                             Character &null_patient )
{
    map &here = get_map();
    for( const tripoint_bub_ms &loc : here.points_in_radius( autodoc_loc, 1 ) ) {
        if( !here.has_flag_furn( ter_furn_flag::TFLAG_AUTODOC_COUCH, loc ) ) {
            if( you.pos_bub() == loc ) {
                return you;
            }
            for( const npc *e : g->allies() ) {
                if( e->pos_bub() == loc ) {
                    return  *g->critter_by_id<Character>( e->getID() );
                }
            }
        }
    }
    return null_patient;
}

item &cyborg_on_couch( const tripoint_bub_ms &couch_pos, item &null_cyborg )
{
    for( item &it : get_map().i_at( couch_pos ) ) {
        if( it.typeId() == itype_bot_broken_cyborg || it.typeId() == itype_bot_prototype_cyborg ) {
            return it;
        }
        if( it.typeId() == itype_corpse ) {
            if( it.get_mtype()->id == mon_broken_cyborg || it.get_mtype()->id == mon_prototype_cyborg ) {
                return it;
            }
        }
    }
    return null_cyborg;
}

Character &best_installer( Character &you, Character &null_player, int difficulty )
{
    std::vector< std::pair<int, int>> ally_chances;
    ally_chances.reserve( g->allies().size() );
    for( size_t i = 0; i < g->allies().size() ; i ++ ) {
        std::pair<int, int> ally_skill;
        const npc *e = g->allies()[ i ];

        Character &ally = *g->critter_by_id<Character>( e->getID() );
        ally_skill.second = i;
        ally_skill.first = bionic_success_chance( true, -1, difficulty, ally );
        ally_chances.push_back( ally_skill );
    }
    std::sort( ally_chances.begin(), ally_chances.end(), [&]( const std::pair<int, int> &lhs,
    const std::pair<int, int> &rhs ) {
        return rhs.first < lhs.first;
    } );
    int player_cos = bionic_success_chance( true, -1, difficulty, you );
    avatar &player_character = get_avatar();
    for( size_t i = 0; i < g->allies().size() ; i ++ ) {
        if( ally_chances[ i ].first > player_cos ) {
            const npc *e = g->allies()[ ally_chances[ i ].second ];
            Character &ally = *g->critter_by_id<Character>( e->getID() );
            if( e->has_effect( effect_sleep ) ) {
                const std::string sleep_prompt = string_format(
                                                     //~ %1$s is the name of the ally
                                                     _( "<color_white>%1$s is asleep, but has a <color_green>%2$d<color_white> chance of success compared to your <color_red>%3$d<color_white> chance of success.  Continue with a higher risk of failure?</color>" ),
                                                     ally.disp_name(), ally_chances[i].first, player_cos );
                const std::optional<bool> sleep_ans = ccb::core::try_headless_confirm_yn(
                        "iexamine::autodoc_asleep_operator", sleep_prompt );
                if( sleep_ans ? !*sleep_ans : !player_character.query_yn( sleep_prompt ) ) {
                    return null_player;
                } else {
                    continue;
                }
            }
            //~ %1$s is the name of the ally
            add_msg( _( "%1$s will perform the operation with a %2$d chance of success." ), ally.disp_name(),
                     ally_chances[i].first );
            return ally;
        } else {
            break;
        }
    }

    return you;
}

void notify_autodoc_notice( const std::string &msg )
{
    if( !ccb::core::try_headless_notify_popup( "iexamine::autodoc_notice", msg ) ) {
        popup( "%s", msg );
    } else {
        add_msg( m_info, "%s", msg );
    }
}

} // namespace ccb::internal::iexamine_split
