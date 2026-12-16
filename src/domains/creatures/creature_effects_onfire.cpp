#include "domains/creatures/creature.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "domains/character/bodypart.h"
#include "domains/character/char_thermal_wounds_ops.h"
#include "domains/character/character.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/effect.h"
#include "domains/character/effect_source.h"
#include "domains/character/player_control.h"
#include "domains/items/flag.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_small_literal_vector.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/systems/messages.h"
#include "domains/systems/safe_reference.h"
#include "domains/systems/type_id.h"
#include "sim/map/map_world_access.h"
#include "sim/world/world_runtime.h"

static const efftype_id effect_onfire( "onfire" );
static const json_character_flag json_flag_FREEZE_EFFECTS( "FREEZE_EFFECTS" );

namespace
{
using effect_generations = small_literal_vector<std::uint64_t, 4, size_t>;

struct pending_fire_removal {
    const safe_reference<Creature> &creature;
    const effect_generations &generations;
    const pending_fire_removal *parent;
};

struct pending_fire_removal_scope {
    std::shared_ptr<creature_effect_scope_heads> heads;
    const pending_fire_removal *previous = nullptr;
    pending_fire_removal entry;

    pending_fire_removal_scope( const Creature &owner, const safe_reference<Creature> &ref,
                                const effect_generations &gens ) :
        heads( owner.ensure_effect_scope_heads() ),
        previous( static_cast<const pending_fire_removal *>( heads->fire_removal ) ),
        entry{ ref, gens, previous } {
        heads->fire_removal = &entry;
    }
    ~pending_fire_removal_scope() {
        heads->fire_removal = previous;
    }
    pending_fire_removal_scope( const pending_fire_removal_scope & ) = delete;
    pending_fire_removal_scope &operator=( const pending_fire_removal_scope & ) = delete;
};

// Follow the contact of an in-flight snapshot without copying the merge winner's fields.
class fire_write_watch
{
    public:
        fire_write_watch( const Creature &creature, const safe_reference<Creature> &owner,
                          bodypart_id key, bodypart_id contact, std::uint64_t generation ) :
            heads( creature.ensure_effect_scope_heads() ),
            owner( owner ), key( key ), last_contact( contact ), generation( generation ),
            parent( static_cast<fire_write_watch *>( heads->write_watch ) ) {
            heads->write_watch = this;
        }
        fire_write_watch( const fire_write_watch & ) = delete;
        fire_write_watch &operator=( const fire_write_watch & ) = delete;
        ~fire_write_watch() {
            heads->write_watch = parent;
        }

        bodypart_id contact( const Creature &creature ) const {
            if( generation != 0 ) {
                const effect &live = creature.get_effect( effect_onfire, key );
                if( !live.is_null() && live.identity_generation() == generation ) {
                    return creature.resolve_onfire_part( key );
                }
            }
            return last_contact;
        }

        static void follow( const Creature &creature, const effect &from, bodypart_id to,
                            const effect *winner = nullptr ) {
            creature_effect_scope_heads *const h = creature.effect_scope_heads();
            if( h == nullptr ) {
                return;
            }
            for( fire_write_watch *write = static_cast<fire_write_watch *>( h->write_watch );
                 write != nullptr; write = write->parent ) {
                if( write->generation != 0 && write->owner.get() == &creature &&
                    write->generation == from.identity_generation() ) {
                    write->key = to;
                    write->last_contact = to;
                    if( winner != nullptr ) {
                        write->generation = winner->identity_generation();
                    } else if( to == bodypart_str_id::NULL_ID() ) {
                        write->generation = 0;
                    }
                }
            }
        }

    private:
        std::shared_ptr<creature_effect_scope_heads> heads;
        const safe_reference<Creature> &owner;
        bodypart_id key;
        bodypart_id last_contact;
        std::uint64_t generation;
        fire_write_watch *const parent;
};

bool is_primary_actor( const Creature &who )
{
    const ccb::sim::WorldRuntime *const rt = who.world();
    return rt != nullptr && &who == rt->primary_character();
}

void send_character_gain_event( const Character &ch, const bodypart_str_id &part,
                                const efftype_id &eff_id, int intensity )
{
    const ccb::sim::WorldRuntime *const rt = ch.world();
    if( rt != nullptr && rt->events() != nullptr ) {
        rt->events()->send<event_type::character_gains_effect>( ch.getID(), part, eff_id, intensity );
    }
}

void send_character_int_event( const Character &ch, const bodypart_str_id &part,
                               const efftype_id &eff_id, int intensity )
{
    const ccb::sim::WorldRuntime *const rt = ch.world();
    if( rt != nullptr && rt->events() != nullptr ) {
        rt->events()->send<event_type::character_effect_intensity_changed>(
            ch.getID(), part, eff_id, intensity );
    }
}

bool effect_is_expired( const effect &e )
{
    return e.get_duration() <= 0_turns || e.get_intensity() <= 0;
}

bool collect_removal_originals(
    const std::map<bodypart_id, effect> &initial_parts, bodypart_id bp, bool exact,
    const Character *character, const character_action_guard *pain_target,
    const std::map<bodypart_id, std::uint64_t> *pain_effects,
    std::optional<std::uint64_t> expiry_generation,
    effect_generations &originals, bool &changes_felt_pain )
{
    const auto first = exact ? initial_parts.find( bp ) : initial_parts.begin();
    const auto last = exact && first != initial_parts.end() ? std::next( first ) : initial_parts.end();
    for( auto it = first; it != last; ++it ) {
        const auto &[key, e] = *it;
        const std::uint64_t generation = e.identity_generation();
        if( pain_effects != nullptr ) {
            const auto saved = pain_effects->find( key );
            if( saved == pain_effects->end() || saved->second != generation ) {
                continue;
            }
        }
        if( !expiry_generation || ( *expiry_generation == generation && effect_is_expired( e ) ) ) {
            originals.push_back( generation );
            if( character != nullptr && pain_target == nullptr && !changes_felt_pain ) {
                changes_felt_pain = ccb::domains::character::is_pain_effect( e.get_id(), key );
            }
        }
    }
    return !originals.empty();
}

std::map<bodypart_id, effect> detach_removed_effects(
    effects_map &all_effects, const efftype_id &eff_id, bodypart_id bp, bool exact,
    const effect_generations &originals, std::optional<std::uint64_t> expiry_generation )
{
    std::map<bodypart_id, effect> removed;
    const auto live = all_effects.find( eff_id );
    if( live == all_effects.end() ) {
        return removed;
    }
    auto &parts = live->second;
    auto it = exact ? parts.find( bp ) : parts.begin();
    const auto end = exact && it != parts.end() ? std::next( it ) : parts.end();
    while( it != end ) {
        const auto current = it++;
        const bool was_present =
            std::find( originals.begin(), originals.end(),
                       current->second.identity_generation() ) != originals.end();
        if( was_present &&
            ( eff_id == effect_onfire || !expiry_generation || effect_is_expired( current->second ) ) ) {
            removed.insert( parts.extract( current ) );
        }
    }
    if( parts.empty() ) {
        all_effects.erase( live );
    }
    return removed;
}

} // namespace

std::shared_ptr<creature_effect_scope_heads> Creature::ensure_effect_scope_heads() const
{
    if( !effect_scope_heads_.ptr ) {
        effect_scope_heads_.ptr = std::make_shared<creature_effect_scope_heads>();
    }
    return effect_scope_heads_.ptr;
}

bool Creature::stronger_fire( const effect &lhs, const effect &rhs )
{
    const auto strength = []( const effect & fire ) {
        const time_duration duration = fire.get_duration();
        return std::make_tuple( duration > 0_turns, fire.is_permanent(), duration );
    };
    return strength( lhs ) > strength( rhs );
}

bool Creature::is_pending_fire_removal( const effect &fire ) const
{
    const creature_effect_scope_heads *const h = effect_scope_heads();
    if( h == nullptr ) {
        return false;
    }
    for( const pending_fire_removal *loss =
             static_cast<const pending_fire_removal *>( h->fire_removal );
         loss != nullptr; loss = loss->parent ) {
        if( loss->creature.get() == this &&
            std::find( loss->generations.begin(), loss->generations.end(),
                       fire.identity_generation() ) != loss->generations.end() ) {
            return true;
        }
    }
    return false;
}

effect *Creature::find_effect_record( const efftype_id &id, effect_record_key record )
{
    effect &current = get_effect( id, bodypart_id( record.part ) );
    return !current.is_null() && current.identity_generation() == record.generation ?
           &current : nullptr;
}

bodypart_id Creature::resolve_onfire_part( bodypart_id bp ) const
{
    return bp == bodypart_str_id::NULL_ID() ? bp :
           get_part_id( bp, body_part_filter::next_best, true );
}

onfire_limb_watch::onfire_limb_watch( const Creature &creature, bodypart_id contact ) :
    heads( creature.ensure_effect_scope_heads() ),
    creature( creature ),
    parent( static_cast<onfire_limb_watch *>( heads->limb_watch ) )
{
    const bodypart_id main = contact->main_part;
    limb = main == contact ? contact : creature.resolve_onfire_part( main );
    const auto part = creature.body.find( limb.id() );
    if( part != creature.body.end() ) {
        limb_identity = part->second.identity_generation();
    }
    heads->limb_watch = this;
}

onfire_limb_watch::~onfire_limb_watch()
{
    heads->limb_watch = parent;
}

onfire_limb_watch *onfire_limb_watch::for_creature( const Creature &creature )
{
    const creature_effect_scope_heads *const h = creature.effect_scope_heads();
    if( h == nullptr ) {
        return nullptr;
    }
    return static_cast<onfire_limb_watch *>( h->limb_watch );
}

void onfire_limb_watch::record_break( bodypart_id part )
{
    if( !broken && limb_identity ) {
        const bodypart *target_limb = creature.get_part( part );
        broken = target_limb != nullptr && *limb_identity == target_limb->identity_generation();
    }
}

bool onfire_limb_watch::extinguished() const
{
    if( broken ) {
        return true;
    }
    if( !limb_identity ) {
        return false;
    }
    const auto current = creature.body.find( limb.id() );
    return current != creature.body.end() &&
           current->second.identity_generation() == *limb_identity &&
           current->second.get_hp_cur() == 0;
}

std::optional<bodypart_id> Creature::onfire_effect_key( bodypart_id actual_part ) const
{
    const bool has_removal = effect_scope_heads() != nullptr &&
                             effect_scope_heads()->fire_removal != nullptr;
    if( !has_removal && !onfire_normalization_pending ) {
        return actual_part;
    }
    const auto fire = effects->find( effect_onfire );
    if( fire == effects->end() ) {
        return actual_part;
    }
    const auto &parts = fire->second;
    const auto canonical = parts.find( actual_part );
    const bool canonical_pending = canonical != parts.end() &&
                                   is_pending_fire_removal( canonical->second );
    if( !onfire_normalization_pending ) {
        return canonical_pending ? std::nullopt : std::optional<bodypart_id>( actual_part );
    }
    auto best = canonical_pending ? parts.end() : canonical;
    for( auto it = parts.begin(); it != parts.end(); ++it ) {
        if( it->first != bodypart_str_id::NULL_ID() && it->first != actual_part &&
            ( best == parts.end() || stronger_fire( it->second, best->second ) ) &&
            !is_pending_fire_removal( it->second ) &&
            resolve_onfire_part( it->first ) == actual_part ) {
            best = it;
        }
    }
    if( best != parts.end() ) {
        return best->first;
    }
    return canonical_pending ? std::nullopt : std::optional<bodypart_id>( actual_part );
}

void Creature::normalize_onfire_effects()
{
    if( !as_character() ) {
        return;
    }
    if( defer_onfire_normalization ) {
        onfire_normalization_pending = true;
        return;
    }
    onfire_normalization_pending = false;
    const auto fire = effects->find( effect_onfire );
    if( fire == effects->end() ) {
        return;
    }
    auto &parts = fire->second;
    for( auto it = parts.begin(); it != parts.end(); ) {
        auto current = it++;
        const bodypart_id old_part = current->first;
        const bodypart_id actual_part = resolve_onfire_part( old_part );
        if( actual_part == old_part ) {
            if( current->second.get_bp() != actual_part ) {
                current->second.set_bp( actual_part.id() );
            }
            continue;
        }
        if( actual_part == bodypart_str_id::NULL_ID() ) {
            fire_write_watch::follow( *this, current->second, actual_part );
            parts.erase( current );
            continue;
        }
        fire_write_watch::follow( *this, current->second, actual_part );
        auto record = parts.extract( current );
        record.key() = actual_part;
        record.mapped().set_bp( actual_part.id() );
        auto insertion = parts.insert( std::move( record ) );
        if( !insertion.inserted ) {
            effect &duplicate = insertion.node.mapped();
            effect &existing = insertion.position->second;
            if( stronger_fire( duplicate, existing ) ) {
                fire_write_watch::follow( *this, existing, actual_part, &duplicate );
                existing = std::move( duplicate );
            } else {
                fire_write_watch::follow( *this, duplicate, actual_part, &existing );
            }
        }
    }
    if( parts.empty() ) {
        effects->erase( fire );
    }
}

std::optional<bodypart_id> Creature::refresh_existing_effect(
    const effect_type &type, effect &e, const time_duration &dur,
    bodypart_id key, bodypart_id bp, int intensity, bool targeted_character_fire,
    effect *written_effect )
{
    std::optional<ccb::domains::character::pain_reaction_scope> pain_reaction;
    if( Character *ch = as_character();
        ch && ccb::domains::character::is_pain_relief_effect( type.id, key ) ) {
        pain_reaction.emplace( *ch );
    }
    const int prev_int = e.get_intensity();
    e.mod_duration( dur * e.get_dur_add_perc() / 100 );
    if( e.get_int_dur_factor() > 0_turns ) {
        // Duration-driven intensity is updated inside mod_duration.
    } else if( intensity > 0 ) {
        e.set_intensity( intensity, is_primary_actor( *this ), world() );
    } else if( e.get_int_add_val() != 0 ) {
        e.mod_intensity( e.get_int_add_val(), is_primary_actor( *this ), world() );
    }
    e.clamp_intensity();
    if( written_effect != nullptr ) {
        *written_effect = e;
    }
    const int new_int = e.get_intensity();
    if( new_int != prev_int ) {
        const safe_reference<Creature> lifetime = get_safe_reference();
        std::optional<fire_write_watch> write;
        if( targeted_character_fire && written_effect != nullptr ) {
            write.emplace( *this, lifetime, key, bp, e.identity_generation() );
        }
        on_effect_int_change( type.id, new_int, key );
        if( lifetime && ( !pain_reaction || pain_reaction->lifetime() ) ) {
            if( Character *ch = as_character() ) {
                send_character_int_event( *ch, key.id(), type.id, new_int );
            }
            if( lifetime && write ) {
                return write->contact( *this );
            }
        }
    }
    return bp;
}

std::optional<bodypart_id> Creature::apply_new_effect_record(
    const effect_source &source, const effect_type &type, const time_duration &dur,
    bodypart_id bp, bool permanent, int intensity, bool deferred,
    bool targeted_character_fire, effect *written_effect )
{
    const efftype_id &eff_id = type.id;
    const time_duration duration = permanent ? std::max( dur, 1_seconds ) : dur;
    const bodypart_str_id written_part = bp.id();
    effect e( effect_source( source ), &type, duration, written_part, permanent, intensity,
              calendar::now( world() ) );
    std::optional<ccb::domains::character::pain_reaction_scope> pain_reaction;
    if( Character *ch = as_character();
        ch && ccb::domains::character::is_pain_effect( eff_id, bp ) ) {
        pain_reaction.emplace( *ch );
    }
    effect &stored = ( *effects )[eff_id][bp];
    stored = e;
    const effect_record_key original{
        bp.to_i(),
        targeted_character_fire &&( !deferred || written_effect != nullptr ) ?
        stored.identity_generation() : 0
    };
    if( written_effect != nullptr ) {
        *written_effect = e;
    }
    std::optional<std::uint64_t> contact_identity;
    if( targeted_character_fire && !deferred ) {
        if( const auto part = body.find( written_part ); part != body.end() ) {
            contact_identity = part->second.identity_generation();
        }
    }
    const safe_reference<Creature> lifetime = get_safe_reference();
    std::optional<fire_write_watch> write;
    if( targeted_character_fire && written_effect != nullptr ) {
        write.emplace( *this, lifetime, bp, bp, original.generation );
    }
    const auto applied_part = [this, bp, &write, &lifetime]() {
        return write && lifetime ? write->contact( *this ) : bp;
    };
    if( Character *ch = as_character() ) {
        send_character_gain_event( *ch, written_part, type.id, intensity );
        if( !lifetime || ( pain_reaction && !pain_reaction->lifetime() ) ) {
            return bp;
        }
        if( is_primary_actor( *this ) ) {
            type.add_apply_msg( e.get_intensity(), world() );
        }
    }
    on_effect_int_change( type.id, e.get_intensity(), bp );
    if( deferred || !lifetime || ( pain_reaction && !pain_reaction->lifetime() ) ) {
        return applied_part();
    }
    if( !targeted_character_fire ) {
        process_one_effect( e, true );
        return applied_part();
    }
    const auto part = body.find( written_part );
    if( !contact_identity || part == body.end() ||
        *contact_identity != part->second.identity_generation() ||
        !find_effect_record( eff_id, original ) ) {
        return applied_part();
    }
    {
        const bool was_deferred = std::exchange( defer_onfire_normalization, true );
        const on_out_of_scope restore_defer( [&lifetime, was_deferred]() {
            if( Creature *live = lifetime.get() ) {
                live->defer_onfire_normalization = was_deferred;
            }
        } );
        const onfire_limb_watch limb_watch( *this, bp );
        const bool fire_active = !has_flag( json_flag_FREEZE_EFFECTS );
        process_one_effect( e, true );
        if( lifetime && fire_active && limb_watch.extinguished() ) {
            if( effect *live = find_effect_record( eff_id, original ) ) {
                live->set_duration( 0_turns );
            }
        }
    }
    if( lifetime && onfire_normalization_pending && !defer_onfire_normalization ) {
        normalize_onfire_effects();
    }
    return applied_part();
}

bool Creature::remove_effect_impl( const efftype_id &requested_id, bodypart_id bp,
                                   const character_action_guard *pain_target,
                                   const std::map<bodypart_id, std::uint64_t> *pain_effects,
                                   std::optional<std::uint64_t> expiry_generation )
{
    const auto group = effects->find( requested_id );
    if( group == effects->end() ) {
        return false;
    }
    effect_generations originals;
    const bool exact = expiry_generation || bp != bodypart_str_id::NULL_ID();
    Character *const character = as_character();
    bool changes_felt_pain = false;
    if( !collect_removal_originals( group->second, bp, exact, character, pain_target,
                                    pain_effects, expiry_generation, originals,
                                    changes_felt_pain ) ) {
        return false;
    }
    const safe_reference<Creature> creature_reference = get_safe_reference();
    const effect_type &type = requested_id.obj();
    const efftype_id &eff_id = type.id;
    std::optional<ccb::domains::character::pain_reaction_scope> pain_reaction;
    const auto target_valid = [&creature_reference, &pain_reaction, pain_target]() {
        return creature_reference && ( pain_target == nullptr || *pain_target ) &&
               ( !pain_reaction || pain_reaction->lifetime() );
    };

    if( character != nullptr ) {
        if( changes_felt_pain ) {
            pain_reaction.emplace( *character );
        }
        if( is_primary_actor( *this ) && !type.get_remove_message().empty() ) {
            ccb::sim::messages::push( world(),
                                      type.lose_game_message_type( get_effect( eff_id, bp.id() ).get_intensity() ),
                                      type.get_remove_message() );
        }
        const auto send_loss_event = [&]() {
            const ccb::sim::WorldRuntime *const rt = world();
            if( rt != nullptr && rt->events() != nullptr ) {
                rt->events()->send<event_type::character_loses_effect>(
                    character->getID(), bp.id(), type.id );
            }
        };
        if( eff_id == effect_onfire ) {
            const bool was_deferred = std::exchange( defer_onfire_normalization, true );
            const on_out_of_scope restore_defer( [&creature_reference, was_deferred]() {
                if( Creature *live = creature_reference.get() ) {
                    live->defer_onfire_normalization = was_deferred;
                }
            } );
            const pending_fire_removal_scope pending( *this, creature_reference, originals );
            send_loss_event();
        } else {
            send_loss_event();
        }
        if( !target_valid() ) {
            return pain_target == nullptr;
        }
    }

    const bool dispatch_lua_hook =
        type.has_flag( flag_EFFECT_LUA_ON_REMOVED ) && has_effect_removed_lua_hook();
    const std::map<bodypart_id, effect> removed =
        detach_removed_effects( *effects, eff_id, bp, exact, originals, expiry_generation );
    for( const auto &entry : removed ) {
        on_effect_int_change( eff_id, 0, entry.first );
        if( !target_valid() ) {
            return true;
        }
    }
    if( eff_id == effect_onfire && onfire_normalization_pending && !defer_onfire_normalization ) {
        normalize_onfire_effects();
    }
    if( !dispatch_lua_hook ) {
        return pain_target == nullptr || !removed.empty();
    }
    for( const auto &entry : removed ) {
        const std::string body_part = entry.first == bodypart_str_id::NULL_ID() ?
                                      std::string() : entry.first.id().str();
        dispatch_effect_removed_lua_hook( eff_id, body_part );
        if( !target_valid() ) {
            return true;
        }
    }
    return pain_target == nullptr || !removed.empty();
}
