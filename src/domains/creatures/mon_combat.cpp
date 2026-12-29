#include "mon_internal.h"
#include "domains/systems/cata_assert.h"
#include "domains/game/world_ops.h"
#include "sim/session/viewport_presentation_port.h"
#include "sim/world/world_runtime.h"

#include "domains/systems/options.h"
#include "domains/systems/messages.h"
#include "domains/systems/rng.h"
#include "domains/creatures/monster_ops.h"
#include "domains/creatures/monster_pet_ops.h"
#include "domains/creatures/monster_weather_dormancy.h"
#include "domains/character/character.h"
#include "domains/map/map.h"
#include "domains/vehicles/vehicle_subtile.h"
#include "domains/creatures/monster.h"
namespace
{
map &target_map( const Creature &who )
{
    cata_assert( who.world() != nullptr && who.world()->active_map_context() != nullptr );
    return who.world()->current_map();
}

void apply_monster_melee_post_effects( monster &self, Creature &target,
                                       const dealt_damage_instance &dealt_dam,
                                       const ccb::sim::WorldRuntime *const rt )
{
    if( dealt_dam.total_damage() <= 0 ) {
        return;
    }
    for( const mon_effect_data &eff : self.type->atk_effs ) {
        if( ccb::sim::random::ratio( rt, eff.chance, 100 ) ) {
            const bodypart_id affected_bp = eff.affect_hit_bp ? dealt_dam.bp_hit : eff.bp.id();
            target.add_effect( eff.id, time_duration::from_turns( ccb::sim::random::range(
                                   rt, eff.duration.first, eff.duration.second ) ),
                               affected_bp, eff.permanent,
                               ccb::sim::random::range( rt, eff.intensity.first, eff.intensity.second ) );
            target.add_msg_if_player( m_mixed, eff.message, self.name() );
        }
    }
    const int stab_cut = dealt_dam.type_damage( damage_type_id( "cut" ) ) +
                         dealt_dam.type_damage( damage_type_id( "stab" ) );
    if( stab_cut <= 0 ) {
        return;
    }
    if( self.has_flag( mon_flag_VENOM ) ) {
        target.add_msg_if_player( m_bad, _( "You're envenomed!" ) );
        target.add_effect( efftype_id( "poison" ), 3_minutes );
    }
    if( self.has_flag( mon_flag_BADVENOM ) ) {
        target.add_msg_if_player( m_bad, _( "You feel venom flood your body, wracking you with pain…" ) );
        target.add_effect( efftype_id( "badpoison" ), 4_minutes );
    }
    if( self.has_flag( mon_flag_PARALYZEVENOM ) ) {
        target.add_msg_if_player( m_bad, _( "You feel venom enter your body!" ) );
        target.add_effect( efftype_id( "paralyzepoison" ), 10_minutes );
    }
}

void notify_friend_attacked( monster &self, map &here, Creature *const source,
                             const ccb::sim::WorldRuntime *const rt )
{
    const bool trigger = self.type->has_anger_trigger( mon_trigger::FRIEND_ATTACKED ) ||
                         self.type->has_fear_trigger( mon_trigger::FRIEND_ATTACKED ) ||
                         self.type->has_placate_trigger( mon_trigger::FRIEND_ATTACKED );
    if( !trigger || rt == nullptr || rt->creatures() == nullptr ) {
        return;
    }
    ccb::internal::mon_split::react_to_friend_event(
        self, here, source, mon_trigger::FRIEND_ATTACKED,
        "%s's character aggro triggered by attacking a friendly %s" );
}
} // namespace

static const ammo_effect_str_id ammo_effect_WHIP( "WHIP" );
static const damage_type_id damage_bash( "bash" );
static const damage_type_id damage_bullet( "bullet" );
static const damage_type_id damage_cut( "cut" );
static const damage_type_id damage_stab( "stab" );
static const efftype_id effect_badpoison( "badpoison" );
static const efftype_id effect_beartrap( "beartrap" );
static const efftype_id effect_bleed( "bleed" );
static const efftype_id effect_bouldering( "bouldering" );
static const efftype_id effect_downed( "downed" );
static const efftype_id effect_dripping_mechanical_fluid( "dripping_mechanical_fluid" );
static const efftype_id effect_grabbing( "grabbing" );
static const efftype_id effect_heavysnare( "heavysnare" );
static const efftype_id effect_hit_by_player( "hit_by_player" );
static const efftype_id effect_lightsnare( "lightsnare" );
static const efftype_id effect_paralyzepoison( "paralyzepoison" );
static const efftype_id effect_poison( "poison" );
static const efftype_id effect_ridden( "ridden" );
static const efftype_id effect_run( "run" );
static const efftype_id effect_stunned( "stunned" );
static const efftype_id effect_tied( "tied" );
static const flag_id json_flag_CANNOT_MOVE( "CANNOT_MOVE" );
static const flag_id json_flag_CANNOT_TAKE_DAMAGE( "CANNOT_TAKE_DAMAGE" );
static const json_character_flag json_flag_BIONIC_LIMB( "BIONIC_LIMB" );
static const species_id species_ROBOT( "ROBOT" );

int monster::hp_percentage() const
{
    return get_hp( bodypart_id( "torso" ) ) * 100 / get_hp_max();
}

int monster::get_eff_per() const
{
    return std::min( type->vision_night, type->vision_day );
}

void monster::make_bleed( const effect_source &source, time_duration duration, int intensity,
                          bool permanent, bool force, bool defferred )
{
    if( type->bleed_rate == 0 ) {
        return;
    }

    duration = ( duration * type->bleed_rate ) / 100;
    if( type->in_species( species_ROBOT ) ) {
        add_effect( source, effect_dripping_mechanical_fluid, duration, bodypart_str_id::NULL_ID() );
    } else {
        add_effect( source, effect_bleed, duration, bodypart_str_id::NULL_ID(), permanent, intensity, force,
                    defferred );
    }
}

bool monster::is_dead_state() const
{
    return hp <= 0;
}

bool monster::block_hit( Creature *, bodypart_id &, damage_instance &dam )
{
    if( blocks_left <= 0 ) {
        return false;
    }

    --blocks_left;

    if( !ccb::sim::random::ratio( world(),  type->block.chance, 100 ) ) {
        return false;
    }

    bool blocked = false;
    float remaining_block = type->block.effectiveness;

    for( damage_unit &elem : dam.damage_units ) {
        if( remaining_block <= 0.0f ) {
            break;
        }

        if( type->block.ranged || ( elem.type->physical && elem.type->melee_only ) ) {
            const float block_amount = std::min( remaining_block, elem.amount );

            elem.amount -= block_amount;
            remaining_block -= block_amount;

            if( block_amount > 0.0f ) {
                blocked = true;
            }
        }
    }

    const ccb::sim::WorldRuntime *const rt = world();
    const viewer *const player_view = rt != nullptr ? rt->player_view() : nullptr;
    if( blocked && rt != nullptr && rt->active_map_context() != nullptr &&
        player_view != nullptr && player_view->sees( target_map( *this ), *this ) ) {
        ccb::sim::messages::push( world(),  m_info, _( "%s blocks the attack!" ), disp_name() );
    }

    return blocked;
}

const weakpoint *monster::absorb_hit( const weakpoint_attack &attack, const bodypart_id &,
                                      damage_instance &dam, const weakpoint &wp )
{
    resistances r = resistances( *this );
    const weakpoint *wkpt = attack.accuracy == -1.0 ?
                            type->weakpoints.select_weakpoint( attack ) :
                            &wp;
    wkpt->apply_to( r );
    for( damage_unit &elem : dam.damage_units ) {
        adjust_taken_damage_by_enchantments( elem );
        add_msg_debug( debugmode::DF_MONSTER,
                       "Dam Type: %s :: Dam Amt: %.1f :: Ar Pen: %.1f :: Armor Mult: %.1f",
                       elem.type.c_str(), elem.amount, elem.res_pen, elem.res_mult );
        add_msg_debug( debugmode::DF_MONSTER,
                       "Weakpoint: %s :: Armor Mult: %.1f :: Armor Penalty: %.1f :: Resist: %.1f",
                       wkpt->id, wkpt->armor_mult.count( elem.type ) > 0 ? wkpt->armor_mult.at( elem.type ) : 0.f,
                       wkpt->armor_penalty.count( elem.type ) > 0 ? wkpt->armor_penalty.at( elem.type ) : 0.f,
                       r.get_effective_resist( elem ) );
        elem.amount -= std::min( r.get_effective_resist( elem ) +
                                 ccb::domains::creatures::get_worn_armor_val( *this,  elem.type ), elem.amount );
        adjust_taken_damage_by_enchantments_post_absorbed( elem );
    }

    wkpt->apply_to( dam, attack.is_crit );
    return wkpt;
}

bool monster::melee_attack( Creature &target )
{
    return melee_attack( target, get_hit() );
}

bool monster::melee_attack( Creature &target, float accuracy )
{
    map &here = target_map( *this );
    // Note: currently this method must consume move even if attack hasn't actually happen
    // otherwise infinite loop will happen
    mod_moves( -type->attack_cost );
    if( ccb::domains::creatures::is_weather_frozen( *this ) ||
        ccb::domains::creatures::is_weather_dormant( *this ) || this == &target ||
        !is_adjacent( &target, true ) ) {
        return false;
    }
    if( !sees( here, target ) && !target.is_hallucination() ) {
        return false;
    }
    if( ccb::domains::vehicles::subtile::is_melee_blocked_by_vehicle(
            here, pos_bub( here ), target.pos_bub( here ), &target, this ) ) {
        return false;
    }
    if( is_underwater() && !target.is_underwater() &&
        ( here.has_flag( ter_furn_flag::TFLAG_SWIM_UNDER, pos_bub() ) ||
          here.has_flag( ter_furn_flag::TFLAG_SWIM_UNDER, target.pos_bub() ) ) ) {
        return false;
    }

    const int monster_hit_roll = melee::melee_hit_range( accuracy );
    int hitspread = target.deal_melee_attack( this, monster_hit_roll );
    ccb::sim::session::draw_creature_attack( *this, target );
    if( type->melee_dice == 0 ) {
        return true;
    }

    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->primary_character() != nullptr );
    Character &player_character = rt->player();
    if( target.marks_monster_hit_by_player( player_character ) ) {
        add_effect( effect_hit_by_player, 3_turns );
    }
    if( has_flag( mon_flag_HIT_AND_RUN ) ) {
        add_effect( effect_run, 4_turns );
    }

    const bool u_see_me = player_character.sees( here, *this );
    const bool u_see_my_spot = player_character.sees( here, this->pos_bub( here ) );
    const bool u_see_target = player_character.sees( here, target );

    damage_instance damage = !is_hallucination() ? type->melee_damage : damage_instance();
    if( !is_hallucination() && type->melee_dice > 0 ) {
        damage.add_damage( damage_bash, dice( player_character.world(),  type->melee_dice,
                                              type->melee_sides ), type->melee_dice_ap );
    }
    modify_damage_dealt_with_enchantments( damage );

    dealt_damage_instance dealt_dam;
    if( hitspread >= 0 ) {
        target.deal_melee_hit( this, hitspread, false, damage, dealt_dam );
    }

    const int total_dealt = dealt_dam.total_damage();
    const bool missed = hitspread < 0;
    const bool monster_missed = monster_hit_roll < 0.0;
    if( missed && has_flag( mon_flag_CLUMSY_ATTACKS ) &&
        ccb::sim::random::chance( player_character.world(),  4 ) ) {
        add_effect( effect_downed, 2_turns, true );
        if( target.world() != nullptr && &target == target.world()->primary_character() &&
            u_see_my_spot && !target.in_sleep_state() ) {
            ccb::sim::messages::push( player_character.world(),
                                      _( "%s stumbles and falls as it attacks you." ),
                                      u_see_me ? disp_name() : _( "something" ) );
        }
    }
    target.on_monster_melee_outcome( *this, player_character, u_see_me, u_see_my_spot, u_see_target,
                                     missed, monster_missed, is_hallucination() || total_dealt > 0,
                                     total_dealt, dealt_dam.bp_hit );
    target.check_dead_state( &here );

    if( is_hallucination() ) {
        if( ccb::sim::random::chance( player_character.world(),  7 ) ) {
            die( &here, nullptr );
        }
        return true;
    }
    if( hitspread >= 0 ) {
        enchantment_cache->cast_hit_you( *this, target );
    }
    apply_monster_melee_post_effects( *this, target, dealt_dam, player_character.world() );
    return true;
}

void monster::deal_projectile_attack( map *here, Creature *source, dealt_projectile_attack &attack,
                                      const double &missed_by, bool print_messages,
                                      const weakpoint_attack &wp_attack )
{
    const projectile &proj = attack.proj;
    const auto &effects = proj.proj_effects;

    // Whip has a chance to scare wildlife even if it misses
    if( effects.count( ammo_effect_WHIP ) && type->in_category( "WILDLIFE" ) &&
        ccb::sim::random::chance( ( source != nullptr ? source->world() : nullptr ),  3 ) ) {
        add_effect( effect_run, ccb::sim::random::range( ( source != nullptr ? source->world() : nullptr ),
                    3_turns, 5_turns ) );
    }

    if( missed_by > 1.0 ) {
        // Total miss
        return;
    }

    Creature::deal_projectile_attack( here, source, attack, missed_by, print_messages, wp_attack );

    if( !is_hallucination() && attack.last_hit_critter == this ) {
        // Maybe TODO: Get difficulty from projectile speed/size/missed_by
        on_hit( here, source, bodypart_id( "torso" ), INT_MIN, &attack );
    }
}

void monster::deal_damage_handle_type( const effect_source &source, const damage_unit &du,
                                       bodypart_id bp, int &damage, int &pain,
                                       std::optional<bodypart_id> ignition_part )
{
    const int adjusted_damage = du.amount * du.damage_multiplier * du.unconditional_damage_mult;
    if( is_immune_damage( du.type ) ) {
        return; // immunity
    }
    // FIXME: Hardcoded damage type effects (bash, bullet)
    if( du.type == damage_bash ) {
        if( has_flag( mon_flag_PLASTIC ) ) {
            damage += du.amount / ccb::sim::random::range( world(),  2, 4 ); // lessened effect
            pain += du.amount / 4;
            return;
        }
    }
    if( !ccb::domains::creatures::is_weather_frozen( *this ) && ( du.type == damage_bullet ||
            du.type->edged ) ) {
        time_duration bleed_dur = 1_minutes * ccb::sim::random::range( world(),  0, adjusted_damage );
        if( du.type == damage_cut ) {
            if( const Creature *src_creature = source.resolve_creature( world() ) ) {
                const int bonus_pct = src_creature->cut_bleed_bonus_percent();
                if( bonus_pct > 0 ) {
                    bleed_dur = bleed_dur * ( 100 + bonus_pct ) / 100;
                }
            }
        }
        make_bleed( source, bleed_dur );
    }

    damage_unit frozen_damage = du;
    if( ccb::domains::creatures::is_weather_frozen( *this ) ) {
        const bool brittle = ccb::domains::creatures::is_deep_frozen( *this );
        if( du.type == damage_bash ) {
            frozen_damage.damage_multiplier *= brittle ? 1.5f : 1.2f;
        } else if( du.type == damage_cut ) {
            frozen_damage.damage_multiplier *= brittle ? 0.5f : 0.65f;
        } else if( du.type->edged ) {
            frozen_damage.damage_multiplier *= brittle ? 0.65f : 0.8f;
        }
        if( du.type == damage_type_id( "heat" ) ) {
            ccb::domains::creatures::warm_frozen_body( *this,  adjusted_damage );
        }
    }
    Creature::deal_damage_handle_type( source, frozen_damage, bp, damage, pain, ignition_part );
}

int monster::heal( const int delta_hp, bool overheal )
{
    const int maxhp = type->hp;
    if( delta_hp <= 0 || ( hp >= maxhp && !overheal ) ) {
        return 0;
    }

    const int old_hp = hp;
    hp += delta_hp;
    if( hp > maxhp && !overheal ) {
        hp = maxhp;
    }
    return hp - old_hp;
}

void monster::set_hp( const int hp )
{
    this->hp = hp;
}

void monster::apply_damage( Creature *source, bodypart_id /*bp*/, int dam,
                            const bool /*bypass_med*/ )
{
    if( is_dead_state() || has_flag( json_flag_CANNOT_TAKE_DAMAGE ) ) {
        return;
    }
    if( dam > 0 ) {
        ccb::domains::creatures::disturb_hibernation( *this );
        wake_ai_tier( calendar::now( world() ) + 10_turns );
    }
    // Ensure we can try to get at what hit us.
    reset_pathfinding_cd();
    hp -= dam;

    cata::event e = cata::event::make<event_type::monster_takes_damage>( dam, hp < 1 );
    const ccb::sim::WorldRuntime *const rt = world();
    if( rt != nullptr && rt->events() != nullptr ) {
        if( source ) {
            rt->events()->send_with_talker( this, source, e );
        } else {
            rt->events()->send( e );
        }
    }

    if( hp < 1 ) {
        set_killer( source );
    } else if( dam > 0 ) {
        process_trigger( mon_trigger::HURT, 1 + static_cast<int>( dam / 3 ) );
        // Get angry at characters if hurt by one
        if( source != nullptr && !aggro_character && source->triggers_monster_character_aggro() ) {
            aggro_character = true;
        }
    }
}

void monster::die_in_explosion( Creature *source )
{
    map &here = target_map( *this );

    hp = -9999; // huge to trigger explosion and prevent corpse item
    die( &here, source );
}

void monster::heal_bp( bodypart_id, int dam )
{
    heal( dam );
}

int monster::get_armor_type( const damage_type_id &dt, bodypart_id /*bp*/ ) const
{
    return ccb::domains::creatures::get_worn_armor_val( *this,
            dt ) + type->armor.type_resist( dt ) + get_armor_res_bonus( dt );
}

float monster::get_hit_base() const
{
    return type->melee_skill;
}

float monster::get_dodge_base() const
{
    return type->sk_dodge;
}

float monster::hit_roll() const
{
    float hit = get_hit();
    if( has_effect( effect_bouldering ) ) {
        hit /= 4;
    }

    return melee::melee_hit_range( hit );
}

bool monster::has_grab_break_tec() const
{
    return false;
}

float monster::stability_roll() const
{
    int size_bonus = 0;
    switch( type->size ) {
        case creature_size::tiny:
            size_bonus -= 7;
            break;
        case creature_size::small:
            size_bonus -= 3;
            break;
        case creature_size::large:
            size_bonus += 5;
            break;
        case creature_size::huge:
            size_bonus += 10;
            break;
        case creature_size::medium:
            break; // keep default
        case creature_size::num_sizes:
            debugmsg( "ERROR: Invalid Creature size class." );
            break;
    }

    int stability = dice( world(),  type->melee_sides, type->melee_dice ) + size_bonus;
    if( has_effect( effect_stunned ) ) {
        stability -= ccb::sim::random::range( world(),  1, 5 );
    }
    return stability;
}

float monster::get_dodge() const
{
    if( ccb::domains::creatures::is_weather_frozen( *this ) ||
        ccb::domains::creatures::is_weather_dormant( *this ) || has_effect( effect_downed ) ||
        has_flag( json_flag_CANNOT_MOVE ) ) {
        return 0.0f;
    }

    float ret = Creature::get_dodge();
    if( has_effect( effect_lightsnare ) || has_effect( effect_heavysnare ) ||
        has_effect( effect_beartrap ) || has_effect( effect_tied ) ) {
        ret /= 2;
    }

    if( has_effect( effect_bouldering ) ) {
        ret /= 4;
    }

    return ret;
}

float monster::get_melee() const
{
    return type->melee_skill;
}

float monster::dodge_roll() const
{
    return get_dodge() * 5;
}

bool monster::can_attack_high() const
{
    return  !( ( type->size < creature_size::medium && !has_flag( mon_flag_FLIES ) &&
                 !has_flag( mon_flag_ATTACK_UPPER ) ) || has_flag( mon_flag_ATTACK_LOWER ) )  ;
}

int monster::get_grab_strength() const
{
    return type->grab_strength;
}

void ccb::domains::creatures::add_grab( monster &mon,  bodypart_str_id bp )
{
    mon.add_effect( effect_grabbing, 1_days, true, 1 );
    mon.grabbed_limbs.insert( bp );
}

void ccb::domains::creatures::remove_grab( monster &mon,  bodypart_str_id bp )
{
    mon.grabbed_limbs.erase( bp );
    if( mon.grabbed_limbs.empty() ) {
        mon.add_effect( effect_grabbing, 1_days, true, 1 );
    }
}

bool monster::is_grabbing( bodypart_str_id bp )
{
    return has_effect( effect_grabbing ) && grabbed_limbs.find( bp ) != grabbed_limbs.end();
}

void monster::on_dodge( Creature *, float, float )
{
    // Currently does nothing, later should handle faction relations
}

void monster::on_hit( map *here, Creature *source, bodypart_id,
                      float, dealt_projectile_attack const *const proj )
{
    if( is_hallucination() ) {
        return;
    }

    if( ccb::sim::random::range( ( source != nullptr ? source->world() : nullptr ),  0,
                                 100 ) <= static_cast<int>( type->def_chance ) ) {
        type->sp_defense( *this, source, proj );
    }

    if( here != nullptr ) {
        notify_friend_attacked( *this, *here, source, world() );
    }
    if( source != nullptr ) {
        source->practice_hit_proficiencies( type->families );
    }

    enchantment_cache->cast_hit_me( *this, source );

    check_dead_state( here );
    // TODO: Faction relations
}

bool Character::marks_monster_hit_by_player( const Character &observer ) const
{
    if( mind_.player_session != nullptr ) {
        return true;
    }
    return observer.attitude_to( *this ) == Attitude::FRIENDLY;
}

void Creature::on_monster_melee_outcome( const monster &, const Character &, bool, bool, bool,
        bool, bool, bool, int, const bodypart_id & )
{
}

void Character::on_monster_melee_outcome( const monster &attacker, const Character &observer,
        const bool u_see_me, const bool u_see_spot, bool, const bool missed,
        const bool monster_missed, const bool dealt_any, const int total_dealt,
        const bodypart_id &bp_hit )
{
    if( mind_.player_session != nullptr ) {
        if( missed ) {
            if( u_see_spot && !in_sleep_state() ) {
                if( monster_missed ) {
                    ccb::sim::messages::push( attacker.world(),  _( "%s misses you." ),
                                              u_see_me ? attacker.disp_name( false, true ) : _( "Something" ) );
                } else {
                    ccb::sim::messages::push( attacker.world(),  _( "You dodge %s." ),
                                              u_see_me ? attacker.disp_name() : _( "something" ) );
                }
            } else {
                ccb::sim::messages::push( attacker.world(),  _( "You dodge an attack from an unseen source." ) );
            }
        } else if( dealt_any ) {
            if( u_see_spot ) {
                sfx::play_variant_sound( world(), "melee_attack", "monster_melee_hit",
                                         sfx::get_heard_volume( world(), pos_bub() ) );
                if( !bp_hit->has_flag( json_flag_BIONIC_LIMB ) ) {
                    play_hurt_sfx( false );
                }
                ccb::sim::messages::push( attacker.world(),  m_bad, _( "%1$s hits your %2$s." ),
                                          u_see_me ? attacker.disp_name( false, true ) : _( "Something" ),
                                          body_part_name_accusative( bp_hit ) );
            } else {
                ccb::sim::messages::push( attacker.world(),  m_bad, _( "Something hits your %s." ),
                                          body_part_name_accusative( bp_hit ) );
            }
        } else if( u_see_spot ) {
            ccb::sim::messages::push( attacker.world(),
                                      _( "%1$s hits your %2$s, but your %3$s protects you." ),
                                      u_see_me ? attacker.disp_name( false, true ) : _( "Something" ),
                                      body_part_name_accusative( bp_hit ), skin_name() );
        } else {
            ccb::sim::messages::push( attacker.world(),
                                      _( "Something hits your %1$s, but your %2$s protects you." ),
                                      body_part_name_accusative( bp_hit ), skin_name() );
        }
        return;
    }
    if( !u_see_spot ) {
        return;
    }
    if( missed ) {
        if( !in_sleep_state() ) {
            if( monster_missed ) {
                ccb::sim::messages::push( attacker.world(),  _( "%1$s misses %2$s!" ),
                                          u_see_me ? attacker.disp_name( false, true ) : _( "Something" ), disp_name() );
            } else {
                ccb::sim::messages::push( attacker.world(),  _( "%1$s dodges %2$s attack." ),
                                          disp_name(), u_see_me ? attacker.name() : _( "something" ) );
            }
        }
    } else if( dealt_any ) {
        if( attacker.has_effect( effect_ridden ) && attacker.has_flag( mon_flag_RIDEABLE_MECH ) &&
            attacker.pos_bub() == observer.pos_bub() ) {
            ccb::sim::messages::push( attacker.world(),  m_good, _( "Your %1$s hits %2$s for %3$d damage!" ),
                                      attacker.name(), disp_name(),
                                      total_dealt );
        } else {
            ccb::sim::messages::push( attacker.world(),  _( "%1$s hits %2$s %3$s." ),
                                      u_see_me ? attacker.disp_name( false, true ) : _( "Something" ),
                                      disp_name( true ), body_part_name_accusative( bp_hit ) );
        }
    } else {
        ccb::sim::messages::push( attacker.world(),
                                  _( "%1$s hits %2$s %3$s but is stopped by %4$s %5$s." ),
                                  u_see_me ? attacker.disp_name( false, true ) : _( "Something" ),
                                  disp_name( true ), body_part_name_accusative( bp_hit ), disp_name( true ),
                                  skin_name() );
    }
}

void monster::on_monster_melee_outcome( const monster &attacker, const Character &observer,
                                        const bool u_see_me, const bool u_see_spot,
                                        const bool u_see_target, const bool missed, bool,
                                        const bool dealt_any, const int total_dealt,
                                        const bodypart_id & )
{
    if( missed || !u_see_spot ) {
        return;
    }
    if( dealt_any ) {
        if( attacker.has_effect( effect_ridden ) && attacker.has_flag( mon_flag_RIDEABLE_MECH ) &&
            attacker.pos_bub() == observer.pos_bub() ) {
            ccb::sim::messages::push( attacker.world(),  m_good, _( "Your %1$s hits %2$s for %3$d damage!" ),
                                      attacker.get_name(),
                                      disp_name(), total_dealt );
        }
        if( options_manager::get_option<bool>( ( world() != nullptr ? world()->options() : nullptr ),
                                               "LOG_MONSTER_ATTACK_MONSTER" ) ) {
            if( !u_see_me && u_see_target ) {
                ccb::sim::messages::push( attacker.world(),  _( "Something hits the %1$s!" ), disp_name() );
            } else if( !u_see_target ) {
                ccb::sim::messages::push( attacker.world(),  _( "The %1$s hits something!" ), attacker.name() );
            } else {
                ccb::sim::messages::push( attacker.world(),  _( "The %1$s hits %2$s!" ), attacker.name(),
                                          disp_name() );
            }
        }
    } else if( options_manager::get_option<bool>( ( world() != nullptr ? world()->options() : nullptr ),
               "LOG_MONSTER_ATTACK_MONSTER" ) ) {
        ccb::sim::messages::push( attacker.world(),  _( "%1$s hits %2$s but is stopped by its %3$s." ),
                                  u_see_me ? attacker.disp_name( false, true ) : _( "Something" ),
                                  disp_name(), skin_name() );
    }
}

int Character::cut_bleed_bonus_percent() const
{
    // Skill with cutting weapons deepens cut wounds, capped at +25%.
    const double bonus = 0.025 * get_skill_level( damage_cut->skill );
    return static_cast<int>( std::min( bonus, 0.25 ) * 100 );
}

void Character::practice_hit_proficiencies( const weakpoint_families &families )
{
    families.practice_hit( *this );
}

void Character::play_hurt_sfx( const bool death )
{
    sfx::do_player_death_hurt( *this, death );
}
