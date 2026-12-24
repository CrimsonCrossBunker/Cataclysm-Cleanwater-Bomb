#include "domains/creatures/creature.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "domains/character/bodypart.h"
#include "domains/character/char_thermal_wounds_ops.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_small_literal_vector.h"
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
static const efftype_id effect_onfire( "onfire" );
static const efftype_id effect_ridden( "ridden" );
static const efftype_id effect_riding( "riding" );
static const json_character_flag json_flag_CANNOT_GAIN_EFFECTS( "CANNOT_GAIN_EFFECTS" );
static const json_character_flag json_flag_FREEZE_EFFECTS( "FREEZE_EFFECTS" );

namespace
{
struct queued_effect_removal {
    efftype_id id;
    bodypart_id part;
    std::optional<std::uint64_t> expiry_generation;
};

bool is_pain_relief_decay_tick( const effect &e, time_point now )
{
    const int decay_tick = e.get_int_decay_tick();
    const bool may_decay = e.get_duration() <= 1_turns || e.get_int_dur_factor() > 0_turns ||
                           ( decay_tick != 0 && to_turn<int>( now ) % decay_tick == 0 );
    return may_decay && ccb::domains::character::is_pain_relief_effect( e.get_id(), e.get_bp() );
}

queued_effect_removal make_expiry_removal( const effect &e, bool is_character,
        const effect_record_key *fire )
{
    const bodypart_id part = fire != nullptr ? bodypart_id( fire->part ) : e.get_bp();
    const bool exact_expiry = fire != nullptr ||
                              ( is_character &&
                                ccb::domains::character::is_pain_effect( e.get_id(), part ) );
    std::optional<std::uint64_t> generation;
    if( exact_expiry ) {
        generation = fire != nullptr ? fire->generation : e.identity_generation();
    }
    return queued_effect_removal{ e.get_id(), part, generation };
}

small_literal_vector<effect_record_key, 4, size_t> snapshot_onfire_keys(
    const std::map<bodypart_id, effect> &parts )
{
    small_literal_vector<effect_record_key, 4, size_t> fires;
    for( const auto &[key, e] : parts ) {
        fires.push_back( effect_record_key{ key.to_i(), e.identity_generation() } );
    }
    return fires;
}

bool is_controlled_for_death_event( const Creature &who )
{
    const ccb::sim::WorldRuntime *const rt = who.world();
    return ( rt != nullptr && rt->controls() != nullptr ) ?
           rt->controls()->controlled( who ) :
           ( rt != nullptr && &who == rt->primary_character() );
}
} // namespace

struct mutation_branch;

void Creature::add_effect( const effect_source &source, const effect &eff, bool force,
                           bool deferred )
{
    add_effect( source, eff.get_id(), eff.get_duration(), eff.get_bp(), eff.is_permanent(),
                eff.get_intensity(), force, deferred );
}

std::optional<bodypart_id> Creature::add_effect(
    const effect_source &source, const efftype_id &eff_id, const time_duration &dur,
    bodypart_id bp, bool permanent, int intensity, bool force, bool deferred,
    effect *written_effect )
{
    // Check our innate immunity
    if( ( !force && is_immune_effect( eff_id ) ) || has_flag( json_flag_CANNOT_GAIN_EFFECTS ) ) {
        return std::nullopt;
    }
    if( eff_id == effect_knockdown && ( has_effect( effect_ridden ) ||
                                        has_effect( effect_riding ) ) ) {
        on_knockdown_dismount();
    }

    if( !eff_id.is_valid() ) {
        debugmsg( "Invalid effect, ID: %s", eff_id.c_str() );
        return std::nullopt;
    }
    const effect_type &type = eff_id.obj();

    // Mutate to a main (HP'd) body_part if necessary.
    if( type.get_main_parts() ) {
        bp = bp->main_part;
    }

    const bool targeted_character_fire = eff_id == effect_onfire &&
                                         bp != bodypart_str_id::NULL_ID() &&
                                         as_character() != nullptr;
    if( targeted_character_fire ) {
        bp = resolve_onfire_part( bp );
        if( bp == bodypart_str_id::NULL_ID() ) {
            return std::nullopt;
        }
    }

    // Filter out bodypart immunity
    for( json_character_flag flag : eff_id->immune_bp_flags ) {
        if( bp->has_flag( flag ) ) {
            return std::nullopt;
        }
    }

    // Then check if the effect is blocked by another
    for( auto &elem : *effects ) {
        for( auto &_effect_it : elem.second ) {
            for( const auto &blocked_effect : _effect_it.second.get_blocks_effects() ) {
                if( blocked_effect == eff_id ) {
                    return std::nullopt;
                }
            }
        }
    }

    // Refresh a deferred alias in place rather than starting a second fire.
    const std::optional<bodypart_id> key = targeted_character_fire ? onfire_effect_key( bp ) :
                                           std::optional<bodypart_id>( bp );
    if( !key ) {
        return std::nullopt;
    }
    const auto matching_map = effects->find( eff_id );
    if( matching_map != effects->end() ) {
        const auto found_effect = matching_map->second.find( *key );
        if( found_effect != matching_map->second.end() ) {
            if( !targeted_character_fire && eff_id == effect_onfire &&
                is_pending_fire_removal( found_effect->second ) ) {
                return std::nullopt;
            }
            return refresh_existing_effect( type, found_effect->second, dur, *key, bp, intensity,
                                            targeted_character_fire, written_effect );
        }
    }
    return apply_new_effect_record( source, type, dur, bp, permanent, intensity, deferred,
                                    targeted_character_fire, written_effect );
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
    effects_map removed;
    removed.swap( *effects );
    for( const auto &elem : removed ) {
        for( const auto &_effect_it : elem.second ) {
            const effect &e = _effect_it.second;
            on_effect_int_change( e.get_id(), 0, e.get_bp() );
        }
    }
}
void Creature::restore_effects_snapshot( const std::vector<effect> &snapshot )
{
    clear_effects();
    for( const effect &entry : snapshot ) {
        if( entry.is_null() ) {
            continue; // A retired effect in a saved combat result.
        }
        ( *effects )[entry.get_id()][entry.get_bp()] = entry;
        on_effect_int_change( entry.get_id(), entry.get_intensity(), entry.get_bp() );
    }
    normalize_onfire_effects();
}

bool Creature::remove_effect( const efftype_id &requested_id, bodypart_id bp )
{
    return remove_effect_impl( requested_id, bp, nullptr );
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

bool Creature::has_any_effects() const noexcept
{
    return !effects->empty();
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

const effects_map &Creature::get_effects_map() const
{
    return *effects;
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
bool Creature::process_effects()
{
    map *const here = ( world() != nullptr && world()->active_map_context() != nullptr ) ?
                      &world()->current_map() : nullptr;
    std::vector<queued_effect_removal> removals;
    std::optional<ccb::domains::character::pain_reaction_scope> pain_reaction;
    bool pending_kill = false;
    std::string kill_msg;
    std::optional<event_type> kill_event;
    effect_source kill_source = effect_source::empty();

    const safe_reference<Creature> self = get_safe_reference();
    const bool was_deferred = std::exchange( defer_onfire_normalization, true );
    on_out_of_scope restore_defer( [&self, was_deferred]() {
        if( Creature *live = self.get() ) {
            live->defer_onfire_normalization = was_deferred;
        }
    } );

    const auto decay = [&]( effect & e, const effect_record_key * fire ) {
        if( has_flag( json_flag_FREEZE_EFFECTS ) && !e.has_flag( json_flag_FREEZE_EFFECTS ) ) {
            return true;
        }
        for( const efftype_id &removed_effect : e.get_removes_effects() ) {
            removals.push_back( { removed_effect, bodypart_str_id::NULL_ID(), std::nullopt } );
        }
        const ccb::sim::WorldRuntime *const rt = world();
        const time_point now = calendar::now( rt );
        const int prev_int = e.get_intensity();
        if( Character *ch = as_character();
            ch != nullptr && !pain_reaction && is_pain_relief_decay_tick( e, now ) ) {
            pain_reaction.emplace( *ch );
        }
        if( e.decay( now, rt != nullptr && this == rt->primary_character(), *effects, rt ) ) {
            removals.push_back( make_expiry_removal( e, as_character() != nullptr, fire ) );
        }
        effect *live = &e;
        if( e.get_intensity() != prev_int && e.get_duration() > 0_turns ) {
            on_effect_int_change( e.get_id(), e.get_intensity(), e.get_bp() );
            if( !self || ( pain_reaction && !pain_reaction->lifetime() ) ) {
                return false;
            }
            if( fire != nullptr ) {
                live = find_effect_record( effect_onfire, *fire );
            }
        }
        if( live != nullptr && !pending_kill && effect_kill_roll( *live, resists_effect( *live ) ) ) {
            pending_kill = true;
            kill_msg = live->get_death_message();
            kill_event = live->death_event();
            kill_source = live->get_source();
        }
        return self && ( !pain_reaction || pain_reaction->lifetime() );
    };

    for( auto it = effects->begin(); it != effects->end(); ) {
        if( it->first == effect_onfire ) {
            for( const effect_record_key &fire : snapshot_onfire_keys( it->second ) ) {
                if( effect *e = find_effect_record( effect_onfire, fire ); e != nullptr && !decay( *e, &fire ) ) {
                    return false;
                }
            }
            it = effects->upper_bound( effect_onfire );
        } else {
            for( auto &entry : it->second ) {
                if( !decay( entry.second, nullptr ) ) {
                    return false;
                }
            }
            ++it;
        }
    }

    for( const queued_effect_removal &removal : removals ) {
        if( Character *ch = as_character();
            ch != nullptr && !pain_reaction && has_effect( removal.id, removal.part ) &&
            ccb::domains::character::is_pain_effect( removal.id, removal.part ) ) {
            pain_reaction.emplace( *ch );
        }
        remove_effect_impl( removal.id, removal.part,
                            pain_reaction ? &pain_reaction->lifetime() : nullptr, nullptr,
                            removal.expiry_generation );
        if( !self || ( pain_reaction && !pain_reaction->lifetime() ) ) {
            return false;
        }
    }
    if( pending_kill && self && !is_dead_state() ) {
        add_msg_if_player( m_bad, kill_msg );
        if( kill_event && is_controlled_for_death_event( *this ) ) {
            send_effect_death_event( *kill_event );
            if( !self ) {
                return false;
            }
        }
        die( here, kill_source.resolve_creature( here != nullptr ?
                ccb::sim::map_world( *here ) : world() ) );
        if( !self ) {
            return false;
        }
    }
    defer_onfire_normalization = was_deferred;
    if( onfire_normalization_pending && !was_deferred ) {
        normalize_onfire_effects();
    }
    restore_defer.cancel();
    if( pain_reaction ) {
        pain_reaction->finish();
        return pain_reaction->lifetime().get_alive() != nullptr;
    }
    return true;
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
    effects_map new_effects;
    for( auto it = effects->begin(); it != effects->end(); ) {
        auto &[eff_id, bp_effect_map] = *it;
        const effect_migration *migration = effect_migration::find_migration( eff_id );
        if( migration != nullptr && !migration->id_new ) {
            it = effects->erase( it );
            continue;
        }

        // A retired payload can be null even if its outer map key isn't retired.
        for( auto part = bp_effect_map.begin(); part != bp_effect_map.end(); ) {
            if( part->second.is_null() ) {
                part = bp_effect_map.erase( part );
            } else {
                ++part;
            }
        }
        if( bp_effect_map.empty() ) {
            it = effects->erase( it );
        } else if( migration != nullptr ) {
            const effect_type &new_type = migration->id_new->obj();
            for( auto &[bp_id, eff] : bp_effect_map ) {
                eff = effect( eff.get_source(), &new_type, eff.get_duration(), bp_id.id(),
                              eff.is_permanent(), eff.get_intensity(), eff.get_start_time() );
            }
            new_effects.emplace( *migration->id_new, std::move( bp_effect_map ) );
            it = effects->erase( it );
        } else {
            ++it;
        }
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
