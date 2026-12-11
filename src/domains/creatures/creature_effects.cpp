#include "domains/creatures/creature.h"

#include <algorithm>
#include <cstddef>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_variant.h"
#include "domains/character/character.h"
#include "domains/systems/debug.h"
#include "domains/character/effect.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/items/flag.h"
#include "sim/scripting/domain_script_port.h"
#include "sim/map/map_world_access.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/character/player_control.h"
#include "domains/systems/rng.h"
#include "domains/systems/safe_reference.h"
#include "domains/systems/type_id.h"
#include "domains/character/char_movement_ops.h"
#include "sim/world/world_runtime.h"

static const efftype_id effect_knockdown( "knockdown" );
static const efftype_id effect_ridden( "ridden" );
static const efftype_id effect_riding( "riding" );
static const json_character_flag json_flag_CANNOT_GAIN_EFFECTS( "CANNOT_GAIN_EFFECTS" );
static const json_character_flag json_flag_FREEZE_EFFECTS( "FREEZE_EFFECTS" );

struct mutation_branch;

void Creature::add_effect( const effect_source &source, const effect &eff, bool force,
                           bool deferred )
{
    add_effect( source, eff.get_id(), eff.get_duration(), eff.get_bp(), eff.is_permanent(),
                eff.get_intensity(), force, deferred );
}

void Creature::add_effect( const effect_source &source, const efftype_id &eff_id,
                           const time_duration &dur, bodypart_id bp, bool permanent, int intensity, bool force, bool deferred )
{
    // Check our innate immunity
    if( ( !force && is_immune_effect( eff_id ) ) || has_flag( json_flag_CANNOT_GAIN_EFFECTS ) ) {
        return;
    }
    if( eff_id == effect_knockdown && ( has_effect( effect_ridden ) ||
                                        has_effect( effect_riding ) ) ) {
        on_knockdown_dismount();
    }

    if( !eff_id.is_valid() ) {
        debugmsg( "Invalid effect, ID: %s", eff_id.c_str() );
        return;
    }
    const effect_type &type = eff_id.obj();

    // Mutate to a main (HP'd) body_part if necessary.
    if( type.get_main_parts() ) {
        bp = bp->main_part;
    }

    // Filter out bodypart immunity
    for( json_character_flag flag : eff_id->immune_bp_flags ) {
        if( bp->has_flag( flag ) ) {
            return;
        }
    }

    // Then check if the effect is blocked by another
    for( auto &elem : *effects ) {
        for( auto &_effect_it : elem.second ) {
            for( const auto &blocked_effect : _effect_it.second.get_blocks_effects() ) {
                if( blocked_effect == eff_id ) {
                    // The effect is blocked by another, return
                    return;
                }
            }
        }
    }

    bool found = false;
    // Check if we already have it
    auto matching_map = effects->find( eff_id );
    if( matching_map != effects->end() ) {
        auto &bodyparts = matching_map->second;
        auto found_effect = bodyparts.find( bp );
        if( found_effect != bodyparts.end() ) {
            found = true;
            effect &e = found_effect->second;
            const int prev_int = e.get_intensity();
            // If we do, mod the duration, factoring in the mod value
            e.mod_duration( dur * e.get_dur_add_perc() / 100 );
            // int_dur_factor overrides all other intensity settings
            // ...but it's handled in set_duration, so explicitly do nothing here
            if( e.get_int_dur_factor() > 0_turns ) {
                // Set intensity if value is given
            } else if( intensity > 0 ) {
                e.set_intensity( intensity, world() != nullptr && this == world()->primary_character(),
                                 world() );
                // Else intensity uses the type'd step size if it already exists
            } else if( e.get_int_add_val() != 0 ) {
                e.mod_intensity( e.get_int_add_val(), world() != nullptr && this == world()->primary_character(),
                                 world() );
            }
            // Bound new effect intensity by [1, max intensity]
            e.clamp_intensity();
            if( e.get_intensity() != prev_int ) {
                on_effect_int_change( eff_id, e.get_intensity(), bp );
                on_effect_added_events( eff_id, bp, e.get_intensity(), false );
            }
        }
    }

    if( !found ) {
        // If we don't already have it then add a new one
        // Now we can make the new effect for application

        time_duration duration = permanent ? std::max( dur, 1_seconds ) : dur;
        effect e( effect_source( source ), &type, duration, bp.id(), permanent, intensity,
                  calendar::now( world() ) );

        ( *effects )[eff_id][bp] = e;
        on_effect_added_events( eff_id, bp, intensity, true );
        on_effect_int_change( eff_id, e.get_intensity(), bp );
        // Perform any effect addition effects.
        // only when not deferred
        if( !deferred ) {
            process_one_effect( e, true );
        }
    }
}
void Creature::add_effect( const effect_source &source, const efftype_id &eff_id,
                           const time_duration &dur, bool permanent, int intensity, bool force, bool deferred )
{
    add_effect( source, eff_id, dur, bodypart_str_id::NULL_ID(), permanent, intensity, force,
                deferred );
}

void Creature::schedule_effect( const effect &eff, bool force, bool deferred )
{
    scheduled_effects.push( scheduled_effect{eff.get_id(), eff.get_duration(), eff.get_bp(),
            eff.is_permanent(), eff.get_intensity(), force,
            deferred} );
}
void Creature::schedule_effect( const efftype_id &eff_id, const time_duration &dur, bodypart_id bp,
                                bool permanent, int intensity, bool force, bool deferred )
{
    scheduled_effects.push( scheduled_effect{eff_id, dur, bp,
            permanent, intensity, force,
            deferred} );
}
void Creature::schedule_effect( const efftype_id &eff_id,
                                const time_duration &dur, bool permanent, int intensity, bool force,
                                bool deferred )
{
    scheduled_effects.push( scheduled_effect{eff_id, dur, bodypart_str_id::NULL_ID(),
            permanent, intensity, force, deferred} );
}

bool Creature::add_env_effect( const efftype_id &eff_id, const bodypart_id &vector, int strength,
                               const time_duration &dur, const bodypart_id &bp, bool permanent, int intensity, bool force )
{
    if( !force && is_immune_effect( eff_id ) ) {
        return false;
    }

    if( dice( world(),  strength, 3 ) > dice( world(),  get_env_resist( vector ), 3 ) ) {
        // Only add the effect if we fail the resist roll
        // Don't check immunity (force == true), because we did check above
        add_effect( effect_source::empty(), eff_id, dur, bp, permanent, intensity, true );
        return true;
    } else {
        return false;
    }
}
bool Creature::add_env_effect( const efftype_id &eff_id, const bodypart_id &vector, int strength,
                               const time_duration &dur, bool permanent, int intensity, bool force )
{
    return add_env_effect( eff_id, vector, strength, dur, bodypart_str_id::NULL_ID(), permanent,
                           intensity, force );
}

void Creature::clear_effects()
{
    for( auto &elem : *effects ) {
        for( auto &_effect_it : elem.second ) {
            const effect &e = _effect_it.second;
            on_effect_int_change( e.get_id(), 0, e.get_bp() );
        }
    }
    effects->clear();
}
void Creature::restore_effects_snapshot( const std::vector<effect> &snapshot )
{
    clear_effects();
    for( const effect &entry : snapshot ) {
        ( *effects )[entry.get_id()][entry.get_bp()] = entry;
        on_effect_int_change( entry.get_id(), entry.get_intensity(), entry.get_bp() );
    }
}

bool Creature::remove_effect( const efftype_id &eff_id, const bodypart_id &bp )
{
    const safe_reference<Creature> creature_reference = get_safe_reference();
    if( !has_effect( eff_id, bp.id() ) ) {
        //Effect doesn't exist, so do nothing
        return false;
    }
    const effect_type &type = eff_id.obj();

    on_effect_removed_events( eff_id, bp, type );

    const bool dispatch_lua_hook =
        type.has_flag( flag_EFFECT_LUA_ON_REMOVED ) &&
        has_effect_removed_lua_hook();
    std::vector<std::string> removed_body_parts;
    if( dispatch_lua_hook ) {
        if( bp == bodypart_str_id::NULL_ID() ) {
            removed_body_parts.reserve(
                ( *effects )[eff_id].size() );
            for( const auto &entry : ( *effects )[eff_id] ) {
                removed_body_parts.push_back(
                    entry.first == bodypart_str_id::NULL_ID() ?
                    std::string() : entry.first.id().str() );
            }
        } else {
            removed_body_parts.push_back(
                bp == bodypart_str_id::NULL_ID() ?
                std::string() : bp.id().str() );
        }
    }

    // bp_null means remove all of a given effect id
    if( bp == bodypart_str_id::NULL_ID() ) {
        for( auto &it : ( *effects )[eff_id] ) {
            on_effect_int_change( eff_id, 0, it.first );
        }
        effects->erase( eff_id );
    } else {
        ( *effects )[eff_id].erase( bp.id() );
        on_effect_int_change( eff_id, 0, bp );
        // If there are no more effects of a given type remove the type map
        if( ( *effects )[eff_id].empty() ) {
            effects->erase( eff_id );
        }
    }

    for( const std::string &body_part : removed_body_parts ) {
        dispatch_effect_removed_lua_hook( eff_id, body_part );
        if( creature_reference.get() == nullptr ) {
            return true;
        }
    }

    return true;
}
bool Creature::remove_effect( const efftype_id &eff_id )
{
    return remove_effect( eff_id, bodypart_str_id::NULL_ID() );
}

void Creature::notify_effect_int_change( const efftype_id &eff_id,
        const int intensity, const bodypart_id &bp )
{
    on_effect_int_change( eff_id, intensity, bp );
}

void Creature::schedule_effect_removal( const efftype_id &eff_id, const bodypart_id &bp )
{
    terminating_effects.push( terminating_effect{eff_id, bp} );
}
void Creature::schedule_effect_removal( const efftype_id &eff_id )
{
    schedule_effect_removal( eff_id, bodypart_str_id::NULL_ID() );
}

bool Creature::has_effect( const efftype_id &eff_id, const bodypart_id &bp ) const
{
    // bp_null means anything targeted or not
    if( bp.id() == bodypart_str_id::NULL_ID() ) {
        return effects->count( eff_id );
    } else {
        auto got_outer = effects->find( eff_id );
        if( got_outer != effects->end() ) {
            auto got_inner = got_outer->second.find( bp.id() );
            if( got_inner != got_outer->second.end() ) {
                return true;
            }
        }
        return false;
    }
}

bool Creature::has_effect( const efftype_id &eff_id ) const
{
    return has_effect( eff_id, bodypart_str_id::NULL_ID() );
}

bool Creature::has_effect_with_flag( const flag_id &flag, const bodypart_id &bp ) const
{
    return std::any_of( effects->begin(), effects->end(), [&]( const auto & elem ) {
        // effect::has_flag currently delegates to effect_type::has_flag
        return elem.first->has_flag( flag ) && elem.second.count( bp );
    } );
}

bool Creature::has_effect_with_flag( const flag_id &flag ) const
{
    return std::any_of( effects->begin(), effects->end(), [&]( const auto & elem ) {
        // effect::has_flag currently delegates to effect_type::has_flag
        return elem.first->has_flag( flag );
    } );
}

std::vector<std::reference_wrapper<const effect>> Creature::get_effects_with_flag(
    const flag_id &flag ) const
{
    std::vector<std::reference_wrapper<const effect>> effs;
    for( auto &elem : *effects ) {
        if( !elem.first->has_flag( flag ) ) {
            continue;
        }
        for( const std::pair<const bodypart_id, effect> &_it : elem.second ) {
            effs.emplace_back( _it.second );
        }
    }
    return effs;
}

std::vector<std::reference_wrapper<const effect>> Creature::get_effects() const
{
    std::vector<std::reference_wrapper<const effect>> effs;
    for( auto &elem : *effects ) {
        for( const std::pair<const bodypart_id, effect> &_it : elem.second ) {
            effs.emplace_back( _it.second );
        }
    }
    return effs;
}

std::vector<std::reference_wrapper<const effect>> Creature::get_effects_from_bp(
    const bodypart_id &bp ) const
{
    std::vector<std::reference_wrapper<const effect>> effs;
    for( auto &elem : *effects ) {
        const auto iter = elem.second.find( bp );
        if( iter != elem.second.end() ) {
            effs.emplace_back( iter->second );
        }
    }
    return effs;
}

effect &Creature::get_effect( const efftype_id &eff_id, const bodypart_id &bp )
{
    return const_cast<effect &>( const_cast<const Creature *>( this )->get_effect( eff_id, bp ) );
}

const effect &Creature::get_effect( const efftype_id &eff_id, const bodypart_id &bp ) const
{
    auto got_outer = effects->find( eff_id );
    if( got_outer != effects->end() ) {
        auto got_inner = got_outer->second.find( bp );
        if( got_inner != got_outer->second.end() ) {
            return got_inner->second;
        }
    }
    return effect::null_effect;
}
time_duration Creature::get_effect_dur( const efftype_id &eff_id, const bodypart_id &bp ) const
{
    const effect &eff = get_effect( eff_id, bp );
    if( !eff.is_null() ) {
        return eff.get_duration();
    }

    return 0_turns;
}
int Creature::get_effect_int( const efftype_id &eff_id, const bodypart_id &bp ) const
{
    const effect &eff = get_effect( eff_id, bp );
    if( !eff.is_null() ) {
        return eff.get_intensity();
    }

    return 0;
}
void Creature::process_effects()
{
    map *const here = ( world() != nullptr && world()->active_map_context() != nullptr ) ?
                      &world()->current_map() : nullptr;
    const safe_reference<Creature> self_ref = get_safe_reference();
    bool pending_kill = false;
    std::string kill_msg;
    std::optional<event_type> kill_event;
    effect_source kill_source = effect_source::empty();

    // id's and body_part's of all effects to be removed. If we ever get player or
    // monster specific removals these will need to be moved down to that level and then
    // passed in to this function.
    std::vector<efftype_id> rem_ids;
    std::vector<bodypart_id> rem_bps;

    // Decay/removal of effects
    for( auto &elem : *effects ) {
        for( auto &_it : elem.second ) {
            // Do not freeze the effect with the FREEZE_EFFECTS flag.
            if( has_flag( json_flag_FREEZE_EFFECTS ) &&
                !_it.second.has_flag( json_flag_FREEZE_EFFECTS ) ) {
                continue;
            }
            // Add any effects that others remove to the removal list
            for( const auto &removed_effect : _it.second.get_removes_effects() ) {
                rem_ids.push_back( removed_effect );
                rem_bps.emplace_back( bodypart_str_id::NULL_ID() );
            }
            effect &e = _it.second;
            const int prev_int = e.get_intensity();
            // Run decay effects, marking effects for removal as necessary.
            const ccb::sim::WorldRuntime *const rt = world();
            e.decay( rem_ids, rem_bps, calendar::now( rt ), rt != nullptr && this == rt->primary_character(),
                     *effects, rt );

            if( e.get_intensity() != prev_int && e.get_duration() > 0_turns ) {
                on_effect_int_change( e.get_id(), e.get_intensity(), e.get_bp() );
            }

            const bool reduced = resists_effect( e );
            if( !pending_kill && effect_kill_roll( e, reduced ) ) {
                pending_kill = true;
                kill_msg = e.get_death_message();
                kill_event = e.death_event();
                kill_source = e.get_source();
            }
        }
    }

    // Actually remove effects before settling any fatal roll so death hooks never
    // mutate the map while iterating *effects.
    for( size_t i = 0; i < rem_ids.size(); ++i ) {
        remove_effect( rem_ids[i], rem_bps[i] );
    }

    if( pending_kill && self_ref && !is_dead_state() ) {
        const ccb::sim::WorldRuntime *const rt = world();
        add_msg_if_player( m_bad, kill_msg );
        if( kill_event &&
            ( ( rt != nullptr && rt->controls() != nullptr ) ?
              rt->controls()->controlled( *this ) :
              ( rt != nullptr && this == rt->primary_character() ) ) ) {
            send_effect_death_event( *kill_event );
        }
        die( here, kill_source.resolve_creature( here != nullptr ?
             ccb::sim::map_world( *here ) : rt ) );
    }
}

bool Creature::resists_effect( const effect &e ) const
{
    for( const efftype_id &i : e.get_resist_effects() ) {
        if( has_effect( i ) ) {
            return true;
        }
    }
    for( const string_id<mutation_branch> &i : e.get_resist_traits() ) {
        if( has_trait( i ) ) {
            return true;
        }
    }
    return false;
}

bool Creature::has_trait( const trait_id &/*flag*/ ) const
{
    return false;
}

void Creature::migrate_effects()
{
    std::vector<efftype_id> removed_effects;
    effects_map new_effects;

    for( const auto &[eff_id, bp_effect_map] : *effects ) {
        const effect_migration *em = effect_migration::find_migration( eff_id );

        if( em != nullptr ) {
            if( em->id_new.has_value() ) {
                // if new id is presented, make new bp_effect_map, nuke old one, insert new one
                std::map<bodypart_id, effect> new_bp_effect_map;
                for( const auto &[bp_id, eff] : bp_effect_map ) {
                    effect new_effect( eff.get_source(), &em->id_new.value().obj(), eff.get_duration(), bp_id.id(),
                                       eff.is_permanent(), eff.get_intensity(), eff.get_start_time() );
                    new_bp_effect_map.emplace( bp_id, new_effect );
                }

                removed_effects.emplace_back( eff_id );
                new_effects.emplace( em->id_new.value(), new_bp_effect_map );
            } else {
                // if no id_new, just nuke entire effect from character
                removed_effects.emplace_back( eff_id );
            }
        }
    }

    for( const efftype_id e : removed_effects ) {
        effects->erase( e );
    }

    effects->merge( new_effects );

}

void monster::on_knockdown_dismount()
{
    if( mounted_player ) {
        ccb::domains::character::forced_dismount( *mounted_player );
    }
}

void Character::on_effect_added_events( const efftype_id &eff_id, const bodypart_id &bp,
                                        const int intensity, const bool is_new ) const
{
    const ccb::sim::WorldRuntime *const rt = world();
    if( is_new ) {
        if( rt != nullptr && rt->events() != nullptr ) {
            rt->events()->send<event_type::character_gains_effect>( getID(), bp.id(), eff_id,
                    intensity );
        }
        if( rt != nullptr && this == rt->primary_character() ) {
            eff_id->add_apply_msg( get_effect( eff_id, bp.id() ).get_intensity(), world() );
        }
    } else if( rt != nullptr && rt->events() != nullptr ) {
        rt->events()->send<event_type::character_effect_intensity_changed>(
            getID(), bp.id(), eff_id, intensity );
    }
}

void Character::on_effect_removed_events( const efftype_id &eff_id, const bodypart_id &bp,
        const effect_type &type ) const
{
    const ccb::sim::WorldRuntime *const rt = world();
    if( rt != nullptr && this == rt->primary_character() ) {
        if( !type.get_remove_message().empty() ) {
            ccb::sim::messages::push( world(),  type.lose_game_message_type( get_effect( eff_id,
                                      bp.id() ).get_intensity() ),
                                      type.get_remove_message() );
        }
    }
    if( rt != nullptr && rt->events() != nullptr ) {
        rt->events()->send<event_type::character_loses_effect>( getID(), bp.id(), eff_id );
    }
}

bool Character::has_effect_removed_lua_hook() const
{
    return ccb::sim::scripting::domain_script_port( world() )
           .has_native_hook( "on_character_effect_removed" );
}

void Character::dispatch_effect_removed_lua_hook( const efftype_id &eff_id,
        const std::string &body_part ) const
{
    ccb::sim::scripting::DomainCallbackArgs payload = {
        { "effect", ccb::sim::scripting::DomainCallbackId { "effect", eff_id.str() } },
        { "body_part", ccb::sim::scripting::DomainCallbackId { "body_part", body_part } },
        { "character", this }
    };
    ccb::sim::scripting::domain_script_port( world() )
    .dispatch_native_hook( "on_character_effect_removed", payload );
}

bool monster::has_effect_removed_lua_hook() const
{
    return ccb::sim::scripting::domain_script_port( world() )
           .has_native_hook( "on_mon_effect_removed" );
}

void monster::dispatch_effect_removed_lua_hook( const efftype_id &eff_id,
        const std::string &body_part ) const
{
    ccb::sim::scripting::DomainCallbackArgs payload = {
        { "effect", ccb::sim::scripting::DomainCallbackId { "effect", eff_id.str() } },
        { "body_part", ccb::sim::scripting::DomainCallbackId { "body_part", body_part } },
        { "monster", static_cast<const Creature *>( this ) }
    };
    ccb::sim::scripting::domain_script_port( world() )
    .dispatch_native_hook( "on_mon_effect_removed", payload );
}

bool Creature::effect_kill_roll( const effect &e, const bool reduced ) const
{
    return e.kill_roll( reduced, false );
}

bool monster::effect_kill_roll( const effect &e, const bool reduced ) const
{
    return e.kill_roll( reduced, true );
}

void Character::send_effect_death_event( const event_type event ) const
{
    const ccb::sim::WorldRuntime *const rt = world();
    if( rt == nullptr || rt->events() == nullptr ) {
        return;
    }
    std::map<std::string, cata_variant> event_data;
    event_data.emplace( "character", cata_variant::make<cata_variant_type::character_id>( getID() ) );
    cata::event sent( event, calendar::now( world() ), std::move( event_data ) );
    rt->events()->send( sent );
}
