#include "activities/activity_tracker.h"
#include "sim/session/viewport_presentation_port.h"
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
#include "domains/game/world_ops.h"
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
#include "sim/world/world_session_hooks.h"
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
#include "domains/character/char_health_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/map_world_ops.h"


static const activity_id ACT_MOVE_LOOT( "ACT_MOVE_LOOT" );
static const activity_id ACT_TRAVELLING( "ACT_TRAVELLING" );
static const bionic_id bio_shock_absorber( "bio_shock_absorber" );
static const character_modifier_id character_modifier_limb_fall_mod( "limb_fall_mod" );
static const damage_type_id damage_bash( "bash" );
static const damage_type_id damage_cut( "cut" );
static const efftype_id effect_downed( "downed" );
static const efftype_id effect_stunned( "stunned" );
static const json_character_flag json_flag_FEATHER_FALL( "FEATHER_FALL" );
static const json_character_flag json_flag_GLIDING( "GLIDING" );
static const json_character_flag json_flag_PHASE_MOVEMENT( "PHASE_MOVEMENT" );
static const proficiency_id proficiency_prof_parkour( "prof_parkour" );
static const skill_id skill_dodge( "dodge" );
static const skill_id skill_swimming( "swimming" );
static const trait_id trait_CLUMSY( "CLUMSY" );
static const trait_id trait_LIGHTSTEP( "LIGHTSTEP" );

// adjacent_tile() returns a safe, unoccupied adjacent tile. If there are no such tiles, returns player position instead.
tripoint_bub_ms ccb::domains::character::adjacent_tile( const Character &char_self )
{
    std::vector < tripoint_bub_ms > ret;
    ret.reserve( 4 );
    int dangerous_fields = 0;
    map &here = char_self.active_map();
    creature_tracker *const creatures = char_self.world() != nullptr ? char_self.world()->creatures() : nullptr;
    for( const tripoint_bub_ms &p : here.points_in_radius( char_self.pos_bub(), 1 ) ) {
        if( p == char_self.pos_bub() ) {
            // Don't consider player position
            continue;
        }
        if( creatures != nullptr && creatures->creature_at( p ) != nullptr ) {
            continue;
        }
        if( here.impassable( p ) ) {
            continue;
        }
        const trap &curtrap = here.tr_at( p );
        // If we don't known a trap here, the spot "appears" to be good, so consider it.
        // Same if we know a benign trap (as it's not dangerous).
        if( curtrap.can_see( p, char_self ) && !curtrap.is_benign() ) {
            continue;
        }
        // Only consider tile if unoccupied, passable and has no traps
        dangerous_fields = 0;
        field &tmpfld = here.field_at( p );
        for( auto &fld : tmpfld ) {
            const field_entry &cur = fld.second;
            if( cur.is_dangerous() ) {
                dangerous_fields++;
            }
        }

        if( dangerous_fields == 0 ) {
            ret.push_back( p );
        }
    }

    return random_entry( char_self.world(),  ret,
                         char_self.pos_bub() ); // player position if no valid adjacent tiles
}

std::function < bool( const tripoint_bub_ms & ) > Character::get_path_avoid() const
{
    const map &here = active_map();

    // TODO: Add known traps in a way that doesn't destroy performance

    return [this, &here]( const tripoint_bub_ms & p ) {
        Creature *critter = ( world() != nullptr && world()->creatures() != nullptr ) ?
                            world()->creatures()->creature_at( p, true ) : nullptr;
        return critter && critter->blocks_player_automove_npc() && this->sees( here, *critter );
    };
}

const pathfinding_settings &Character::get_pathfinding_settings() const
{
    return *mind_.path_settings;
}

void Character::gravity_check()
{
    if( has_flag( json_flag_PHASE_MOVEMENT ) ) {
        return; // debug trait immunity to gravity, walls etc
    }
    if( world() != nullptr && world()->mp_hooks() != nullptr &&
        world()->mp_hooks()->client_suppress_self_gravity( *this ) ) {
        return; // host-authoritative: client avatar never self-falls
    }
    map &here = active_map();
    if( ccb::domains::maps::is_open_air( here,  pos_bub() ) && !body_state_.in_vehicle && !has_effect_with_flag( json_flag_GLIDING ) &&
        ccb::domains::maps::try_fall( here,  pos_bub(), this ) ) {
        here.update_visibility_cache( pos_bub().z() );
    }
}

void Character::gravity_check( map *here )
{
    if( has_flag( json_flag_PHASE_MOVEMENT ) ) {
        return; // debug trait immunity to gravity, walls etc
    }
    if( world() != nullptr && world()->mp_hooks() != nullptr &&
        world()->mp_hooks()->client_suppress_self_gravity( *this ) ) {
        return; // host-authoritative: client avatar never self-falls
    }
    const tripoint_bub_ms pos = pos_bub( *here );
    if( ccb::domains::maps::is_open_air( *(here),  pos ) && !body_state_.in_vehicle && !has_effect_with_flag( json_flag_GLIDING ) &&
        ccb::domains::maps::try_fall( *(here),  pos, this ) ) {
        here->update_visibility_cache( pos.z() );
    }
}

void ccb::domains::character::stagger( Character &char_self )
{
    map &here = char_self.active_map();
    std::vector < tripoint_bub_ms > valid_stumbles;
    valid_stumbles.reserve( 11 );
    for( const tripoint_bub_ms &dest : here.points_in_radius( char_self.pos_bub(), 1 ) ) {
        if( dest != char_self.pos_bub() ) {
            if( here.has_flag( ter_furn_flag::TFLAG_RAMP_DOWN, dest ) ) {
                valid_stumbles.emplace_back( dest + tripoint::below );
            } else if( here.has_flag( ter_furn_flag::TFLAG_RAMP_UP, dest ) ) {
                valid_stumbles.emplace_back( dest + tripoint::above );
            } else {
                valid_stumbles.push_back( dest );
            }
        }
    }
    const tripoint_bub_ms below = char_self.pos_bub( here ) + tripoint::below;
    if( ccb::domains::maps::valid_move( here,  char_self.pos_bub(), below, false, true ) ) {
        valid_stumbles.push_back( below );
    }
    creature_tracker *const creatures = char_self.world() != nullptr ? char_self.world()->creatures() : nullptr;
    while( !valid_stumbles.empty() ) {
        bool blocked = false;
        const tripoint_bub_ms dest = random_entry_removed( char_self.world(),  valid_stumbles );
        const optional_vpart_position vp_there = here.veh_at( dest );
        if( vp_there ) {
            vehicle &veh = vp_there->vehicle();
            if( veh.enclosed_at( &here,  dest ) ) {
                blocked = true;
            }
        }
        if( here.passable( dest ) && !blocked &&
            ( creatures == nullptr || creatures->creature_at( dest, char_self.is_hallucination() ) == nullptr ) ) {
            Character *const player_avatar = char_self.world() != nullptr ? char_self.world()->primary_avatar() : nullptr;
            if( player_avatar != nullptr && &char_self == player_avatar &&
                player_avatar->get_grab_type() != object_type::NONE ) {
                player_avatar->grab( object_type::NONE );
            }
            char_self.add_msg_player_or_npc( m_warning,
                                   _( "You stumble!" ),
                                   _( "<npcname> stumbles!" ) );
            char_self.setpos( here, dest );
            char_self.mod_moves( -100 );
            break;
        }
    }
}



void ccb::domains::character::shift_destination( Character &char_self,  const point_rel_ms &shift )
{
    if( char_self.mind().next_expected_position ) {
        *char_self.mind().next_expected_position += {shift, 0};
    }

    for( tripoint_bub_ms &elem : char_self.mind().auto_move_route ) {
        elem += {shift, 0};
    }
}

void ccb::domains::character::set_destination( Character &char_self,  const std::vector < tripoint_bub_ms > &route,
                                 const player_activity &new_destination_activity )
{
    if( route.empty() ) {
        ccb::domains::character::clear_destination( char_self );
        return;
    }
    ++char_self.mind().destination_generation_;
    char_self.mind().auto_move_route = route;
    char_self.mind().next_expected_position = std::nullopt;
    ccb::domains::character::set_destination_activity( char_self,  new_destination_activity );
    const map &here = char_self.active_map();
    char_self.mind().destination_point.emplace( here.get_abs( route.back() ) );
}

void ccb::domains::character::clear_destination( Character &char_self )
{
    ++char_self.mind().destination_generation_;
    char_self.mind().auto_move_route.clear();
    ccb::domains::character::clear_destination_activity( char_self );
    char_self.mind().destination_point = std::nullopt;
    char_self.mind().next_expected_position = std::nullopt;
}

uint64_t ccb::domains::character::destination_generation( const Character &char_self )
{
    return char_self.mind().destination_generation_;
}

void ccb::domains::character::abort_automove( Character &char_self )
{
    // Restore zone sort viewport lock state before clearing destination.
    // The actor in destination_activity has the authoritative saved_zoom.
    ccb::domains::character::zone_sort_viewport_t *const vp = char_self.zone_sort_viewport_ptr();
    const bool had_visual_lock = vp != nullptr && vp->active;
    const player_activity &dest = ccb::domains::character::peek_destination_activity( char_self );
    if( !dest.is_null() && dest.id() == ACT_MOVE_LOOT && dest.actor ) {
        if( const std::optional<int> saved_zoom =
                dest.actor->zone_sort_viewport_restore_zoom( had_visual_lock ) ) {
            if( !test_mode ) {
                ccb::sim::session::set_zoom( *saved_zoom );
                ccb::sim::session::mark_main_ui_resize();
            }
        }
    }
    if( had_visual_lock ) {
        *vp = {};
    }

    ccb::domains::character::clear_destination( char_self );
    if( char_self.world() != nullptr &&
        ccb::domains::game::overmap_only_auto_travel( *char_self.world() ) &&
        char_self.world()->primary_avatar() == &char_self ) {
        ccb::sim::session::omap_force_quit();
    }
}

bool ccb::domains::character::has_distant_destination( const Character &char_self )
{
    return char_self.has_destination() && !ccb::domains::character::get_destination_activity( char_self ).is_null() &&
           ccb::domains::character::get_destination_activity( char_self ).id() == ACT_TRAVELLING && !char_self.mind().omt_path.empty();
}

bool Character::is_auto_moving() const
{
    return mind_.destination_point.has_value();
}

bool Character::has_destination() const
{
    return !mind_.auto_move_route.empty();
}

bool Character::has_destination_activity() const
{
    // The last step is removed before movement is dispatched. An empty route
    // alone therefore proves neither arrival nor a successful movement reply.
    const bool has_reached_destination = mind_.destination_point && pos_abs() == *mind_.destination_point;
    return !ccb::domains::character::get_destination_activity( *this ).is_null() && has_reached_destination;
}

void ccb::domains::character::start_destination_activity( Character &char_self )
{
    if( !char_self.has_destination_activity() ) {
        debugmsg( "Tried to start invalid destination activity" );
        return;
    }

    const player_activity arrived = ccb::domains::character::get_destination_activity( char_self );
    ccb::domains::character::clear_destination( char_self );
    // Starting an activity can set a new route or remove this character.
    // Retire the completed route before invoking its callbacks.
    char_self.assign_activity( arrived );
}

std::vector < tripoint_bub_ms > &ccb::domains::character::get_auto_move_route( Character &char_self )
{
    return char_self.mind().auto_move_route;
}

action_id ccb::domains::character::get_next_auto_move_direction( Character &char_self )
{
    if( !char_self.has_destination() ) {
        return ACTION_NULL;
    }

    if( char_self.mind().next_expected_position ) {
        // Difference between where the character is and where we expect them to be after last auto-move.
        tripoint_rel_ms diff = ( char_self.pos_bub() - *char_self.mind().next_expected_position ).abs();
        // This might differ by 1 (in z-direction), since the character might have crossed a ramp,
        // which teleported them a tile up or down. If the error is in x or y direction, we might as well
        // give them a turn to recover, as the move still might be vaild.
        // We cut off at 1 since 2 definitely results in an invalid move.
        // If the character is still stumbling or stuck,
        // they will cancel the auto-move on the next cycle (as the distance increases).
        if( std::max( { diff.x(), diff.y(), diff.z()} ) > 1 ) {
            // We're off course, possibly stumbling or stuck, cancel auto move
            add_msg_debug( debugmode::DF_ACTIVITY,
                           "auto_move: OFF COURSE pos=(%d,%d) expected=(%d,%d) diff=(%d,%d,%d) route_left=%zu",
                           char_self.pos_bub().x(), char_self.pos_bub().y(),
                           char_self.mind().next_expected_position->x(), char_self.mind().next_expected_position->y(),
                           diff.x(), diff.y(), diff.z(), char_self.mind().auto_move_route.size() );
            return ACTION_NULL;
        }
    }

    const tripoint_rel_ms dp = char_self.mind().auto_move_route.front() - char_self.pos_bub();
    // Keep invalid steps intact until the caller cancels the route. In
    // particular, a distant XY tile with dz=1 must not become a stair action.
    if( std::max( { std::abs( dp.x() ), std::abs( dp.y() ), std::abs( dp.z() ) } ) != 1 ) {
        return ACTION_NULL;
    }
    char_self.mind().next_expected_position.emplace( char_self.mind().auto_move_route.front() );
    char_self.mind().auto_move_route.erase( char_self.mind().auto_move_route.begin() );

    add_msg_debug( debugmode::DF_ACTIVITY,
                   "auto_move: step dp=(%d,%d) pos=(%d,%d) target=(%d,%d) route_left=%zu",
                   dp.x(), dp.y(), char_self.pos_bub().x(), char_self.pos_bub().y(),
                   char_self.mind().next_expected_position->x(), char_self.mind().next_expected_position->y(),
                   char_self.mind().auto_move_route.size() );

    return get_movement_action_from_delta( dp, iso_rotate::yes );
}


bool Character::avoid_trap( const tripoint_bub_ms &pos, const trap &tr ) const
{
    /** @EFFECT_DEX increases chance to avoid traps */

    /** @EFFECT_DODGE increases chance to avoid traps */
    // Sensitivity slightly shifts trap avoidance, ±10% across 0..400.
    const double sens_mult = clamp( 1.0 + 0.1 * std::log( std::clamp( ccb::domains::character::get_sensitive( *this ), 1,
        400 ) / 100.0 ) / std::log( 4.0 ), 0.9, 1.1 );
    int myroll = dice( world(),  3, round( ( get_dex() + get_skill_level( skill_dodge ) * 1.5 ) *
                                 sens_mult ) );
    int traproll;
    if( tr.can_see( pos, *this ) ) {
        traproll = dice( world(),  3, tr.get_avoidance() );
    } else {
        traproll = dice( world(),  6, tr.get_avoidance() );
    }

    if( has_trait( trait_LIGHTSTEP ) ) {
        myroll += dice( world(),  2, 6 );
    }

    if( has_trait( trait_CLUMSY ) ) {
        myroll -= dice( world(),  2, 6 );
    }

    return myroll >= traproll;
}

float Character::fall_damage_mod() const
{
    if( has_flag( json_flag_FEATHER_FALL ) ) {
        return 0.0f;
    }
    float ret = 1.0f;

    // Ability to land properly is 2x as important as dexterity itself
    /** @EFFECT_DEX decreases damage from falling */

    /** @EFFECT_DODGE decreases damage from falling */
    float dex_dodge = get_dex() / 2.0 + get_skill_level( skill_dodge );
    // Reactions, legwork and footing determine your landing
    dex_dodge *= ccb::domains::character::get_modifier( *this,  character_modifier_limb_fall_mod );
    // But prevent it from increasing damage
    dex_dodge = std::max( 0.0f, dex_dodge ); // 0
    // 100% damage at 0, 75% at 10, 50% at 20 and so on
    ret *= ( 100.0f - ( dex_dodge * 4.0f ) ) / 100.0f;

    if( has_proficiency( proficiency_prof_parkour ) ) {
        ret *= 2.0f / 3.0f;
    }

    // TODO: Bonus for Judo, mutations. Penalty for heavy weight (including mutations)

    ret = enchantment_cache->modify_value( enchant_vals::mod::FALL_DAMAGE, ret );

    return std::max( 0.0f, ret );
}

namespace
{

struct impact_surface_profile {
    std::string target_name = "a swarm of bugs";
    float mod = 1.0f;
    int effective_force = 0;
    int cut = 0;
    float armor_eff = 1.0f;
};

impact_surface_profile compute_impact_surface_profile( const Character &guy, map &here,
        int force, const tripoint_bub_ms &p, bool slam )
{
    impact_surface_profile out;
    out.effective_force = force;
    Creature *critter = ( guy.world() != nullptr && guy.world()->creatures() != nullptr ) ?
                        guy.world()->creatures()->creature_at( p ) : nullptr;
    if( critter != &guy && critter != nullptr ) {
        out.target_name = critter->disp_name();
        // Slamming into creatures and NPCs
        // TODO: Handle spikes/horns and hard materials
        out.armor_eff = 0.5f; // 2x as much as with the ground
        // TODO: Modify based on something?
        out.mod = 1.0f;
        out.effective_force = force;
    } else if( const optional_vpart_position vp = here.veh_at( p ) ) {
        // Slamming into vehicles
        // TODO: Integrate it with vehicle collision function somehow
        out.target_name = vp->vehicle().disp_name();
        if( vp.part_with_feature( "SHARP", true ) ) {
            // Now we're actually getting impaled
            out.cut = force; // Lots of fun
        }
        out.mod = slam ? 1.0f : guy.fall_damage_mod();
        out.armor_eff = 0.25f; // Not much
        if( !slam && vp->part_with_feature( "ROOF", true ) ) {
            // Roof offers better landing than frame or pavement
            // TODO: Make this not happen with heavy-duty/plated roof
            out.effective_force /= 2;
        }
    } else {
        // Slamming into terrain/furniture
        out.target_name = here.disp_name( p );
        int hard_ground = here.has_flag( ter_furn_flag::TFLAG_DIGGABLE, p ) ? 0 : 3;
        out.armor_eff = 0.25f; // Not much
        // Get cut by stuff
        // This isn't impalement on metal wreckage, more like flying through a closed window
        out.cut = here.has_flag( ter_furn_flag::TFLAG_SHARP, p ) ? 5 : 0;
        out.effective_force = force + hard_ground;
        out.mod = slam ? 1.0f : guy.fall_damage_mod();
        if( here.has_furn( p ) ) {
            out.effective_force = std::max( 0, out.effective_force - here.furn( p )->fall_damage_reduction );
        } else if( here.has_flag( ter_furn_flag::TFLAG_SWIMMABLE, p ) ) {
            const float swim_skill = guy.get_skill_level( skill_swimming );
            out.effective_force /= 4.0f + 0.1f * swim_skill;
            if( here.has_flag( ter_furn_flag::TFLAG_DEEP_WATER, p ) ) {
                out.effective_force /= 1.5f;
                out.mod /= 1.0f + ( 0.1f * swim_skill );
            }
        }
        //checking for items on floor
        if( !here.has_flag( ter_furn_flag::TFLAG_SWIMMABLE, p ) &&
        !here.items_with( p, [&]( item const & it ) {
        return ccb::domains::items::affects_fall( it );
        } ).empty() ) {
            std::list<item_location> fall_affecting_items =
            here.items_with( p, [&]( const item & it ) {
                return ccb::domains::items::affects_fall( it );
            } );
            for( const item_location &floor_item : fall_affecting_items ) {
                out.effective_force = std::max( 0,
                                                out.effective_force - ccb::domains::items::fall_damage_reduction( *( floor_item.get_item() ) ) );
            }
        }
    }
    return out;
}

} // namespace

// force is maximum damage to hp before scaling
int Character::impact( const int force, const tripoint_bub_ms &p )
{
    // Falls over ~30m are fatal more often than not
    // But that would be quite a lot considering 21 z-levels in game
    // so let's assume 1 z-level is comparable to 30 force

    if( force <= 0 ) {
        return force;
    }

    // Shock Absorber CBM heavily reduces damage
    const bool shock_absorbers = ccb::domains::character::has_active_bionic( *this, bio_shock_absorber );
    // Being slammed against things rather than landing means we can't
    // control the impact as well
    const bool slam = p != pos_bub();
    map &here = active_map();
    impact_surface_profile surface = compute_impact_surface_profile( *this, here, force, p, slam );
    float mod = surface.mod;
    int effective_force = surface.effective_force;
    const int cut = surface.cut;
    float armor_eff = surface.armor_eff;
    const std::string &target_name = surface.target_name;

    //for wielded items
    if( !here.has_flag( ter_furn_flag::TFLAG_SWIMMABLE, p ) &&
        ccb::domains::items::affects_fall( inventory_.weapon ) ) {
        effective_force = std::max( 0, effective_force - ccb::domains::items::fall_damage_reduction( inventory_.weapon ) );
    }
    // Rescale for huge force
    // At >30 force, proper landing is impossible and armor helps way less
    if( effective_force > 30 ) {
        // Armor simply helps way less
        armor_eff *= 30.0f / effective_force;
        if( mod < 1.0f ) {
            // Everything past 30 damage gets a worse modifier
            const float scaled_mod = std::pow( mod, 30.0f / effective_force );
            const float scaled_damage = ( 30.0f * mod ) + scaled_mod * ( effective_force - 30.0f );
            mod = scaled_damage / effective_force;
        }
    }

    if( !slam && mod < 1.0f && mod * force < 5 ) {
        // Perfect landing, no damage (regardless of armor)
        add_msg_if_player( m_warning, _( "You land on %s." ), target_name );
        return 0;
    }

    // Shock absorbers kick in only when they need to, so if our other protections fail, fall back on them
    if( shock_absorbers ) {
        effective_force -= 15; // Provide a flat reduction to force
        if( mod > 0.25f ) {
            mod = 0.25f; // And provide a 75% reduction against that force if we don't have it already
        }
        if( effective_force < 0 ) {
            effective_force = 0;
        }
    }

    int total_dealt = 0;
    if( mod * effective_force >= 5 ) {
        for( const bodypart_id &bp : get_all_body_parts( get_body_part_flags::only_main ) ) {
            const int bash = effective_force * ccb::sim::random::range( here.world(),  60, 100 ) / 100;
            damage_instance di;
            // FIXME: Hardcoded damage types
            di.add_damage( damage_bash, bash, 0, armor_eff, mod );
            // No good way to land on sharp stuff, so here modifier == 1.0f
            di.add_damage( damage_cut, cut, 0, armor_eff, 1.0f );
            total_dealt += deal_damage( nullptr, bp, di ).total_damage();
        }
    }

    const bool is_u = world() != nullptr && world()->primary_avatar() == this;
    if( total_dealt > 0 && is_u ) {
        // "You slam against the dirt" is fine
        ccb::sim::messages::push( here.world(),  m_bad,
                                  _( "You are slammed against %1$s for %2$d damage." ),
                                  target_name, total_dealt );
    } else if( is_u && shock_absorbers ) {
        ccb::sim::messages::push( here.world(),  m_bad, _( "You are slammed against %s!" ),
                                  target_name, total_dealt );
        ccb::sim::messages::push( here.world(),  m_good,
                                  _( "…but your shock absorbers negate the damage!" ) );
    } else if( slam ) {
        // Only print this line if it is a slam and not a landing
        // Non-players should only get this one: player doesn't know how much damage was dealt
        // and landing messages for each slammed creature would be too much
        add_msg_player_or_npc( m_bad,
                               _( "You are slammed against %s." ),
                               _( "<npcname> is slammed against %s." ),
                               target_name );
    } else {
        // No landing message for NPCs
        add_msg_if_player( m_warning, _( "You land on %s." ), target_name );
    }

    if( ccb::sim::random::ratio( here.world(),  mod, 1.0f ) &&
        !here.has_flag( ter_furn_flag::TFLAG_DEEP_WATER, p ) ) {
        add_effect( effect_downed, ccb::sim::random::range( here.world(),  1_turns,
                    1_turns + mod * 3_turns ) );
    }

    return total_dealt;
}

void Character::knock_back_to( const tripoint_bub_ms &to )
{
    map &here = active_map();
    if( to == pos_bub() ) {
        return;
    }

    creature_tracker *const creatures = world() != nullptr ? world()->creatures() : nullptr;
    // First, see if we hit a monster
    if( monster *const critter = creatures != nullptr ? creatures->creature_at < monster > ( to ) : nullptr ) {
        deal_damage( critter, bodypart_id( "torso" ), damage_instance( damage_bash,
            static_cast < float >( critter->type->size ) ) );
        add_effect( effect_stunned, 1_turns );
        /** @EFFECT_STR_MAX allows knocked back player to knock back, damage, stun some monsters */
        int strength_base = get_str_base();
        if( ( strength_base - 6 ) / 4 > critter->type->size ) {
            critter->knock_back_from( pos_bub() ); // Chain reaction!
            critter->apply_damage( this, bodypart_id( "torso" ), ( strength_base - 6 ) / 4 );
            critter->add_effect( effect_stunned, 1_turns );
        } else if( ( strength_base - 6 ) / 4 == critter->type->size ) {
            critter->apply_damage( this, bodypart_id( "torso" ), ( strength_base - 6 ) / 4 );
            critter->add_effect( effect_stunned, 1_turns );
        }
        critter->check_dead_state( &here );

        add_msg_player_or_npc( _( "You bounce off a %s!" ), _( "<npcname> bounces off a %s!" ),
                               critter->name() );
        return;
    }

    if( npc *const np = creatures != nullptr ? creatures->creature_at < npc > ( to ) : nullptr ) {
        deal_damage( np, bodypart_id( "torso" ),
                     damage_instance( damage_bash, static_cast < float >( np->get_size() ) ) );
        add_effect( effect_stunned, 1_turns );
        np->deal_damage( this, bodypart_id( "torso" ), damage_instance( damage_bash, 3 ) );
        add_msg_player_or_npc( _( "You bounce off %s!" ), _( "<npcname> bounces off %s!" ),
                               np->get_name() );
        np->check_dead_state( &here );
        return;
    }

    // If we're still in the function at this point, we're actually moving a tile!
    if( here.has_flag( ter_furn_flag::TFLAG_LIQUID, to ) &&
        here.has_flag( ter_furn_flag::TFLAG_DEEP_WATER, to ) ) {
        if( world() != nullptr && world()->primary_avatar() == this ) {
            avatar_action::swim( here, *world()->primary_avatar(), to );
        }
        // TODO: NPCs can't swim!
    } else if( here.impassable( to ) ) { // Wait, it's a wall

        // It's some kind of wall.
        // TODO: who knocked us back? Maybe that creature should be the source of the damage?
        apply_damage( nullptr, bodypart_id( "torso" ), 3 );
        add_effect( effect_stunned, 2_turns );
        add_msg_player_or_npc( _( "You bounce off a %s!" ), _( "<npcname> bounces off a %s!" ),
                               ccb::domains::maps::obstacle_name( here,  to ) );

    } else { // It's no wall
        setpos( here, to );
    }
}
