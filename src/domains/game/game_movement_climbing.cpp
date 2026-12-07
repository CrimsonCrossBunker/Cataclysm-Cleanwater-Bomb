#include "domains/game/game_internal.h"
#include "domains/game/world_ops.h"
#include "sim/session/viewport_presentation_port.h"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <optional>
#include <string>
#include <utility>

#include "domains/game/action.h"
#include "domains/items/auto_pickup.h"
#include "domains/character/avatar_action.h"
#include "domains/camp/basecamp.h"
#include "domains/character/bodypart.h"
#include "domains/crafting/butchery.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/character_martial_arts.h"
#include "domains/movement/climbing.h"
#include "domains/map/clzones.h"
#include "domains/systems/color.h"
#include "domains/computer/computer.h"
#include "domains/dialogue/condition.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/current_map.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/systems/debug_capture.h"
#include "domains/systems/enums.h"
#include "domains/systems/event_bus.h"
#include "domains/npc/faction.h"
#include "domains/items/fault.h"
#include "domains/map/field.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json-inl.h"
#include "domains/systems/game_constants.h"
#include "domains/map/gates.h"
#include "domains/iexamine/iexamine.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"
#include "domains/items/inventory.h"
#include "protocol/command.h"
#include "sim/prompts/movement_prompt_port.h"
#include "domains/items/item_activation.h"
#include "domains/items/item_category.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_search.h"
#include "domains/items/item_stack.h"
#include "domains/items/item_wakeup.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/systems/json.h"
#include "domains/map/level_cache.h"
#include "domains/map/line.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_selector.h"
#include "domains/map/map_viewpoint.h"
#include "domains/map/mapbuffer.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/missions/mission.h"
#include "domains/systems/mod_manager.h"
#include "domains/creatures/monster.h"
#include "sim/world/world_session_hooks.h"
#include "domains/worldgen/north_america.h"
#include "domains/npc/npc.h"
#include "domains/npc/npctrade.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/map/pathfinding.h"
#include "domains/items/pickup.h"
#include "domains/map/power_network.h"
#include "domains/systems/profession.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe.h"
#include "domains/systems/rng.h"
#include "domains/systems/safe_reference.h"
#include "domains/creatures/scent_map.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "activities/tool_activity_target.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_appliance.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/movement/vertical_movement.h"
#include "domains/game/viewer.h"
#include "domains/items/visitable.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/movement/walking.h"
#include "domains/combat/weakpoint.h"
#include "domains/worldgen/weather.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/map_world_ops.h"
#include "domains/game/sim_world.h"

static const character_modifier_id character_modifier_slip_prevent_mod( "slip_prevent_mod" );
static const climbing_aid_id climbing_aid_default( "default" );
static const flag_id json_flag_LEVITATION( "LEVITATION" );
static const flag_id json_flag_WATERWALKING( "WATERWALKING" );
static const json_character_flag json_flag_CLIMB_FLYING( "CLIMB_FLYING" );
static const proficiency_id proficiency_prof_parkour( "prof_parkour" );
static const trait_id trait_BADKNEES( "BADKNEES" );

namespace ccb::domains::game
{

float slip_down_chance( ccb::sim::WorldRuntime &wr, game_climb_maneuver maneuver,
                        climbing_aid_id aid_id, bool show_chance_messages )
{
    return slip_down_chance( wr, ccb::internal::game_split::sim_world_ref( wr ).u, maneuver, aid_id,
                             show_chance_messages );
}

float slip_down_chance( ccb::sim::WorldRuntime &, const Character &who, game_climb_maneuver,
                        climbing_aid_id aid_id, bool show_chance_messages )
{
    if( aid_id.is_null() ) {
        // The NULL climbing aid ID may be passed as a default argument.
        aid_id = climbing_aid_default;
    }

    const climbing_aid &aid = aid_id.obj();

    float slip = 100.0f;

    const bool parkour = who.has_proficiency( proficiency_prof_parkour );
    const bool badknees = who.has_trait( trait_BADKNEES );
    bool climb_flying = who.has_flag( json_flag_CLIMB_FLYING );

    // If you're levitating or flying, there's nothing to slip on
    if( climb_flying ) {
        slip = 0;
    }

    if( parkour && badknees ) {
        if( show_chance_messages ) {
            who.add_msg_if_player( m_info,
                                   _( "Your skill in parkour makes up for your bad knees while climbing." ) );
        }
    } else if( who.has_proficiency( proficiency_prof_parkour ) ) {
        slip /= 2;
        if( show_chance_messages ) {
            who.add_msg_if_player( m_info, _( "Your skill in parkour makes it easier to climb." ) );
        }
    } else if( who.has_trait( trait_BADKNEES ) ) {
        slip *= 2;
        if( show_chance_messages ) {
            who.add_msg_if_player( m_info, _( "Your bad knees make it difficult to climb." ) );
        }
    }

    add_msg_debug( debugmode::DF_GAME, "Slip chance after proficiency/trait modifiers %.0f%%", slip );

    // Climbing is difficult with wet hands and feet.
    float wet_penalty = 1.0f;
    bool wet_feet = false;
    bool wet_hands = false;

    for( const bodypart_id &bp : who.get_all_body_parts_of_type( bp_type::foot,
            get_body_part_flags::primary_type ) ) {
        if( who.get_part_wetness( bp ) > 0 && !climb_flying ) {
            add_msg_debug( debugmode::DF_GAME, "Foot %s %.1f wet", body_part_name( bp ),
                           who.get_part( bp )->get_wetness_percentage() );
            wet_feet = true;
            wet_penalty += who.get_part( bp )->get_wetness_percentage() / 2;
        }
    }

    for( const bodypart_id &bp : who.get_all_body_parts_of_type( bp_type::hand,
            get_body_part_flags::primary_type ) ) {
        if( who.get_part_wetness( bp ) > 0 && !climb_flying ) {
            add_msg_debug( debugmode::DF_GAME, "Hand %s %.1f wet", body_part_name( bp ),
                           who.get_part( bp )->get_wetness_percentage() );
            wet_hands = true;
            wet_penalty += who.get_part( bp )->get_wetness_percentage() / 2;
        }
    }
    if( show_chance_messages ) {
        if( wet_feet && wet_hands ) {
            who.add_msg_if_player( m_info, _( "Your wet hands and feet make it harder to climb." ) );
        } else if( wet_feet ) {
            who.add_msg_if_player( m_info, _( "Your wet feet make it harder to climb." ) );
        } else if( wet_hands ) {
            who.add_msg_if_player( m_info, _( "Your wet hands make it harder to climb." ) );
        }
    }

    // Apply wetness penalty
    slip *= wet_penalty;

    add_msg_debug( debugmode::DF_GAME, "Slip chance after wetness penalty %.0f%%", slip );

    ///\EFFECT_DEX decreases chances of slipping while climbing
    ///\EFFECT_STR decreases chances of slipping while climbing
    /// Not using arm strength since lifting score comes into play later
    slip /= std::max( 1, who.get_dex() + who.get_str() );

    add_msg_debug( debugmode::DF_GAME, "Slip chance after stat modifiers %.0f%%", slip );

    // Apply limb score penalties - grip, arm strength and footing are all relevant
    slip /= ccb::domains::character::get_modifier( who,  character_modifier_slip_prevent_mod );
    add_msg_debug( debugmode::DF_GAME, "Slipping chance after limb scores %.0f%%", slip );

    // Being weighed down makes it easier for you to slip.
    double weight_ratio = static_cast<double>( units::to_gram( who.weight_carried() ) ) /
                          units::to_gram(
                              who.weight_capacity() );
    slip += roll_remainder( who.world(),  8.0 * weight_ratio );
    add_msg_debug( debugmode::DF_GAME, "Weight ratio %.2f, slip chance %.0f%%", weight_ratio,
                   slip );

    // Decreasing stamina makes you slip up more often
    const float stamina_ratio = static_cast<float>( who.get_stamina() ) / who.get_stamina_max();
    if( stamina_ratio < 0.8 ) {
        slip /= std::max( stamina_ratio, .1f );

        if( show_chance_messages ) {
            if( stamina_ratio > 0.6 ) {
                who.add_msg_if_player( m_info, _( "You are winded, which makes climbing harder." ) );
            } else if( stamina_ratio > 0.4 ) {
                who.add_msg_if_player( m_info, _( "You are out of breath, which makes climbing much harder." ) );
            } else if( stamina_ratio > 0.2 ) {
                who.add_msg_if_player( m_info,
                                       _( "You can't catch your breath, which makes it much more difficult to climb." ) );
            } else {
                who.add_msg_if_player( m_info, _( "You feel faint and can't keep your balance." ) );
            }
        }
    }
    add_msg_debug( debugmode::DF_GAME, "Stamina ratio %.2f, slip chance %.0f%%",
                   stamina_ratio, slip );

    if( show_chance_messages ) {
        if( weight_ratio >= 1 ) {
            who.add_msg_if_player( m_info, _( "Your carried weight tries to drag you down." ) );
        } else if( weight_ratio > .75 ) {
            who.add_msg_if_player( m_info, _( "You strain to climb with the weight of your possessions." ) );
        } else if( weight_ratio > .5 ) {
            who.add_msg_if_player( m_info,
                                   _( "You feel the weight of your luggage makes it more difficult to climb." ) );
        } else if( weight_ratio > .25 ) {
            who.add_msg_if_player( m_info, _( "Your carried weight makes it a little harder to climb." ) );
        }
    }

    // Affordances (other than ledge) may reduce slip chance, even below zero.
    slip += aid.slip_chance_mod;
    if( show_chance_messages ) {
        if( aid.slip_chance_mod >= 0 ) {
            // TODO allow for a message specific to the climbing aid?
            who.add_msg_if_player( m_info, _( "There's nothing here to help you climb." ) );
        }
    }

    add_msg_debug( debugmode::DF_GAME, "After affordance modifier, final slip chance %.0f%%",
                   slip );

    return slip;
}

bool slip_down( ccb::sim::WorldRuntime &wr, game_climb_maneuver maneuver,
                climbing_aid_id aid_id, bool show_chance_messages )
{
    return slip_down( wr, ccb::internal::game_split::sim_world_ref( wr ).u, maneuver, aid_id,
                      show_chance_messages );
}

bool slip_down( ccb::sim::WorldRuntime &wr, Character &who, game_climb_maneuver maneuver,
                climbing_aid_id aid_id, bool show_chance_messages )
{
    const character_action_guard lifetime( who );
    if( !lifetime ) {
        return true;
    }
    map &here = wr.current_map();

    float slip = slip_down_chance( wr, who, maneuver, aid_id, show_chance_messages );

    if( ccb::sim::random::ratio( who.world(),  slip, 100 ) ) {
        who.add_msg_if_player( m_bad, _( "You slip while climbing and fall down." ) );
        if( slip >= 100 ) {
            who.add_msg_if_player( m_bad, _( "Climbing is impossible in your current state." ) );
        }
        // Check for traps and gravity if climbing up or down.
        if( maneuver != game_climb_maneuver::over_obstacle ) {
            ccb::domains::maps::creature_on_trap( here,  who );
            if( lifetime ) {
                who.gravity_check();
            }
        }
        return true;
    }
    return false;
}
void climb_down( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &examp )
{
    map &here = wr.current_map();
    const tripoint_abs_ms abs_examp = here.get_abs( examp );
    if( wr.mp_hooks() != nullptr &&
        wr.mp_hooks()->client_query_vertical_move(
            wr, -1,
            ccb::protocol::world_coord{ abs_examp.x(), abs_examp.y(), abs_examp.z() } ) ) {
        return;
    }
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    if( const auto choice = query_climb_down( sw.u, here, examp ) ) {
        execute_vertical_move( sw.u, here, *choice );
    }
}

void climb_down_using( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &examp,
                       climbing_aid_id aid_id, bool deploy_affordance )
{
    climb_down_using( wr, ccb::internal::game_split::sim_world_ref( wr ).u, examp, aid_id,
                      deploy_affordance, false );
}

bool can_climb_down_using( ccb::sim::WorldRuntime &wr, Character &who,
                           const tripoint_bub_ms &examp, climbing_aid_id aid_id )
{
    map &here = wr.current_map();
    if( !aid_id.is_valid() || !here.inbounds( examp ) || who.posz() != examp.z() ||
        square_dist( who.pos_bub().xy(), examp.xy() ) > 1 ||
        !ccb::domains::maps::valid_move( here,  who.pos_bub(), examp, false, true ) ) {
        return false;
    }
    const climbing_aid &aid = aid_id.obj();
    const climbing_aid::condition_list conditions = climbing_aid::detect_conditions( who, examp );
    const climbing_aid::aid_list available = climbing_aid::list_all( conditions );
    if( std::none_of( available.begin(), available.end(), [&]( const climbing_aid * entry ) {
    return entry->id == aid_id;
} ) ) {
        return false;
    }
    const climbing_aid::fall_scan fall( wr, examp );
    const int height = ccb::internal::game_split::effective_vehicle_ladder_climb_height( aid,
        conditions, aid.down.max_height );
    return fall.height > 0 && height > 0 &&
           ( !aid.down.deploys_furniture() ||
             fall.height_until_furniture >= std::min( fall.height, height ) ) &&
           ( aid.down.allow_remaining_height || height >= fall.height );
}

std::optional<std::string> climb_down_prompt( ccb::sim::WorldRuntime &wr, Character &you,
        const tripoint_bub_ms &examp, climbing_aid_id aid_id )
{
    const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( you.world() ) );
    if( !can_climb_down_using( wr, you, examp, aid_id ) ) {
        return std::nullopt;
    }
    const climbing_aid &aid = aid_id.obj();
    map &here = wr.current_map();
    const climbing_aid::fall_scan fall( wr, examp );
    const climbing_aid::condition_list conditions = climbing_aid::detect_conditions( you, examp );
    const int effective_max_height = ccb::internal::game_split::effective_vehicle_ladder_climb_height(
                                         aid, conditions,
                                         aid.down.max_height );
    const int effective_easy_climb_back_up =
        ccb::internal::game_split::effective_vehicle_ladder_climb_height( aid, conditions,
            aid.down.easy_climb_back_up );
    int estimated_climb_cost = ccb::domains::character::climbing_cost( you,  tripoint_bub_ms( fall.pos_bottom() ), examp );
    const float fall_mod = you.fall_damage_mod();
    add_msg_debug( debugmode::DF_IEXAMINE, "Climb cost %d", estimated_climb_cost );
    add_msg_debug( debugmode::DF_IEXAMINE, "Fall damage modifier %.2f", fall_mod );

    std::string query;

    // The most common query reads as follows:
    //   It [seems somewhat risky] to climb down like this.
    //   Falling [would hurt].
    //   You [probably won't be able to climb back up].
    //   Climb down the rope?

    // Calculate chance of slipping.  Prints possible causes to log.
    float slip_chance = slip_down_chance( wr, you, game_climb_maneuver::down, aid_id, false );

    // Roughly estimate damage if we should fall.
    int damage_estimate = 10 * fall.height;
    if( damage_estimate <= 30 ) {
        damage_estimate *= fall_mod;
    } else {
        damage_estimate *= std::pow( fall_mod, 30.f / damage_estimate );
    }

    // Rough messaging about safety.  "seems safe" can leave a 1-2% chance unlike "perfectly safe".
    bool levitating = you.has_flag( json_flag_LEVITATION );
    bool seems_perfectly_safe = slip_chance < -5 && effective_max_height >= fall.height;
    if( !levitating ) {
        if( seems_perfectly_safe ) {
            query = _( "It <color_green>seems perfectly safe</color> to climb down like this." );
        } else if( slip_chance < 3 ) {
            query = _( "It <color_green>seems safe</color> to climb down like this." );
        } else if( slip_chance < 8 ) {
            query = _( "It <color_yellow>seems a bit tricky</color> to climb down like this." );
        } else if( slip_chance < 20 ) {
            query = _( "It <color_yellow>seems somewhat risky</color> to climb down like this." );
        } else if( slip_chance < 50 ) {
            query = _( "It <color_red>seems very risky</color> to climb down like this." );
        } else if( slip_chance < 80 ) {
            query = _( "It <color_pink>looks like you'll slip</color> if you climb down like this." );
        } else {
            query = _( "It <color_pink>doesn't seem possible to climb down safely</color>." );
        }
    }

    if( !seems_perfectly_safe && !levitating ) {
        std::string hint_fall_damage;
        if( damage_estimate >= 100 ) {
            hint_fall_damage = _( "Falling <color_pink>would kill you</color>." );
        } else if( damage_estimate >= 60 ) {
            hint_fall_damage = _( "Falling <color_pink>could cripple or kill you</color>." );
        } else if( damage_estimate >= 30 ) {
            hint_fall_damage = _( "Falling <color_pink>would break bones.</color>." );
        } else if( damage_estimate >= 15 ) {
            hint_fall_damage = _( "Falling <color_red>would hurt badly</color>." );
        } else if( damage_estimate >= 5 ) {
            hint_fall_damage = _( "Falling <color_red>would hurt</color>." );
        } else {
            hint_fall_damage = _( "Falling <color_green>wouldn't hurt much</color>." );
        }
        query += "\n";
        query += hint_fall_damage;
    }

    if( fall.height > effective_max_height && !levitating ) {
        // Warn the player that they will fall even after a successful climb
        int remaining_height = fall.height - effective_max_height;
        query += "\n";
        query += string_format( n_gettext(
                                    "Even if you climb down safely, you will fall <color_yellow>at least %d story</color>.",
                                    "Even if you climb down safely, you will fall <color_red>at least %d stories</color>.",
                                    remaining_height ), remaining_height );
    }

    // Certain climbing aids make it easy to climb back up, usually by making furniture.
    if( effective_easy_climb_back_up >= fall.height ) {
        estimated_climb_cost = 50;
    }

    // Note, this easy_climb_back_up can be set by factors other than the climbing aid.
    bool easy_climb_back_up = false;
    std::string hint_climb_back;
    if( !levitating ) {
        if( estimated_climb_cost <= 0 ) {
            hint_climb_back = _( "You <color_red>probably won't be able to climb back up</color>." );
        } else if( estimated_climb_cost < 200 ) {
            hint_climb_back = _( "You <color_green>should be easily able to climb back up</color>." );
            easy_climb_back_up = true;
        } else {
            hint_climb_back = _( "You <color_yellow>may have problems trying to climb back up</color>." );
        }
        query += "\n";
        query += hint_climb_back;
    }

    if( here.dangerous_field_at( fall.pos_bottom() ) ) {
        for( const std::pair<const field_type_id, field_entry> &danger_field : here.field_at(
                 fall.pos_bottom() ) ) {
            if( danger_field.first->is_dangerous() ) {
                query += "\n";
                query += string_format(
                             _( "There appears to be a dangerous <color_red>%s</color> at your destination." ),
                             danger_field.second.name() );
            }
        }
    }

    std::string query_prompt = _( "Climb down?" );
    if( !aid.down.confirm_text.empty() ) {
        query_prompt = aid.down.confirm_text.translated();
    }
    query += "\n\n";
    query += query_prompt;

    add_msg_debug( debugmode::DF_GAME, "Generated climb_down prompt for the player." );
    add_msg_debug( debugmode::DF_GAME, "Slip chance %d / est damage %d", slip_chance, damage_estimate );
    add_msg_debug( debugmode::DF_GAME, "We can descend %d / total height %d", effective_max_height,
                   fall.height );

    if( levitating || ( seems_perfectly_safe && easy_climb_back_up ) ) {
        return std::string();
    }
    return string_format( query, here.disp_name( fall.pos_furniture_or_floor() ) );
}

} // namespace ccb::domains::game

namespace
{

bool consume_climb_down_aid( Character &you, const climbing_aid &aid,
                             const character_action_guard &lifetime,
                             const tripoint_abs_ms &ledge_position, bool &aid_paid )
{
    if( aid_paid ) {
        return true;
    }
    const auto still_at_ledge = [&]() {
        return lifetime && you.pos_abs() == ledge_position;
    };
    if( aid.base_condition.cat == climbing_aid::category::item && aid.base_condition.uses_item > 0 ) {
        const itype_id type( aid.base_condition.flag );
        const int needed = aid.base_condition.uses_item;
        if( !you.has_amount( type, needed ) ) {
            return false;
        }
        auto used = you.use_amount( type, needed );
        const int consumed = std::accumulate( used.begin(), used.end(), 0,
        []( int count, const item & entry ) {
            return count + entry.count();
        } );
        if( !still_at_ledge() ) {
            return false;
        }
        if( consumed != needed ) {
            for( item &entry : used ) {
                you.i_add_or_drop( entry );
                if( !still_at_ledge() ) {
                    return false;
                }
            }
            return false;
        }
        aid_paid = true;
        for( item &entry : used ) {
            ccb::domains::items::spill_contents( entry, you );
            if( !still_at_ledge() ) {
                return false;
            }
        }
    }
    aid_paid = true;
    return true;
}

void finalize_climb_down( ccb::sim::WorldRuntime &wr, Character &you, map &here,
                          const climbing_aid &aid,
                          const character_action_guard &lifetime,
                          const tripoint_abs_ms &ledge_position, bool &aid_paid,
                          int descended_levels )
{
    // Non-deploying aids retain their successful-climb payment timing.
    if( !consume_climb_down_aid( you, aid, lifetime, ledge_position, aid_paid ) ||
        !lifetime || you.pos_abs() != ledge_position ) {
        return;
    }
    // Pre-descent message.
    if( !aid.down.msg_after.empty() ) {
        you.add_msg_if_player( aid.down.msg_after.translated() );
    }

    // You ride the ride, you pay the tithe.
    if( aid.down.cost.damage > 0 ) {
        you.apply_damage( nullptr, bodypart_id( "torso" ), aid.down.cost.damage );
    }
    if( !lifetime ) {
        return;
    }
    if( aid.down.cost.pain > 0 ) {
        you.mod_pain( aid.down.cost.pain );
    }
    if( aid.down.cost.kcal > 0 ) {
        you.mod_stored_kcal( -aid.down.cost.kcal );
    }
    if( aid.down.cost.thirst > 0 ) {
        you.mod_thirst( aid.down.cost.thirst );
    }

    // vertical_move with force=true triggers traps at the end of the move.
    ccb::domains::game::vertical_move( wr, you, -descended_levels, true );
    if( !lifetime ) {
        return;
    }

    if( here.has_flag( ter_furn_flag::TFLAG_DEEP_WATER, you.pos_bub() ) ) {
        if( you.has_flag( json_flag_WATERWALKING ) ) {
            you.add_msg_if_player( _( "You climb down and stand on the water's surface." ) );
        } else {
            ccb::domains::character::set_underwater( you, true );
            ccb::domains::game::water_affect_items( wr, you );
            you.add_msg_if_player( _( "You climb down and dive underwater." ) );
        }
    }
}

} // namespace

namespace ccb::domains::game
{

void climb_down_using( ccb::sim::WorldRuntime &wr, Character &you, const tripoint_bub_ms &examp,
                       climbing_aid_id aid_id, bool /*deploy_affordance*/, bool confirmed )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    const character_action_guard lifetime( you );
    if( !lifetime || ( &you != &sw.u && !confirmed ) ||
        !can_climb_down_using( wr, you, examp, aid_id ) ) {
        return;
    }
    const tripoint_abs_ms origin = you.pos_abs();
    const auto at_origin = [&]() {
        return lifetime && you.pos_abs() == origin;
    };
    const climbing_aid &aid = aid_id.obj();

    map &here = wr.current_map();

    if( !at_origin() || !can_climb_down_using( wr, you, examp, aid_id ) ) {
        // Can't move horizontally to the ledge
        return;
    }

    // Scan the height of the drop and what's in the way.
    const climbing_aid::fall_scan fall( wr, examp );
    const climbing_aid::condition_list conditions = climbing_aid::detect_conditions( you, examp );
    const int effective_max_height = ccb::internal::game_split::effective_vehicle_ladder_climb_height(
                                         aid, conditions,
                                         aid.down.max_height );
    if( ccb::internal::game_split::is_vehicle_ladder_aid( aid ) && effective_max_height <= 0 ) {
        you.add_msg_if_player( _( "You can't reach that vehicle climbing aid." ) );
        return;
    }

    const float fall_mod = you.fall_damage_mod();
    if( !confirmed ) {
        const auto prompt = climb_down_prompt( wr, you, examp, aid_id );
        if( !prompt ) {
            return;
        }
        if( !prompt->empty() && &you == &sw.u ) {
            const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                    &wr,
                    ccb::protocol::ChoiceSpec::confirm( "game::climb_down", *prompt, false ) );
            if( ans == nullptr || ans->cancelled || !ans->confirmed ) {
                return;
            }
        }
    }
    // If player is grabbed, trapped, or somehow otherwise movement-impeded, try to break free only after confirmation
    if( !you.move_effects( false ) ) {
        // move_effects determined we could not move, waste all moves
        if( lifetime ) {
            you.set_moves( 0 );
        }
        return;
    }
    if( !at_origin() || !can_climb_down_using( wr, you, examp, aid_id ) ) {
        return;
    }
    ccb::domains::character::set_activity_level( you, ACTIVE_EXERCISE );
    float weary_mult = 1.0f / ccb::domains::character::exertion_adjusted_move_multiplier( you,
                       ACTIVE_EXERCISE );

    you.mod_moves( -to_moves<int>( 1_seconds + 1_seconds * fall_mod ) * weary_mult );
    you.setpos( here, examp, false );

    if( !lifetime ) {
        return;
    }
    // Pre-descent message.
    if( !aid.down.msg_before.empty() ) {
        you.add_msg_if_player( aid.down.msg_before.translated() );
    }

    // Pay for a deployed aid before publishing its first furniture tile. A later
    // slip must not leave both a usable rope ladder and its unconsumed item.
    bool aid_paid = false;
    const tripoint_abs_ms ledge_position = you.pos_abs();
    const auto still_at_ledge = [&]() {
        return lifetime && you.pos_abs() == ledge_position;
    };

    // Descent: perform one slip check per level.
    tripoint_bub_ms descent_pos = here.get_bub( ledge_position );
    for( int i = 0; i < fall.height && i < effective_max_height; ++i ) {
        if( slip_down( wr, you, game_climb_maneuver::down, aid_id, false ) ) {
            // The player has slipped and probably fallen.
            return;
        }
        if( !still_at_ledge() ) {
            return;
        }
        descent_pos = here.get_bub( ledge_position + tripoint_rel_ms( 0, 0, -i - 1 ) );
        if( !here.inbounds( descent_pos ) ) {
            return;
        }
        if( aid.down.deploys_furniture() ) {
            if( here.has_furn( descent_pos ) ||
                !consume_climb_down_aid( you, aid, lifetime, ledge_position, aid_paid ) ) {
                return;
            }
            // Item callbacks may have changed the map or occupied this tile.
            descent_pos = here.get_bub( ledge_position + tripoint_rel_ms( 0, 0, -i - 1 ) );
            if( !here.inbounds( descent_pos ) || here.has_furn( descent_pos ) ) {
                return;
            }
            here.furn_set( descent_pos, aid.down.deploy_furn );
            if( !still_at_ledge() ) {
                return;
            }
        }
    }

    const int descended_levels = ledge_position.z() - descent_pos.z();
    add_msg_debug( debugmode::DF_IEXAMINE, "Safe movement down %d Z-levels", descended_levels );

    finalize_climb_down( wr, you, here, aid, lifetime, ledge_position, aid_paid, descended_levels );
}

} // namespace ccb::domains::game

namespace ccb::internal::game_split
{

bool slip_down( Character &who, const bool climbing_up, const climbing_aid_id &aid )
{
    if( ccb::sim::WorldRuntime *const world = who.world() ) {
        return ccb::domains::game::slip_down(
                   *world, who, climbing_up ? game_climb_maneuver::up : game_climb_maneuver::down, aid );
    }
    return false;
}

std::optional<tripoint_bub_ms> find_or_make_stairs( Character &who, map &here, const int z_after,
        bool &rope_ladder, const bool peeking, const tripoint_bub_ms &pos,
        const vertical_move_choices *const choices )
{
    ccb::sim::WorldRuntime *const world = who.world() != nullptr ? who.world() : here.world();
    if( world != nullptr ) {
        return ccb::domains::game::find_or_make_stairs(
                   *world, who, here, z_after, rope_ladder, peeking, pos, choices );
    }
    return std::nullopt;
}

void draw_sprint_trail_anim( const tripoint_bub_ms &oldpos, const char *const anim_id,
                             const char *const glyph )
{
    ccb::sim::session::draw_async_anim(
        { oldpos.x(), oldpos.y(), oldpos.z() }, anim_id, glyph,
        { c_light_gray.to_color_pair_index(), c_light_gray.is_bold(), c_light_gray.is_blink() } );
}

bool is_tileset_isometric()
{
    return ccb::sim::session::is_tileset_isometric();
}

void draw_hit_mon( const tripoint_bub_ms &dest_loc, const monster &critter, const bool dead,
                   const int dam_dealt, Character *const attacker )
{
    ccb::sim::session::draw_hit_mon(
        { dest_loc.x(), dest_loc.y(), dest_loc.z() }, critter, dead, dam_dealt, attacker );
}

void open_npc_menu( npc &np )
{
    if( ccb::sim::WorldRuntime *const world = np.world() ) {
        ccb::domains::game::npc_menu( *world, np );
    }
}

void moving_vehicle_dismount( Character &who, const tripoint_bub_ms &dest_loc )
{
    if( ccb::sim::WorldRuntime *const world = who.world() ) {
        ccb::domains::game::moving_vehicle_dismount( *world, who, dest_loc );
    }
}

} // namespace ccb::internal::game_split
