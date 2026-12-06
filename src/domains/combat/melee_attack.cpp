#include "domains/combat/melee.h"
#include "sim/session/viewport_presentation_port.h"

#include "combat_internal.h"

#include "domains/creatures/mounted_charge.h"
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

#include "activities/activity_actor_definitions.h"
#include "domains/character/anatomy.h"
#include "domains/character/bionics.h"
#include "domains/character/body_part_set.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_id.h"
#include "domains/character/character_martial_arts.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "sim/combat/combat_pipeline.h"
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
#include "domains/map/line.h"
#include "sim/scripting/domain_script_port.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_iterator.h"
#include "domains/map/mapdata.h"
#include "domains/character/martialarts.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monattack.h"
#include "domains/creatures/monster.h"
#include "domains/movement/move_mode.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/character/proficiency.h"
#include "domains/combat/projectile.h"
#include "domains/systems/ret_val.h"
#include "domains/creatures/riding_config.h"
#include "domains/systems/rng.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/character/subbodypart.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/combat/weakpoint.h"
#include "domains/systems/weighted_list.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/character/player_control.h"

namespace
{
map &target_map( const Creature &who )
{
    return who.active_map();
}
} // namespace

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
    const int melee_experience = static_cast<int>( std::ceil( ccb::sim::random::range( you.world(),  lo,
                                 hi ) / 2.0 ) );
    ccb::domains::character::practice_combat( you,  skill_melee, melee_experience, training_level );

    float total = 0.f;

    // allocate XP proportional to damage stats
    // Pure unarmed needs a special case because it has 0 weapon damage
    std::map<damage_type_id, int> dmg_vals;
    for( const damage_type &dt : damage_type::get_all() ) {
        if( !dt.melee_only ) {
            continue;
        }
        int dmg = ccb::domains::items::damage_melee( weap,  dt.id );
        if( weap.is_null() && dt.id == damage_bash ) {
            dmg++;
        }
        dmg_vals[dt.id] = dmg;
        total += dmg;
    }

    total = std::max( total, 1.f );

    // Unarmed may deal cut, stab, and bash damage depending on the weapon
    if( !vector->weapon ) {
        ccb::domains::character::practice_combat( you,  skill_unarmed, ccb::sim::random::range( you.world(),
                lo, hi ), training_level );
    } else {
        for( const std::pair<const damage_type_id, int> &dmg : dmg_vals ) {
            if( !dmg.first->skill.is_null() ) {
                const int damage_experience = static_cast<int>(
                                                  std::ceil( dmg.second / total * ccb::sim::random::range( you.world(),  lo, hi ) ) );
                ccb::domains::character::practice_combat( you,  dmg.first->skill, damage_experience, training_level );
            }
        }
    }
}

bool ccb::domains::character::try_break_relax_gas( Character &char_self,  const std::string &msg_success,
                                     const std::string &msg_failure )
{
    const effect &pacify = char_self.get_effect( effect_relax_gas, body_part_mouth.id() );
    if( pacify.is_null() ) {
        return true;
    } else if( ccb::sim::random::chance( char_self.world(),  pacify.get_intensity() ) ) {
        ccb::sim::messages::push( char_self.world(),  m_good, msg_success );
        return true;
    } else {
        char_self.mod_moves( std::max( 0,
                                       pacify.get_intensity() * 10 + ccb::sim::random::range( char_self.world(),  -30, 30 ) ) );
        ccb::sim::messages::push( char_self.world(),  m_bad, msg_failure );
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
        !target_map( *this ).on_matching_stairs( pos_bub(), t.pos_bub() ) &&
        !( body_state_.reach_attacking && validated_technique ) ) {
        return false;
    }

    // Max out recoil & reset aim point
    body_state_.recoil = MAX_RECOIL;
    mind_.last_target_pos = std::nullopt;

    return ccb::domains::character::melee_attack_abstract( *this,  t, allow_special, force_technique, allow_unarmed, forced_movecost,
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

void ccb::domains::character::reduce_moves_from_attack( Character &char_self,  int forced_movecost, int move_cost )
{
    // Weariness handling - 1 / the value, because it returns what % of the normal speed
    // Set the % move speed to the smaller of the modified speed or 100%, to avoid
    // accelerating baseline attack speed if using a non-1 value for EXTRA_EXERCISE
    const float weary_mult = std::min( combat_speed_modifier *
                                       ccb::domains::character::exertion_adjusted_move_multiplier( char_self, 
                                           EXTRA_EXERCISE ),
                                       1.0f );
    char_self.mod_moves( forced_movecost >= 0 ? -forced_movecost : -move_cost * ( 1 / weary_mult ) );
}

namespace
{

bool handle_mounted_mech_melee( Character &char_self, Creature &t, const int forced_movecost,
                                bool &handled_out )
{
    handled_out = false;
    if( !char_self.is_mounted() ) {
        return false;
    }
    monster *const mons = char_self.body_state().mounted_creature.get();
    if( !mons->has_flag( mon_flag_RIDEABLE_MECH ) ) {
        return false;
    }
    handled_out = true;
    if( !mons->check_mech_powered() ) {
        ccb::sim::messages::push( char_self.world(),  m_bad,
                                  _( "The %s has dead batteries and will not move its arms." ),
                                  mons->get_name() );
        return false;
    }
    if( mons->type->has_special_attack( "SMASH" ) &&
        ccb::sim::random::chance( char_self.world(),  3 ) ) {
        ccb::sim::messages::push( char_self.world(),  m_info,
                                  _( "The %s hisses as its hydraulic arm pumps forward!" ),
                                  mons->get_name() );
        mattack::smash_specific( mons, &t );
    } else {
        mons->use_mech_power( 2_kJ );
        mons->melee_attack( t );
    }
    char_self.mod_moves( forced_movecost >= 0 ? -forced_movecost : -mons->type->attack_cost );
    return true;
}

bool confirm_slow_melee_weapon( Character &char_self, const item &cur_weap, const int move_cost )
{
    auto *rt = char_self.world();
    const time_point now = calendar::now( rt );
    if( !rt || rt->primary_character() != &char_self || move_cost <= 300 ||
        now <= char_self.mind().melee_warning_turn ) {
        return true;
    }
    const std::string prompt = string_format(
                                   _( "<color_light_red>Attacking with your %1$s will take a long time.  "
                                      "Are you sure you want to continue?</color>" ),
                                   cur_weap.display_name() );
    const std::vector<ccb::protocol::ChoiceOption> opts = {
        { "YES", _( "Yes" ), true },
        { "NO", _( "No" ), true },
        { "IGNORE", _( "Ignore" ), true }
    };
    const auto *ans = ccb::sim::ChoiceSession::query_active(
                          rt,
                          ccb::protocol::ChoiceSpec::select_one( "melee::slow_weapon_warning", prompt, opts ) );
    if( ans == nullptr || ans->cancelled || ans->selected_id.empty() || ans->selected_id == "NO" ) {
        return false;
    }
    if( ans->selected_id == "IGNORE" &&
        ( char_self.mind().melee_warning_turn == calendar::turn_zero ||
          char_self.mind().melee_warning_turn <= now ) ) {
        char_self.mind().melee_warning_turn = now + 50_turns;
    }
    return true;
}

void resolve_melee_miss( Character &char_self, map &here, Creature &t, item_location &cur_weapon,
                         const item &cur_weap, const bool can_train_melee,
                         const int skill_training_cap, const bool has_validated_technique,
                         int &move_cost )
{
    const int stumble_pen = stumble( char_self, cur_weapon );
    sfx::generate_melee_sound( here.world(), cur_weap, char_self.pos_bub(), t.pos_bub(), false,
                               false );
    const ma_technique miss_recovery =
        char_self.progression().martial_arts_data->get_miss_recovery( char_self );
    Character *const player_character = char_self.world() != nullptr ? char_self.world()->primary_character() : nullptr;
    const ccb::sim::WorldRuntime *const w = char_self.world();
    if( &char_self == player_character ) {
        if( ccb::sim::random::chance( w,  2 ) ) {
            const std::string reason_for_miss = ccb::domains::character::get_miss_reason( char_self );
            if( !reason_for_miss.empty() ) {
                ccb::sim::messages::push( w, reason_for_miss );
            }
        }
        if( miss_recovery.id != tec_none ) {
            ccb::sim::messages::push( w, miss_recovery.avatar_message.translated(), t.disp_name() );
        } else if( stumble_pen >= 60 ) {
            ccb::sim::messages::push( w, m_bad, _( "You miss and stumble with the momentum." ) );
        } else if( stumble_pen >= 10 ) {
            ccb::sim::messages::push( w, _( "You swing wildly and miss." ) );
        } else {
            ccb::sim::messages::push( w, _( "You miss." ) );
        }
    } else if( player_character != nullptr && player_character->sees( here, char_self ) ) {
        if( miss_recovery.id != tec_none ) {
            char_self.add_msg_if_npc( miss_recovery.npc_message.translated(), t.disp_name() );
        } else if( stumble_pen >= 60 ) {
            ccb::sim::messages::push( w,
                                      _( "%s misses and stumbles with the momentum." ), char_self.get_name() );
        } else if( stumble_pen >= 10 ) {
            ccb::sim::messages::push( w, _( "%s swings wildly and misses." ),
                                      char_self.get_name() );
        } else {
            ccb::sim::messages::push( w, _( "%s misses." ), char_self.get_name() );
        }
    }
    if( can_train_melee ) {
        t.times_combatted_player++;
        melee_train( char_self, 2, std::min( 5, skill_training_cap ), skill_training_cap, cur_weap,
                     attack_vector_id::NULL_ID() );
    }
    move_cost = ccb::sim::combat::DamagePlan::melee_miss_move_cost(
                    move_cost, stumble_pen, miss_recovery.id != tec_none );
    char_self.progression().martial_arts_data->ma_onmiss_effects( char_self );
    if( has_validated_technique ) {
        t.on_missed_technique_attack( char_self );
    }
}

void apply_melee_venom_traits( Character &char_self, Creature &t, const item_location &cur_weapon,
                               const dealt_damage_instance &dealt_special_dam )
{
    bool has_edged_damage = false;
    for( const damage_type &dt : damage_type::get_all() ) {
        if( dt.melee_only && dt.edged && dealt_special_dam.type_damage( dt.id ) > 0 ) {
            has_edged_damage = true;
            break;
        }
    }
    if( !has_edged_damage && ( cur_weapon || !has_edged_damage ) ) {
        return;
    }
    if( char_self.has_trait( trait_POISONOUS ) ) {
        t.apply_character_venom( false );
        if( t.is_immune_effect( effect_venom_player1 ) ) {
            char_self.add_msg_if_player( m_bad, _( "The %s is not affected by your venom" ), t.disp_name() );
        } else {
            char_self.add_msg_if_player( m_good, _( "You poison %s!" ), t.disp_name() );
            if( ccb::sim::random::ratio( char_self.world(),  1, 10 ) ) {
                t.add_effect( effect_stunned, 1_turns );
            }
        }
    } else if( char_self.has_trait( trait_POISONOUS2 ) ) {
        t.apply_character_venom( true );
        if( t.is_immune_effect( effect_venom_player2 ) ) {
            char_self.add_msg_if_player( m_bad, _( "The %s is not affected by your venom" ), t.disp_name() );
        } else {
            char_self.add_msg_if_player( m_good, _( "You inject your venom into %s!" ), t.disp_name() );
            if( ccb::sim::random::ratio( char_self.world(),  1, 4 ) ) {
                t.add_effect( effect_stunned, 1_turns );
            }
        }
    }
}

ccb::sim::combat::DamageCommit resolve_melee_hit(
    Character &char_self, map &here, Creature &t, item_location &cur_weapon, item &cur_weap,
    const ccb::sim::combat::HitRoll &hit_roll, const bool allow_special,
    const matec_id &force_technique,
    const std::optional<std::tuple<matec_id, attack_vector_id, sub_bodypart_str_id>> &validated_technique,
    const bool can_train_melee, const int skill_training_cap, int &move_cost )
{
    ccb::sim::combat::DamageCommit commit;
    commit.kind = ccb::sim::combat::CombatKind::melee;
    commit.critical = hit_roll.critical;
    melee::melee_stats.hit_count += 1;
    Character *const player_character = here.world() != nullptr ? here.world()->primary_character() : nullptr;
    const bool seen = player_character != nullptr && player_character->sees( here, t );
    if( hit_roll.critical ) {
        melee::melee_stats.actual_crit_count += 1;
    }
    const bodypart_id &target_bp = t.select_body_part( -1, -1, char_self.can_attack_high(),
                                   hit_roll.hit_spread );
    commit.body_part_id = target_bp.id().str();

    std::tuple<matec_id, attack_vector_id, sub_bodypart_str_id> attack;
    if( validated_technique ) {
        attack = *validated_technique;
    } else if( !force_technique.str().empty() ) {
        attack = std::make_tuple( force_technique, attack_vector_id::NULL_ID(),
                                  sub_bodypart_str_id::NULL_ID() );
    } else if( allow_special ) {
        attack = char_self.pick_technique( t, cur_weapon, hit_roll.critical, false, false );
    } else {
        attack = std::make_tuple( tec_none, attack_vector_id::NULL_ID(), sub_bodypart_str_id::NULL_ID() );
    }
    matec_id attack_id;
    attack_vector_id vector_id;
    sub_bodypart_str_id contact_area;
    std::tie( attack_id, vector_id, contact_area ) = attack;
    commit.technique_id = attack_id.str();

    if( contact_area != sub_bodypart_str_id::NULL_ID() && vector_id->armor_bonus ) {
        item *worn_weap = char_self.inventory_state().worn.current_unarmed_weapon( contact_area );
        cur_weapon = worn_weap ? item_location( char_self, worn_weap ) : item_location();
        cur_weap = cur_weapon ? *cur_weapon : null_item_reference();
        add_msg_debug( debugmode::DF_MELEE, "Vector allows armor damage calculation, chosen weapon %s",
                       cur_weap.display_name() );
    }

    damage_instance d;
    ccb::domains::character::roll_all_damage(
        char_self, hit_roll.critical, d, false, cur_weap, vector_id, contact_area, &t, target_bp );
    practice_mounted_melee( char_self, cur_weap );

    const double stance_mult = ccb::sim::combat::DamagePlan::melee_stance_multiplier(
                                   ccb::domains::items::reach_range( cur_weap, char_self ).first > 1 &&
                                   !char_self.body_state().reach_attacking &&
                                   cur_weap.has_flag( flag_POLEARM ),
                                   char_self.is_on_ground(),
                                   char_self.is_crouching(),
                                   char_self.has_effect( effect_natural_stance ),
                                   char_self.unarmed_attack(),
                                   char_self.has_flag( json_flag_PSEUDOPOD_GRASP ) );
    if( stance_mult != 1.0 ) {
        d.mult_damage( stance_mult );
    }

    const ma_technique &technique = attack_id.obj();
    if( technique.id != tec_none ) {
        char_self.perform_technique( technique, t, d, move_cost, cur_weapon );
    }

    if( ccb::domains::character::has_active_bionic( char_self, bio_cqb ) &&
        !char_self.progression().martial_arts_data->knows_selected_style() ) {
        const int learn_boost = char_self.has_flag( json_flag_CBQ_LEARN_BONUS ) ? 2 : 1;
        if( ccb::sim::random::chance( player_character != nullptr ? player_character->world() :
                                      char_self.world(),
                                      ( 1400 - ( char_self.get_int() * 50 ) ) / learn_boost ) ) {
            const ccb::sim::WorldRuntime *const rt = char_self.world();
            const bool ctrl = rt && rt->controls() ? rt->controls()->controlled( char_self )
                              : char_self.has_native_player_control();
            char_self.progression().martial_arts_data->learn_current_style_CQB( ctrl, rt );
        }
    }

    if( !t.is_dead_state() ) {
        std::string specialmsg;
        if( !t.is_hallucination() ) {
            specialmsg = ccb::domains::character::melee_special_effects( char_self, t, d, cur_weap );
        }
        dealt_damage_instance dealt_dam;
        dealt_damage_instance dealt_special_dam;
        if( allow_special ) {
            ccb::domains::character::perform_special_attacks( char_self, t, dealt_special_dam );
        }
        weakpoint_attack wp_atk;
        wp_atk.weapon = &cur_weap;
        t.deal_melee_hit( &char_self, hit_roll.hit_spread, hit_roll.critical, d, dealt_dam, wp_atk,
                          &target_bp );
        apply_melee_venom_traits( char_self, t, cur_weapon, dealt_special_dam );

        commit.quiet = char_self.is_quiet();
        if( !commit.quiet ) {
            commit.noise_volume = char_self.enchantment_cache->modify_value(
                                      enchant_vals::mod::ATTACK_NOISE, 8 );
            sounds::sound( char_self.world(), char_self.pos_bub(), commit.noise_volume, sounds::sound_t::combat,
                           _( "whack!" ) );
        }
        t.emit_melee_hit_sfx( cur_weap, char_self.pos_bub() );
        commit.dealt_damage = dealt_dam.total_damage();
        melee::melee_stats.damage_amount += commit.dealt_damage;

        if( can_train_melee ) {
            t.times_combatted_player++;
            melee_train( char_self, 5, std::min( 10, skill_training_cap ), skill_training_cap, cur_weap,
                         vector_id );
        }
        if( seen || ( player_character != nullptr && player_character->sees( here, t ) ) ) {
            std::string message = melee_message( technique, char_self, dealt_dam );
            player_hit_message( &char_self, message, t, commit.dealt_damage, hit_roll.critical,
                                technique.id != tec_none, dealt_dam.wp_hit );
        } else {
            char_self.add_msg_player_or_npc( m_good, _( "You hit something." ),
                                             _( "<npcname> hits something." ) );
        }
        if( !specialmsg.empty() ) {
            char_self.add_msg_if_player( m_neutral, specialmsg );
        }
        if( hit_roll.critical ) {
            char_self.progression().martial_arts_data->ma_oncrit_effects( char_self );
        }
    }

    t.check_dead_state( &here );
    commit.target_killed = t.is_dead_state();
    if( commit.target_killed ) {
        char_self.progression().martial_arts_data->ma_onkill_effects( char_self );
    }
    if( !t.is_hallucination() ) {
        ccb::domains::character::handle_melee_wear( char_self, cur_weapon );
    }
    return commit;
}

void finalize_melee_attack_costs_and_events(
    Character &char_self, map &here, Creature &t, const item &cur_weap,
    const ccb::sim::combat::HitRoll &hit_roll, ccb::sim::combat::DamageCommit &commit,
    const int forced_movecost, const int move_cost, const bool has_validated_technique )
{
    const int deft_bonus = !hit_roll.hit && char_self.has_trait( trait_DEFT ) ? 50 : 0;
    const int base_stam = ccb::domains::character::get_base_melee_stamina_cost( char_self );
    const int total_stam = char_self.enchantment_cache->modify_value(
                               enchant_vals::mod::MELEE_STAMINA_CONSUMPTION,
                               ccb::domains::character::get_total_melee_stamina_cost( char_self ) );

    for( const weapon_category_id &cat : wielded_weapon_categories( char_self ) ) {
        for( const proficiency_id &prof : cat->category_proficiencies() ) {
            char_self.practice_proficiency( prof, 1_seconds );
        }
    }
    ccb::domains::character::burn_energy_arms( char_self, std::min( -50, total_stam + deft_bonus ) );
    add_msg_debug( debugmode::DF_MELEE, "Stamina burn base/total (capped at -50): %d/%d", base_stam,
                   total_stam + deft_bonus );
    ccb::domains::character::reduce_moves_from_attack(
        char_self, forced_movecost, has_validated_technique ? std::max( 1, move_cost ) : move_cost );
    char_self.progression().martial_arts_data->ma_onattack_effects( char_self );
    char_self.check_dead_state( &here );
    ccb::domains::character::did_hit( char_self, t );
    t.on_after_character_melee( here, char_self );

    if( ccb::sim::combat::default_combat_event_bus().subscriber_count() > 0 ) {
        ccb::sim::combat::CombatEvent ev;
        ev.kind = hit_roll.hit ? ccb::sim::combat::CombatEventKind::attack_hit
                  : ccb::sim::combat::CombatEventKind::attack_missed;
        ev.hit = hit_roll;
        commit.attacker = ccb::protocol::entity_ref::from_character( char_self.getID().get_value() );
        commit.weapon_id = cur_weap.is_null() ? std::string() : cur_weap.typeId().str();
        commit.moves_spent = move_cost;
        ev.commit = commit;
        ccb::sim::combat::default_combat_event_bus().publish( ev );
    }

    ccb::sim::scripting::domain_script_port( char_self.world() ).dispatch_native_hook(
    "on_creature_melee_attacked", {
        { "attacker", static_cast<const Character *>( &char_self ) },
        { "target", static_cast<const Creature *>( &t ) },
        { "weapon", static_cast<const item *>( &cur_weap ) },
        { "success", hit_roll.hit }
    } );
}

} // namespace

bool ccb::domains::character::melee_attack_abstract( Character &char_self, Creature &t,
        bool allow_special, const matec_id &force_technique, bool allow_unarmed,
        int forced_movecost,
        const std::optional<std::tuple<matec_id, attack_vector_id, sub_bodypart_str_id>>
        &validated_technique )
{
    map &here = target_map( char_self );
    if( t.is_underwater() &&
        here.has_flag( ter_furn_flag::TFLAG_SWIM_UNDER, t.pos_bub( here ) ) ) {
        char_self.add_msg_if_player( m_info, _( "You can't reach that through the solid surface." ) );
        return false;
    }
    if( !ccb::domains::character::enough_working_legs( char_self ) &&
        !ccb::domains::character::movement_mode_is( char_self, move_mode_prone ) ) {
        char_self.add_msg_if_player( m_bad, _( "Your broken legs cannot hold you and you fall down." ) );
        char_self.set_movement_mode( move_mode_prone );
        return false;
    }

    char_self.recalculate_enchantment_cache();
    melee::melee_stats.attack_count += 1;

    float attack_roll = char_self.hit_roll();
    if( validated_technique ) {
        attack_roll += std::get<0>( *validated_technique )->hit_bonus( char_self );
    } else if( force_technique.is_valid() ) {
        attack_roll += force_technique->hit_bonus( char_self );
    }
    const int hit_spread = t.deal_melee_attack( &char_self, attack_roll );
    ccb::sim::session::draw_creature_attack( char_self, t );
    if( !( t.world() != nullptr && t.world()->controls() != nullptr &&
           t.world()->controls()->controlled( t ) ) ) {
        t.add_effect( effect_hit_by_player, 10_minutes );
    }
    bool mech_handled = false;
    const bool mech_result = handle_mounted_mech_melee( char_self, t, forced_movecost, mech_handled );
    if( mech_handled ) {
        return mech_result;
    }
    ccb::domains::character::set_activity_level( char_self, EXTRA_EXERCISE );
    item_location cur_weapon = allow_unarmed ? char_self.used_weapon() : char_self.get_wielded_item();
    item cur_weap = cur_weapon ? *cur_weapon : null_item_reference();

    int move_cost = char_self.attack_speed( cur_weap );
    if( ccb::domains::items::attack_time( cur_weap, char_self ) > move_cost * 20 ) {
        ccb::sim::messages::push( char_self.world(), m_bad,
                                  _( "This weapon is too unwieldy to attack with!" ) );
        return false;
    }
    if( !confirm_slow_melee_weapon( char_self, cur_weap, move_cost ) ) {
        return false;
    }
    const bool hits = hit_spread >= 0;
    const int skill_training_cap = t.emit_character_melee_attack_event( char_self, cur_weap.typeId(), hits );
    const bool can_train_melee = !ccb::domains::character::has_active_bionic( char_self, bio_cqb ) &&
                                 !t.is_hallucination() &&
                                 !t.has_flag( json_flag_CANNOT_MOVE ) &&
                                 !t.has_flag( json_flag_CANNOT_TAKE_DAMAGE ) &&
                                 t.times_combatted_player <= 100;

    const bool critical_hit = hits &&
                              ccb::domains::character::scored_crit( char_self, t.dodge_roll(), cur_weap );
    const ccb::sim::combat::HitRoll hit_roll =
        ccb::sim::combat::HitRoll::from_melee( hit_spread, critical_hit );
    ccb::sim::combat::DamageCommit commit;
    if( !hit_roll.hit ) {
        resolve_melee_miss( char_self, here, t, cur_weapon, cur_weap, can_train_melee,
                            skill_training_cap, validated_technique.has_value(), move_cost );
    } else {
        commit = resolve_melee_hit( char_self, here, t, cur_weapon, cur_weap, hit_roll,
                                    allow_special, force_technique, validated_technique,
                                    can_train_melee, skill_training_cap, move_cost );
    }

    finalize_melee_attack_costs_and_events( char_self, here, t, cur_weap, hit_roll, commit,
                                            forced_movecost, move_cost, validated_technique.has_value() );
    return true;
}

int ccb::domains::character::get_base_melee_stamina_cost( const Character &char_self,  const item *weap )
{
    return std::min( -50, ccb::domains::character::get_standard_stamina_cost( char_self,  weap ) );
}

int ccb::domains::character::get_total_melee_stamina_cost( const Character &char_self,  const item *weap )
{
    const int mod_sta = ccb::domains::character::get_standard_stamina_cost( char_self,  weap );
    const int melee = round( char_self.get_skill_level( skill_melee ) );
    // Quadrupeds don't mind crouching, squids and slimes hardly care about even being prone
    const int stance_malus = ( char_self.is_on_ground() &&
                               !char_self.has_flag( json_flag_PSEUDOPOD_GRASP ) ) ? 50 : ( !char_self.has_flag( json_flag_PSEUDOPOD_GRASP ) &&
                                   ( !char_self.has_effect( effect_natural_stance ) && ( !char_self.unarmed_attack() ) ) && char_self.is_crouching() ? 20 : 0 );

    float proficiency_multiplier = 1.f;
    for( const weapon_category_id &cat : wielded_weapon_categories( char_self ) ) {
        float loss = 0.f;
        for( const proficiency_id &prof : cat->category_proficiencies() ) {
            if( char_self.has_proficiency( prof ) ) {
                if( const auto bonus = prof->bonus_for( "melee_attack", proficiency_bonus_type::stamina ) ) {
                    loss += *bonus;
                }
            }
        }
        proficiency_multiplier = std::clamp( 1.f - loss, 0.f, proficiency_multiplier );
    }

    return std::min<int>( -50, proficiency_multiplier * ( mod_sta + melee - stance_malus ) );
}

int Creature::emit_character_melee_attack_event( Character &, const itype_id &, bool )
{
    return MAX_SKILL;
}

int monster::emit_character_melee_attack_event( Character &attacker, const itype_id &weapon,
        const bool hits )
{
    if( world() != nullptr && world()->events() != nullptr ) {
        cata::event e = cata::event::make<event_type::character_melee_attacks_monster>(
                            attacker.getID(), weapon, hits, type->id );
        world()->events()->send_with_talker( &attacker, this, e );
    }
    return type->melee_training_cap;
}

int Character::emit_character_melee_attack_event( Character &attacker, const itype_id &weapon,
        const bool hits )
{
    if( world() != nullptr && world()->events() != nullptr ) {
        cata::event e = cata::event::make<event_type::character_melee_attacks_character>(
                            attacker.getID(), weapon, hits, getID(), get_name() );
        world()->events()->send_with_talker( &attacker, this, e );
    }
    return MAX_SKILL;
}

void Creature::apply_character_venom( const bool strong )
{
    add_effect( effect_venom_dmg, strong ? 15_minutes : 10_minutes );
    if( strong ) {
        add_effect( effect_venom_weaken, 5_minutes );
    }
}

void monster::apply_character_venom( const bool strong )
{
    add_effect( strong ? effect_venom_player2 : effect_venom_player1, 1_minutes );
}

void Creature::emit_melee_hit_sfx( const item &weapon, const tripoint_bub_ms &attacker_pos ) const
{
    sfx::generate_melee_sound( world(), weapon, attacker_pos, pos_bub(), true, false, "flesh" );
}

void monster::emit_melee_hit_sfx( const item &weapon, const tripoint_bub_ms &attacker_pos ) const
{
    sfx::generate_melee_sound( world(), weapon, attacker_pos, pos_bub(), true, true,
                               made_of( material_steel ) ? "steel" : "flesh" );
}

void Character::on_after_character_melee( map &here, Character &attacker )
{
    dealt_projectile_attack dp = dealt_projectile_attack();
    on_hit( &here, &attacker, bodypart_str_id::NULL_ID().id(), 0.0f, &dp );
}

