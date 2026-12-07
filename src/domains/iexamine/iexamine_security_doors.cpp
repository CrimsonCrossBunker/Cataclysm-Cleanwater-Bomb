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
#include <utility>

#include "activities/activity_actor_definitions.h"
#include "domains/items/ammo.h"
#include "domains/crafting/arc_furnace.h"
#include "domains/crafting/autoclave.h"
#include "domains/camp/basecamp.h"
#include "domains/character/bionic_activation.h"
#include "domains/character/bionics.h"
#include "domains/character/player_session_state.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/crafting/charcoal_kiln.h"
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
#include "domains/vehicles/vehicle_selector.h"
#include "domains/movement/vertical_movement.h"
#include "domains/items/visitable.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_type.h"

#include "domains/iexamine/iexamine_internal.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "sim/world/world_session_hooks.h"
#include "sim/world/world_runtime.h"
#include "domains/game/game_types.h"
#include "domains/game/world_ops.h"

namespace
{
map &target_map( const Character &who )
{
    if( who.world() != nullptr && who.world()->active_map_context() != nullptr ) {
        return who.world()->current_map();
    }
    throw std::logic_error( "iexamine character has no bound WorldRuntime map context" );
}
} // namespace

static const character_modifier_id character_modifier_obstacle_climb_mod( "obstacle_climb_mod" );
static const climbing_aid_id climbing_aid_furn_CLIMBABLE( "furn_CLIMBABLE" );
static const faction_id faction_robofac( "robofac" );
static const itype_id itype_foodperson_mask( "foodperson_mask" );
static const itype_id itype_foodperson_mask_on( "foodperson_mask_on" );
static const itype_id itype_id_science( "id_science" );
static const npc_class_id NC_BALTHAZAR_INTERCOM( "NC_BALTHAZAR_INTERCOM" );
static const npc_class_id NC_ROBOFAC_INTERCOM( "NC_ROBOFAC_INTERCOM" );
static const proficiency_id proficiency_prof_parkour( "prof_parkour" );
static const quality_id qual_DIG( "DIG" );
static const quality_id qual_HACK( "HACK" );
static const ter_str_id ter_t_card_reader_broken( "t_card_reader_broken" );
static const ter_str_id ter_t_door_metal_c( "t_door_metal_c" );
static const ter_str_id ter_t_door_metal_locked( "t_door_metal_locked" );
static const ter_str_id ter_t_door_metal_o( "t_door_metal_o" );
static const trait_id trait_AMORPHOUS( "AMORPHOUS" );
static const trait_id trait_ARACHNID_ARMS_OK( "ARACHNID_ARMS_OK" );
static const trait_id trait_BADKNEES( "BADKNEES" );
static const trait_id trait_BURROW( "BURROW" );
static const trait_id trait_BURROWLARGE( "BURROWLARGE" );
static const trait_id trait_ILLITERATE( "ILLITERATE" );
static const trait_id trait_INSECT_ARMS_OK( "INSECT_ARMS_OK" );
static const trait_id trait_INTERCOM_OPERATOR( "INTERCOM_OPERATOR" );

/**
 * Open gate.
 */
void iexamine::controls_gate( Character &you, const tripoint_bub_ms &examp )
{
    const std::string prompt_msg = string_format( _( "Use the %s?" ),
        target_map( you ).tername( examp ) );
    const std::optional<bool> gate_ans = ccb::internal::iexamine_split::query_confirm(
            you.world(), "iexamine::controls_gate", prompt_msg );
    if( !gate_ans ) {
        return;
    }
    if( !*gate_ans ) {
        none( you, examp );
        return;
    }
    if( you.world() != nullptr ) {
        ccb::domains::game::open_gate( *you.world(), examp );
    }
}

bool iexamine::can_hack( Character &you )
{
    if( you.has_trait( trait_ILLITERATE ) ) {
        ccb::sim::messages::push( you.world(),  _( "You cannot read!" ) );
        return false;
    }
    item &best_hacking = ccb::domains::character::best_item_with_quality( you,  qual_HACK );
    if( best_hacking.is_null() || !ccb::domains::items::ammo_sufficient( *(item_location{you, &best_hacking}),  &you ) ) {
        ccb::sim::messages::push( you.world(),  _( "You don't have a hacking tool with enough charges!" ) );
        return false;
    }
    return true;
}

bool iexamine::try_start_hacking( Character &you, const tripoint_bub_ms &examp )
{
    map &here = target_map( you );

    if( !can_hack( you ) ) {
        return false;
    } else {
        item_location hacking_tool = item_location{you, &ccb::domains::character::best_item_with_quality( you,  qual_HACK )};
        ccb::domains::items::consume_tool_uses( *(hacking_tool),  1, here, hacking_tool.pos_bub( here ), &you );
        you.assign_activity( hacking_activity_actor( hacking_tool ) );
        you.mind().activity.placement = here.get_abs( examp );
        return true;
    }
}

void iexamine::cardreader_robofac( Character &you, const tripoint_bub_ms &examp )
{
    itype_id card_type = itype_id_science;
    const std::string swipe_prompt = _( "Swipe your ID card?" );
    if( you.has_amount( card_type, 1 ) ) {
        const std::optional<bool> swipe_ans = ccb::internal::iexamine_split::query_confirm(
                you.world(), "iexamine::cardreader_robofac", swipe_prompt );
        if( !swipe_ans ) {
            return;
        }
        if( *swipe_ans ) {
            you.mod_moves( -100 );
            you.use_amount( card_type, 1 );
            ccb::sim::messages::push( you.world(),  m_bad, _( "The card reader short circuits!" ) );
            target_map( you ).ter_set( examp, ter_t_card_reader_broken );
            intercom( you, examp );
            return;
        }
    }
    ccb::sim::messages::push( you.world(),
                              _( "You have never seen this card reader model before.  Hacking it seems impossible." ) );
}

void iexamine::cardreader_foodplace( Character &you, const tripoint_bub_ms &examp )
{
    const std::string mask_prompt = _( "Press mask on the reader?" );
    bool use_mask = false;
    if( you.is_wearing( itype_foodperson_mask ) ||
        you.is_wearing( itype_foodperson_mask_on ) ) {
        const std::optional<bool> mask_ans = ccb::internal::iexamine_split::query_confirm(
                you.world(), "iexamine::cardreader_foodplace_mask", mask_prompt );
        if( !mask_ans ) {
            return;
        }
        use_mask = *mask_ans;
    }
    if( use_mask ) {
        map &here = target_map( you );
        bool open = false;
        for( const tripoint_bub_ms &tmp : here.points_in_radius( tripoint_bub_ms( examp ), 3 ) ) {
            if( here.ter( tmp ) == ter_t_door_metal_locked ) {
                open = true;
                break;
            }
        }
        if( open ) {
            you.mod_moves( -100 );
            for( const tripoint_bub_ms &tmp : here.points_in_radius( tripoint_bub_ms( examp ), 3 ) ) {
                if( here.ter( tmp ) == ter_t_door_metal_locked ) {
                    here.ter_set( tmp, ter_t_door_metal_c );
                }
            }
            ccb::sim::messages::push( you.world(),  _( "You press your face on the reader." ) );
            ccb::sim::messages::push( you.world(),  m_good, _( "The nearby doors are unlocked." ) );
            sounds::sound( you.world(), examp, 6, sounds::sound_t::electronic_speech,
                           _( "\"Hello Foodperson.  Welcome home.\"" ), true, "speech", "welcome" );
        } else {
            if( !ccb::internal::iexamine_split::has_choice_answer(
                    you.world(), "iexamine::cardreader_foodplace_lock" ) ) {
                ccb::sim::messages::push( you.world(),  _( "The nearby doors are already unlocked." ) );
            }
            const std::string lock_prompt = _( "Lock doors?" );
            const std::optional<bool> lock_ans = ccb::internal::iexamine_split::query_confirm(
                    you.world(), "iexamine::cardreader_foodplace_lock", lock_prompt );
            if( !lock_ans ) {
                return;
            }
            you.mod_moves( -100 );
            if( *lock_ans ) {
                for( const tripoint_bub_ms &tmp : here.points_in_radius( tripoint_bub_ms( examp ), 3 ) ) {
                    const ter_id &t = here.ter( tmp );
                    if( t == ter_t_door_metal_o || t == ter_t_door_metal_c ) {
                        if( you.pos_bub() == tmp ) {
                            you.add_msg_if_player( m_bad, _( "You are in the way of the door, move before trying again." ) );
                        } else {
                            here.ter_set( tmp, ter_t_door_metal_locked );
                        }
                    }
                }
            }
        }
    } else if( you.has_amount( itype_foodperson_mask, 1 ) ||
               you.has_amount( itype_foodperson_mask_on, 1 ) ) {
        sounds::sound( you.world(), examp, 6, sounds::sound_t::electronic_speech,
                       _( "\"FOODPERSON DETECTED.  Please make yourself presentable.\"" ), true,
                       "speech", "welcome" );
    } else {
        item &best_hacking = ccb::domains::character::best_item_with_quality( you, qual_HACK );
        const bool will_prompt_hack = !you.has_trait( trait_ILLITERATE ) &&
                                      !best_hacking.is_null() &&
                                      ccb::domains::items::ammo_sufficient( *( item_location{ you, &best_hacking } ), &you );
        if( !will_prompt_hack || !ccb::internal::iexamine_split::has_choice_answer(
                you.world(), "iexamine::cardreader_foodplace_hack" ) ) {
            sounds::sound( you.world(), examp, 6, sounds::sound_t::electronic_speech,
                           _( "\"Your face is inadequate.  Please go away.\"" ), true,
                           "speech", "welcome" );
        }
        const std::string hack_prompt = _( "Attempt to hack this card-reader?" );
        if( can_hack( you ) ) {
            const std::optional<bool> hack_ans = ccb::internal::iexamine_split::query_confirm(
                    you.world(), "iexamine::cardreader_foodplace_hack", hack_prompt );
            if( hack_ans && *hack_ans ) {
                try_start_hacking( you, tripoint_bub_ms( examp ) );
            }
        }
    }
}

void iexamine::intercom_balthazar( Character &you, const tripoint_bub_ms &examp )
{
    const std::vector<npc *> intercom_npcs =
        ( you.world() != nullptr && you.world()->creatures() != nullptr ) ?
        you.world()->creatures()->get_npcs_if( [examp]( const npc & guy ) {
        return guy.myclass == NC_BALTHAZAR_INTERCOM && rl_dist( guy.pos_bub(), examp ) < 10;
    } ) : std::vector<npc *>{};
    if( intercom_npcs.empty() ) {
        you.add_msg_if_player( m_info, _( "No one responds." ) );
    } else {
        // TODO: This needs to be converted a talker_console or something
        if( you.world() != nullptr ) {
            ccb::domains::character::talk_to( you.world()->u(), talker::create( *intercom_npcs.front() ),
                                              false );
        }
    }
}

npc *find_intercom_operator( const ccb::sim::WorldRuntime *rt, const trait_id &marker_trait,
                             const faction_id &fac_id )
{
    if( rt == nullptr || rt->creatures() == nullptr ) {
        return nullptr;
    }
    npc *fallback = nullptr;
    for( npc *guy : rt->creatures()->get_npcs_if( [&marker_trait, &fac_id]( const npc & n ) {
    return n.has_trait( marker_trait ) &&
               n.get_faction() && n.get_faction()->id == fac_id &&
               !n.in_sleep_state();
    } ) ) {
        if( !guy->myclass.is_null() ) {
            const auto &[start, end] = guy->myclass.obj().get_work_hours();
            const int hour = to_hours<int>( time_past_midnight( calendar::now( guy->world() ) ) );
            if( is_within_work_hours( hour, start, end ) ) {
                return guy;
            }
        }
        if( !fallback ) {
            fallback = guy;
        }
    }
    return fallback;
}

void iexamine::intercom( Character &you, const tripoint_bub_ms &examp )
{
    // Prefer trait-based operators (new worlds with shift rotation)
    npc *op = find_intercom_operator( you.world(), trait_INTERCOM_OPERATOR, faction_robofac );
    if( !op ) {
        // Legacy fallback: old class-based NPC (existing saves).
        // Preserves original 10-tile distance check.
        const std::vector<npc *> legacy =
            ( you.world() != nullptr && you.world()->creatures() != nullptr ) ?
            you.world()->creatures()->get_npcs_if( [examp]( const npc & n ) {
            return n.myclass == NC_ROBOFAC_INTERCOM && rl_dist( n.pos_bub(), examp ) < 10;
        } ) : std::vector<npc *>{};
        if( !legacy.empty() ) {
            op = legacy.front();
        }
    }
    if( !op ) {
        you.add_msg_if_player( m_info, _( "No one responds." ) );
    } else if( you.world() != nullptr ) {
        ccb::domains::character::talk_to( you.world()->u(), talker::create( *op ),
                                          false, false, false, "",
                                          _( "the intercom" ) );
    }
}

/**
 * Prompt removal of rubble. Select best shovel and invoke "CLEAR_RUBBLE" on tile.
 */
void iexamine::rubble( Character &you, const tripoint_bub_ms &examp )
{
    int moves;
    if( you.has_quality( qual_DIG, 3 ) || you.has_trait( trait_BURROW ) ||
        you.has_trait( trait_BURROWLARGE ) ) {
        moves = to_moves<int>( 1_minutes );
    } else if( you.has_quality( qual_DIG, 2 ) ) {
        moves = to_moves<int>( 2_minutes );
    } else {
        ccb::sim::messages::push( you.world(),  m_info, _( "If only you had a shovel…" ) );
        return;
    }
    map &here = target_map( you );
    if( here.veh_at( examp ) || here.can_see_trap_at( examp, you ) ||
        ( you.world() != nullptr && you.world()->creatures() != nullptr &&
          you.world()->creatures()->creature_at( examp ) != nullptr ) ) {
        const std::string prompt_msg = string_format( _( "Clear up that %s?" ), here.furnname( examp ) );
        const std::optional<bool> clear_ans = ccb::internal::iexamine_split::query_confirm(
                you.world(), "iexamine::rubble_clear", prompt_msg );
        if( !clear_ans || !*clear_ans ) {
            return;
        }
    }
    you.assign_activity( clear_rubble_activity_actor( moves ) );
    you.mind().activity.placement = here.get_abs( examp );
}

/**
 * Prompt climbing over fence. Calculates move cost, applies it to player and moves them.
 */
void iexamine::chainfence( Character &you, const tripoint_bub_ms &examp )
{
    // If player is grabbed, trapped, or somehow otherwise movement-impeded, first try to break free
    if( !you.move_effects( false ) ) {
        you.mod_moves( -to_moves<int>( 1_seconds ) );
        return;
    }

    if( you.get_working_arm_count() < 1 ) {
        ccb::sim::messages::push( you.world(),  m_info,
                                  _( "You can't climb because your arms are too damaged or encumbered." ) );
        return;
    }

    // We're not going to do anything if we're already on that point.
    if( you.pos_bub() == examp ) {
        none( you, examp );
        return;
    }

    const item_location weapon = you.get_wielded_item();
    const bool needs_unwield = weapon && ccb::domains::items::is_two_handed( *(weapon), you );
    if( needs_unwield ) {
        const std::string unwield_prompt = string_format(
                                               _( "You can't climb because you have to wield a %s with both hands.\n\nPut it away?" ),
                                               weapon->tname() );
        const std::optional<bool> unwield_ans = ccb::internal::iexamine_split::query_confirm(
                you.world(), "iexamine::chainfence_unwield", unwield_prompt );
        if( !unwield_ans || !*unwield_ans ) {
            return;
        }
    }

    const std::string climb_prompt = _( "Climb obstacle?" );
    const std::optional<bool> climb_ans = ccb::internal::iexamine_split::query_confirm(
            you.world(), "iexamine::chainfence_climb", climb_prompt );
    if( !climb_ans ) {
        return;
    }
    if( !*climb_ans ) {
        none( you, examp );
        return;
    }
    if( needs_unwield && !ccb::domains::character::unwield( you ) ) {
        return;
    }

    map &here = target_map( you );
    int move_cost = 400;
    // TODO: Remove hardcoded trait checks when new arthropod bits happen
    if( here.has_flag( ter_furn_flag::TFLAG_CLIMB_SIMPLE, examp ) ) {

        if( you.has_proficiency( proficiency_prof_parkour ) ) {
            ccb::sim::messages::push( you.world(),  _( "You vault over the obstacle with ease." ) );
            move_cost = 100; // Not tall enough to warrant spider-climbing, so only relevant trait.
        } else {
            ccb::sim::messages::push( you.world(),  _( "You vault over the obstacle." ) );
            move_cost = 300; // Most common move cost for barricades pre-change.
        }
    } else if( you.has_trait( trait_ARACHNID_ARMS_OK ) &&
               !ccb::domains::character::wearing_fitting_on( you,  bodypart_id( "torso" ) ) ) {
        ccb::sim::messages::push( you.world(),
                                  _( "Climbing this obstacle is trivial for one such as you." ) );
        move_cost = 75; // Yes, faster than walking.  6-8 limbs are impressive.
    } else if( you.has_trait( trait_INSECT_ARMS_OK ) &&
               !ccb::domains::character::wearing_fitting_on( you,  bodypart_id( "torso" ) ) ) {
        ccb::sim::messages::push( you.world(),  _( "You quickly scale the fence." ) );
        move_cost = 90;
    } else if( you.has_proficiency( proficiency_prof_parkour ) ) {
        ccb::sim::messages::push( you.world(),
                                  _( "This obstacle is no match for your freerunning abilities." ) );
        move_cost = 100;
    } else {
        move_cost = you.has_trait( trait_BADKNEES ) ? 800 : 400;
        if( you.world() != nullptr &&
            ccb::domains::game::slip_down( *you.world(), you, game_climb_maneuver::over_obstacle,
                                           climbing_aid_furn_CLIMBABLE ) ) {
            you.mod_moves( -move_cost );
            return;
        }
    }
    const tripoint_bub_ms listener_pos = you.world() != nullptr ?
                                         you.world()->player().pos_bub() : you.pos_bub();
    sfx::play_variant_sound( you.world(), "plmove", "clear_obstacle",
                             sfx::get_heard_volume( you.world(), listener_pos ) );
    add_msg_debug( debugmode::DF_IEXAMINE,
                   "Move cost to vault: %d, limb score modifier %.1f", move_cost,
                   ccb::domains::character::get_modifier( you,  character_modifier_obstacle_climb_mod ) );
    move_cost /= ccb::domains::character::get_modifier( you,  character_modifier_obstacle_climb_mod );
    add_msg_debug( debugmode::DF_IEXAMINE,
                   "Final move cost %d", move_cost );
    you.mod_moves( -move_cost );
    if( you.body_state().in_vehicle ) {
        ccb::domains::maps::unboard_vehicle( here,  you.pos_bub() );
    }
    you.setpos( here, examp );
    if( examp.x() < HALF_MAPSIZE_X || examp.y() < HALF_MAPSIZE_Y ||
        examp.x() >= HALF_MAPSIZE_X + SEEX || examp.y() >= HALF_MAPSIZE_Y + SEEY ) {
        if( you.world() != nullptr && &you == &you.world()->player() ) {
            ccb::domains::game::update_map( *you.world(), you );
        }
    }
}

/**
 * If player has amorphous trait, slip through the bars.
 */
void iexamine::bars( Character &you, const tripoint_bub_ms &examp )
{
    if( !you.has_trait( trait_AMORPHOUS ) ) {
        none( you, examp );
        return;
    }
    map &here = target_map( you );
    for( const bodypart_id &bp : you.get_all_body_parts() ) {
        if( ccb::domains::character::encumb( you,  bp ) >= 10 ) {
            ccb::sim::messages::push( you.world(),  m_info,
                     _( "Your amorphous body could slip though the %s, but your cumbersome gear can't." ),
                     here.tername( examp ) );
            return;
        }
    }
    const std::string prompt_msg = string_format( _( "Slip through the %s?" ), here.tername( examp ) );
    const std::optional<bool> slip_ans = ccb::internal::iexamine_split::query_confirm(
            you.world(), "iexamine::bars_slip", prompt_msg );
    if( !slip_ans ) {
        return;
    }
    if( !*slip_ans ) {
        none( you, examp );
        return;
    }
    you.mod_moves( -to_moves<int>( 2_seconds ) );
    ccb::sim::messages::push( you.world(),  _( "You slide right between the bars." ) );
    you.setpos( here, examp );
}

void iexamine::deployed_furniture( Character &you, const tripoint_bub_ms &pos )
{
    map &here = target_map( you );

    const deployed_furniture_selection choice{ you.pos_abs(), here.get_abs( pos ), here.furn( pos ).id() };
    const character_action_guard lifetime( you );
    if( !( you.world() != nullptr && &you == &you.world()->player() ) ||
        !can_take_down_deployed_furniture( you, here, choice ) ) {
        return;
    }
    const std::string name = choice.furniture.obj().name();
    const std::string prompt_msg = string_format(
                                       you.posz() != pos.z() ? _( "Pull up the %s?" ) : _( "Take down the %s?" ),
                                       name );
    const std::optional<bool> take_ans = ccb::internal::iexamine_split::query_confirm(
            you.world(), "iexamine::deployed_furniture", prompt_msg );
    if( !take_ans || !*take_ans || !lifetime ) {
        return;
    }
    if( you.world()->mp_hooks() == nullptr ||
        !you.world()->mp_hooks()->client_take_down_furniture( *you.world(), choice ) ) {
        take_down_deployed_furniture( you, here, choice );
    }
}

static std::pair<itype_id, const iuse_actor *> find_tent_itype( const furn_str_id &id )
{
    const itype_id &iid = id->deployed_item;
    if( item::type_is_defined( iid ) ) {
        const itype &type = *item::find_type( iid );
        for( const auto &pair : type.use_methods ) {
            const iuse_actor *actor = pair.second.get_actor_ptr();
            if( actor != nullptr && actor->matches_deployed_floor( id ) ) {
                return std::make_pair( iid, actor );
            }
        }
    }
    return std::make_pair( iid, nullptr );
}

/**
 * Determine structure's type and prompts its removal.
 */
void iexamine::portable_structure( Character &you, const tripoint_bub_ms &examp )
{
    map &here = target_map( you );
    const furn_str_id fid = here.furn( examp ).id();
    const std::pair<itype_id, const iuse_actor *> tent_item_type = find_tent_itype( fid );
    if( tent_item_type.first.is_null() ) {
        debugmsg( "unknown furniture %s: don't know how to transform it into an item", fid.str() );
        return;
    }

    itype_id dropped = tent_item_type.first;
    std::string name = item::nname( dropped );
    int radius;

    if( tent_item_type.second ) {
        const iuse_actor &actor = *tent_item_type.second;
        if( !actor.check_intact( here, examp ) ) {
            const std::optional<itype_id> broken_item = actor.tent_broken_item_type();
            if( !broken_item ) {
                ccb::sim::messages::push( you.world(),  _( "The %s is broken and can not be picked up." ), name );
                none( you, examp );
                return;
            }
            dropped = *broken_item;
            name = string_format( _( "damaged %s" ), name );
        }
        radius = actor.collapsed_tent_radius();
    } else {
        const std::optional<map_furn_bash_info> &furn_bash = fid.obj().bash;
        radius = std::max( 1, furn_bash ? furn_bash->collapse_radius : 0 );
    }

    const std::string prompt_msg = string_format( _( "Take down the %s?" ), name );
    const std::optional<bool> take_ans = ccb::internal::iexamine_split::query_confirm(
            you.world(), "iexamine::portable_structure", prompt_msg );
    if( !take_ans ) {
        return;
    }
    if( !*take_ans ) {
        none( you, examp );
        return;
    }

    tent_deconstruct_activity_actor actor( to_moves<int>( 20_minutes ), radius, examp, dropped );
    you.assign_activity( actor );
}
