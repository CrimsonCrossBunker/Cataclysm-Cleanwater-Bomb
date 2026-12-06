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
#include "sim/scripting/domain_script_port.h"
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
#include "domains/character/player_control.h"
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
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/map/map_vehicle_ops.h"


static const bionic_id bio_ods( "bio_ods" );
static const bionic_id bio_uncanny_dodge( "bio_uncanny_dodge" );
static const damage_type_id damage_bash( "bash" );
static const damage_type_id damage_cut( "cut" );
static const damage_type_id damage_electric( "electric" );
static const damage_type_id damage_stab( "stab" );
static const efftype_id effect_blind( "blind" );
static const efftype_id effect_downed( "downed" );
static const efftype_id effect_fearparalyze( "fearparalyze" );
static const efftype_id effect_narcosis( "narcosis" );
static const efftype_id effect_stumbled_into_invisible( "stumbled_into_invisible" );
static const efftype_id effect_stunned( "stunned" );
static const efftype_id effect_winded( "winded" );
static const json_character_flag json_flag_CANNOT_MOVE( "CANNOT_MOVE" );
static const json_character_flag json_flag_UNCANNY_DODGE( "UNCANNY_DODGE" );
static const material_id material_flesh( "flesh" );
static const material_id material_hflesh( "hflesh" );
static const skill_id skill_dodge( "dodge" );
static const skill_id skill_melee( "melee" );
static const trait_id trait_CF_HAIR( "CF_HAIR" );
static const trait_id trait_CLUMSY( "CLUMSY" );
static const trait_id trait_DEFT( "DEFT" );
static const trait_id trait_PROF_SKATER( "PROF_SKATER" );
static const trait_id trait_QUILLS( "QUILLS" );
static const trait_id trait_SPINES( "SPINES" );
static const trait_id trait_THORNS( "THORNS" );
static const std::string player_base_stamina_burn_rate( "PLAYER_BASE_STAMINA_BURN_RATE" );

void Character::mod_free_dodges( int added )
{
    num_free_dodges += added;
}

int Character::get_dodges_left() const
{
    return body_state_.dodges_left;
}

void ccb::domains::character::set_dodges_left( Character &char_self,  int dodges )
{
    char_self.body_state().dodges_left = dodges;
}

void ccb::domains::character::mod_dodges_left( Character &char_self,  int mod )
{
    char_self.body_state().dodges_left += mod;
}

int ccb::domains::character::get_free_dodges_left( const Character &char_self )
{
    return char_self.body_state().free_dodges_left;
}

void ccb::domains::character::set_free_dodges_left( Character &char_self,  int dodges )
{
    char_self.body_state().free_dodges_left = dodges;
}

void ccb::domains::character::mod_free_dodges_left( Character &char_self,  int mod )
{
    char_self.body_state().free_dodges_left += mod;
}

void ccb::domains::character::consume_dodge_attempts( Character &char_self )
{
    if( char_self.get_dodges_left() > 0 ) {
        ccb::domains::character::mod_dodges_left( char_self,  -1 );
    }
}

ret_val<void> ccb::domains::character::can_try_dodge( const Character &char_self,  bool ignore_dodges_left )
{
    //If we're asleep or busy we can't dodge
    if( char_self.in_sleep_state() || char_self.has_effect( effect_narcosis ) ||
        char_self.has_effect( effect_winded ) || char_self.has_effect( effect_fearparalyze ) || char_self.is_driving() ||
        char_self.has_flag( json_flag_CANNOT_MOVE ) ) {
        add_msg_debug( debugmode::DF_MELEE, "Unable to dodge (sleeping, winded, or driving)" );
        return ret_val<void>::make_failure();
    }
    //If stamina is too low we can't dodge
    if( ccb::domains::character::get_stamina_dodge_modifier( char_self ) <= 0.11 ) {
        add_msg_debug( debugmode::DF_MELEE, "Stamina too low to dodge.  Stamina: %d", char_self.get_stamina() );
        add_msg_debug( debugmode::DF_MELEE, "Stamina dodge modifier: %f", ccb::domains::character::get_stamina_dodge_modifier( char_self ) );
        const bool controlled = char_self.world() != nullptr && char_self.world()->controls() != nullptr ?
                                char_self.world()->controls()->controlled( char_self ) :
                                char_self.has_native_player_control();
        return ret_val<void>::make_failure( controlled ? _( "Your stamina is too low to attempt to dodge." )
                                            :
                                            _( "<npcname>'s stamina is too low to attempt to dodge." ) );
    }
    // Ensure no attempt to dodge without sources of extra dodges, eg martial arts
    if( char_self.get_dodges_left() <= 0 && !ignore_dodges_left ) {
        add_msg_debug( debugmode::DF_MELEE, "No remaining dodge attempts" );
        return ret_val<void>::make_failure();
    }
    return ret_val<void>::make_success();
}

float ccb::domains::character::get_stamina_dodge_modifier( const Character &char_self )
{
    const double stamina = char_self.get_stamina();
    const double stamina_min = char_self.get_stamina_max() * 0.1;
    const double stamina_max = char_self.get_stamina_max() * 0.9;
    const double stamina_logistic = 1.0 - logarithmic_range( stamina_min, stamina_max, stamina );
    return stamina_logistic;
}



void Character::on_try_dodge()
{
    ret_val<void> can_dodge = ccb::domains::character::can_try_dodge( *this );
    if( !can_dodge.success() ) {
        ccb::sim::messages::push( world(),  m_bad, can_dodge.c_str() );
        return;
    }

    // Each attempt consumes an available dodge
    ccb::domains::character::consume_dodge_attempts( *this );

    add_msg_debug( debugmode::DF_MELEE,
                   "Dodging with %d total dodges, %d total free dodges, %d free dodges left",
                   get_num_dodges(), get_num_free_dodges(), ccb::domains::character::get_free_dodges_left( *this ) );

    if( ccb::domains::character::get_free_dodges_left( *this ) > 0 ) {
        ccb::domains::character::mod_free_dodges_left( *this,  -1 );
    } else {
        const int base_burn_rate = options_manager::get_option<int>( world() != nullptr ? world()->options() :
                                   nullptr, player_base_stamina_burn_rate );
        const float dodge_skill_modifier = ( 20.0f - get_skill_level( skill_dodge ) ) / 20.0f;
        ccb::domains::character::burn_energy_legs( *this,  - std::floor( static_cast<float>( base_burn_rate ) * 6.0f *
                                        dodge_skill_modifier ) );
        ccb::domains::character::set_activity_level( *this,  EXTRA_EXERCISE );
    }
}

void Character::on_dodge( Creature *source, float difficulty, float training_level )
{
    // Make sure we're not practicing dodge in situation where we can't dodge
    // We can ignore dodges_left because it was already checked in get_dodge()
    if( !ccb::domains::character::can_try_dodge( *this,  true ).success() ) {
        return;
    }

    // dodging throws of our aim unless we are either skilled at dodging or using a small weapon
    if( is_armed() && inventory_.weapon.is_gun() ) {
        body_state_.recoil += std::max( inventory_.weapon.volume() / 250_ml - get_skill_level(
                                            skill_dodge ), 0.0f ) * ccb::sim::random::range( ( source != nullptr ? source->world() : nullptr ),
                                                    0,
                                                    100 );
        body_state_.recoil = std::min( MAX_RECOIL, body_state_.recoil );
    }

    difficulty = std::max( difficulty, 0.0f );

    // If training_level is set, treat that as the difficulty instead
    if( training_level != 0.0f ) {
        difficulty = training_level;
    }

    if( source && source->times_combatted_player <= 100 ) {
        source->times_combatted_player++;
        ccb::domains::character::practice_combat( *this,  skill_dodge, difficulty * 2, difficulty );
    }
    progression_.martial_arts_data->ma_ondodge_effects( *this );

    progression_.magic->break_channeling( *this );

    // For adjacent attackers check for techniques usable upon successful dodge
    if( source && square_dist( pos_bub(), source->pos_bub() ) == 1 ) {
        matec_id tec = std::get<0>( pick_technique( *source, used_weapon(), false, true, false ) );

        if( tec != tec_none && !is_dead_state() ) {
            if( get_stamina() < get_stamina_max() / 3 ) {
                ccb::sim::messages::push( ( source != nullptr ? source->world() : nullptr ),  m_bad,
                                          _( "You try to counterattack, but you are too exhausted!" ) );
            } else {
                melee_attack( *source, false, tec );
            }
        }
    }
    ccb::sim::scripting::domain_script_port( world() ).dispatch_native_hook(
    "on_creature_dodged", {
        { "creature", static_cast<const Character *>( this ) },
        { "source", static_cast<const Creature *>( source ) },
        { "difficulty", static_cast<double>( difficulty ) }
    } );
}

float Character::get_melee() const
{
    return get_skill_level( skill_melee );
}

bool Character::uncanny_dodge()
{
    map &here = active_map();

    const units::energy trigger_cost = bio_uncanny_dodge->power_trigger;

    const bool can_dodge_bio = get_power_level() >= trigger_cost &&
                               ccb::domains::character::has_active_bionic( *this,  bio_uncanny_dodge );
    const bool can_dodge_stam = get_stamina() >= 300 && ( ccb::domains::character::has_trait_flag( *this,  json_flag_UNCANNY_DODGE ) ||
        has_effect_with_flag( json_flag_UNCANNY_DODGE ) );
    const bool can_dodge_both = get_power_level() >= ( trigger_cost / 2 ) &&
                                ccb::domains::character::has_active_bionic( *this,  bio_uncanny_dodge ) &&
                                get_stamina() >= 150 && ccb::domains::character::has_trait_flag( *this,  json_flag_UNCANNY_DODGE );

    if( !( can_dodge_bio || can_dodge_stam || can_dodge_both ) ) {
        return false;
    }
    tripoint_bub_ms adjacent{ ccb::domains::character::adjacent_tile( *this ) };

    const optional_vpart_position veh_part = here.veh_at( pos_bub( here ) );
    if( body_state_.in_vehicle && veh_part && veh_part.avail_part_with_feature( "SEATBELT" ) ) {
        return false;
    }

    //uncanny dodge triggered in car and wasn't secured by seatbelt
    if( body_state_.in_vehicle && veh_part ) {
        ccb::domains::maps::unboard_vehicle( here,  pos_bub( here ) );
    }
    if( adjacent.xy() != pos_bub().xy() ) {
        set_pos_bub_only( here, adjacent );

        //landed in a vehicle tile
        if( here.veh_at( pos_bub( here ) ) ) {
            ccb::domains::maps::board_vehicle( here,  pos_bub( here ), this );
        }

        add_msg_player_or_npc( _( "Time seems to slow down, and you instinctively dodge!" ),
                               _( "<npcname> dodges… so fast!" ) );

        if( can_dodge_both ) {
            ccb::domains::character::mod_power_level( *this,  -trigger_cost / 2 );
            ccb::domains::character::burn_energy_legs( *this,  -150 );
        } else if( can_dodge_bio ) {
            ccb::domains::character::mod_power_level( *this,  -trigger_cost );
        } else if( can_dodge_stam ) {
            ccb::domains::character::burn_energy_legs( *this,  -300 );
        }
        return true;
    }
    add_msg_player_or_npc( _( "You try to dodge, but there's no room!" ),
                           _( "<npcname> tries to dodge, but there's no room!" ) );
    return false;
}

bool Character::check_avoid_friendly_fire() const
{
    double chance = enchantment_cache->modify_value( enchant_vals::mod::AVOID_FRIENDRY_FIRE, 0.0 );
    return ccb::sim::random::range( world(),  0, 99 ) < chance * 100.0;
}


std::pair<bodypart_id, int> ccb::domains::character::best_part_to_smash( const Character &char_self )
{
    std::pair<bodypart_id, int> best_part_to_smash = {bodypart_str_id::NULL_ID().id(), 0};
    int tmp_bash_armor = 0;
    for( const bodypart_id &bp : char_self.get_all_body_parts() ) {
        tmp_bash_armor += char_self.inventory_state().worn.damage_resist( damage_bash, bp );
        for( const trait_id &mut : ccb::domains::character::get_functioning_mutations( char_self ) ) {
            const resistances &res = mut->damage_resistance( bp );
            tmp_bash_armor += std::floor( res.type_resist( damage_bash ) );
        }
        if( tmp_bash_armor > best_part_to_smash.second ) {
            best_part_to_smash = {bp, tmp_bash_armor};
        }
    }

    if( !best_part_to_smash.first.obj().main_part.is_empty() ) {
        best_part_to_smash = {best_part_to_smash.first.obj().main_part, best_part_to_smash.second};
    }

    return best_part_to_smash;
}

std::map<damage_type_id, int> Character::smash_ability() const
{
    int bonus = 0;
    std::map<damage_type_id, int> ret;
    ///\EFFECT_STR and SMASH_BONUS increase smashing capability
    bonus += ccb::domains::character::get_arm_str( *this );
    bonus += enchantment_cache->get_value_add( enchant_vals::mod::SMASH_BONUS );
    if( is_mounted() ) {
        auto *mon = body_state_.mounted_creature.get();
        bonus += mon->mech_str_addition() + mon->type->melee_dice * mon->type->melee_sides;
    } else if( get_wielded_item() ) {
        for( const damage_unit &dam : ccb::domains::items::base_damage_melee( *(get_wielded_item()) ) ) {
            int damage = enchantment_cache->modify_melee_damage( dam.type, dam.amount );
            damage = calculate_by_enchantment( damage, enchant_vals::mod::MELEE_DAMAGE, true );
            // add strength
            damage += bonus * dam.type->bash_conversion_factor;
            if( damage > 0 ) {
                ret[dam.type] = damage;
            }
        }
        return ret;
    }

    int damage = 0;
    if( !has_weapon() ) {
        std::pair<bodypart_id, int> best_part = ccb::domains::character::best_part_to_smash( *this );
        const int min_ret = bonus * best_part.first->smash_efficiency;
        const int max_ret = bonus * ( 1.0f + best_part.first->smash_efficiency );
        damage = std::min( best_part.second + min_ret, max_ret );
    }
    ret[damage_bash] = calculate_by_enchantment( damage, enchant_vals::mod::MELEE_DAMAGE, true );

    return ret;
}

const std::vector<material_id> Character::fleshy = { material_flesh, material_hflesh };
bool Character::made_of( const material_id &m ) const
{
    // TODO: check for mutations that change this.
    return std::find( fleshy.begin(), fleshy.end(), m ) != fleshy.end();
}
bool Character::made_of_any( const std::set<material_id> &ms ) const
{
    // TODO: check for mutations that change this.
    return std::any_of( fleshy.begin(), fleshy.end(), [&ms]( const material_id & e ) {
        return ms.count( e );
    } );
}



void ccb::domains::character::passive_absorb_hit( const Character &char_self,  const bodypart_id &bp, damage_unit &du )
{
    // >0 check because some mutations provide negative armor
    // Thin skin check goes before subdermal armor plates because SUBdermal
    if( du.amount > 0.0f ) {
        du.amount -= ccb::domains::character::mutation_armor( char_self,  bp, du );
        du.amount -= bp->damage_resistance( du );
    }
    du.amount -= ccb::domains::character::bionic_armor_bonus( char_self,  bp, du.type ); //Check for passive armor bionics
    du.amount -= char_self.mabuff_armor_bonus( du.type );
    du.amount = std::max( 0.0f, du.amount );
}

void ccb::domains::character::did_hit( Character &char_self,  Creature &target )
{
    char_self.enchantment_cache->cast_hit_you( char_self, target );
}

void monster::on_missed_invisible_target( const Creature &target )
{
    if( has_effect( effect_stumbled_into_invisible ) ) {
        stumble_invis( target, false );
    }
}

void Character::on_hit( map *here, Creature *source, bodypart_id bp_hit,
                        float /*difficulty*/, dealt_projectile_attack const *const proj )
{
    check_dead_state( here );
    if( source == nullptr || proj != nullptr ) {
        return;
    }

    // Creature attacking an invisible player will remain aware of their location as long as they keep hitting something
    if( world() != nullptr && world()->controls() != nullptr ?
        world()->controls()->controlled( *this ) : has_native_player_control() ) {
        source->on_missed_invisible_target( *this );
    }

    on_attacked( *source );

    const units::energy trigger_cost_base = bio_ods->power_trigger;
    if( ccb::domains::character::has_active_bionic( *this,  bio_ods ) && get_power_level() > ( 5 * trigger_cost_base ) ) {
        add_msg_player_or_npc( m_good,
                               _( "Your offensive defense system shocks %s in mid-attack!" ),
                               _( "<npcname>'s offensive defense system shocks %s in mid-attack!" ),
                               source->disp_name() );
        int shock = ccb::sim::random::range( ( source != nullptr ? source->world() : nullptr ),  1, 4 );
        ccb::domains::character::mod_power_level( *this,  -shock * trigger_cost_base );
        damage_instance ods_shock_damage;
        // FIXME: Hardcoded damage type
        ods_shock_damage.add_damage( damage_electric, shock * 5 );
        // Should hit body part used for attack
        source->deal_damage( this, body_part_torso, ods_shock_damage );
    }
    if( !ccb::domains::character::wearing_something_on( *this,  bp_hit ) &&
        ( has_trait( trait_SPINES ) || has_trait( trait_QUILLS ) ) ) {
        int spine = ccb::sim::random::range( ( source != nullptr ? source->world() : nullptr ),  1,
                                             has_trait( trait_QUILLS ) ? 20 : 8 );
        add_msg_player_or_npc( m_good, _( "Your %1$s puncture %2$s in mid-attack!" ),
                               _( "<npcname>'s %1$s puncture %2$s in mid-attack!" ),
                               ( has_trait( trait_QUILLS ) ? _( "quills" ) : _( "spines" ) ),
                               source->disp_name() );
        damage_instance spine_damage;
        // FIXME: Hardcoded damage type
        spine_damage.add_damage( damage_stab, spine );
        source->deal_damage( this, body_part_torso, spine_damage );
    }
    if( ( !ccb::domains::character::wearing_something_on( *this,  bp_hit ) ) && has_trait( trait_THORNS ) &&
        ( !source->has_weapon() ) ) {
        add_msg_player_or_npc( m_good, _( "Your thorns scrape %s in mid-attack!" ),
                               _( "<npcname>'s thorns scrape %s in mid-attack!" ),
                               source->disp_name() );
        int thorn = ccb::sim::random::range( ( source != nullptr ? source->world() : nullptr ),  1, 4 );
        damage_instance thorn_damage;
        // FIXME: Hardcoded damage type
        thorn_damage.add_damage( damage_cut, thorn );
        // In general, critters don't have separate limbs
        // so safer to target the torso
        source->deal_damage( this, body_part_torso, thorn_damage );
    }
    if( ( !ccb::domains::character::wearing_something_on( *this,  bp_hit ) ) && has_trait( trait_CF_HAIR ) ) {
        add_msg_player_or_npc( m_good, _( "Your hairs detach into %1$s!" ),
                               _( "%1$s gets a load of <npcname>'s hair stuck in!" ),
                               source->disp_name() );
        source->add_effect( effect_stunned, 2_turns );
        if( ccb::sim::random::chance( ( source != nullptr ? source->world() : nullptr ),
                                      3 ) ) { // In the eyes!
            source->add_effect( effect_blind, 2_turns );
        }
    }

    const optional_vpart_position veh_part = here->veh_at( pos_abs() );
    bool in_skater_vehicle = body_state_.in_vehicle && veh_part.part_with_feature( "SEAT_REQUIRES_BALANCE", false );

    if( ( worn_with_flag( flag_REQUIRES_BALANCE ) || in_skater_vehicle ) && !is_on_ground() )  {
        int rolls = 4;
        if( worn_with_flag( flag_ROLLER_ONE ) && !in_skater_vehicle ) {
            rolls += 2;
        }
        if( has_trait( trait_PROF_SKATER ) ) {
            rolls--;
        }
        if( has_trait( trait_DEFT ) ) {
            rolls--;
        }
        if( has_trait( trait_CLUMSY ) ) {
            rolls++;
        }

        if( stability_roll() < dice( ( source != nullptr ? source->world() : nullptr ),  rolls, 10 ) ) {
            add_msg_player_or_npc( m_bad, _( "You lose your balance while being hit!" ),
                                   _( "<npcname> loses their balance while being hit!" ) );
            if( in_skater_vehicle ) {
                if( ccb::sim::WorldRuntime *const wr = world() ) {
                    ccb::domains::game::fling_creature( *wr, this, rng_float( source != nullptr ? source->world() : wr,
                                                        0_degrees, 360_degrees ), 10 );
                }
            }
            // This kind of downing is not subject to immunity.
            add_effect( effect_downed, 2_turns, false, 0, true );
        }
    }

    enchantment_cache->cast_hit_me( *this, source );
}


std::pair < float, item > ccb::domains::character::get_best_weapon_by_damage_type( const Character &char_self,  const damage_type_id dmg_type )

{
    std::pair < float, item > best_weapon = std::make_pair( 0.0f, item() );

    ccb::domains::character::cache_visit_items_with( char_self,  "best_damage_" + dmg_type.str(), &item::is_melee, [&best_weapon, &char_self,
    dmg_type]( const item_location & it ) {
        damage_instance di;
        ccb::domains::character::roll_damage( char_self,  dmg_type, false, di, true, *it, attack_vector_id::NULL_ID(),
                     sub_bodypart_str_id::NULL_ID(), 1.f, 0.f );
        for( damage_unit &du : di.damage_units ) {
            if( du.type == dmg_type && best_weapon.first < du.amount ) {
                best_weapon = std::make_pair( du.amount, *it );
            }
        }
    } );

    return best_weapon;
}



float Character::power_rating() const
{
    int dmg = 0;
    for( const damage_type &dt : damage_type::get_all() ) {
        if( dt.melee_only ) {
            int tdmg = ccb::domains::items::damage_melee( inventory_.weapon,  dt.id );
            dmg = dmg < tdmg ? tdmg : dmg;
        }
    }

    int ret = 2;
    // Small guns can be easily hidden from view
    if( inventory_.weapon.volume() <= 250_ml ) {
        ret = 2;
    } else if( inventory_.weapon.is_gun() ) {
        ret = 4;
    } else if( dmg > 12 ) {
        ret = 3; // Melee weapon or weapon-y tool
    }
    if( get_size() == creature_size::huge ) {
        ret += 1;
    }
    if( ccb::domains::character::is_wearing_power_armor( *this,  nullptr ) ) {
        ret = 5; // No mercy!
    }
    return ret;
}

float Character::speed_rating() const
{
    float ret = get_speed() / 100.0f;
    ret *= 100.0f / ccb::domains::character::run_cost( *this,  100, false );
    // Adjustment for player being able to run, but not doing so at the moment
    if( !is_running() ) {
        ret *= 1.0f + ( static_cast < float >( get_stamina() ) / static_cast < float >
                        ( get_stamina_max() ) );
    }
    return ret;
}



bool Character::has_weapon() const
{
    return !unarmed_attack();
}
