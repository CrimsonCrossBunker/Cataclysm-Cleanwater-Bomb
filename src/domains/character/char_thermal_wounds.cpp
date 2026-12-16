#include "domains/character/char_thermal_wounds_ops.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "domains/character/bodypart.h"
#include "domains/character/character.h"
#include "domains/character/character_components.h"
#include "domains/character/morale.h"
#include "domains/character/wound.h"
#include "domains/combat/damage.h"
#include "domains/npc/npc.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/systems/messages.h"
#include "domains/systems/options.h"
#include "domains/systems/rng.h"
#include "domains/systems/translations.h"
#include "sim/world/world_runtime.h"

namespace
{

const damage_type_id damage_cold( "cold" );
const damage_type_id damage_heat( "heat" );
const efftype_id effect_incorporeal( "incorporeal" );
const json_character_flag json_flag_BIONIC_LIMB( "BIONIC_LIMB" );
const json_character_flag json_flag_CANNOT_CHANGE_TEMPERATURE( "CANNOT_CHANGE_TEMPERATURE" );
const json_character_flag json_flag_CANNOT_TAKE_DAMAGE( "CANNOT_TAKE_DAMAGE" );
const json_character_flag json_flag_IGNORE_TEMP( "IGNORE_TEMP" );
const json_character_flag json_flag_NON_FLESH_LIMB( "NON_FLESH_LIMB" );
const json_character_flag json_flag_THERMAL_BURN_PROTECTION( "THERMAL_BURN_PROTECTION" );
const trait_id trait_DEBUG_NOTEMP( "DEBUG_NOTEMP" );
const wound_type_id wound_thermal_blister( "thermal_blister" );
const wound_type_id wound_thermal_burn( "thermal_burn" );

struct restored_limb_state {
    bodypart *part = nullptr;
    bodypart::thermal_state thermal;
    std::optional<int> hp;
};

bool roll_for_wounds( const Character &who )
{
    const options_manager *const opts = who.world() != nullptr ? who.world()->options() : nullptr;
    const float chance = options_manager::get_option<float>( opts, "WOUND_CHANCE" );
    return chance >= 1.0f ||
           ( chance > 0.0f && ccb::sim::random::ratio( who.world(), chance, 1.0f ) );
}

std::vector<restored_limb_state> collect_snapshot_limb_states(
    Character &who, const JsonObject &parts, const JsonObject &identities,
    const std::optional<JsonObject> &hp_parts,
    const ccb::domains::character::thermal_rewind_details *details,
    const bodypart *&fallback_part )
{
    const auto &body = who.get_body();
    std::vector<restored_limb_state> states;
    states.reserve( body.size() );
    for( const auto &entry : body ) {
        const bodypart_str_id &id = entry.first;
        bodypart *const part = who.get_part( id );
        if( part == nullptr || !part->matches_rewind_identity( identities ) ) {
            continue;
        }
        if( details != nullptr && id == details->fallback_hit.part ) {
            fallback_part = part;
        }
        restored_limb_state &saved_limb = states.emplace_back(
                                              restored_limb_state{ part, {}, std::nullopt } );
        bodypart::thermal_state &state = saved_limb.thermal;
        if( hp_parts ) {
            saved_limb.hp = hp_parts->get_int( id.str() );
        }
        if( parts.has_member( id.str() ) ) {
            state.deserialize( parts.get_object( id.str() ) );
            if( state.exposure > 0_turns ) {
                const auto target = body.find( state.exposure_target );
                if( state.exposure_target !=
                    ccb::domains::character::thermal_wound_part( who, id.id() ).id() ||
                    target == body.end() ||
                    !target->second.matches_rewind_identity( identities ) ) {
                    state.exposure = 0_turns;
                }
            }
        }
    }
    return states;
}

} // namespace

namespace ccb::domains::character
{

thermal_hit::thermal_hit() : contact( bodypart_str_id::NULL_ID() ) {}

bodypart_id thermal_wound_part( const Character &who, const bodypart_id &contact )
{
    const bodypart_id null_part = bodypart_str_id::NULL_ID().id();
    if( !contact.is_valid() || !who.has_part( contact ) ) {
        return null_part;
    }

    bodypart_id part = contact;
    for( std::size_t remaining = who.get_body().size(); remaining > 0; --remaining ) {
        if( part == null_part || part->has_flag( json_flag_BIONIC_LIMB ) ||
            part->has_flag( json_flag_NON_FLESH_LIMB ) ) {
            return null_part;
        }
        const bodypart_str_id &main = part->main_part;
        if( main == part.id() ) {
            return part;
        }
        if( main.is_null() || !main.is_valid() ) {
            return null_part;
        }
        part = who.get_part_id( main.id(), body_part_filter::next_best, true );
    }
    return null_part;
}

bool apply_thermal_burn( Character &who, const bodypart_id &contact, bool severe,
                         bool from_exposure )
{
    if( who.is_dead_state() || who.has_effect( effect_incorporeal ) ||
        who.has_flag( json_flag_CANNOT_TAKE_DAMAGE ) || who.is_immune_damage( damage_heat ) ||
        who.has_flag( json_flag_THERMAL_BURN_PROTECTION ) ) {
        return false;
    }

    const bodypart_id main = thermal_wound_part( who, contact );
    if( main == bodypart_str_id::NULL_ID() ) {
        return false;
    }

    bodypart *const part = who.get_part( main );
    if( part == nullptr ) {
        return false;
    }
    if( part->has_wound( wound_thermal_burn ) ||
        ( !severe && part->has_wound( wound_thermal_blister ) ) ) {
        if( from_exposure ) {
            support_contact_burn( who, *part, severe );
        }
        return false;
    }
    std::optional<pain_reaction_scope> pain_reaction;
    if( from_exposure && !pain_reaction_scope::is_active( who ) ) {
        pain_reaction.emplace( who );
    }
    // Install the new tier first: removing the last thermal wound would record a cure.
    part->add_wound( severe ? wound_thermal_burn : wound_thermal_blister );
    if( severe ) {
        part->remove_all_wounds_of_type( wound_thermal_blister );
    }
    if( severe ) {
        who.add_msg_if_player( m_bad, _( "You suffer a severe burn on your %s!" ),
                               body_part_name( main ) );
    } else {
        who.add_msg_if_player( m_bad, _( "Heat blisters form on your %s!" ),
                               body_part_name( main ) );
    }
    if( !from_exposure ) {
        who.mind().morale->on_stat_change( "perceived_pain", who.get_perceived_pain() );
    }
    return true;
}

void support_contact_burn( Character &who, bodypart &part, bool severe )
{
    std::optional<recent_damage_record> &slot = who.body_state().last_damage_record;
    if( !slot || slot->burn_part != part.get_id().id() ||
        slot->burn_identity != part.identity_generation() ||
        !part.has_wound( slot->burn_type ) ) {
        return;
    }
    recent_damage_record &record = *slot;
    wound &burn = *part.get_wound( record.burn_type );
    if( !burn.is_reversible_contact() ) {
        return;
    }
    if( severe || burn.type == wound_thermal_blister ) {
        burn.set_reversible_contact( false );
        return;
    }

    const time_duration progress = burn.get_healing_progress();
    if( !record.prior_blister ||
        record.prior_blister->update_wound( progress - record.prior_blister_burn_progress ) ) {
        record.prior_blister.emplace( wound_thermal_blister );
    }
    record.prior_blister_burn_progress = progress;
}

void save_thermal_wounds( Character &who, const std::string &slot, bool include_hp )
{
    std::ostringstream saved;
    JsonOut out( saved );
    out.start_object();
    out.member( "limb_identities" );
    out.start_object();
    for( const auto &entry : who.get_body() ) {
        if( bodypart *part = who.get_part( entry.first ) ) {
            out.member( entry.first.str(), part->ensure_rewind_identity() );
        }
    }
    out.end_object();
    if( include_hp ) {
        out.member( "hp_parts" );
        out.start_object();
        for( const auto &[id, part] : who.get_body() ) {
            out.member( id.str(), part.get_hp_cur() );
        }
        out.end_object();
    }
    out.member( "thermal_parts" );
    out.start_object();
    for( const auto &[id, part] : who.get_body() ) {
        const bodypart_str_id target = part.has_heat_exposure() ?
                                       thermal_wound_part( who, id.id() ).id() :
                                       bodypart_str_id::NULL_ID();
        part.write_thermal_state( out, target );
    }
    out.end_object();
    write_last_damage_record( who, out );
    out.end_object();
    who.set_value( "thermal_snapshot:" + slot, std::move( saved ).str() );
}

bool restore_thermal_wounds( Character &who, const std::string &slot, bool keep_snapshot,
                             thermal_rewind_details *details )
{
    if( details != nullptr ) {
        details->has_hp_baseline = false;
    }
    const std::string key = "thermal_snapshot:" + slot;
    const diag_value *saved = who.maybe_get_value( key );
    if( saved == nullptr || !saved->is_str() ) {
        return false;
    }

    try {
        const JsonObject snapshot = json_loader::from_string( saved->str() ).get_object();
        if( !snapshot.has_member( "limb_identities" ) ) {
            snapshot.allow_omitted_members();
            return false;
        }
        const JsonObject parts = snapshot.get_object( "thermal_parts" );
        parts.allow_omitted_members();
        const JsonObject identities = snapshot.get_object( "limb_identities" );
        identities.allow_omitted_members();
        std::optional<JsonObject> hp_parts;
        if( snapshot.has_member( "hp_parts" ) ) {
            hp_parts.emplace( snapshot.get_object( "hp_parts" ) ).allow_omitted_members();
        }
        const bodypart *fallback_part = nullptr;
        std::vector<restored_limb_state> states =
            collect_snapshot_limb_states( who, parts, identities, hp_parts, details, fallback_part );
        read_last_damage_record( who, snapshot, &identities );
        if( details != nullptr && !who.body_state().last_damage_record &&
            fallback_part != nullptr &&
            details->fallback_hit.part != bodypart_str_id::NULL_ID() &&
            details->fallback_hit.amount > 0 ) {
            const recent_damage &hit = details->fallback_hit;
            who.body_state().last_damage_record.emplace( recent_damage_record{
                { hit.part, hit.amount, std::max( hit.pain, 0 ) },
                fallback_part->identity_generation()
            } );
        }
        for( auto &[part, thermal, hp] : states ) {
            part->restore_thermal_state( std::move( thermal ) );
            if( hp ) {
                part->set_hp_cur( *hp );
            }
        }
        if( hp_parts ) {
            who.body_state().cached_dead_state.reset();
        }
        if( details != nullptr ) {
            details->has_hp_baseline = hp_parts.has_value();
        }
    } catch( const JsonError &err ) {
        add_msg_debug( debugmode::DF_WOUNDS, "Invalid thermal wound snapshot: %s", err.what() );
        return false;
    }
    ++who.body_state().damage_record_generation;
    if( !keep_snapshot ) {
        who.remove_value( key );
    }
    who.mind().morale->on_stat_change( "perceived_pain", who.get_perceived_pain() );
    return true;
}

bodypart_str_id record_scripted_damage( Character &who, const bodypart_str_id &part, int amount,
                                        int pain )
{
    if( part.is_null() || !part.is_valid() ) {
        return bodypart_str_id::NULL_ID();
    }
    const bodypart_str_id recipient = who.get_part_id( part, body_part_filter::next_best, true ).id();
    const auto &body = who.get_body();
    const auto found = body.find( recipient );
    if( found != body.end() ) {
        remember_damage( who, recipient, found->second.identity_generation(),
                         std::max( amount, 0 ), std::max( pain, 0 ) );
    }
    return recipient;
}

void forget_recent_damage( Character &who )
{
    std::optional<recent_damage_record> &slot = who.body_state().last_damage_record;
    if( slot && !slot->burn_part.is_null() ) {
        bodypart *const found = who.get_part( slot->burn_part );
        if( found != nullptr && found->identity_generation() == slot->burn_identity &&
            found->has_wound( slot->burn_type ) ) {
            found->get_wound( slot->burn_type )->set_reversible_contact( false );
        }
    }
    slot.reset();
    ++who.body_state().damage_record_generation;
}

recent_damage damage_for_reversal( const Character &who, const recent_damage_record &record )
{
    const auto &body = who.get_body();
    const auto recipient = body.find( record.damage.part );
    if( recipient == body.end() ||
        recipient->second.identity_generation() != record.hp_identity ) {
        return {};
    }
    return record.damage;
}

std::optional<recent_damage> take_recent_damage( Character &who )
{
    std::optional<recent_damage_record> &slot = who.body_state().last_damage_record;
    if( !slot ) {
        return std::nullopt;
    }

    recent_damage damage = damage_for_reversal( who, *slot );
    if( !slot->burn_part.is_null() ) {
        bodypart *const part = who.get_part( slot->burn_part );
        if( part != nullptr && part->identity_generation() == slot->burn_identity &&
            part->has_wound( slot->burn_type ) ) {
            const wound &burn = *part->get_wound( slot->burn_type );
            if( burn.is_reversible_contact() ) {
                std::optional<wound> &prior = slot->prior_blister;
                if( prior && !prior->update_wound(
                        burn.get_healing_progress() - slot->prior_blister_burn_progress ) ) {
                    part->add_wound( *prior );
                }
                part->erase_wound( slot->burn_type );
                damage.burn_reverted = true;
                who.mind().morale->on_stat_change( "perceived_pain",
                                                   who.get_perceived_pain() );
            }
        }
    }
    slot.emplace();
    ++who.body_state().damage_record_generation;
    return damage;
}

void remember_damage( Character &who, const bodypart_str_id &part, std::uint64_t hp_identity,
                      int amount, int pain )
{
    forget_recent_damage( who );
    who.body_state().last_damage_record.emplace(
    recent_damage_record{ { part, amount, pain }, hp_identity } );
}

void read_last_damage_record( Character &who, const JsonObject &data,
                              const JsonObject *rewind_identities )
{
    std::optional<recent_damage_record> &slot = who.body_state().last_damage_record;
    if( !data.has_member( "last_damage_record" ) ) {
        slot.reset();
        return;
    }
    const JsonObject hit = data.get_object( "last_damage_record" );
    recent_damage_record record;
    record.damage.part = bodypart_str_id( hit.get_string( "part" ) );
    record.damage.amount = hit.get_int( "amount" );
    record.damage.pain = hit.get_int( "pain" );
    const auto matches = [rewind_identities]( const bodypart & part ) {
        return rewind_identities == nullptr || part.matches_rewind_identity( *rewind_identities );
    };
    const auto &body = who.get_body();
    const auto recipient = body.find( record.damage.part );
    if( recipient != body.end() && matches( recipient->second ) ) {
        record.hp_identity = recipient->second.identity_generation();
    } else {
        record.damage = {};
    }
    hit.read( "burn_part", record.burn_part );
    hit.read( "burn_type", record.burn_type );
    if( hit.has_member( "prior_blister" ) ) {
        record.prior_blister.emplace().deserialize( hit.get_object( "prior_blister" ) );
        hit.read( "prior_blister_burn_progress", record.prior_blister_burn_progress );
    }
    if( !record.burn_part.is_null() ) {
        const auto burn_part = body.find( record.burn_part );
        if( burn_part != body.end() && matches( burn_part->second ) ) {
            record.burn_identity = burn_part->second.identity_generation();
        } else {
            record.burn_part = bodypart_str_id::NULL_ID();
            record.prior_blister.reset();
        }
    }
    slot = std::move( record );
}

void write_last_damage_record( const Character &who, JsonOut &out )
{
    const std::optional<recent_damage_record> &slot = who.body_state().last_damage_record;
    if( !slot ) {
        return;
    }
    const recent_damage_record &record = *slot;
    const recent_damage damage = damage_for_reversal( who, record );
    out.member( "last_damage_record" );
    out.start_object();
    out.member( "part", damage.part );
    out.member( "amount", damage.amount );
    out.member( "pain", damage.pain );
    const auto &body = who.get_body();
    const auto burn_part = body.find( record.burn_part );
    if( !record.burn_part.is_null() && burn_part != body.end() &&
        burn_part->second.identity_generation() == record.burn_identity ) {
        out.member( "burn_part", record.burn_part );
        out.member( "burn_type", record.burn_type );
        if( record.prior_blister ) {
            out.member( "prior_blister", *record.prior_blister );
            out.member( "prior_blister_burn_progress", record.prior_blister_burn_progress );
        }
    }
    out.end_object();
}

void commit_thermal_contact( Character &who, const thermal_hit &thermal,
                             const dealt_damage_instance &dealt,
                             std::optional<bool> &wound_roll, bool record_contact )
{
    constexpr int min_blister_damage = 4;
    constexpr int min_severe_burn_damage = 12;
    const int heat = dealt.type_damage( damage_heat );
    const int cold = dealt.type_damage( damage_cold );
    if( heat == cold && heat < min_blister_damage ) {
        return;
    }
    const npc *const target_npc = who.as_npc();
    if( target_npc != nullptr && target_npc->is_replaying_effects_on_load() ) {
        return;
    }
    if( heat >= min_blister_damage ) {
        wound_roll = roll_for_wounds( who );
    }
    const bool burn = wound_roll.value_or( false );
    const bool impulse = heat != cold && !who.has_trait( trait_DEBUG_NOTEMP ) &&
                         !who.has_flag( json_flag_CANNOT_CHANGE_TEMPERATURE );
    if( !burn && !impulse ) {
        return;
    }

    if( !who.has_part( thermal.contact ) ) {
        return;
    }
    bodypart *const actual_contact = who.get_part( thermal.contact );
    if( actual_contact == nullptr ||
        actual_contact->identity_generation() != thermal.contact_identity ) {
        return;
    }
    if( impulse && !thermal.contact->has_flag( json_flag_IGNORE_TEMP ) ) {
        constexpr units::temperature_delta per_damage = 0.25_C_delta;
        constexpr units::temperature_delta max_impulse = 5_C_delta;
        const units::temperature_delta delta = per_damage * ( heat - cold );
        actual_contact->mod_temp_cur( std::clamp( delta, -max_impulse, max_impulse ) );
    }
    if( !burn || thermal.wound_identity == 0 ) {
        return;
    }
    const bodypart_id main = thermal_wound_part( who, thermal.contact );
    if( main == bodypart_str_id::NULL_ID() || !who.has_part( main ) ) {
        return;
    }

    bodypart *const part = who.get_part( main );
    if( part == nullptr || part->identity_generation() != thermal.wound_identity ) {
        return;
    }
    const bool severe = heat >= min_severe_burn_damage;
    std::optional<wound> prior_blister;
    if( record_contact && severe && part->has_wound( wound_thermal_blister ) ) {
        prior_blister = *part->get_wound( wound_thermal_blister );
    }
    if( apply_thermal_burn( who, main, severe ) && record_contact ) {
        recent_damage_record &record = *who.body_state().last_damage_record;
        record.burn_part = main.id();
        record.burn_identity = part->identity_generation();
        record.burn_type = severe ? wound_thermal_burn : wound_thermal_blister;
        record.prior_blister = std::move( prior_blister );
        part->get_wound( record.burn_type )->set_reversible_contact( true );
    }
}

} // namespace ccb::domains::character
