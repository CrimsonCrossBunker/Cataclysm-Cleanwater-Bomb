#include "domains/combat/sling.h"
#include "sim/session/viewport_presentation_port.h"
#include "protocol/command.h"
#include "sim/world/choice_session.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "domains/combat/ballistics.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/character/character.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/combat/dispersion.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/items/flag.h"
#include "domains/systems/game_constants.h"
#include "domains/items/game_inventory.h"
#include "item.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_transformation.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/iuse/iuse_actor.h"
#include "sim/scripting/domain_script_port.h"
#include "domains/map/map.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "sim/world/world_session_hooks.h"
#include "domains/creatures/mtype.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/combat/projectile.h"
#include "domains/combat/ranged.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/combat/weakpoint.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/items/item_thermal_ops.h"

static const ammo_effect_str_id ammo_effect_ACT_ON_RANGED_HIT( "ACT_ON_RANGED_HIT" );
static const ammo_effect_str_id ammo_effect_HEAVY_HIT( "HEAVY_HIT" );
static const ammo_effect_str_id ammo_effect_NO_EMBED( "NO_EMBED" );
static const ammo_effect_str_id ammo_effect_NO_ITEM_DAMAGE( "NO_ITEM_DAMAGE" );
static const ammo_effect_str_id ammo_effect_NO_OVERSHOOT( "NO_OVERSHOOT" );
static const ammo_effect_str_id ammo_effect_STOP_ON_CONTACT( "STOP_ON_CONTACT" );
static const ammo_effect_str_id ammo_effect_WIDE( "WIDE" );
static const damage_type_id damage_bash( "bash" );
static const flag_id json_flag_SLING_AMMO( "SLING_AMMO" );
static const flag_id json_flag_SLING_LAUNCHER( "SLING_LAUNCHER" );
static const json_character_flag json_flag_CANNOT_MOVE( "CANNOT_MOVE" );
static const skill_id skill_throw( "throw" );

namespace
{
const iuse_actor *sling_activation( const item &ammo )
{
    const use_function *use = ammo.type->get_use( "transform" );
    const iuse_actor *actor = use ? use->get_actor_ptr() : nullptr;
    return actor != nullptr && actor->valid_sling_transform() ? actor : nullptr;
}

item single_round( const item &ammo )
{
    item result = ammo;
    if( result.count_by_charges() ) {
        result.charges = 1;
    }
    return result;
}
} // namespace

bool is_sling_launcher( const item &weapon )
{
    return weapon.has_flag( json_flag_SLING_LAUNCHER );
}

bool is_sling_ammunition( const item &ammo )
{
    const iuse_actor *activation = sling_activation( ammo );
    return ammo.has_flag( json_flag_SLING_AMMO ) && !ammo.active && ammo.count() > 0 &&
           activation != nullptr;
}

ret_val<void> can_launch_sling( const Character &who, const item_location &ammo )
{
    const item_location weapon = who.get_wielded_item();
    if( !weapon || !is_sling_launcher( *weapon ) ) {
        return ret_val<void>::make_failure( _( "You need to wield a staff sling." ) );
    }
    if( !ammo || !ammo.held_by( who ) || !is_sling_ammunition( *ammo ) ) {
        return ret_val<void>::make_failure( _( "You need sling-ready ammunition in your inventory." ) );
    }
    for( item_location parent = ammo; parent.has_parent(); parent = parent.parent_item() ) {
        if( !parent.parent_pocket()->is_type( pocket_type::CONTAINER ) ||
            parent.parent_pocket()->sealed() ) {
            return ret_val<void>::make_failure(
                       _( "Take the ammunition out of its sealed container or magazine first." ) );
        }
    }
    if( ccb::domains::character::throw_range( who,  single_round( *ammo ) ) <= 0 ) {
        return ret_val<void>::make_failure( _( "That is too heavy to launch." ) );
    }
    const item round = single_round( *ammo );
    const ccb::sim::WorldRuntime *const wr = who.world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    map &here = wr->current_map();
    return sling_activation( *ammo )->can_use_from_sling( who, round, &here, who.pos_bub() );
}

int sling_launch_moves( const Character &who, const item_location &ammo )
{
    const iuse_actor *activation = sling_activation( *ammo );
    return 200 + throw_cost( who, single_round( *ammo ) ) + ammo.obtain_cost( who, 1 ) +
           ( activation ? activation->transform_move_cost() : 0 );
}

std::optional<dealt_projectile_attack> launch_sling( Character &who, item_location ammo,
        const std::optional<tripoint_bub_ms> &target )
{
    if( !target ) {
        return std::nullopt;
    }
    const ret_val<void> ready = can_launch_sling( who, ammo );
    if( !ready.success() ) {
        who.add_msg_if_player( m_info, "%s", ready.c_str() );
        return std::nullopt;
    }
    item round = single_round( *ammo );
    if( *target == who.pos_bub() || rl_dist( who.pos_bub(), *target ) > ccb::domains::character::throw_range( who,  round ) ) {
        return std::nullopt;
    }

    const itype_id launcher_type = who.get_wielded_item()->typeId();
    const tripoint_bub_ms source = who.pos_bub();
    const int moves = sling_launch_moves( who, ammo );
    const int stamina = ccb::domains::character::get_standard_stamina_cost( who,  &round );
    const float stamina_multiplier = ccb::domains::character::throw_stamina_multiplier( who,  round );
    ccb::sim::WorldRuntime *const wr = who.world();
    const int dispersion = ccb::domains::character::throwing_dispersion( who,  round,
        wr != nullptr && wr->creatures() != nullptr ? wr->creatures()->creature_at( *target ) : nullptr,
        false );
    projectile proj = ccb::domains::character::thrown_item_projectile( who,  round );
    proj.impact = damage_instance( damage_bash,
                                   ccb::domains::character::thrown_item_total_damage_raw( who,  round ) );
    proj.range = rl_dist( who.pos_bub(), *target );
    proj.critical_multiplier += 0.15f * who.get_skill_level( skill_throw );
    if( who.get_dex() > 8 && who.get_per() > 8 ) {
        proj.critical_multiplier += 0.06f * ( std::min( who.get_dex(), who.get_per() ) - 8 );
    }
    proj.proj_effects = { ammo_effect_HEAVY_HIT, ammo_effect_NO_EMBED,
                          ammo_effect_NO_ITEM_DAMAGE, ammo_effect_NO_OVERSHOOT, ammo_effect_STOP_ON_CONTACT
                        };

    if( round.volume() > 500_ml ) {
        proj.proj_effects.insert( ammo_effect_WIDE );
    }

    const iuse_actor *activation = sling_activation( round );
    const itype_id inactive_type = round.typeId();
    // Only a confirmed, valid shot can consume ignition resources or start the fuse.
    // Do not copy AMMO explosion effects: the dropped live item owns detonation.
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    map &here = wr->current_map();
    if( !activation || !activation->use_from_sling( who, round, &here, who.pos_bub() ) ||
        round.typeId() == inactive_type || !round.active ) {
        return std::nullopt;
    }
    if( ammo->count_by_charges() && ammo->charges > 1 ) {
        ccb::domains::items::mod_charges( *(ammo),  -1 );
        ammo.on_contents_changed();
    } else {
        ammo.remove_item();
    }
    who.mod_moves( -( moves - activation->transform_move_cost() ) );
    who.mod_stamina( static_cast<int>( std::round( stamina * stamina_multiplier ) ) );
    if( round.has_flag( flag_ACT_ON_RANGED_HIT ) ) {
        proj.proj_effects.insert( ammo_effect_ACT_ON_RANGED_HIT );
    }
    proj.set_drop( round );

    weakpoint_attack wp;
    wp.weapon = &round;
    wp.is_thrown = true;
    dealt_projectile_attack result;
    projectile_attack( result, proj, &here, who.pos_bub(), *target, dispersion_sources( dispersion ),
                       &who, nullptr, wp );
    for( const auto &hit : result.targets_hit ) {
        if( hit.second.first == 0 ) {
            continue;
        }
        send_ranged_attack_event( who, *hit.first, launcher_type, inactive_type, true );
    }
    Creature *hit = result.last_hit_critter;
    if( hit && !hit->has_flag( mon_flag_IMMOBILE ) && !hit->has_flag( json_flag_CANNOT_MOVE ) ) {
        const float range_factor = std::min<float>( proj.range, who.get_skill_level( skill_throw ) + 3 );
        const float xp = range_factor * 5.0f * std::sqrt( proj.impact.total_damage() / 5.0f );
        who.practice( skill_throw, xp / ( 1.0f + result.missed_by ), MAX_SKILL );
        if( result.headshot && wr != nullptr && wr->events() != nullptr ) {
            wr->events()->send<event_type::character_gets_headshot>( who.getID() );
        }
    } else {
        who.practice( skill_throw, 5, 2 );
    }
    who.mind().last_target_pos = std::nullopt;
    who.body_state().recoil = MAX_RECOIL;
    ccb::sim::scripting::active_domain_script_port( wr ).dispatch_native_hook( "on_throw", {
        { "character", static_cast<const Character *>( &who ) },
        { "item", static_cast<const item *>( &round ) },
        {
            "target", ccb::sim::scripting::DomainCallbackPoint( "bub_ms", *target )
        },
        {
            "origin", ccb::sim::scripting::DomainCallbackPoint( "bub_ms", source )
        }
    } );
    return result;
}

void aim_sling( Character &who )
{
    ccb::sim::WorldRuntime *const wr = who.world();
    const ccb::sim::session::IMpSessionHooks *const mp_hooks =
        wr != nullptr ? wr->mp_hooks() : nullptr;
    const bool client_mode = mp_hooks != nullptr && mp_hooks->is_client_mode( *wr );
    if( client_mode &&
        mp_hooks->client_firearm_phase( *wr ) != ccb::sim::session::FirearmViewPhase::aiming ) {
        mp_hooks->client_start_firearm_activity( *wr, 0 );
        const tripoint_bub_ms pos = who.pos_bub();
        mp_hooks->client_request_firearm(
            *wr, ccb::protocol::world_coord{ pos.x(), pos.y(), pos.z() }, "prepare" );
        return;
    }
    bool awaiting_choice = false;
    const on_out_of_scope cancel_preparation( [&]() {
        if( !awaiting_choice && client_mode &&
            mp_hooks->client_firearm_phase( *wr ) == ccb::sim::session::FirearmViewPhase::aiming ) {
            mp_hooks->client_cancel_firearm_activity( *wr, false );
            mp_hooks->client_finish_firearm_activity( *wr );
        }
    } );
    std::vector<item_location> candidates;
    for( const item_location &loc : who.all_items_loc() ) {
        if( is_sling_ammunition( *loc ) ) {
            candidates.push_back( loc );
        }
    }
    if( candidates.empty() ) {
        ccb::sim::messages::push( who.world(),  m_info,
                                  _( "You need sling-ready ammunition in your inventory." ) );
        return;
    }
    const auto ready_ammo = std::find_if( candidates.begin(), candidates.end(),
    [&]( const item_location & loc ) {
        return can_launch_sling( who, loc ).success();
    } );
    item_location ammo = ready_ammo == candidates.end() ? candidates.front() : *ready_ammo;
    const bool multiple_types = std::any_of( candidates.begin(), candidates.end(),
    [&]( const item_location & loc ) {
        return loc->typeId() != ammo->typeId();
    } );
    if( multiple_types ) {
        std::vector<ccb::protocol::ChoiceOption> opts;
        opts.reserve( candidates.size() );
        for( size_t i = 0; i < candidates.size(); ++i ) {
            opts.push_back( {
                std::to_string( i ),
                candidates[i]->display_name(),
                true
            } );
        }
        const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                    wr, ccb::protocol::ChoiceSpec::select_one(
                        "combat::sling_ammo", _( "Select sling ammunition" ), std::move( opts ), true ) );
        if( ans == nullptr ) {
            if( ccb::sim::active_choice_session( wr ) != nullptr &&
                ccb::sim::active_choice_session( wr )->has_pending_choice() ) {
                awaiting_choice = true;
            }
            return;
        }
        if( ans->cancelled || !ans->selected_index || *ans->selected_index < 0 ||
            static_cast<size_t>( *ans->selected_index ) >= candidates.size() ) {
            return;
        }
        ammo = candidates[static_cast<size_t>( *ans->selected_index )];
    }
    if( !ammo ) {
        return;
    }
    const ret_val<void> ready = can_launch_sling( who, ammo );
    if( !ready.success() ) {
        ccb::sim::messages::push( who.world(),  m_info, "%s", ready.c_str() );
        return;
    }
    item round = single_round( *ammo );
    ccb::protocol::ThrowCmd intent =
        mp_hooks != nullptr ? mp_hooks->make_throw_cmd( who, ammo ) : ccb::protocol::ThrowCmd{};
    intent.method = ccb::protocol::ThrowMethod::sling;
    ccb::sim::session::temp_exit_fullscreen();
    const target_handler::trajectory trajectory = target_handler::mode_sling( who, round,
            sling_launch_moves( who, ammo ) );
    if( ccb::sim::active_choice_session( wr ) != nullptr &&
        ccb::sim::active_choice_session( wr )->has_pending_choice() ) {
        awaiting_choice = true;
    } else if( client_mode ) {
        if( !trajectory.empty() ) {
            cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
            const map &here = wr->current_map();
            const tripoint_abs_ms target_abs = here.get_abs( trajectory.back() );
            intent.target = ccb::protocol::world_coord{ target_abs.x(), target_abs.y(), target_abs.z() };
            mp_hooks->client_request_throw( *wr, intent );
            mp_hooks->client_finish_firearm_activity( *wr );
        }
    } else {
        launch_sling( who, ammo, trajectory.empty() ? std::nullopt :
                      std::make_optional( trajectory.back() ) );
    }
    ccb::sim::session::reenter_fullscreen();
}
