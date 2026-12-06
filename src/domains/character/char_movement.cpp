#include "activities/activity_tracker.h"
#include "domains/character/body_part_set.h"
#include "domains/character/bodypart.h"
#include "domains/character/character_id.h"
#include "domains/systems/compatibility.h"
#include "domains/crafting/craft_command.h"
#include "domains/creatures/creature.h"
#include "domains/combat/damage.h"
#include "domains/systems/flat_set.h"
#include "domains/systems/global_vars.h"
#include "domains/movement/grab.h"
#include "domains/items/item_source.h"
#include "domains/combat/kill_statistics.h"
#include "domains/systems/memory_fast.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/combat/ranged.h"
#include "domains/systems/safe_reference.h"
#include "domains/character/sleep.h"
#include "domains/character/subbodypart.h"
#include "activities/tool_activity_target.h"
#include "domains/systems/type_id.h"
#include "domains/items/visitable.h"
#include "domains/systems/weighted_list.h"

#include "domains/character/character_action_guard.h"
#include "domains/items/item_activation.h"
#include "domains/items/item_consumption.h"
#include "sim/world/world_runtime.h"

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

#include "domains/game/action.h"
#include "activities/activity_actor.h"
#include "activities/activity_actor_definitions.h"
#include "domains/character/addiction.h"
#include "domains/character/anatomy.h"
#include "domains/character/avatar_action.h"
#include "domains/character/bionics.h"
#include "domains/combat/bonuses.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_martial_arts.h"
#include "domains/worldgen/city.h"
#include "domains/systems/clone_ptr.h"
#include "domains/systems/color.h"
#include "domains/combat/combat_training.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/current_map.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/systems/display.h"
#include "domains/character/effect.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/npc/faction.h"
#include "domains/items/fault.h"
#include "domains/map/field.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/systems/game_constants.h"
#include "domains/items/inventory.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_reload.h"
#include "domains/items/item_repair.h"
#include "domains/items/item_stack.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/map/line.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/character/martialarts.h"
#include "domains/systems/math_defines.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/memorial_logger.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/character/morale.h"
#include "domains/movement/move_mode.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/systems/overlay_ordering.h"
#include "domains/worldgen/overmap_types.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/map/pathfinding.h"
#include "domains/systems/profession.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "domains/creatures/riding_config.h"
#include "domains/systems/rng.h"
#include "domains/creatures/scent_map.h"
#include "domains/character/skill.h"
#include "domains/systems/sounds.h"
#include "domains/character/stomach.h"
#include "domains/systems/string_formatter.h"
#include "domains/map/submap.h"  // IWYU pragma: keep
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/game/viewer.h"
#include "domains/character/vitamin.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/game/worldfactory.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/map_vision_ops.h"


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

bool ccb::domains::character::can_run( const Character &char_self )
{
    return char_self.get_stamina() > 0 && !char_self.has_effect( effect_winded ) && ccb::domains::character::enough_working_legs( char_self );
}

move_mode_id Character::current_movement_mode() const
{
    return body_state_.move_mode;
}

bool ccb::domains::character::movement_mode_is( const Character &char_self,  const move_mode_id &mode )
{
    return char_self.body_state().move_mode == mode;
}

bool Character::is_running() const
{
    return body_state_.move_mode->type() == move_mode_type::RUNNING;
}

bool ccb::domains::character::is_walking( const Character &char_self )
{
    return char_self.body_state().move_mode->type() == move_mode_type::WALKING;
}

bool Character::is_crouching() const
{
    return body_state_.move_mode->type() == move_mode_type::CROUCHING;
}

bool Character::is_prone() const
{
    return body_state_.move_mode->type() == move_mode_type::PRONE;
}

int ccb::domains::character::footstep_sound( const Character &char_self )
{
    if( char_self.has_trait( trait_DEBUG_SILENT ) ) {
        return 0;
    }

    double volume = char_self.is_stealthy() ? 3 : 6;
    if( volume > 0 ) {
        volume *= char_self.current_movement_mode()->sound_mult();
        if( char_self.is_mounted() ) {
            monster *mons = char_self.body_state().mounted_creature.get();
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
            volume = char_self.calculate_by_enchantment( volume, enchant_vals::mod::FOOTSTEP_NOISE );
        }
    }
    return std::round( volume );
}

int ccb::domains::character::clatter_sound( const Character &char_self )
{
    return char_self.inventory_state().worn.clatter_sound();
}

void ccb::domains::character::make_footstep_noise( const Character &char_self )
{
    if( char_self.is_hallucination() ) {
        return;
    }

    const int volume = ccb::domains::character::footstep_sound( char_self );
    if( volume <= 0 ) {
        return;
    }
    if( char_self.is_mounted() ) {
        sounds::sound( char_self.world(), char_self.pos_bub(), volume, sounds::sound_t::movement,
                       char_self.body_state().mounted_creature.get()->type->get_footsteps(),
                       false, "none", "none" );
    } else {
        sounds::sound( char_self.world(), char_self.pos_bub(), volume, sounds::sound_t::movement,
                       _( "footsteps" ), true, "none", "none" ); // Sound of footsteps may awaken nearby monsters
    }
    sfx::do_footstep( char_self );
}

void ccb::domains::character::make_clatter_sound( const Character &char_self )
{

    const int volume = ccb::domains::character::clatter_sound( char_self );
    if( volume <= 0 ) {
        return;
    }
    sounds::sound( char_self.world(), char_self.pos_bub(), volume, sounds::sound_t::movement,
                   _( "clattering equipment" ), true,
                   "none", "none" );   // Sound of footsteps may awaken nearby monsters
}

void ccb::domains::character::set_player_movement_mode( Character &char_self,  const move_mode_id &new_mode )
{
    if( !new_mode.is_valid() ) {
        return;
    }
    map &here = char_self.active_map();

    if( char_self.can_switch_to( new_mode ) ) {
        if( char_self.is_hauling() && new_mode->stop_hauling() ) {
            ccb::domains::character::stop_hauling( char_self );
        }
        char_self.add_msg_if_player( new_mode->change_message( true, char_self.get_steed_type() ) );
        char_self.body_state().move_mode = new_mode;
        // Enchantments based on move modes can stack inappropriately without a recalc here
        char_self.recalculate_enchantment_cache();
        // crouching affects visibility
        //TODO: Replace with dirtying vision_transparency_cache
        here.set_transparency_cache_dirty( char_self.pos_bub() );
        here.set_seen_cache_dirty( char_self.posz() );
        char_self.body_state().recoil = MAX_RECOIL;
    } else {
        char_self.add_msg_if_player( new_mode->change_message( false, char_self.get_steed_type() ) );
    }
}

void Character::set_movement_mode( const move_mode_id &new_mode )
{
    ccb::domains::character::set_player_movement_mode( *this,  new_mode );
}

void ccb::domains::character::reset_move_mode( Character &char_self )
{
    if( !ccb::domains::character::is_walking( char_self ) ) {
        char_self.set_movement_mode( move_mode_walk );
    }
}

void ccb::domains::character::activate_crouch_mode( Character &char_self )
{
    if( !char_self.is_crouching() ) {
        char_self.set_movement_mode( move_mode_crouch );
    }
}

bool ccb::domains::character::is_waiting_to_change_mode_mode( const Character &char_self )
{
    return char_self.body_state().move_mode != char_self.body_state().desired_move_mode;
}

void ccb::domains::character::set_desired_movement_mode( Character &char_self,  const move_mode_id &new_mode )
{
    if( char_self.can_switch_to( new_mode ) ) {
        char_self.add_msg_if_player( new_mode->prepare_message( char_self.get_steed_type() ) );
        char_self.body_state().desired_move_mode = new_mode;
    } else {
        char_self.add_msg_if_player( new_mode->change_message( false, char_self.get_steed_type() ) );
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
    return get_steed_type() != steed_type::NONE || mode->type() != move_mode_type::RUNNING || ccb::domains::character::can_run( *this );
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
        map &here = active_map();
        ccb::domains::maps::build_map_cache( here,  this->posz() );
    }
    // In case we've moved out of range of lifting assist.
    if( inventory_.using_lifting_assist ) {
        invalidate_weight_carried_cache();
    }
}


int ccb::domains::character::run_cost( const Character &char_self,  int base_cost, bool diag,
                         const std::optional<tripoint_bub_ms> &destination )
{
    float movecost = static_cast < float >( base_cost );
    if( diag ) {
        movecost /= M_SQRT2; // because effect logic assumes 100 base cost
    }
    ccb::domains::character::run_cost_effects( char_self,  movecost, destination );
    if( diag ) {
        movecost *= M_SQRT2;
    }
    return static_cast < int >( movecost );
}

namespace
{

void add_run_cost_effect( float &movecost, std::vector<run_cost_effect> &effects, float mod,
                          const std::string &desc )
{
    if( mod != 0 ) {
        effects.push_back( run_cost_effect{ desc, 1.0, mod } );
        movecost += mod;
    }
}

void mul_run_cost_effect( float &movecost, std::vector<run_cost_effect> &effects, float mod,
                          const std::string &desc )
{
    if( mod != 1.0 ) {
        effects.push_back( run_cost_effect{ desc, mod, 0.0 } );
        movecost *= mod;
    }
}

void apply_skate_run_cost( const Character &char_self, const flag_id &flag, bool on_road,
                           float run_mod, float walk_mod, float offroad_mod,
                           const std::string &label, float &movecost,
                           std::vector<run_cost_effect> &effects )
{
    if( !char_self.worn_with_flag( flag ) ) {
        return;
    }
    if( on_road ) {
        if( char_self.is_running() ) {
            mul_run_cost_effect( movecost, effects, run_mod, label );
        } else if( ccb::domains::character::is_walking( char_self ) ) {
            mul_run_cost_effect( movecost, effects, walk_mod, label );
        }
    } else {
        mul_run_cost_effect( movecost, effects, offroad_mod, label );
    }
}

void apply_footwear_run_cost_effects( const Character &char_self, map &here, bool on_road,
                                      float &movecost, std::vector<run_cost_effect> &effects )
{
    if( char_self.worn_with_flag( flag_FIN ) ) {
        mul_run_cost_effect( movecost, effects, 1.5f, _( "Swim Fins" ) );
    }

    apply_skate_run_cost( char_self, flag_ROLLER_INLINE, on_road, 0.5f, 0.85f, 1.5f,
                          _( "Inline Skates" ), movecost, effects );
    apply_skate_run_cost( char_self, flag_ROLLER_QUAD, on_road, 0.7f, 0.85f, 1.3f,
                          _( "Roller Skates" ), movecost, effects );
    apply_skate_run_cost( char_self, flag_ROLLER_ONE, on_road, 0.85f, 0.9f, 1.1f,
                          _( "Heelys" ), movecost, effects );

    // Additional move cost for moving barefoot only if we're not swimming
    if( !here.has_flag( ter_furn_flag::TFLAG_DEEP_WATER, char_self.pos_bub() ) ) {
        const bool mutfeet = char_self.has_flag( json_flag_TOUGH_FEET ) ||
                             char_self.worn_with_flag( flag_TOUGH_FEET );
        const bool no_left_shoe = !ccb::domains::character::is_wearing_shoes( char_self, side::LEFT ) &&
                                  !mutfeet;
        const bool no_right_shoe = !ccb::domains::character::is_wearing_shoes( char_self, side::RIGHT ) &&
                                   !mutfeet;
        if( no_left_shoe && no_right_shoe ) {
            add_run_cost_effect( movecost, effects, 16, _( "No Shoes" ) );
        } else if( no_left_shoe ) {
            add_run_cost_effect( movecost, effects, 8, _( "No Left Shoe" ) );
        } else if( no_right_shoe ) {
            add_run_cost_effect( movecost, effects, 8, _( "No Right Shoe" ) );
        }
    }

    if( ( char_self.has_trait( trait_ROOTS3 ) || char_self.has_trait( trait_CHLOROMORPH ) ) &&
        here.has_flag( ter_furn_flag::TFLAG_DIGGABLE, char_self.pos_bub() ) &&
        ccb::domains::character::is_barefoot( char_self ) ) {
        add_run_cost_effect( movecost, effects, 10, _( "Roots" ) );
    }
}

} // namespace

std::vector<run_cost_effect> ccb::domains::character::run_cost_effects( const Character &char_self,
        float &movecost, const std::optional<tripoint_bub_ms> &destination )
{
    std::vector<run_cost_effect> effects;
    const bool flatground = movecost < 105;
    map &here = char_self.active_map();
    // The "FLAT" tag includes soft surfaces, so not a good fit.
    const bool on_road = flatground && here.has_flag( ter_furn_flag::TFLAG_ROAD, char_self.pos_bub() );
    const bool on_fungus = here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_FUNGUS, char_self.pos_bub() );
    const bool water_walking = here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_SWIMMABLE,
                               char_self.pos_bub() ) && char_self.has_flag( json_flag_WATERWALKING );

    if( char_self.is_mounted() ) {
        if( char_self.get_steed_type() != steed_type::MECH ) {
            mul_run_cost_effect( movecost, effects,
                                 1.0 / ccb::domains::character::get_modifier( char_self,
                                         character_modifier_move_mode_move_cost_mod ),
                                 char_self.is_running() ? _( "Running" ) :
                                 char_self.is_crouching() ? _( "Crouching" ) :
                                 char_self.is_prone() ? _( "Prone" ) : _( "Walking" ) );
            const riding_config &config = get_riding_config();
            const double riding_multiplier = std::max(
                                                 config.minimum_move_cost_multiplier,
                                                 ( 1.0 + config.mounted_move_cost_penalty -
                                                   char_self.get_skill_level( skill_swimming ) * config.move_cost_skill_reduction ) *
                                                 char_self.body_state().mounted_creature->pet_equipment_mounted_move_cost_multiplier() );
            mul_run_cost_effect( movecost, effects, riding_multiplier, _( "Mounted movement" ) );
        }
        return effects;
    }

    if( water_walking ) {
        movecost = 100;
    }

    if( movecost > 105 ) {
        const float obstacle_mult = char_self.enchantment_cache->modify_value(
                                        enchant_vals::mod::MOVECOST_OBSTACLE_MOD, 1 );
        mul_run_cost_effect( movecost, effects, obstacle_mult, _( "Obstacle Muts." ) );
        if( char_self.has_proficiency( proficiency_prof_parkour ) && !char_self.is_prone() ) {
            mul_run_cost_effect( movecost, effects, 0.5, _( "Parkour" ) );
        }
        if( movecost < 100 ) {
            effects.push_back( run_cost_effect{ _( "Bonuses Capped" ) } );
            movecost = 100;
        }
    }
    if( char_self.has_trait( trait_M_IMMUNE ) && on_fungus && movecost > 75 ) {
        add_run_cost_effect( movecost, effects, 75 - movecost, _( "Mycus on Fungus" ) );
    }

    if( char_self.is_prone() ) {
        mul_run_cost_effect( movecost, effects, ccb::domains::character::get_modifier( char_self,
                             character_modifier_crawl_speed_movecost_mod ), _( "Crawling" ) );
    } else {
        mul_run_cost_effect( movecost, effects, ccb::domains::character::get_modifier( char_self,
                             character_modifier_limb_run_cost_mod ), _( "Encum./Wounds" ) );
    }

    if( flatground ) {
        const float flatground_mult = char_self.enchantment_cache->modify_value(
                                          enchant_vals::mod::MOVECOST_FLATGROUND_MOD, 1 );
        mul_run_cost_effect( movecost, effects, flatground_mult, _( "Flat Ground Mut." ) );
    }

    apply_footwear_run_cost_effects( char_self, here, on_road, movecost, effects );

    if( !char_self.has_flag( json_flag_LEVITATION ) && !char_self.has_flag( json_flag_SNOWWALKING ) &&
        !( char_self.is_mounted() && char_self.body_state().mounted_creature &&
           char_self.body_state().mounted_creature->flies() ) ) {
        const int penalty = ( char_self.world() != nullptr && char_self.world()->weather() != nullptr ) ?
                            snow_move_penalty( char_self.world()->weather()->get_snow_cover(
                                    here, destination.value_or( char_self.pos_bub() ) ) ) : 0;
        if( penalty > 0 ) {
            add_run_cost_effect( movecost, effects, penalty, _( "Snow" ) );
        }
    }

    add_run_cost_effect( movecost, effects,
                         char_self.enchantment_cache->get_value_add( enchant_vals::mod::MOVE_COST ),
                         _( "Enchantments" ) );
    mul_run_cost_effect( movecost, effects, std::max( 0.01,
                         1.0 + char_self.enchantment_cache->get_value_multiply( enchant_vals::mod::MOVE_COST ) ),
                         _( "Enchantments" ) );
    mul_run_cost_effect( movecost, effects,
                         1.0 / ccb::domains::character::get_modifier( char_self, character_modifier_stamina_move_cost_mod ),
                         _( "Stamina" ) );
    mul_run_cost_effect( movecost, effects,
                         1.0 / ccb::domains::character::get_modifier( char_self,
                                 character_modifier_move_mode_move_cost_mod ),
                         char_self.is_running() ? _( "Running" ) :
                         char_self.is_crouching() ? _( "Crouching" ) :
                         char_self.is_prone() ? _( "Prone" ) : _( "Walking" ) );

    if( !char_self.is_mounted() && !char_self.is_prone() && char_self.has_effect( effect_downed ) ) {
        mul_run_cost_effect( movecost, effects,
                             ccb::domains::character::get_modifier( char_self,
                                     character_modifier_crawl_speed_movecost_mod ) * 2.5,
                             _( "Downed" ) );
    }

    // minimum possible movecost is 1, no infinispeed
    movecost = std::max( 1.0f, movecost );
    return effects;
}


bool ccb::domains::character::defer_move( Character &char_self,  const tripoint_bub_ms &next )
{
    // next must be adjacent to current pos
    if( square_dist( next, char_self.pos_bub() ) != 1 ) {
        return false;
    }
    if( !char_self.is_auto_moving() && !char_self.has_destination() ) {
        // A manually initiated automatic mining action also needs a real
        // one-step route, including ordinary collision and arrival handling.
        ccb::domains::character::set_destination( char_self,  { next } );
        return true;
    }
    // Native opening/mining can already have queued this step before its
    // movement result is processed. Retrying the same step is idempotent.
    if( char_self.has_destination() && char_self.mind().auto_move_route.front() == next ) {
        char_self.mind().next_expected_position = char_self.pos_bub();
        return true;
    }
    // next must be adjacent to subsequent move in any preexisting automove route
    if( char_self.has_destination() && square_dist( char_self.mind().auto_move_route.front(), next ) != 1 ) {
        return false;
    }
    char_self.mind().auto_move_route.insert( char_self.mind().auto_move_route.begin(), next );
    char_self.mind().next_expected_position = char_self.pos_bub();
    return true;
}


void ccb::domains::character::set_underwater( Character &char_self,  bool u )
{
    if( char_self.underwater != u ) {
        char_self.underwater = u;
        ccb::domains::character::recalc_sight_limits( char_self );
    }
}



bool ccb::domains::character::can_fly( Character &char_self )
{
    const character_action_guard lifetime( char_self );
    return char_self.move_effects( false ) && lifetime && ccb::domains::character::can_glide( char_self );
}

bool ccb::domains::character::can_glide( const Character &char_self )
{
    if( char_self.has_effect( effect_stunned ) ) {
        return false;
    }
    // GLIDE is for artifacts or things like jetpacks that don't care if you're tired or hurt.
    if( char_self.has_flag( json_flag_GLIDE ) ) {
        return true;
    }
    if( ( ccb::domains::character::count_flag( char_self,  json_flag_WINGS_2 ) >= 2 || ccb::domains::character::count_flag( char_self,  json_flag_WING_ARMS ) >= 2 ) &&
        !char_self.worn_with_flag( json_flag_NO_WING_GLIDING ) ) {

        if( 100 * char_self.weight_carried() / char_self.weight_capacity() > 50 ) {
            return false;
        }
        return true;
    }
    return false;
}

// FIXME: Relies on hardcoded bash damage type


int ccb::domains::character::climbing_cost( const Character &char_self, const tripoint_bub_ms &from, const tripoint_bub_ms &to )
{
    const map &here = char_self.active_map();
    if( !ccb::domains::maps::valid_move( here,  from, to, false, true ) ) {
        return 0;
    }

    const int diff = ccb::domains::maps::climb_difficulty( here,  from );

    if( diff > 5 ) {
        return 0;
    }

    return 50 + diff * 100;
    // TODO: All sorts of mutations, equipment weight etc.
}
