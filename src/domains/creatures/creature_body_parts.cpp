#include "domains/creatures/creature.h"
#include "domains/character/character.h" // IWYU pragma: keep

#include <array>
#include <map>
#include <utility>

#include "domains/character/anatomy.h"
#include "domains/character/bodypart.h"
#include "domains/systems/debug.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/character/player_control.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"

static const json_character_flag json_flag_IGNORE_TEMP( "IGNORE_TEMP" );

anatomy_id Creature::get_anatomy() const
{
    return creature_anatomy;
}

void Creature::set_anatomy( const anatomy_id &anat )
{
    creature_anatomy = anat;
}

const std::map<bodypart_str_id, bodypart> &Creature::get_body() const
{
    return body;
}

std::map<bodypart_str_id, bodypart> &Creature::get_body_mutable()
{
    return body;
}

void Creature::set_body()
{
    body.clear();
    for( const bodypart_id &bp : get_anatomy()->get_bodyparts() ) {
        body.emplace( bp.id(), bodypart( bp.id() ) );
    }
    normalize_onfire_effects();
}

bool Creature::has_part( const bodypart_id &id, body_part_filter filter ) const
{
    return get_part_id( id, filter, true ) != bodypart_str_id::NULL_ID();
}

bodypart *Creature::get_part( const bodypart_id &id )
{
    auto found = body.find( get_part_id( id ).id() );
    if( found == body.end() ) {
        debugmsg( "Could not find bodypart %s in %s's body", id.id().c_str(), get_name() );
        return nullptr;
    }
    return &found->second;
}

const bodypart *Creature::get_part( const bodypart_id &id ) const
{
    auto found = body.find( get_part_id( id ).id() );
    if( found == body.end() ) {
        debugmsg( "Could not find bodypart %s in %s's body", id.id().c_str(), get_name() );
        return nullptr;
    }
    return &found->second;
}

template<typename T>
static T get_part_helper( const Creature &c, const bodypart_id &id,
                          T( bodypart::* get )() const )
{
    const bodypart *const part = c.get_part( id );
    if( part ) {
        return ( part->*get )();
    } else {
        // If the bodypart doesn't exist, return the appropriate accessor on the null bodypart.
        // Static null bodypart variable, otherwise the compiler notes the possible return of local variable address (#42798).
        static const bodypart bp_null;
        return ( bp_null.*get )();
    }
}

namespace
{
template<typename T>
class type_identity
{
    public:
        using type = T;
};
} // namespace

template<typename T>
static void set_part_helper( Creature &c, const bodypart_id &id,
                             void( bodypart::* set )( T ), typename type_identity<T>::type val )
{
    bodypart *const part = c.get_part( id );
    if( part ) {
        ( part->*set )( val );
    }
}

bodypart_id Creature::get_part_id( const bodypart_id &id,
                                   body_part_filter filter, bool suppress_debugmsg ) const
{
    auto found = body.find( id.id() );
    if( found != body.end() ) {
        return found->first;
    }
    // try to find an equivalent part in the body map
    if( filter >= body_part_filter::equivalent ) {
        for( const std::pair<const bodypart_str_id, bodypart> &bp : body ) {
            if( id->part_side == bp.first->part_side &&
                id->primary_limb_type() == bp.first->primary_limb_type() ) {
                return bp.first;
            }
        }
    }
    // try to find the next best thing
    std::pair<bodypart_id, float> best = { bodypart_str_id::NULL_ID().id(), 0.0f };
    if( filter >= body_part_filter::next_best ) {
        for( const std::pair<const bodypart_str_id, bodypart> &bp : body ) {
            for( const std::pair<const bp_type, float> &mp : bp.first->limbtypes ) {
                if( mp.first != id->primary_limb_type() || mp.second <= 0.0f ) {
                    continue;
                }
                const float score = mp.second + ( id->part_side == bp.first->part_side ? 1.0f : 0.0f );
                if( score > best.second ) {
                    best = { bp.first, score };
                }
            }
        }
    }
    if( best.first == bodypart_str_id::NULL_ID() && !suppress_debugmsg ) {
        debugmsg( "Could not find equivalent bodypart id %s in %s's body", id.id().c_str(), get_name() );
    }

    return best.first;
}

int Creature::get_part_hp_cur( const bodypart_id &id ) const
{
    return get_part_helper( *this, id, &bodypart::get_hp_cur );
}

int Creature::get_part_hp_max( const bodypart_id &id ) const
{
    return get_part_helper( *this, id, &bodypart::get_hp_max );
}

int Creature::get_part_healed_total( const bodypart_id &id ) const
{
    return get_part_helper( *this, id, &bodypart::get_healed_total );
}

int Creature::get_part_damage_disinfected( const bodypart_id &id ) const
{
    return get_part_helper( *this, id, &bodypart::get_damage_disinfected );
}

int Creature::get_part_damage_bandaged( const bodypart_id &id ) const
{
    return get_part_helper( *this, id, &bodypart::get_damage_bandaged );
}

bool Creature::compare_encumbrance_data( const bodypart_id &id_a, const bodypart_id &id_b ) const
{
    const bodypart *part_a = get_part( id_a );
    const bodypart *part_b = get_part( id_b );
    if( part_a && part_b ) {
        return part_a->compare_encumbrance_data( *part_b );
    } else if( !part_a && !part_b ) {
        return true;
    } else {
        return false;
    }
}

int Creature::get_part_layer_penalty( const bodypart_id &id ) const
{
    return get_part_helper( *this, id, &bodypart::get_layer_penalty );
}

int Creature::get_part_encumbrance( const bodypart_id &id ) const
{
    // semi duplicate get_part_helper code to allow passing get_final_encumbrance the character.
    const bodypart *const part = get_part( id );
    if( part ) {
        return part->get_final_encumbrance( *this );
    } else {
        // If the bodypart doesn't exist, return the appropriate accessor on the null bodypart.
        // Static null bodypart variable, otherwise the compiler notes the possible return of local variable address (#42798).
        static const bodypart bp_null;
        return bp_null.get_final_encumbrance( *this );
    }
}

int Creature::get_part_drench_capacity( const bodypart_id &id ) const
{
    return get_part_helper( *this, id, &bodypart::get_drench_capacity );
}

int Creature::get_part_wetness( const bodypart_id &id ) const
{
    return get_part_helper( *this, id, &bodypart::get_wetness );
}

units::temperature Creature::get_part_temp_cur( const bodypart_id &id ) const
{
    return get_part_helper( *this, id, &bodypart::get_temp_cur );
}

units::temperature Creature::get_part_temp_conv( const bodypart_id &id ) const
{
    return get_part_helper( *this, id, &bodypart::get_temp_conv );
}

int Creature::get_part_frostbite_timer( const bodypart_id &id ) const
{
    return get_part_helper( *this, id, &bodypart::get_frostbite_timer );
}

std::array<int, NUM_WATER_TOLERANCE> Creature::get_part_mut_drench( const bodypart_id &id ) const
{
    return get_part_helper( *this, id, &bodypart::get_mut_drench );
}

float Creature::get_part_wetness_percentage( const bodypart_id &id ) const
{
    return get_part_helper( *this, id, &bodypart::get_wetness_percentage );
}

void Creature::set_part_hp_cur( const bodypart_id &id, int set )
{
    onfire_limb_watch *const fire = onfire_limb_watch::for_creature( *this );
    const ccb::sim::WorldRuntime *const rt = world();
    const bool track_break = rt != nullptr && ( rt->controls() != nullptr ?
                             rt->controls()->controlled( *this ) : this == rt->primary_character() );
    const bool check_break = track_break || fire != nullptr;
    const bool was_broken = check_break && is_limb_broken( id );
    set_part_helper( *this, id, &bodypart::set_hp_cur, set );
    if( check_break && !was_broken && is_limb_broken( id ) ) {
        if( fire != nullptr ) {
            fire->record_break( id );
        }
        if( track_break && rt->events() != nullptr ) {
            const std::optional<int> char_id = character_stable_id();
            rt->events()->send<event_type::broken_bone>(
                char_id ? character_id( *char_id ) : character_id(), id );
        }
    }
}

void Creature::set_part_hp_max( const bodypart_id &id, int set )
{
    set_part_helper( *this, id, &bodypart::set_hp_max, set );
}

void Creature::set_part_healed_total( const bodypart_id &id, int set )
{
    set_part_helper( *this, id, &bodypart::set_healed_total, set );
}

void Creature::set_part_damage_disinfected( const bodypart_id &id, int set )
{
    set_part_helper( *this, id, &bodypart::set_damage_disinfected, set );
}

void Creature::set_part_damage_bandaged( const bodypart_id &id, int set )
{
    set_part_helper( *this, id, &bodypart::set_damage_bandaged, set );
}

void Creature::set_part_encumbrance_data( const bodypart_id &id, const encumbrance_data &set )
{
    set_part_helper( *this, id, &bodypart::set_encumbrance_data, set );
}

void Creature::set_part_wetness( const bodypart_id &id, int set )
{
    set_part_helper( *this, id, &bodypart::set_wetness, set );
}

void Creature::set_part_temp_cur( const bodypart_id &id, units::temperature set )
{
    set_part_helper( *this, id, &bodypart::set_temp_cur, set );
}

void Creature::set_part_temp_conv( const bodypart_id &id, units::temperature set )
{
    set_part_helper( *this, id, &bodypart::set_temp_conv, set );
}

void Creature::set_part_frostbite_timer( const bodypart_id &id, int set )
{
    set_part_helper( *this, id, &bodypart::set_frostbite_timer, set );
}

void Creature::set_part_mut_drench( const bodypart_id &id, std::pair<water_tolerance, int> set )
{
    set_part_helper( *this, id, &bodypart::set_mut_drench, set );
}

void Creature::mod_part_hp_cur( const bodypart_id &id, int mod )
{
    onfire_limb_watch *const fire = onfire_limb_watch::for_creature( *this );
    const ccb::sim::WorldRuntime *const rt = world();
    const bool track_break = rt != nullptr && ( rt->controls() != nullptr ?
                             rt->controls()->controlled( *this ) : this == rt->primary_character() );
    const bool check_break = track_break || fire != nullptr;
    const bool was_broken = check_break && is_limb_broken( id );
    set_part_helper( *this, id, &bodypart::mod_hp_cur, mod );
    if( check_break && !was_broken && is_limb_broken( id ) ) {
        if( fire != nullptr ) {
            fire->record_break( id );
        }
        if( track_break && rt->events() != nullptr ) {
            const std::optional<int> char_id = character_stable_id();
            rt->events()->send<event_type::broken_bone>(
                char_id ? character_id( *char_id ) : character_id(), id );
        }
    }
}

void Creature::mod_part_hp_max( const bodypart_id &id, int mod )
{
    set_part_helper( *this, id, &bodypart::mod_hp_max, mod );
}

void Creature::mod_part_healed_total( const bodypart_id &id, int mod )
{
    set_part_helper( *this, id, &bodypart::mod_healed_total, mod );
}

void Creature::mod_part_damage_disinfected( const bodypart_id &id, int mod )
{
    set_part_helper( *this, id, &bodypart::mod_damage_disinfected, mod );
}

void Creature::mod_part_damage_bandaged( const bodypart_id &id, int mod )
{
    set_part_helper( *this, id, &bodypart::mod_damage_bandaged, mod );
}

void Creature::mod_part_wetness( const bodypart_id &id, int mod )
{
    set_part_helper( *this, id, &bodypart::mod_wetness, mod );
}

void Creature::mod_part_temp_cur( const bodypart_id &id, units::temperature_delta mod )
{
    set_part_helper( *this, id, &bodypart::mod_temp_cur, mod );
}

void Creature::mod_part_temp_conv( const bodypart_id &id, units::temperature_delta mod )
{
    set_part_helper( *this, id, &bodypart::mod_temp_conv, mod );
}

void Creature::mod_part_frostbite_timer( const bodypart_id &id, int mod )
{
    set_part_helper( *this, id, &bodypart::mod_frostbite_timer, mod );
}

void Creature::set_all_parts_temp_cur( units::temperature set )
{
    for( std::pair<const bodypart_str_id, bodypart> &elem : body ) {
        if( elem.first->has_flag( json_flag_IGNORE_TEMP ) ) {
            continue;
        }
        elem.second.set_temp_cur( set );
    }
}

void Creature::set_all_parts_temp_conv( units::temperature set )
{
    for( std::pair<const bodypart_str_id, bodypart> &elem : body ) {
        if( elem.first->has_flag( json_flag_IGNORE_TEMP ) ) {
            continue;
        }
        elem.second.set_temp_conv( set );
    }
}

void Creature::set_all_parts_wetness( int set )
{
    for( std::pair<const bodypart_str_id, bodypart> &elem : body ) {
        elem.second.set_wetness( set );
    }
}

void Creature::set_all_parts_hp_cur( const int set )
{
    for( std::pair<const bodypart_str_id, bodypart> &elem : body ) {
        elem.second.set_hp_cur( set );
    }
}

void Creature::set_all_parts_hp_to_max()
{
    for( std::pair<const bodypart_str_id, bodypart> &elem : body ) {
        elem.second.set_hp_to_max();
    }
}

bool Creature::has_atleast_one_wet_part() const
{
    for( const std::pair<const bodypart_str_id, bodypart> &elem : body ) {
        if( elem.second.get_wetness() > 0 ) {
            return true;
        }
    }
    return false;
}

bool Creature::is_part_at_max_hp( const bodypart_id &id ) const
{
    return get_part_helper( *this, id, &bodypart::is_at_max_hp );
}
