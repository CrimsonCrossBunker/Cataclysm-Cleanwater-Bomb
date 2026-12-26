
#include <algorithm>
#include <climits>
#include <cstdlib>
#include <list>
#include <map>
#include <memory>
#include <string>
#include "sim/session/viewport_presentation_port.h"
#include <utility>
#include <vector>

#include "domains/game/action.h"
#include "activities/activity_helpers.h"
#include "activities/activity_tracker.h"
#include "domains/character/addiction.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/character/effect.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/creatures/fungal_effects.h"
#include "domains/game/world_ops.h"
#include "domains/systems/game_constants.h"
#include "sim/world/world_runtime.h"
#include "domains/items/inventory.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "domains/map/line.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/missions/mission.h"
#include "domains/creatures/monster.h"
#include "domains/character/morale.h"
#include "domains/character/mutation.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "activities/player_activity.h"
#include "domains/map/point.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/character/skill.h"
#include "domains/character/sleep.h"
#include "domains/systems/sounds.h"
#include "domains/character/stomach.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/text_snippets.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/game/viewer.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/systems/weighted_list.h"
#include "domains/character/wound.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_thermal_wounds_ops.h"


static const bionic_id bio_sleep_shutdown( "bio_sleep_shutdown" );
static const damage_type_id damage_acid( "acid" );
static const damage_type_id damage_bash( "bash" );
static const damage_type_id damage_cut( "cut" );
static const damage_type_id damage_electric( "electric" );
static const damage_type_id damage_stab( "stab" );
static const efftype_id effect_adrenaline( "adrenaline" );
static const efftype_id effect_bandaged( "bandaged" );
static const efftype_id effect_bite( "bite" );
static const efftype_id effect_disinfected( "disinfected" );
static const efftype_id effect_incorporeal( "incorporeal" );
static const efftype_id effect_infected( "infected" );
static const efftype_id effect_mending( "mending" );
static const efftype_id effect_narcosis( "narcosis" );
static const json_character_flag json_flag_ACIDBLOOD( "ACIDBLOOD" );
static const json_character_flag json_flag_BIONIC_FAULTY( "BIONIC_FAULTY" );
static const json_character_flag json_flag_BIONIC_LIMB( "BIONIC_LIMB" );
static const json_character_flag json_flag_BIONIC_SHOCKPROOF( "BIONIC_SHOCKPROOF" );
static const json_character_flag json_flag_CANNOT_TAKE_DAMAGE( "CANNOT_TAKE_DAMAGE" );
static const json_character_flag json_flag_DISTRIBUTED_DAMAGE( "DISTRIBUTED_DAMAGE" );
static const json_character_flag json_flag_FREEZE_EFFECTS( "FREEZE_EFFECTS" );
static const mtype_id mon_player_blob( "mon_player_blob" );
static const trait_id trait_ADRENALINE( "ADRENALINE" );
static const wound_type_id wound_thermal_burn( "thermal_burn" );

namespace
{

void dispatch_damage_event( const ccb::sim::WorldRuntime *wr,
                            damage_event_participants &participants, character_id target,
                            const bodypart_id &part, int amount, int pain )
{
    participants.begin_notification();
    if( wr == nullptr || wr->events() == nullptr ) {
        return;
    }
    const cata::event event = cata::event::make<event_type::character_takes_damage>(
                                  target, amount, part.id(), pain );
    wr->events()->send_character_damage( event, participants );
}

bool roll_for_wounds_chance( const Character &who )
{
    const options_manager *const opts = who.world() != nullptr ? who.world()->options() : nullptr;
    const float chance = options_manager::get_option<float>( opts, "WOUND_CHANCE" );
    return chance >= 1.0f ||
           ( chance > 0.0f && ccb::sim::random::ratio( who.world(), chance, 1.0f ) );
}

void apply_filthy_clothing_infection( Character &who, const damage_instance &d,
                                      const dealt_damage_instance &dealt_dams,
                                      const bodypart_id &bp,
                                      const Character *player_character )
{
    bool dealt_melee = false;
    bool dealt_ranged = false;
    for( const damage_unit &du : d ) {
        if( !du.type->physical ) {
            continue;
        }
        if( !du.type->melee_only ) {
            dealt_ranged = true;
        } else {
            dealt_melee = true;
        }
    }
    const int sum_cover = who.inventory_state().worn.sum_filthy_cover( dealt_ranged, dealt_melee, bp );
    if( sum_cover <= 0 || bp->has_flag( json_flag_BIONIC_LIMB ) ) {
        return;
    }
    const int cut_type_dam = dealt_dams.type_damage( damage_cut ) +
                             dealt_dams.type_damage( damage_stab );
    const int combined_dam = dealt_dams.type_damage( damage_bash ) + ( cut_type_dam * 4 );
    const int infection_chance = ( combined_dam * sum_cover ) / 100;
    const ccb::sim::WorldRuntime *const rng_world =
        player_character != nullptr ? player_character->world() : who.world();
    if( ccb::sim::random::ratio( rng_world, infection_chance, 100 ) ) {
        if( who.has_effect( effect_bite, bp.id() ) ) {
            who.add_effect( effect_bite, 40_minutes, bp, true );
        } else if( who.has_effect( effect_infected, bp.id() ) ) {
            who.add_effect( effect_infected, 25_minutes, bp, true );
        } else {
            who.add_effect( effect_bite, 1_turns, bp, true );
        }
        who.add_msg_if_player( _( "Filth from your clothing has been embedded deep in the wound." ) );
    }
}

} // namespace
static const trait_id trait_SLIMESPAWNER( "SLIMESPAWNER" );

static float calc_bp_onhit_dur_scale( const Character &who, const bodypart_id &bp,
                                      const efftype_id &eff_id )
{
    float eff_scale = 1.0f;
    for( const effect &e : who.get_effects() ) {
        for( const effect_dur_mod &eff_dur_mod : e.get_effect_dur_scaling() ) {
            if( eff_dur_mod.effect_id != eff_id ) {
                continue;
            }
            if( eff_dur_mod.same_bp && e.get_bp() != bp ) {
                continue;
            }
            eff_scale *= eff_dur_mod.modifier;
        }
    }
    return eff_scale;
}

void Character::on_damage_of_type( const effect_source &source, int adjusted_damage,
                                   const damage_type_id &dt, const bodypart_id &bp )
{
    // Handle bp onhit effects
    bodypart *body_part = get_part( bp );
    const bool is_minor = bp->main_part != bp->id;
    add_msg_debug( debugmode::DF_CHARACTER, "Targeting limb %s with %d %s type damage", bp->name,
                   adjusted_damage, dt->name.translated() );
    // Damage as a percent of the limb's max hp or raw dmg for minor parts
    float dmg_ratio = is_minor ? adjusted_damage : 100 * adjusted_damage / body_part->get_hp_max();
    add_msg_debug( debugmode::DF_CHARACTER, "Main BP max hp %d, damage ratio %.1f",
                   body_part->get_hp_max(), dmg_ratio );
    for( const bp_onhit_effect &eff : body_part->get_onhit_effects( dt ) ) {
        if( dmg_ratio < eff.dmg_threshold ) {
            continue;
        }
        float scaling = ( dmg_ratio - eff.dmg_threshold ) / eff.scale_increment;
        int scaled_chance = roll_remainder( world(),  std::max( static_cast<float>( eff.chance ),
                                            eff.chance + eff.chance_dmg_scaling * scaling ) );
        add_msg_debug( debugmode::DF_CHARACTER, "Scaling factor %.1f, base chance %d%%, scaled chance %d%%",
                       scaling, eff.chance, scaled_chance );
        if( !ccb::sim::random::ratio( world(),  scaled_chance, 100 ) ) {
            continue;
        }

        // Scale based on damage done
        int scaled_dur = roll_remainder( world(),  std::max( static_cast<float>( eff.duration ),
                                         eff.duration + eff.duration_dmg_scaling * scaling ) );
        int scaled_int = roll_remainder( world(),  std::max( static_cast<float>( eff.intensity ),
                                         eff.intensity + eff.intensity_dmg_scaling * scaling ) );

        const float eff_scale = calc_bp_onhit_dur_scale( *this, body_part->get_id(), eff.id );
        scaled_dur = static_cast<int>( scaled_dur * eff_scale );

        add_msg_debug( debugmode::DF_CHARACTER,
                       "Atempting to add effect %s, scaled duration %d turns, scaled intensity %d, effect scaling %f",
                       eff.id.c_str(),
                       scaled_dur,
                       scaled_int,
                       eff_scale );

        // Handle intensity/duration clamping
        if( eff.max_intensity != INT_MAX ) {
            int prev_int = get_effect( eff.id, bp ).get_intensity();
            add_msg_debug( debugmode::DF_CHARACTER,
                           "Max intensity %d, current intensity %d", eff.max_intensity, prev_int );
            if( ( prev_int + scaled_int ) > eff.max_intensity ) {
                scaled_int = eff.max_intensity - prev_int;
                add_msg_debug( debugmode::DF_CHARACTER,
                               "Limiting added intensity to %d", scaled_int );
            }
        }
        if( eff.max_duration != INT_MAX ) {
            int prev_dur = to_turns<int>( get_effect( eff.id, bp ).get_duration() );
            add_msg_debug( debugmode::DF_CHARACTER,
                           "Max duration %d, current duration %d", eff.max_duration, prev_dur );
            if( ( prev_dur + scaled_dur ) > eff.max_duration ) {
                scaled_dur = eff.max_duration - prev_dur;
                add_msg_debug( debugmode::DF_CHARACTER,
                               "Limiting added duration to %d seconds", scaled_dur );
            }
        }
        // Add the effect globally if defined
        add_effect( source, eff.id, 1_turns * scaled_dur, eff.global ? bodypart_str_id::NULL_ID() : bp,
                    false, scaled_int );
    }
    // Electrical damage has a chance to temporarily incapacitate bionics in the damaged body_part.
    if( dt != damage_electric ) {
        return;
    }
    const time_duration min_disable_time = 10_turns * adjusted_damage;
    for( bionic &i : *body_state_.my_bionics ) {
        if( !i.powered ) {
            continue;
        }
        const bionic_data &info = i.info();
        if( info.has_flag( json_flag_BIONIC_SHOCKPROOF ) ||
            info.has_flag( json_flag_BIONIC_FAULTY ) ) {
            continue;
        }
        const std::map<bodypart_str_id, size_t> &bodyparts = info.occupied_bodyparts;
        if( bodyparts.find( bp.id() ) == bodyparts.end() ) {
            continue;
        }
        const int bp_hp = get_part_hp_cur( bp );
        if( ccb::sim::random::ratio( world(),  adjusted_damage * 3, bp_hp ) &&
            ccb::sim::random::chance( world(),  2 ) ) {
            if( i.incapacitated_time == 0_turns ) {
                add_msg_if_player( m_bad, _( "Your %s bionic shorts out!" ), info.name );
            }
            i.incapacitated_time += ccb::sim::random::range( world(),  min_disable_time,
                                    10 * min_disable_time );
        }
    }
}



void ccb::domains::character::apply_wound( Character &char_self,  bodypart_id bp, wound_type_id wd )
{
    if( bodypart::is_thermal_wound( wd ) ) {
        ccb::domains::character::apply_thermal_burn( char_self, bp, wd == wound_thermal_burn );
        return;
    }

    bodypart *body_bp = char_self.get_part( bp );
    if( body_bp != nullptr ) {
        body_bp->add_or_worsen_wound( char_self, wd );
    }
    char_self.mind().morale->on_stat_change( "perceived_pain", char_self.get_perceived_pain() );
}

void Character::update_wounds( time_duration time_passed )
{
    const bool freeze_thermal = has_flag( json_flag_FREEZE_EFFECTS );
    for( auto &bp : body ) {
        bp.second.update_wounds( time_passed, freeze_thermal );
    }
    mind_.morale->on_stat_change( "perceived_pain", get_perceived_pain() );
}

/*
    Where damage to character is actually applied to hit body parts
    Might be where to put bleed stuff rather than in player::deal_damage()
 */
void Character::apply_damage( Creature *source, bodypart_id hurt, int dam,
                              const bool bypass_med )
{
    damage_event_participants participants( *this, source );
    ccb::domains::character::apply_damage_internal( *this, participants, hurt, dam, bypass_med );
}

void ccb::domains::character::apply_damage_internal(
    Character &who, damage_event_participants &participants, bodypart_id hurt, int dam,
    bool bypass_med, const direct_hit *hit )
{
    if( participants.target() == nullptr || who.is_dead_state() ||
        who.has_effect( effect_incorporeal ) || who.has_flag( json_flag_CANNOT_TAKE_DAMAGE ) ) {
        return;
    }

    const character_id target = who.getID();
    const auto activity_generation = who.mind().activity.identity_generation();
    if( hurt == bodypart_str_id::NULL_ID() ) {
        debugmsg( "Wacky body part hurt!" );
        hurt = body_part_torso;
    }

    const bodypart_id part_to_damage = hurt->main_part;
    const bodypart_id hp_recipient =
        who.get_part_id( part_to_damage, body_part_filter::next_best, true );
    const auto &body_map = who.get_body();
    const auto recipient = body_map.find( hp_recipient.id() );
    const std::uint64_t hp_identity = recipient == body_map.end() ? 0 :
                                      recipient->second.identity_generation();
    const int dam_to_bodypart = recipient == body_map.end() ? 0 :
                                std::min( dam, recipient->second.get_hp_cur() );
    int hp_loss = 0;
    const std::uint64_t prior_damage_generation = who.body_state().damage_record_generation;

    if( who.has_flag( json_flag_DISTRIBUTED_DAMAGE ) ) {
        int num_limbs = 0;
        for( const std::pair<const bodypart_str_id, bodypart> &elem : body_map ) {
            if( elem.first != bodypart_str_id::NULL_ID() ) {
                num_limbs++;
            }
        }
        const int dam_per_part = dam / num_limbs;
        for( const bodypart_id &bp : who.get_all_body_parts() ) {
            if( bp->main_part ) {
                if( bp == hp_recipient && who.has_part( bp ) ) {
                    hp_loss = dam_per_part;
                }
                who.mod_part_hp_cur( bp, -dam_per_part );
                if( !participants.same_target() ) {
                    break;
                }
            }
        }
    } else if( recipient != body_map.end() ) {
        hp_loss = dam_to_bodypart;
        who.mod_part_hp_cur( part_to_damage, -hp_loss );
    }
    if( participants.same_target() ) {
        const bool record_contact =
            who.body_state().damage_record_generation == prior_damage_generation;
        if( record_contact ) {
            remember_damage( who, hp_recipient.id(), hp_identity, hp_loss,
                             hit != nullptr ? hit->pain_added : 0 );
        }
        if( hit != nullptr ) {
            commit_thermal_contact( who, hit->thermal, hit->dealt, hit->wound_roll, record_contact );
        }
    }
    dispatch_damage_event( who.world(), participants, target, part_to_damage, dam_to_bodypart, 0 );
    if( participants.target() == nullptr ||
        who.mind().activity.identity_generation() != activity_generation ) {
        return;
    }

    item &weapon = who.inventory_state().weapon;
    if( !weapon.is_null() && !who.can_wield( weapon ).success() &&
        who.can_drop( weapon ).success() ) {
        who.add_msg_if_player( _( "You are no longer able to wield your %s and drop it!" ),
                               weapon.display_name() );
        put_into_vehicle_or_drop( who, item_drop_reason::tumbling, { weapon } );
        if( participants.target() == nullptr ||
            who.mind().activity.identity_generation() != activity_generation ) {
            return;
        }
        who.i_rem( &weapon );
    }
    const Creature *const current_source = participants.source();
    if( who.has_effect( effect_mending, part_to_damage.id() ) &&
        ( current_source == nullptr || !current_source->is_hallucination() ) ) {
        effect &e = who.get_effect( effect_mending, part_to_damage );
        e.mod_duration( -e.get_max_duration() * ( dam / 20.0f ) );
    }
    if( dam > who.get_painkiller() ) {
        who.on_hurt( participants.source() );
        if( participants.target() == nullptr ) {
            return;
        }
    }
    if( !bypass_med ) {
        const ccb::sim::WorldRuntime *const rng_wr =
            current_source != nullptr ? current_source->world() : who.world();
        int remove_med = roll_remainder( rng_wr, dam / 5.0f );
        if( remove_med > 0 && who.has_effect( effect_bandaged, part_to_damage.id() ) ) {
            remove_med -= reduce_healing_effect( who, effect_bandaged, remove_med, part_to_damage );
        }
        if( remove_med > 0 && who.has_effect( effect_disinfected, part_to_damage.id() ) ) {
            reduce_healing_effect( who, effect_disinfected, remove_med, part_to_damage );
        }
    }
}

bool ccb::domains::character::is_within_wound_limit_for_bp( const Character &char_self,
        const bodypart_id bp, wound_type_id wound_id )
{
    if( wound_id->get_limit() == 0 ) {
        return true;
    }

    const std::vector present_wounds = char_self.get_part( bp )->get_wounds();
    const int amount = std::count_if( present_wounds.begin(),
    present_wounds.end(), [wound_id]( wound wd ) {
        return wd.type == wound_id;
    } );

    return amount < wound_id->get_limit();
}

void ccb::domains::character::apply_random_wound( Character &char_self,  bodypart_id bp,
        const damage_instance &d )
{
    weighted_int_list<wound_type_id> possible_wounds;
    for( const auto &[potential_wound, wound_weight] : bp->potential_wounds ) {
        if( bodypart::is_thermal_wound( potential_wound.id ) ) {
            continue;
        }
        for( const damage_unit &du : d.damage_units ) {
            const bool damage_within_limits = du.amount >= potential_wound.damage_required.first &&
                                              du.amount <= potential_wound.damage_required.second;
            const bool damage_type_matches = std::find( potential_wound.damage_type.begin(),
                                             potential_wound.damage_type.end(), du.type ) != potential_wound.damage_type.end();
            const bool iwwlfb = ccb::domains::character::is_within_wound_limit_for_bp( char_self,  bp,
                                potential_wound.id );

            if( damage_within_limits && damage_type_matches && iwwlfb ) {
                possible_wounds.add( potential_wound.id, wound_weight );
            }
        }
    }
    if( !possible_wounds.empty() ) {
        if( bodypart *part = char_self.get_part( bp ) ) {
            part->add_or_worsen_wound( char_self,
                                       *possible_wounds.pick( ccb::sim::random::bits( char_self.world() ) ),
                                       /*allow_thermal=*/false );
            char_self.mind().morale->on_stat_change(
                "perceived_pain", char_self.get_perceived_pain() );
        }
    }
}

dealt_damage_instance Character::deal_damage( Creature *source, bodypart_id bp,
        const damage_instance &d, const weakpoint_attack &attack, const weakpoint & )
{
    const map *const here = ( world() != nullptr && world()->active_map_context() != nullptr ) ?
                            &active_map() : nullptr;

    if( has_effect( effect_incorporeal ) || has_flag( json_flag_CANNOT_TAKE_DAMAGE ) ) {
        return dealt_damage_instance();
    }

    damage_event_participants participants( *this, source );
    if( participants.target() == nullptr ) {
        return dealt_damage_instance();
    }
    character_damage_context hit{ participants, std::nullopt };
    source = participants.source();
    dealt_damage_instance dealt_dams = deal_damage_impl( source, bp, d, attack, weakpoint(), &hit );
    if( participants.target() == nullptr ) {
        return dealt_dams;
    }
    source = participants.source();
    const int dam = dealt_dams.total_damage();

    if( dam > 0 && here != nullptr && world() != nullptr && world()->player_view() != nullptr &&
        world()->player_view()->sees( *here, pos_bub( *here ) ) ) {
        const tripoint_bub_ms pos = pos_bub( *here );
        const int max_hp = get_hp_max();
        const float frac = max_hp > 0 ? static_cast<float>( dam ) / max_hp : 1.0f;
        ccb::sim::session::draw_hit_player( *this, dam, frac, source );

        if( source != nullptr && world()->primary_character() == this ) {
            const tripoint_bub_ms source_pos = source->pos_bub( *here );
            SCT.add( pos.xy().raw(),
                     direction_from( point::zero, point( pos.x() - source_pos.x(), pos.y() - source_pos.y() ) ),
                     get_hp_bar( dam, get_hp_max( bp ) ).first, m_bad, body_part_name( bp ), m_neutral );
        }
    }

    if( has_trait( trait_SLIMESPAWNER ) && dam >= 10 && here != nullptr && world() != nullptr &&
        ccb::sim::random::chance( ( source != nullptr ? source->world() : world() ), 20 - dam ) ) {
        monster *const slime = ccb::domains::game::place_critter_around(
                                   *world(), mon_player_blob, pos_bub( *here ), 1 );
        if( participants.target() == nullptr ) {
            return dealt_dams;
        }
        if( slime != nullptr ) {
            slime->friendly = -1;
            add_msg_if_player( m_warning, _( "A mass of slime is torn from you, and moves on its own!" ) );
        }
        source = participants.source();
    }

    Character *const player_character = world() != nullptr ? world()->primary_character() : nullptr;
    const int cut_dam = dealt_dams.type_damage( damage_cut );
    if( player_character != nullptr && source != nullptr && has_flag( json_flag_ACIDBLOOD ) &&
        !bp->has_flag( json_flag_BIONIC_LIMB ) &&
        !ccb::sim::random::chance( player_character->world(), 3 ) &&
        ( dam >= 4 || cut_dam > 0 ) && rl_dist( player_character->pos_abs(), source->pos_abs() ) <= 1 ) {
        add_msg_player_or_npc( m_good,
                               _( "Your acidic blood splashes %s in mid-attack!" ),
                               _( "<npcname>'s acidic blood splashes on %s in mid-attack!" ),
                               source->disp_name() );
        damage_instance acidblood_damage;
        acidblood_damage.add_damage(
            damage_acid, ccb::sim::random::range( player_character->world(), 4, 16 ) );
        const bool hit_arms = !ccb::sim::random::chance( player_character->world(), 4 );
        source->deal_damage( this, hit_arms ? body_part_arm_l : body_part_torso, acidblood_damage );
        if( participants.target() == nullptr ) {
            return dealt_dams;
        }
        if( Creature *current_source = participants.source() ) {
            current_source->deal_damage(
                this, hit_arms ? body_part_arm_r : body_part_head, acidblood_damage );
            if( participants.target() == nullptr ) {
                return dealt_dams;
            }
        }
    }

    int recoil_mul = 100;
    if( bp == body_part_hand_l || bp == body_part_arm_l ||
        bp == body_part_hand_r || bp == body_part_arm_r ) {
        recoil_mul = 200;
    } else if( bp == bodypart_str_id::NULL_ID() ) {
        debugmsg( "Wacky body part hit!" );
    }
    body_state_.recoil = std::min( MAX_RECOIL,
                                   body_state_.recoil + recoil_mul * inventory_.weapon.volume() / 250_ml );

    apply_filthy_clothing_infection( *this, d, dealt_dams, bp, player_character );

    if( hit.wound_roll ? *hit.wound_roll : roll_for_wounds_chance( *this ) ) {
        ccb::domains::character::apply_random_wound( *this, bp, d );
    }

    on_hurt( participants.source() );
    return dealt_dams;
}

void Character::hurtall( int dam, Creature *source, bool disturb /*= true*/ )
{
    if( is_dead_state() || has_effect( effect_incorporeal ) ||
        dam <= 0 || has_flag( json_flag_CANNOT_TAKE_DAMAGE ) ) {
        return;
    }

    damage_event_participants participants( *this, source );
    if( participants.target() == nullptr ) {
        return;
    }
    const character_id target = getID();
    const int pain = mod_pain( dam );
    if( participants.target() == nullptr ) {
        return;
    }

    std::vector<bodypart_id> body_parts = get_all_body_parts( get_body_part_flags::only_main );
    for( const bodypart_id &bp : body_parts ) {
        const bodypart_id hp_recipient = get_part_id( bp, body_part_filter::next_best, true );
        const auto recipient = body.find( hp_recipient.id() );
        if( recipient == body.end() ) {
            continue;
        }
        const std::uint64_t hp_identity = recipient->second.identity_generation();
        const int dam_to_bodypart = std::min( dam, recipient->second.get_hp_cur() );
        const int pain_to_bodypart = pain / body_parts.size();
        ccb::domains::character::remember_damage(
            *this, hp_recipient.id(), hp_identity, dam_to_bodypart, pain_to_bodypart );
        mod_part_hp_cur( hp_recipient, -dam_to_bodypart );

        dispatch_damage_event( world(), participants, target, bp, dam_to_bodypart, pain_to_bodypart );
        if( participants.target() == nullptr ) {
            return;
        }
    }

    on_hurt( participants.source(), disturb );
}

int ccb::domains::character::hitall( Character &char_self,  int dam, int vary, Creature *source )
{
    int damage_taken = 0;
    for( const bodypart_id &bp : char_self.get_all_body_parts( get_body_part_flags::only_main ) ) {
        int ddam = vary ? dam * ccb::sim::random::range( char_self.world(),  100 - vary, 100 ) / 100 : dam;
        // FIXME: Hardcoded damage type
        damage_instance damage( damage_bash, ddam );
        damage_taken += char_self.deal_damage( source, bp, damage ).total_damage();
    }
    return damage_taken;
}

void Character::on_hurt( Creature *source, bool disturb /*= true*/ )
{
    const map *const here = ( world() != nullptr && world()->active_map_context() != nullptr ) ?
                            &active_map() : nullptr;

    // If we actually know the source, and the source is the player, flag the NPC as being unjustly attacked
    if( source && world() != nullptr && source == world()->primary_character() ) {
        mark_hit_by_player_if_not_hostile();
    }

    if( has_trait( trait_ADRENALINE ) && !has_effect( effect_adrenaline ) &&
        ( get_part_hp_cur( body_part_head ) < 25 ||
          get_part_hp_cur( body_part_torso ) < 15 ) ) {
        add_effect( effect_adrenaline, 20_minutes );
    }

    if( disturb ) {
        if( in_sleep_state() && !has_bionic( bio_sleep_shutdown ) ) {
            wake_up();
        }
        if( world() != nullptr && world()->distractions().distraction_attack &&
            world()->primary_character() == this && !has_effect( effect_narcosis ) ) {
            if( source != nullptr ) {
                if( here != nullptr && sees( *here, *source ) ) {
                    ccb::domains::game::cancel_activity_or_ignore_query( *world(), distraction_type::attacked,
                            string_format( _( "You were attacked by %s!" ), source->disp_name() ) );
                } else {
                    ccb::domains::game::cancel_activity_or_ignore_query( *world(), distraction_type::attacked,
                            _( "You were attacked by something you can't see!" ) );
                }
            } else {
                ccb::domains::game::cancel_activity_or_ignore_query( *world(), distraction_type::attacked,
                        _( "You were hurt!" ) );
            }
        }
    }

    if( is_dead_state() ) {
        set_killer( source );
    }
}



int ccb::domains::character::get_lowest_hp( const Character &char_self )
{
    // Set lowest_hp to an arbitrarily large number.
    int lowest_hp = INT_MAX;
    for( const std::pair<const bodypart_str_id, bodypart> &elem : char_self.get_body() ) {
        const int cur_hp = elem.second.get_hp_cur();
        if( cur_hp < lowest_hp ) {
            lowest_hp = cur_hp;
        }
    }
    return lowest_hp;
}

int ccb::domains::character::get_highest_hp( const Character &char_self )
{
    // Set lowest_hp to an arbitrarily large number.
    int highest_hp = INT_MIN;
    for( const std::pair<const bodypart_str_id, bodypart> &elem : char_self.get_body() ) {
        const int cur_hp = elem.second.get_hp_cur();
        if( cur_hp > highest_hp ) {
            highest_hp = cur_hp;
        }
    }
    return highest_hp;
}


bool ccb::domains::character::immune_to( const Character &char_self,  const bodypart_id &bp,
        damage_unit dam )
{
    if( char_self.is_immune_damage( dam.type ) ||
        char_self.has_effect( effect_incorporeal ) || char_self.has_flag( json_flag_CANNOT_TAKE_DAMAGE ) ) {
        return true;
    }

    ccb::domains::character::passive_absorb_hit( char_self,  bp, dam );

    char_self.inventory_state().worn.damage_mitigate( bp, dam );

    return dam.amount <= 0;
}



int Character::hp_percentage() const
{
    const bodypart_id head_id = bodypart_id( "head" );
    const bodypart_id torso_id = bodypart_id( "torso" );
    int total_cur = 0;
    int total_max = 0;
    // Head and torso HP are weighted 3x and 2x, respectively
    total_cur = get_part_hp_cur( head_id ) * 3 + get_part_hp_cur( torso_id ) * 2;
    total_max = get_part_hp_max( head_id ) * 3 + get_part_hp_max( torso_id ) * 2;
    for( const std::pair< const bodypart_str_id, bodypart> &elem : get_body() ) {
        total_cur += elem.second.get_hp_cur();
        total_max += elem.second.get_hp_max();
    }

    return ( 100 * total_cur ) / total_max;
}
