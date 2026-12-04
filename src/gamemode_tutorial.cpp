#include "gamemode_tutorial.h" // IWYU pragma: associated
#include "sim/session/viewport_presentation_port.h"

#include <array>
#include <memory>
#include <optional>
#include <string>

#include "action.h"
#include "avatar.h"
#include "calendar.h"
#include "character.h"
#include "coordinates.h"
#include "debug.h"
#include "game.h"
#include "item.h"
#include "item_location.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "loading_ui.h"
#include "map.h"
#include "map_iterator.h"
#include "omdata.h"
#include "output.h"
#include "overmap.h"
#include "overmapbuffer.h"
#include "npc.h"
#include "pocket_type.h"
#include "point.h"
#include "profession.h"
#include "scent_map.h"
#include "sim/world/world_runtime.h"
#include "stomach.h"
#include "text_snippets.h"
#include "translation.h"
#include "translations.h"
#include "trap.h"
#include "type_id.h"
#include "units.h"
#include "weather.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/game/world_ops.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_pockets_ops.h"

static const furn_str_id furn_f_rack( "f_rack" );

static const itype_id itype_boxer_shorts( "boxer_shorts" );
static const itype_id itype_cig( "cig" );
static const itype_id itype_codeine( "codeine" );
static const itype_id itype_flashlight( "flashlight" );
static const itype_id itype_flashlight_on( "flashlight_on" );
static const itype_id itype_grenade_act( "grenade_act" );
static const itype_id itype_jeans( "jeans" );
static const itype_id itype_longshirt( "longshirt" );
static const itype_id itype_sneakers( "sneakers" );
static const itype_id itype_socks( "socks" );
static const itype_id itype_water_clean( "water_clean" );

static const overmap_special_id overmap_special_tutorial( "tutorial" );

static const skill_id skill_gun( "gun" );
static const skill_id skill_melee( "melee" );
static const skill_id skill_throwing( "throwing" );

static const ter_str_id ter_t_door_c( "t_door_c" );
static const ter_str_id ter_t_door_locked_interior( "t_door_locked_interior" );
static const ter_str_id ter_t_door_o( "t_door_o" );
static const ter_str_id ter_t_stairs_down( "t_stairs_down" );
static const ter_str_id ter_t_water_dispenser( "t_water_dispenser" );
static const ter_str_id ter_t_window( "t_window" );

static const trap_str_id tr_bubblewrap( "tr_bubblewrap" );
static const trap_str_id tr_tutorial_11( "tr_tutorial_11" );
static const trap_str_id tr_tutorial_13( "tr_tutorial_13" );

namespace io
{

template<>
std::string enum_to_string<tut_lesson>( tut_lesson data )
{
    switch( data ) {
            // *INDENT-OFF*
        case tut_lesson::LESSON_INTRO: return "LESSON_INTRO";
        case tut_lesson::LESSON_MOVE: return "LESSON_MOVE";
        case tut_lesson::LESSON_MOVEMENT_MODES: return "LESSON_MOVEMENT_MODES";
        case tut_lesson::LESSON_LOOK: return "LESSON_LOOK";
        case tut_lesson::LESSON_OPEN: return "LESSON_OPEN";
        case tut_lesson::LESSON_CLOSE: return "LESSON_CLOSE";
        case tut_lesson::LESSON_SMASH: return "LESSON_SMASH";
        case tut_lesson::LESSON_WINDOW: return "LESSON_WINDOW";
        case tut_lesson::LESSON_PICKUP: return "LESSON_PICKUP";
        case tut_lesson::LESSON_EXAMINE: return "LESSON_EXAMINE";
        case tut_lesson::LESSON_INTERACT: return "LESSON_INTERACT";
        case tut_lesson::LESSON_GOT_ARMOR: return "LESSON_GOT_ARMOR";
        case tut_lesson::LESSON_GOT_WEAPON: return "LESSON_GOT_WEAPON";
        case tut_lesson::LESSON_GOT_FOOD: return "LESSON_GOT_FOOD";
        case tut_lesson::LESSON_GOT_TOOL: return "LESSON_GOT_TOOL";
        case tut_lesson::LESSON_GOT_GUN: return "LESSON_GOT_GUN";
        case tut_lesson::LESSON_GOT_AMMO: return "LESSON_GOT_AMMO";
        case tut_lesson::LESSON_WORE_ARMOR: return "LESSON_WORE_ARMOR";
        case tut_lesson::LESSON_WORE_STORAGE: return "LESSON_WORE_STORAGE";
        case tut_lesson::LESSON_WORE_MASK: return "LESSON_WORE_MASK";
        case tut_lesson::LESSON_WEAPON_INFO: return "LESSON_WEAPON_INFO";
        case tut_lesson::LESSON_HIT_MONSTER: return "LESSON_HIT_MONSTER";
        case tut_lesson::LESSON_PAIN: return "LESSON_PAIN";
        case tut_lesson::LESSON_BUTCHER: return "LESSON_BUTCHER";
        case tut_lesson::LESSON_TOOK_PAINKILLER: return "LESSON_TOOK_PAINKILLER";
        case tut_lesson::LESSON_TOOK_CIG: return "LESSON_TOOK_CIG";
        case tut_lesson::LESSON_DRANK_WATER: return "LESSON_DRANK_WATER";
        case tut_lesson::LESSON_ACT_GRENADE: return "LESSON_ACT_GRENADE";
        case tut_lesson::LESSON_ACT_BUBBLEWRAP: return "LESSON_ACT_BUBBLEWRAP";
        case tut_lesson::LESSON_GUN_LOAD: return "LESSON_GUN_LOAD";
        case tut_lesson::LESSON_GUN_FIRE: return "LESSON_GUN_FIRE";
        case tut_lesson::LESSON_RECOIL: return "LESSON_RECOIL";
        case tut_lesson::LESSON_STAIRS: return "LESSON_STAIRS";
        case tut_lesson::LESSON_DARK_NO_FLASH: return "LESSON_DARK_NO_FLASH";
        case tut_lesson::LESSON_DARK: return "LESSON_DARK";
        case tut_lesson::LESSON_PICKUP_WATER: return "LESSON_PICKUP_WATER";
        case tut_lesson::LESSON_MONSTER_SIGHTED: return "LESSON_MONSTER_SIGHTED";
        case tut_lesson::LESSON_LOCKED_DOOR: return "LESSON_LOCKED_DOOR";
        case tut_lesson::LESSON_RESTORE_STAMINA: return "LESSON_RESTORE_STAMINA";
        case tut_lesson::LESSON_REACH_ATTACK: return "LESSON_REACH_ATTACK";
        case tut_lesson::LESSON_HOLSTERS_WEAR: return "LESSON_HOLSTERS_WEAR";
        case tut_lesson::LESSON_HOLSTERS_ACTIVATE: return "LESSON_HOLSTERS_ACTIVATE";
        case tut_lesson::LESSON_INVENTORY: return "LESSON_INVENTORY";
        case tut_lesson::LESSON_FLASHLIGHT: return "LESSON_FLASHLIGHT";
        case tut_lesson::LESSON_REMOTE_USE: return "LESSON_REMOTE_USE";
        case tut_lesson::LESSON_CRAFTING_FOOD: return "LESSON_CRAFTING_FOOD";
        case tut_lesson::LESSON_CONSTRUCTION: return "LESSON_CONSTRUCTION";
        case tut_lesson::LESSON_THROWING: return "LESSON_THROWING";
        case tut_lesson::LESSON_FINALE: return "LESSON_FINALE";
            // *INDENT-ON*
        case tut_lesson::NUM_LESSONS:
            break;
    }
    cata_fatal( "Invalid tut_lesson" );
}
} // namespace io

bool tutorial_game::init( ccb::sim::WorldRuntime *const rt )
{
    if( rt == nullptr ) {
        return false;
    }
    bind_world( rt );
    ccb::sim::session::loading_ui_done();
    // TODO: clean up old tutorial

    // Start at noon at the end of the spring and set a fixed temperature of 20 degrees to prevent freezing
    calendar::set_now( *rt, calendar::start_of_cataclysm + 8_weeks + 12_hours );
    rt->weather()->forced_temperature = units::from_celsius( 20 );

    tutorials_seen.clear();
    rt->scent()->reset();
    // We use a Z-factor of 10 so that we don't plop down tutorial rooms in the
    // middle of the "real" game world
    avatar &player_character = rt->u();
    player_character.normalize();

    player_character.set_all_parts_hp_to_max();
    player_character.clear_effects();
    player_character.clear_morale();
    ccb::domains::character::clear_vitamins( player_character );
    player_character.set_sleepiness( 0 );
    ccb::domains::character::set_focus( player_character,  100 );
    player_character.set_hunger( 0 );
    player_character.set_pain( 0 );
    player_character.set_rad( 0 );
    player_character.set_sleep_deprivation( 0 );
    player_character.set_stamina( player_character.get_stamina_max() );
    player_character.set_stored_kcal( player_character.get_healthy_kcal() );
    player_character.set_thirst( 0 );

    //~ default name for the tutorial
    player_character.identity().name = _( "John Smith" );
    player_character.identity().prof = profession::generic();
    // overmap terrain coordinates
    const tripoint_om_omt lp( 50, 50, 0 );
    // Assume overmap zero
    const tripoint_abs_omt lp_abs = project_combine( point_abs_om(), lp );
    overmapbuffer &omb = *rt->overmaps();
    overmap &starting_om = omb.get( point_abs_om() );
    starting_om.place_special_forced( overmap_special_tutorial, lp, om_direction::type::north );
    starting_om.clear_mon_groups();

    player_character.wear_item( item( itype_boxer_shorts ), false );
    player_character.wear_item( item( itype_jeans ), false );
    player_character.wear_item( item( itype_longshirt ), false );
    player_character.wear_item( item( itype_socks ), false );
    player_character.wear_item( item( itype_sneakers ), false );

    player_character.set_skill_level( skill_gun, 5 );
    player_character.set_skill_level( skill_melee, 5 );
    player_character.set_skill_level( skill_throwing, 5 );
    ccb::domains::game::load_map( *rt, project_to<coords::sm>( lp_abs ) );
    player_character.move_to( project_to<coords::ms>( lp_abs ) + point( 2, 2 ) );

    // This shifts the view to center the players pos
    ccb::domains::game::update_map( *rt, player_character );
    return true;
}

bool tutorial_game::init()
{
    // STEP3-LEGACY-WRAPPER (LF-ONLY): legacy_frontends/main_menu.cpp tutorial_game::init lacks WorldRuntime*
    ccb::sim::WorldRuntime *const rt = world() != nullptr ? world() :
                                       ( g != nullptr ? &g->runtime() : nullptr );
    return init( rt );
}

void tutorial_game::per_turn( ccb::sim::WorldRuntime *const rt )
{
    if( rt == nullptr ) {
        return;
    }
    bind_world( rt );
    map &here = rt->current_map();

    // note that add_message does nothing if the message was already shown
    add_message( rt, tut_lesson::LESSON_INTRO );
    add_message( rt, tut_lesson::LESSON_MOVE );

    Character &player_character = rt->player();
    const tripoint_bub_ms pos = player_character.pos_bub( here );

    if( ccb::domains::game::light_level( *rt, pos.z() ) == 1 ) {
        if( player_character.has_amount( itype_flashlight, 1 ) ||
            player_character.has_amount( itype_flashlight_on, 1 ) ) {
            add_message( rt, tut_lesson::LESSON_DARK );
        } else {
            add_message( rt, tut_lesson::LESSON_DARK_NO_FLASH );
        }
    }

    if( player_character.get_wielded_item() &&
        player_character.get_wielded_item()->ammo_remaining( &player_character ) > 0 ) {
        add_message( rt, tut_lesson::LESSON_GUN_FIRE );
    }

    if( player_character.get_pain() > 0 ) {
        add_message( rt, tut_lesson::LESSON_PAIN );
    }

    if( player_character.get_stamina() <= 8000 ) {
        add_message( rt, tut_lesson::LESSON_RESTORE_STAMINA );
    }

    if( !tutorials_seen[tut_lesson::LESSON_BUTCHER] ) {
        for( const item &it : here.i_at( pos.xy() ) ) {
            if( it.is_corpse() ) {
                add_message( rt, tut_lesson::LESSON_BUTCHER );
                break;
            }
        }
    }

    for( const tripoint_bub_ms &p : here.points_in_radius( pos, 1 ) ) {
        const ter_id &t = here.ter( p );
        if( t == ter_t_door_c ) {
            add_message( rt, tut_lesson::LESSON_OPEN );
            break;
        } else if( t == ter_t_door_o ) {
            add_message( rt, tut_lesson::LESSON_CLOSE );
            break;
        } else if( t == ter_t_door_locked_interior ) {
            add_message( rt, tut_lesson::LESSON_LOCKED_DOOR );
            break;
        } else if( t == ter_t_window ) {
            add_message( rt, tut_lesson::LESSON_WINDOW );
            break;
        } else if( here.furn( p ) == furn_f_rack ) {
            add_message( rt, tut_lesson::LESSON_EXAMINE );
            break;
        } else if( t == ter_t_stairs_down ) {
            add_message( rt, tut_lesson::LESSON_STAIRS );
            break;
        } else if( t == ter_t_water_dispenser ) {
            add_message( rt, tut_lesson::LESSON_PICKUP_WATER );
            break;
        } else if( here.tr_at( p ).id == tr_bubblewrap ) {
            add_message( rt, tut_lesson::LESSON_ACT_BUBBLEWRAP );
            break;
        }
    }

    if( !here.i_at( pos.xy() ).empty() ) {
        add_message( rt, tut_lesson::LESSON_PICKUP );
    }

    const trap &tr = here.tr_at( pos );
    if( tr == tr_tutorial_11 ) {
        player_character.set_hunger( 100 );
        player_character.metabolism().stomach.empty();
    } else if( tr == tr_tutorial_13 ) {
        player_character.set_pain( 20 );
    }
}

void tutorial_game::per_turn()
{
    // STEP3-LEGACY-WRAPPER (LF-ONLY): tutorial_game::per_turn fallback for unbound caller
    ccb::sim::WorldRuntime *const rt = world() != nullptr ? world() :
                                       ( g != nullptr ? &g->runtime() : nullptr );
    per_turn( rt );
}

void tutorial_game::pre_action( action_id &act, ccb::sim::WorldRuntime *const rt )
{
    bind_world( rt );
    pre_action( act );
}

void tutorial_game::pre_action( action_id &act )
{
    switch( act ) {
        case ACTION_SAVE:
        case ACTION_QUICKSAVE:
            ccb::sim::prompts::notify_gameplay_popup(
                "gamemode_tutorial::save_warning",
                _( "You're saving a tutorial - the tutorial world lacks certain features of normal worlds.  "
                   "Weird things might happen when you load this save.  You have been warned." ) );
            break;
        default:
            // Other actions are fine.
            break;
    }
}

void tutorial_game::post_action( action_id act, ccb::sim::WorldRuntime *const rt )
{
    if( rt == nullptr ) {
        return;
    }
    bind_world( rt );
    Character &player_character = rt->player();
    switch( act ) {
        case ACTION_OPEN:
            add_message( rt, tut_lesson::LESSON_CLOSE );
            break;

        case ACTION_FIRE:
            if( player_character.get_wielded_item() && player_character.get_wielded_item()->is_gun() ) {
                add_message( rt, tut_lesson::LESSON_RECOIL );
            }
            break;

        case ACTION_CLOSE:
            add_message( rt, tut_lesson::LESSON_SMASH );
            break;

        case ACTION_USE: {
            if( player_character.has_amount( itype_grenade_act, 1 ) ) {
                add_message( rt, tut_lesson::LESSON_ACT_GRENADE );
            }

            if( player_character.inventory_state().last_item == itype_codeine ) {
                add_message( rt, tut_lesson::LESSON_TOOK_PAINKILLER );
            }
        }
        break;

        case ACTION_EAT:
            if( player_character.inventory_state().last_item == itype_cig ) {
                add_message( rt, tut_lesson::LESSON_TOOK_CIG );
            } else if( player_character.inventory_state().last_item == itype_water_clean ) {
                add_message( rt, tut_lesson::LESSON_DRANK_WATER );
            }
            break;

        case ACTION_WEAR: {
            item it( player_character.inventory_state().last_item, calendar::turn_zero );
            if( ccb::domains::items::is_holster( it ) ) {
                add_message( rt, tut_lesson::LESSON_HOLSTERS_ACTIVATE );
            } else if( ccb::domains::items::has_pocket_type( it,  pocket_type::CONTAINER ) ) {
                add_message( rt, tut_lesson::LESSON_WORE_STORAGE );
            } else if( it.is_armor() ) {
                if( ccb::domains::items::get_env_resist( it ) >= 2 ) {
                    add_message( rt, tut_lesson::LESSON_WORE_MASK );
                } else if( ccb::domains::items::get_avg_coverage( it ) >= 2 || ccb::domains::items::get_thickness( it ) >= 2 ) {
                    add_message( rt, tut_lesson::LESSON_WORE_ARMOR );
                }

            }
        }
        break;

        case ACTION_PICKUP: {
            item it( player_character.inventory_state().last_item, calendar::turn_zero );
            struct tutorial_item_rule {
                bool ( *matches )( const item & );
                tut_lesson lesson;
            };
            static constexpr std::array<tutorial_item_rule, 6> pickup_lessons = { {
                { []( const item & cand ) { return cand.is_armor(); }, tut_lesson::LESSON_GOT_ARMOR },
                { []( const item & cand ) { return cand.is_gun(); }, tut_lesson::LESSON_GOT_GUN },
                { []( const item & cand ) { return cand.is_ammo(); }, tut_lesson::LESSON_GOT_AMMO },
                { []( const item & cand ) { return cand.is_tool(); }, tut_lesson::LESSON_GOT_TOOL },
                { []( const item & cand ) { return cand.is_food(); }, tut_lesson::LESSON_GOT_FOOD },
                { []( const item & cand ) { return cand.is_melee(); }, tut_lesson::LESSON_GOT_WEAPON },
            } };
            for( const tutorial_item_rule &rule : pickup_lessons ) {
                if( rule.matches( it ) ) {
                    add_message( rt, rule.lesson );
                    break;
                }
            }
        }
        break;

        case ACTION_SAVE:
            rt->weather()->forced_temperature.reset();
            break;

        default:
            // TODO: add more actions here
            break;

    }
}

void tutorial_game::post_action( action_id act )
{
    // STEP3-LEGACY-WRAPPER (LF-ONLY): legacy_frontends/input/handle_action.cpp post_action lacks WorldRuntime*
    ccb::sim::WorldRuntime *const rt = world() != nullptr ? world() :
                                       ( g != nullptr ? &g->runtime() : nullptr );
    post_action( act, rt );
}

void tutorial_game::add_message( ccb::sim::WorldRuntime *const rt, tut_lesson lesson )
{
    if( rt == nullptr || tutorials_seen[lesson] ) {
        return;
    }
    tutorials_seen[lesson] = true;
    ccb::sim::session::invalidate_main_ui();
    std::string translated_lesson = SNIPPET.get_snippet_by_id( snippet_id(
                                        io::enum_to_string<tut_lesson>( lesson ) ) ).value_or( translation() ).translated();
    Character &player_character = rt->player();
    parse_tags( translated_lesson, player_character, player_character );
    ccb::sim::prompts::notify_gameplay_popup_ontop(
        "gamemode_tutorial::lesson", translated_lesson );
}
