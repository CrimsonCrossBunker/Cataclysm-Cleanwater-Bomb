#include "npc_internal.h"
#include "domains/systems/cata_assert.h"
#include "domains/character/char_combat_ops.h"
#include "domains/game/world_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/vehicles/vehicle_autopilot_planner.h"
#include "sim/world/world_runtime.h"
#include "domains/character/player_control.h"
#include "domains/systems/messages.h"
#include "domains/npc/npc.h"
#include "domains/vehicles/vehicle.h"
#include "domains/map/map.h"

static const efftype_id effect_drunk( "drunk" );
static const efftype_id effect_high( "high" );
static const faction_id faction_amf( "amf" );
static const json_character_flag json_flag_SAPIOVORE( "SAPIOVORE" );
static const overmap_location_str_id overmap_location_source_of_ammo( "source_of_ammo" );
static const overmap_location_str_id overmap_location_source_of_anything( "source_of_anything" );
static const overmap_location_str_id overmap_location_source_of_drink( "source_of_drink" );
static const overmap_location_str_id overmap_location_source_of_food( "source_of_food" );
static const overmap_location_str_id overmap_location_source_of_guns( "source_of_guns" );
static const overmap_location_str_id overmap_location_source_of_safety( "source_of_safety" );
static const overmap_location_str_id overmap_location_source_of_weapons( "source_of_weapons" );
static const trait_id trait_TERRIFYING( "TERRIFYING" );

character_id npc::opinion_owner() const
{
    // Old saves have only op_of_u. Bind that slot to the world owner, never to
    // whichever remote participant happens to speak to the NPC first.
    if( legacy_opinion_owner.is_valid() ) {
        return legacy_opinion_owner;
    }
    const ccb::sim::WorldRuntime *const rt = world();
    if( rt == nullptr || rt->primary_character() == nullptr ) {
        return character_id();
    }
    return rt->player().getID();
}

const npc_opinion &npc::opinion_of( const character_id who ) const
{
    if( who == opinion_owner() ) {
        return op_of_u;
    }
    const auto found = opinions.find( who );
    if( found != opinions.end() ) {
        return found->second;
    }
    static const npc_opinion neutral;
    return neutral;
}

npc_opinion &npc::opinion_of( const character_id who )
{
    cata_assert( who.is_valid() );
    if( !legacy_opinion_owner.is_valid() ) {
        legacy_opinion_owner = opinion_owner();
    }
    if( who == legacy_opinion_owner ) {
        return op_of_u;
    }
    return opinions[who];
}

void npc::form_opinion( const Character &you )
{
    npc_opinion &opinion = opinion_of( you.getID() );
    opinion = get_opinion_values( you );

    decide_needs();
    for( const npc_need &i : needs ) {
        if( i == need_food || i == need_drink ) {
            opinion.value += 2;
        }
    }

    if( opinion.fear < personality.bravery + 10 &&
        opinion.fear - personality.aggression > -10 && opinion.trust > -8 ) {
        set_attitude( NPCATT_TALK );
    } else if( opinion.fear - 2 * personality.aggression - personality.bravery < -30 ) {
        set_attitude( NPCATT_KILL );
    } else if( identity_.my_fac && identity_.my_fac->likes_u < -10 ) {
        if( is_player_ally() ) {
            mutiny();
        }
        set_attitude( NPCATT_KILL );
    } else {
        set_attitude( NPCATT_FLEE_TEMP );
    }

    add_msg_debug( debugmode::DF_NPC, "%s formed an opinion of you: %s", get_name(),
                   npc_attitude_id( attitude ) );
}

npc_opinion npc::get_opinion_values( const Character &you ) const
{
    npc_opinion npc_values = opinion_of( you.getID() );

    const item_location weapon = you.get_wielded_item();
    // FEAR
    if( !you.is_armed() ) {
        // Unarmed, but actually unarmed ("unarmed weapons" are not unarmed)
        npc_values.fear -= 3;
    } else if( weapon->is_gun() ) {
        // TODO: Make bows not guns
        if( weapon->has_flag( flag_PRIMITIVE_RANGED_WEAPON ) ) {
            npc_values.fear += 2;
        } else {
            npc_values.fear += 6;
        }
    } else if( ccb::domains::character::evaluate_weapon( you,  *weapon ) > 20 ) {
        npc_values.fear += 2;
    }

    ///\EFFECT_STR increases NPC fear of the player
    npc_values.fear += ( you.get_str_base() / 4 ) - 2;

    // is your health low
    for( const std::pair<const bodypart_str_id, bodypart> &elem : you.get_body() ) {
        const int hp_max = elem.second.get_hp_max();
        const int hp_cur = elem.second.get_hp_cur();
        if( hp_cur <= hp_max / 2 ) {
            npc_values.fear--;
        }
    }

    // is my health low
    for( const std::pair<const bodypart_str_id, bodypart> &elem : get_body() ) {
        const int hp_max = elem.second.get_hp_max();
        const int hp_cur = elem.second.get_hp_cur();
        if( hp_cur <= hp_max / 2 ) {
            npc_values.fear++;
        }
    }

    if( you.has_flag( json_flag_SAPIOVORE ) ) {
        npc_values.fear += 10; // Sapiovores = Scary
    }
    if( you.has_trait( trait_TERRIFYING ) ) {
        npc_values.fear += 6;
    }

    int u_ugly = you.ugliness();

    npc_values.fear += u_ugly / 2;
    npc_values.trust -= u_ugly / 3;

    if( you.get_stim() > 20 ) {
        npc_values.fear++;
    }

    if( you.has_effect( effect_drunk ) ) {
        npc_values.fear -= 2;
    }

    // TRUST
    if( op_of_u.fear > 0 ) {
        npc_values.trust -= 3;
    } else {
        npc_values.trust += 1;
    }

    if( weapon && weapon->is_gun() ) {
        npc_values.trust -= 2;
    } else if( !you.is_armed() ) {
        npc_values.trust += 2;
    }

    // TODO: More effects
    if( you.has_effect( effect_high ) ) {
        npc_values.trust -= 1;
    }
    if( you.has_effect( effect_drunk ) ) {
        npc_values.trust -= 2;
    }
    if( you.get_stim() > 20 || you.get_stim() < -20 ) {
        npc_values.trust -= 1;
    }
    if( you.get_painkiller() > 30 ) {
        npc_values.trust -= 1;
    }

    if( op_of_u.trust > 0 ) {
        // Trust is worth a lot right now
        npc_values.trust /= 2;
    }

    // VALUE
    npc_values.value = 0;
    for( const std::pair<const bodypart_str_id, bodypart> &elem : get_body() ) {
        if( elem.second.get_hp_cur() < elem.second.get_hp_max() * 0.8f ) {
            npc_values.value++;
        }
    }

    return npc_values;
}

void npc::mutiny()
{
    ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr && rt->player_view() != nullptr );
    const map &here = rt->current_map();

    if( !identity_.my_fac || !is_player_ally() ) {
        return;
    }
    viewer &player_view = *rt->player_view();
    const bool seen = player_view.sees( here, pos_bub( here ) );
    if( seen ) {
        ccb::sim::messages::push( here.world(),  m_bad,
                                  _( "%s is tired of your incompetent leadership and abuse!" ), disp_name() );
    }
    // NPCs leaving your faction due to mistreatment further reduce their opinion of you
    if( identity_.my_fac->likes_u < -10 ) {
        op_of_u.trust += identity_.my_fac->respects_u / 10;
        op_of_u.anger += identity_.my_fac->likes_u / 10;
    }
    // NPCs leaving your faction for abuse reduce the hatred your (remaining) followers
    // feel for you, but also reduces their respect for you.
    identity_.my_fac->likes_u = std::max( 0, identity_.my_fac->likes_u / 2 + 10 );
    identity_.my_fac->respects_u -= 5;
    identity_.my_fac->trusts_u -= 5;
    ccb::domains::game::remove_npc_follower( *rt, getID() );
    set_follower_leader( character_id() );
    set_fac( faction_amf );
    rules = npc_follower_rules(); // Mutinous NPCs no longer follower your rules
    job.clear_all_priorities();
    if( assigned_camp ) {
        assigned_camp = std::nullopt;
    }
    chatbin.first_topic = chatbin.talk_stranger_neutral;
    set_attitude( NPCATT_NULL );
    say( _( "<follower_mutiny>  Adios, motherfucker!" ), sounds::sound_t::order );
    if( seen ) {
        identity_.my_fac->known_by_u = true;
    }
}

float npc::vehicle_danger( int radius ) const
{
    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr );
    map &here = rt->current_map();
    const tripoint_bub_ms pos = pos_bub( here );

    const tripoint_bub_ms from( pos.x() - radius, pos.y() - radius, pos.z() );
    const tripoint_bub_ms to( pos.x() + radius, pos.y() + radius, pos.z() );
    VehicleList vehicles = here.get_vehicles( from, to );

    int danger = -1;

    // TODO: check for most dangerous vehicle?
    for( size_t i = 0; i < vehicles.size(); ++i ) {
        const wrapped_vehicle &wrapped_veh = vehicles[i];
        if( wrapped_veh.v->is_moving() ) {
            const auto &points_to_check = ccb::domains::vehicles::autopilot::immediate_path( *( wrapped_veh.v ),
                                          &here );
            point_abs_ms p( pos_abs().xy() );
            if( points_to_check.find( p ) != points_to_check.end() ) {
                danger = i;
            }
        }
    }
    return danger;
}

bool npc::turned_hostile() const
{
    return turned_hostile( opinion_owner() );
}

bool npc::turned_hostile( const character_id who ) const
{
    return opinion_of( who ).anger >= hostile_anger_level( who );
}

int npc::hostile_anger_level() const
{
    return hostile_anger_level( opinion_owner() );
}

int npc::hostile_anger_level( const character_id who ) const
{
    return 20 + opinion_of( who ).fear - personality.aggression;
}

void npc::make_angry()
{
    if( is_enemy() ) {
        return; // We're already angry!
    }

    // player allies that become angry should stop being player allies
    if( is_player_ally() ) {
        mutiny();
    }

    // Make associated faction, if any, angry at the player too.
    if( identity_.my_fac && !identity_.my_fac->lone_wolf_faction &&
        identity_.my_fac->id != faction_amf ) {
        identity_.my_fac->likes_u = std::min( -15, identity_.my_fac->likes_u - 5 );
        identity_.my_fac->respects_u = std::min( -15, identity_.my_fac->respects_u - 5 );
        identity_.my_fac->trusts_u = std::min( -15, identity_.my_fac->trusts_u - 5 );
    }
    if( op_of_u.fear > 10 + personality.aggression + personality.bravery ) {
        set_attitude( NPCATT_FLEE_TEMP ); // We don't want to take u on!
    } else {
        set_attitude( NPCATT_KILL ); // Yeah, we think we could take you!
    }
}

void npc::on_attacked( const Creature &attacker, const bool intentional )
{
    const ccb::sim::WorldRuntime *const self_rt = world();
    cata_assert( self_rt != nullptr && self_rt->active_map_context() != nullptr );
    map &here = self_rt->current_map();

    hallucination_die( &here, nullptr );

    const ccb::sim::WorldRuntime *const rt = attacker.world() != nullptr ? attacker.world() :
            self_rt;
    if( rt != nullptr && rt->controls() != nullptr && rt->controls()->controlled( attacker ) &&
        !is_enemy() && !is_dead() && !guaranteed_hostile() ) {
        if( is_player_ally() ) {
            // Allies give the player some leeway for stray fire, but deliberate
            // attacks or repeated mistakes wear down their loyalty.
            const int trust_loss = intentional ? 5 : 3;
            op_of_u.trust -= trust_loss;
            op_of_u.anger += trust_loss;

            if( op_of_u.trust < 5 || turned_hostile() ) {
                make_angry();
            } else {
                add_msg_if_player_sees( *this, m_warning,
                                        _( "%s is upset but stays loyal." ),
                                        disp_name() );
            }
        } else {
            make_angry();
        }
        hit_by_player = true;
    }
}

int npc::assigned_missions_value() const
{
    int ret = 0;
    for( ::mission *m : chatbin.missions_assigned ) {
        ret += m->get_value();
    }
    return ret;
}

// Legacy need ranking. Scores each need 0-20, sorts by urgency.
// The behavior tree (npc_behavior.json + character_oracle.cpp)
// is the intended replacement for survival needs. See #28681.
void npc::decide_needs()
{
    const item_location weapon = get_wielded_item();
    std::array<double, num_needs> needrank;
    for( double &elem : needrank ) {
        elem = 20;
    }
    if( weapon && weapon->is_gun() ) {
        units::energy energy_drain = ccb::domains::items::get_gun_energy_drain( *( weapon ) );
        if( energy_drain > 0_kJ ) {
            units::energy energy_charges = ccb::domains::items::energy_remaining( *( weapon ),  this );
            needrank[need_ammo] = static_cast<double>( energy_charges / energy_drain );
        } else {
            const ammotype ammo_type = weapon->ammo_type();
            if( ammo_type != ammotype::NULL_ID() ) {
                needrank[need_ammo] = ccb::domains::character::get_ammo( *this,  ammo_type ).size();
            }
        }
        needrank[need_ammo] *= 5;
    }
    if( !base_location ) {
        needrank[need_safety] = 1;
    }

    const item &weap = weapon ? *weapon : null_item_reference();
    needrank[need_weapon] = ccb::domains::character::evaluate_weapon( *this,  weap );
    needrank[need_food] = 15 - get_hunger();
    needrank[need_drink] = 15 - get_thirst();
    ccb::domains::character::cache_visit_items_with( *this,  "is_food",
    &item::is_food, [&]( const item_location & it ) {
        needrank[ need_food ] += ccb::domains::character::nutrition_for( *this,  *it ) / 4.0;
        needrank[ need_drink ] += it->get_comestible()->quench / 4.0;
    } );
    needs.clear();
    size_t j;
    bool serious = false;
    for( int i = 1; i < num_needs; i++ ) {
        if( needrank[i] < 10 ) {
            serious = true;
        }
    }
    if( !serious ) {
        needs.push_back( need_none );
        needrank[0] = 10;
    }
    for( int i = 1; i < num_needs; i++ ) {
        if( needrank[i] < 20 ) {
            for( j = 0; j < needs.size(); j++ ) {
                if( needrank[i] < needrank[needs[j]] ) {
                    needs.insert( needs.begin() + j, static_cast<npc_need>( i ) );
                    j = needs.size() + 1;
                }
            }
            if( j == needs.size() ) {
                needs.push_back( static_cast<npc_need>( i ) );
            }
        }
    }
}

std::string npc::opinion_text() const
{
    return opinion_text( opinion_owner() );
}

std::string npc::opinion_text( const character_id who ) const
{
    const npc_opinion &opinion = opinion_of( who );
    std::string ret;
    std::string desc;

    if( opinion.trust <= -10 ) {
        desc = _( "Completely untrusting" );
    } else if( opinion.trust <= -6 ) {
        desc = _( "Very untrusting" );
    } else if( opinion.trust <= -3 ) {
        desc = _( "Untrusting" );
    } else if( opinion.trust <= 2 ) {
        desc = _( "Uneasy" );
    } else if( opinion.trust <= 4 ) {
        desc = _( "Trusting" );
    } else if( opinion.trust < 10 ) {
        desc = _( "Very trusting" );
    } else {
        desc = _( "Completely trusting" );
    }

    ret += string_format( _( "Trust: %d (%s);\n" ), opinion.trust, desc );

    if( opinion.fear <= -10 ) {
        desc = _( "Thinks you're laughably harmless" );
    } else if( opinion.fear <= -6 ) {
        desc = _( "Thinks you're harmless" );
    } else if( opinion.fear <= -3 ) {
        desc = _( "Unafraid" );
    } else if( opinion.fear <= 2 ) {
        desc = _( "Wary" );
    } else if( opinion.fear <= 5 ) {
        desc = _( "Afraid" );
    } else if( opinion.fear < 10 ) {
        desc = _( "Very afraid" );
    } else {
        desc = _( "Terrified" );
    }

    ret += string_format( _( "Fear: %d (%s);\n" ), opinion.fear, desc );

    if( opinion.value <= -10 ) {
        desc = _( "Considers you a major liability" );
    } else if( opinion.value <= -6 ) {
        desc = _( "Considers you a burden" );
    } else if( opinion.value <= -3 ) {
        desc = _( "Considers you an annoyance" );
    } else if( opinion.value <= 2 ) {
        desc = _( "Doesn't care about you" );
    } else if( opinion.value <= 5 ) {
        desc = _( "Values your presence" );
    } else if( opinion.value < 10 ) {
        desc = _( "Treasures you" );
    } else {
        desc = _( "Best Friends Forever!" );
    }

    ret += string_format( _( "Value: %d (%s);\n" ), opinion.value, desc );

    if( opinion.anger <= -10 ) {
        desc = _( "You can do no wrong!" );
    } else if( opinion.anger <= -6 ) {
        desc = _( "You're good people" );
    } else if( opinion.anger <= -3 ) {
        desc = _( "Thinks well of you" );
    } else if( opinion.anger <= 2 ) {
        desc = _( "Ambivalent" );
    } else if( opinion.anger <= 5 ) {
        desc = _( "Pissed off" );
    } else if( opinion.anger < 10 ) {
        desc = _( "Angry" );
    } else {
        desc = _( "About to kill you" );
    }

    ret += string_format( _( "Anger: %d (%s)." ), opinion.anger, desc );

    return ret;
}

void npc::add_new_mission( class mission *miss )
{
    chatbin.add_new_mission( miss );
}

const std::array<std::pair<std::string, overmap_location_str_id>, npc_need::num_needs>
npc::need_data = {
    {
        { "need_none", overmap_location_source_of_anything },
        { "need_ammo", overmap_location_source_of_ammo },
        { "need_weapon", overmap_location_source_of_weapons},
        { "need_gun", overmap_location_source_of_guns },
        { "need_food", overmap_location_source_of_food},
        { "need_drink", overmap_location_source_of_drink },
        { "need_safety", overmap_location_source_of_safety }
    }
};

std::string npc::get_need_str_id( const npc_need &need )
{
    return need_data[static_cast<size_t>( need )].first;
}

overmap_location_str_id npc::get_location_for( const npc_need &need )
{
    return need_data[static_cast<size_t>( need )].second;
}

std::ostream &operator<< ( std::ostream &os, const npc_need &need )
{
    return os << npc::get_need_str_id( need );
}

void npc::set_companion_mission( npc &p, const mission_id &miss_id )
{
    const tripoint_abs_omt omt_pos = p.pos_abs_omt();
    set_companion_mission( omt_pos, p.companion_mission_role_id, miss_id );
}

void npc::set_companion_mission( const tripoint_abs_omt &omt_pos, const std::string &role_id,
                                 const mission_id &miss_id )
{
    comp_mission.position = omt_pos;
    comp_mission.miss_id = miss_id;
    comp_mission.role_id = role_id;
}

void npc::set_companion_mission( const tripoint_abs_omt &omt_pos, const std::string &role_id,
                                 const mission_id &miss_id, const tripoint_abs_omt &destination )
{
    comp_mission.position = omt_pos;
    comp_mission.miss_id = miss_id;
    comp_mission.role_id = role_id;
    comp_mission.destination = destination;
}

void npc::reset_companion_mission()
{
    comp_mission.position = tripoint_abs_omt::invalid;
    reset_miss_id( comp_mission.miss_id );
    comp_mission.role_id.clear();
    if( comp_mission.destination ) {
        comp_mission.destination = std::nullopt;
    }
}

std::optional<tripoint_abs_omt> npc::get_mission_destination() const
{
    if( comp_mission.destination ) {
        return comp_mission.destination;
    } else {
        return std::nullopt;
    }
}

bool npc::has_companion_mission() const
{
    return comp_mission.miss_id.id != No_Mission;
}

npc_companion_mission npc::get_companion_mission() const
{
    return comp_mission;
}

int npc::get_thirst() const
{
    // The NPC planning estimate includes undigested water. A player-controlled
    // body uses the same physiological thirst value as a local avatar.
    const bool controlled = has_native_player_control() ||
                            ( world() != nullptr && world()->controls() != nullptr &&
                              world()->controls()->controlled( *this ) );
    return Character::get_thirst() - ( controlled ? 0 :
                                       units::to_milliliter<int>( metabolism_.stomach.get_water() ) / 5 );
}
