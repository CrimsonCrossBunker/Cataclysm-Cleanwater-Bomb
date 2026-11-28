#include <activity_tracker.h>
#include <body_part_set.h>
#include <bodypart.h>
#include <character_id.h>
#include <compatibility.h>
#include <craft_command.h>
#include <creature.h>
#include <damage.h>
#include <flat_set.h>
#include <global_vars.h>
#include <grab.h>
#include <item_source.h>
#include <kill_statistics.h>
#include <lua_platform_state.h>
#include <memory_fast.h>
#include <pimpl.h>
#include <player_activity.h>
#include <pocket_type.h>
#include <point.h>
#include <ranged.h>
#include <safe_reference.h>
#include <sleep.h>
#include <subbodypart.h>
#include <tool_activity_target.h>
#include <type_id.h>
#include <visitable.h>
#include <weighted_list.h>

#include "character_action_guard.h"
#include "item_activation.h"
#include "item_consumption.h"

#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <functional>
#include <iterator>
#include <memory>
#include <numeric>
#include <optional>
#include <tuple>
#include <utility>
#include <vector>

#include "action.h"
#include "activity_actor.h"
#include "activity_actor_definitions.h"
#include "addiction.h"
#include "anatomy.h"
#include "avatar_action.h"
#include "bionics.h"
#include "bonuses.h"
#include "cached_options.h"
#include "calendar.h"
#include "cata_utility.h"
#include "catacharset.h"
#include "character_attire.h"
#include "character_martial_arts.h"
#include "city.h"
#include "clone_ptr.h"
#include "color.h"
#include "combat_training.h"
#include "coordinates.h"
#include "craft_reservation.h"
#include "creature_tracker.h"
#include "current_map.h"
#include "debug.h"
#include "dialogue.h"
#include "display.h"
#include "effect.h"
#include "effect_source.h"
#include "enums.h"
#include "event.h"
#include "event_bus.h"
#include "faction.h"
#include "fault.h"
#include "field.h"
#include "field_type.h"
#include "flag.h"
#include "game_constants.h"
#include "inventory.h"
#include "item_location.h"
#include "item_pocket.h"
#include "item_reload.h"
#include "item_repair.h"
#include "item_stack.h"
#include "itype.h"
#include "iuse_actor.h"
#include "line.h"
#include "lua_platform_hooks.h"
#include "lua_platform_runtime.h"
#include "magic.h"
#include "magic_enchantment.h"
#include "map_iterator.h"
#include "map_scale_constants.h"
#include "map_selector.h"
#include "mapdata.h"
#include "martialarts.h"
#include "math_defines.h"
#include "math_parser_diag_value.h"
#include "memorial_logger.h"
#include "messages.h"
#include "monster.h"
#include "morale.h"
#include "move_mode.h"
#include "mtype.h"
#include "mutation.h"
#include "omdata.h"
#include "options.h"
#include "output.h"
#include "overlay_ordering.h"
#include "overmap_types.h"
#include "overmapbuffer.h"
#include "pathfinding.h"
#include "profession.h"
#include "proficiency.h"
#include "recipe_dictionary.h"
#include "requirements.h"
#include "ret_val.h"
#include "riding_config.h"
#include "rng.h"
#include "scent_map.h"
#include "skill.h"
#include "sounds.h"
#include "stomach.h"
#include "string_formatter.h"
#include "submap.h"  // IWYU pragma: keep
#include "temp_crafting_inventory.h"
#include "translation.h"
#include "translations.h"
#include "trap.h"
#include "units.h"
#include "value_ptr.h"
#include "veh_type.h"
#include "vehicle_selector.h"
#include "viewer.h"
#include "vitamin.h"
#include "vpart_position.h"
#include "weather.h"
#include "worldfactory.h"


static const character_modifier_id
character_modifier_crawl_speed_movecost_mod( "crawl_speed_movecost_mod" );
static const character_modifier_id character_modifier_limb_run_cost_mod( "limb_run_cost_mod" );
static const character_modifier_id
character_modifier_move_mode_move_cost_mod( "move_mode_move_cost_mod" );
static const character_modifier_id
character_modifier_stamina_move_cost_mod( "stamina_move_cost_mod" );
static const efftype_id effect_downed( "downed" );
static const efftype_id effect_stunned( "stunned" );
static const efftype_id effect_winded( "winded" );
static const json_character_flag json_flag_GLIDE( "GLIDE" );
static const json_character_flag json_flag_LEVITATION( "LEVITATION" );
static const json_character_flag json_flag_NO_WING_GLIDING( "NO_WING_GLIDING" );
static const json_character_flag json_flag_SNOWWALKING( "SNOWWALKING" );
static const json_character_flag json_flag_TOUGH_FEET( "TOUGH_FEET" );
static const json_character_flag json_flag_WATERWALKING( "WATERWALKING" );
static const json_character_flag json_flag_WINGS_2( "WINGS_2" );
static const json_character_flag json_flag_WING_ARMS( "WING_ARMS" );
static const move_mode_id move_mode_crouch( "crouch" );
static const move_mode_id move_mode_walk( "walk" );
static const proficiency_id proficiency_prof_parkour( "prof_parkour" );
static const skill_id skill_swimming( "swimming" );
static const trait_id trait_CHLOROMORPH( "CHLOROMORPH" );
static const trait_id trait_CLUMSY( "CLUMSY" );
static const trait_id trait_DEBUG_SILENT( "DEBUG_SILENT" );
static const trait_id trait_DEFT( "DEFT" );
static const trait_id trait_M_IMMUNE( "M_IMMUNE" );
static const trait_id trait_ROOTS3( "ROOTS3" );

bool Character::can_run() const
{
    return get_stamina() > 0 && !has_effect( effect_winded ) && enough_working_legs();
}

move_mode_id Character::current_movement_mode() const
{
    return body_state_.move_mode;
}

bool Character::movement_mode_is( const move_mode_id &mode ) const
{
    return body_state_.move_mode == mode;
}

bool Character::is_running() const
{
    return body_state_.move_mode->type() == move_mode_type::RUNNING;
}

bool Character::is_walking() const
{
    return body_state_.move_mode->type() == move_mode_type::WALKING;
}

bool Character::is_crouching() const
{
    return body_state_.move_mode->type() == move_mode_type::CROUCHING;
}

bool Character::is_prone() const
{
    return body_state_.move_mode->type() == move_mode_type::PRONE;
}

int Character::footstep_sound() const
{
    if( has_trait( trait_DEBUG_SILENT ) ) {
        return 0;
    }

    double volume = is_stealthy() ? 3 : 6;
    if( volume > 0 ) {
        volume *= current_movement_mode()->sound_mult();
        if( is_mounted() ) {
            monster *mons = body_state_.mounted_creature.get();
            switch( mons->get_size() ) {
                case creature_size::tiny:
                    volume = 0; // No sound for the tinies
                    break;
                case creature_size::small:
                    volume /= 3;
                    break;
                case creature_size::medium:
                    break;
                case creature_size::large:
                    volume *= 1.5;
                    break;
                case creature_size::huge:
                    volume *= 2;
                    break;
                default:
                    break;
            }
            if( mons->has_flag( mon_flag_LOUDMOVES ) ) {
                volume += 6;
            } else if( mons->has_flag( mon_flag_QUIETMOVES ) ) {
                volume /= 2;
            }
        } else {
            volume = calculate_by_enchantment( volume, enchant_vals::mod::FOOTSTEP_NOISE );
        }
    }
    return std::round( volume );
}

int Character::clatter_sound() const
{
    return inventory_.worn.clatter_sound();
}

void Character::make_footstep_noise() const
{
    if( is_hallucination() ) {
        return;
    }

    const int volume = footstep_sound();
    if( volume <= 0 ) {
        return;
    }
    if( is_mounted() ) {
        sounds::sound( pos_bub(), volume, sounds::sound_t::movement,
                       body_state_.mounted_creature.get()->type->get_footsteps(),
                       false, "none", "none" );
    } else {
        sounds::sound( pos_bub(), volume, sounds::sound_t::movement, _( "footsteps" ), true,
                       "none", "none" );    // Sound of footsteps may awaken nearby monsters
    }
    sfx::do_footstep( *this );
}

void Character::make_clatter_sound() const
{

    const int volume = clatter_sound();
    if( volume <= 0 ) {
        return;
    }
    sounds::sound( pos_bub(), volume, sounds::sound_t::movement, _( "clattering equipment" ), true,
                   "none", "none" );   // Sound of footsteps may awaken nearby monsters
}

void Character::set_player_movement_mode( const move_mode_id &new_mode )
{
    if( !new_mode.is_valid() ) {
        return;
    }
    map &here = get_map();

    if( can_switch_to( new_mode ) ) {
        if( is_hauling() && new_mode->stop_hauling() ) {
            stop_hauling();
        }
        add_msg_if_player( new_mode->change_message( true, get_steed_type() ) );
        body_state_.move_mode = new_mode;
        // Enchantments based on move modes can stack inappropriately without a recalc here
        recalculate_enchantment_cache();
        // crouching affects visibility
        //TODO: Replace with dirtying vision_transparency_cache
        here.set_transparency_cache_dirty( pos_bub() );
        here.set_seen_cache_dirty( posz() );
        body_state_.recoil = MAX_RECOIL;
    } else {
        add_msg_if_player( new_mode->change_message( false, get_steed_type() ) );
    }
}

void Character::set_movement_mode( const move_mode_id &new_mode )
{
    set_player_movement_mode( new_mode );
}

void Character::reset_move_mode()
{
    if( !is_walking() ) {
        set_movement_mode( move_mode_walk );
    }
}

void Character::activate_crouch_mode()
{
    if( !is_crouching() ) {
        set_movement_mode( move_mode_crouch );
    }
}

bool Character::is_waiting_to_change_mode_mode() const
{
    return body_state_.move_mode != body_state_.desired_move_mode;
}

void Character::set_desired_movement_mode( const move_mode_id &new_mode )
{
    if( can_switch_to( new_mode ) ) {
        add_msg_if_player( new_mode->prepare_message( get_steed_type() ) );
        body_state_.desired_move_mode = new_mode;
    } else {
        add_msg_if_player( new_mode->change_message( false, get_steed_type() ) );
    }
}

move_mode_id Character::get_desired_move_mode() const
{
    return body_state_.desired_move_mode;
}

bool Character::can_switch_to( const move_mode_id &mode ) const
{
    if( get_steed_type() == steed_type::ANIMAL &&
        ( mode->type() == move_mode_type::PRONE || mode->type() == move_mode_type::CROUCHING ) ) {
        return false;
    }
    // Only running modes are restricted at the moment and only when its your legs doing the running
    return get_steed_type() != steed_type::NONE || mode->type() != move_mode_type::RUNNING || can_run();
}

int Character::move_mode_switch_cost( const move_mode_id &old_mode,
                                      const move_mode_id &new_mode ) const
{
    const int standing_crouch_base_cost = 50;
    const int crouch_prone_base_cost = 100;
    float weight_ratio = static_cast<float>( weight_carried().value() ) /
                         static_cast<float>( weight_capacity().value() );
    int move_cost = 0;
    if( ( old_mode->type() == move_mode_type::PRONE && new_mode->type() == move_mode_type::WALKING ) ||
        ( old_mode->type() == move_mode_type::PRONE && new_mode->type() == move_mode_type::RUNNING ) ||
        ( old_mode->type() == move_mode_type::WALKING && new_mode->type() == move_mode_type::PRONE ) ||
        ( old_mode->type() == move_mode_type::RUNNING && new_mode->type() == move_mode_type::PRONE ) ) {
        // Two steps of change prone to standing or standing to prone, so it costs both
        move_cost = standing_crouch_base_cost + crouch_prone_base_cost;

    } else if( ( old_mode->type() == move_mode_type::PRONE &&
                 new_mode->type() == move_mode_type::CROUCHING ) ||
               ( old_mode->type() == move_mode_type::CROUCHING && new_mode->type() == move_mode_type::PRONE ) ) {
        // One step of change prone to crouch or crouch to prone
        move_cost = crouch_prone_base_cost;

    } else if( ( old_mode->type() == move_mode_type::CROUCHING &&
                 new_mode->type() == move_mode_type::WALKING ) ||
               ( old_mode->type() == move_mode_type::CROUCHING && new_mode->type() == move_mode_type::RUNNING ) ||
               ( old_mode->type() == move_mode_type::WALKING && new_mode->type() == move_mode_type::CROUCHING ) ||
               ( old_mode->type() == move_mode_type::RUNNING && new_mode->type() == move_mode_type::CROUCHING ) ) {
        // One step of change walking to crouch or crouch to walking
        move_cost = standing_crouch_base_cost;
    }

    // If we're carrying more than we should, make it cost more
    if( weight_ratio > 1 ) {
        move_cost *= weight_ratio;
    }

    // 50% less cost with deft
    if( has_trait( trait_DEFT ) ) {
        move_cost /= 2;
    }

    // 50% more cost with clumsy
    if( has_trait( trait_CLUMSY ) ) {
        move_cost *= 1.5;
    }

    return move_cost;
}



void Character::on_move( const tripoint_abs_ms &old_pos )
{
    Creature::on_move( old_pos );
    // Ugly to compare a tripoint_bub_ms with a tripoint_abs_ms, but the 'z' component
    // is the same regardless of the x/y reference point.
    if( this->posz() != old_pos.z() ) {
        // Make sure caches are rebuilt in a timely manner to ensure companions aren't
        // caught in the "dark" because the caches aren't updated on their next move.
        get_map().build_map_cache( this->posz() );
    }
    // In case we've moved out of range of lifting assist.
    if( inventory_.using_lifting_assist ) {
        invalidate_weight_carried_cache();
    }
}


int Character::run_cost( int base_cost, bool diag,
                         const std::optional<tripoint_bub_ms> &destination ) const
{
    float movecost = static_cast < float >( base_cost );
    if( diag ) {
        movecost /= M_SQRT2; // because effect logic assumes 100 base cost
    }
    run_cost_effects( movecost, destination );
    if( diag ) {
        movecost *= M_SQRT2;
    }
    return static_cast < int >( movecost );
}

std::vector < run_cost_effect > Character::run_cost_effects( float &movecost,
        const std::optional<tripoint_bub_ms> &destination ) const
{
    std::vector < run_cost_effect > effects;

    auto run_cost_effect_add = [&movecost, &effects]( float mod, const std::string & desc ) {
        if( mod != 0 ) {
            run_cost_effect effect { desc, 1.0, mod };
            effects.push_back( effect );
            movecost += mod;
        }
    };

    auto run_cost_effect_mul = [&movecost, &effects]( float mod, const std::string & desc ) {
        if( mod != 1.0 ) {
            run_cost_effect effect { desc, mod, 0.0 };
            effects.push_back( effect );
            movecost *= mod;
        }
    };

    const bool flatground = movecost < 105;
    map &here = get_map();
    // The "FLAT" tag includes soft surfaces, so not a good fit.
    const bool on_road = flatground && here.has_flag( ter_furn_flag::TFLAG_ROAD, pos_bub() );
    const bool on_fungus = here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_FUNGUS, pos_bub() );
    const bool water_walking = here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_SWIMMABLE, pos_bub() ) &&
                               has_flag( json_flag_WATERWALKING );


    if( is_mounted() ) {
        // Ignore mech movemodes
        // TODO: Figure what to do with mech movemodes
        if( get_steed_type() != steed_type::MECH ) {
            run_cost_effect_mul( 1.0 / get_modifier( character_modifier_move_mode_move_cost_mod ),
                                 //TODO get these strings from elsewhere
                                 is_running() ? _( "Running" ) :
                                 is_crouching() ? _( "Crouching" ) :
                                 is_prone() ? _( "Prone" ) : _( "Walking" )
                               );
            const riding_config &config = get_riding_config();
            const double riding_multiplier = std::max(
                                                 config.minimum_move_cost_multiplier,
                                                 ( 1.0 + config.mounted_move_cost_penalty -
                                                   get_skill_level( skill_swimming ) * config.move_cost_skill_reduction ) *
                                                 body_state_.mounted_creature->pet_equipment_mounted_move_cost_multiplier() );
            run_cost_effect_mul( riding_multiplier, _( "Mounted movement" ) );
        }
        return effects;
    }

    if( water_walking ) {
        movecost = 100;
    }

    if( movecost > 105 ) {
        float obstacle_mult = enchantment_cache->modify_value( enchant_vals::mod::MOVECOST_OBSTACLE_MOD,
            1 );
        run_cost_effect_mul( obstacle_mult, _( "Obstacle Muts." ) );

        if( has_proficiency( proficiency_prof_parkour ) && !is_prone() ) {
            run_cost_effect_mul( 0.5, _( "Parkour" ) );
        }


        if( movecost < 100 ) {
            run_cost_effect effect { _( "Bonuses Capped" ) };
            effects.push_back( effect );
            movecost = 100;
        }
    }
    if( has_trait( trait_M_IMMUNE ) && on_fungus ) {
        if( movecost > 75 ) {
            // Mycal characters are faster on their home territory, even through things like shrubs
            run_cost_effect_add( 75 - movecost, _( "Mycus on Fungus" ) );
        }
    }

    if( is_prone() ) {
        run_cost_effect_mul( get_modifier( character_modifier_crawl_speed_movecost_mod ),
                             _( "Crawling" ) );
    } else {
        run_cost_effect_mul( get_modifier( character_modifier_limb_run_cost_mod ),
                             _( "Encum./Wounds" ) );
    }

    if( flatground ) {
        float flatground_mult = enchantment_cache->modify_value( enchant_vals::mod::MOVECOST_FLATGROUND_MOD,
            1 );
        run_cost_effect_mul( flatground_mult, _( "Flat Ground Mut." ) );
    }

    if( worn_with_flag( flag_FIN ) ) {
        run_cost_effect_mul( 1.5f, _( "Swim Fins" ) );
    }

    if( worn_with_flag( flag_ROLLER_INLINE ) ) {
        if( on_road ) {
            if( is_running() ) {
                run_cost_effect_mul( 0.5f, _( "Inline Skates" ) );
            } else if( is_walking() ) {
                run_cost_effect_mul( 0.85f, _( "Inline Skates" ) );
            }
        } else {
            run_cost_effect_mul( 1.5f, _( "Inline Skates" ) );
        }
    }

    // Quad skates might be more stable than inlines,
    // but that also translates into a slower speed when on good surfaces.
    if( worn_with_flag( flag_ROLLER_QUAD ) ) {
        if( on_road ) {
            if( is_running() ) {
                run_cost_effect_mul( 0.7f, _( "Roller Skates" ) );
            } else if( is_walking() ) {
                run_cost_effect_mul( 0.85f, _( "Roller Skates" ) );
            }
        } else {
            run_cost_effect_mul( 1.3f, _( "Roller Skates" ) );
        }
    }

    // Skates with only one wheel (roller shoes) are fairly less stable
    // and fairly slower as well
    if( worn_with_flag( flag_ROLLER_ONE ) ) {
        if( on_road ) {
            if( is_running() ) {
                run_cost_effect_mul( 0.85f, _( "Heelys" ) );
            } else if( is_walking() ) {
                run_cost_effect_mul( 0.9f, _( "Heelys" ) );
            }
        } else {
            run_cost_effect_mul( 1.1f, _( "Heelys" ) );
        }
    }

    // Additional move cost for moving barefoot only if we're not swimming
    if( !here.has_flag( ter_furn_flag::TFLAG_DEEP_WATER, pos_bub() ) ) {
        // ROOTS3 does slow you down as your roots are probing around for nutrients,
        // whether you want them to or not.  ROOTS1 is just too squiggly without shoes
        // to give you some stability.  Plants are a bit of a slow-mover.  Deal.
        const bool mutfeet = has_flag( json_flag_TOUGH_FEET ) || worn_with_flag( flag_TOUGH_FEET );
        bool no_left_shoe = false;
        bool no_right_shoe = false;
        if( !is_wearing_shoes( side::LEFT ) && !mutfeet ) {
            no_left_shoe = true;
        }
        if( !is_wearing_shoes( side::RIGHT ) && !mutfeet ) {
            no_right_shoe = true;
        }
        if( no_left_shoe && no_right_shoe ) {
            run_cost_effect_add( 16, _( "No Shoes" ) );
        } else if( no_left_shoe ) {
            run_cost_effect_add( 8, _( "No Left Shoe" ) );
        } else if( no_right_shoe ) {
            run_cost_effect_add( 8, _( "No Right Shoe" ) );
        }
    }

    if( ( has_trait( trait_ROOTS3 ) || has_trait( trait_CHLOROMORPH ) ) &&
        here.has_flag( ter_furn_flag::TFLAG_DIGGABLE, pos_bub() ) && is_barefoot() ) {
        run_cost_effect_add( 10, _( "Roots" ) );
    }

    if( !has_flag( json_flag_LEVITATION ) && !has_flag( json_flag_SNOWWALKING ) &&
        !( is_mounted() && body_state_.mounted_creature && body_state_.mounted_creature->flies() ) ) {
        const int penalty = snow_move_penalty(
                                get_weather().get_snow_cover( here, destination.value_or( pos_bub() ) ) );
        if( penalty > 0 ) {
            run_cost_effect_add( penalty, _( "Snow" ) );
        }
    }

    run_cost_effect_add( enchantment_cache->get_value_add( enchant_vals::mod::MOVE_COST ),
                         _( "Enchantments" ) );
    run_cost_effect_mul( std::max( 0.01,
                                   1.0 + enchantment_cache->get_value_multiply( enchant_vals::mod::MOVE_COST ) ),
                         _( "Enchantments" ) );

    run_cost_effect_mul( 1.0 / get_modifier( character_modifier_stamina_move_cost_mod ),
                         _( "Stamina" ) );
    run_cost_effect_mul( 1.0 / get_modifier( character_modifier_move_mode_move_cost_mod ),
                         //TODO get these strings from elsewhere
                         is_running() ? _( "Running" ) :
                         is_crouching() ? _( "Crouching" ) :
                         is_prone() ? _( "Prone" ) : _( "Walking" )
                       );

    if( !is_mounted() && !is_prone() && has_effect( effect_downed ) ) {
        run_cost_effect_mul( get_modifier( character_modifier_crawl_speed_movecost_mod ) * 2.5,
                             _( "Downed" ) );
    }

    // minimum possible movecost is 1, no infinispeed
    movecost = std::max( 1.0f, movecost );

    return effects;
}


bool Character::defer_move( const tripoint_bub_ms &next )
{
    // next must be adjacent to current pos
    if( square_dist( next, pos_bub() ) != 1 ) {
        return false;
    }
    if( !is_auto_moving() && !has_destination() ) {
        // A manually initiated automatic mining action also needs a real
        // one-step route, including ordinary collision and arrival handling.
        set_destination( { next } );
        return true;
    }
    // Native opening/mining can already have queued this step before its
    // movement result is processed. Retrying the same step is idempotent.
    if( has_destination() && mind_.auto_move_route.front() == next ) {
        mind_.next_expected_position = pos_bub();
        return true;
    }
    // next must be adjacent to subsequent move in any preexisting automove route
    if( has_destination() && square_dist( mind_.auto_move_route.front(), next ) != 1 ) {
        return false;
    }
    mind_.auto_move_route.insert( mind_.auto_move_route.begin(), next );
    mind_.next_expected_position = pos_bub();
    return true;
}


void Character::set_underwater( bool u )
{
    if( underwater != u ) {
        underwater = u;
        recalc_sight_limits();
    }
}



bool Character::can_fly()
{
    const character_action_guard lifetime( *this );
    return move_effects( false ) && lifetime && can_glide();
}

bool Character::can_glide() const
{
    if( has_effect( effect_stunned ) ) {
        return false;
    }
    // GLIDE is for artifacts or things like jetpacks that don't care if you're tired or hurt.
    if( has_flag( json_flag_GLIDE ) ) {
        return true;
    }
    if( ( count_flag( json_flag_WINGS_2 ) >= 2 || count_flag( json_flag_WING_ARMS ) >= 2 ) &&
        !worn_with_flag( json_flag_NO_WING_GLIDING ) ) {

        if( 100 * weight_carried() / weight_capacity() > 50 ) {
            return false;
        }
        return true;
    }
    return false;
}

// FIXME: Relies on hardcoded bash damage type


int Character::climbing_cost( const tripoint_bub_ms &from, const tripoint_bub_ms &to ) const
{
    map &here = get_map();
    if( !here.valid_move( from, to, false, true ) ) {
        return 0;
    }

    const int diff = here.climb_difficulty( from );

    if( diff > 5 ) {
        return 0;
    }

    return 50 + diff * 100;
    // TODO: All sorts of mutations, equipment weight etc.
}
