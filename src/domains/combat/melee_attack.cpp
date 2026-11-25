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

static const bionic_id bio_cqb( "bio_cqb" );
static const damage_type_id damage_bash( "bash" );
static const efftype_id effect_hit_by_player( "hit_by_player" );
static const efftype_id effect_incorporeal( "incorporeal" );
static const efftype_id effect_natural_stance( "natural_stance" );
static const efftype_id effect_relax_gas( "relax_gas" );
static const efftype_id effect_stunned( "stunned" );
static const efftype_id effect_venom_dmg( "venom_dmg" );
static const efftype_id effect_venom_player1( "venom_player1" );
static const efftype_id effect_venom_player2( "venom_player2" );
static const efftype_id effect_venom_weaken( "venom_weaken" );
static const json_character_flag json_flag_CANNOT_ATTACK( "CANNOT_ATTACK" );
static const json_character_flag json_flag_CANNOT_MOVE( "CANNOT_MOVE" );
static const json_character_flag json_flag_CANNOT_TAKE_DAMAGE( "CANNOT_TAKE_DAMAGE" );
static const json_character_flag json_flag_CBQ_LEARN_BONUS( "CBQ_LEARN_BONUS" );
static const json_character_flag json_flag_PSEUDOPOD_GRASP( "PSEUDOPOD_GRASP" );
static const material_id material_steel( "steel" );
static const move_mode_id move_mode_prone( "prone" );
static const skill_id skill_melee( "melee" );
static const skill_id skill_unarmed( "unarmed" );
static const trait_id trait_DEFT( "DEFT" );
static const trait_id trait_POISONOUS( "POISONOUS" );
static const trait_id trait_POISONOUS2( "POISONOUS2" );
static const weapon_category_id weapon_category_UNARMED( "UNARMED" );

using ccb::internal::combat_split::practice_mounted_melee;
using ccb::internal::combat_split::stumble;
using ccb::internal::combat_split::melee_message;
using ccb::internal::combat_split::player_hit_message;

static void melee_train( Character &you, int lo, int hi, int training_level, const item &weap,
                         const attack_vector_id vector )
{
    const int melee_experience = static_cast<int>( std::ceil( rng( lo, hi ) / 2.0 ) );
    you.practice_combat( skill_melee, melee_experience, training_level );

    float total = 0.f;

    // allocate XP proportional to damage stats
    // Pure unarmed needs a special case because it has 0 weapon damage
    std::map<damage_type_id, int> dmg_vals;
    for( const damage_type &dt : damage_type::get_all() ) {
        if( !dt.melee_only ) {
            continue;
        }
        int dmg = weap.damage_melee( dt.id );
        if( weap.is_null() && dt.id == damage_bash ) {
            dmg++;
        }
        dmg_vals[dt.id] = dmg;
        total += dmg;
    }

    total = std::max( total, 1.f );

    // Unarmed may deal cut, stab, and bash damage depending on the weapon
    if( !vector->weapon ) {
        you.practice_combat( skill_unarmed, rng( lo, hi ), training_level );
    } else {
        for( const std::pair<const damage_type_id, int> &dmg : dmg_vals ) {
            if( !dmg.first->skill.is_null() ) {
                const int damage_experience = static_cast<int>(
                                                  std::ceil( dmg.second / total * rng( lo, hi ) ) );
                you.practice_combat( dmg.first->skill, damage_experience, training_level );
            }
        }
    }
}

bool Character::try_break_relax_gas( const std::string &msg_success,
                                     const std::string &msg_failure )
{
    const effect &pacify = get_effect( effect_relax_gas, body_part_mouth.id() );
    if( pacify.is_null() ) {
        return true;
    } else if( one_in( pacify.get_intensity() ) ) {
        add_msg( m_good, msg_success );
        return true;
    } else {
        mod_moves( std::max( 0, pacify.get_intensity() * 10 + rng( -30, 30 ) ) );
        add_msg( m_bad, msg_failure );
        return false;
    }
}

bool Character::melee_attack( Creature &t, bool allow_special )
{
    static const matec_id no_technique_id( "" );
    return melee_attack( t, allow_special, no_technique_id );
}

damage_instance Creature::modify_damage_dealt_with_enchantments( const damage_instance &dam ) const
{
    damage_instance modified;

    std::vector<damage_type_id> types_used;

    for( damage_unit du : dam ) {
        du.amount = enchantment_cache->modify_melee_damage( du.type, du.amount );
        modified.add( du );
        types_used.emplace_back( du.type );
    }

    for( const damage_type &dt : damage_type::get_all() ) {
        if( std::find( types_used.begin(), types_used.end(), dt.id ) != types_used.end() ) {
            continue;
        }

        double dmg_mod = enchantment_cache->modify_melee_damage( dt.id, 0.0f );
        if( dmg_mod != 0 ) {
            modified.add_damage( dt.id, dmg_mod );
            modified.add_damage( dt.id, enchantment_cache->modify_value( enchant_vals::mod::MELEE_DAMAGE,
                    0.0f ) );
        }
    }

    return modified;
}

// Melee calculation is in parts. This sets up the attack, then in deal_melee_attack,
// we calculate if we would hit. In Creature::deal_melee_hit, we calculate if the target dodges.
bool Character::melee_attack( Creature &t, bool allow_special, const matec_id &force_technique,
                              bool allow_unarmed, int forced_movecost,
                              const std::optional<std::tuple<matec_id, attack_vector_id, sub_bodypart_str_id>>
                              &validated_technique )
{
    if( has_flag( json_flag_CANNOT_ATTACK ) ) {
        add_msg_if_player( m_info, _( "You are incapable of attacking!" ) );
        return false;
    }
    if( has_effect( effect_incorporeal ) ) {
        add_msg_if_player( m_info, _( "You lack the substance to affect anything." ) );
        return false;
    }
    if( !is_adjacent( &t, false ) &&
        !get_map().on_matching_stairs( pos_bub(), t.pos_bub() ) &&
        !( reach_attacking && validated_technique ) ) {
        return false;
    }

    // Max out recoil & reset aim point
    recoil = MAX_RECOIL;
    last_target_pos = std::nullopt;

    return melee_attack_abstract( t, allow_special, force_technique, allow_unarmed, forced_movecost,
                                  validated_technique );
}

static const std::set<weapon_category_id> &wielded_weapon_categories( const Character &c )
{
    static const std::set<weapon_category_id> unarmed{ weapon_category_UNARMED };
    if( c.get_wielded_item() ) {
        return c.get_wielded_item()->typeId()->weapon_category;
    }
    return unarmed;
}

void Character::reduce_moves_from_attack( int forced_movecost, int move_cost )
{
    // Weariness handling - 1 / the value, because it returns what % of the normal speed
    // Set the % move speed to the smaller of the modified speed or 100%, to avoid
    // accelerating baseline attack speed if using a non-1 value for EXTRA_EXERCISE
    const float weary_mult = std::min( combat_speed_modifier *
                                       exertion_adjusted_move_multiplier(
                                           EXTRA_EXERCISE ),
                                       1.0f );
    mod_moves( forced_movecost >= 0 ? -forced_movecost : -move_cost * ( 1 / weary_mult ) );
}

bool Character::melee_attack_abstract( Creature &t, bool allow_special,
                                       const matec_id &force_technique,
                                       bool allow_unarmed, int forced_movecost,
                                       const std::optional<std::tuple<matec_id, attack_vector_id, sub_bodypart_str_id>>
                                       &validated_technique )
{
    map &here = get_map();

    // Prevent player from melee-attacking creatures that are swimming under terrain.
    if( t.is_underwater() ) {
        const tripoint_bub_ms tpos = t.pos_bub( here );
        if( here.has_flag( ter_furn_flag::TFLAG_SWIM_UNDER, tpos ) ) {
            if( is_avatar() ) {
                add_msg_if_player( m_info, _( "You can't reach that through the solid surface." ) );
            }
            return false;
        }
    }

    if( !enough_working_legs() ) {
        if( !movement_mode_is( move_mode_prone ) ) {
            add_msg_if_player( m_bad, _( "Your broken legs cannot hold you and you fall down." ) );
            set_movement_mode( move_mode_prone );
            return false;
        }
    }

    recalculate_enchantment_cache();

    melee::melee_stats.attack_count += 1;
    float attack_roll = hit_roll();
    if( validated_technique ) {
        attack_roll += std::get<0>( *validated_technique )->hit_bonus( *this );
    } else if( force_technique.is_valid() ) {
        attack_roll += force_technique->hit_bonus( *this );
    }
    int hit_spread = t.deal_melee_attack( this, attack_roll );
    // Optional visual lunge of the attacker toward the target (tiles build only).
    g->draw_creature_attack( *this, t );
    if( !t.is_avatar() ) {
        // TODO: Per-NPC tracking? Right now monster hit by either npc or player will draw aggro...
        t.add_effect( effect_hit_by_player, 10_minutes ); // Flag as attacked by us for AI
    }
    if( is_mounted() ) {
        auto *mons = mounted_creature.get();
        if( mons->has_flag( mon_flag_RIDEABLE_MECH ) ) {
            if( !mons->check_mech_powered() ) {
                add_msg( m_bad, _( "The %s has dead batteries and will not move its arms." ),
                         mons->get_name() );
                return false;
            }
            if( mons->type->has_special_attack( "SMASH" ) && one_in( 3 ) ) {
                add_msg( m_info, _( "The %s hisses as its hydraulic arm pumps forward!" ),
                         mons->get_name() );
                mattack::smash_specific( mons, &t );
            } else {
                mons->use_mech_power( 2_kJ );
                mons->melee_attack( t );
            }
            mod_moves( forced_movecost >= 0 ? -forced_movecost : -mons->type->attack_cost );
            return true;
        }
    }

    // Fighting is hard work
    set_activity_level( EXTRA_EXERCISE );

    item_location cur_weapon = allow_unarmed ? used_weapon() : get_wielded_item();
    item cur_weap = cur_weapon ? *cur_weapon : null_item_reference();

    int move_cost = attack_speed( cur_weap );
    if( cur_weap.attack_time( *this ) > move_cost * 20 ) {
        add_msg( m_bad, _( "This weapon is too unwieldy to attack with!" ) );
        return false;
    }

    if( is_avatar() && move_cost > 300 && calendar::turn > melee_warning_turn ) {
        std::string action;
        const std::string prompt = string_format(
                                       _( "<color_light_red>Attacking with your %1$s will take a long time.  "
                                          "Are you sure you want to continue?</color>" ),
                                       cur_weap.display_name() );
        if( ccb::core::has_active_ui_prompt_hook() ) {
            const std::vector<ccb::core::ui_prompt_option> options = {
                { 0, "YES", _( "Yes" ), true },
                { 1, "NO", _( "No" ), true },
                { 2, "IGNORE", _( "Ignore" ), true }
            };
            const std::optional<int> choice = ccb::core::try_headless_choose(
                                                  "melee::slow_weapon_warning", prompt, options, true );
            if( !choice.has_value() || *choice < 0 || *choice == 1 ) {
                action = "NO";
            } else if( *choice == 2 ) {
                action = "IGNORE";
            } else {
                action = "YES";
            }
        } else {
            action = query_popup()
                     .context( "CANCEL_ACTIVITY_OR_IGNORE_QUERY" )
                     .message( "%s", prompt )
                     .option( "YES" )
                     .option( "NO" )
                     .option( "IGNORE" )
                     .query()
                     .action;
        }

        if( action == "NO" ) {
            return false;
        }
        if( action == "IGNORE" ) {
            if( melee_warning_turn == calendar::turn_zero || melee_warning_turn <= calendar::turn ) {
                melee_warning_turn = calendar::turn + 50_turns;
            }
        }
    }

    const bool hits = hit_spread >= 0;

    if( monster *m = t.as_monster() ) {
        cata::event e = cata::event::make<event_type::character_melee_attacks_monster>( getID(),
            cur_weap.typeId(), hits, m->type->id );
        get_event_bus().send_with_talker( this, m, e );
    } else if( Character *c = t.as_character() ) {
        cata::event e = cata::event::make<event_type::character_melee_attacks_character>( getID(),
            cur_weap.typeId(), hits, c->getID(), c->get_name() );
        get_event_bus().send_with_talker( this, c, e );
    }

    const int skill_training_cap = t.is_monster() ? t.as_monster()->type->melee_training_cap :
                                   MAX_SKILL;
    // Practice melee and relevant weapon skill (if any) except when using CQB bionic, if the creature is a hallucination, if the creature cannot move,
    // if the creature cannot take damage, or if the monster has already trained someone an excessive number of times.
    const bool can_train_melee = !has_active_bionic( bio_cqb ) &&
                                 !t.is_hallucination() &&
                                 !t.has_flag( json_flag_CANNOT_MOVE ) &&
                                 !t.has_flag( json_flag_CANNOT_TAKE_DAMAGE ) &&
                                 t.times_combatted_player <= 100;
    Character &player_character = get_player_character();
    if( !hits ) {
        int stumble_pen = stumble( *this, cur_weapon );
        sfx::generate_melee_sound( cur_weap, pos_bub(), t.pos_bub(), false, false );

        const ma_technique miss_recovery = martial_arts_data->get_miss_recovery( *this );

        if( is_avatar() ) { // Only display messages if this is the player

            if( one_in( 2 ) ) {
                const std::string reason_for_miss = get_miss_reason();
                if( !reason_for_miss.empty() ) {
                    add_msg( reason_for_miss );
                }
            }

            if( miss_recovery.id != tec_none ) {
                add_msg( miss_recovery.avatar_message.translated(), t.disp_name() );
            } else if( stumble_pen >= 60 ) {
                add_msg( m_bad, _( "You miss and stumble with the momentum." ) );
            } else if( stumble_pen >= 10 ) {
                add_msg( _( "You swing wildly and miss." ) );
            } else {
                add_msg( _( "You miss." ) );
            }
        } else if( player_character.sees( here, *this ) ) {
            if( miss_recovery.id != tec_none ) {
                add_msg_if_npc( miss_recovery.npc_message.translated(), t.disp_name() );
            } else if( stumble_pen >= 60 ) {
                add_msg( _( "%s misses and stumbles with the momentum." ), get_name() );
            } else if( stumble_pen >= 10 ) {
                add_msg( _( "%s swings wildly and misses." ), get_name() );
            } else {
                add_msg( _( "%s misses." ), get_name() );
            }
        }

        if( can_train_melee ) {
            t.times_combatted_player++;
            melee_train( *this, 2, std::min( 5, skill_training_cap ), skill_training_cap, cur_weap,
                         attack_vector_id::NULL_ID() );
        }

        // Cap stumble penalty, heavy weapons are quite weak already
        move_cost += std::min( 60, stumble_pen );
        if( miss_recovery.id != tec_none ) {
            move_cost /= 2;
        }

        // trigger martial arts on-miss effects
        martial_arts_data->ma_onmiss_effects( *this );
        if( validated_technique ) {
            if( npc *const person = t.as_npc() ) {
                person->on_attacked( *this );
            }
        }
    } else {
        melee::melee_stats.hit_count += 1;
        // Remember if we see the monster at start - it may change
        const bool seen = player_character.sees( here, t );
        // Start of attacks.
        const bool critical_hit = scored_crit( t.dodge_roll(), cur_weap );
        if( critical_hit ) {
            melee::melee_stats.actual_crit_count += 1;
        }
        // select target body part
        const bodypart_id &target_bp = t.select_body_part( -1, -1, can_attack_high(),
            hit_spread );

        const bool has_force_technique = !force_technique.str().empty();

        // Pick an attack + vector + contact area set
        // tuple matec_id, attack_vector, std::vector<sub_bodypart_str_id> ?
        // We need the tech for tech data, chosen vector to decide on the weapon <-> just use sbp_dummy for weapon techs?
        std::tuple<matec_id, attack_vector_id, sub_bodypart_str_id> attack;

        // Pick our attack
        // Unarmed needs a defined technique
        if( validated_technique ) {
            attack = *validated_technique;
        } else if( has_force_technique ) {
            attack = std::make_tuple( force_technique, attack_vector_id::NULL_ID(),
                                      sub_bodypart_str_id::NULL_ID() );
        } else if( allow_special ) {
            attack = pick_technique( t, cur_weapon, critical_hit, false, false );
        } else {
            attack = std::make_tuple( tec_none, attack_vector_id::NULL_ID(), sub_bodypart_str_id::NULL_ID() );
        }
        // Unpack our data
        matec_id attack_id;
        attack_vector_id vector_id;
        sub_bodypart_str_id contact_area;
        std::tie( attack_id, vector_id, contact_area ) = attack;

        // If no weapon is selected, use highest layer of clothing for attack vector instead.
        if( contact_area != sub_bodypart_str_id::NULL_ID() ) {
            // todo: simplify this by using item_location everywhere
            // so only cur_weapon = worn.current_unarmed_weapon remains
            // Check if our vector allows armor-derived damage
            if( vector_id->armor_bonus ) {
                item *worn_weap = worn.current_unarmed_weapon( contact_area );
                cur_weapon = worn_weap ? item_location( *this, worn_weap ) : item_location();
                cur_weap = cur_weapon ? *cur_weapon : null_item_reference();
                add_msg_debug( debugmode::DF_MELEE, "Vector allows armor damage calculation, chosen weapon %s",
                               cur_weap.display_name() );
            }
        }

        damage_instance d;
        roll_all_damage( critical_hit, d, false, cur_weap, vector_id, contact_area, &t, target_bp );
        practice_mounted_melee( *this, cur_weap );

        // polearms and pikes (but not spears) do less damage to adjacent targets
        // In the case of a weapon like a glaive or a naginata, the wielder
        // lacks the room to build up momentum on a slash.
        // In the case of a pike, the mass of the pole behind the wielder
        // should they choose to employ it up close will unbalance them.
        if( cur_weap.reach_range( *this ).first > 1 && !reach_attacking &&
            cur_weap.has_flag( flag_POLEARM ) ) {
            d.mult_damage( 0.7 );
        }
        // being prone affects how much leverage you can use to deal damage
        // quadrupeds don't mind as much, tentacles and goo-limbs even less
        if( is_on_ground() )  {
            if( has_flag( json_flag_PSEUDOPOD_GRASP ) ) {
                d.mult_damage( 0.8 );
            }
            d.mult_damage( 0.3 );
        } else if( is_crouching() && ( !has_effect( effect_natural_stance ) && !unarmed_attack() ) &&
                   !has_flag( json_flag_PSEUDOPOD_GRASP ) ) {
            d.mult_damage( 0.8 );
        }

        const ma_technique &technique = attack_id.obj();

        // Handles effects as well; not done in melee_affect_*
        if( technique.id != tec_none ) {
            perform_technique( technique, t, d, move_cost, cur_weapon );
        }

        //player has a very small chance, based on their intelligence, to learn a style whilst using the CQB bionic
        if( has_active_bionic( bio_cqb ) && !martial_arts_data->knows_selected_style() ) {
            /** @EFFECT_INT slightly increases chance to learn techniques when using CQB bionic */
            // Enhanced Memory Banks bionic doubles chance to learn martial art
            const int learn_boost = has_flag( json_flag_CBQ_LEARN_BONUS ) ? 2 : 1;
            if( one_in( ( 1400 - ( get_int() * 50 ) ) / learn_boost ) ) {
                martial_arts_data->learn_current_style_CQB( is_avatar() );
            }
        }

        // Proceed with melee attack.
        if( !t.is_dead_state() ) {

            std::string specialmsg;
            // Handles speed penalties to monster & us, etc
            if( !t.is_hallucination() ) {
                specialmsg = melee_special_effects( t, d, cur_weap );
            }

            // gets overwritten with the dealt damage values
            dealt_damage_instance dealt_dam;
            dealt_damage_instance dealt_special_dam;
            if( allow_special ) {
                perform_special_attacks( t, dealt_special_dam );
            }
            weakpoint_attack attack;
            attack.weapon = &cur_weap;
            t.deal_melee_hit( this, hit_spread, critical_hit, d, dealt_dam, attack, &target_bp );
            bool has_edged_damage = false;
            for( const damage_type &dt : damage_type::get_all() ) {
                if( dt.melee_only && dt.edged && dealt_special_dam.type_damage( dt.id ) > 0 ) {
                    has_edged_damage = true;
                    break;
                }
            }

            if( has_edged_damage || ( !cur_weapon && has_edged_damage ) ) {
                if( has_trait( trait_POISONOUS ) ) {
                    if( t.is_monster() ) {
                        t.add_effect( effect_venom_player1, 1_minutes );
                    } else {
                        t.add_effect( effect_venom_dmg, 10_minutes );
                    }
                    if( t.is_immune_effect( effect_venom_player1 ) ) {
                        add_msg_if_player( m_bad, _( "The %s is not affected by your venom" ), t.disp_name() );
                    } else {
                        add_msg_if_player( m_good, _( "You poison %s!" ), t.disp_name() );
                        if( x_in_y( 1, 10 ) ) {
                            t.add_effect( effect_stunned, 1_turns );
                        }
                    }
                } else if( has_trait( trait_POISONOUS2 ) ) {
                    if( t.is_monster() ) {
                        t.add_effect( effect_venom_player2, 1_minutes );
                    } else {
                        t.add_effect( effect_venom_dmg, 15_minutes );
                        t.add_effect( effect_venom_weaken, 5_minutes );
                    }
                    if( t.is_immune_effect( effect_venom_player2 ) ) {
                        add_msg_if_player( m_bad, _( "The %s is not affected by your venom" ), t.disp_name() );
                    } else {
                        add_msg_if_player( m_good, _( "You inject your venom into %s!" ), t.disp_name() );
                        if( x_in_y( 1, 4 ) ) {
                            t.add_effect( effect_stunned, 1_turns );
                        }
                    }
                }
            }
            // Make a rather quiet sound, to alert any nearby monsters
            if( !is_quiet() ) { // check martial arts silence
                //sound generated later
                int volume = enchantment_cache->modify_value( enchant_vals::mod::ATTACK_NOISE, 8 );
                sounds::sound( pos_bub(), volume, sounds::sound_t::combat, _( "whack!" ) );
            }
            std::string material = "flesh";
            if( t.is_monster() ) {
                const monster *m = dynamic_cast<const monster *>( &t );
                if( m->made_of( material_steel ) ) {
                    material = "steel";
                }
            }
            sfx::generate_melee_sound( cur_weap, pos_bub(), t.pos_bub(), true, t.is_monster(), material );
            int dam = dealt_dam.total_damage();
            melee::melee_stats.damage_amount += dam;

            if( can_train_melee ) {
                t.times_combatted_player++;
                melee_train( *this, 5, std::min( 10, skill_training_cap ), skill_training_cap, cur_weap,
                             vector_id );
            }

            // Treat monster as seen if we see it before or after the attack
            if( seen || player_character.sees( here, t ) ) {
                std::string message = melee_message( technique, *this, dealt_dam );
                player_hit_message( this, message, t, dam, critical_hit, technique.id != tec_none,
                                    dealt_dam.wp_hit );
            } else {
                add_msg_player_or_npc( m_good, _( "You hit something." ),
                                       _( "<npcname> hits something." ) );
            }

            if( !specialmsg.empty() ) {
                add_msg_if_player( m_neutral, specialmsg );
            }

            if( critical_hit ) {
                // trigger martial arts on-crit effects
                martial_arts_data->ma_oncrit_effects( *this );
            }

        }

        t.check_dead_state( &here );

        if( t.is_dead_state() ) {
            // trigger martial arts on-kill effects
            martial_arts_data->ma_onkill_effects( *this );
        }

        if( !t.is_hallucination() ) {
            handle_melee_wear( cur_weapon );
        }
    }

    /** @EFFECT_MELEE reduces stamina cost of melee attacks */
    const int deft_bonus = !hits && has_trait( trait_DEFT ) ? 50 : 0;
    const int base_stam = get_base_melee_stamina_cost();
    const int total_stam = enchantment_cache->modify_value(
                               enchant_vals::mod::MELEE_STAMINA_CONSUMPTION,
                               get_total_melee_stamina_cost() );

    // Train weapon proficiencies
    for( const weapon_category_id &cat : wielded_weapon_categories( *this ) ) {
        for( const proficiency_id &prof : cat->category_proficiencies() ) {
            practice_proficiency( prof, 1_seconds );
        }
    }
    burn_energy_arms( std::min( -50, total_stam + deft_bonus ) );
    add_msg_debug( debugmode::DF_MELEE, "Stamina burn base/total (capped at -50): %d/%d", base_stam,
                   total_stam + deft_bonus );
    reduce_moves_from_attack( forced_movecost, validated_technique ? std::max( 1,
            move_cost ) : move_cost );
    // trigger martial arts on-attack effects
    martial_arts_data->ma_onattack_effects( *this );
    // some things (shattering weapons) can harm the attacking creature.
    check_dead_state( &here );
    did_hit( t );
    if( t.as_character() ) {
        dealt_projectile_attack dp = dealt_projectile_attack();
        t.as_character()->on_hit( &here, this, bodypart_str_id::NULL_ID().id(), 0.0f, &dp );
    }
    cata::lua_platform::dispatch_native_hook(
    "on_creature_melee_attacked", {
        { "attacker", static_cast<const Character *>( this ) },
        { "target", static_cast<const Creature *>( &t ) },
        { "weapon", static_cast<const item *>( &cur_weap ) },
        { "success", hits }
    } );
    return true;
}

int Character::get_base_melee_stamina_cost( const item *weap ) const
{
    return std::min( -50, get_standard_stamina_cost( weap ) );
}

int Character::get_total_melee_stamina_cost( const item *weap ) const
{
    const int mod_sta = get_standard_stamina_cost( weap );
    const int melee = round( get_skill_level( skill_melee ) );
    // Quadrupeds don't mind crouching, squids and slimes hardly care about even being prone
    const int stance_malus = ( is_on_ground() &&
                               !has_flag( json_flag_PSEUDOPOD_GRASP ) ) ? 50 : ( !has_flag( json_flag_PSEUDOPOD_GRASP ) &&
                                   ( !has_effect( effect_natural_stance ) && ( !unarmed_attack() ) ) && is_crouching() ? 20 : 0 );

    float proficiency_multiplier = 1.f;
    for( const weapon_category_id &cat : wielded_weapon_categories( *this ) ) {
        float loss = 0.f;
        for( const proficiency_id &prof : cat->category_proficiencies() ) {
            if( !has_proficiency( prof ) ) {
                continue;
            }
            std::optional<float> bonus = prof->bonus_for( "melee_attack", proficiency_bonus_type::stamina );
            if( !bonus.has_value() ) {
                continue;
            }
            loss += bonus.value();
        }
        proficiency_multiplier = std::clamp( 1.f - loss, 0.f, proficiency_multiplier );
    }

    return std::min<int>( -50, proficiency_multiplier * ( mod_sta + melee - stance_malus ) );
}

