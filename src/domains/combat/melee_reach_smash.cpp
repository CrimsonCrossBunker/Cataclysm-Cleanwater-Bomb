#include "domains/combat/melee.h"
#include "sim/session/viewport_presentation_port.h"

#include "combat_internal.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "activities/actor_defs_common.h"
#include "activities/actor_defs_wait_service.h"
#include "domains/character/anatomy.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_martial_arts.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "sim/world/choice_session.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/character/effect.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/map/field.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/systems/game_constants.h"
#include "domains/items/game_inventory.h"
#include "domains/items/item_components.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_group.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/mapdata.h"
#include "domains/character/martialarts.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monattack.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "activities/player_activity.h"
#include "domains/character/proficiency.h"
#include "domains/combat/projectile.h"
#include "domains/systems/rng.h"
#include "domains/systems/sounds.h"
#include "domains/character/subbodypart.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/combat/weakpoint.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/creatures/monster_pet_ops.h"
#include "domains/map/map.h"
#include "domains/npc/npc.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_subtile.h"

namespace
{
map &target_map( const Creature &who )
{
    return who.active_map();
}
} // namespace

static const damage_type_id damage_bash( "bash" );
static const damage_type_id damage_cut( "cut" );
static const efftype_id effect_pet( "pet" );
static const matec_id WHIP_DISARM( "WHIP_DISARM" );
static const material_id material_glass( "glass" );
static const skill_id skill_melee( "melee" );

bool melee::has_revivable_corpse( map &here, const tripoint_bub_ms &target )
{
    const map_stack items = here.i_at( target );
    return std::any_of( items.begin(), items.end(), []( const item & candidate ) {
        return ccb::domains::items::can_revive( candidate );
    } );
}

static bool try_smash_field( Character &char_self, map &here, const tripoint_bub_ms &smashp,
                             const std::map<damage_type_id, int> &smash_damage,
                             Character::smash_result &ret )
{
    for( const auto &field : here.field_at( smashp ) ) {
        const field_type_id type = field.first;
        const std::optional<map_fd_bash_info> &bash_info = type->bash_info;
        if( !bash_info ) {
            continue;
        }
        const int damage = bash_info->damage_to( smash_damage );
        if( ( damage <= 0 && ccb::sim::random::chance( char_self.world(),  10 ) ) ||
            type->indestructible ) {
            ccb::sim::messages::push( char_self.world(),  m_neutral,
                                      _( "You don't seem to be damaging the %s." ), type->get_name() );
            ret.did_smash = true;
        } else if( damage > 0 && ccb::sim::random::ratio( char_self.world(),  damage, bash_info->hp() ) ) {
            sounds::sound( here.world(), smashp, bash_info->sound_vol, sounds::sound_t::combat,
                           bash_info->sound, true, "smash", "field" );
            here.remove_field( smashp, type );
            here.spawn_items( smashp, item_group::items_from( bash_info->drop_group,
                              calendar::now( here.world() ), spawn_flags::none, here.world() ) );
            if( !bash_info->destroyed_field.first.is_null() ) {
                here.add_field( smashp, bash_info->destroyed_field.first, bash_info->destroyed_field.second );
            }
            char_self.mod_moves( -bash_info->fd_bash_move_cost );
            ccb::sim::messages::push( char_self.world(),  m_info,
                                      bash_info->field_bash_msg_success.translated() );
            ret.did_smash = true;
            ret.success = true;
        } else {
            sounds::sound( here.world(), smashp, bash_info->sound_fail_vol, sounds::sound_t::combat,
                           bash_info->sound_fail, true, "smash", "field" );
            ret.can_smash = damage > 0;
            ret.did_smash = true;
        }
        if( ret.did_smash && !bash_info->hit_field.first.is_null() ) {
            here.add_field( smashp, bash_info->hit_field.first, bash_info->hit_field.second );
        }
        return true;
    }
    return false;
}

static void handle_glass_weapon_shatter( Character &char_self, map &here,
        item_location &weapon )
{
    if( !weapon ) {
        return;
    }
    const int glass_portion = weapon->made_of( material_glass );
    float glass_fraction = glass_portion / static_cast<float>( weapon->type->mat_portion_total );
    if( std::isnan( glass_fraction ) || glass_fraction > 1.f ) {
        glass_fraction = 0.f;
    }
    const int vol = weapon->volume() * glass_fraction / 250_ml;
    if( glass_portion && ccb::sim::random::range( char_self.world(),  0, vol + 3 ) < vol ) {
        ccb::sim::messages::push( char_self.world(),  m_bad, _( "Your %s shatters!" ), weapon->tname() );
        ccb::domains::items::spill_contents( *weapon, &here, char_self.pos_bub() );
        sounds::sound( here.world(), char_self.pos_bub(), 24, sounds::sound_t::combat, "CRACK!", true,
                       "smash", "glass" );
        char_self.deal_damage( nullptr, bodypart_id( "hand_r" ),
                               damage_instance( damage_cut, ccb::sim::random::range( char_self.world(),  0, vol ) ) );
        if( vol > 20 ) {
            // Hurt left arm too, if it was big
            char_self.deal_damage( nullptr, bodypart_id( "hand_l" ),
                                   damage_instance( damage_cut, ccb::sim::random::range( char_self.world(),  0,
                                                    static_cast<int>( vol * .5 ) ) ) );
        }
        char_self.remove_weapon();
        char_self.check_dead_state( &here );
    }
}

static void emit_smash_feedback( map &here, const tripoint_bub_ms &smashp,
                                 const bash_params &bash_result, Character::smash_result &ret )
{
    const ccb::protocol::world_coord smash_wc{ smashp.x(), smashp.y(), smashp.z() };
    const ccb::sim::session::PresentationColorAttr gray_col{
        c_light_gray.to_color_pair_index(), c_light_gray.is_bold(), c_light_gray.is_blink()
    };
    if( bash_result.success ) {
        ret.success = true;
        ccb::sim::session::draw_async_anim( smash_wc, "bash_complete", "X", gray_col );
    } else if( bash_result.did_bash ) {
        ccb::sim::session::draw_async_anim( smash_wc, "bash_effective", "/", gray_col );
    } else {
        ccb::sim::session::draw_async_anim( smash_wc, "bash_ineffective" );
        if( ccb::sim::random::chance( here.world(),  10 ) ) {
            if( here.has_furn( smashp ) && here.furn( smashp ).obj().bash ) {
                ccb::sim::messages::push( here.world(),  m_neutral, _( "You don't seem to be damaging the %s." ),
                                          here.furnname( smashp ) );
            } else {
                ccb::sim::messages::push( here.world(),  m_neutral, _( "You don't seem to be damaging the %s." ),
                                          here.tername( smashp ) );
            }
        }
    }
}

static void consume_mech_smash_power( Character &actor )
{
    if( actor.is_mounted() ) {
        monster *mount = actor.body_state().mounted_creature.get();
        if( mount->has_flag( mon_flag_RIDEABLE_MECH ) ) {
            ccb::domains::creatures::use_mech_power( *mount, 3_kJ );
        }
    }
}

Character::smash_result ccb::domains::character::smash( Character &char_self,  map &here,
        tripoint_bub_ms &smashp,
        std::optional<bool> vehicle_theft )
{
    Character::smash_result ret;
    const character_action_guard actor( char_self );
    const auto context = here.get_context_reference();
    const tripoint_abs_ms origin = char_self.pos_abs();
    if( char_self.is_mounted() ) {
        auto *mons = char_self.body_state().mounted_creature.get();
        if( mons->has_flag( mon_flag_RIDEABLE_MECH ) &&
            !ccb::domains::creatures::check_mech_powered( *mons ) ) {
            ccb::sim::messages::push( char_self.world(),  m_bad,
                                      _( "Your %s refuses to move as its batteries have been drained." ),
                                      mons->get_name() );
            return ret;
        }
    }
    const int move_cost = !char_self.is_armed() ? 80 :
                          ccb::domains::items::attack_time( *( char_self.get_wielded_item() ), char_self ) * 0.8;
    const bool mech_smash = char_self.is_mounted();

    bool smash_floor = false;
    if( smashp.z() != char_self.posz() ) {
        if( smashp.z() > char_self.posz() ) {
            return ret;
        }
        smashp.z() = char_self.posz();
        smash_floor = true;
    }

    if( here.world() != nullptr && here.world()->events() != nullptr ) {
        here.world()->events()->send<event_type::character_smashes_tile>(
            char_self.getID(), here.ter( smashp ).id(), here.furn( smashp ).id() );
    }
    if( !actor || !context || char_self.pos_abs() != origin || char_self.is_dead_state() ) {
        return ret;
    }
    consume_mech_smash_power( char_self );
    std::map<damage_type_id, int> smash_damage = char_self.smash_ability();
    if( try_smash_field( char_self, here, smashp, smash_damage, ret ) ) {
        return ret;
    }

    if( melee::has_revivable_corpse( here, smashp ) ) {
        player_activity pulp{ pulp_activity_actor( here.get_abs( smashp ) ) };
        if( vehicle_theft ) {
            pulp.set_execution( activity_execution::authoritative );
        }
        char_self.assign_activity( pulp );
        return ret;
    }

    if( vehicle *veh = veh_pointer_or_null( here.veh_at( smashp ) ) ) {
        if( vehicle_theft && veh->has_owner() && !veh->is_owned_by( char_self ) && !*vehicle_theft ) {
            return ret;
        }
        if( !veh->handle_potential_theft( char_self, false, !vehicle_theft.has_value() ) ||
            !actor || !context || char_self.pos_abs() != origin ) {
            return ret;
        }
    }

    if( !char_self.has_weapon() ) {
        std::pair<bodypart_id, int> best_part_to_smash = ccb::domains::character::best_part_to_smash(
                    char_self );
        if( best_part_to_smash.first != bodypart_str_id::NULL_ID() &&
            ccb::domains::maps::is_bashable( here, smashp ) ) {
            std::string name_to_bash = _( "thing" );
            if( ccb::domains::maps::is_bashable_furn( here, smashp ) ) {
                name_to_bash = here.furnname( smashp );
            } else if( ccb::domains::maps::is_bashable_ter( here, smashp ) ) {
                name_to_bash = here.tername( smashp );
            }
            if( !best_part_to_smash.first->smash_message.empty() ) {
                ccb::sim::messages::push( char_self.world(),  best_part_to_smash.first->smash_message,
                                          name_to_bash );
            } else {
                ccb::sim::messages::push( char_self.world(),  _( "You use your %1$s to smash the %2$s." ),
                                          body_part_name_accusative( best_part_to_smash.first ), name_to_bash );
            }
        }
    }

    const bash_params bash_result = ccb::domains::maps::bash( here, smashp, smash_damage, false, false,
                                    smash_floor );
    if( !actor || !context || char_self.pos_abs() != origin ) {
        return ret;
    }
    ret.can_smash = bash_result.can_bash;
    float weary_mult = 1.0f;
    item_location weapon = char_self.used_weapon();
    if( bash_result.did_bash ) {
        ret.did_smash = true;
        if( !mech_smash ) {
            ccb::domains::character::set_activity_level( char_self, MODERATE_EXERCISE );
            ccb::domains::character::handle_melee_wear( char_self, weapon );
            if( !actor || !context || char_self.pos_abs() != origin ) {
                return ret;
            }
            weary_mult = 1.0f / ccb::domains::character::exertion_adjusted_move_multiplier( char_self,
                         MODERATE_EXERCISE );
            const int mod_sta = 2 * ccb::domains::character::get_standard_stamina_cost( char_self );
            ccb::domains::character::burn_energy_arms( char_self, mod_sta );
            if( static_cast<int>( char_self.get_skill_level( skill_melee ) ) == 0 ) {
                char_self.practice( skill_melee, ccb::sim::random::range( char_self.world(),  0,
                                    1 ) * ccb::sim::random::range( char_self.world(),  0, 1 ) );
            }
            handle_glass_weapon_shatter( char_self, here, weapon );
        }
        char_self.mod_moves( -move_cost * weary_mult );
        char_self.body_state().recoil = MAX_RECOIL;
        emit_smash_feedback( here, smashp, bash_result, ret );
    } else {
        ccb::sim::messages::push( char_self.world(),  _( "There's nothing there to smash!" ) );
    }

    return ret;
}

bool ccb::domains::character::can_reach_attack( const Character &char_self,
        const Creature &target )
{
    if( char_self.pos_bub().z() == target.pos_bub().z() ) {
        return true;
    }
    if( target_map( char_self ).on_matching_stairs( char_self.pos_bub(), target.pos_bub() ) ) {
        return true;
    }

    item_location maybe_weapon = char_self.get_wielded_item();
    int vert_reach = 0;
    if( maybe_weapon ) {
        vert_reach = ccb::domains::items::current_reach_range( *( maybe_weapon ),  char_self ).second;
    } else {
        vert_reach = ccb::domains::items::current_reach_range( null_item_reference(),  char_self ).second;
    }

    // CCB: weapons with horizontal reach greater than one keep at least one
    // z-level of vertical reach, even when the derived vertical reach is zero.
    if( maybe_weapon && ccb::domains::items::reach_range( *( maybe_weapon ),  char_self ).first > 1 &&
        vert_reach < 1 ) {
        vert_reach = 1;
    }

    if( std::abs( char_self.pos_bub().z() - target.pos_bub().z() ) > vert_reach ) {
        return false;
    }
    return true;
}

namespace
{
bool is_reach_step_terrain_blocked( const Character &char_self, const map &here,
                                    const tripoint_bub_ms &step )
{
    return here.impassable( step ) &&
           !( char_self.inventory_state().weapon.has_flag( flag_SPEAR ) &&
              here.has_flag( ter_furn_flag::TFLAG_THIN_OBSTACLE, step ) );
}

bool is_reach_floor_transition_blocked( const map &here, const tripoint_bub_ms &source,
                                        const std::vector<tripoint_bub_ms> &full_path )
{
    if( full_path.empty() || source.z() == full_path.back().z() ) {
        return false;
    }
    tripoint_bub_ms previous = source;
    for( const tripoint_bub_ms &step : full_path ) {
        if( previous.z() != step.z() &&
            !ccb::domains::maps::valid_move( here, previous, step, false, true ) ) {
            return true;
        }
        previous = step;
    }
    return false;
}

bool is_reach_vehicle_transition_blocked( const map &here, const Character &char_self,
        const tripoint_bub_ms &source, const std::vector<tripoint_bub_ms> &intermediate_path,
        const tripoint_bub_ms &target_pos, const Creature *critter )
{
    tripoint_bub_ms prev_point = source;
    for( const tripoint_bub_ms &path_point : intermediate_path ) {
        if( ccb::domains::vehicles::subtile::is_melee_blocked_by_vehicle(
                here, prev_point, path_point, nullptr,
                prev_point == source ? &char_self : nullptr ) ) {
            return true;
        }
        prev_point = path_point;
    }
    return ccb::domains::vehicles::subtile::is_melee_blocked_by_vehicle(
               here, prev_point, target_pos, critter,
               prev_point == source ? &char_self : nullptr );
}

bool reach_path_has_friendly_intervenor( const Character &attacker,
        const std::vector<tripoint_bub_ms> &full_path )
{
    if( attacker.world() == nullptr || attacker.world()->creatures() == nullptr ) {
        return false;
    }
    for( std::size_t i = 0; i + 1 < full_path.size(); ++i ) {
        const Creature *const inter = attacker.world()->creatures()->creature_at( full_path[i] );
        if( inter == nullptr ) {
            continue;
        }
        const npc *const person = inter->as_npc();
        if( inter->has_effect( effect_pet ) || ( person != nullptr && person->is_friendly( attacker ) ) ) {
            return true;
        }
    }
    return false;
}

bool reach_floor_path_blocked( map &here, Character &char_self, const tripoint_bub_ms &source,
                               const std::vector<tripoint_bub_ms> &full_path )
{
    if( !is_reach_floor_transition_blocked( here, source, full_path ) ) {
        return false;
    }
    char_self.add_msg_if_player( _( "Something blocks your attack." ) );
    return true;
}

bool reach_vehicle_path_blocked( const map &here, Character &char_self,
                                 const tripoint_bub_ms &source,
                                 const std::vector<tripoint_bub_ms> &path,
                                 const tripoint_bub_ms &target_pos, const Creature *critter )
{
    if( !is_reach_vehicle_transition_blocked( here, char_self, source, path, target_pos, critter ) ) {
        return false;
    }
    char_self.add_msg_if_player( m_info, _( "You can't attack through the closed door or window." ) );
    return true;
}

bool allow_reach_interception( Character &attacker, const Creature &inter,
                               const std::optional<bool> allow_collateral )
{
    const npc *const person = inter.as_npc();
    if( !inter.has_effect( effect_pet ) && !( person && person->is_friendly( attacker ) ) ) {
        return true;
    }
    if( allow_collateral ) {
        return *allow_collateral;
    }
    const auto *answer = ccb::sim::ChoiceSession::query_active(
                             attacker.world(), ccb::protocol::ChoiceSpec::confirm(
                                 "melee::reach_collateral",
                                 _( "Your attack may cause accidental injury, continue?" ) ) );
    return answer && answer->confirmed && !answer->cancelled;
}

} // namespace

std::vector<tripoint_bub_ms> ccb::domains::character::find_reach_attack_path(
    const Character &char_self, const map &here, const tripoint_bub_ms &source,
    const tripoint_bub_ms &p, bool *const out_unblocked )
{
    if( source == p ) {
        if( out_unblocked != nullptr ) {
            *out_unblocked = false;
        }
        return {};
    }
    const Creature *const critter =
        ( char_self.world() != nullptr && char_self.world()->creatures() != nullptr )
        ? char_self.world()->creatures()->creature_at( p )
        : nullptr;
    const point d( p.xy().raw() - source.xy().raw() );
    const point a( std::abs( d.x ) * 2, std::abs( d.y ) * 2 );
    const int dominant = std::max( a.x, a.y );
    const int minor = std::min( a.x, a.y );
    const int ideal_start_offset = minor - dominant / 2;
    const int start_sign = ( ideal_start_offset > 0 ) - ( ideal_start_offset < 0 );
    const int max_start_offset = std::abs( ideal_start_offset ) * 2 + 1;

    std::vector<int> offsets = { 0 };
    for( int horizontal_offset = -1; horizontal_offset <= max_start_offset; ++horizontal_offset ) {
        const int candidate_offset = horizontal_offset * ( start_sign == 0 ? 1 : start_sign );
        if( std::find( offsets.begin(), offsets.end(), candidate_offset ) == offsets.end() ) {
            offsets.push_back( candidate_offset );
        }
    }

    int best_score = -1;
    std::vector<tripoint_bub_ms> best_path;
    const int los_range = rl_dist( source, p );
    for( const int candidate_offset : offsets ) {
        std::vector<tripoint_bub_ms> candidate = line_to( source, p, candidate_offset, 0 );
        if( candidate.empty() || candidate.back() != p ||
            is_reach_floor_transition_blocked( here, source, candidate ) ) {
            continue;
        }
        bool terrain_blocked = false;
        for( std::size_t i = 0; i + 1 < candidate.size(); ++i ) {
            if( is_reach_step_terrain_blocked( char_self, here, candidate[i] ) ) {
                terrain_blocked = true;
                break;
            }
        }
        if( terrain_blocked ) {
            continue;
        }
        std::vector<tripoint_bub_ms> intermediate( candidate.begin(), candidate.end() - 1 );
        if( is_reach_vehicle_transition_blocked(
                here, char_self, source, intermediate, p, critter ) ) {
            continue;
        }
        int score = 1;
        int los_slope = candidate_offset;
        if( here.sees( source, p, los_range, los_slope, true, false ) ) {
            score += 4;
        }
        if( !reach_path_has_friendly_intervenor( char_self, candidate ) ) {
            score += 2;
        }
        if( candidate_offset == 0 ) {
            score += 1;
        }
        if( score > best_score ) {
            best_score = score;
            best_path = std::move( candidate );
        }
    }

    if( best_score >= 0 ) {
        if( out_unblocked != nullptr ) {
            *out_unblocked = true;
        }
        return best_path;
    }
    if( out_unblocked != nullptr ) {
        *out_unblocked = false;
    }
    return line_to( source, p, 0, 0 );
}

std::optional<ccb::domains::character::melee_impact> ccb::domains::character::reach_attack(
    Character &char_self, const tripoint_bub_ms &p, int forced_movecost,
    std::optional<bool> allow_collateral )
{
    // Blind attacks are allowed, but a weapon cannot cross a solid floor.
    const tripoint_bub_ms source = char_self.pos_bub();
    map &here = target_map( char_self );
    if( source == p ) {
        return std::nullopt;
    }
    std::vector<tripoint_bub_ms> path = find_reach_attack_path( char_self, here, source, p );
    if( path.empty() || reach_floor_path_blocked( here, char_self, source, path ) ) {
        return std::nullopt;
    }

    cata_default_random_engine *const rng_ptr =
        char_self.world() != nullptr ? &ccb::sim::random::engine( char_self.world() ) : nullptr;
    const cata_default_random_engine saved_rng =
        rng_ptr != nullptr ? *rng_ptr : cata_default_random_engine{};

    static const matec_id no_technique_id( "" );
    matec_id force_technique = no_technique_id;
    /** @EFFECT_MELEE >5 allows WHIP_DISARM technique */
    if( char_self.inventory_state().weapon.has_flag( flag_WHIP ) &&
        ( char_self.get_skill_level( skill_melee ) > 5 ) &&
        ccb::sim::random::chance( char_self.world(),  3 ) ) {
        force_technique = WHIP_DISARM;
    }

    Creature *critter = ( char_self.world() != nullptr && char_self.world()->creatures() != nullptr ) ?
                        char_self.world()->creatures()->creature_at( p ) : nullptr;
    // Original target size, used when there are monsters in front of our target
    const int target_size = critter != nullptr ? static_cast<int>( critter->get_size() ) : 2;
    const auto commit_reach_posture = [&char_self]() {
        ccb::domains::character::set_activity_level( char_self, EXPLOSIVE_EXERCISE );
        char_self.mind().last_target_pos = std::nullopt;
        char_self.body_state().recoil = MAX_RECOIL;
    };

    int move_cost = char_self.attack_speed( char_self.inventory_state().weapon );
    float skill = std::min( 10.0f, char_self.get_skill_level( skill_melee ) );
    path.pop_back(); // Last point is our critter
    if( reach_vehicle_path_blocked( here, char_self, source, path, p, critter ) ) {
        return std::nullopt;
    }
    for( const tripoint_bub_ms &path_point : path ) {
        // Possibly hit some unintended target instead
        Creature *inter = ( char_self.world() != nullptr && char_self.world()->creatures() != nullptr )
                          ? char_self.world()->creatures()->creature_at( path_point )
                          : nullptr;
        /** @EFFECT_MELEE decreases chance of hitting intervening target on reach attack */
        if( inter != nullptr &&
            !ccb::sim::random::ratio( char_self.world(), ( target_size * target_size + 1 ) * skill,
                                      ( inter->get_size() * inter->get_size() + 1 ) * 10 ) ) {
            if( !allow_reach_interception( char_self, *inter, allow_collateral ) ) {
                if( rng_ptr != nullptr ) {
                    *rng_ptr = saved_rng;
                }
                return std::nullopt;
            }
            critter = inter;
            break;
        } else if( here.impassable( path_point ) &&
                   // Fences etc. Spears can stab through those
                   !( char_self.inventory_state().weapon.has_flag( flag_SPEAR ) &&
                      here.has_flag( ter_furn_flag::TFLAG_THIN_OBSTACLE, path_point ) ) ) {
            const tripoint_abs_ms impact = here.get_abs( path_point );
            commit_reach_posture();
            /** @ARM_STR increases bash effects when reach attacking past something */
            ccb::domains::maps::bash( here,  path_point,
                                      ccb::domains::character::get_arm_str( char_self ) + ccb::domains::items::damage_melee(
                                          char_self.inventory_state().weapon,  damage_bash ) );
            ccb::domains::character::handle_melee_wear( char_self,  char_self.get_wielded_item() );
            ccb::domains::character::reduce_moves_from_attack( char_self,  forced_movecost, move_cost );
            return melee_impact{ impact, {} };
        }
    }

    commit_reach_posture();

    if( critter == nullptr ) {
        const tripoint_abs_ms impact = here.get_abs( p );
        char_self.add_msg_if_player( _( "You swing at the air." ) );

        const ma_technique miss_recovery = char_self.progression().martial_arts_data->get_miss_recovery(
                                               char_self );

        if( miss_recovery.id != tec_none ) {
            move_cost /= 3; // "Probing" is faster than a regular miss
            // Communicate this with a different message?
        }

        const int total_stamina = char_self.enchantment_cache->modify_value(
                                      enchant_vals::mod::MELEE_STAMINA_CONSUMPTION,
                                      ccb::domains::character::get_total_melee_stamina_cost( char_self ) );
        ccb::domains::character::burn_energy_arms( char_self,  std::min( -50, total_stamina ) );

        ccb::domains::character::reduce_moves_from_attack( char_self,  forced_movecost, move_cost );
        return melee_impact{ impact, {} };
    }

    const character_action_guard actor( char_self );
    restore_on_out_of_scope restore_reach( char_self.body_state().reach_attacking );
    char_self.body_state().reach_attacking = true;
    const melee_impact impact{ critter->pos_abs(), critter->character_stable_id() };
    const bool executed = melee_attack_abstract( char_self, *critter, true, force_technique, false,
                          forced_movecost );
    if( !actor ) {
        restore_reach.cancel();
        return std::nullopt;
    }
    if( !executed ) {
        return std::nullopt;
    }
    return impact;
}
