#include "ranged.h"

#include "combat_internal.h"

#include "map_viewpoint.h"
#include "ranged_actions.h"
#include "sling.h"
#include "mp_gamestate.h"
#include "mp_client_conn.h"
#include "fault.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <coordinates.h>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <iterator>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "activity_actor_definitions.h"
#include "avatar.h"
#include "ballistics.h"
#include "bionics.h"
#include "bodypart.h"
#include "cached_options.h" // IWYU pragma: keep
#include "calendar.h"
#include "cata_scope_helpers.h"
#include "cata_utility.h"
#include "catacharset.h"
#include "character_id.h"
#include "color.h"
#include "creature.h"
#include "creature_tracker.h"
#include "damage.h"
#include "debug.h"
#include "dialogue.h"
#include "dispersion.h"
#include "enums.h"
#include "event.h"
#include "event_bus.h"
#include "explosion.h"
#include "explosion_light.h"
#include "flag.h"
#include "game_constants.h"
#include "gun_mode.h"
#include "input_enums.h"
#include "item_location.h"
#include "item_pocket.h"
#include "item_tname.h"
#include "itype.h"
#include "line.h"
#include "lua_platform_hooks.h"
#include "magic.h"
#include "magic_enchantment.h"
#include "magic_type.h"
#include "map_scale_constants.h"
#include "mapdata.h"
#include "math_defines.h"
#include "memory_fast.h"
#include "messages.h"
#include "monster.h"
#include "move_mode.h"
#include "mtype.h"
#include "options.h"
#include "output.h"
#include "pimpl.h"
#include "pocket_type.h"
#include "point.h"
#include "projectile.h"
#include "ret_val.h"
#include "riding_config.h"
#include "rng.h"
#include "skill.h"
#include "sounds.h"
#include "string_formatter.h"
#include "translation.h"
#include "translations.h"
#include "trap.h"
#include "type_id.h"
#include "units.h"
#include "units_utility.h"
#include "value_ptr.h"
#include "vfx_emit.h"
#include "viewer.h"
#include "vpart_position.h"
#include "weakpoint.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/map/map_vision_ops.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "sim/prompts/session_prompt_port.h"

static const efftype_id effect_hit_by_player( "hit_by_player" );
static const trait_id trait_BRAWLER( "BRAWLER" );
static const trait_id trait_GUNSHY( "GUNSHY" );

namespace
{
target_handler::trajectory run_target_ui_bub( const ccb::sim::prompts::TargetUiRequest &req )
{
    const std::vector<ccb::protocol::world_coord> coords =
        ccb::sim::prompts::run_target_ui( req );
    target_handler::trajectory traj;
    traj.reserve( coords.size() );
    for( const ccb::protocol::world_coord &wc : coords ) {
        traj.emplace_back( wc.x, wc.y, wc.z );
    }
    return traj;
}
} // namespace

target_handler::trajectory target_handler::mode_select_only( Character &you, int range )
{
    ccb::sim::prompts::TargetUiRequest req;
    req.you = &you;
    req.mode = ccb::sim::prompts::TargetUiMode::SelectOnly;
    req.range = range;

    restore_on_out_of_scope view_offset_prev( you.mind().view_offset );
    return run_target_ui_bub( req );
}

target_handler::trajectory target_handler::mode_fire( avatar &you, aim_activity_actor &activity )
{
    ccb::sim::prompts::TargetUiRequest req;
    req.you = &you;
    req.mode = ccb::sim::prompts::TargetUiMode::Fire;
    req.activity = &activity;
    req.abort_if_no_targets = activity.abort_if_no_targets;
    req.sweeping = activity.sweeping;
    req.relevant = &*activity.get_weapon();
    gun_mode gun = ccb::domains::items::gun_current_mode( *( req.relevant ) );
    if( !gun || ( activity.sweeping && !gun.full_auto() ) ) {
        activity.aborted = true;
        return {};
    }
    req.range = ccb::domains::items::gun_range( *( gun.target ), &you );
    req.ammo = ccb::domains::items::ammo_data( *( gun ) );

    return run_target_ui_bub( req );
}

target_handler::trajectory target_handler::mode_throw( Character &you, item &relevant,
        const std::optional<tripoint_bub_ms> &blind_from, int z_range )
{
    map &here = get_map();
    std::optional<scoped_map_viewpoint> view;
    if( blind_from ) {
        if( !here.inbounds( *blind_from ) ) {
            return {};
        }
        view.emplace( here, you, here.get_abs( *blind_from ), false, z_range );
        ccb::domains::maps::build_map_cache( here, blind_from->z() );
        here.update_visibility_cache( blind_from->z() );
    }
    ccb::sim::prompts::TargetUiRequest req;
    req.you = &you;
    req.mode = blind_from ? ccb::sim::prompts::TargetUiMode::ThrowBlind
               : ccb::sim::prompts::TargetUiMode::Throw;
    req.defer_target_effects = cata_mp::is_client_mode();
    req.relevant = &relevant;
    req.range = ccb::domains::character::throw_range( you, relevant );

    restore_on_out_of_scope view_offset_prev( you.mind().view_offset );
    return run_target_ui_bub( req );
}

target_handler::trajectory target_handler::mode_sling( avatar &you, item &ammo, int moves )
{
    ccb::sim::prompts::TargetUiRequest req;
    req.you = &you;
    req.mode = ccb::sim::prompts::TargetUiMode::Throw;
    req.defer_target_effects = cata_mp::is_client_mode();
    req.relevant = &ammo;
    req.range = ccb::domains::character::throw_range( you, ammo );
    req.sling_moves = moves;
    restore_on_out_of_scope view_offset_prev( you.mind().view_offset );
    return run_target_ui_bub( req );
}

target_handler::trajectory target_handler::mode_reach( avatar &you, item_location weapon )
{
    ccb::sim::prompts::TargetUiRequest req;
    req.you = &you;
    req.mode = ccb::sim::prompts::TargetUiMode::Reach;
    req.relevant = weapon.get_item();
    req.range = weapon ? ccb::domains::items::current_reach_range( *( weapon ), you ).first : 1;

    restore_on_out_of_scope view_offset_prev( you.mind().view_offset );
    return run_target_ui_bub( req );
}

target_handler::trajectory target_handler::mode_unarmed_reach( avatar &you )
{
    ccb::sim::prompts::TargetUiRequest req;
    req.you = &you;
    req.mode = ccb::sim::prompts::TargetUiMode::Reach;
    req.range = std::max( 1, static_cast<int>( you.calculate_by_enchantment( 1,
        enchant_vals::mod::MELEE_RANGE_MODIFIER ) ) );

    restore_on_out_of_scope view_offset_prev( you.mind().view_offset );
    return run_target_ui_bub( req );
}

target_handler::trajectory target_handler::mode_turret_manual( avatar &you, turret_data &turret,
        item &preview, std::optional<firearm_sweep> *sweep, bool reaiming )
{
    ccb::sim::prompts::TargetUiRequest req;
    req.you = &you;
    req.mode = ccb::sim::prompts::TargetUiMode::TurretManual;
    req.turret = &turret;
    req.relevant = &preview;
    req.sweeping = sweep != nullptr;
    req.defer_target_effects = true;
    req.abort_if_no_targets = reaiming;
    req.range = turret.range();
    req.ammo = turret.ammo_data();
    req.out_selected_sweep = sweep;

    restore_on_out_of_scope view_offset_prev( you.mind().view_offset );
    return run_target_ui_bub( req );
}

target_handler::trajectory target_handler::mode_turrets( avatar &you, vehicle &veh,
        const std::vector<vehicle_part *> &turrets )
{
    map &here = get_map();
    // Find radius of a circle centered at u encompassing all points turrets can aim at
    // FIXME: this calculation is fine for square distances, but results in an underestimation
    //        when used with real circles
    int range_total = 0;
    for( vehicle_part *t : turrets ) {
        int range = ccb::domains::vehicles::interaction::turret_query( veh, *t ).range();
        tripoint_bub_ms pos = veh.bub_part_pos( here, *t );

        int res = 0;
        res = std::max( res, rl_dist( you.pos_bub(), pos + point( range, 0 ) ) );
        res = std::max( res, rl_dist( you.pos_bub(), pos + point( -range, 0 ) ) );
        res = std::max( res, rl_dist( you.pos_bub(), pos + point( 0, range ) ) );
        res = std::max( res, rl_dist( you.pos_bub(), pos + point( 0, -range ) ) );
        range_total = std::max( range_total, res );
    }

    ccb::sim::prompts::TargetUiRequest req;
    req.you = &you;
    req.mode = ccb::sim::prompts::TargetUiMode::Turrets;
    req.defer_target_effects = true;
    req.veh = &veh;
    req.vturrets = &turrets;
    req.range = range_total;

    restore_on_out_of_scope view_offset_prev( you.mind().view_offset );
    return run_target_ui_bub( req );
}

target_handler::trajectory target_handler::mode_spell( Character &you, spell &casting, bool no_fail,
        bool no_mana )
{
    ccb::sim::prompts::TargetUiRequest req;
    req.you = &you;
    req.mode = ccb::sim::prompts::TargetUiMode::Spell;
    req.casting = &casting;
    req.range = casting.range( you );
    req.no_fail = no_fail;
    req.no_mana = no_mana;

    bool target_Creatures = casting.is_valid_target( spell_target::ally ) ||
                            casting.is_valid_target( spell_target::hostile ) ||
                            casting.is_valid_target( spell_target::self );
    bool target_Vehicles = casting.is_valid_target( spell_target::vehicle );
    if( target_Creatures && target_Vehicles ) {
        req.legal_targets = ccb::sim::prompts::TargetUiLegalTargets::Both;
    } else if( target_Vehicles ) {
        req.legal_targets = ccb::sim::prompts::TargetUiLegalTargets::Vehicles;
    }

    restore_on_out_of_scope view_offset_prev( you.mind().view_offset );
    return run_target_ui_bub( req );
}


void mark_ranged_target( Character &you, bool harmful )
{
    // TODO: all of this should be moved into on-hit code
    const auto lt_ptr = you.mind().last_target.lock();
    if( npc *const guy = dynamic_cast < npc * >( lt_ptr.get() ) ) {
        if( harmful ) {
            if( !guy->guaranteed_hostile() ) {
                // TODO: get rid of this. Or combine it with effect_hit_by_player
                guy->hit_by_player = true; // used for morale penalty
            }
        }
    } else if( lt_ptr && lt_ptr->capabilities().is_monster_archetype() ) {
        lt_ptr->add_effect( effect_hit_by_player, 10_minutes );
    }
}


bool gunmode_checks_common( avatar &you, const map &m, std::vector < std::string > &messages,
                            const gun_mode &gmode )
{
    return gunmode_checks_common( static_cast < Character & >( you ), m, messages, gmode );
}

bool gunmode_checks_weapon( avatar &you, const map &m, std::vector < std::string > &messages,
                            const gun_mode &gmode )
{
    return gunmode_checks_weapon( static_cast < Character & >( you ), m, messages, gmode );
}

bool gunmode_checks_common( Character &you, const map &m, std::vector < std::string > &messages,
                            const gun_mode &gmode )
{
    bool result = true;
    if( you.has_trait( trait_BRAWLER ) ) {
        messages.push_back( string_format( _( "Pfft.  You are a brawler; using this %s is beneath you." ),
                                           gmode->tname() ) );
        result = false;
    }

    if( you.has_trait( trait_GUNSHY ) && ccb::domains::items::is_firearm( *(gmode) ) ) {
        messages.push_back( string_format( _( "You're too gun-shy to use this." ) ) );
        result = false;
    }

    // Check that passed gun mode is valid and we are able to use it
    if( !( gmode && you.can_use( *gmode ) ) ) {
        messages.push_back( string_format( _( "You can't currently fire your %s." ),
                                           gmode->tname() ) );
        result = false;
    }

    const optional_vpart_position vp = m.veh_at( you.pos_bub() );
    if( vp && vp->vehicle().player_in_control( m, you ) && ( ccb::domains::items::is_two_handed( *(gmode),  you ) ||
            gmode->has_flag( flag_FIRE_TWOHAND ) ) ) {
        messages.push_back( string_format( _( "You can't fire your %s while driving." ),
                                           gmode->tname() ) );
        result = false;
    }

    if( gmode->has_flag( flag_FIRE_TWOHAND ) && ( !ccb::domains::character::has_two_arms_lifting( you ) ||
            you.worn_with_flag( flag_RESTRICT_HANDS ) ) ) {
        messages.push_back( string_format( _( "You need two free hands to fire your %s." ),
                                           gmode->tname() ) );
        result = false;
    }

    return result;
}

bool gunmode_checks_weapon( Character &you, const map &m, std::vector < std::string > &messages,
                            const gun_mode &gmode )
{
    bool result = true;
    if( !ccb::domains::items::ammo_sufficient( *(gmode),  &you ) &&
        !gmode->has_flag( flag_RELOAD_AND_SHOOT ) ) {
        if( !gmode->ammo_remaining( ) ) {
            messages.push_back( string_format( _( "Your %s is empty!" ), gmode->tname() ) );
        } else if( ccb::domains::items::uses_firing_requirements( *(gmode) ) ) {
            messages.push_back( string_format( _( "Your %s needs to fire: %s." ),
                                               gmode->tname(),
                                               ccb::domains::items::format_consumption_requirements( *(gmode), 
                                                   /*method=*/"", ccb::domains::items::gun_get_mode_id( *(gmode) ) ) ) );
        } else {
            messages.push_back( string_format( _( "Your %s needs %i charges to fire!" ),
                                               gmode->tname(), ccb::domains::items::ammo_required( *(gmode) ) ) );
        }
        result = false;
    }

    if( ccb::domains::items::get_gun_energy_drain( *(gmode) ) > 0_kJ &&
        ( !ccb::domains::items::uses_firing_requirements( *(gmode) ) ||
          gmode->has_flag( flag_FIRING_EXT_POWER ) ) ) {
        const units::energy energy_drain = ccb::domains::items::get_gun_energy_drain( *(gmode) );
        bool is_mech_weapon = false;
        if( you.is_mounted() ) {
            monster *mons = get_player_character().body_state().mounted_creature.get();
            if( !mons->type->mech_weapon.is_empty() ) {
                is_mech_weapon = true;
            }
        }

        units::energy available_energy = ccb::domains::items::energy_remaining( *(gmode),  &you );
        if( ccb::domains::items::uses_firing_requirements( *(gmode) ) ) {
            available_energy = 0_kJ;
            if( gmode->has_flag( flag_USE_UPS ) ) {
                available_energy += ccb::domains::character::available_ups( you );
            }
            if( gmode->has_flag( flag_USES_BIONIC_POWER ) ) {
                available_energy += you.get_power_level();
            }
        }

        if( available_energy < energy_drain ) {
            result = false;
            if( is_mech_weapon ) {
                messages.push_back( string_format( _( "Your mech has an empty battery, its %s will not fire." ),
                                                   gmode->tname() ) );
            } else if( gmode->has_flag( flag_USES_BIONIC_POWER ) ) {
                messages.push_back( string_format(
                                        _( "You need at least %2$d kJ of bionic power to fire the %1$s!" ),
                                        gmode->tname(), units::to_kilojoule( energy_drain ) ) );
            } else if( gmode->has_flag( flag_USE_UPS ) ) {
                messages.push_back( string_format(
                                        _( "You need a UPS with at least %2$d kJ to fire the %1$s!" ),
                                        gmode->tname(), units::to_kilojoule( energy_drain ) ) );
            }
        }
    }

    if( gmode->has_flag( flag_MOUNTED_GUN ) ) {
        const bool v_mountable = static_cast < bool >( m.veh_at(
                you.pos_bub() ).part_with_feature( "MOUNTABLE",
                    true ) );
        bool t_mountable = m.has_flag_ter_or_furn( ter_furn_flag::TFLAG_MOUNTABLE, you.pos_bub() );
        if( !t_mountable && !v_mountable ) {
            messages.push_back( string_format(
                                    _( "You must stand near acceptable terrain or furniture to fire the %s.  A table, a mound of dirt, a broken window, etc." ),
                                    gmode->tname() ) );
            result = false;
        }
    }

    return result;
}
