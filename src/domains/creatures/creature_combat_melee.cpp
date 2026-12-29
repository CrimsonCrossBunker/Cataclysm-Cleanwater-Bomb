#include "domains/creatures/creature.h"
#include "domains/creatures/creature_internal.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "domains/character/anatomy.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character.h"
#include "domains/character/character_attire.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enums.h"
#include "domains/combat/explosion.h"
#include "domains/items/item_location.h"
#include "domains/map/line.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/npc/npc.h"
#include "domains/systems/options.h"
#include "domains/systems/rng.h"
#include "domains/systems/safe_reference.h"
#include "domains/systems/sounds.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/combat/weakpoint.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_thermal_wounds_ops.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/vehicles/vehicle_subtile.h"
#include "sim/world/world_runtime.h"

namespace
{
map &target_map( const Creature &who )
{
    cata_assert( who.world() != nullptr && who.world()->active_map_context() != nullptr );
    return who.world()->current_map();
}
} // namespace

static const anatomy_id anatomy_human_anatomy( "human_anatomy" );
static const damage_type_id damage_acid( "acid" );
static const damage_type_id damage_bash( "bash" );
static const damage_type_id damage_electric( "electric" );
static const damage_type_id damage_heat( "heat" );
static const efftype_id effect_onfire( "onfire" );
static const efftype_id effect_stumbled_into_invisible( "stumbled_into_invisible" );
static const efftype_id effect_stunned( "stunned" );
static const efftype_id effect_zapped( "zapped" );
static const field_type_str_id field_fd_last_known( "fd_last_known" );
static const json_character_flag json_flag_BIONIC_LIMB( "BIONIC_LIMB" );
static const json_character_flag json_flag_CANNOT_MOVE( "CANNOT_MOVE" );
static const json_character_flag json_flag_CANNOT_TAKE_DAMAGE( "CANNOT_TAKE_DAMAGE" );
static const trait_id trait_DEBUG_CLOAK( "DEBUG_CLOAK" );

/*
 * Damage-related functions
 */

int Creature::size_melee_penalty() const
{
    switch( get_size() ) {
        case creature_size::tiny:
            return 30;
        case creature_size::small:
            return 15;
        case creature_size::medium:
            return 0;
        case creature_size::large:
            return -10;
        case creature_size::huge:
            return -20;
        case creature_size::num_sizes:
            debugmsg( "ERROR: Creature has invalid size class." );
            return 0;
    }

    debugmsg( "Invalid target size %d", get_size() );
    return 0;
}

bool Creature::is_adjacent( const Creature *target, const bool allow_z_levels ) const
{
    if( target == nullptr ) {
        return false;
    }

    if( rl_dist( pos_bub(), target->pos_bub() ) != 1 ) {
        return false;
    }

    map &here = target_map( *this );
    if( posz() == target->posz() ) {
        if( ccb::domains::vehicles::subtile::is_melee_blocked_by_vehicle(
                here, pos_bub( here ), target->pos_bub( here ), target, this ) ) {
            return false;
        }
        return
            /* either target or attacker are underwater and separated by vehicle tiles */
            !( underwater != target->underwater &&
               here.veh_at( pos_bub() ) && here.veh_at( target->pos_bub() ) );
    }

    if( !allow_z_levels ) {
        return false;
    }

    // The square above must have no floor.
    // The square below must have no ceiling (i.e. no floor on the tile above it).
    const bool target_above = target->posz() > posz();
    const tripoint_bub_ms up = target_above ? target->pos_bub() : pos_bub();
    const tripoint_bub_ms down = target_above ? pos_bub() : target->pos_bub();
    const tripoint_bub_ms above{ down.xy(), up.z()};
    return ( !ccb::domains::maps::has_floor( here,  up ) ||
             here.ter( up )->has_flag( ter_furn_flag::TFLAG_GOES_DOWN ) ) &&
           ( !ccb::domains::maps::has_floor( here,  above ) ||
             here.ter( above )->has_flag( ter_furn_flag::TFLAG_GOES_DOWN ) );
}

float Creature::get_crit_factor( const bodypart_id & ) const
{
    return 1.f;
}

float Character::get_crit_factor( const bodypart_id &bp ) const
{
    const int total_cover = clamp<int>( inventory_state().worn.get_coverage( bp,
                                        item::cover_type::COVER_VITALS ), 0, 100 );
    return 1.f - total_cover / 100.f;
}

int Creature::deal_melee_attack( Creature *source, int hitroll )
{

    const float dodge = dodge_roll();
    on_try_dodge();

    int hit_spread = hitroll - dodge - size_melee_penalty();

    add_msg_debug( debugmode::DF_CREATURE, "Base hitroll %d",
                   hitroll );
    add_msg_debug( debugmode::DF_CREATURE, "Dodge roll %.1f",
                   dodge );

    if( has_flag( mon_flag_IMMOBILE ) || has_flag( json_flag_CANNOT_MOVE ) ) {
        // Under normal circumstances, even a clumsy person would
        // not miss a turret.  It should, however, be possible to
        // miss a smaller target, especially when wielding a
        // clumsy weapon or when severely encumbered.
        hit_spread += 40;
    }

    // If attacker missed call targets on_dodge event
    if( dodge > 0.0 && hit_spread <= 0 && source != nullptr && !source->is_hallucination() ) {
        on_dodge( source, source->get_melee() );
    }
    add_msg_debug( debugmode::DF_CREATURE, "Final hitspread %d",
                   hit_spread );
    return hit_spread;
}

void Creature::deal_melee_hit( Creature *source, int hit_spread, bool critical_hit,
                               damage_instance dam, dealt_damage_instance &dealt_dam,
                               const weakpoint_attack &attack, const bodypart_id *bp,
                               Creature *damage_source, safe_reference<Creature> *hit_target )
{
    map *const here =
        ( world() != nullptr && world()->active_map_context() != nullptr ) ? &world()->current_map() :
        ( ( source != nullptr && source->world() != nullptr &&
            source->world()->active_map_context() != nullptr ) ?
          &source->world()->current_map() : nullptr );
    const bool has_map = here != nullptr;
    const safe_reference<map> context = has_map ? here->get_context_reference() : safe_reference<map>();
    const safe_reference<Creature> target_reference = get_safe_reference();
    if( hit_target != nullptr ) {
        *hit_target = target_reference;
    }

    if( source == nullptr || source->is_hallucination() ) {
        dealt_dam.bp_hit = anatomy_human_anatomy->random_body_part();
        return;
    }

    const safe_reference<Creature> source_reference = source->get_safe_reference();
    const safe_reference<Creature> damage_reference = damage_source != nullptr ?
            damage_source->get_safe_reference() : source_reference;
    const auto participants_exist = [&]() {
        return ( !has_map || context ) && target_reference && source_reference && damage_reference;
    };

    dam = source->modify_damage_dealt_with_enchantments( dam );

    // If carrying a rider, there is a chance the hits may hit rider instead.
    // melee attack will start off as targeted at mount
    if( Character *rider = ccb::internal::creature_split::mounted_rider_hit_redirect( *this ) ) {
        if( npc *person = rider->as_npc(); person != nullptr && damage_source != nullptr &&
            damage_source != source ) {
            const safe_reference<Creature> rider_reference = rider->get_safe_reference();
            person->on_attacked( *damage_source );
            if( !participants_exist() || !rider_reference || rider->is_dead_state() ) {
                return;
            }
        }
        rider->deal_melee_hit( source, hit_spread, critical_hit, dam, dealt_dam,
                               attack, nullptr, damage_source, hit_target );
        return;
    }
    damage_instance d = dam; // copy, since we will mutate in block_hit
    bodypart_id bp_hit = bp == nullptr ? select_body_part( -1, -1, source->can_attack_high(),
                         hit_spread ) : *bp;
    block_hit( source, bp_hit, d );
    if( !participants_exist() ) {
        return;
    }

    weakpoint_attack attack_copy = attack;
    attack_copy.is_crit = critical_hit;
    attack_copy.type = weakpoint_attack::type_of_melee_attack( d );

    on_hit( here, source, bp_hit ); // trigger on-gethit events
    if( !participants_exist() || is_dead_state() ) {
        return;
    }
    dam.onhit_effects( source, this ); // on-hit effects for inflicted damage types
    if( !participants_exist() || is_dead_state() ) {
        return;
    }
    dealt_dam = deal_damage( damage_reference.get(), bp_hit, d, attack_copy );
    if( !participants_exist() ) {
        return;
    }
    dealt_dam.bp_hit = bp_hit;
    on_melee_hit_balance_check( dealt_dam.total_damage() );
}

dealt_damage_instance Creature::deal_damage( Creature *source, bodypart_id bp,
        const damage_instance &dam, const weakpoint_attack &attack, const weakpoint &wp )
{
    return deal_damage_impl( source, bp, dam, attack, wp, nullptr );
}

dealt_damage_instance Creature::deal_damage_impl( Creature *source, bodypart_id bp,
        const damage_instance &dam, const weakpoint_attack &attack, const weakpoint &wp,
        character_damage_context *character_hit )
{
    const safe_reference<Creature> target_reference = character_hit != nullptr ?
            safe_reference<Creature>() : get_safe_reference();
    const bool source_was_present = source != nullptr;
    safe_reference<Creature> source_reference;
    if( character_hit == nullptr && source_was_present ) {
        source_reference = source->get_safe_reference();
    }
    const auto refresh_participants = [character_hit, &target_reference, source_was_present,
                   &source_reference, &source]() {
        if( character_hit != nullptr ) {
            source = character_hit->participants.source();
            return character_hit->participants.target() != nullptr;
        }
        return target_reference.get() != nullptr &&
               ( !source_was_present || source_reference.get() != nullptr );
    };
    if( is_dead_state() || has_flag( json_flag_CANNOT_TAKE_DAMAGE ) ) {
        return dealt_damage_instance();
    }
    int total_damage = 0;
    int total_base_damage = 0;
    int total_pain = 0;
    damage_instance d = dam; // copy, since we will mutate in absorb_hit

    dealt_damage_instance dealt_dams;
    Character *const character = character_hit != nullptr ? as_character() : nullptr;
    ccb::domains::character::thermal_hit thermal;
    const weakpoint *wkpt = nullptr;
    if( character != nullptr ) {
        thermal = ccb::domains::character::absorb_damage(
                      *character, bp, std::nullopt, d, /*damage_armor=*/true,
                      /*resolve_wound=*/true );
    } else {
        weakpoint_attack attack_copy = attack;
        if( attack.accuracy == -1.0 ) {
            attack_copy.source = source;
            attack_copy.target = this;
            attack_copy.compute_wp_skill();
        }
        wkpt = absorb_hit( attack_copy, bp, d, wp );
    }
    if( !refresh_participants() ) {
        return dealt_damage_instance();
    }
    dealt_dams.wp_hit = wkpt == nullptr ? "" : wkpt->get_name();

    // Add up all the damage units dealt
    for( const damage_unit &it : d.damage_units ) {
        int cur_damage = 0;
        std::optional<bodypart_id> ignition_part;
        if( character != nullptr && it.type == damage_heat ) {
            const auto contact = body.find( thermal.contact.id() );
            ignition_part = contact != body.end() &&
                            contact->second.identity_generation() == thermal.contact_identity ?
                            thermal.contact : bodypart_str_id::NULL_ID().id();
        }
        deal_damage_handle_type( effect_source( source ), it, bp, cur_damage, total_pain,
                                 ignition_part );
        if( !refresh_participants() ) {
            return dealt_damage_instance();
        }
        total_base_damage += std::max( 0.0f, it.amount * it.unconditional_damage_mult );
        if( cur_damage > 0 ) {
            dealt_dams.dealt_dams[it.type] += cur_damage;
            total_damage += cur_damage;
        }
    }
    // get eocs for all damage effects
    d.ondamage_effects( source, this, dam, bp.id() );
    if( !refresh_participants() ) {
        return dealt_damage_instance();
    }

    if( total_base_damage < total_damage ) {
        // Only deal more HP than remains if damage not including crit multipliers is higher.
        total_damage = clamp( get_hp( bp ), total_base_damage, total_damage );
    }
    int pain_added = 0;
    if( !bp->has_flag( json_flag_BIONIC_LIMB ) ) {
        // Use this call's adjusted increment; a pain callback can deal another hit.
        pain_added = std::max( 0, mod_pain( total_pain, bp ) );
    }
    if( character != nullptr && !refresh_participants() ) {
        return dealt_damage_instance();
    }

    if( character != nullptr ) {
        const ccb::domains::character::direct_hit hit{
            thermal, dealt_dams, character_hit->wound_roll, pain_added
        };
        ccb::domains::character::apply_damage_internal(
            *character, character_hit->participants, bp, total_damage, false, &hit );
        return dealt_dams;
    }
    apply_damage( source, bp, total_damage );
    if( !refresh_participants() ) {
        return dealt_dams;
    }

    if( wkpt != nullptr ) {
        wkpt->apply_effects( *this, total_damage, attack );
        if( !refresh_participants() ) {
            return dealt_dams;
        }
        add_msg_debug( debugmode::DF_WEAKPOINTS, "applying weakpoint: %s", wkpt->id );
    }

    return dealt_dams;
}

void Creature::deal_damage_handle_type( const effect_source &source, const damage_unit &du,
                                        bodypart_id bp, int &damage, int &pain,
                                        std::optional<bodypart_id> ignition_part )
{
    const ccb::sim::WorldRuntime *const rt = world();

    // Handles ACIDPROOF, electric immunity etc.
    if( is_immune_damage( du.type ) ) {
        return;
    }

    // Apply damage multiplier from skill, critical hits or grazes after all other modifications.
    const int adjusted_damage = du.amount * du.damage_multiplier * du.unconditional_damage_mult;
    if( adjusted_damage <= 0 ) {
        return;
    }

    float div = 4.0f;

    // FIXME: Hardcoded damage types
    if( du.type == damage_bash ) {
        // Bashing damage is less painful
        div = 5.0f;
    } else if( du.type == damage_heat ) {
        // heat damage sets us on fire sometimes
        if( ccb::sim::random::range( rt,  0, 100 ) < adjusted_damage &&
            ( !ignition_part || *ignition_part != bodypart_str_id::NULL_ID() ) ) {
            add_effect( source, effect_onfire, ccb::sim::random::range( rt,  1_turns, 3_turns ),
                        ignition_part.value_or( bp ) );
            if( rt != nullptr && rt->active_map_context() != nullptr ) {
                ccb::internal::creature_split::notify_pyromania_fire_seen( rt->current_map(), *this );
            }
        }
    } else if( du.type == damage_electric ) {
        // Electrical damage adds a major speed/dex debuff
        const double multiplier = electric_status_chance_multiplier();
        const int chance = std::log10( ( adjusted_damage + 2 ) * 0.5 ) * 100 * multiplier;
        if( ccb::sim::random::ratio( rt,  chance, 100 ) ) {
            const int duration = std::max( adjusted_damage / 10.0 * multiplier, 2.0 );
            add_effect( source, effect_zapped, 1_turns * duration );
        }
        div /= apply_electric_pain_multiplier();
    } else if( du.type == damage_acid ) {
        // Acid damage and acid burns are more painful
        div = 3.0f;
    }

    on_damage_of_type( source, adjusted_damage, du.type, bp );

    damage += adjusted_damage;
    pain += roll_remainder( rt,  adjusted_damage / div );
}

void Creature::heal_bp( bodypart_id /* bp */, int /* dam */ )
{
}

void Creature::longpull( const std::string &name, const tripoint_bub_ms &p )
{
    const map &here = target_map( *this );

    if( pos_bub( here ) == p ) {
        add_msg_if_player( _( "You try to pull yourself together." ) );
        return;
    }

    std::vector<tripoint_bub_ms> path = line_to( pos_bub( here ), p, 0, 0 );
    Creature *c = nullptr;
    const ccb::sim::WorldRuntime *const rt = world();
    for( const tripoint_bub_ms &path_p : path ) {
        c = ( rt != nullptr && rt->creatures() != nullptr ) ? rt->creatures()->creature_at( path_p ) :
            nullptr;
        if( c == nullptr && here.impassable( path_p ) ) {
            add_msg_if_player( m_warning, _( "There's an obstacle in the way!" ) );
            return;
        }
        if( c != nullptr ) {
            break;
        }
    }
    if( c == nullptr || !sees( here, *c ) ) {
        // TODO: Latch onto objects?
        add_msg_if_player( m_warning, _( "There's nothing here to latch onto with your %s!" ),
                           name );
        return;
    }

    // Pull creature
    const int str = get_longpull_strength();
    const int odds = units::to_kilogram( c->get_weight() ) / ( str * 3 );
    if( ccb::sim::random::chance( here.world(),  clamp<int>( odds * odds, 1, 1000 ) ) ) {
        add_msg_if_player( m_good, _( "You pull %1$s towards you with your %2$s!" ), c->disp_name(),
                           name );
        c->add_msg_if_player( m_warning, _( "%1$s pulls you in with their %2$s!" ), disp_name( false,
                              true ), name );
        c->move_to( tripoint_abs_ms( line_to( pos_abs().raw(), c->pos_abs().raw(), 0,
                                              0 ).front() ) );
        c->add_effect( effect_stunned, 1_seconds );
        sounds::sound( here.world(), c->pos_bub( here ), 5, sounds::sound_t::combat, _( "Shhhk!" ) );
    } else {
        add_msg_if_player( m_bad, _( "%s weight makes it difficult to pull towards you." ),
                           c->disp_name( true, true ) );
        c->add_msg_if_player( m_info, _( "%1s tries to pull you in, but you resist!" ), disp_name( false,
                              true ) );
    }
}

bool Creature::stumble_invis( const Creature &player, const bool stumblemsg )
{
    map &here = target_map( *this );

    // DEBUG insivibility can't be seen through
    if( player.has_trait( trait_DEBUG_CLOAK ) ) {
        return false;
    }
    if( this == &player || !is_adjacent( &player, true ) ) {
        return false;
    }
    if( stumblemsg ) {
        const bool player_sees = player.sees( here, *this );
        ccb::sim::messages::push( here.world(),  m_bad, _( "%s stumbles into you!" ),
                                  player_sees ? this->disp_name( false,
                                          true ) : _( "Something" ) );
    }
    add_effect( effect_stumbled_into_invisible, 6_seconds );
    // Mark last known location, or extend duration if exists
    if( ccb::domains::maps::has_field_at( here,  player.pos_bub( here ), field_fd_last_known ) ) {
        ccb::domains::maps::set_field_age( here,  player.pos_bub( here ), field_fd_last_known, 0_seconds );
    } else {
        here.add_field( player.pos_bub( here ), field_fd_last_known );
    }
    moves = 0;
    return true;
}

bool Creature::attack_air( const tripoint_bub_ms &p )
{
    // Calculate move cost differently for monsters and npcs
    mod_moves( -attack_air_move_cost() );

    // Attack animation
    if( options_manager::get_option<bool>( ( world() != nullptr ? world()->options() : nullptr ),
                                           "ANIMATIONS" ) ) {
        std::map<tripoint_bub_ms, nc_color> area_color;
        area_color[ p ] = c_black;
        explosion_handler::draw_custom_explosion( area_color, "animation_hit" );
    }

    // Chance to remove last known location
    if( ccb::sim::random::chance( world(),  2 ) ) {
        ccb::domains::maps::set_field_intensity( target_map( *this ), p, field_fd_last_known, 0 );
    }

    add_msg_if_player_sees( *this, _( "%s attacks, but there is nothing there!" ),
                            disp_name( false, true ) );
    return true;
}

bool Creature::dodge_check( float hit_roll, bool force_try, float )
{
    // If successfully uncanny dodged, no need to calculate dodge chance
    if( uncanny_dodge() ) {
        return true;
    }

    const float dodge_ability = dodge_roll();
    // center is 5 - 0 / 2
    // stddev is 5 - 0 / 4
    const float dodge_chance = 1 - normal_roll_chance( 2.5f, 1.25f, dodge_ability - hit_roll );
    if( dodge_chance >= 0.8f || force_try ) {
        on_try_dodge();
        float attack_roll = hit_roll + rng_normal( world(),  0, 5 );
        return dodge_ability > attack_roll;
    }
    add_msg_if_player( m_warning,
                       _( "You don't think you could dodge this attack, and decide to conserve stamina." ) );

    return false;
}

bool Creature::dodge_check( monster *z, float training_level )
{
    return dodge_check( z->get_hit(), training_level );
}

bool Creature::dodge_check( monster *z, bodypart_id bp, const damage_instance &dam_inst,
                            float training_level )
{
    return evaluate_damage_dodge( z, bp, dam_inst, training_level );
}

bool Creature::evaluate_damage_dodge( monster *z, bodypart_id, const damage_instance &, float )
{
    return dodge_check( z );
}

bool Character::evaluate_damage_dodge( monster *z, bodypart_id bp, const damage_instance &dam_inst,
                                       float training_level )
{
    float potential_damage = 0.0f;
    for( const damage_unit &dmg : dam_inst.damage_units ) {
        potential_damage += dmg.amount - inventory_state().worn.damage_resist( dmg.type, bp );
    }
    int part_hp = get_part_hp_cur( bp );
    float dmg_ratio = 0.0f; // if the part is already destroyed it can't take more damage
    if( part_hp > 0 ) {
        dmg_ratio = potential_damage / part_hp;
    }

    //If attack might remove more than half of the part's hp, dodge no matter the odds
    if( dmg_ratio >= 0.5f ) {
        return dodge_check( z->get_hit(), true, training_level );
    } else if( dmg_ratio > 0.0f ) { // else apply usual rules
        return dodge_check( z->get_hit(), training_level );
    }

    return false;
}

void Character::on_melee_hit_balance_check( const int total_damage )
{
    ccb::domains::character::check_mounted_balance( *this, total_damage );
}

double monster::electric_status_chance_multiplier() const
{
    return type->status_chance_multiplier;
}

double Character::apply_electric_pain_multiplier()
{
    const double pain_mult = calculate_by_enchantment( 1.0, enchant_vals::mod::EXTRA_ELEC_PAIN );
    if( pain_mult > 1.0 ) {
        add_msg_player_or_npc( m_bad, _( "You're painfully electrocuted!" ),
                               _( "<npcname> is shocked!" ) );
    }
    return pain_mult;
}

int Character::get_longpull_strength() const
{
    return get_str();
}

int monster::get_longpull_strength() const
{
    return get_grab_strength();
}

int monster::attack_air_move_cost()
{
    return type->attack_cost;
}

void Creature::add_damage_over_time( const damage_over_time_data &DoT )
{
    damage_over_time_map.emplace_back( DoT );
}

void Creature::process_damage_over_time()
{
    for( auto DoT = damage_over_time_map.begin(); DoT != damage_over_time_map.end(); ) {
        if( DoT->duration > 0_turns ) {
            for( const bodypart_id &bp : DoT->bps ) {
                const double dmg_amount = DoT->amount;
                if( dmg_amount < 0.0 ) {
                    heal_bp( bp.id(), roll_remainder( world(),  -dmg_amount ) );
                } else if( dmg_amount > 0.0 ) {
                    deal_damage( nullptr, bp.id(), damage_instance( DoT->type, roll_remainder( world(),
                                 dmg_amount ) ) );
                }
            }
            DoT->duration -= 1_turns;
            ++DoT;
        } else {
            DoT = damage_over_time_map.erase( DoT );
        }
    }
}

double Creature::calculate_by_enchantment( double modify, enchant_vals::mod value,
        bool round_output ) const
{
    modify += enchantment_cache->get_value_add( value );
    modify *= 1.0 + enchantment_cache->get_value_multiply( value );
    if( round_output ) {
        modify = std::round( modify );
    }
    return modify;
}

void Creature::adjust_taken_damage_by_enchantments( damage_unit &du ) const
{
    //If we're not dealing any damage of the given type, don't even bother.
    if( du.amount < 0.1f ) {
        return;
    }

    double total = enchantment_cache->modify_damage_units_by_armor_protection( du.type, du.amount );
    if( !du.type->no_resist ) {
        total = calculate_by_enchantment( total, enchant_vals::mod::ARMOR_ALL );
    }

    du.amount = std::max( 0.0, total );
}

void Creature::adjust_taken_damage_by_enchantments_post_absorbed( damage_unit &du ) const
{
    du.amount = std::max( 0.0, enchantment_cache->modify_damage_units_by_extra_damage( du.type,
                          du.amount ) );
}
