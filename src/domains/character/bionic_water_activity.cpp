#include "domains/character/bionic_water_activity.h"

#include <algorithm>
#include <utility>
#include <vector>

#include "activities/activity_host_context.h"

#include "domains/character/bionics.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/character/character.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/color.h"
#include "domains/items/item_uid.h"
#include "domains/items/item_unload.h"
#include "domains/systems/json.h"
#include "protocol/command.h"
#include "sim/world/choice_session.h"
#include "domains/map/map_query_ops.h"
#include "domains/map/map_selector.h"
#include "activities/player_activity.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/translations.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/items/item_display_ops.h"
#include "domains/items/item_thermal_ops.h"

namespace
{
int remaining_water( const item &corpse )
{
    return std::max( 0, static_cast<int>( corpse.get_var( "remaining_water",
            corpse.volume() / 500_ml ) ) );
}

item water_from_corpse( const item &corpse, const time_point &now )
{
    item water( itype_id( "water_clean" ), now, remaining_water( corpse ) );
    ccb::domains::items::set_item_temperature( water,  corpse.temperature );
    return water;
}
} // namespace

item_location resolve_bionic_water_source( Character &who, const item_source &source )
{
    if( source.kind != "map" || source.path.size() != 1 || source.position != who.pos_abs() ) {
        return item_location();
    }
    ccb::sim::WorldRuntime *const wr = who.world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    map &here = wr->current_map();
    item_location target = resolve_item_source( who, here, source );
    return target && target->is_corpse() && remaining_water( *target ) > 0 ? target : item_location();
}

std::optional<item_source> query_bionic_water_source( Character &who )
{
    const character_action_guard lifetime( who );
    const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( who.world() ) );
    std::vector<item_source> sources;
    ccb::sim::WorldRuntime *const wr = who.world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    map &here = wr->current_map();
    for( item *entry : ccb::domains::maps::items_at( here, who.pos_bub() ) ) {
        if( entry->is_corpse() && remaining_water( *entry ) > 0 ) {
            sources.push_back( capture_item_source( who,
                                                    item_location( map_cursor( here, who.pos_bub() ), entry ) ) );
        }
    }
    if( sources.empty() ) {
        who.add_msg_if_player( m_bad, _( "There is no suitable corpse on this tile." ) );
    }
    const bool is_local_actor = wr != nullptr && wr->primary_character() == &who;
    for( size_t idx = 0; idx < sources.size(); ++idx ) {
        const item_source &source = sources[idx];
        item_location target = resolve_bionic_water_source( who, source );
        if( !target || !is_local_actor ) {
            continue;
        }
        const std::string choice_id = "bionic_water_activity::extract_" + std::to_string( idx );
        const std::string msg = string_format(
                                    _( "Extract water from the %s" ),
                                    colorize( target->tname(),
                                              ccb::domains::items::color_in_inventory( *target, &who ) ) );
        const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                    wr, ccb::protocol::ChoiceSpec::confirm( choice_id, msg, false ) );
        if( ans == nullptr ) {
            if( ccb::sim::active_choice_session( wr ) != nullptr &&
                ccb::sim::active_choice_session( wr )->has_pending_choice() ) {
                return std::nullopt;
            }
            continue;
        }
        if( !lifetime ) {
            return std::nullopt;
        }
        if( ans->confirmed ) {
            return resolve_bionic_water_source( who, source ) ?
                   std::make_optional( source ) : std::nullopt;
        }
    }
    return std::nullopt;
}

bionic_water_activity_actor::bionic_water_activity_actor( item_source source, unsigned int uid,
        units::energy cost ) : corpse( std::move( source ) ), bionic_uid( uid ),
    refundable_power( cost ) {}

const activity_id &bionic_water_activity_actor::get_type() const
{
    static const activity_id id( "ACT_BIONIC_WATER" );
    return id;
}

void bionic_water_activity_actor::start( player_activity &act, Character &who )
{
    act.moves_total = act.moves_left = 1;
    prepare( who );
}

bool bionic_water_activity_actor::prepare( Character &who )
{
    const auto installed = who.find_bionic_by_uid( bionic_uid );
    if( !installed || ( *installed )->id != bionic_id( "bio_water_extractor" ) ||
        ( *installed )->incapacitated_time > 0_turns ||
        !resolve_bionic_water_source( who, corpse ) ) {
        who.cancel_activity();
        return false;
    }
    return true;
}

std::optional<item> bionic_water_activity_actor::preview( Character &who ) const
{
    const item_location target = resolve_bionic_water_source( who, corpse );
    const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( who.world() ) );
    return target ? std::make_optional( water_from_corpse( *target,
                                        calendar::now( who.world() ) ) ) : std::nullopt;
}

int64_t bionic_water_activity_actor::source_uid() const
{
    return corpse.path.size() == 1 ? corpse.path.front() : 0;
}

bool bionic_water_activity_actor::apply_choice( Character &who,
        const unload_liquid_choice &choice, bool allow_consequences )
{
    const character_action_guard lifetime( who );
    if( !lifetime || !prepare( who ) ) {
        return false;
    }
    if( choice.source != source_uid() || choice.kind < LD_NULL || choice.kind > LD_GROUND ) {
        return false;
    }
    if( choice.kind == LD_NULL ) {
        who.cancel_activity();
        return false;
    }
    item_location target = resolve_bionic_water_source( who, corpse );
    item water = water_from_corpse( *target, calendar::now( who.world() ) );
    if( !water.made_of( phase_id::LIQUID ) ) {
        // The ordinary-item fallback in receive_unloaded_item does not drain
        // charges. Frozen water must retain the native liquid-handler refusal.
        who.add_msg_if_player( _( "The %s froze solid before you could finish." ), water.tname() );
        who.cancel_activity();
        return false;
    }
    if( choice.kind == LD_CONSUME && ( !ccb::domains::character::can_eat( who,  water ).success() ||
                                       ( !allow_consequences && !ccb::domains::character::will_eat( who,  water, false ).success() ) ) ) {
        return false;
    }
    const auto generation = who.mind().activity.identity_generation();
    const units::energy refund = refundable_power;
    // A transfer may invoke callbacks that cancel/replace this activity. Reserve
    // the water and defer the refund until the actual transferred amount is known.
    refundable_power = 0_kJ;
    const int available = water.charges;
    target->set_var( "remaining_water", 0 );
    if( choice.kind == LD_CONSUME ) {
        const int moves = to_moves<int>( ccb::domains::character::get_consume_time( who,  water ) );
        if( ccb::domains::character::consume( who,  water, true, true ) != trinary::NONE && lifetime ) {
            who.mod_moves( -moves );
        }
    } else {
        receive_unloaded_item( who, water, *target, nullptr,
                               std::vector<unload_liquid_choice> { choice } );
    }
    // Never use this after native callbacks: only a matching live activity may
    // retain the refundable charge. The corpse location may itself be invalidated.
    if( target ) {
        target->set_var( "remaining_water", remaining_water( *target ) + water.charges );
    }
    const bool transferred = water.charges < available;
    if( !lifetime ) {
        return transferred;
    }
    const bool handled_by_actor =
        who.mind().activity.identity_generation() == generation &&
        who.mind().activity.actor &&
        who.mind().activity.actor->on_bionic_water_transfer_result( who, transferred, refund );
    if( !transferred ) {
        if( !handled_by_actor ) {
            ccb::domains::character::mod_power_level( who, refund );
        }
    } else if( refund > 0_kJ ) {
        who.add_msg_if_player( m_neutral, _( "You activate your %s." ),
                               bionic_id( "bio_water_extractor" )->name );
    }
    return transferred;
}

bool bionic_water_activity_actor::on_bionic_water_transfer_result(
    Character &who, bool transferred, units::energy refund )
{
    if( !transferred ) {
        refundable_power = refund;
    }
    prepare( who );
    return true;
}

bool bionic_water_activity_actor::prepare_bionic_water_turn(
    Character &who, std::optional<item> &water_out, std::int64_t &source_uid_out )
{
    if( !prepare( who ) ) {
        return false;
    }
    water_out = preview( who );
    source_uid_out = source_uid();
    return true;
}

bool bionic_water_activity_actor::apply_bionic_water_choice(
    Character &who, const unload_liquid_choice &choice, bool allow_consequences )
{
    return apply_choice( who, choice, allow_consequences );
}

bool run_local_bionic_water( Character &who )
{
    const character_action_guard lifetime( who );
    bool transferred = false;
    while( lifetime ) {
        std::optional<item> water;
        std::int64_t water_source_uid = 0;
        if( !who.mind().activity.actor ||
            !who.mind().activity.actor->prepare_bionic_water_turn( who, water, water_source_uid ) ) {
            break;
        }
        if( !water ) {
            who.cancel_activity();
            break;
        }
        const auto generation = who.mind().activity.identity_generation();
        const auto choice = query_liquid_destination( who, *water, nullptr, water_source_uid, true );
        if( !lifetime || who.mind().activity.identity_generation() != generation ) {
            break;
        }
        const bool consume = choice.kind != LD_CONSUME || ccb::domains::character::will_eat( who,  *water, true ).success();
        if( !lifetime || who.mind().activity.identity_generation() != generation ) {
            break;
        }
        if( consume && who.mind().activity.actor ) {
            transferred = who.mind().activity.actor->apply_bionic_water_choice( who, choice, true ) ||
                          transferred;
        }
    }
    return transferred;
}

void bionic_water_activity_actor::do_turn( player_activity &act, Character &who )
{
    if( act.execution() == activity_execution::authoritative ) {
        if( prepare( who ) ) {
            // Only an explicit owner choice transfers water. A native activity
            // loop must yield while that choice is outstanding.
            who.set_moves( 0 );
        }
    } else {
        run_local_bionic_water( who );
    }
}

void bionic_water_activity_actor::finish( player_activity &, Character &who )
{
    who.cancel_activity();
}

void bionic_water_activity_actor::canceled( player_activity &, Character &who )
{
    ccb::domains::character::mod_power_level( who,  refundable_power );
    refundable_power = 0_kJ;
}

std::unique_ptr<activity_actor> bionic_water_activity_actor::clone() const
{
    return std::make_unique<bionic_water_activity_actor>( *this );
}

void bionic_water_activity_actor::serialize( JsonOut &out ) const
{
    out.start_object();
    out.member( "corpse", corpse );
    out.member( "bionic_uid", bionic_uid );
    out.member( "refundable_power", refundable_power );
    out.end_object();
}

std::unique_ptr<activity_actor> bionic_water_activity_actor::deserialize( JsonValue &input )
{
    const JsonObject data = input.get_object();
    item_source source;
    unsigned int uid;
    units::energy refund;
    data.read( "corpse", source, true );
    data.read( "bionic_uid", uid, true );
    data.read( "refundable_power", refund, true );
    return std::make_unique<bionic_water_activity_actor>( std::move( source ), uid, refund );
}

void bionic_water_activity_actor::handle_host_operation(
    Character &who, map &/*here*/, const std::string &operation,
    const JsonObject &request, activity_host_op_context &ctx )
{
    if( prepare( who ) && operation == "choose" && who.get_moves() > 0 ) {
        unload_liquid_choice choice;
        request.read( "liquid", choice, true );
        ctx.refresh_observers = true;
        apply_choice( who, choice, request.get_bool( "allow_consequences", false ) );
    }
}

void bionic_water_activity_actor::write_host_status(
    Character &who, const player_activity &/*act*/,
    bool /*active*/, bool /*needs_placement*/, JsonOut &out ) const
{
    if( const auto liquid = preview( who ) ) {
        out.member( "liquid_source_uid", source_uid() );
        out.member( "liquid_preview", *liquid );
    }
}
