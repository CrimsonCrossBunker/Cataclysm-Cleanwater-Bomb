#include "melee.h"

#include "combat_internal.h"

#include <mounted_charge.h>
#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <initializer_list>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "activity_actor_definitions.h"
#include "anatomy.h"
#include "avatar.h"
#include "bionics.h"
#include "body_part_set.h"
#include "bodypart.h"
#include "cached_options.h"
#include "calendar.h"
#include "cata_scope_helpers.h"
#include "cata_utility.h"
#include "character.h"
#include "character_action_guard.h"
#include "character_attire.h"
#include "character_id.h"
#include "character_martial_arts.h"
#include "color.h"
#include "coordinates.h"
#include "core/ui_prompt_hook.h"
#include "creature.h"
#include "creature_tracker.h"
#include "damage.h"
#include "debug.h"
#include "dialogue.h"
#include "effect.h"
#include "effect_on_condition.h"
#include "effect_source.h"
#include "enums.h"
#include "event.h"
#include "event_bus.h"
#include "field.h"
#include "field_type.h"
#include "flag.h"
#include "game.h"
#include "game_constants.h"
#include "game_inventory.h"
#include "item.h"
#include "item_components.h"
#include "item_contents.h"
#include "item_group.h"
#include "item_location.h"
#include "itype.h"
#include "line.h"
#include "lua_platform_hooks.h"
#include "lua_platform_runtime.h"
#include "magic.h"
#include "magic_enchantment.h"
#include "map.h"
#include "map_iterator.h"
#include "mapdata.h"
#include "martialarts.h"
#include "messages.h"
#include "monattack.h"
#include "monster.h"
#include "move_mode.h"
#include "mtype.h"
#include "mutation.h"
#include "npc.h"
#include "options.h"
#include "output.h"
#include "pimpl.h"
#include "player_activity.h"
#include "pocket_type.h"
#include "point.h"
#include "popup.h"
#include "proficiency.h"
#include "projectile.h"
#include "ret_val.h"
#include "riding_config.h"
#include "rng.h"
#include "sounds.h"
#include "string_formatter.h"
#include "subbodypart.h"
#include "translation.h"
#include "translations.h"
#include "type_id.h"
#include "units.h"
#include "value_ptr.h"
#include "vehicle.h"
#include "vpart_position.h"
#include "weakpoint.h"
#include "weighted_list.h"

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
        return candidate.can_revive();
    } );
}

Character::smash_result Character::smash( map &here, tripoint_bub_ms &smashp,
        std::optional<bool> vehicle_theft )
{
    smash_result ret;
    const character_action_guard actor( *this );
    const auto context = here.get_context_reference();
    const tripoint_abs_ms origin = pos_abs();
    if( is_mounted() ) {
        auto *mons = mounted_creature.get();
        if( mons->has_flag( mon_flag_RIDEABLE_MECH ) ) {
            if( !mons->check_mech_powered() ) {
                add_msg( m_bad, _( "Your %s refuses to move as its batteries have been drained." ),
                         mons->get_name() );
                return ret;
            }
        }
    }
    const int move_cost = !is_armed() ? 80 :
                          get_wielded_item()->attack_time( *this ) * 0.8;
    bool mech_smash = false;
    if( is_mounted() ) {
        mech_smash = true;
    }

    bool smash_floor = false;
    if( smashp.z() != posz() ) {
        if( smashp.z() > posz() ) {
            // TODO: Knock on the ceiling
            return ret;
        }

        smashp.z() = posz();
        smash_floor = true;
    }

    get_event_bus().send<event_type::character_smashes_tile>(
        getID(), here.ter( smashp ).id(), here.furn( smashp ).id() );
    if( !actor || !context || pos_abs() != origin || is_dead_state() ) {
        return ret;
    }
    if( is_mounted() ) {
        monster *crit = mounted_creature.get();
        if( crit->has_flag( mon_flag_RIDEABLE_MECH ) ) {
            crit->use_mech_power( 3_kJ );
        }
    }
    std::map<damage_type_id, int> smash_damage = smash_ability();
    for( const auto &field : here.field_at( smashp ) ) {
        const field_type_id type = field.first;
        const std::optional<map_fd_bash_info> &bash_info = type->bash_info;
        if( !bash_info ) {
            continue;
        }
        const int damage = bash_info->damage_to( smash_damage );
        if( ( damage <= 0 && one_in( 10 ) ) || type->indestructible ) {
            add_msg( m_neutral, _( "You don't seem to be damaging the %s." ), type->get_name() );
            ret.did_smash = true;
        } else if( damage > 0 && x_in_y( damage, bash_info->hp() ) ) {
            sounds::sound( smashp, bash_info->sound_vol, sounds::sound_t::combat, bash_info->sound, true,
                           "smash",
                           "field" );
            here.remove_field( smashp, type );
            here.spawn_items( smashp, item_group::items_from( bash_info->drop_group, calendar::turn ) );
            if( !bash_info->destroyed_field.first.is_null() ) {
                here.add_field( smashp, bash_info->destroyed_field.first, bash_info->destroyed_field.second );
            }
            mod_moves( - bash_info->fd_bash_move_cost );
            add_msg( m_info, bash_info->field_bash_msg_success.translated() );
            ret.did_smash = true;
            ret.success = true;
        } else {
            sounds::sound( smashp, bash_info->sound_fail_vol, sounds::sound_t::combat, bash_info->sound_fail,
                           true, "smash",
                           "field" );

            ret.can_smash = damage > 0;
            ret.did_smash = true;
        }
        if( ret.did_smash && !bash_info->hit_field.first.is_null() ) {
            here.add_field( smashp, bash_info->hit_field.first, bash_info->hit_field.second );
        }
        return ret;
    }

    if( melee::has_revivable_corpse( here, smashp ) ) {
        player_activity pulp{ pulp_activity_actor( here.get_abs( smashp ) ) };
        if( vehicle_theft ) {
            pulp.set_execution( activity_execution::authoritative );
        }
        assign_activity( pulp );
        return ret;
    }

    if( vehicle *veh = veh_pointer_or_null( here.veh_at( smashp ) ) ) {
        if( vehicle_theft && veh->has_owner() && !veh->is_owned_by( *this ) && !*vehicle_theft ) {
            return ret;
        }
        if( !veh->handle_potential_theft( *this, false, !vehicle_theft.has_value() ) ||
            !actor || !context || pos_abs() != origin ) {
            return ret;
        }
    }

    if( !has_weapon() ) {
        std::pair<bodypart_id, int> best_part_to_smash = this->best_part_to_smash();
        if( best_part_to_smash.first != bodypart_str_id::NULL_ID() && here.is_bashable( smashp ) ) {
            std::string name_to_bash = _( "thing" );
            if( here.is_bashable_furn( smashp ) ) {
                name_to_bash = here.furnname( smashp );
            } else if( here.is_bashable_ter( smashp ) ) {
                name_to_bash = here.tername( smashp );
            }
            if( !best_part_to_smash.first->smash_message.empty() ) {
                add_msg( best_part_to_smash.first->smash_message, name_to_bash );
            } else {
                //~ %1$s - bodypart name in accusative, %2$s - furniture/terrain name
                add_msg( _( "You use your %1$s to smash the %2$s." ),
                         body_part_name_accusative( best_part_to_smash.first ), name_to_bash );
            }
        }
    }

    const bash_params bash_result = here.bash( smashp, smash_damage, false, false, smash_floor );
    if( !actor || !context || pos_abs() != origin ) {
        return ret;
    }
    ret.can_smash = bash_result.can_bash;
    // Weariness scaling
    float weary_mult = 1.0f;
    item_location weapon = used_weapon();
    if( bash_result.did_bash ) {
        ret.did_smash = true;
        if( !mech_smash ) {
            set_activity_level( MODERATE_EXERCISE );
            handle_melee_wear( weapon );
            if( !actor || !context || pos_abs() != origin ) {
                return ret;
            }
            weary_mult = 1.0f / exertion_adjusted_move_multiplier( MODERATE_EXERCISE );

            const int mod_sta = 2 * get_standard_stamina_cost();
            burn_energy_arms( mod_sta );

            if( static_cast<int>( get_skill_level( skill_melee ) ) == 0 ) {
                practice( skill_melee, rng( 0, 1 ) * rng( 0, 1 ) );
            }
            if( weapon ) {
                const int glass_portion = weapon->made_of( material_glass );
                float glass_fraction = glass_portion / static_cast<float>( weapon->type->mat_portion_total );
                if( std::isnan( glass_fraction ) || glass_fraction > 1.f ) {
                    glass_fraction = 0.f;
                }
                const int vol = weapon->volume() * glass_fraction / 250_ml;
                if( glass_portion && rng( 0, vol + 3 ) < vol ) {
                    add_msg( m_bad, _( "Your %s shatters!" ), weapon->tname() );
                    weapon->spill_contents( pos_bub() );
                    sounds::sound( pos_bub(), 24, sounds::sound_t::combat, "CRACK!", true, "smash",
                                   "glass" );
                    deal_damage( nullptr, bodypart_id( "hand_r" ), damage_instance( damage_cut,
                            rng( 0,
                                 vol ) ) );
                    if( vol > 20 ) {
                        // Hurt left arm too, if it was big
                        deal_damage( nullptr, bodypart_id( "hand_l" ), damage_instance( damage_cut,
                                rng( 0, static_cast<int>( vol * .5 ) ) ) );
                    }
                    remove_weapon();
                    check_dead_state( &here );
                }
            }
        }
        mod_moves( -move_cost * weary_mult );
        recoil = MAX_RECOIL;

        if( bash_result.success ) {
            ret.success = true;
            // Bash results in destruction of target
            g->draw_async_anim( smashp, "bash_complete", "X", c_light_gray );
        } else if( bash_result.did_bash ) {
            // Bash effective but target not yet destroyed
            g->draw_async_anim( smashp, "bash_effective", "/", c_light_gray );
        } else {
            // Bash not effective
            g->draw_async_anim( smashp, "bash_ineffective" );
            if( one_in( 10 ) ) {
                if( here.has_furn( smashp ) && here.furn( smashp ).obj().bash ) {
                    // %s is the smashed furniture
                    add_msg( m_neutral, _( "You don't seem to be damaging the %s." ), here.furnname( smashp ) );
                } else {
                    // %s is the smashed terrain
                    add_msg( m_neutral, _( "You don't seem to be damaging the %s." ), here.tername( smashp ) );
                }
            }
        }

    } else {
        add_msg( _( "There's nothing there to smash!" ) );
    }

    return ret;
}

bool Character::can_reach_attack( const Creature &target ) const
{
    if( pos_bub().z() == target.pos_bub().z() ) {
        return true;
    }
    if( get_map().on_matching_stairs( pos_bub(), target.pos_bub() ) ) {
        return true;
    }

    item_location maybe_weapon = get_wielded_item();
    int vert_reach = 0;
    if( maybe_weapon ) {
        vert_reach = maybe_weapon->current_reach_range( *this ).second;
    } else {
        vert_reach = null_item_reference().current_reach_range( *this ).second;
    }

    // CCB: weapons with horizontal reach greater than one keep at least one
    // z-level of vertical reach, even when the derived vertical reach is zero.
    if( maybe_weapon && maybe_weapon->reach_range( *this ).first > 1 && vert_reach < 1 ) {
        vert_reach = 1;
    }

    if( std::abs( pos_bub().z() - target.pos_bub().z() ) > vert_reach ) {
        return false;
    }
    return true;
}

void Character::reach_attack( const tripoint_bub_ms &p, int forced_movecost,
                              std::optional<bool> allow_collateral )
{
    // Blind attacks are allowed, but a weapon cannot cross a solid floor.
    // Validate the actual path, independently of whether the target is visible.
    const tripoint_bub_ms source = pos_bub();
    if( source == p ) {
        return;
    }
    if( source.z() != p.z() ) {
        tripoint_bub_ms previous = source;
        for( const tripoint_bub_ms &step : line_to( source, p ) ) {
            if( previous.z() != step.z() &&
                !get_map().valid_move( previous, step, false, true ) ) {
                add_msg_if_player( _( "Something blocks your attack." ) );
                return;
            }
            previous = step;
        }
    }
    static const matec_id no_technique_id( "" );
    matec_id force_technique = no_technique_id;
    /** @EFFECT_MELEE >5 allows WHIP_DISARM technique */
    if( weapon.has_flag( flag_WHIP ) && ( get_skill_level( skill_melee ) > 5 ) && one_in( 3 ) ) {
        force_technique = WHIP_DISARM;
    }

    // Fighting is hard work
    set_activity_level( EXTRA_EXERCISE );

    creature_tracker &creatures = get_creature_tracker();
    Creature *critter = creatures.creature_at( p );
    // Original target size, used when there are monsters in front of our target
    const int target_size = critter != nullptr ? static_cast<int>( critter->get_size() ) : 2;
    // Reset last target pos
    last_target_pos = std::nullopt;
    // Max out recoil
    recoil = MAX_RECOIL;

    int move_cost = attack_speed( weapon );
    float skill = std::min( 10.0f, get_skill_level( skill_melee ) );
    int t = 0;
    map &here = get_map();
    std::vector<tripoint_bub_ms> path = line_to( pos_bub(), p, t, 0 );
    path.pop_back(); // Last point is our critter
    for( const tripoint_bub_ms &path_point : path ) {
        // Possibly hit some unintended target instead
        Creature *inter = creatures.creature_at( path_point );
        /** @EFFECT_MELEE decreases chance of hitting intervening target on reach attack */
        if( inter != nullptr &&
            !x_in_y( ( target_size * target_size + 1 ) * skill,
                     ( inter->get_size() * inter->get_size() + 1 ) * 10 ) ) {
            // Even if we miss here, low roll means weapon is pushed away or something like that
            if( inter->has_effect( effect_pet ) || ( inter->is_npc() &&
                    inter->as_npc()->is_friendly( *this ) ) ) {
                bool proceed = false;
                if( allow_collateral ) {
                    proceed = *allow_collateral;
                } else {
                    const std::string msg = _( "Your attack may cause accidental injury, continue?" );
                    if( const std::optional<bool> ans = ccb::core::try_headless_confirm_yn(
                                                            "melee::reach_collateral", msg ) ) {
                        proceed = *ans;
                    } else {
                        proceed = query_yn( msg );
                    }
                }
                if( proceed ) {
                    critter = inter;
                    break;
                } else {
                    return;
                }
            }
            critter = inter;
            break;
        } else if( here.impassable( path_point ) &&
                   // Fences etc. Spears can stab through those
                   !( weapon.has_flag( flag_SPEAR ) &&
                      here.has_flag( ter_furn_flag::TFLAG_THIN_OBSTACLE, path_point ) ) ) {
            /** @ARM_STR increases bash effects when reach attacking past something */
            here.bash( path_point, get_arm_str() + weapon.damage_melee( damage_bash ) );
            handle_melee_wear( get_wielded_item() );
            reduce_moves_from_attack( forced_movecost, move_cost );
            return;
        }
    }

    if( critter == nullptr ) {
        add_msg_if_player( _( "You swing at the air." ) );

        const ma_technique miss_recovery = martial_arts_data->get_miss_recovery( *this );

        if( miss_recovery.id != tec_none ) {
            move_cost /= 3; // "Probing" is faster than a regular miss
            // Communicate this with a different message?
        }

        const int total_stamina = enchantment_cache->modify_value(
                                      enchant_vals::mod::MELEE_STAMINA_CONSUMPTION, get_total_melee_stamina_cost() );
        burn_energy_arms( std::min( -50, total_stamina ) );

        reduce_moves_from_attack( forced_movecost, move_cost );
        return;
    }

    reach_attacking = true;
    melee_attack_abstract( *critter, true, force_technique, false, forced_movecost );
    reach_attacking = false;
}

