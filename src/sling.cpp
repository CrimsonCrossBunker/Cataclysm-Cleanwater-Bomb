#include "sling.h"
#include "sim/session/viewport_presentation_port.h"
#include "sim/prompts/inventory_prompt_port.h"

#include <mp_firearm.h>
#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "avatar.h"
#include "ballistics.h"
#include "cata_assert.h"
#include "cata_scope_helpers.h"
#include "character.h"
#include "coordinates.h"
#include "creature.h"
#include "creature_tracker.h"
#include "damage.h"
#include "dispersion.h"
#include "enums.h"
#include "event.h"
#include "event_bus.h"
#include "flag.h"
#include "game.h"
#include "game_constants.h"
#include "game_inventory.h"
#include "item.h"
#include "item_location.h"
#include "item_pocket.h"
#include "item_transformation.h"
#include "itype.h"
#include "iuse.h"
#include "iuse_actor.h"
#include "lua_platform_hooks.h"
#include "map.h"
#include "messages.h"
#include "monster.h"
#include "mp_client_conn.h"
#include "mp_gamestate.h"
#include "mp_throw.h"
#include "mtype.h"
#include "pocket_type.h"
#include "point.h"
#include "projectile.h"
#include "ranged.h"
#include "sim/world/world_runtime.h"
#include "ret_val.h"
#include "translations.h"
#include "type_id.h"
#include "units.h"
#include "weakpoint.h"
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
    cata::lua_platform::dispatch_native_hook( "on_throw", {
        { "character", static_cast<const Character *>( &who ) },
        { "item", static_cast<const item *>( &round ) },
        {
            "target", cata::lua_platform::native_callback_point {
                "bub_ms", tripoint_rel_ms( target->x(), target->y(), target->z() ) }
        },
        {
            "origin", cata::lua_platform::native_callback_point {
                "bub_ms", tripoint_rel_ms( source.x(), source.y(), source.z() ) }
        }
    } );
    return result;
}

void aim_sling( avatar &who )
{
    ccb::sim::WorldRuntime *const wr = who.world();
    const cata_mp::world_session *const session = wr != nullptr ? wr->multiplayer_session() : nullptr;
    const bool client_mode = session != nullptr && cata_mp::is_client_mode( *session );
    if( client_mode &&
        cata_mp::client_firearm_phase( *session ) != cata_mp::firearm_view_phase::aiming ) {
        cata_mp::client_start_firearm_activity( *wr );
        cata_mp::client_request_firearm( *wr, who.pos_bub(), "prepare" );
        return;
    }
    const on_out_of_scope cancel_preparation( [&]() {
        if( client_mode &&
            cata_mp::client_firearm_phase( *session ) == cata_mp::firearm_view_phase::aiming ) {
            cata_mp::client_cancel_firearm_activity( *wr, false );
            cata_mp::client_finish_firearm_activity( *wr );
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
        ammo = item_location();
        ccb::sim::prompts::inv_titled_filter_item_into( is_sling_ammunition, who, _( "Select sling ammunition" ), -1, {}, ammo );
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
    cata_mp::throw_intent intent = cata_mp::make_throw_intent( who, ammo );
    intent.method = cata_mp::throw_method::sling;
    ccb::sim::session::temp_exit_fullscreen();
    const target_handler::trajectory trajectory = target_handler::mode_sling( who, round,
            sling_launch_moves( who, ammo ) );
    if( client_mode ) {
        if( !trajectory.empty() ) {
            cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
            const map &here = wr->current_map();
            intent.target = here.get_abs( trajectory.back() );
            cata_mp::client_request_throw( *wr, intent );
            cata_mp::client_finish_firearm_activity( *wr );
        }
    } else {
        launch_sling( who, ammo, trajectory.empty() ? std::nullopt :
                      std::make_optional( trajectory.back() ) );
    }
    ccb::sim::session::reenter_fullscreen();
}
