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
    const std::string prompt_msg = string_format( _( "Use the %s?" ), get_map().tername( examp ) );
    const std::optional<bool> ans = ccb::core::try_headless_confirm_yn(
                                        "iexamine::controls_gate", prompt_msg );
    if( ans ? !*ans : !query_yn( prompt_msg ) ) {
        none( you, examp );
        return;
    }
    g->open_gate( examp );
}

bool iexamine::can_hack( Character &you )
{
    if( you.has_trait( trait_ILLITERATE ) ) {
        add_msg( _( "You cannot read!" ) );
        return false;
    }
    item &best_hacking = you.best_item_with_quality( qual_HACK );
    if( best_hacking.is_null() || !item_location{you, &best_hacking}->ammo_sufficient( &you ) ) {
        add_msg( _( "You don't have a hacking tool with enough charges!" ) );
        return false;
    }
    return true;
}

bool iexamine::try_start_hacking( Character &you, const tripoint_bub_ms &examp )
{
    map &here = get_map();

    if( !can_hack( you ) ) {
        return false;
    } else {
        item_location hacking_tool = item_location{you, &you.best_item_with_quality( qual_HACK )};
        hacking_tool->consume_tool_uses( 1, here, hacking_tool.pos_bub( here ), &you );
        you.assign_activity( hacking_activity_actor( hacking_tool ) );
        you.activity.placement = here.get_abs( examp );
        return true;
    }
}

void iexamine::cardreader_robofac( Character &you, const tripoint_bub_ms &examp )
{
    itype_id card_type = itype_id_science;
    const std::string swipe_prompt = _( "Swipe your ID card?" );
    if( you.has_amount( card_type, 1 ) ) {
        const std::optional<bool> swipe_ans = ccb::core::try_headless_confirm_yn(
                "iexamine::cardreader_robofac", swipe_prompt );
        if( swipe_ans ? *swipe_ans : query_yn( swipe_prompt ) ) {
            you.mod_moves( -100 );
            you.use_amount( card_type, 1 );
            add_msg( m_bad, _( "The card reader short circuits!" ) );
            get_map().ter_set( examp, ter_t_card_reader_broken );
            intercom( you, examp );
            return;
        }
    }
    add_msg( _( "You have never seen this card reader model before.  Hacking it seems impossible." ) );
}

void iexamine::cardreader_foodplace( Character &you, const tripoint_bub_ms &examp )
{
    bool open = false;
    const std::string mask_prompt = _( "Press mask on the reader?" );
    bool use_mask = false;
    if( you.is_wearing( itype_foodperson_mask ) ||
        you.is_wearing( itype_foodperson_mask_on ) ) {
        const std::optional<bool> mask_ans = ccb::core::try_headless_confirm_yn(
                "iexamine::cardreader_foodplace_mask", mask_prompt );
        use_mask = mask_ans ? *mask_ans : query_yn( mask_prompt );
    }
    if( use_mask ) {
        you.mod_moves( -100 );
        map &here = get_map();
        for( const tripoint_bub_ms &tmp : here.points_in_radius( tripoint_bub_ms( examp ), 3 ) ) {
            if( here.ter( tmp ) == ter_t_door_metal_locked ) {
                here.ter_set( tmp, ter_t_door_metal_c );
                open = true;
            }
        }
        if( open ) {
            add_msg( _( "You press your face on the reader." ) );
            add_msg( m_good, _( "The nearby doors are unlocked." ) );
            sounds::sound( examp, 6, sounds::sound_t::electronic_speech,
                           _( "\"Hello Foodperson.  Welcome home.\"" ), true, "speech", "welcome" );
        } else {
            add_msg( _( "The nearby doors are already unlocked." ) );
            const std::string lock_prompt = _( "Lock doors?" );
            const std::optional<bool> lock_ans = ccb::core::try_headless_confirm_yn(
                    "iexamine::cardreader_foodplace_lock", lock_prompt );
            if( lock_ans ? *lock_ans : query_yn( lock_prompt ) ) {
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
        sounds::sound( examp, 6, sounds::sound_t::electronic_speech,
                       _( "\"FOODPERSON DETECTED.  Please make yourself presentable.\"" ), true,
                       "speech", "welcome" );
    } else {
        sounds::sound( examp, 6, sounds::sound_t::electronic_speech,
                       _( "\"Your face is inadequate.  Please go away.\"" ), true,
                       "speech", "welcome" );
        const std::string hack_prompt = _( "Attempt to hack this card-reader?" );
        if( can_hack( you ) ) {
            const std::optional<bool> hack_ans = ccb::core::try_headless_confirm_yn(
                    "iexamine::cardreader_foodplace_hack", hack_prompt );
            if( hack_ans ? *hack_ans : query_yn( hack_prompt ) ) {
                try_start_hacking( you, tripoint_bub_ms( examp ) );
            }
        }
    }
}

void iexamine::intercom_balthazar( Character &you, const tripoint_bub_ms &examp )
{
    const std::vector<npc *> intercom_npcs = g->get_npcs_if( [examp]( const npc & guy ) {
        return guy.myclass == NC_BALTHAZAR_INTERCOM && rl_dist( guy.pos_bub(), examp ) < 10;
    } );
    if( intercom_npcs.empty() ) {
        you.add_msg_if_player( m_info, _( "No one responds." ) );
    } else {
        // TODO: This needs to be converted a talker_console or something
        get_avatar().talk_to( get_talker_for( *intercom_npcs.front() ), false );
    }
}

npc *find_intercom_operator( const trait_id &marker_trait,
                             const faction_id &fac_id )
{
    npc *fallback = nullptr;
    for( npc *guy : g->get_npcs_if( [&marker_trait, &fac_id]( const npc & n ) {
    return n.has_trait( marker_trait ) &&
               n.get_faction() && n.get_faction()->id == fac_id &&
               !n.in_sleep_state();
    } ) ) {
        if( !guy->myclass.is_null() ) {
            const auto &[start, end] = guy->myclass.obj().get_work_hours();
            const int hour = to_hours<int>( time_past_midnight( calendar::turn ) );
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
    npc *op = find_intercom_operator( trait_INTERCOM_OPERATOR, faction_robofac );
    if( !op ) {
        // Legacy fallback: old class-based NPC (existing saves).
        // Preserves original 10-tile distance check.
        const std::vector<npc *> legacy = g->get_npcs_if( [examp]( const npc & n ) {
            return n.myclass == NC_ROBOFAC_INTERCOM && rl_dist( n.pos_bub(), examp ) < 10;
        } );
        if( !legacy.empty() ) {
            op = legacy.front();
        }
    }
    if( !op ) {
        you.add_msg_if_player( m_info, _( "No one responds." ) );
    } else {
        get_avatar().talk_to( get_talker_for( *op ), false, false, false, "",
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
        add_msg( m_info, _( "If only you had a shovel…" ) );
        return;
    }
    map &here = get_map();
    if( here.veh_at( examp ) || here.can_see_trap_at( examp, you ) ||
        get_creature_tracker().creature_at( examp ) != nullptr ) {
        const std::string prompt_msg = string_format( _( "Clear up that %s?" ), here.furnname( examp ) );
        const std::optional<bool> ans = ccb::core::try_headless_confirm_yn(
                                            "iexamine::rubble_clear", prompt_msg );
        if( ans ? !*ans : !query_yn( prompt_msg ) ) {
            return;
        }
    }
    you.assign_activity( clear_rubble_activity_actor( moves ) );
    you.activity.placement = here.get_abs( examp );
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
        add_msg( m_info, _( "You can't climb because your arms are too damaged or encumbered." ) );
        return;
    }

    const item_location weapon = you.get_wielded_item();
    if( weapon && weapon->is_two_handed( you ) ) {
        const std::string unwield_prompt = string_format(
                                               _( "You can't climb because you have to wield a %s with both hands.\n\nPut it away?" ),
                                               weapon->tname() );
        const std::optional<bool> unwield_ans = ccb::core::try_headless_confirm_yn(
                "iexamine::chainfence_unwield", unwield_prompt );
        if( unwield_ans ? *unwield_ans : query_yn( unwield_prompt ) ) {
            if( !you.unwield() ) {
                return;
            }
        } else {
            return;
        }
    }

    // We're not going to do anything if we're already on that point.
    // Also prompt the player before taking an action.
    if( you.pos_bub() == examp ) {
        none( you, examp );
        return;
    }
    const std::string climb_prompt = _( "Climb obstacle?" );
    const std::optional<bool> climb_ans = ccb::core::try_headless_confirm_yn(
            "iexamine::chainfence_climb", climb_prompt );
    if( climb_ans ? !*climb_ans : !query_yn( climb_prompt ) ) {
        none( you, examp );
        return;
    }

    map &here = get_map();
    int move_cost = 400;
    // TODO: Remove hardcoded trait checks when new arthropod bits happen
    if( here.has_flag( ter_furn_flag::TFLAG_CLIMB_SIMPLE, examp ) ) {

        if( you.has_proficiency( proficiency_prof_parkour ) ) {
            add_msg( _( "You vault over the obstacle with ease." ) );
            move_cost = 100; // Not tall enough to warrant spider-climbing, so only relevant trait.
        } else {
            add_msg( _( "You vault over the obstacle." ) );
            move_cost = 300; // Most common move cost for barricades pre-change.
        }
    } else if( you.has_trait( trait_ARACHNID_ARMS_OK ) &&
               !you.wearing_fitting_on( bodypart_id( "torso" ) ) ) {
        add_msg( _( "Climbing this obstacle is trivial for one such as you." ) );
        move_cost = 75; // Yes, faster than walking.  6-8 limbs are impressive.
    } else if( you.has_trait( trait_INSECT_ARMS_OK ) &&
               !you.wearing_fitting_on( bodypart_id( "torso" ) ) ) {
        add_msg( _( "You quickly scale the fence." ) );
        move_cost = 90;
    } else if( you.has_proficiency( proficiency_prof_parkour ) ) {
        add_msg( _( "This obstacle is no match for your freerunning abilities." ) );
        move_cost = 100;
    } else {
        move_cost = you.has_trait( trait_BADKNEES ) ? 800 : 400;
        if( g->slip_down( you, game::climb_maneuver::over_obstacle, climbing_aid_furn_CLIMBABLE ) ) {
            you.mod_moves( -move_cost );
            return;
        }
    }
    Character &player_character = get_player_character();
    sfx::play_variant_sound( "plmove", "clear_obstacle",
                             sfx::get_heard_volume( player_character.pos_bub() ) );
    add_msg_debug( debugmode::DF_IEXAMINE,
                   "Move cost to vault: %d, limb score modifier %.1f", move_cost,
                   you.get_modifier( character_modifier_obstacle_climb_mod ) );
    move_cost /= you.get_modifier( character_modifier_obstacle_climb_mod );
    add_msg_debug( debugmode::DF_IEXAMINE,
                   "Final move cost %d", move_cost );
    you.mod_moves( -move_cost );
    if( you.in_vehicle ) {
        here.unboard_vehicle( you.pos_bub() );
    }
    you.setpos( here, examp );
    if( examp.x() < HALF_MAPSIZE_X || examp.y() < HALF_MAPSIZE_Y ||
        examp.x() >= HALF_MAPSIZE_X + SEEX || examp.y() >= HALF_MAPSIZE_Y + SEEY ) {
        if( you.is_avatar() ) {
            g->update_map( you );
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
    map &here = get_map();
    for( const bodypart_id &bp : you.get_all_body_parts() ) {
        if( you.encumb( bp ) >= 10 ) {
            add_msg( m_info,
                     _( "Your amorphous body could slip though the %s, but your cumbersome gear can't." ),
                     here.tername( examp ) );
            return;
        }
    }
    const std::string prompt_msg = string_format( _( "Slip through the %s?" ), here.tername( examp ) );
    const std::optional<bool> ans = ccb::core::try_headless_confirm_yn(
                                        "iexamine::bars_slip", prompt_msg );
    if( ans ? !*ans : !query_yn( prompt_msg ) ) {
        none( you, examp );
        return;
    }
    you.mod_moves( -to_moves<int>( 2_seconds ) );
    add_msg( _( "You slide right between the bars." ) );
    you.setpos( here, examp );
}

void iexamine::deployed_furniture( Character &you, const tripoint_bub_ms &pos )
{
    map &here = get_map();

    const deployed_furniture_selection choice{ you.pos_abs(), here.get_abs( pos ), here.furn( pos ).id() };
    const character_action_guard lifetime( you );
    if( !you.is_avatar() || !can_take_down_deployed_furniture( you, here, choice ) ) {
        return;
    }
    const std::string name = choice.furniture.obj().name();
    const std::string prompt_msg = string_format(
                                       you.posz() != pos.z() ? _( "Pull up the %s?" ) : _( "Take down the %s?" ),
                                       name );
    const std::optional<bool> ans = ccb::core::try_headless_confirm_yn(
                                        "iexamine::deployed_furniture", prompt_msg );
    if( ( ans ? !*ans : !you.query_yn( prompt_msg ) ) || !lifetime ) {
        return;
    }
    if( !cata_mp::client_take_down_furniture( choice ) ) {
        take_down_deployed_furniture( you, here, choice );
    }
}

static std::pair<itype_id, const deploy_tent_actor *> find_tent_itype( const furn_str_id &id )
{
    const itype_id &iid = id->deployed_item;
    if( item::type_is_defined( iid ) ) {
        const itype &type = *item::find_type( iid );
        for( const auto &pair : type.use_methods ) {
            const deploy_tent_actor *actor = dynamic_cast<const deploy_tent_actor *>
                                             ( pair.second.get_actor_ptr() );
            if( !actor ) {
                continue;
            }
            if( ( actor->floor_center && *actor->floor_center == id ) || ( !actor->floor_center &&
                    actor->floor == id ) ) {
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
    map &here = get_map();
    const furn_str_id fid = here.furn( examp ).id();
    const std::pair<itype_id, const deploy_tent_actor *> tent_item_type = find_tent_itype( fid );
    if( tent_item_type.first.is_null() ) {
        debugmsg( "unknown furniture %s: don't know how to transform it into an item", fid.str() );
        return;
    }

    itype_id dropped = tent_item_type.first;
    std::string name = item::nname( dropped );
    int radius;

    if( tent_item_type.second ) {
        const deploy_tent_actor &actor = *tent_item_type.second;
        if( !actor.check_intact( examp ) ) {
            if( !actor.broken_type ) {
                add_msg( _( "The %s is broken and can not be picked up." ), name );
                none( you, examp );
                return;
            }
            dropped = *actor.broken_type;
            name = string_format( _( "damaged %s" ), name );
        }
        radius = actor.radius;
    } else {
        const std::optional<map_furn_bash_info> &furn_bash = fid.obj().bash;
        radius = std::max( 1, furn_bash ? furn_bash->collapse_radius : 0 );
    }

    const std::string prompt_msg = string_format( _( "Take down the %s?" ), name );
    const std::optional<bool> ans = ccb::core::try_headless_confirm_yn(
                                        "iexamine::portable_structure", prompt_msg );
    if( ans ? !*ans : !query_yn( prompt_msg ) ) {
        none( you, examp );
        return;
    }

    tent_deconstruct_activity_actor actor( to_moves<int>( 20_minutes ), radius, examp, dropped );
    you.assign_activity( actor );
}
